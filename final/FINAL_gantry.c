/*----------------------------------------------------------------\
@ Embedded Controller - Final Project : ceiling XY gantry (grid move + keyboard jog)
Board/Framework  : Nucleo-F411RE + CNC Shield V3 (A4988, FULL step: no MS jumpers), PlatformIO framework = cmsis
Description      : PC keyboard (USART2, USB serial 9600)
                   "12"  -> move the sensor to grid (1,2)   (col 0~2 horizontal, row 0~2 vertical)
                   w/s/a/d jog, x stop, every STEP pulse is counted -> position is known
                   - vertical  : Y motor (X driver removed: USE_X_AXIS 0)
                   - horizontal: Z motor
                   Power on with the sensor over (0,0)  (or jog there and press 'o')
/----------------------------------------------------------------*/
#include "ecSTM32F4v2.h"
#include "ecDHT11.h"
#include "ecI2C2.h"                 // I2C1 + LCD_xxx()
#include <stdio.h>                  // snprintf                // (include guard: safe even if ecSTM32F4v2.h already has it)
#include <stdlib.h>                 // labs()

// =================================================================
// SENSORS on the gantry carriage
//   PIN       Nucleo  CNC shield header      note
//   PC7  D9   TRIG    "X-/X+" end-stop pins   plain GPIO pulse (TIM3 is used by Z_STEP!)
//   PB6  D10  ECHO    "Y-/Y+" end-stop pins   TIM4_CH1 input capture (5 V tolerant)
//   PA0  A0   MQ      "Abort"                 ADC1_IN0
//   PA1  A1   RAIN    "Hold"                  ADC1_IN1 (rain-drop sensor, analog AO)
//   PB7       DHT11   Morpho CN7-21           not on the shield
//   PB8       LCD SCL Morpho CN10-3 (D15)     I2C1, LCD 16x2 with PCF8574 backpack (addr 0x27)
//   PB9       LCD SDA Morpho CN10-5 (D14)
//   PA11      BT TXD  Morpho CN10-14          USART6 TX -> Bluetooth RXD   (link to the SOLVER car)
//   PA12      BT RXD  Morpho CN10-12          USART6 RX <- Bluetooth TXD
// =================================================================

// ---------------- Bluetooth link to the solver (USART6, 9600) ----------------
// gantry -> solver : "F12\n"  fire at stall (1,2)   (sent every 2 s until the solver answers)
// solver -> gantry : "A12\n"  accepted, on the way
//                    "D12\n"  done (solved)  -> gantry clears the alarm and resumes the patrol
//                    "X12\n"  cannot serve this stall (e.g. 22)
#define BT_RETRY_MS     2000
volatile char bt_msg[4];            // last complete message from the solver
volatile int  bt_new = 0;
int  bt_acked = 0;                  // solver answered for the present alarm
void bt_send(const char *s){ USART_write(USART6, (uint8_t *)s, strlen(s)); }
#define PIN_DHT     PB_7
#define PIN_MQ      PA_0
#define PIN_MOIST   PA_1
#define ICAP_PIN    PB_6
#define TRIG_PIN    PC_7

#define DHT_FAULT       3
#define TRIG_PERIOD_MS  60          // HC-SR04 minimum cycle
#define TRIG_US         15          // >= 10 us
#define DHT_PERIOD_MS   3000        // DHT11 needs >= 2 s
#define SENS_PRINT_MS   1000

// fire : gas (CO2/MQ) sensor value over FIRE_MQ -> fire at the nearest cell
#define USE_REAL_SENSOR 1           // 0: keyboard test (f12) only, 1: also the gas sensor
#define GAS_AT_CELL     1           // 1: check gas only while stopped on a cell (lighter test)
                                    // 0: check gas all the time, also while moving
#define FIRE_MQ         400         // fire when MQ > 400 (ADC 0~4095)
#define FIRE_REARM      50          // after 'c', detect again only when MQ < FIRE_MQ - 50
#define ADC_PERIOD_MS   25          // MQ / moisture sampling period (was 125 ms)
#define FIRE_CONFIRM_MS 200         // MQ must stay over FIRE_MQ this long (motor noise spikes ignored)
#define FIRE_CONFIRM    (FIRE_CONFIRM_MS / ADC_PERIOD_MS)   // = 8 samples

// parking : ultrasonic looks down, a car under the sensor is close
#define CAR_CM          9.0f        // distance <= 9 cm -> car
#define JUDGE_MS        1500        // stay on each cell this long: car (ultrasonic) + gas check
#define JUDGE_SETTLE_MS 150         // ignore echoes right after stopping (vibration)
#define JUDGE_MIN_N     3           // need at least 3 echoes to decide
#define LCD_MS          1000        // LCD refresh

// weather on the LCD : Rainy (rain sensor wet) > Cloudy (dry, humidity >= 70 %) > Sunny
// This rain sensor: the value goes UP when wet. Check the [S] "rain" value (dry / wet) and edit.
#define RAIN_ON         1000        // rain above this   (measured: dry < 100, wet > 2000)
#define RAIN_OFF        500         // dry again only below this (hysteresis: no flicker)
#define CLOUDY_HUM      70          // [%RH]
enum {W_SUNNY, W_CLOUDY, W_RAINY};
int      weather = W_SUNNY;
int      raining = 0;

volatile uint32_t temp = 0, hum = 0;
volatile uint32_t MQ = 0, moist = 0;     // MQ = filtered gas, moist = filtered rain sensor (higher = wetter)
volatile uint32_t MQ_raw = 0;             // last raw sample
volatile uint32_t MQ_peak = 0;            // highest filtered MQ since the last [S] print
volatile int      mq_over = 0;            // samples in a row over FIRE_MQ
uint32_t          mq_trig = 0;            // MQ value that caused the alarm
volatile int      dhtFail = 0;

