#include"ecSTM32F4v2.h"

#define PIN_LED        PB_7

volatile float   duty_led = 0.8f;

// 4. TIM 
volatile int blink     = 0;

volatile int alramDry       = 1; // need to modify next time


void setup(void){
    RCC_PLL_init();
    SysTick_init();  

    // Outputs first : LED OFF, fan OFF, window CLOSED (PWM_init gives 50 %)
	PWM_init_us(PIN_LED, 1000);     PWM_duty(PIN_LED, 0.0f);

    TIM_UI_init(TIM1, 500);
}

int main(void){
    setup();
    while(1){

    }    
}

void TIM1_UP_TIM10_IRQHandler(void){
    if(!is_UIF(TIM1)) return;

    blink ^= 1;

    if(alramDry) duty_led = blink ? 0.3f: 0.0f;

    PWM_duty(PIN_LED, duty_led);


    clear_UIF(TIM1);
}