/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Juyoung Lee
Created          : 05-03-2021
Modified         : 10-01-2026 
Language/ver     : C++ in VS Code

Description      : STM32 F411 Library
/----------------------------------------------------------------*/


#ifndef __EC_STM_H
#define __EC_STM_H

// STM built-In Library
#include "stm32f4xx.h"
#include "stm32f411xe.h"
#include "math.h"
#include <string.h>
#include <stdio.h>

// EC course Library
#include "ecPinNames.h"
#include "ecRCC2.h"
#include "ecGPIO2.h"
#include "ecEXTI2.h"
#include "ecSysTick2.h"
#include "ecStepper2.h"
#include "ecUART2.h"
#include "ecTIM2.h"
#include "ecPWM2.h"
#include "ecICAP2.h"
#include "ecADC2.h"
#include "ecDHT11.h"
#include "ecI2C2.h"
#include "JK.h"


#define BUTTON_PIN              PC_13
#define LED_PIN                 PA_5

#define SW2_PIN_JK              PA_4
#define SW1_PIN_JK              PD_2

#define LED_PIN_JK              PB_12

#define PHOTO_PIN_JK            PA_0

#define EXTI_NUM_STATE          10
#define EXTI_TIME_PREIOD        1000        // [ms]




static inline void MCU_JK_init(void){

    // CLOCK PLL 84MHz
    RCC_PLL_init();

    // SysTick 1msec for delay 
    SysTick_init();  

    // UART
    USART2_init();
    
    // Switch1 = PD_2, Switch2 = PA_4
    GPIO_init(SW1_PIN_JK, INPUT);
    GPIO_pupd(SW1_PIN_JK, PULL_UP);    
    EXTI_init(SW1_PIN_JK, FALL, 10);

    GPIO_init(SW2_PIN_JK, INPUT);
    GPIO_pupd(SW2_PIN_JK, PULL_UP);
    EXTI_init(SW2_PIN_JK, FALL, 10);

    JK_LED_init();

    // photo sensor
    // initialize the pushbutton pin as an input:
	GPIO_init(PHOTO_PIN_JK, INPUT);  
	GPIO_pupd(PHOTO_PIN_JK, PULL_UP);

    // Segment init
    FND_display_init(JK_pinFND);
    FND_select_init(JK_selectFND);

    
}

static inline void MCU_init(void){
    // CLOCK PLL 84MHz
    RCC_PLL_init();
    
    // SysTick 1msec for delay 
    SysTick_init();    
    
    // Serial communication 
    USART1_init();
    USART2_init();
    
    // Button PC13
    GPIO_init(BUTTON_PIN, INPUT);
    GPIO_pupd(BUTTON_PIN, PULL_UP);  
      
    EXTI_init(BUTTON_PIN, FALL, 10);
    
    // LED PA5
    GPIO_init   (LED_PIN, OUTPUT);   
    GPIO_pupd   (LED_PIN, PULL_DOWN);
    GPIO_otype  (LED_PIN, PUSH_PULL);
    GPIO_ospeed (LED_PIN, SPEED_MEDIUM); 


}

#endif



 