uint32_t uTick = 10;                // ICAP tick 10 us
uint32_t timer_arr = 65536;
volatile uint32_t ovf_cnt = 0, cap_prev = 0, cap_curr = 0, counts = 0;
volatile int      got_rise = 0;
volatile float    timeInterval = 0; // [us]
volatile float    distance = 0;     // [cm] (999 = nothing in range)
volatile uint32_t us_new = 0;       // +1 per new measurement (for the cell judgement)
int8_t   occ[3][3] = {{-1,-1,-1},{-1,-1,-1},{-1,-1,-1}};  // occ[col][row]: -1 unknown, 0 empty, 1 car
int      fire_armed = 1;            // gas alarm enabled
int      alarm_src  = 0;            // 0: keyboard test cell, 1: gas sensor
int      last_c = 0, last_r = 0;    // target of the last grid move
int      judge_on = 0;              // 1 while judging the cell under the sensor
int      car_count(void);
void     lcd_update(void);
volatile int      sens_print = 1;   // 'v' toggles the 1 s sensor print

void sensors_init(void);
void sensors_task(void);
void read_dht(void);

// ---------------- CNC Shield V3 pins ----------------
#define EN      PA_9        // D8 : drivers enable, LOW = ON
#define X_STEP  PA_10       // D2 : TIM1_CH3
#define X_DIR   PB_4        // D5
#define Y_STEP  PB_3        // D3 : TIM2_CH2
#define Y_DIR   PB_10       // D6
#define Z_STEP  PB_5        // D4 : TIM3_CH2
#define Z_DIR   PA_8        // D7

// ---------------- direction (swap here if an axis goes the wrong way) ----------------
#define USE_X_AXIS 0         // 0: X driver removed -> vertical runs on the Y driver only
                            // 1: X + Y together (opposite DIR) when a spare driver is fitted
#define UP_X    HIGH        // vertical + (toward row 2) : X and Y opposite
#define UP_Y    HIGH
#define RIGHT_Z LOW         // horizontal + (toward col 2)  (checked on the gantry)

// ---------------- mechanics ----------------
// steps per mm x100 (fine calibration): GT2 20T = 40 mm/rev
//   full step 200/rev -> 5.00 /mm = 500   |  1/2 -> 1000  |  1/4 -> 2000  |  1/8 -> 4000  |  1/16 -> 8000
//   calibrate: new = old x commanded_mm / measured_mm   (e.g. 500 x 130 / 125 = 520)
#define SPMM_X100       500
#define GRID_H_MM       130         // column spacing (horizontal)
#define GRID_V_MM       120         // row spacing (vertical)
#define MARGIN_MM       20          // jog allowed this far outside the grid (edit to the frame)
#define MM2ST(mm)       ((int32_t)(mm) * SPMM_X100 / 100)

// soft limits [steps] from (0,0)
#define H_MIN   MM2ST(-MARGIN_MM)
#define H_MAX   MM2ST(2 * GRID_H_MM + MARGIN_MM)
#define V_MIN   MM2ST(-MARGIN_MM)
#define V_MAX   MM2ST(2 * GRID_V_MM + MARGIN_MM)

// ---------------- speed : STEP period [us] ----------------
#define P_START     8000            // start/stop period (125 steps/s = 25 mm/s)
#define RAMP_STEPS  100             // 20 mm (100 full steps) from P_START to P_RUN
static const uint32_t P_RUN[] = {8000, 4000};                // + / - : 25 mm/s (slow) / 50 mm/s (fast)
#define N_SPD       (int)(sizeof(P_RUN) / sizeof(P_RUN[0]))  // add values above for more + / - levels
volatile int spd = 0;

// ---------------- patrol mode ('r') ----------------
// start at (0,0), then visit every cell: 02 12 22 21 20 10 00 01 11 -> 02 ... (repeat)
static const int8_t PATROL[][2] = { {0,2}, {1,2}, {2,2}, {2,1}, {2,0},
                                    {1,0}, {0,0}, {0,1}, {1,1} };              // {col,row}
#define N_PATROL        (int)(sizeof(PATROL) / sizeof(PATROL[0]))
#define PATROL_WAIT_MS  200         // extra wait after the cell check (JUDGE_MS) before moving on
volatile int cmd_patrol = 0;        // 'r' toggles
int patrol_on  = 0;
int patrol_idx = 0;
int patrol_resume = 0;              // 1 = go back to the current patrol target (after a heat alarm)

// ---------------- heat detection (TEST: heat cells typed on the keyboard) ----------------
// "f12" -> heat at (1,2).  When the sensor passes within DETECT_MM of a heat cell,
// the gantry stops, moves onto that cell and shows HEAT DETECTED.  'c' clears and resumes.
// Later: replace heat_check() with the real heat sensor reading.
#define DETECT_MM       40          // simulated sensor range [mm]
#define ALARM_PRINT_MS  2000        // repeat the alarm message
volatile uint8_t heat[3][3];        // heat[col][row] = 1 : heat source placed (test input)
volatile int cmd_heat = 0, heat_c = 0, heat_r = 0;
volatile int cmd_clear = 0, cmd_map = 0;
enum {AL_NONE, AL_STOPPING, AL_GOTO, AL_HOLD};
int alarm_st = AL_NONE;
int alarm_c = 0, alarm_r = 0;

