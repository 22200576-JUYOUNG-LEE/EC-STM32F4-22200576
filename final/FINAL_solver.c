/*----------------------------------------------------------------
  Solver car : 2x2 grid, go to a target cell
  Board/Framework : Nucleo-F411RE (car), PlatformIO framework = cmsis, EC library v2

  - Power on / 'o' : car at (0,0) facing (0,1)  (heading = +y)
  - Comm  : USART2 (PC, USB) + USART6 (Bluetooth) : same commands on both
            arrival / result messages go to BOTH ports, debug only to USART2
  - Input : USART2 or USART6 "00" "01" "10" "11" -> goes there FROM WHERE IT IS NOW
            (the car remembers its cell and heading between targets)
  - Path  : shortest path on the 2x2 grid (fewest moves, then fewest turns)
  - Stall : "p" + gantry stall  e.g. p12 -> go to the node next to stall (1,2) and FACE it
            stalls 02 12 21 20 (22 cannot be seen from the 2x2 roads)
  - Check : before driving into a cell, the ultrasonic looks at it
            blocked cell on the way -> another path
            blocked TARGET          -> go to its other neighbour and push in slowly

  Paths (hard-coded)
    target | (0,1) clear              | (0,1) blocked
    -------+--------------------------+-------------------------------------
    (0,1)  | (0,0)->(0,1)             | (0,0)->(1,0)->(1,1)->(0,1) push in
    (1,1)  | (0,0)->(0,1)->(1,1)      | (0,0)->(1,0)->(1,1)
    (1,0)  | (0,0)->(1,0)             | (0,0)->(1,0)

  [FIX] list (compared with the previous version)
   1. TRIG 100 ms -> 60 ms, 10 us -> 15 us : with 100 ms the library uses a 100 us tick,
      a 10 us pulse became 0 -> no TRIG -> distance stayed 100 cm -> always "clear"
   2. ECHO ISR : only a falling edge after a rising edge, signed math (no 2^32 values),
      2~400 cm only, "no echo" = 999 cm
   3. ICAP setup inside __disable_irq() : ICAP_init() starts with a 1 us update interrupt
   4. measure_front() : waits for NEW echoes and takes the MEDIAN (one bad echo cannot flip it)
   5. Wheels : own 2-wheel FSM (my ecStepper2 drives one motor only, no Stepper_t)
   6. Forward / turn directions in 4 macros (forward was found to be L CW / R CCW on this car)
   7. LINE TRACKING : 2 IR sensors (PA0 left, PA1 right). Thin WHITE tape -> sensors STRADDLE the line
      - every cell move follows the line, distance still by step count
      - after every turn the car swings a little to find the line again (align_line)
----------------------------------------------------------------*/
#include "ecSTM32F4v2.h"

// ===== Pins (same as before) =====
#define ICAP_PIN    PB_6        // TIM4_CH1 : ultrasonic ECHO (capture)
#define PWM_PIN     PC_7        // TIM3_CH2 : ultrasonic TRIG
#define PIN_IR_RIGHT PA_1       // ADC1_IN1 -> JADC_read(1)
#define PIN_IR_LEFT  PA_0       // ADC1_IN0 -> JADC_read(2)

PinName_t pinL[4] = {PB_10, PB_4, PB_5, PB_3};     // left  wheel A B A' B' (ULN2003 IN1~4)
PinName_t pinR[4] = {PA_4,  PB_0, PC_1, PC_0};     // right wheel

// ===== Wheel direction : swap here if the car goes backward / turns the wrong way =====
// Checked earlier on this car: L CCW + R CW went BACKWARD, so forward = L CW + R CCW.
#define L_FWD   STEPPER_DIR_CW
#define L_BACK  STEPPER_DIR_CCW
#define R_FWD   STEPPER_DIR_CCW
#define R_BACK  STEPPER_DIR_CW

// ===== Motion parameters =====
#define STEP_MS         (3)         // [ms] per step (normal)
#define STEP_MS_PUSH    (5)         // [ms] per step (pushing: slower = more torque)
#define STEPS_PER_REV   (2048)      // 28BYJ-48 full step
#define WHEEL_DIA_CM    (4.9f)      // [cm] calibrated: 5.2 went a little short (new = old x measured / 12)
#define CELL_CM         (12.0f)     // [cm] one cell
#define PI_F            (3.14159f)
#define STEPS_TURN_L    (900)       // left 90 : 1024 gave ~100 deg -> 1024 x 90 / 100
#define STEPS_TURN_R    (922)       // right 90 : 1024 gave ~100 deg -> 1024 x 90 / 100
#define STEPS_TURN_180  (1844)      // U-turn in ONE spin to the right (= 2 x 922). Test with 'u'.
                                    // (two left 90s added their error -> the car over-turned)
#define ALIGN_AFTER_UTURN 1         // 1: after a U-turn, swing to put both sensors on the line

