/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Juyoung Lee
Student ID       : 22200576
Created          : 11-23-2026
Language/ver     : C in VS Code

Description      : EC Test 2 (2026) Programming Test

                   Rename this file to  EC_Test2_yourID.c
/----------------------------------------------------------------*/


#include "ecSTM32F4v2.h"

//==================================================================
// User GPIO Pin definitions
//==================================================================
// IR analog sensor, Ultrasonic TRIG / ECHO
#define IR_SEN		PA_1
#define TRIG		PB_9
#define ECHO		PA_6

// Siren : DC motor PWM, and the two direction pins
#define PIN_DC		PA_9
#define PIN_DIR_A	PB_10
#define PIN_DIR_B 	PC_12

enum { LOCK, COUNTDOWN, ALARM, UNLOCK};

// uint8_t numDisplay1     = 0;
// uint8_t numDisplay2     = 0;
// uint8_t numDisplay3     = 0;
// uint8_t numDisplay4     = 0;
// uint8_t selectFND1      = 0;
// uint8_t selectFND2      = 1;
// uint8_t selectFND3      = 0;
// uint8_t selectFND4      = 1;




//==================================================================
// Variables, functions
//==================================================================
// HINT: use   volatile uint32_t   instead of uint32_t if used in Interrupt ISR
// EXAMPLE: (you may change the variable's names)
volatile uint32_t 	tick_flag = 0;
volatile uint32_t	ir_val    = 0;
volatile int 		mode      = LOCK;
volatile uint32_t 	dist_cm   = 0;
// YOUR CODE GOES HERE

volatile int tick_1000;
volatile int door_intrusion = 0;


// Ultra sonic
uint32_t uTick=10;
uint32_t timer_arr  = 65536;    // ticks per counter wrap (ARR+1)
volatile uint32_t ovf_cnt       = 0;        //counts overflows
volatile uint32_t cap_prev      = 0;        // CCR of the previous rising edge
volatile uint32_t cap_curr      = 0;        // CCR of the current rising edge
volatile uint32_t counts        = 0;        // [pulses]
volatile float timeInterval     = 0;        // [usec]


//==================================================================
//  Setup
//==================================================================
void setup(void){
	MCU_JK_init();
	// Siren : DC motor. 
	PWM_init_us(PIN_DC, 1000);		PWM_duty(PIN_DC, 0.0f);

	GPIO_init_all(PIN_DIR_A, OUTPUT, SPEED_MEDIUM, PUSH_PULL, PULL_DOWN);
	GPIO_write	(PIN_DIR_A, HIGH);

	GPIO_init_all(PIN_DIR_B, OUTPUT, SPEED_MEDIUM, PUSH_PULL, PULL_DOWN);
	GPIO_write	(PIN_DIR_B, LOW);

	

	// Ultrasonic TRIG/ECHO
	// PWM: Test signal of period_ms of 50% duty 
    PWM_init(TRIG, 10);
    PWM_pulsewidth_us(TRIG, 10);

	
	

	// Input capture  rising edge TIn=ICn, tick = uTick usec    
    ICAP_init(ECHO, IC_RISE);
    ICAP_ICn_init(ECHO, IC_FALL, IC_2);     //TI1 -> IC2, falling
    ICAP_tick(ECHO, uTick);   
	timer_arr=TIM3->ARR + 1; // you must clear timer on TIM
	
	// IR analog sensor : JADC

}


//==================================================================
//  Main
//==================================================================
int main(void){
	setup();

	printf("System Initialized! \r\n");

	while(1){
		

		// Print to the serial monitor every 1 sec
		//     e.g.  printf("MODE=%lu IR=%lu DIST=%lu\r\n", ... );
		// HINT:  msTicks in ecSysTick2.h  is increasing at a 1 msec rate accurately.
		// You can use msTicks  to count every 1000 msec
		if(msTicks - tick_1000 > 1000) {
			printf("curr Mode: %d \r\n", mode);


			tick_1000 = msTicks;
		}

		// // 3) Write data
		// numDisplay1 = dist_cm % 10;
        // numDisplay2 = dist_cm / 10;

        // FND_select(selectFND1);
        // FND_display(numDisplay1);
        // delay_ms_HSI(3);  

        // FND_select(selectFND2);
        // FND_display(numDisplay2);
        // delay_ms_HSI(3);

		// delay_ms(1);  // use this delay
	}
}