// ---------------- idle release (less noise/heat) ----------------
// After a move, keep holding for IDLE_MS (motor settles), then switch the drivers off.
// The gantry hangs flat, so nothing pulls it while released. Drivers turn back on before the next move.
#define IDLE_RELEASE    1           // 1: drivers off while idle (less heat - a driver already burned)
#define IDLE_MS         300
extern volatile int motor_on;
volatile int released = 0;          // 1 = drivers off because idle (position still valid)
static void wake_drivers(void){
    if(released && motor_on){
        GPIO_write(EN, LOW);        // coils on again
        delay_ms(20);               // let the rotor settle before the first pulse
        released = 0;
    }
}

// ---------------- axis ----------------
typedef struct {
    PinName_t step, dir;
    TIM_TypeDef *T;                 // timer of the STEP pin
    int ch;                         // its channel
    volatile int32_t target;        // pulses to send
    volatile int32_t done;          // pulses sent
    volatile int8_t  sgn;           // +1 / -1 (position direction)
    volatile uint8_t busy;
} Axis_t;

Axis_t AX = {.step = X_STEP, .dir = X_DIR};
Axis_t AY = {.step = Y_STEP, .dir = Y_DIR};
Axis_t AZ = {.step = Z_STEP, .dir = Z_DIR};

volatile int32_t v_pos = 0;         // vertical position [steps], counted on X
volatile int32_t h_pos = 0;         // horizontal position [steps]
volatile int pos_valid = 1;         // 0 after 'e' (motors free): press 'o' at (0,0)
volatile int motor_on = 1;

// ---------------- keyboard commands (set in ISR, done in main) ----------------
volatile int  cmd_goto = 0, goto_c = 0, goto_r = 0;
volatile int  cmd_jog  = 0;  volatile char jog_key = 0;
volatile int  cmd_stop = 0, cmd_zero = 0, cmd_print = 0, cmd_free = 0, cmd_help = 0, cmd_speed = 0;
volatile int  moving_goto = 0;      // 1 while a grid move runs (to print "ARRIVED")

// ---------------- prototypes ----------------
void setup(void);
void axis_init(Axis_t *a);
void set_ocm(Axis_t *a, uint32_t mode);
void axis_start(Axis_t *a, int32_t steps, int level_plus, int level_minus);
void axis_stop(Axis_t *a);
void axis_isr(Axis_t *a);
void move_v(int32_t steps);
void move_h(int32_t steps);
void print_pos(void);
int  start_goto(int c, int r);
int  heat_check(int *c, int *r);
void print_map(void);
void print_help(void);
int  busy(void){ return AX.busy || AY.busy || AZ.busy; }

