/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : juyoung lee
Student ID       : 22200576
Created          : 12-17-2026
Language/ver     : C in VS Code

Description      : EC Test 3 (2026) Programming Test

                   Rename this file to  EC_Test3_yourID.c
/----------------------------------------------------------------*/


#include "stm32f411xe.h"


//==================================================================
//  EC Library Include
//==================================================================
// HINT: use  ecSTM32F4v2.h
// HINT: make sure you included all library, including ADC, ICAP etc
// YOUR CODE GOES HERE

#include"ecSTM32F4v2.h"


//==================================================================
// User GPIO Pin definitions
//==================================================================
// SW1
#define SW1			PD_2

// IR analog sensor, Ultrasonic TRIG / ECHO
#define IR			PA_1
#define TRIG		PB_9
#define ECHO		PA_6

// Gate : RC servo PWM
#define PWM_MOTOR     PA_5       // TIM2_CH2 (Configuration table: PA_1 = TIM2_CH2)

#define PWM_PERIOD    20          // [ms]  50 Hz
#define PULSE_MIN_US  500         // [us]  0 deg
#define PULSE_MAX_US  2500        // [us]  180 deg
#define GATE_OPEN 		0
#define GATE_CLOSED		90

// Siren : DC motor PWM, and the two direction pins
#define PIN_DC		        PA_9 // Motor B
#define PIN_DIR_A	        PB_10
#define PIN_DIR_B 	        PC_12

// Status LEDs : LED_0, LED_1, LED_2
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE

// BONUS - Countdown bar LEDs : LED_5, LED_6, LED_7
// YOUR CODE GOES HERE

// FND segments
// YOUR CODE GOES HERE

// FND digit select : FND_0 ~ FND_3
// YOUR CODE GOES HERE

enum {CLOSED, OPEN, COUNTDOWN};

volatile int mode = CLOSED;

// Ultra sonic
uint32_t uTick=10;
uint32_t timer_arr  = 65536;    // ticks per counter wrap (ARR+1)
volatile uint32_t ovf_cnt       = 0;        //counts overflows
volatile uint32_t cap_prev      = 0;        // CCR of the previous rising edge
volatile uint32_t cap_curr      = 0;        // CCR of the current rising edge
volatile uint32_t counts        = 0;        // [pulses]
volatile float timeInterval     = 0;        // [usec]

volatile int count          = 0;
volatile float duty         = 0;


//==================================================================
// Variables, functions
//==================================================================
// HINT: use   volatile uint32_t   instead of uint32_t if used in Interrupt ISR
// EXAMPLE:
volatile uint32_t tick_flag = 0;
volatile uint32_t ir_val    = 0;
volatile uint8_t  pc_cmd    = 0;
uint32_t cars      = 0;
uint32_t dist_cm   = 50;

volatile int dir   = 1;           // +1: increasing, -1: decreasing

volatile int tick_1000  = 0;
volatile int tick_100   = 0;
volatile int tick_count = 0;

uint8_t numDisplay1     = 0;
uint8_t numDisplay2     = 0;
uint8_t selectFND1      = 0;
uint8_t selectFND2      = 1;


// angle [deg] -> pulse width [us]   (integer math, no truncation issue)
uint32_t angle2pulse_us(int deg) {
	return PULSE_MIN_US + (uint32_t)((PULSE_MAX_US - PULSE_MIN_US) * deg / 180);
}

//==================================================================
//  Setup
//==================================================================
void setup(void){
	MCU_JK_init();
	// SW1 :

	// LEDs : status LEDs (BONUS: and the countdown bar)

	// FND : segments and digit select

	// Gate : RC servo.
	// 1. Servo PWM : TIM2 only for PWM (do NOT use TIM2 for UI)
	PWM_init(PWM_MOTOR, PWM_PERIOD);
	PWM_pulsewidth_us(PWM_MOTOR, angle2pulse_us(0));  // start at 0 deg

	// Siren : DC motor.
	// DC Motor
    GPIO_init_all(PIN_DIR_A, OUTPUT, SPEED_MEDIUM, PUSH_PULL, PULL_DOWN);
	GPIO_write	(PIN_DIR_A, HIGH);
	GPIO_init_all(PIN_DIR_B, OUTPUT, SPEED_MEDIUM, PUSH_PULL, PULL_DOWN);
	GPIO_write	(PIN_DIR_B, LOW);

    PWM_init_us(PIN_DC, 1000);
    PWM_duty(PIN_DC, 0.0f);
    GPIO_init(PIN_DIR_B, OUTPUT);
    GPIO_write(PIN_DIR_A, HIGH);
    GPIO_init(PIN_DIR_A, OUTPUT);
    GPIO_write(PIN_DIR_B, LOW);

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
    JADC_init(IR);
    PinName_t seqCHn[1] = {IR};
    JADC_sequence(seqCHn, 1);   
    JADC_trigger_init(TIM5, 20, ADC_RISE);

	// Other Setup
	// YOUR CODE GOES HERE
	

}


