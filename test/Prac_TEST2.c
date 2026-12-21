#include "ecSTM32F4v2.h"

#define IR                  PA_1 // 5V, 3.3v 
#define TRIG                PB_9 // Ultra sonic 5.0v only
#define ECHO                PA_6

#define PIN_DC		        PA_9 // Motor B
#define PIN_DIR_A	        PB_10
#define PIN_DIR_B 	        PC_12

enum {LOCK, COUNTDOWN, ALAM, UNLOCK};



volatile int mode = LOCK;

volatile int ir_val         = 4000;
volatile int ir_ready       = 0;
volatile float dist_cm      = 50.0f;

// Ultra sonic
uint32_t uTick=10;
uint32_t timer_arr  = 65536;    // ticks per counter wrap (ARR+1)
volatile uint32_t ovf_cnt       = 0;        //counts overflows
volatile uint32_t cap_prev      = 0;        // CCR of the previous rising edge
volatile uint32_t cap_curr      = 0;        // CCR of the current rising edge
volatile uint32_t counts        = 0;        // [pulses]
volatile float timeInterval     = 0;        // [usec]


uint8_t numDisplay1     = 0;
uint8_t numDisplay2     = 0;
uint8_t selectFND1      = 0;
uint8_t selectFND2      = 1;


volatile int count      = 0;
volatile float duty       = 0;

volatile int tick_1000  = 0;
volatile int tick_100   = 0;
volatile int tick_count = 0;

void setup(void){
    MCU_JK_init();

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

}

int main(void){
    setup();
    printf("init!\r\n");
    tick_100 = msTicks;


    while(1){

        if(mode == LOCK){
            JK_led_all_off();
            GPIO_write(JK_led_array[0], HIGH);
            PWM_duty(PIN_DC, 0.0f);

            if(((ir_val < 500) && (ir_ready) )|| (dist_cm < 3.0f)){
                printf("mode = COUNTDOWN\r\n");
                mode = COUNTDOWN;
                ir_ready = 0;
                count = 3;
                tick_count = msTicks;
            }
        }else if(mode == COUNTDOWN){
            GPIO_write(JK_led_array[0], LOW);
            GPIO_write(JK_led_array[1], HIGH);
            GPIO_write(JK_led_array[2], LOW);
            GPIO_write(JK_led_array[3], LOW);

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

                mode = ALAM;
            }
        }else if(mode == ALAM){
            GPIO_write(JK_led_array[0], LOW);
            GPIO_write(JK_led_array[1], LOW);
            GPIO_write(JK_led_array[2], HIGH);
            GPIO_write(JK_led_array[3], LOW);

            if(msTicks - tick_1000 > 1000){
                led_toggle(JK_led_array[7]);        
                led_toggle(JK_led_array[6]);
                led_toggle(JK_led_array[5]);

                if(duty == 1.0f){
                    duty = 0.5f;
                } else {
                    duty = 1.0f;
                }
                PWM_duty(PIN_DC, duty);

                tick_1000 = msTicks;
            }
            

        }else if(mode == UNLOCK){
            JK_led_all_off();

            GPIO_write(JK_led_array[0], LOW);
            GPIO_write(JK_led_array[1], LOW);
            GPIO_write(JK_led_array[2], LOW);
            GPIO_write(JK_led_array[3], HIGH);

        }


        if(msTicks - tick_1000 > 1000){
            printf("Mode= %d,ir = %d, dist= %f\r\n", mode, ir_val, dist_cm);

            tick_1000 = msTicks;
        }


        if(msTicks - tick_100 > 100){

            // cal distance
            dist_cm = timeInterval / 58.0f;
            if(dist_cm > 99) dist_cm = 99;
            numDisplay1 = (int)dist_cm % 10;
            numDisplay2 = (int)dist_cm / 10.0;

            tick_100 = msTicks;
        }

        // print distance
        FND_select(selectFND1);
        FND_display(numDisplay1);
        delay_ms_HSI(3);  

        FND_select(selectFND2);
        FND_display(numDisplay2);
        delay_ms_HSI(3);
    }

}

void ADC_IRQHandler(void){
    if(is_ADC_JEOC()){
        ir_val = JADC_read(1);
        
        ir_ready = 1;
        clear_ADC_JEOC();
    }
}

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