// =================================================================
int main(void){
    setup();
    print_help();
    print_pos();

    while(1){
        sensors_task();                             // TRIG pulse, DHT11, sensor print

        if(cmd_stop){                               // x / space
            cmd_stop = 0;
            axis_stop(&AX); axis_stop(&AY); axis_stop(&AZ);
            moving_goto = 0;
            if(patrol_on){ patrol_on = 0; printf("PATROL OFF\r\n"); }
            if(alarm_st == AL_STOPPING || alarm_st == AL_GOTO) alarm_st = AL_NONE;
            printf("STOP\r\n");
        }
        if(cmd_goto){                               // "12" -> (1,2)
            cmd_goto = 0;
            if(patrol_on){ patrol_on = 0; printf("PATROL OFF\r\n"); }
            if(busy()) printf("busy: press x first\r\n");
            else start_goto(goto_c, goto_r);
        }
        if(cmd_jog){                                // w a s d : run to the soft limit until x
            cmd_jog = 0;
            if(patrol_on){ patrol_on = 0; printf("PATROL OFF\r\n"); }
            if(busy()) printf("busy: press x first\r\n");
            else{
                wake_drivers();
                if(jog_key == 'w') move_v(V_MAX - v_pos);
                if(jog_key == 's') move_v(V_MIN - v_pos);
                if(jog_key == 'd') move_h(H_MAX - h_pos);
                if(jog_key == 'a') move_h(H_MIN - h_pos);
            }
        }
        if(cmd_zero){                               // o : here = (0,0)
            cmd_zero = 0;
            if(busy()) printf("busy: press x first\r\n");
            else{ v_pos = 0; h_pos = 0; pos_valid = 1; printf("ZERO set\r\n"); print_pos(); }
        }
        if(cmd_free){                               // e : motors ON / FREE
            cmd_free = 0;
            axis_stop(&AX); axis_stop(&AY); axis_stop(&AZ);
            if(patrol_on){ patrol_on = 0; printf("PATROL OFF\r\n"); }
            while(busy());
            motor_on = !motor_on;
            released = 0;
            GPIO_write(EN, motor_on ? LOW : HIGH);
            if(!motor_on) pos_valid = 0;            // can be pushed by hand -> position lost
            printf(motor_on ? "MOTORS ON (press 'o' at (0,0))\r\n" : "MOTORS FREE\r\n");
        }
        if(cmd_speed){ cmd_speed = 0; printf("speed %d : %lu us/step\r\n", spd + 1, (unsigned long)P_RUN[spd]); }
        if(cmd_print){ cmd_print = 0; print_pos(); }
        if(cmd_help) { cmd_help = 0;  print_help(); }

        if(cmd_patrol){                             // r : patrol ON / OFF
            cmd_patrol = 0;
            if(patrol_on){
                patrol_on = 0;
                axis_stop(&AX); axis_stop(&AY); axis_stop(&AZ);
                printf("PATROL OFF\r\n");
            }
            else if(!pos_valid) printf("position unknown: put sensor on (0,0) and press 'o'\r\n");
            else if(busy())     printf("busy: press x first\r\n");
            else if(alarm_st != AL_NONE) printf("alarm active: press c first\r\n");
            else{
                patrol_on = 1;
                patrol_idx = 0;
                printf("PATROL ON : 02 12 22 21 20 10 00 01 11 (repeat), x = stop\r\n");
                start_goto(PATROL[0][0], PATROL[0][1]);
            }
        }
        static uint32_t t_arrive = 0;               // patrol: wait at each point, then next
        if(patrol_on && !busy() && alarm_st == AL_NONE && patrol_resume){
            patrol_resume = 0;                      // continue to the target we were heading to
            start_goto(PATROL[patrol_idx][0], PATROL[patrol_idx][1]);
        }
        else if(patrol_on && !busy() && alarm_st == AL_NONE && !judge_on){
            if(t_arrive == 0) t_arrive = msTicks;
            if(msTicks - t_arrive >= PATROL_WAIT_MS){
                t_arrive = 0;
                patrol_idx = (patrol_idx + 1) % N_PATROL;
                start_goto(PATROL[patrol_idx][0], PATROL[patrol_idx][1]);
            }
        }
        else t_arrive = 0;

        // ---------- heat: test input / clear / map ----------
        if(cmd_heat){
            cmd_heat = 0;
            heat[heat_c][heat_r] = 1;
            printf("[TEST] heat placed at (%d,%d)\r\n", heat_c, heat_r);
            print_map();
        }
        if(cmd_map){ cmd_map = 0; print_map(); }
        if(cmd_clear){                              // c : clear the alarm (or all heat) and resume
            cmd_clear = 0;
            if(alarm_st != AL_NONE){
                heat[alarm_c][alarm_r] = 0;
                if(alarm_src == 1) fire_armed = 0;  // gas: wait until MQ drops before detecting again
                alarm_st = AL_NONE;
                printf("ALARM CLEARED (%d,%d)%s\r\n", alarm_c, alarm_r, patrol_on ? " -> patrol resumes" : "");
                if(patrol_on) patrol_resume = 1;
            }
            else{
                memset((void *)heat, 0, sizeof(heat));
                printf("all heat cleared\r\n");
            }
        }

        // ---------- heat: detection while moving ----------
        int hc, hr;
        if(alarm_st == AL_NONE && heat_check(&hc, &hr)){   // moving or standing
            alarm_st = AL_STOPPING;                 // 1) slow down and stop
            alarm_c = hc; alarm_r = hr;
            axis_stop(&AX); axis_stop(&AY); axis_stop(&AZ);
            moving_goto = 0;
            judge_on = 0;
            lcd_update();                           // show FIRE on the LCD at once
        }
        if(alarm_st == AL_STOPPING && !busy()){     // 2) go exactly onto the heat cell
            alarm_st = AL_GOTO;
            start_goto(alarm_c, alarm_r);
        }
        static uint32_t t_alarm = 0;
        if(alarm_st == AL_GOTO && !busy()){         // 3) arrived: hold and show the alarm
            alarm_st = AL_HOLD;
            t_alarm = msTicks - ALARM_PRINT_MS;     // print now
        }
        if(alarm_st == AL_HOLD && (msTicks - t_alarm >= ALARM_PRINT_MS)){
            t_alarm = msTicks;
            printf("\r\n!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\r\n");
            printf("!!   FIRE DETECTED at (%d,%d)  %s  !!\r\n", alarm_c, alarm_r, alarm_src ? "[GAS]" : "[TEST]");
            if(alarm_src) printf("!!   MQ at detection %4lu, now %4lu (limit %d)\r\n",
                                 (unsigned long)mq_trig, (unsigned long)MQ, FIRE_MQ);
            printf("!!   press c to clear and continue    !!\r\n");
            printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\r\n\r\n");
        }

        // ---------- Bluetooth : tell the solver, read its answers ----------
        static uint32_t t_bt = 0;
        if(alarm_st == AL_HOLD && !bt_acked && (msTicks - t_bt >= BT_RETRY_MS)){
            char m[8];
            sprintf(m, "F%d%d\n", alarm_c, alarm_r);
            bt_send(m);
            printf("[BT] -> solver : fire at (%d,%d)\r\n", alarm_c, alarm_r);
            t_bt = msTicks;
        }
        if(alarm_st == AL_NONE){ bt_acked = 0; t_bt = msTicks - BT_RETRY_MS; }   // ready for the next alarm
        if(bt_new){
            bt_new = 0;
            char k = bt_msg[0];
            int  mc = bt_msg[1] - '0', mr = bt_msg[2] - '0';
            if(k == 'A'){ bt_acked = 1; printf("[BT] solver accepted (%d,%d), on the way\r\n", mc, mr); }
            if(k == 'X'){ bt_acked = 1; printf("[BT] solver cannot serve (%d,%d) - clear by hand (c)\r\n", mc, mr); }
            if(k == 'D'){
                printf("[BT] solver SOLVED (%d,%d)\r\n", mc, mr);
                if(alarm_st != AL_NONE && mc == alarm_c && mr == alarm_r) cmd_clear = 1;   // like pressing 'c'
            }
        }

        static int was_busy = 0;                    // print once when a move ends
        static uint32_t t_stop = 0;
        int b = busy();
        static uint32_t t_judge = 0, j_seen = 0;
        static int j_near = 0, j_far = 0;
        if(was_busy && !b){
            if(moving_goto) printf("ARRIVED ");
            if(moving_goto && alarm_st == AL_NONE){     // on a grid cell: judge it once
                judge_on = 1;
                t_judge = msTicks;
                j_seen = us_new; j_near = 0; j_far = 0;
            }
            moving_goto = 0;
            print_pos();
            t_stop = msTicks;
        }
#if USE_REAL_SENSOR && GAS_AT_CELL
        if(judge_on && alarm_st == AL_NONE && fire_armed &&
           msTicks - t_judge > JUDGE_SETTLE_MS && mq_over >= FIRE_CONFIRM){
            // ---------- gas over the limit while standing on this cell -> FIRE here ----------
            judge_on  = 0;
            alarm_st  = AL_HOLD;                    // already on the cell: no move needed
            alarm_c   = last_c;  alarm_r = last_r;
            alarm_src = 1;
            mq_trig   = MQ;
            t_alarm   = msTicks - ALARM_PRINT_MS;   // print the alarm now
            lcd_update();
        }
#endif
        if(judge_on){                               // ---------- car or empty? ----------
            if(us_new != j_seen){                   // a new echo arrived
                j_seen = us_new;
                if(msTicks - t_judge > JUDGE_SETTLE_MS){
                    if(distance <= CAR_CM) j_near++; else j_far++;
                }
            }
            if(msTicks - t_judge >= JUDGE_MS){
                judge_on = 0;
                if(j_near + j_far >= JUDGE_MIN_N){
                    occ[last_c][last_r] = (j_near > j_far) ? 1 : 0;
                    printf("CELL (%d,%d) : %s  (near %d / far %d)  cars = %d\r\n", last_c, last_r,
                           occ[last_c][last_r] ? "CAR" : "empty", j_near, j_far, car_count());
                }
                else printf("CELL (%d,%d) : no echo, unknown\r\n", last_c, last_r);
            }
        }
        if(IDLE_RELEASE && !b && motor_on && !released && (msTicks - t_stop > IDLE_MS)){
            GPIO_write(EN, HIGH);                   // idle: drivers off (quiet, cool)
            released = 1;
        }
        was_busy = b;
    }
}