//==================================================================
//  Main
//==================================================================
int main(void){
	setup();
	printf("init!\r\n");

	cars = 0;
	tick_100 = msTicks;
	// YOUR CODE GOES HERE

	while(1){

		if(mode == CLOSED){
			JK_led_all_off();

			GPIO_write(JK_led_array[0], HIGH);
            GPIO_write(JK_led_array[1], LOW);
            GPIO_write(JK_led_array[2], LOW);
            GPIO_write(JK_led_array[3], LOW);

			PWM_duty(PIN_DC, 0.0f);
			PWM_pulsewidth_us(PWM_MOTOR, angle2pulse_us(GATE_CLOSED));  // start at 0 deg


			if(dist_cm < 10){
                printf("mode = OPEN\r\n");
                mode = OPEN;
				
				PWM_pulsewidth_us(PWM_MOTOR, angle2pulse_us(GATE_OPEN));  // start at 0 deg

            }
		}else if(mode == OPEN){
			GPIO_write(JK_led_array[0], LOW);
            GPIO_write(JK_led_array[1], HIGH);
            GPIO_write(JK_led_array[2], LOW);
            GPIO_write(JK_led_array[3], LOW);

			if(ir_val < 500){
                printf("mode = CLOSED\r\n");
                mode = COUNTDOWN;
				cars ++;
				tick_count = msTicks;
				count = 3;
            }
			PWM_duty(PIN_DC, 0.5f);

		}else if(mode == COUNTDOWN){
			GPIO_write(JK_led_array[0], LOW);
            GPIO_write(JK_led_array[1], LOW);
            GPIO_write(JK_led_array[2], HIGH);
            GPIO_write(JK_led_array[3], LOW);

			PWM_duty(PIN_DC, 1.0f);

			if(msTicks - tick_count > 1000){
                count --;

                tick_count = msTicks;
            }

			if(count == 3){
                JK_LED_write(7, HIGH);
                JK_LED_write(6, HIGH);
                JK_LED_write(5, HIGH);
            }else if(count == 2){
                JK_LED_write(7, LOW);
                JK_LED_write(6, HIGH);
                JK_LED_write(5, HIGH);
            }else if(count == 1){
                JK_LED_write(7, LOW);
                JK_LED_write(6, LOW);
                JK_LED_write(5, HIGH);
            }else{
                JK_LED_write(7, LOW);
                JK_LED_write(6, LOW);
                JK_LED_write(5, LOW);

                mode = CLOSED;
				PWM_pulsewidth_us(PWM_MOTOR, angle2pulse_us(GATE_CLOSED));  // start at 0 deg

            }
		}
		// YOUR CODE GOES HERE
		// YOUR CODE GOES HERE
		// YOUR CODE GOES HERE

		if(msTicks - tick_1000 > 1000){
            printf("Mode= %d,cars = %lu, dist= %lu, ir=%lu\r\n", mode, cars, dist_cm, ir_val);

            tick_1000 = msTicks;
        }

		if(msTicks - tick_100 > 100){

            // cal distance
            dist_cm = timeInterval / 58.0f;
            if(dist_cm > 99) dist_cm = 99;
            

            tick_100 = msTicks;
        }

		numDisplay1 = (int)cars % 10;
        numDisplay2 = (int)cars / 10.0;

		// print distance
        FND_select(selectFND1);
        FND_display(numDisplay1);
        delay_ms_HSI(3);  

        FND_select(selectFND2);
        FND_display(numDisplay2);
        delay_ms_HSI(3);

		// Print to the serial monitor every 1 sec
		//     e.g.  printf("MODE=%lu CARS=%lu DIST=%lu IR=%lu\r\n", ... );
		// HINT:  msTicks in ecSysTick2.h  is increasing at a 1 msec rate accurately.
		// You can use msTicks  to count every 1000 msec
	delay_ms(1);  // use this delay
	}
}




//==================================================================
//  Mode update, Output
//==================================================================
// HINT: count the car only at the moment the IR detection STARTS.
//       Remember the previous IR detection and compare it with the current one.
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE



//==================================================================
//  Gate : RC servo
//==================================================================
// HINT: the angle depends on the mode only : set the pulse width for
//       0 deg in CLOSED, and for 90 deg while the gate is open.
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE



//==================================================================
//  Timer Interrupt Service Routine
//==================================================================
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE


//==================================================================
//  ADC Interrupt Service Routine : the injected conversion is done
//==================================================================
void ADC_IRQHandler(void){
    if(is_ADC_JEOC()){
        ir_val = JADC_read(1);

        clear_ADC_JEOC();
    }
}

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
//  EXTI Interrupt Service Routine : SW1
//==================================================================
//sw1
void EXTI2_IRQHandler(void) {

    if (is_pending_EXTI(SW1_PIN_JK)) {   
		printf("sw1 pressed \r\n");

		mode = CLOSED;
		cars = 0;
        
		clear_pending_EXTI(SW1_PIN_JK);
	}

}



//==================================================================
//  USART2 Interrupt Service Routine : the command from the PC
//==================================================================
void USART2_IRQHandler(void){
	// HINT: 	comparing a character:
	//  		uint8_t ch = USART2_read();
	//			if(ch == 'O' || ch == 'o')	 etc..
	//
	// YOUR CODE GOES HERE
	// YOUR CODE GOES HERE

	if(is_USART_RXNE(USART2)){
        char c = USART_read(USART2);
        if (c >='a' && c<= 'z') c-=32;
		if(c == 'O'){
			mode = OPEN;
		}
		else if(c == 'R'){
			mode = CLOSED;
		}
    }
}
