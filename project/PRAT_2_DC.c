#include "ecSTM32F4v2.h"

#define PIN_FAN        PA_0

enum { STOP, MID, FAST };

volatile float   duty_fan = 0.0f;
volatile float   duty_man = 0.0f;
volatile uint32_t     state = STOP;

// 3. flag and cmd
volatile int        tick = 0;
volatile char       cmd = 0;
volatile int    flag_btn = 0, flag_cmd = 0, flag_ui = 0;

volatile int        mode = 0;
volatile int        prev_btn_tick = 0;


typedef struct {
    int next;   // next state for input index 0~3
    float vel;    // duty [%]
} State_t;

State_t FSM[3] = {
    //next vel  
    { MID, 0.0f },  // S0
    { FAST, 0.5f },  // S1
    { STOP, 1.0f },  // S2
};


void Opertation1(void);
void command(void);
void ui_update(void);

void setup(void){
    MCU_init();

    // Outputs first : LED OFF, fan OFF, window CLOSED (PWM_init gives 50 %)
	PWM_init_us(PIN_FAN, 1000);		PWM_duty(PIN_FAN, 0.0f); // for both direction 0.5 is certain value

    // 2. USART
    USART2_init();

     // 4. TIMER
    TIM_UI_init(TIM1, 500);
}

int main(void){
    setup();
    printf("PRAT_2_DC_init\r\n");

    while(1){
        if(flag_btn){flag_btn = 0; Opertation1();}
        if(flag_cmd){flag_cmd = 0; command();}
        if(flag_ui){flag_ui = 0; ui_update();}
    }
    // PWM_duty(PIN_FAN, duty_fan);
    
}

void TIM1_UP_TIM10_IRQHandler(void){
    if(!is_UIF(TIM1)) return;
    tick ++;
    duty_fan = duty_man;

    // Fan control
    PWM_duty(PIN_FAN, duty_fan);

    if(tick % 6 == 0) flag_ui = 1;
    clear_UIF(TIM1);
}

void USART2_IRQHandler(void){
    if(is_USART_RXNE(USART2)){
        char c = USART_read(USART2);
        if(c != '\r' && c != '\n'){cmd = c; flag_cmd = 1;}
    }
}

// EXTI PC_13 button
void EXTI15_10_IRQHandler(void){
    if(is_pending_EXTI(BUTTON_PIN)){
        if(msTicks - prev_btn_tick > 200) {
            flag_btn = 1;
            

            prev_btn_tick = msTicks;
        }
        clear_pending_EXTI(BUTTON_PIN);
    }
}

void Opertation1(void){

    state = FSM[state].next;
    mode = state;
    duty_man = FSM[state].vel;

}

void command(void){

}

void ui_update(void){
    char buf[48];

    sprintf(buf, "MODE %s\r\n"
        ,(mode == STOP)? "STOP":(mode == MID)?"MID":"FAST");
    printf(buf);


}