// ===== Line tracking =====
#define LINE_IS_BLACK   0           // 0: WHITE tape on dark floor (now), 1: black tape on white floor
#define LINE_MODE       1           // 0: STRADDLE - thin line runs BETWEEN the two sensors
                                    //    both off = straight, one on = steer toward it
                                    // 1: ON-LINE  - WIDE white line under BOTH sensors (now, 2x tape)
                                    //    both white = straight, one black = steer back,
                                    //    BOTH BLACK = end of the line = arrived at the next point
#define LINE_TH         50          // [%] IR threshold between floor and line
#define IR_SWAP         0           // 1: left/right IR wires swapped
#define STEER_SWAP      0           // 1: car runs AWAY from the line when correcting -> swap
#define SOFT_STEPS      25          // inner wheel half speed first, full stop after this many steps
#define LOST_STEPS      300         // both sensors off the line this long -> warning (keeps straight)
#define ALIGN_AFTER_TURN 0          // 0: turn the fixed steps only, the line following then corrects
                                    // 1: after the turn, swing to find the line first (align_line)
#define ALIGN_MAX       300         // max steps to swing one way when looking for the line (~25 deg)
#define DIR_HOLD        2           // wheel does not step (stays energized)
// ----- arrival by the line (LINE_MODE 1) -----
#define ARRIVE_MIN      (0.5f)      // both black counts as "arrived" only after 50 % of a cell
#define ARRIVE_MAX      (1.5f)      // no end found by 150 % of a cell -> stop anyway
#define END_ZONE        (0.7f)      // from 70 % of a cell: NO steering, straight until both black.
                                    // At a corner one sensor leaves the line first (the bend side
                                    // stays white) - steering there would turn the car into the bend.
#define ARRIVE_CONFIRM  (3)         // both black this many steps in a row (not a dirty spot)
#define ROLL_CM         (3.5f)      // [cm] after the sensors leave the line, roll on so the WHEELS
                                    // stand on the point: (IR -> axle distance) - (line width / 2)
// ----- LINE_MODE 0 only -----
#define LINE_OFF_END_CM (6.0f)      // [cm] last part of a cell driven straight (corner ahead)

// ===== Obstacle detection =====
#define DETECT_CM       (10.0f)     // [cm] closer than this -> (0,1) blocked
#define N_SAMPLE        (5)         // echoes for the median
#define SAMPLE_TIMEOUT  (1000)      // [ms] give up waiting for echoes

// ===== Grid =====
typedef struct { int x; int y; } Point_t;
int     heading = 0;                // 0 = +y, 1 = +x, 2 = -y, 3 = -x
Point_t pos     = {0, 0};
int     steps_per_cell = 0;

// ===== Wheels =====
typedef struct { PinName_t pin[4]; uint32_t state; } Wheel_t;
static const StateStepper_t FSM_FULL[4] = {          // same table as ecStepper2.c (full step)
    {{S1, S3}, {HIGH, HIGH, LOW,  LOW }},   // S0 : AB
    {{S2, S0}, {LOW,  HIGH, HIGH, LOW }},   // S1 : BA'
    {{S3, S1}, {LOW,  LOW,  HIGH, HIGH}},   // S2 : A'B'
    {{S0, S2}, {HIGH, LOW,  LOW,  HIGH}}    // S3 : B'A
};
Wheel_t motorL, motorR;

// ===== IR =====
volatile int raw_R = 0, raw_L = 0;
volatile int color_R = 0, color_L = 0;  // 0~100 %

// ===== Parking stalls (gantry 3x3 coordinates) -> where the solver stands and which way it looks =====
// The solver drives on the 2x2 roads = gantry cells (0,0)(1,0)(0,1)(1,1).
//   stall (0,2) : above node (0,1) -> stand on (0,1), face N (+y)
//   stall (1,2) : above node (1,1) -> stand on (1,1), face N
//   stall (2,1) : right of  (1,1)  -> stand on (1,1), face E (+x)
//   stall (2,0) : right of  (1,0)  -> stand on (1,0), face E
//   stall (2,2) : diagonal, no road next to it -> not served
typedef struct { int sx, sy; int nx, ny; int face; } Stall_t;   // face 0 N, 1 E, 2 S, 3 W
static const Stall_t STALLS[] = {
    {0, 2,  0, 1,  0},
    {1, 2,  1, 1,  0},
    {2, 1,  1, 1,  1},
    {2, 0,  1, 0,  1},
};
#define N_STALLS    (int)(sizeof(STALLS) / sizeof(STALLS[0]))
#define SOLVE_LED   PA_5            // LD2 on the Nucleo : blinks while "solving"
#define SOLVE_MS    3000

// ===== USART2 input =====
volatile int  in_buf[2];
volatile int  in_cnt   = 0;
volatile int  in_ready = 0;
volatile int  in_stall = 0;         // 1 = the 2 digits after 'p' are a STALL (gantry coordinates)
volatile char test_cmd = 0;         // TEST keys while waiting: q w a d z x i