// =================================================================
// motion
// =================================================================
void move_v(int32_t steps){                         // vertical axis
#if USE_X_AXIS
    axis_start(&AX, steps, UP_X, !UP_X);            // X and Y: same count, opposite DIR levels
#endif
    axis_start(&AY, steps, UP_Y, !UP_Y);
}
void move_h(int32_t steps){
    axis_start(&AZ, steps, RIGHT_Z, !RIGHT_Z);
}

// OCxM bits of the STEP channel: 0x7 = PWM mode 2, 0x4 = force inactive (LOW)
void set_ocm(Axis_t *a, uint32_t mode){
    switch(a->ch){
        case 1: a->T->CCMR1 = (a->T->CCMR1 & ~TIM_CCMR1_OC1M) | (mode << TIM_CCMR1_OC1M_Pos); break;
        case 2: a->T->CCMR1 = (a->T->CCMR1 & ~TIM_CCMR1_OC2M) | (mode << TIM_CCMR1_OC2M_Pos); break;
        case 3: a->T->CCMR2 = (a->T->CCMR2 & ~TIM_CCMR2_OC3M) | (mode << TIM_CCMR2_OC3M_Pos); break;
        case 4: a->T->CCMR2 = (a->T->CCMR2 & ~TIM_CCMR2_OC4M) | (mode << TIM_CCMR2_OC4M_Pos); break;
    }
}
static void set_ccr(Axis_t *a, uint32_t v){
    if(a->ch == 1) a->T->CCR1 = v; else if(a->ch == 2) a->T->CCR2 = v;
    else if(a->ch == 3) a->T->CCR3 = v; else a->T->CCR4 = v;
}

// Start sending |steps| pulses. PWM mode 2: pulse is HIGH at the END of each period,
// so every update interrupt = exactly one finished pulse (no glitch when stopping).
void axis_start(Axis_t *a, int32_t steps, int level_plus, int level_minus){
    if(steps == 0) return;
    a->sgn    = (steps > 0) ? +1 : -1;
    a->target = (steps > 0) ? steps : -steps;
    a->done   = 0;
    GPIO_write(a->dir, (steps > 0) ? level_plus : level_minus);
    for(volatile int i = 0; i < 200; i++);          // DIR setup time (> 200 ns)
    a->T->ARR = P_START - 1;
    set_ccr(a, P_START / 2);
    a->T->CNT = 0;
    a->busy = 1;
    set_ocm(a, 0x7);                                // PWM mode 2 -> pulses start
}

// Stop with a short slow-down (same ramp as the start)
void axis_stop(Axis_t *a){
    __disable_irq();
    if(a->busy){
        int32_t remain = a->target - a->done;
        int32_t dec = (a->done < RAMP_STEPS) ? a->done : RAMP_STEPS;   // steps to slow down
        if(dec < remain) a->target = a->done + dec;
    }
    __enable_irq();
}

// Called on every update event (= one pulse finished)
void axis_isr(Axis_t *a){
    if(!is_UIF(a->T)) return;
    clear_UIF(a->T);
    if(!a->busy) return;

    a->done++;
    if(a == &AY) v_pos += a->sgn;                   // vertical position follows Y (always fitted)
    if(a == &AZ) h_pos += a->sgn;

    if(a->done >= a->target){                       // finished
        set_ocm(a, 0x4);                            // force LOW: no more pulses
        a->busy = 0;
        return;
    }
    // trapezoid ramp: slow near start and end
    int32_t remain = a->target - a->done;
    int32_t k = (a->done < remain) ? a->done : remain;
    uint32_t pr = P_RUN[spd];
    uint32_t p = (k >= RAMP_STEPS) ? pr : P_START - (P_START - pr) * (uint32_t)k / RAMP_STEPS;
    if(p < pr) p = pr;
    a->T->ARR = p - 1;
    set_ccr(a, p / 2);
}

void TIM1_UP_TIM10_IRQHandler(void){ axis_isr(&AX); }   // X
void TIM2_IRQHandler(void)         { axis_isr(&AY); }   // Y
void TIM3_IRQHandler(void)         { axis_isr(&AZ); }   // Z

