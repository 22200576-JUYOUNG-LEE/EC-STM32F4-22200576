/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Won Bitna
Student ID       : 22400462
Created          : 11-23-2026
Language/ver     : C in VS Code

Description      : EC Test 2 (2026) Programming Test

                   Rename this file to  EC_Test2_yourID.c
/----------------------------------------------------------------*/


#include "stm32f411xe.h"

//==================================================================
//  EC Library Include
//==================================================================
// HINT: use  ecSTM32F4v2.h
// HINT: make sure you included all library, including ADC etc
// YOUR CODE GOES HERE
#include "ecSTM32F4v2.h"


//==================================================================
// User GPIO Pin definitions
//==================================================================
// SW1, SW2
#define SW1         PD_2
#define SW2         PA_4

// IR analog sensor, Ultrasonic TRIG / ECHO
#define IR_SEN      PA_1
#define TRIG      PB_9
#define ECHO      PA_6

// Siren : DC motor PWM, and the two direction pins
#define IR      PA_1
#define TRIG   PB_9
#define ECHO   PA_6
#define SIREN_SPEED         PA_9
#define SIREN_DIR_A   PB_10
#define SIREN_DIR_B   PC_12

// Status LEDs : LED_0, LED_1, LED_2
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE
#define LED0   PC_0
#define LED1   PC_1
#define LED2   PC_2

// Countdown bar LEDs : LED_5, LED_6, LED_7
// YOUR CODE GOES HERE
#define LED5   PB_13
#define LED6   PB_14
#define LED7   PB_15

#define MODE0   0
#define MODE1   1
#define MODE2   2
#define MODE3   3

// FND segments
// YOUR CODE GOES HERE
// FND segment pins (a~g, dot)
PinName_t pinFND[8]    = {PB_0, PB_1, PB_2, PB_3, PB_4, PB_5, PB_6, PB_7};

// FND digit select : FND_0 ~ FND_3
// YOUR CODE GOES HERE
// FND selection pins (FND0~FND3)
PinName_t selectFND[4] = {PA_10, PA_11, PC_4, PC_3};

//==================================================================
// Variables, functions
//==================================================================
// HINT: use   volatile uint32_t   instead of uint32_t if used in Interrupt ISR
// EXAMPLE: (you may change the variable's names)
volatile uint32_t tick_flag = 0;
volatile uint32_t ir_val    = 0;
volatile uint32_t counts    = 0;
volatile uint32_t mode      = 0;
float dist_cm   = 0;
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE
volatile float targetPWM = 0;    
volatile uint32_t mode1_start_msTicks = 0;
volatile uint32_t mode2_start_msTicks = 0;
volatile uint32_t count_msTicks = 0;
volatile uint32_t print_msTicks = 0;
volatile float duty = 0.0;
volatile uint32_t count_timer = 0;

uint32_t timer_arr  = 65536;    // ticks per counter wrap (ARR+1)
uint32_t uTick = 10;

uint8_t ten = 0;
uint8_t one = 0;


// volatile uint32_t ovf_cnt = 0;      //counts overflows
volatile uint32_t cap_prev   = 0;   // CCR of the previous rising edge
volatile uint32_t cap_curr    = 0;  // CCR of the current falling edge
volatile float timeInterval = 0;    // [usec]
volatile uint8_t  _started   = 0;   
volatile uint8_t ir_ready = 0;
volatile uint8_t dist_ready = 0;
volatile uint32_t prev_mode = 10;
volatile uint8_t fnd_digit = 1;


void all_led_off(void);