// ===== Ultrasonic =====
uint32_t pwm_period_ms     = 60;        // [FIX] 60 ms: 1 us tick on 16-bit TIM3
uint32_t pwm_pulsewidth_us = 15;        // [FIX] >= 10 us after float truncation
uint32_t uTick             = 10;        // [us] per ICAP tick
uint32_t timer_arr         = 65536;

volatile uint32_t ovf_cnt  = 0;
volatile uint32_t cap_prev = 0;
volatile uint32_t cap_curr = 0;
volatile int      got_rise = 0;         // [FIX] falling edge valid only after a rising edge
volatile float    distance = 999.0f;    // [cm], 999 = no echo
volatile uint32_t us_new   = 0;         // +1 per new measurement

// =====================================================================
// USART2 output
// =====================================================================
void send2(const char* s){                     // PC only (debug)
    USART_write(USART2, (uint8_t*)s, strlen(s));
}
void send6(const char* s){                     // Bluetooth only
    USART_write(USART6, (uint8_t*)s, strlen(s));
}
void send_all(const char* s){                  // PC + Bluetooth (prompt, arrival, result)
    send2(s);
    send6(s);
}

void print_dist(const char* label, float d){
    char buf[60];
    int d10 = (int)(d * 10.0f);
    sprintf(buf, "%s %d.%d cm\r\n", label, d10 / 10, d10 % 10);
    send2(buf);
}

// =====================================================================
// Wheels
// =====================================================================
void wheel_init(Wheel_t *w, PinName_t *p){
    w->state = S0;
    for(int i = 0; i < 4; i++){
        w->pin[i] = p[i];
        GPIO_init(w->pin[i], OUTPUT);
        GPIO_otype(w->pin[i], PUSH_PULL);
        GPIO_ospeed(w->pin[i], SPEED_MEDIUM);       // HIGH_SPEED is 0x10 (bug) in ecGPIO2.h
        GPIO_write(w->pin[i], LOW);
    }
}
void wheel_step(Wheel_t *w, uint32_t dir){          // one full step, DIR_CW / DIR_CCW / DIR_HOLD
    if(dir == DIR_HOLD){                            // keep the present coils on (wheel brakes)
        for(int i = 0; i < 4; i++) GPIO_write(w->pin[i], FSM_FULL[w->state].out[i]);
        return;
    }
    w->state = FSM_FULL[w->state].next[dir];
    for(int i = 0; i < 4; i++) GPIO_write(w->pin[i], FSM_FULL[w->state].out[i]);
}
void stop_all(void){                                // coils off (no heat)
    for(int i = 0; i < 4; i++){ GPIO_write(motorL.pin[i], LOW); GPIO_write(motorR.pin[i], LOW); }
}

// =====================================================================
// Ultrasonic : front distance = median of N_SAMPLE new echoes
// =====================================================================
float measure_front(void){
    float v[N_SAMPLE];
    int n = 0;
    delay_ms(300);                              // let the car stop shaking
    uint32_t seen = us_new;
    uint32_t t0 = msTicks;
    while(n < N_SAMPLE && (msTicks - t0) < SAMPLE_TIMEOUT){
        if(us_new != seen){                     // [FIX] use only NEW echoes
            seen = us_new;
            v[n++] = distance;
            print_dist("  dist =", distance);
        }
    }
    if(n == 0){ send2("  no echo (check TRIG PC7 / ECHO PB6 / 5V)\r\n"); return 999.0f; }

    for(int i = 1; i < n; i++){                 // insertion sort -> median
        float k = v[i]; int j = i - 1;
        while(j >= 0 && v[j] > k){ v[j + 1] = v[j]; j--; }
        v[j + 1] = k;
    }
    return v[n / 2];
}

// =====================================================================
// Motion
// =====================================================================
void drive_steps(int steps, uint32_t dirL, uint32_t dirR, int step_ms){
    for(int i = 0; i < steps; i++){
        wheel_step(&motorL, dirL);
        wheel_step(&motorR, dirR);
        delay_ms(step_ms);
    }
}

// ----- IR -----
int ir_L(void){ return IR_SWAP ? color_R : color_L; }
int ir_R(void){ return IR_SWAP ? color_L : color_R; }
int on_L(void){ return LINE_IS_BLACK ? (ir_L() > LINE_TH) : (ir_L() < LINE_TH); }
int on_R(void){ return LINE_IS_BLACK ? (ir_R() > LINE_TH) : (ir_R() < LINE_TH); }

// One cell forward, FOLLOWING THE LINE. The steering rule is the same in both modes:
//   line under LEFT sensor only  -> line is on the left  -> slow/stop LEFT wheel (turn left)
//   line under RIGHT sensor only -> line is on the right -> slow/stop RIGHT wheel (turn right)
//   STRADDLE : both off = line between the sensors = straight, both on = cross line = straight
//   ON-LINE  : both on  = straight, both off = lost (straight + warning)
// Distance = average wheel steps, so turning on the line does not shorten the cell.
static uint32_t cm2steps(float cm){ return (uint32_t)(cm / (PI_F * WHEEL_DIA_CM) * STEPS_PER_REV + 0.5f); }

