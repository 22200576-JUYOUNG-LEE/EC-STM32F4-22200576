#include"ecSTM32F4v2.h"

#define PIN_LIGHT   PA_0
#define PIN_MOIST   PA_1
#define PIN_DHT     PA_6


#define DHT_FAULT   3

volatile int        flag_dht = 0, flag_ui = 0;
volatile int        tick = 0;
volatile uint32_t   raw_light, raw_moist;
volatile int        light = 0, moist = 0;

volatile uint32_t   temp = 0, hum = 0;

volatile int        dhtFail = 0;

void read_dht(void);
void report(void);

void setup(void){

    RCC_PLL_init();
    SysTick_init();

    USART2_init();

    DHT11_init(PIN_DHT);

    JADC_init(PIN_LIGHT);
    JADC_init(PIN_MOIST);
    PinName_t seq[2] = {PIN_LIGHT, PIN_MOIST};
    JADC_sequence(seq, 2);
    JADC_trigger_init(TIM5, 125,ADC_RISE);
    
    TIM_UI_init(TIM1, 500);
    
}

int main(void){
    setup();
    printf("5_ADC_init\r\n");

    while(1){
        if(flag_dht)        {flag_dht = 0; read_dht();}
        else if(flag_ui)    {flag_ui  = 0; report();}
    }

}

void TIM1_UP_TIM10_IRQHandler(void){
    if(!is_UIF(TIM1)) return;
    tick ++;

    light = raw_light * 100 / 4095;
	moist = raw_moist * 100 / 4095;

    if(tick % 6 == 0){ flag_dht = 1; flag_ui = 1;}
    clear_UIF(TIM1);
}

void ADC_IRQHandler(void){
    if(!is_ADC_JEOC()) return;
    
    raw_light = (raw_light * 7 + JADC_read(1)) / 8;
    raw_moist = (raw_moist * 7 + JADC_read(2)) / 8;
    
    clear_ADC_JEOC();
}

void read_dht(void){
    int r = DHT11_read();

    if(r == DHT11_OK){
        temp    = DHT11_temperature();
        hum     = DHT11_humidity();

        if(dhtFail > DHT_FAULT) printf("DHT11 recovered\r\n");
        dhtFail = 0;
    }
    else if(r != DHT11_ERR_TOOSOON){
        dhtFail++;
        printf("DHT11 invalid (err %d)\r\n", r);
        if(dhtFail == DHT_FAULT) printf("DHT11 FAULT : AUTO -> fan ON, window OPEN\r\n");
    }

}

void report(void){
    printf("T = %lu| H = %lu|L = %d| M = %d\r\n", temp, hum, light, moist);
}