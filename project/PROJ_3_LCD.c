#include "ecSTM32F4v2.h"

volatile uint32_t   uiflag = 1;



void lcd_update(void);

void setup(void){

    RCC_PLL_init();
    SysTick_init();

    I2C1_init();
    LCD_init();

}

int main(void){
    setup();

    while(1){
        if(uiflag){uiflag = 0; lcd_update();}
    }
}

void lcd_update(void){
    char l1[17], l2[17];

    snprintf(l1, sizeof l1, "%-16s","HELLO");
    snprintf(l2, sizeof l2, "%-16s","WORLD!");

    LCD_setCursor(0,0); LCD_print(l1);
    LCD_setCursor(0,1); LCD_print(l2);

}