#if LINE_MODE == 1
// ===== WIDE white line, both sensors ON it =====
//   both white          -> straight
//   left black only     -> car slid LEFT off the line  -> line is on the right -> slow RIGHT wheel
//   right black only    -> car slid RIGHT off the line -> line is on the left  -> slow LEFT wheel
//   BOTH BLACK (4 steps)-> the line ended = next point reached -> roll ROLL_CM, stop
//   (both black before 50 % of a cell = gap/lost -> keep straight)
void forward_cell(int step_ms){
    uint32_t moves2 = 0, i = 0, side = 0, black = 0;
    uint32_t s_min = (uint32_t)(steps_per_cell * ARRIVE_MIN);
    uint32_t s_max = (uint32_t)(steps_per_cell * ARRIVE_MAX);
    char b[48];

    while(1){
        uint32_t s = moves2 / 2;                    // forward progress [steps]
        int L = on_L(), R = on_R();                 // 1 = white line under the sensor

        if(!L && !R){                               // ---- both black ----
            if(s >= s_min){
                if(++black >= ARRIVE_CONFIRM){
                    drive_steps(cm2steps(ROLL_CM), L_FWD, R_FWD, step_ms);   // wheels onto the point
                    sprintf(b, "  [LINE] end found at %lu%% of a cell\r\n", (unsigned long)(s * 100 / steps_per_cell));
                    send2(b);
                    return;
                }
            }
        } else black = 0;

        if(s >= s_max){ send2("  [LINE] no end found, stop\r\n"); return; }

        uint32_t dl = L_FWD, dr = R_FWD;
        if(s >= (uint32_t)(steps_per_cell * END_ZONE)){  // corner ahead: go straight, only wait for both black
            wheel_step(&motorL, dl);
            wheel_step(&motorR, dr);
            moves2 += 2;
            i++;
            delay_ms(step_ms);
            continue;
        }
        if(L != R) side++; else side = 0;
        int hold = (side >= SOFT_STEPS) || (i & 1);     // half speed first, then full stop
        int slowL = (L && !R), slowR = (!L && R);        // keep the wheel on the WHITE side slow
        if(STEER_SWAP){ int t = slowL; slowL = slowR; slowR = t; }
        if(slowL && hold) dl = DIR_HOLD;
        if(slowR && hold) dr = DIR_HOLD;

        wheel_step(&motorL, dl);
        wheel_step(&motorR, dr);
        moves2 += (dl != DIR_HOLD) + (dr != DIR_HOLD);
        i++;
        delay_ms(step_ms);
    }
}
#else
// ===== thin line between the sensors (previous version), distance by step count =====
void forward_cell(int step_ms){
    uint32_t moves2 = 0, i = 0, side = 0;
    uint32_t end_free = cm2steps(LINE_OFF_END_CM);
    uint32_t steer_until = ((uint32_t)steps_per_cell > end_free) ? steps_per_cell - end_free : 0;
    while(moves2 / 2 < (uint32_t)steps_per_cell){
        uint32_t dl = L_FWD, dr = R_FWD;
        if(moves2 / 2 < steer_until){
            int L = on_L(), R = on_R();
            if(L != R) side++; else side = 0;
            int hold = (side >= SOFT_STEPS) || (i & 1);
            int slowL = (L && !R), slowR = (!L && R);
            if(STEER_SWAP){ int t = slowL; slowL = slowR; slowR = t; }
            if(slowL && hold) dl = DIR_HOLD;
            if(slowR && hold) dr = DIR_HOLD;
        }
        wheel_step(&motorL, dl);
        wheel_step(&motorR, dr);
        moves2 += (dl != DIR_HOLD) + (dr != DIR_HOLD);
        i++;
        delay_ms(step_ms);
    }
}
#endif

// After a turn: swing a little until the line is where it should be.
#if LINE_MODE == 1
static int line_ok(void){ return on_L() && on_R(); }     // on-line: both sensors on the line
#else
static int line_ok(void){ return !on_L() && !on_R(); }   // straddle: line between the sensors
#endif
static void swing_left(void) { wheel_step(&motorL, L_BACK); wheel_step(&motorR, R_FWD);  delay_ms(STEP_MS); }
static void swing_right(void){ wheel_step(&motorL, L_FWD);  wheel_step(&motorR, R_BACK); delay_ms(STEP_MS); }

