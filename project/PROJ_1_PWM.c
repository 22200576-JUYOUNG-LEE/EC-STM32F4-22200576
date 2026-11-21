#include "ecSTM32F4v2.h"

#define PIN_FAN        PA_15
#define PIN_LED        PB_7
#define PIN_SERVO      PC_7

#define SERVO_CLOSE    500
#define SERVO_OPEN     1500

volatile float   duty_fan = 0.8f;
volatile float   duty_led = 0.8f;


void setup(void){
    RCC_PLL_init();
    SysTick_init();  

    // Outputs first : LED OFF, fan OFF, window CLOSED (PWM_init gives 50 %)
	PWM_init_us(PIN_LED, 1000);     PWM_duty(PIN_LED, 0.0f);
	PWM_init_us(PIN_FAN, 1000);		PWM_duty(PIN_FAN, 0.0f);
	PWM_init(PIN_SERVO, 20);		PWM_pulsewidth_us(PIN_SERVO, SERVO_CLOSE);

}

int main(void){
    setup();

    PWM_duty(PIN_FAN, duty_fan);
    PWM_duty(PIN_LED, duty_led);
    PWM_pulsewidth_us(PIN_SERVO, SERVO_OPEN);
    
}