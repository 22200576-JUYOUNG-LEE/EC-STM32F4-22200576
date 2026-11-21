#include "ecSTM32F4v2.h"

#define PIN_LED     PB_7
#define PIN_FAN     PA_15
#define PIN_SERVO   PC_7
#define PIN_LIGHT   PA_0        // ADC1 JDR1
#define PIN_MOIST   PA_1        // ADC1 JDR2

#define MOIST_INVERT 1

// AUTO
#define T_HIGH 27
#define T_LOW  25
#define H_HIGH 53
#define H_LOW  50
#define DRY_TH      30          // moisture % < 30 for 5 s -> DRY
#define WET_TH      40          // moisture % > 40 for 5 s -> clear

#define DARK_ON     40   				// > 60 -> DARK
#define DARK_OFF    (DARK_ON - 5)   		// < 55 -> leave DARK
#define BRIGHT_OFF  20   				// > 40 -> leave BRIGHT 
#define BRIGHT_ON   (BRIGHT_OFF-5)   		// < 35 -> BRIGHT

#define TIME_5S 10

#define DHT_FAULT 3


enum {AUTO, MANUAL};
enum {DARK, MID, BRIGHT};


volatile int tick   = 0;
volatile int blink  = 0;

volatile int flag_cmd = 0, flag_ui = 0, flag_dht = 0;

volatile char cmd = 0;

volatile float duty_man = 0;
volatile float duty_auto = 0;
volatile float duty_led = 0;

volatile int moist = 0;
volatile int humid = 0;
volatile int light = 0;
volatile int temp = 0;

volatile int vent = 0;

volatile int mode = MANUAL;
volatile int alarm_ack = 0;
volatile int alarm_dry = 0;


// AUTO
volatile int auto_wait = 0;
volatile int onTick = 0;


volatile int fan_on = 0;
volatile int man_fan = 0;
volatile int auto_fan = 0;

volatile int win_on = 0;
volatile int man_win = 0;
volatile int auto_win = 0;

volatile int dhtFailTotal = 0;
volatile int dhtFail = 0;

volatile int light_raw = 0;
volatile int moist_raw = 0;

volatile int dry_cnt = 0;
volatile int wet_cnt = 0;

volatile int zone = 0;
volatile float target = 0.0;


void report(void);
void read_dht(void);
void command(void);
void lcd_update(void);
void send(const char *s);

void setup(){

    // 1. rcc+systick
    RCC_PLL_init();
    SysTick_init();

    // 2. usart
    USART2_init();
    USART6_init();


    // 4. pwm
    PWM_init_us(PIN_LED, 1000);     PWM_duty(PIN_LED, 0.0f);
    PWM_init_us(PIN_FAN, 1000);     PWM_duty(PIN_FAN, 0.0f);
    PWM_init(PIN_SERVO, 20);        PWM_pulsewidth_us(PIN_SERVO, 500);

    // 5. dht 
    DHT11_init(PA_6);

    // 5. jadc
    JADC_init(PIN_LIGHT);
    JADC_init(PIN_MOIST);
    PinName_t seq[2] = {PIN_LIGHT, PIN_MOIST};
    JADC_sequence(seq, 2);
    JADC_trigger_init(TIM5, 125, ADC_RISE);

    // 6. lcd
    I2C1_init();
    LCD_init();

    
    // 3. tim
    TIM_UI_init(TIM1, 500); // 어디에 어떤 타이머 쓰는지 체크해야함 

}

int main(){

    setup();

    while(1){
        if(flag_cmd){flag_cmd = 0; command();}
        if(flag_dht){ flag_dht = 0; read_dht();   }
        if(flag_ui){flag_ui = 0; report(); lcd_update();}
    }

}


void USART2_IRQHandler(void){
    if(!is_USART_RXNE(USART2)) return;
    char c = USART_read(USART2);

    if (c != '\r' && c != '\n'){ cmd = c; flag_cmd = 1; }
    
}

void USART6_IRQHandler(void){
    if(!is_USART_RXNE(USART6)) return;
    char c = USART_read(USART6);
    if (c != '\r' && c != '\n'){ cmd = c; flag_cmd = 1; }

}

void TIM1_UP_TIM10_IRQHandler(void){
    if(!is_UIF(TIM1)) return;
    tick ++;
    blink ^= 1;

    light = light_raw * 100 / 4095;
    moist = moist_raw * 100 / 4095;
    if(MOIST_INVERT) moist = 100 - moist;

    // 1. Moisture alarm
    if(!alarm_dry){
        dry_cnt = (moist < DRY_TH)? dry_cnt + 1: 0;
        if(dry_cnt > TIME_5S) {alarm_dry = 1; alarm_ack = 0; dry_cnt = 0;}
    }else{
        wet_cnt = (moist > WET_TH)? wet_cnt +1: 0;
        if(wet_cnt > TIME_5S ) {alarm_dry = 0; wet_cnt = 0;}
    }

    // 2. valtilation 
    if (mode == AUTO){
        if(dhtFail >= DHT_FAULT)                  vent = 1;
        else if(temp > T_HIGH || humid > H_HIGH) vent = 1;
        else if(temp < T_LOW  && humid < H_LOW ) vent = 0;
        fan_on = win_on = vent;
    }
    else{
        fan_on = man_fan;
        win_on = man_win;
    }

    // 3. led
    if(mode == AUTO){

        if(auto_wait > 0){
            auto_wait --;
            duty_auto = 0; onTick = 0;
            if(auto_wait == 0) zone = (light > DARK_ON) ? DARK : (light < BRIGHT_ON) ? BRIGHT : MID;        }
        else{
            if(zone == DARK && light < DARK_OFF) zone = MID;
            if(zone == BRIGHT && light > BRIGHT_OFF) zone = MID;
            if (zone == MID){
                if(light> DARK_ON)   zone = DARK;
                if(light< BRIGHT_ON) zone = BRIGHT;
            } 

            if(zone == DARK)        target = 1.0f;
            else if(zone == BRIGHT) target = 0.0f;
            else                    target = (float)(light - BRIGHT_ON)/(DARK_ON - BRIGHT_ON);

            if(duty_auto > 0 ) onTick++;
            if(duty_auto >0 && target == 0 && onTick < TIME_5S) target = duty_auto; // 5초 이전엔 값이 0으로 안떨어지게 
            if(target == 0) onTick = 0;                             // 초기화
            duty_auto = target;
        
        }
    }

    if(alarm_dry) duty_led = (blink)? 1.0f:0.0;
    else if(mode==AUTO) duty_led = duty_auto;
    else                duty_led = duty_man;

    PWM_duty(PIN_LED, duty_led);
    PWM_duty(PIN_FAN, (fan_on)?0.8f:0.0f);
    PWM_pulsewidth_us(PIN_SERVO, (win_on)?1500:500);

    if(tick % 6 == 0) { flag_dht = 1;}
    flag_ui = 1;
    clear_UIF(TIM1);
}

