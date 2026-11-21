/**
 ******************************************************************************
 * @file    EC2026_SmartFARM.c
 * @brief   Smart-Farm Management System (STM32F411RE)
 *          - AUTO   : LED by light sensor, vent by temperature / humidity
 *          - MANUAL : LED, fan, window by Bluetooth command
 *          - ALARM  : soil DRY -> LED blink, LCD "ADD WATER"
 * @author  Juyoung Lee / Daejin Kim
 * @date    2026-11-21
 ******************************************************************************
 */

#include "ecSTM32F4v2.h"
#include <stdio.h>
#include <string.h>

// ---------------- Pins ----------------
#define LED_PANEL   PB_7        // TIM4 CH2 PWM (moved from PB_5 : conflicts with servo TIM3 CH2)
#define FAN_PIN     PA_15       // TIM2 CH1 PWM -> L9110
#define SERVO_PIN   PC_7        // TIM3 CH2 PWM, 50 Hz
#define LIGHT_PIN   PA_0        // ADC1 injected -> JDR1
#define MOIST_PIN   PA_1        // ADC1 injected -> JDR2
#define DHT_PIN     PA_6        // DHT11 data

// ---------------- Thresholds ----------------
#define MOIST_INVERT 1          // sensor ADC rises when dry -> use 100 - value

#define T_HIGH      27          // vent ON  : T > 27 OR  H > 53
#define T_LOW       25          // vent OFF : T < 25 AND H < 50
#define H_HIGH      53
#define H_LOW       50

#define DRY_TH      30          // moisture < 30 % for 5 s -> DRY
#define WET_TH      40          // moisture > 40 % for 5 s -> clear

// light L (0~100 %) : the higher, the darker
#define DARK_ON     40          // MID    -> DARK   : L > 40
#define DARK_OFF    (DARK_ON - 5)       // DARK   -> MID    : L < 35
#define BRIGHT_OFF  20          // BRIGHT -> MID    : L > 20
#define BRIGHT_ON   (BRIGHT_OFF - 5)    // MID    -> BRIGHT : L < 15

// ---------------- Timing (1 tick = 500 ms) ----------------
#define TICK_5S     10          // 5 s : AUTO detect, DRY / WET decision
#define TICK_MIN_ON 20          // 10 s : LED minimum on-time
#define TICK_DHT    6           // 3 s : DHT11 read period (avoid TOOSOON)
#define TICK_REPEAT 4           // 2 s : "ADD WATER" repeat period

#define DHT_FAULT   3           // 3 consecutive failures -> fault

// ---------------- Outputs ----------------
#define FAN_DUTY    0.8f
#define SERVO_OPEN  1500        // us
#define SERVO_CLOSE 500         // us

enum {AUTO, MANUAL};
enum {DARK, MID, BRIGHT};

// ---------------- Event flags (ISR -> main) ----------------
volatile int cmdFlag = 0, dhtFlag = 0, uiFlag = 0;
volatile char cmd = 0;

// ---------------- State variables ----------------
volatile int mode     = MANUAL; // default MANUAL
volatile int autoWait = 0;      // remaining detect ticks after 'A'
volatile int alarmDry = 0;      // 1 : DRY alarm
volatile int alarmAck = 0;      // 1 : 'K' received, stop repeat message
volatile int zone     = MID;    // AUTO light zone (hysteresis)
volatile int vent     = 0;      // AUTO vent state

volatile int manFan = 0, manWin  = 0;   // MANUAL command
volatile int fanOn  = 0, winOpen = 0;   // actual output

volatile float manDuty = 0.0f, autoDuty = 0.0f, ledDuty = 0.0f;

// ---------------- Sensor values ----------------
volatile int lightRaw = 0, moistRaw = 0;    // ADC moving average (0~4095)
volatile int light = 0, moist = 0;          // %
volatile int temp  = 0, hum   = 0;          // DHT11 last valid value

