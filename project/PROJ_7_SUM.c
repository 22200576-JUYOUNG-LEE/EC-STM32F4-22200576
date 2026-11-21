#include"ecSTM32F4v2.h"

#define PIN_LIGHT   PA_0
#define PIN_MOIST   PA_1
#define PIN_DHT     PA_6
#define PIN_LED     PB_7

#define PIN_FAN     PA_15
#define PIN_LED     PB_7
#define PIN_SERVO   PC_7

#define FAN_SPEED   0.8f
#define WINDOW_OPEN     1500
#define WINDOW_CLOSE    500

#define DARK_ON     60   		// > 60 -> DARK
#define DARK_OFF    55   		// < 55 -> leave DARK
#define BRIGHT_ON   35   		// < 35 -> BRIGHT
#define BRIGHT_OFF  40   		// > 40 -> leave BRIGHT 

#define DRY_TH      70
#define WET_TH      60

#define T_HIGH      27          // vent ON  : T > 27 OR  H > 53
#define T_LOW       26          // vent OFF : T < 26 AND H < 50
#define H_HIGH      53
#define H_LOW       50

#define TICK_5S     10

#define DHT_FAULT   3

enum { DARK, MID, BRIGHT };
enum { AUTO, MANUAL};

volatile int        flag_dht = 0, flag_ui = 0, flag_cmd = 0;
volatile int        tick = 0;
volatile uint32_t   raw_light, raw_moist;
volatile int        light = 0, moist = 0;
volatile uint32_t   temp = 0, hum = 0;

volatile int        zone = 0;
volatile int        mode = 0;
volatile float      duty_auto = 0, duty_man = 0, duty_led;
volatile int        dhtFail = 0;

// 1. alarm
volatile int        alarm_dry = 0, alarm_ack = 0;
volatile int        cnt_dry = 0, cnt_wet = 0;

volatile int        blink = 0;

// 2. moist
volatile int        vent = 0;

// 3. ventilation
volatile int        fan_on = 0, win_open = 0;
volatile int        man_fan = 0, man_win = 0;

// 3. flag and cmd
volatile char       cmd = 0;


// 4. AUTO
volatile int        auto_wait = 0;
volatile int        on_tick   = 0;

void read_dht(void);
void report(void);

void setup(void){

    RCC_PLL_init();
    SysTick_init();

    // 1. PWM
    PWM_init_us(PIN_LED,1000); PWM_duty(PIN_LED, 0.0f);
    PWM_init_us(PIN_FAN,1000); PWM_duty(PIN_FAN, 0.0f);
    PWM_init(PIN_SERVO, 20);   PWM_pulsewidth_us(PIN_SERVO, WINDOW_CLOSE);

    // 2. USART
    USART2_init();
    USART6_init();

    // 4. TIMER
    TIM_UI_init(TIM1, 500);

    // 5. ADC 
    DHT11_init(PIN_DHT);

    JADC_init(PIN_LIGHT);
    JADC_init(PIN_MOIST);
    PinName_t seq[2] = {PIN_LIGHT, PIN_MOIST};
    JADC_sequence(seq, 2);
    JADC_trigger_init(TIM5, 125,ADC_RISE);
}

int main(void){
    setup();
    printf("6_AUTO_init\r\n");

    while(1){
        if(flag_cmd)        {flag_cmd = 0; command(cmd);}
        if(flag_dht)        {flag_dht = 0; read_dht();}
        if(flag_ui)         {flag_ui  = 0; report();}
    }

}

