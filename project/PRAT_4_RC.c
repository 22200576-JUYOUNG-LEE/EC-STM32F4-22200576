
#include "ecSTM32F4v2.h"

// ---------------- Pin & Parameter ----------------
#define PWM_MOTOR     PA_1       // TIM2_CH2 (Configuration table: PA_1 = TIM2_CH2)

#define PWM_PERIOD    20          // [ms]  50 Hz
#define PULSE_MIN_US  500         // [us]  0 deg
#define PULSE_MAX_US  2500        // [us]  180 deg
#define ANGLE_STEP    10          // [deg]
#define STEP_TIME     500         // [ms]  TIM3 update period

// ---------------- Global (shared with ISR) ----------------
volatile int angle = 0;           // current angle [deg]
volatile int dir   = 1;           // +1: increasing, -1: decreasing

// angle [deg] -> pulse width [us]   (integer math, no truncation issue)
uint32_t angle2pulse_us(int deg) {
	return PULSE_MIN_US + (uint32_t)((PULSE_MAX_US - PULSE_MIN_US) * deg / 180);
}

void setup(void) {
	MCU_init();                                    // PLL 84 MHz, SysTick

	// 1. Servo PWM : TIM2 only for PWM (do NOT use TIM2 for UI)
	PWM_init(PWM_MOTOR, PWM_PERIOD);
	PWM_pulsewidth_us(PWM_MOTOR, angle2pulse_us(angle));  // start at 0 deg

    delay_ms(1000);

    angle = 180;
	PWM_pulsewidth_us(PWM_MOTOR, angle2pulse_us(angle));  // start at 0 deg
}

int main(void){
    setup();

    while(1){
        
    }
}