void align_line(void){
    int n = 0;
#if LINE_MODE == 1
    if(line_ok()) return;
    while(on_L() && !on_R() && n < ALIGN_MAX){ swing_left();  n++; }   // line on the left side
    while(on_R() && !on_L() && n < ALIGN_MAX){ swing_right(); n++; }
    if(line_ok()) return;
    for(n = 0; n < ALIGN_MAX && !line_ok(); n++) swing_left();         // sweep left
    if(line_ok()) return;
    for(n = 0; n < 2 * ALIGN_MAX && !line_ok(); n++) swing_right();    // then right
    if(!line_ok()){
        for(n = 0; n < ALIGN_MAX; n++) swing_left();                   // back to the turn angle
        send2("  [LINE] not found after turn\r\n");
    }
#else
    // STRADDLE centering after a turn ("both off" can mean centered OR lost, so measure it):
    //  1) if a sensor is on the line, turn toward it until it leaves (line moves to the middle)
    //  2) swing LEFT until the RIGHT sensor touches the line  (edge 1)
    //  3) swing RIGHT until the LEFT sensor touches the line  (edge 2), counting steps
    //  4) swing back LEFT by half of that count -> line exactly between the sensors
    //  if edge 1 is not found to the left, look to the right first (mirror)
    char b[60];
    while(on_L() && !on_R() && n < ALIGN_MAX){ swing_left();  n++; }
    while(on_R() && !on_L() && n < ALIGN_MAX){ swing_right(); n++; }

    int k = 0;
    while(!on_R() && k < ALIGN_MAX){ swing_left(); k++; }          // 2) look left
    if(on_R()){
        while(on_R() && k > -ALIGN_MAX){ swing_right(); k--; }    // leave edge 1
        int w = 0;
        while(!on_L() && w < 2 * ALIGN_MAX){ swing_right(); w++; } // 3) to edge 2
        if(on_L()){
            for(int i = 0; i < w / 2; i++) swing_left();          // 4) back to the middle
            sprintf(b, "  [LINE] centered (width %d steps)\r\n", w);
            send2(b);
            return;
        }
        for(int i = 0; i < w; i++) swing_left();                  // edge 2 missing: undo
    }
    else{
        for(int i = 0; i < k; i++) swing_right();                 // back to the start angle
        k = 0;
        while(!on_L() && k < ALIGN_MAX){ swing_right(); k++; }    // mirror: look right first
        if(on_L()){
            while(on_L() && k > -ALIGN_MAX){ swing_left(); k--; }
            int w = 0;
            while(!on_R() && w < 2 * ALIGN_MAX){ swing_left(); w++; }
            if(on_R()){
                for(int i = 0; i < w / 2; i++) swing_right();
                sprintf(b, "  [LINE] centered (width %d steps)\r\n", w);
                send2(b);
                return;
            }
            for(int i = 0; i < w; i++) swing_right();
        }
        else for(int i = 0; i < k; i++) swing_left();             // nothing: back to start
    }
    send2("  [LINE] not found after turn\r\n");
#endif
}

void turn_right(void){                              // left forward, right backward
    drive_steps(STEPS_TURN_R, L_FWD, R_BACK, STEP_MS);     // fixed 90 deg
    heading = (heading + 1) % 4;
    if(ALIGN_AFTER_TURN) align_line();
}
void turn_back(void){                               // 180 deg in one spin (right)
    drive_steps(STEPS_TURN_180, L_FWD, R_BACK, STEP_MS);
    heading = (heading + 2) % 4;
    if(ALIGN_AFTER_UTURN) align_line();             // a 180 error is twice a 90 error: fix it here
}
void turn_left(void){                               // left backward, right forward
    drive_steps(STEPS_TURN_L, L_BACK, R_FWD, STEP_MS);     // fixed 90 deg
    heading = (heading + 3) % 4;
    if(ALIGN_AFTER_TURN) align_line();
}

// turn toward the neighbour cell, then one cell forward
void move_to(Point_t to, int step_ms){
    int dx = to.x - pos.x;
    int dy = to.y - pos.y;
    int target;

    if     (dy ==  1) target = 0;   // +y
    else if(dx ==  1) target = 1;   // +x
    else if(dy == -1) target = 2;   // -y
    else              target = 3;   // -x

    int diff = (target - heading + 4) % 4;
    if     (diff == 1) turn_right();
    else if(diff == 3) turn_left();
    else if(diff == 2){ turn_right(); turn_right(); }

    forward_cell(step_ms);
    stop_all();
    pos = to;

    char buf[30];
    sprintf(buf, "-> (%d,%d)\r\n", pos.x, pos.y);
    send2(buf);
    delay_ms(300);
}

// run waypoints; push_last = 1 : last cell slowly (pushing)
void run_path(const Point_t* wp, int n, int push_last){
    for(int i = 0; i < n; i++){
        int last = (i == n - 1);
        move_to(wp[i], (last && push_last) ? STEP_MS_PUSH : STEP_MS);
    }
}