void TIM1_UP_TIM10_IRQHandler(void){
    if(!is_UIF(TIM1)) return;
    tick ++;
    blink ^= 1;

    light = raw_light * 100 / 4095;
	moist = raw_moist * 100 / 4095;

    // 1. Moist alram
    if(!alarm_dry){
        cnt_dry = (moist > DRY_TH)? cnt_dry + 1: 0;
        if(cnt_dry > TICK_5S){alarm_dry = 1; alarm_ack = 0; cnt_dry = 0;}
    }
    else{
        cnt_wet = (moist < WET_TH)? cnt_wet + 1: 0;
        if(cnt_wet > TICK_5S){alarm_dry = 0; cnt_wet = 0;}
    }
    // 2. Ventilation

    if(mode == AUTO){
        if(dhtFail >= DHT_FAULT) vent = 1;
        if(temp > T_HIGH || hum > H_HIGH) vent = 1;
        if (temp < T_LOW && hum < H_LOW)  vent = 0;

        fan_on = win_open = vent;
    }else{
        fan_on = man_fan;
        win_open = man_win;
    }

    // 3. LED 
    if(mode == AUTO){

        if(auto_wait > 0){                                   // 5 s detection, panel OFF
			auto_wait--;
			duty_auto = 0;  on_tick = 0;
			if(auto_wait == 0) zone = (light < DARK_ON) ? DARK : (light > BRIGHT_ON) ? BRIGHT : MID;
		}
        else {
            if(zone == DARK   && light < DARK_OFF) zone = MID;
            if(zone == BRIGHT && light > BRIGHT_OFF) zone = MID;
            if(zone == MID){
                if(light > DARK_ON)  zone = DARK;
                if(light < BRIGHT_ON) zone = BRIGHT; 
            }

            if(zone == DARK) duty_auto = 1.0f;
            else if(zone == BRIGHT) duty_auto = 0.0f; 
            else {
                duty_auto = (float)(light - BRIGHT_ON) / (DARK_ON - BRIGHT_ON);
                if(duty_auto > 1.0f) duty_auto = 1.0f;
                if(duty_auto < 0.0f) duty_auto = 0.0f;
            }
        }
        
    }

    if(alarm_dry)           duty_led = blink? 0.0f: 0.5f;
    else if(mode == AUTO)   duty_led = duty_auto;
    else                    duty_led = duty_man;
    

    PWM_duty(PIN_LED, duty_led);
    PWM_duty(PIN_FAN, (fan_on)? FAN_SPEED:0.0f);
    PWM_pulsewidth_us(PIN_SERVO, (win_open)? WINDOW_OPEN: WINDOW_CLOSE);

    if(tick % 6 == 0){ flag_dht = 1; flag_ui = 1;}
    clear_UIF(TIM1);
}

void ADC_IRQHandler(void){
    if(!is_ADC_JEOC()) return;
    
    raw_light = (raw_light * 7 + JADC_read(1)) / 8;
    raw_moist = (raw_moist * 7 + JADC_read(2)) / 8;
    
    clear_ADC_JEOC();
}

void USART2_IRQHandler(void){
    if(is_USART_RXNE(USART2)){
        char c = USART_read(USART2);
        if(c != '\r' && c != '\n'){cmd = c; flag_cmd = 1;}
    }
}

void USART6_IRQHandler(void){
    if(is_USART_RXNE(USART6)){
        char c = USART_read(USART6);
        if(c != '\r' && c != '\n'){cmd = c; flag_cmd = 1;}
    }
}


void read_dht(void){
    int r = DHT11_read();

    if(r == DHT11_OK){
        temp    = DHT11_temperature();
        hum     = DHT11_humidity();

        if(dhtFail > DHT_FAULT) printf("DHT11 recovered\r\n");
        dhtFail = 0;
    }
    else if(r != DHT11_ERR_TOOSOON){
        dhtFail++;
        printf("DHT11 invalid (err %d)\r\n", r);
        if(dhtFail == DHT_FAULT) printf("DHT11 FAULT : AUTO -> fan ON, window OPEN\r\n");
    }
}

void report(void){
    printf("T = %lu| H = %lu|L = %d| M = %d\r\n", temp, hum, light, moist);
}

void command(char c){
    char buf[80];
    if (c >='a' && c<= 'z') c-=32;

    if(c == 'A'){ auto_wait = TICK_5S; mode = AUTO; send("mode auto\r\n");}
    else if(c == 'M'){mode = MANUAL; send("mode manual\r\n");}
    else if(c>='0' && c<='9'){
        duty_man = (float)(c - '0') / 10.0f;
        PWM_duty(PIN_LED, duty_man);
        sprintf(buf,"LED %d%%\r\n",(c - '0') * 10);
        send(buf);
    }
    else if(c == 'F'){man_fan = 1; send("FAN ON!\r\n");}
    else if(c == 'G'){man_fan = 0; send("FAN OFF!\r\n");}
    else if(c == 'C'){man_win = 0; send("Window close!\r\n");}
    else if(c == 'O'){man_win = 1; send("Window open!\r\n");}
    else send("unknown input\r\n");
}

void send(const char* s){
    USART_write(USART6,(u_int8_t*)s, strlen(s));
    printf("%s",s);
}