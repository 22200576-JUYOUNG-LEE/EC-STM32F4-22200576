/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Juyoung Lee
Created          : 10-16-2026
Modified         : 11-10-2026 
Language/ver     : C in VS Code

Description      : LAB - Timer Input Capture Ultrasonic Distance Sensor (HC-SR04)

                Measures the signal with ICAP of  PB_6 (TIM4_CH1).                   
                    IC1 = rising edge, IC2 = falling edge   (TI1 -> IC1, IC2)


/----------------------------------------------------------------*/
#include "ecSTM32F4v2.h"

#define ICAP_PIN    PB_6        // TIM4_CH1 : capture input
#define PWM_PIN     PA_6        // TIM3_CH1 : test signal (jumper PA_6 -> PB_6)
#define LED_PIN 	PA_5

uint32_t pwm_period_ms=100;
uint32_t pwm_pulsewidth_us = 10;

uint32_t uTick=10;
uint32_t timer_arr  = 65536;    // ticks per counter wrap (ARR+1)

volatile uint32_t ovf_cnt       = 0;        //counts overflows
volatile uint32_t cap_prev      = 0;        // CCR of the previous rising edge
volatile uint32_t cap_curr      = 0;        // CCR of the current rising edge
volatile uint32_t counts        = 0;        // [pulses]
volatile float timeInterval     = 0;        // [usec]
volatile float distance         = 0;

volatile int tick_1000          = 0;


void setup(void){
    RCC_PLL_init();
    SysTick_init();
    GPIO_init(LED_PIN,OUTPUT);
    
    USART2_init();


    // ==========================================
    // Input Capture Initialize
    // ==========================================
    // PWM: Test signal of period_ms of 50% duty 
    PWM_init(PWM_PIN, pwm_period_ms);
    PWM_pulsewidth_us(PWM_PIN, pwm_pulsewidth_us);

    // Input capture  rising edge TIn=ICn, tick = uTick usec    
    ICAP_init(ICAP_PIN, IC_RISE);
    ICAP_ICn_init(ICAP_PIN, IC_FALL, IC_2);     //TI1 -> IC2, falling
    ICAP_tick(ICAP_PIN, uTick);         

    timer_arr=TIM4->ARR + 1;
}

int main(void){
    setup();
    printf("LAB_TIMER_ICAP : pwm period = %lu [msec], pwm pulsewidth = %lu usec\r\n", pwm_period_ms, pwm_pulsewidth_us);

    while(1){

        if(msTicks - tick_1000 > 1000){
            distance = (float)timeInterval / 58.0;
            printf("counts %lu, timeInterval = (%.2f msec), distance = (%.2f cm)\r\n", counts, timeInterval/1000, distance);        
            led_toggle(LED_PIN);

            tick_1000 = msTicks;
        }
    }
}


void TIM4_IRQHandler(void){
    // Counter overflow 
    if(is_UIF(TIM4)){
        ovf_cnt++;
        clear_UIF(TIM4);
    }

    // Rising edge captured on IC1
    if(is_CCIF(TIM4, IC_1)){                    // IC1 : rising edge, SAME pin (TI1)
        cap_prev = ICAP_read(ICAP_PIN, IC_1);

        ovf_cnt = 0;

        clear_CCIF(TIM4,IC_1);                                
    }
    // Falling edge captured on IC2
    if(is_CCIF(TIM4, IC_2)){                // IC2 : falling edge, SAME pin (TI1)       
        cap_curr = ICAP_read(ICAP_PIN, IC_2);

        // Ticks between the two edges, then scaled to usec.        
        counts = (cap_curr-cap_prev) + (ovf_cnt*timer_arr);
        timeInterval=counts*uTick;

        ovf_cnt    = 0; 
        clear_CCIF(TIM4, IC_2);
    }   
}