// =================================================================
// setup
// =================================================================
void axis_init(Axis_t *a){
    GPIO_init(a->dir, OUTPUT);
    PWM_init_us(a->step, P_START);                  // AF + timer 1 us tick + PWM output
    PWM_pinmap(a->step, &a->T, &a->ch);
    set_ocm(a, 0x4);                                // LOW until a move starts
    a->busy = 0;
    TIM_UI_enable(a->T);                            // update interrupt = pulse counter
    uint32_t irq = get_TIM_IRQn(a->T);
    NVIC_SetPriority(irq, 1);
    NVIC_EnableIRQ(irq);
}

void setup(void){
    RCC_PLL_init();                                 // 84 MHz
    SysTick_init();
    USART2_init();                                  // USB serial 9600 + RX interrupt + printf
    USART_init(USART6, PA_11, PA_12, BAUD_9600);    // Bluetooth to the solver (AF8, RX interrupt)
    GPIO_pupd(PA_12, PULL_UP);                      // RX idles HIGH if the module is unplugged
    NVIC_SetPriority(USART6_IRQn, 3);
    NVIC_SetPriority(USART2_IRQn, 3);               // motors first

    GPIO_init(EN, OUTPUT);  GPIO_write(EN, HIGH);   // drivers OFF while configuring
#if USE_X_AXIS
    axis_init(&AX);                                 // PA10 / TIM1
#endif
    axis_init(&AY);
    axis_init(&AZ);
#if USE_X_AXIS
    TIM1->BDTR |= TIM_BDTR_MOE;                     // TIM1 main output enable
#endif
    GPIO_write(EN, LOW);                            // drivers ON (holding)

    sensors_init();                                 // DHT11, HC-SR04, MQ, moisture
}

// TEST heat sensor: is a heat cell within DETECT_MM of the sensor?
// (later: read the real sensor here and return the cell under the gantry)
int heat_check(int *c, int *r){
    int32_t hmm = h_pos * 100 / SPMM_X100;          // sensor position [mm]
    int32_t vmm = v_pos * 100 / SPMM_X100;
    for(int i = 0; i < 3; i++) for(int j = 0; j < 3; j++){
        if(!heat[i][j]) continue;
        int32_t dx = hmm - i * GRID_H_MM;
        int32_t dy = vmm - j * GRID_V_MM;
        if(dx * dx + dy * dy <= DETECT_MM * DETECT_MM){ *c = i; *r = j; alarm_src = 0; return 1; }
    }
#if USE_REAL_SENSOR && !GAS_AT_CELL
    if(fire_armed && mq_over >= FIRE_CONFIRM){     // gas over the limit for FIRE_CONFIRM_MS : fire
        mq_trig = MQ;
        int gc = (hmm + GRID_H_MM / 2) / GRID_H_MM;
        int gr = (vmm + GRID_V_MM / 2) / GRID_V_MM;
        if(gc < 0) gc = 0;
        if(gc > 2) gc = 2;
        if(gr < 0) gr = 0;
        if(gr > 2) gr = 2;
        *c = gc; *r = gr;
        alarm_src = 1;
        return 1;
    }
#endif
    return 0;
}

// 3x3 map: H = heat, [] = gantry nearest cell
void print_map(void){
    int gc = (h_pos * 100 / SPMM_X100 + GRID_H_MM / 2) / GRID_H_MM;     // nearest cell
    int gr = (v_pos * 100 / SPMM_X100 + GRID_V_MM / 2) / GRID_V_MM;
    printf("  map (H = heat test, C = car, . = empty, ? = unknown, * = gantry)  cars = %d\r\n", car_count());
    for(int j = 2; j >= 0; j--){
        printf("  row%d ", j);
        for(int i = 0; i < 3; i++)
            printf("[%c%c]", heat[i][j] ? 'H' : occ[i][j] == 1 ? 'C' : occ[i][j] == 0 ? '.' : '?',
                   (i == gc && j == gr) ? '*' : ' ');
        printf("\r\n");
    }
    printf("        col0 col1 col2\r\n");
}

// Start a grid move (both axes together). Returns 0 if refused.
int start_goto(int c, int r){
    if(!pos_valid){ printf("position unknown: put sensor on (0,0) and press 'o'\r\n"); return 0; }
    int32_t th = MM2ST(c * GRID_H_MM);
    int32_t tv = MM2ST(r * GRID_V_MM);
    printf("%s (%d,%d)\r\n", alarm_st == AL_GOTO ? "TO FIRE ->" : patrol_on ? "PATROL ->" : "GOTO", c, r);
    last_c = c; last_r = r;
    wake_drivers();
    move_h(th - h_pos);
    move_v(tv - v_pos);
    moving_goto = 1;
    return 1;
}

// =================================================================
// print
// =================================================================
void print_pos(void){
    int32_t hm10 = h_pos * 1000 / SPMM_X100, vm10 = v_pos * 1000 / SPMM_X100;    // 0.1 mm
    printf("POS  H=%ld.%ld mm  V=%ld.%ld mm  (grid %.2f, %.2f)%s\r\n",
           (long)(hm10 / 10), (long)labs(hm10 % 10), (long)(vm10 / 10), (long)labs(vm10 % 10),
           (float)h_pos / MM2ST(GRID_H_MM), (float)v_pos / MM2ST(GRID_V_MM),
           pos_valid ? "" : "  [UNKNOWN - press o at (0,0)]");
}