// ---------------- Counters ----------------
volatile uint32_t tick = 0;     // +1 every 500 ms
volatile int blink  = 0;        // toggles every tick (1 s period)
volatile int dryCnt = 0, wetCnt = 0;
volatile int onTicks = 0;       // LED on ticks (minimum on-time)
volatile int dhtFail = 0;       // consecutive DHT11 failures
volatile int dhtFailTotal = 0;  // total DHT11 failures

void setup(void);
void command(char c);
void read_dht(void);
void report(void);
void lcd_update(void);
void send(const char *s);


int main(void){
	setup();
	send("SMART FARM READY (MANUAL)\r\n");

	while(1){
		if(cmdFlag){ cmdFlag = 0; command(cmd); }           // Bluetooth / PC command
		if(dhtFlag){ dhtFlag = 0; read_dht();   }           // DHT11 every 3 s, never inside an ISR
		if(uiFlag) { uiFlag  = 0; report(); lcd_update(); } // messages + LCD every 500 ms
	}
}


void setup(void){
	RCC_PLL_init();                         // 84 MHz
	SysTick_init();                         // 1 ms (also DHT11 us timing)

	// Outputs first : LED OFF, fan OFF, window CLOSED (PWM_init gives 50 %)
	PWM_init_us(LED_PANEL, 1000);	PWM_duty(LED_PANEL, 0.0f);          // 1 kHz
	PWM_init_us(FAN_PIN, 1000);		PWM_duty(FAN_PIN, 0.0f);            // 1 kHz
	PWM_init(SERVO_PIN, 20);		PWM_pulsewidth_us(SERVO_PIN, SERVO_CLOSE);  // 50 Hz

	I2C1_init();                            // LCD_init() does not start I2C1
	LCD_init();

	USART2_init();                          // PC        (9600, RX interrupt)
	USART6_init();                          // Bluetooth (9600, RX interrupt)

	DHT11_init(DHT_PIN);                    // PA_6

	// JADC : PA_0 -> JDR1, PA_1 -> JDR2, TIM5 TRGO 125 ms
	JADC_init(LIGHT_PIN);
	JADC_init(MOIST_PIN);
	PinName_t seq[2] = {LIGHT_PIN, MOIST_PIN};
	JADC_sequence(seq, 2);
	JADC_trigger_init(TIM5, 125, ADC_RISE);

	TIM_UI_init(TIM1, 500);                 // control loop, last
}


// ---------------- Serial RX : store 1 byte, ignore CR / LF ----------------
void USART2_IRQHandler(void){
	if(is_USART_RXNE(USART2)){
		char c = USART_read(USART2);
		if(c != '\r' && c != '\n'){ cmd = c; cmdFlag = 1; }    // handled in main
	}
}

void USART6_IRQHandler(void){
	if(is_USART_RXNE(USART6)){
		char c = USART_read(USART6);
		if(c != '\r' && c != '\n'){ cmd = c; cmdFlag = 1; }    // handled in main
	}
}


// ---------------- JADC : moving average (1/8) ----------------
void ADC_IRQHandler(void){
	if(is_ADC_JEOC()){                                      // JDR1, JDR2 conversion done
		lightRaw = (lightRaw * 7 + JADC_read(1)) / 8;       // light    : running average ~1 s
		moistRaw = (moistRaw * 7 + JADC_read(2)) / 8;       // moisture : running average ~1 s
		clear_ADC_JEOC();
	}
}