//==================================================================
//  Setup
//==================================================================
void setup(void){
   RCC_PLL_init();               // System Clock = 84MHz
   SysTick_init();               // SysTick, 1 msec

   // USART2, 9600 baud
   USART_init(USART2, PA_2, PA_3, 9600);
   // SW1, SW2 : 
   GPIO_init(SW1, INPUT);
   GPIO_pupd(SW1, PULL_UP);
   EXTI_init(SW1, FALL, 3);
   GPIO_init(SW2, INPUT);
   GPIO_pupd(SW2, PULL_UP);
   EXTI_init(SW2, FALL, 4);
   // LEDs : status LEDs and the countdown bar
   GPIO_init(LED0, OUTPUT);
   GPIO_init(LED1, OUTPUT);
   GPIO_init(LED2, OUTPUT);
   GPIO_init(LED5, OUTPUT);
   GPIO_init(LED6, OUTPUT);
   GPIO_init(LED7, OUTPUT);

   GPIO_otype(LED0, PUSH_PULL);
   GPIO_otype(LED1, PUSH_PULL);
   GPIO_otype(LED2, PUSH_PULL);
   GPIO_otype(LED5, PUSH_PULL);
   GPIO_otype(LED6, PUSH_PULL);
   GPIO_otype(LED7, PUSH_PULL);

   // FND : segments and digit select
   FND_init(pinFND);
   FND_select_init(selectFND);
   for(int i=0; i<8; i++){
      GPIO_otype(pinFND[i], PUSH_PULL);
   }
   for(int i=0; i<4; i++){
      GPIO_otype(selectFND[i], PUSH_PULL);
   }

   // Siren : DC motor. 
    PWM_init(SIREN_SPEED, 1);
    PWM_duty(SIREN_SPEED, 0.0f);
   GPIO_init(SIREN_DIR_A, OUTPUT);
   GPIO_init(SIREN_DIR_B, OUTPUT);
   GPIO_write(SIREN_DIR_A, HIGH);
   GPIO_write(SIREN_DIR_B, LOW);

   // Ultrasonic TRIG/ECHO
    PWM_init(TRIG, 50);
    PWM_pulsewidth_us(TRIG, 10);
    ICAP_init(ECHO, IC_RISE);
    ICAP_ICn_init(ECHO, IC_FALL, IC_2);
    ICAP_tick(ECHO, uTick);      

   // IR analog sensor : JADC
    JADC_init(IR);
    PinName_t seqCHn[1] = {IR};
    JADC_sequence(seqCHn, 1);   
   // JADC_trigger_init(TIM4, 20, ADC_RISE);      ????????
    JADC_trigger_init(TIM5, 20, ADC_RISE);

   // Other Setup
   // YOUR CODE GOES HERE
   timer_arr=TIM3->ARR + 1;
}


//==================================================================
//  Main
//==================================================================
int main(void){
   setup();

   // YOUR CODE GOES HERE
   all_led_off();
   duty = 0.5f;

   while(1){
      // YOUR CODE GOES HERE
      // YOUR CODE GOES HERE
      // YOUR CODE GOES HERE      

      if(mode != prev_mode){
           prev_mode = mode;
      
           if(mode == MODE1){
               mode1_start_msTicks = msTicks;
            count_msTicks = msTicks;
            counts = 3;
           }
       }

      if(mode == MODE0){
         all_led_off();
         GPIO_write(LED0, HIGH);
         PWM_duty(SIREN_SPEED, 0.0f);
      } else if(mode == MODE1){
         all_led_off();
         GPIO_write(LED0, HIGH);
         PWM_duty(SIREN_SPEED, 0.0f);

         // update count for LED every 1sec
          if((msTicks - count_msTicks) >= 1000){
              count_msTicks = msTicks;
              if(counts > 1){
                  counts--;
              }
          }
         if(counts == 3){
            GPIO_write(LED7, HIGH);
            GPIO_write(LED6, HIGH);
            GPIO_write(LED5, HIGH);
         } else if(counts == 2){
            GPIO_write(LED7, LOW);
            GPIO_write(LED6, HIGH);
            GPIO_write(LED5, HIGH);
         } else if(counts == 1){
            GPIO_write(LED7, LOW);
            GPIO_write(LED6, LOW);
            GPIO_write(LED5, HIGH);
         }
                  
          if((msTicks - mode1_start_msTicks) >= 3000){
              mode = MODE2;
              prev_mode = MODE2;
              mode2_start_msTicks = msTicks;

            GPIO_write(LED0, LOW);
            GPIO_write(LED1, LOW);
            GPIO_write(LED2, LOW);

            GPIO_write(LED5, HIGH);
             GPIO_write(LED6, HIGH);
             GPIO_write(LED7, HIGH);

            duty = 0.5f;
            PWM_duty(SIREN_SPEED, duty);
          }
      } else if(mode == MODE2){
         GPIO_write(LED0, LOW);
         GPIO_write(LED1, HIGH);
         GPIO_write(LED2, LOW);

         if(msTicks - mode2_start_msTicks >= 1000){
            mode2_start_msTicks = msTicks;
            led_toggle(LED5);
            led_toggle(LED6);
            led_toggle(LED7);

            if(duty == 1.0f){
               duty = 0.5f;
            } else {
               duty = 1.0f;
            }
            PWM_duty(SIREN_SPEED, duty);
         }
         
      } else if(mode == MODE3){
         all_led_off();
         GPIO_write(LED2, HIGH);
         PWM_duty(SIREN_SPEED, 0.0f);
      }

      if (mode == MODE0){
         if((ir_ready && ir_val < 300) || (dist_ready && dist_cm <= 3.0f)){
            mode = MODE1;
            tick_flag = 1;
            dist_ready = 0;
            ir_ready = 0;
         }
      }

      dist_cm = timeInterval / 58.0;     // (cm)

      ten = (int)(dist_cm / 10) % 10;
      one = (int)dist_cm % 10;
      

      FND_select(fnd_digit);

      if(fnd_digit == 1){
         FND_display(ten);
         fnd_digit = 0;
      } else {
         FND_display(one);
         fnd_digit = 1;
      }

      // Print to the serial monitor every 1 sec
      //     e.g.  printf("MODE=%lu IR=%lu DIST=%lu\r\n", ... );
      // HINT:  msTicks in ecSysTick2.h  is increasing at a 1 msec rate accurately.
      // You can use msTicks  to count every 1000 msec
      if(msTicks - print_msTicks >= 1000){
         printf("MODE=%lu IR=%lu DIST=%.2f\r\n", mode, ir_val, dist_cm);
         print_msTicks = msTicks;
      }
      delay_ms(1);  // use this delay
   }
}


