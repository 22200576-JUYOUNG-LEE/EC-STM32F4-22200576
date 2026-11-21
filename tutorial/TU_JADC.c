/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : [ YOUR NAME GOES HERE !!!!!]
Created          : 10-23-2026
Modified         : 00-00-2026 [WRITE THE DATE!!!!]
Language/ver     : C in VS Code

Description      : Tutorial - ADC timer-triggered + interrupt, injected group (ecADC2)

/----------------------------------------------------------------*/
#include "ecSTM32F4v2.h"
#include "ecADC2.h"

#define CDS_PIN PA_0
#define MISTURE_PIN PA_1


//Analog Sensor parameter//
volatile uint32_t value1, value2;
PinName_t seqCHn[2] = {CDS_PIN, MISTURE_PIN}; // JDR1 = light, JDR2 = misture

void setup(void);

int main(void) {
	// Initialiization --------------------------------------------------------
	setup();

	// Inifinite Loop ----------------------------------------------------------
	while(1){
		printf("value1 = %lu \r\n",value1);
		printf("value2 = %lu \r\n",value2);
		printf("\r\n");

		delay_ms(1000);
	}
}

// Initialiization
void setup(void)
{
	RCC_PLL_init();         // System Clock = 84MHz
	USART2_init();			// UART2 Init
	SysTick_init();			// SysTick Init

	// JADC Init  Default: SW trigger, no interrupt
	JADC_init(CDS_PIN);
	JADC_init(MISTURE_PIN);

	// JADC channel sequence setting
	JADC_sequence(seqCHn, 2);

	// HW trigger : TIM5 TRGO @ 1msec - enables JEOC interrupt
	JADC_trigger_init(TIM5, 125, ADC_RISE);
}


void ADC_IRQHandler(void){
	if(is_ADC_JEOC()){		// one JEOC after the whole sequence
		value1 = JADC_read(1);
		value2 = JADC_read(2);
		clear_ADC_JEOC();
	}
}