// =====================================================================
// Path planning on the 2x2 grid (from the CURRENT cell + heading)
//   state = cell (x + 2y) x heading (0 +y, 1 +x, 2 -y, 3 -x) = 16 states
//   cost  : move 10, 90 deg turn 4, 180 deg turn 8 -> fewest moves, then fewest turns
// =====================================================================
#define NC      4
#define INF_C   10000
enum {A_NONE, A_DONE, A_GO, A_LEFT, A_RIGHT, A_UTURN};
static const int DXH[4] = {0, 1, 0, -1};
static const int DYH[4] = {1, 0, -1, 0};
int  V[NC][4];
int  ACT[NC][4];
int  blocked[NC];                           // 1 = obstacle seen in this cell (this command)
int  checked[NC];                           // 1 = already looked at (this command)

static int cell_of(int x, int y){ return x + 2 * y; }
static int nb(int c, int h){                // neighbour cell in heading h, -1 = outside
    int x = c % 2 + DXH[h], y = c / 2 + DYH[h];
    if(x < 0 || x > 1 || y < 0 || y > 1) return -1;
    return cell_of(x, y);
}

// term[c][h] = 0 for goal states; cells in no_go[] cannot be entered
void plan(int term[NC][4], const int no_go[NC]){
    for(int c = 0; c < NC; c++) for(int h = 0; h < 4; h++){
        V[c][h]   = term[c][h];
        ACT[c][h] = (term[c][h] < INF_C) ? A_DONE : A_NONE;
    }
    for(int it = 0; it < 30; it++){
        int changed = 0;
        for(int c = 0; c < NC; c++) for(int h = 0; h < 4; h++){
            int best = V[c][h], ba = ACT[c][h], v;
            int n = nb(c, h);
            if(n >= 0 && !no_go[n] && V[n][h] < INF_C && (v = 10 + V[n][h]) < best){ best = v; ba = A_GO; }
            if(V[c][(h + 3) % 4] < INF_C && (v = 4 + V[c][(h + 3) % 4]) < best){ best = v; ba = A_LEFT; }
            if(V[c][(h + 1) % 4] < INF_C && (v = 4 + V[c][(h + 1) % 4]) < best){ best = v; ba = A_RIGHT; }
            if(V[c][(h + 2) % 4] < INF_C && (v = 7 + V[c][(h + 2) % 4]) < best){ best = v; ba = A_UTURN; }   // 7 < 4+4: one spin, not two
            if(best < V[c][h]){ V[c][h] = best; ACT[c][h] = ba; changed = 1; }
        }
        if(!changed) break;
    }
}

// face = -1 : any heading at the target,  0~3 : must end looking that way (N E S W)
// returns 1 when standing on the target (with the heading)
int go_target(int tx, int ty, int face){
    char buf[64];
    int T = cell_of(tx, ty);
    sprintf(buf, "\r\nTarget (%d,%d)%s%c  from (%d,%d) heading %c\r\n", tx, ty,
            face < 0 ? "" : " facing ", face < 0 ? ' ' : "NESW"[face], pos.x, pos.y, "NESW"[heading]);
    send_all(buf);
    if(tx > 1 || ty > 1){ send_all("Invalid target (00 01 10 11)\r\n"); return 0; }

    for(int c = 0; c < NC; c++){ blocked[c] = 0; checked[c] = 0; }
    checked[cell_of(pos.x, pos.y)] = 1;        // we are standing here
    int push = 0, approach = -1;                // push mode: target blocked

    for(int guard = 0; guard < 20; guard++){
        int C = cell_of(pos.x, pos.y);
        if(C == T && (face < 0 || heading == face)){            // ===== ARRIVED : PC + BT =====
            sprintf(buf, "ARRIVED at (%d,%d) heading %c\r\n", pos.x, pos.y, "NESW"[heading]);
            send_all(buf);
            return 1;
        }

        // ----- goal -----
        int term[NC][4], no_go[NC];
        for(int c = 0; c < NC; c++){ no_go[c] = blocked[c]; for(int h = 0; h < 4; h++) term[c][h] = INF_C; }
        if(!push){
            for(int h = 0; h < 4; h++)                              // reach the target
                if(face < 0 || h == face) term[T][h] = 0;           // (with the wanted heading)
        }else{
            no_go[T] = 1;                                           // do not drive in normally
            for(int h = 0; h < 4; h++) if(nb(approach, h) == T) term[approach][h] = 0;   // face the target
        }
        plan(term, no_go);
        if(V[C][heading] >= INF_C){ send_all("FAIL : no path\r\n"); return 0; }

        int a = ACT[C][heading];
        if(a == A_LEFT)        turn_left();
        else if(a == A_RIGHT)  turn_right();
        else if(a == A_UTURN)  turn_back();
        else if(a == A_DONE && push){                               // at the approach cell, facing T
            send2("Push into the target\r\n");
            move_to((Point_t){tx, ty}, STEP_MS_PUSH);
            push = 0;                                               // now on T: maybe turn to 'face'
            continue;
        }
        else if(a == A_GO){
            int n = nb(C, heading);
            Point_t np = { n % 2, n / 2 };
            if(!checked[n]){                                        // look before driving in
                sprintf(buf, "Check (%d,%d)\r\n", np.x, np.y);
                send2(buf);
                float d = measure_front();
                print_dist("  median =", d);
                checked[n] = 1;
                if(d < DETECT_CM){
                    blocked[n] = 1;
                    sprintf(buf, "Object at (%d,%d)\r\n", np.x, np.y);
                    send2(buf);
                    if(n == T){                                     // target itself is blocked
                        push = 1;
                        approach = -1;
                        for(int h = 0; h < 4; h++){                 // its other neighbour
                            int m = nb(T, h);
                            if(m >= 0 && m != C && !blocked[m]) approach = m;
                        }
                        if(approach < 0) approach = C;              // none: push from here
                        sprintf(buf, "Detour, push in from (%d,%d)\r\n", approach % 2, approach / 2);
                        send2(buf);
                    }
                    continue;                                       // re-plan
                }
            }
            move_to(np, STEP_MS);
        }
        else { send_all("FAIL : planner error\r\n"); return 0; }
    }
    send_all("FAIL : gave up (too many steps)\r\n");
    return 0;
}

