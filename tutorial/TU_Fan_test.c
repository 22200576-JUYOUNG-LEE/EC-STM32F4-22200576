/*----------------------------------------------------------------\
@ Embedded Controller - Smart-Farm Project
File        : TU_Fan_test.c
Description : Fan only test.  PA_15 = TIM2 CH1, PWM 1 kHz -> DC motor driver
/----------------------------------------------------------------*/

#include "ecSTM32F4v2.h"

#define FAN_PIN     PA_15       // TIM2 CH1
#define FAN_DUTY    0.8f        // 0.0 (stop) ~ 1.0 (full speed)

int main(void){
	RCC_PLL_init();             // 84 MHz
	SysTick_init();             // 1 ms (delay_ms)

	PWM_init_us(FAN_PIN, 1000); // 1 ms period = 1 kHz
	PWM_duty(FAN_PIN, FAN_DUTY);

	while(1){ }
}