//==================================================================
//  Mode update, Output 
//==================================================================
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE



//==================================================================
//  Timer Interrupt Service Routine 
//==================================================================
// void TIM2_IRQHandler(void){
//     if(!is_UIF(TIM2)) return;
// 	blink ^= 1;

// 	dist_cm = timeInterval / 58.0;
// 	printf("mode = %s dist_cm = %lu\r\n"
// 		, (mode==LOCK)?"LOCK":(mode==COUNTDOWN)?"COUNTDOWN":(mode==ALARM)?"ALARM":"UNLOCK"
// 		, dist_cm);

// 	if(dist_cm <= 3) {
// 		printf("doorintrusion\r\n");
// 		door_intrusion = 1;



// 	}
// 	else			door_intrusion = 0;

// 	if (mode == LOCK){
// 		for(int i = 3; i< 3; i++){
// 			if(i == 0) GPIO_write(pin_state_led[i], HIGH);
// 			else GPIO_write(pin_state_led[i], LOW);

// 			GPIO_write(pin_cnt_led[i], LOW);
// 		}

// 		PWM_duty(PIN_DC, 0.0f);
// 	}

// 	if(mode == ALARM){ // Alarm
// 		PWM_duty(PIN_DC, blink? 1.0f: 0.5f);
// 	}

// 	if(mode == UNLOCK){
// 		for(int i = 3; i< 3; i++){
// 			if(i == 2) GPIO_write(pin_state_led[i], HIGH);
// 			else GPIO_write(pin_state_led[i], LOW);

// 			GPIO_write(pin_cnt_led[i], LOW);
// 		}
// 		PWM_duty(PIN_DC, 0.0f);
// 	}

//     clear_UIF(TIM2);
// }


//==================================================================
//  ADC Interrupt Service Routine : the injected conversion is done
//==================================================================
	// YOUR CODE GOES HERE
	// YOUR CODE GOES HERE


//==================================================================
//  Input Capture Interrupt Service Routine : the ECHO pulse
//==================================================================
void TIM3_IRQHandler(void){
    if(is_UIF(TIM3)){
        ovf_cnt++;
        clear_UIF(TIM3);
    }

    // Rising edge captured on IC1
    if(is_CCIF(TIM3, IC_1)){                    // IC1 : rising edge, SAME pin (TI1)
        cap_prev = ICAP_read(ECHO, IC_1);

        ovf_cnt = 0;

        clear_CCIF(TIM3,IC_1);                                
    }
    // Falling edge captured on IC2
    if(is_CCIF(TIM3, IC_2)){                // IC2 : falling edge, SAME pin (TI1)       
        cap_curr = ICAP_read(ECHO, IC_2);

        // Ticks between the two edges, then scaled to usec.        
        counts = (cap_curr-cap_prev) + (ovf_cnt*timer_arr);
        timeInterval=counts*uTick;

        ovf_cnt    = 0; 
        clear_CCIF(TIM3, IC_2);
    }   

    clear_UIF(TIM3);
}

//==================================================================
//  EXTI Interrupt Service Routines : SW1 and SW2
//==================================================================
void EXTI4_IRQHandler(void) {

	if (is_pending_EXTI(SW2_PIN_JK)) {   
		printf("sw2 pressed \r\n");

		mode = UNLOCK;

        clear_pending_EXTI(SW2_PIN_JK);
	}
}

//sw1
void EXTI2_IRQHandler(void) {

    if (is_pending_EXTI(SW1_PIN_JK)) {   
		printf("sw1 pressed \r\n");

		mode = LOCK;
        
		clear_pending_EXTI(SW1_PIN_JK);
	}

}
