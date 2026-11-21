#include "ecSTM32F4v2.h"


// PWM vlaues
#define PIN_FAN        PA_15
#define PIN_LED        PB_7
#define PIN_SERVO      PC_7

#define SERVO_CLOSE    500
#define SERVO_OPEN     1500

volatile float   duty_fan = 0.8f;
volatile float   duty_led = 0.8f;

// flag and cmd
volatile uint32_t   flag_cmd = 0;

volatile char       cmd = 0;

// MANUAL Mode
float               duty_led_man = 0;



void command(char c);
void send(const char* s);

void setup(void){
    RCC_PLL_init();
    SysTick_init();

    // 1. PWM 
    // Outputs first : LED OFF, fan OFF, window CLOSED (PWM_init gives 50 %)
	PWM_init_us(PIN_LED, 1000);     PWM_duty(PIN_LED, 0.0f);
	PWM_init_us(PIN_FAN, 1000);		PWM_duty(PIN_FAN, 0.0f);
	PWM_init(PIN_SERVO, 20);		PWM_pulsewidth_us(PIN_SERVO, SERVO_CLOSE);

    // 2. USART_MANUAL
    USART2_init();
    USART6_init();

}

int main(void){
    setup();
    printf("2_USART_MANUAL_init\r\n");

    while(1){
        if(flag_cmd){flag_cmd = 0; command(cmd);}
    }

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

void command(char c){
    char buf[80];
    if (c >='a' && c<= 'z') c-=32;

    if(c>='0' && c<='9'){
        duty_led_man = (float)(c - '0') / 10.0f;
        PWM_duty(PIN_LED, duty_led_man);
        sprintf(buf,"LED %d%%\r\n",(c - '0') * 10);
        send(buf);
    }
    else if(c == 'F'){PWM_duty(PIN_FAN, 0.8f); send("FAN ON!\r\n");}
    else if(c == 'G'){PWM_duty(PIN_FAN, 0.0f); send("FAN OFF!\r\n");}
    else if(c == 'C'){PWM_pulsewidth_us(PIN_SERVO, SERVO_CLOSE); send("Window close!\r\n");}
    else if(c == 'O'){PWM_pulsewidth_us(PIN_SERVO, SERVO_OPEN); send("Window open!\r\n");}
    else send("unknown input\r\n");
}

void send(const char* s){
    USART_write(USART6,(u_int8_t*)s, strlen(s));
    printf("%s",s);
}