void report(void){
    static int prev_Alarm = 0, prev_Vent = 0;
	static uint32_t lastMsg = 0;
	char buf[48];

    if(alarm_dry != prev_Alarm){
        send(alarm_dry ? "ALARM DRY : ADD WATER\r\n" : "ALARM CLEARED\r\n");
        prev_Alarm = alarm_dry;         //  바뀔때 한번 실행됨.
        lastMsg = tick;                 // format lastMsg = tick
    }
    else if(alarm_dry && !alarm_ack && tick - lastMsg >= 4) {send("ADD WATER\r\n"); lastMsg = tick;}

    int v = fan_on||win_on;
    if(v != prev_Vent){
        sprintf(buf,"VENT %s(T=%d H=%d)\r\n", v?"On":"Off", temp, humid);
        send(buf);
        prev_Vent = v;
    }
}

void ADC_IRQHandler(void){
    if(is_ADC_JEOC()){
        light_raw = (light_raw * 7 + JADC_read(1))/8;
        moist_raw = (moist_raw * 7 + JADC_read(2))/8;

        clear_ADC_JEOC();
    }
}

void read_dht(void){
    char buf[80];
    int r = DHT11_read();
    if(r == DHT11_OK){
        humid = DHT11_humidity();
        temp  = DHT11_temperature();
        if(dhtFail >= DHT_FAULT) send("DHT11 recovered\r\n");
		dhtFail = 0;
    }
    else if(r != DHT11_ERR_TOOSOON){
        dhtFail ++;
        dhtFailTotal ++;
        sprintf(buf, "DHT11 invalid (err %d) total %d\r\n", r, dhtFailTotal);
		send(buf);
        if(dhtFail == DHT_FAULT) send("DHT FAULT FAN_ON, WIN_OPEN\r\n");
    }
}

void command(void){
    char buf[80];
    if(cmd >= 'a' && cmd <= 'z') cmd -= 32;
    if (cmd == 'A') { auto_wait = TIME_5S; mode = AUTO;    send("MODE AUTO (light detect 5 s)\r\n"); }
    else if (cmd == 'M') {mode = MANUAL;                               send("MODE MANUAL\r\n");}
    else if (cmd == 'K'&& alarm_ack == 0) {alarm_ack = 1;                                send("ACK : ADD WATER stopped\r\n");}
    else if (cmd == 'S') {
        sprintf(buf, "%s%s L=%d%% M=%d%% T=%d H=%d LED=%d%% FAN=%d WIN=%d DHTerr=%d \r\n"
            ,(mode == AUTO)?"AUTO":"MANUAL", (alarm_dry)?"+ALARM":""
            ,light, moist, temp, humid, (int)(duty_led*100 + 0.5f),  fan_on, win_on, dhtFailTotal);
        send(buf);
    }
	else if (mode != MANUAL){ send("in AUTO : send 'M' first\r\n"); }
    else if (cmd >='0' && cmd <= '9'){ duty_man = (float)(cmd - '0') / 9.0f;}
    else if (cmd == 'F') {man_fan = 1; send("FAN on\r\n");}
    else if (cmd == 'G') {man_fan = 0; send("FAN Off\r\n");}
    else if (cmd == 'O') {man_win = 1; send("WIN open\r\n");}
    else if (cmd == 'C') {man_win = 0; send("WIN close\r\n");}
    else send("unknown command\r\n");
    
}

// LCD : line 1 = state, line 2 = T H LED / VENT / ADD WATER
void lcd_update(void){
	char l1[17], l2[17];

	snprintf(l1, sizeof l1, "%-16s",
	         alarm_dry ? "ALARM" : mode == MANUAL ? "MANUAL" : auto_wait ? "AUTO (detect)" : "AUTO");

	if(alarm_dry)                snprintf(l2, sizeof l2, "%-16s", blink ? "ADD WATER" : "");
	else if(fan_on || win_on)   snprintf(l2, sizeof l2, "%2d%cC %2d%% VENT ", temp, 0xDF, humid);
	else                        snprintf(l2, sizeof l2, "%2d%cC %2d%% LED%3d%%", temp, 0xDF, humid, (int)(duty_led * 100 + 0.5f));

	LCD_setCursor(0, 0);	LCD_print(l1);
	LCD_setCursor(0, 1);	LCD_print(l2);
}

// Bluetooth + PC (printf -> USART2)
void send(const char *s){
	USART_write(USART6, (uint8_t *)s, strlen(s));
	printf("%s", s);
}