// ---------------- 500 ms control loop ----------------
void TIM1_UP_TIM10_IRQHandler(void){
	if(!is_UIF(TIM1)) return;
	tick++;
	blink ^= 1;                                             // 1 s blink period

	// 1. ADC -> %
	light = lightRaw * 100 / 4095;                          // the higher, the darker
	moist = moistRaw * 100 / 4095;
	if(MOIST_INVERT) moist = 100 - moist;                   // the higher, the wetter

	// 2. Moisture alarm (all modes, 5 s continuous)
	if(!alarmDry){
		dryCnt = (moist < DRY_TH) ? dryCnt + 1 : 0;
		if(dryCnt >= TICK_5S){ alarmDry = 1; alarmAck = 0; dryCnt = 0; }
	}
	else{
		wetCnt = (moist > WET_TH) ? wetCnt + 1 : 0;
		if(wetCnt >= TICK_5S){ alarmDry = 0; wetCnt = 0; }
	}

	// 3. Ventilation (alarm does not affect)
	if(mode == AUTO){
		if(dhtFail >= DHT_FAULT)               vent = 1;    // invalid DHT11 : fail-safe
		else if(temp > T_HIGH || hum > H_HIGH) vent = 1;    // OR  : start
		else if(temp < T_LOW  && hum < H_LOW)  vent = 0;    // AND : stop
		fanOn = winOpen = vent;
	}
	else{
		fanOn   = manFan;                                   // MANUAL : Bluetooth command
		winOpen = manWin;
	}

	// 4. AUTO lighting
	if(mode == AUTO){
		if(autoWait > 0){                                   // 5 s detection, panel OFF
			autoWait--;
			autoDuty = 0.0f;  onTicks = 0;
			if(autoWait == 0) zone = (light > DARK_ON) ? DARK : (light < BRIGHT_ON) ? BRIGHT : MID;
		}
		else{
			// zone with hysteresis
			if(zone == DARK   && light < DARK_OFF)   zone = MID;
			if(zone == BRIGHT && light > BRIGHT_OFF) zone = MID;
			if(zone == MID){
				if(light > DARK_ON)        zone = DARK;
				else if(light < BRIGHT_ON) zone = BRIGHT;
			}

			// target duty : DARK 100 %, BRIGHT 0 %, MID proportional
			float target;
			if(zone == DARK)        target = 1.0f;
			else if(zone == BRIGHT) target = 0.0f;
			else{
				target = (float)(light - BRIGHT_ON) / (DARK_ON - BRIGHT_ON);
				if(target > 1.0f) target = 1.0f;
				if(target < 0.0f) target = 0.0f;
			}

			// minimum on-time (10 s) : keep previous duty instead of turning off
			if(autoDuty > 0.0f) onTicks++;
			if(target == 0.0f && autoDuty > 0.0f && onTicks < TICK_MIN_ON) target = autoDuty;
			if(target == 0.0f) onTicks = 0;
			autoDuty = target;
		}
	}

	// 5. LED priority : ALARM blink > AUTO > MANUAL
	if(alarmDry)          ledDuty = blink ? 1.0f : 0.0f;
	else if(mode == AUTO) ledDuty = autoDuty;
	else                  ledDuty = manDuty;

	PWM_duty(LED_PANEL, ledDuty);
	PWM_duty(FAN_PIN, fanOn ? FAN_DUTY : 0.0f);
	PWM_pulsewidth_us(SERVO_PIN, winOpen ? SERVO_OPEN : SERVO_CLOSE);

	// 6. Flags for main loop
	if(tick % TICK_DHT == 0) dhtFlag = 1;                   // DHT11 every 3 s
	uiFlag = 1;                                             // messages + LCD every 500 ms
	clear_UIF(TIM1);
}


// ---------------- DHT11 read + fault handling ----------------
void read_dht(void){
	char buf[64];
	int r = DHT11_read();                                   // ~25 ms blocking
	if(r == DHT11_OK){
		temp = DHT11_temperature();
		hum  = DHT11_humidity();
		if(dhtFail >= DHT_FAULT) send("DHT11 recovered\r\n");
		dhtFail = 0;
	}
	else if(r != DHT11_ERR_TOOSOON){                        // CHECKSUM, NO_REPLY, TIMEOUT
		dhtFail++;                                          // temp, hum keep last valid value
		dhtFailTotal++;
		sprintf(buf, "DHT11 invalid (err %d) total %d\r\n", r, dhtFailTotal);
		send(buf);
		if(dhtFail == DHT_FAULT) send("DHT11 FAULT : AUTO -> fan ON, window OPEN\r\n");
	}
}


