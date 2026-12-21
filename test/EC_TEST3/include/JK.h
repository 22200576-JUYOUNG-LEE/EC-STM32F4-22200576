#ifndef __JK_H
#define __JK_H

#include "ecPinNames.h"   // PinName_t
#include "ecGPIO2.h"   

extern PinName_t JK_led_array[8];
extern PinName_t JK_pinFND[8];
extern PinName_t JK_selectFND[4];

void JK_LED_init(void);             
void JK_LED_write(int led_num, int output);
void JK_led_all_off(void);

#endif