// Ultrasonic
void TIM3_IRQHandler(void){

    // Counter Overflow
    if(is_UIF(TIM3)){
        clear_UIF(TIM3);
    }

    // Rising Edge
    if(is_CCIF(TIM3, IC_1)){
        cap_prev = ICAP_read(ECHO, IC_1);
        _started = 1;
        clear_CCIF(TIM3, IC_1);
    }

    // Falling Edge
    if(is_CCIF(TIM3, IC_2)){
        cap_curr = ICAP_read(ECHO, IC_2);

        // Calculate counts
        if(_started){
            if(cap_curr >= cap_prev){
                count_timer = cap_curr - cap_prev;
            }
            else{
                count_timer = timer_arr - cap_prev + cap_curr;
            }

            // Calulate timeInterval
            timeInterval = count_timer * uTick;
         dist_ready = 1;
            _started = 0;
        }
        clear_CCIF(TIM3, IC_2);
    }
}


void all_led_off(void){
   GPIO_write(LED0, LOW);
   GPIO_write(LED1, LOW);
   GPIO_write(LED2, LOW);
   GPIO_write(LED5, LOW);
   GPIO_write(LED6, LOW);
   GPIO_write(LED7, LOW);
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
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE
   // // pwm for motor input 
   // float duty = fabsf(SIREN_DIR_A - targetPWM);    
   // PWM_duty(SIREN_SPEED, duty);

//==================================================================
//  ADC Interrupt Service Routine : the injected conversion is done
//==================================================================
   // YOUR CODE GOES HERE
   // YOUR CODE GOES HERE
void ADC_IRQHandler(void){
    if(is_ADC_JEOC()){
        ir_val = JADC_read(1);
      ir_ready = 1;
        clear_ADC_JEOC();
    }
}


//==================================================================
//  Input Capture Interrupt Service Routine : the ECHO pulse
//==================================================================
// YOUR CODE GOES HERE
// YOUR CODE GOES HERE


//==================================================================
//  EXTI Interrupt Service Routines : SW1 and SW2
//==================================================================
   // YOUR CODE GOES HERE
   // YOUR CODE GOES HERE
void EXTI2_IRQHandler(void) {
    if (is_pending_EXTI(SW1)) {   // Check SW1 interrupt
      mode = MODE3;   // unlock
      clear_pending_EXTI(SW1);
    }
}
void EXTI4_IRQHandler(void) {
    if (is_pending_EXTI(SW2)) {   // Check SW2 interrupt
      mode = MODE0;   // lock
      clear_pending_EXTI(SW2);
    }
}