// Problem at a parked car (gantry stall sx,sy): go next to it, look at it, "solve"
void go_stall(int sx, int sy){
    char buf[64];
    for(int i = 0; i < N_STALLS; i++){
        if(STALLS[i].sx == sx && STALLS[i].sy == sy){
            sprintf(buf, "\r\n=== Problem at stall (%d,%d) ===\r\n", sx, sy);
            send_all(buf);
            if(go_target(STALLS[i].nx, STALLS[i].ny, STALLS[i].face)){
                sprintf(buf, "ARRIVED at stall (%d,%d) : SOLVING\r\n", sx, sy);
                send_all(buf);
                for(uint32_t t = 0; t < SOLVE_MS; t += 250){        // solve action (LED for now)
                    GPIO_write(SOLVE_LED, HIGH); delay_ms(125);
                    GPIO_write(SOLVE_LED, LOW);  delay_ms(125);
                }
                sprintf(buf, "SOLVED stall (%d,%d)\r\n", sx, sy);
                send_all(buf);
            }
            return;
        }
    }
    sprintf(buf, "\r\nStall (%d,%d) cannot be served (use 02 12 21 20)\r\n", sx, sy);
    send_all(buf);
}

// =====================================================================
// TEST keys (one motion each, to find which part goes wrong)
//   q : 1 cell straight, NO line      -> forward direction + cell length
//   w : 1 cell WITH line tracking     -> steering
//   a : turn left 90 (no align)       z : turn left 90 + align
//   d : turn right 90 (no align)      x : turn right 90 + align
//   i : IR values 10 times (0.3 s)
// =====================================================================
void run_test(char c){
    char b[64];
    switch(c){
        case 'q': send2("[T] 1 cell straight (no line)\r\n");
                  drive_steps(steps_per_cell, L_FWD, R_FWD, STEP_MS); break;
        case 'w': send2("[T] 1 cell with line tracking\r\n");
                  forward_cell(STEP_MS); break;
        case 'a': send2("[T] left 90 (raw)\r\n");
                  drive_steps(STEPS_TURN_L, L_BACK, R_FWD, STEP_MS); break;
        case 'd': send2("[T] right 90 (raw)\r\n");
                  drive_steps(STEPS_TURN_R, L_FWD, R_BACK, STEP_MS); break;
        case 'z': send2("[T] left 90 + align\r\n");  turn_left();  break;
        case 'u': send2("[T] U-turn 180 (raw)\r\n");
                  drive_steps(STEPS_TURN_180, L_FWD, R_BACK, STEP_MS); break;
        case 'x': send2("[T] right 90 + align\r\n"); turn_right(); break;
        case 'i':
            for(int k = 0; k < 10; k++){
                sprintf(b, "[T] IR L=%3d%% R=%3d%%  line L=%d R=%d\r\n", ir_L(), ir_R(), on_L(), on_R());
                send2(b);
                delay_ms(300);
            }
            break;
    }
    stop_all();
    send2("[T] done\r\n");
}

