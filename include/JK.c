#include"JK.h"

PinName_t JK_led_array[8]       = {PC_0, PC_1, PC_2, PC_3, PB_12, PB_13, PB_14, PB_15};
PinName_t JK_pinFND[8]          = {PB_0, PB_1, PB_2, PB_3, PB_4, PB_5, PB_6, PB_7};
PinName_t JK_selectFND[4]       = {PA_10, PA_11, PC_4, PC_3};

void JK_LED_init(void){
    // LED Initialize
    for (int i=0; i<8; i++){
		GPIO_init		(JK_led_array[i], OUTPUT);
		GPIO_pupd       (JK_led_array[i], NO_PUPD);      
        GPIO_otype      (JK_led_array[i], PUSH_PULL);      
        GPIO_ospeed     (JK_led_array[i], SPEED_MEDIUM);     
	}
}

// led_num = 0 - 7
void JK_LED_write(int led_num, int output){
    GPIO_write(JK_led_array[led_num], output);
}

void JK_led_all_off(){
    GPIO_write(JK_led_array[0], LOW);
    GPIO_write(JK_led_array[1], LOW);
    GPIO_write(JK_led_array[2], LOW);
    GPIO_write(JK_led_array[3], LOW);
    GPIO_write(JK_led_array[4], LOW);
    GPIO_write(JK_led_array[5], LOW);
    GPIO_write(JK_led_array[6], LOW);
    GPIO_write(JK_led_array[7], LOW);
}