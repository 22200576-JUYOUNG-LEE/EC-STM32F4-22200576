#include "ecSTM32F4v2.h"

#define PIN_IR_RIGHT    PA_1
#define PIN_IR_LEFT     PA_0

volatile int    raw_color_R = 0;
volatile int    raw_color_L = 0;

volatile int    color_R = 0;
volatile int    color_L = 0;

volatile int    tick_1000 = 0;

void report(void);


void setup(void){

    MCU_init();

    JADC_init(PIN_IR_RIGHT);
    JADC_init(PIN_IR_LEFT);
    PinName_t seq[2] = {PIN_IR_RIGHT, PIN_IR_LEFT};
    JADC_sequence(seq, 2);
    JADC_trigger_init(TIM5, 125, ADC_RISE);
}

int main(void){
    setup();
    printf("PRAT_3_IR_init\r\n");

    while(1){
        if(msTicks - tick_1000 > 1000){
            printf("IR_R = %d%%\r\n", color_R);
            printf("IR_L = %d%%\r\n", color_L);

            tick_1000 = msTicks;
        }
    }
}

void ADC_IRQHandler(void){
    if(!is_ADC_JEOC()) return;
    
    raw_color_R = (raw_color_R * 7 + JADC_read(1))/ 8;
    raw_color_L = (raw_color_L * 7 + JADC_read(2)) / 8;

    color_R = raw_color_R *100 / 4095;
    color_L = raw_color_L *100 / 4095;
    
    clear_ADC_JEOC();
}