// =====================================================================
// Setup / Main
// =====================================================================
void setup(void){
    RCC_PLL_init();                             // 84 MHz
    SysTick_init();                             // delay_ms, msTicks
    USART2_init();                              // PC 9600, RX interrupt
    USART6_init();                              // Bluetooth (PA11 TX / PA12 RX), RX interrupt

    wheel_init(&motorL, pinL);
    wheel_init(&motorR, pinR);
    GPIO_init(SOLVE_LED, OUTPUT);  GPIO_write(SOLVE_LED, LOW);

    // Ultrasonic TRIG : 15 us pulse every 60 ms
    PWM_init(PWM_PIN, pwm_period_ms);
    PWM_pulsewidth_us(PWM_PIN, pwm_pulsewidth_us);

    // Ultrasonic ECHO : IC1 rising, IC2 falling on the same pin (TI1)
    __disable_irq();                            // [FIX] 1 us update IRQ until ICAP_tick()
    ICAP_init(ICAP_PIN, IC_RISE);
    ICAP_ICn_init(ICAP_PIN, IC_FALL, IC_2);
    ICAP_tick(ICAP_PIN, uTick);
    timer_arr = TIM4->ARR + 1;
    TIM4->SR = 0;
    __enable_irq();

    // IR line sensors : injected sequence R, L, TIM5 trigger every 5 ms (fast enough for steering)
    JADC_init(PIN_IR_RIGHT);
    JADC_init(PIN_IR_LEFT);
    PinName_t seq[2] = {PIN_IR_RIGHT, PIN_IR_LEFT};
    JADC_sequence(seq, 2);
    JADC_trigger_init(TIM5, 1, ADC_RISE);        // [FIX] 5 ms -> 1 ms : IR read every 1 ms

    steps_per_cell = (int)(CELL_CM / (PI_F * WHEEL_DIA_CM) * STEPS_PER_REV + 0.5f);
}

int main(void){
    setup();

    pos.x = 0; pos.y = 0; heading = 0;         // power on: car at (0,0) facing (0,1)
    send_all("\r\nStart: car at (0,0) facing (0,1). 'o' = reset to this pose.\r\n");

    while(1){
        in_cnt = 0; in_ready = 0; in_stall = 0;
        char ib[80];
        sprintf(ib, "\r\nNow at (%d,%d) heading %c.  Node 00~11, or p+stall (p02 p12 p21 p20): ",
                pos.x, pos.y, "NESW"[heading]);
        send_all(ib);

        while(!in_ready){
            if(test_cmd){
                char c = test_cmd; test_cmd = 0;
                if(c == 'o'){                        // car put back by hand
                    pos.x = 0; pos.y = 0; heading = 0;
                    send_all("\r\npose reset: (0,0) facing (0,1)\r\n");
                }
                else{
                    run_test(c);                     // test moves change the pose -> reset after
                    send2("  (after a test move, put the car at (0,0) and press 'o')\r\n");
                }
            }
            delay_ms(5);
        }

        if(in_stall) go_stall(in_buf[0], in_buf[1]);        // p + gantry stall
        else         go_target(in_buf[0], in_buf[1], -1);   // 2x2 node
        stop_all();
    }
}

// =====================================================================
// ISR
// =====================================================================
// Same parser for PC (USART2) and Bluetooth (USART6)
// "1,1" / "11" / "1 1" / "p12" all work : 2 digits = done
// (no send() inside the ISR : USART_write blocks)
static void rx_char(char c){
    if(c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if(in_ready) return;                        // busy driving : ignore
    if(c=='q'||c=='w'||c=='a'||c=='d'||c=='z'||c=='x'||c=='i'||c=='o'||c=='u'){ test_cmd = c; return; }
    if(c == 'p' && in_cnt == 0){ in_stall = 1; return; }   // next 2 digits = stall
    if(c >= '0' && c <= '9'){
        in_buf[in_cnt++] = c - '0';
        if(in_cnt == 2) in_ready = 1;
    }
}

void USART2_IRQHandler(void){                   // PC
    if(is_USART_RXNE(USART2)){
        rx_char(USART_read(USART2));            // reading DR clears RXNE
    }
}

void USART6_IRQHandler(void){                   // Bluetooth
    if(is_USART_RXNE(USART6)){
        rx_char(USART_read(USART6));            // reading DR clears RXNE
    }
}

void ADC_IRQHandler(void){
    if(!is_ADC_JEOC()) return;
    raw_R = JADC_read(1);                       // [FIX] no filter: newest value only (no lag)
    raw_L = JADC_read(2);
    color_R = raw_R * 100 / 4095;
    color_L = raw_L * 100 / 4095;
    clear_ADC_JEOC();
}

void TIM4_IRQHandler(void){
    if(is_UIF(TIM4)){ ovf_cnt++; clear_UIF(TIM4); }
    if(is_CCIF(TIM4, IC_1)){                    // rising edge = echo start
        cap_prev = ICAP_read(ICAP_PIN, IC_1);
        ovf_cnt  = 0;
        got_rise = 1;
        clear_CCIF(TIM4, IC_1);
    }
    if(is_CCIF(TIM4, IC_2)){                    // falling edge = echo end
        cap_curr = ICAP_read(ICAP_PIN, IC_2);
        if(got_rise){
            int32_t c = (int32_t)(cap_curr - cap_prev) + (int32_t)(ovf_cnt * timer_arr);
            if(c > 0){
                float t = (float)c * uTick;                 // [us]
                if(t > 116.0f && t < 23200.0f){ distance = t / 58.0f; us_new++; }   // 2~400 cm
                else if(t >= 23200.0f)        { distance = 999.0f;    us_new++; }   // no echo
            }
            got_rise = 0;
        }
        clear_CCIF(TIM4, IC_2);
    }
}