// ---------------- Command parser ----------------
void command(char c){
	char buf[80];
	if(c >= 'a' && c <= 'z') c -= 32;                       // accept lower case

	// always accepted
	if     (c == 'A'){ autoWait = TICK_5S; mode = AUTO;  send("MODE AUTO (light detect 5 s)\r\n"); }
	else if(c == 'M'){ mode = MANUAL;                    send("MODE MANUAL\r\n"); }
	else if(c == 'K'){ alarmAck = 1;                     send(alarmDry ? "ACK : ADD WATER stopped\r\n" : "ACK : no alarm\r\n"); }
	else if(c == 'S'){                                      // one-line status
		sprintf(buf, "%s%s L=%d%% M=%d%% T=%d H=%d LED=%d%% FAN=%d WIN=%d DHTerr=%d\r\n",
		        mode == AUTO ? "AUTO" : "MANUAL", alarmDry ? "+ALARM" : "",
		        light, moist, temp, hum, (int)(ledDuty * 100 + 0.5f), fanOn, winOpen, dhtFailTotal);
		send(buf);
	}
	// MANUAL only
	else if(mode != MANUAL){ send("in AUTO : send 'M' first\r\n"); }
	else if(c >= '0' && c <= '9'){
		manDuty = (c - '0') / 10.0f;                        // LED 0 ~ 90 %
		sprintf(buf, "LED %d%%\r\n", (c - '0') * 10);
		send(buf);
	}
	else if(c == 'F'){ manFan = 1; send("FAN ON\r\n");       }
	else if(c == 'G'){ manFan = 0; send("FAN OFF\r\n");      }
	else if(c == 'O'){ manWin = 1; send("WINDOW OPEN\r\n");  }
	else if(c == 'C'){ manWin = 0; send("WINDOW CLOSE\r\n"); }
	else send("unknown command\r\n");
}


// ---------------- State-change messages (every 500 ms) ----------------
void report(void){
	static int pAlarm = 0, pVent = 0;                       // previous states
	static uint32_t lastMsg = 0;
	char buf[48];

	if(alarmDry != pAlarm){                                 // alarm raised / cleared
		send(alarmDry ? "ALARM DRY : ADD WATER\r\n" : "ALARM CLEARED\r\n");
		pAlarm  = alarmDry;
		lastMsg = tick;
	}
	else if(alarmDry && !alarmAck && tick - lastMsg >= TICK_REPEAT){   // repeat every 2 s until ACK
		send("ADD WATER\r\n");
		lastMsg = tick;
	}

	int v = fanOn || winOpen;                               // vent changed (AUTO, MANUAL)
	if(v != pVent){
		sprintf(buf, "VENT %s (T=%d H=%d)\r\n", v ? "ON" : "OFF", temp, hum);
		send(buf);
		pVent = v;
	}
}


// ---------------- LCD : line 1 = state, line 2 = info ----------------
void lcd_update(void){
	char l1[17], l2[17];

	// line 1 priority : ALARM > MANUAL > AUTO (detect) > AUTO
	snprintf(l1, sizeof l1, "%-16s",
	         alarmDry ? "ALARM" : mode == MANUAL ? "MANUAL" : autoWait ? "AUTO (detect)" : "AUTO");

	// line 2 priority : ADD WATER (blink) > VENT > LED duty, 16 chars fixed (0xDF = degree)
	if(alarmDry)              snprintf(l2, sizeof l2, "%-16s", blink ? "ADD WATER" : "");
	else if(fanOn || winOpen) snprintf(l2, sizeof l2, "%2d%cC %2d%% VENT   ", temp, 0xDF, hum);
	else                      snprintf(l2, sizeof l2, "%2d%cC %2d%% LED%3d%%", temp, 0xDF, hum, (int)(ledDuty * 100 + 0.5f));

	LCD_setCursor(0, 0);	LCD_print(l1);
	LCD_setCursor(0, 1);	LCD_print(l2);
}


// ---------------- Same message to Bluetooth (USART6) + PC (USART2 printf) ----------------
void send(const char *s){
	USART_write(USART6, (uint8_t *)s, strlen(s));
	printf("%s", s);
}