void print_help(void){
    printf("\r\n=== Gantry grid control ===\r\n");
    printf(" 00 ~ 22 : go to grid (col,row)  e.g. 12 -> (1,2)\r\n");
    printf(" w/s : up/down   a/d : left/right  (runs until x or limit)\r\n");
    printf(" x or space : stop\r\n");
    printf(" r : patrol ON/OFF  (02 12 22 21 20 10 00 01 11 repeat)\r\n");
    printf(" f + 2 digits : [TEST] place heat, e.g. f12   c : clear alarm   m : map\r\n");
    printf(" v : sensor print ON/OFF   (fire: MQ > %d, car: dist <= %.0f cm)\r\n", FIRE_MQ, CAR_CM);
    printf(" + / - : speed 8000 / 4000 us   p : position\r\n");
    printf(" o : here = (0,0)   e : motors ON/FREE   h : help\r\n\r\n");
}

// =================================================================
// keyboard (USART2): only set flags
// =================================================================
// Bluetooth from the solver : collect "K12" + '\n'
void USART6_IRQHandler(void){
    static char b[4]; static int n = 0;
    if(!is_USART_RXNE(USART6)) return;
    char c = USART_read(USART6);
    if(c == '\r') return;
    if(c == '\n'){
        if(n == 3 && !bt_new){ for(int i = 0; i < 3; i++) bt_msg[i] = b[i]; bt_new = 1; }
        n = 0;
        return;
    }
    if(n < 3) b[n++] = c; else n = 0;               // too long: drop
}

void USART2_IRQHandler(void){
    static int first = -1;                          // first digit of a grid command
    static int heat_mode = 0;                       // 1 = after 'f', the digits are a heat cell
    if(!is_USART2_RXNE()) return;
    char c = USART2_read();
    if(c >= 'A' && c <= 'Z') c += 'a' - 'A';

    if(c >= '0' && c <= '2'){
        if(first < 0){ first = c - '0'; return; }   // wait for the second digit
        if(heat_mode){ heat_c = first; heat_r = c - '0'; cmd_heat = 1; }
        else         { goto_c = first; goto_r = c - '0'; cmd_goto = 1; }
        first = -1; heat_mode = 0;
        return;
    }
    first = -1;                                     // any other key cancels a half command
    heat_mode = 0;
    switch(c){
        case 'w': case 's': case 'a': case 'd': jog_key = c; cmd_jog = 1; break;
        case 'x': case ' ': cmd_stop = 1; break;
        case '+': case '=': if(spd < N_SPD - 1) spd++; cmd_speed = 1; break;
        case '-': case '_': if(spd > 0) spd--; cmd_speed = 1; break;
        case 'o': cmd_zero = 1; break;
        case 'p': cmd_print = 1; break;
        case 'r': cmd_patrol = 1; break;
        case 'f': heat_mode = 1; break;             // next 2 digits = heat cell
        case 'c': cmd_clear = 1; break;
        case 'm': cmd_map = 1; break;
        case 'v': sens_print = !sens_print; break;
        case 'e': cmd_free = 1; break;
        case 'h': cmd_help = 1; break;
        default: break;
    }
}


// =================================================================
// SENSORS
// =================================================================
static void delay_us_cyc(uint32_t us){              // busy wait with the DWT cycle counter
    uint32_t t0 = DWT->CYCCNT;
    while(DWT->CYCCNT - t0 < us * ((uint32_t)EC_SYSCLK / 1000000UL));
}

void sensors_init(void){
    DHT11_init(PIN_DHT);

    // TRIG : plain GPIO pulse from the main loop (TIM3 belongs to Z_STEP, cannot also be TRIG PWM)
    GPIO_init(TRIG_PIN, OUTPUT);
    GPIO_write(TRIG_PIN, LOW);
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;     // enable DWT
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;               // cycle counter for 15 us pulse

    // ECHO : TIM4 input capture. ICAP_init() first makes a 1 us update interrupt,
    // so block interrupts until ICAP_tick() slows it down.
    __disable_irq();
    ICAP_init(ICAP_PIN, IC_RISE);                   // IC1 rising  (echo start)
    ICAP_ICn_init(ICAP_PIN, IC_FALL, IC_2);         // IC2 falling (echo end), same pin TI1
    ICAP_tick(ICAP_PIN, uTick);                     // 10 us tick, ARR 0xFFFF
    timer_arr = TIM4->ARR + 1;
    TIM4->SR = 0;
    NVIC_SetPriority(TIM4_IRQn, 2);                 // after the step counters (priority 1)
    __enable_irq();

    // MQ + moisture : injected sequence, TIM5 trigger every ADC_PERIOD_MS
    JADC_init(PIN_MQ);
    JADC_init(PIN_MOIST);
    PinName_t seq[2] = {PIN_MQ, PIN_MOIST};
    JADC_sequence(seq, 2);
    JADC_trigger_init(TIM5, ADC_PERIOD_MS, ADC_RISE);   // faster sampling -> shorter confirm time

    // LCD 16x2 on I2C1 (PB8 SCL, PB9 SDA)
    I2C1_init();                                    // LCD_init() does not start the bus itself

    // [DEBUG] I2C scan : which addresses answer (ACK) on PB8/PB9 ?
    int found = 0;
    printf("I2C1 scan (SCL PB8, SDA PB9) : ");
    for(uint8_t a = 0x08; a < 0x78; a++){
        if(I2C1_write(a, 0x00) == 0){               // 0 = ACK -> a device lives here
            printf("0x%02X ", a);
            found++;
        }
    }
    if(found == 0) printf("NOTHING (check wiring / power / pull-ups)");
    printf("\r\n  code uses LCD_ADDR = 0x%02X (ecI2C2.h)\r\n", LCD_ADDR);

    LCD_init();
    LCD_setCursor(0, 0);  LCD_print("Smart Parking");
    LCD_setCursor(0, 1);  LCD_print("Gantry ready");
}

// called every main-loop pass: never blocks long except DHT11 (~25 ms, steps keep running in ISRs)
void sensors_task(void){
    static uint32_t t_trig = 0, t_dht = 0, t_print = 0;

    if(msTicks - t_trig >= TRIG_PERIOD_MS){         // HC-SR04 trigger
        t_trig = msTicks;
        GPIO_write(TRIG_PIN, HIGH);
        delay_us_cyc(TRIG_US);
        GPIO_write(TRIG_PIN, LOW);
    }
    if(msTicks - t_dht >= DHT_PERIOD_MS){           // DHT11
        t_dht = msTicks;
        read_dht();
    }
    if(!fire_armed && MQ < FIRE_MQ - FIRE_REARM) fire_armed = 1;   // gas back to normal

    // ---------- weather ----------
    if(!raining && moist > RAIN_ON)  raining = 1;               // drops on the sensor -> value up
    if( raining && moist < RAIN_OFF) raining = 0;               // dried -> value down
    if(raining)                                         weather = W_RAINY;
    else if(dhtFail < DHT_FAULT && hum >= CLOUDY_HUM)   weather = W_CLOUDY;
    else                                                weather = W_SUNNY;

    static uint32_t t_lcd = 0;
    if(msTicks - t_lcd >= LCD_MS){                  // LCD : temp / humidity / cars / fire
        t_lcd = msTicks;
        lcd_update();
    }
    if(sens_print && (msTicks - t_print >= SENS_PRINT_MS)){
        t_print = msTicks;
        printf("[S] dist %.1f cm | T %lu C H %lu %% | MQ %lu (peak %lu, raw %lu) | rain %lu\r\n",
               distance, (unsigned long)temp, (unsigned long)hum,
               (unsigned long)MQ, (unsigned long)MQ_peak, (unsigned long)MQ_raw, (unsigned long)moist);
        MQ_peak = MQ;                               // peak of the next 1 s
    }
}

void read_dht(void){
    int r = DHT11_read();
    if(r == DHT11_OK){
        temp = DHT11_temperature();
        hum  = DHT11_humidity();
        if(dhtFail > DHT_FAULT) printf("DHT11 recovered\r\n");
        dhtFail = 0;
    }
    else if(r != DHT11_ERR_TOOSOON){
        dhtFail++;
        printf("DHT11 invalid (err %d)\r\n", r);
        if(dhtFail == DHT_FAULT) printf("DHT11 FAULT\r\n");
    }
}

void ADC_IRQHandler(void){
    if(!is_ADC_JEOC()) return;
    MQ_raw = JADC_read(1);                          // PA0 raw sample
    MQ = (MQ * 3 + MQ_raw) / 4;                     // low-pass: one noisy sample moves MQ only 1/4
    if(MQ > MQ_peak) MQ_peak = MQ;
    mq_over = (MQ > FIRE_MQ) ? mq_over + 1 : 0;     // count samples in a row over the limit
    moist = (moist * 7 + JADC_read(2)) / 8;         // PA1 rain sensor, smoothed (~0.2 s)
    clear_ADC_JEOC();
}

void TIM4_IRQHandler(void){
    if(is_UIF(TIM4)){ ovf_cnt++; clear_UIF(TIM4); }
    if(is_CCIF(TIM4, IC_1)){                        // rising = echo start
        cap_prev = ICAP_read(ICAP_PIN, IC_1);
        ovf_cnt = 0;
        got_rise = 1;
        clear_CCIF(TIM4, IC_1);
    }
    if(is_CCIF(TIM4, IC_2)){                        // falling = echo end
        cap_curr = ICAP_read(ICAP_PIN, IC_2);
        if(got_rise){
            int32_t c = (int32_t)(cap_curr - cap_prev) + (int32_t)(ovf_cnt * timer_arr);
            if(c > 0){
                float t = (float)c * uTick;
                if(t > 116.0f && t < 23200.0f){     // 2 ~ 400 cm
                    counts = c; timeInterval = t; distance = t / 58.0f;
                    us_new++;
                }
                else if(t >= 23200.0f){             // no echo back : nothing under the sensor
                    distance = 999.0f;
                    us_new++;
                }
            }
            got_rise = 0;
        }
        clear_CCIF(TIM4, IC_2);
    }
}

// =================================================================
// PARKING COUNT + LCD
// =================================================================
int car_count(void){
    int n = 0;
    for(int i = 0; i < 3; i++) for(int j = 0; j < 3; j++) if(occ[i][j] == 1) n++;
    return n;
}

// 16x2 :  "24C 41% Sunny   "   (weather: Sunny / Cloudy / Rainy)
//         "Cars:3          "  or  "Cars:3 FIRE(1,2)"
// Only rewrites a line when it changed (each char is 6 I2C writes, ~2 ms).
void lcd_update(void){
    static char old0[17] = "", old1[17] = "";
    char l0[17], l1[17];

    // "24C 41% Cloudy  "  (16 chars)
    static const char *W_TXT[3] = {"Sunny ", "Cloudy", "Rainy "};
    if(dhtFail >= DHT_FAULT) snprintf(l0, sizeof(l0), "--C --%% %s  ", W_TXT[weather]);
    else                     snprintf(l0, sizeof(l0), "%2luC %2lu%% %s  ",
                                      (unsigned long)temp, (unsigned long)hum, W_TXT[weather]);
    if(alarm_st != AL_NONE)  snprintf(l1, sizeof(l1), "Cars:%d FIRE(%d,%d)", car_count(), alarm_c, alarm_r);
    else                     snprintf(l1, sizeof(l1), "Cars:%d          ", car_count());

    if(strcmp(l0, old0)){ LCD_setCursor(0, 0); LCD_print(l0); strcpy(old0, l0); }
    if(strcmp(l1, old1)){ LCD_setCursor(0, 1); LCD_print(l1); strcpy(old1, l1); }
}