# Smart-Farm Management System

**Date:** 2026-11-21

**Author/Partner:** Juyoung Lee(22200576)/ Daejin Kim(22200063)

**Github:** Juyoung Lee: [22200576-JUYOUNG-LEE/EC-STM32F4-22200576: Firmware for STM32F4, Embedded Controller, HGU](https://github.com/22200576-JUYOUNG-LEE/EC-STM32F4-22200576)

Daejin Kim: https://github.com/3558744-ai/EC-STM32F4-22200063

**Demo Video:** [EC2026_SmartFarm_JuyoungLee_DaejinKim_Report](https://www.youtube.com/watch?v=BB4Z35lSpI8)

## I. Introduction

### Overview

This project designs an STM32-based smart-farm system with supplementary lighting controlled by ambient light, ventilation controlled by temperature and humidity, and a dry-soil alarm.

![Project concept](https://ykkimhgu.github.io/EC-STM32F4-Book/assets/ch18/Smart_Farm_Overview.webp)

*Figure 1. Smart-farm concept.*

![System overview](https://ykkimhgu.github.io/EC-STM32F4-Book/assets/ch18/Smart_Farm_System_Overview.webp)

*Figure 2. System overview built from the given sensors, display and actuators.*

### Requirements

#### Hardware

| Category              | Component                                                    |    Qty | Note                                                         |
| :-------------------- | :----------------------------------------------------------- | -----: | :----------------------------------------------------------- |
| **MCU**               | STM32 Nucleo-F411RE board                                    |      1 | Makes all control decisions                                  |
| **Digital sensor**    | DHT11 temperature / humidity sensor                          |      1 | Needs an external pull-up resistor on the data line          |
| **Analog sensor**     | Light sensor                                                 |      1 | Install **inside** the greenhouse and shield it from the direct light of the LED panel |
|                       | Moisture sensor                                              |      1 | Measures soil moisture                                       |
| **Display**           | I2C LCD                                                      |      1 | Use the provided I2C library                                 |
| **Actuator**          | LED lighting panel                                           |      1 | One PWM input. Duty sets the brightness                      |
|                       | Ventilation fan                                              |      1 | Needs a DC motor driver                                      |
|                       | Window servo motor                                           |      1 | Opens and closes the vent window. Separate power supply      |
| **Communication**     | Bluetooth module                                             |      1 | Serial connection to USART6                                  |
| **Others**            | Acrylic greenhouse, hydroponic container, 4 growing cups, potting soil, mounting parts | Provided |                                                              |

> The kit has no water pump, so a `DRY` alarm is raised instead of watering when the soil is dry.

#### Software

- IDE: VS Code
- Compiler: PlatformIO `framework = cmsis`
- Library: EC-STM32F4
- Additional libraries: EC-STM32F4 `ecDHT11`, `ecI2C2`
  - See `TU_DHT11.c` and `TU_I2C_LCD.c`

## II. Problem

### Overview

Build a smart-farm system that controls supplementary lighting, ventilation and alarms under the following conditions.

| State      | Condition        | Required behavior                                            |
| :--------- | :--------------- | :----------------------------------------------------------- |
| **AUTO**   | `mode == AUTO`   | The supplementary LED lighting is set from the light sensor value. The vent window and fan are controlled automatically. |
| **MANUAL** | `mode == MANUAL` | Lighting, window and fan follow Bluetooth commands.          |
| **ALARM**  | `alarm == DRY`   | The soil is too dry. When the alarm clears, the system returns to the previously selected mode (AUTO or MANUAL). |

- AUTO / MANUAL is selected with the Bluetooth commands `A` / `M`.
- The default mode is MANUAL.
- At power-on, the outputs start as **LED OFF, fan OFF, window CLOSED**.
- **The LED panel brightness is set from the light sensor value only.**
- Hysteresis is applied at both threshold boundaries so the panel does not flicker at a boundary, and the panel has a **minimum on-time** so it does not switch faster than the plants or the demo need.
- AUTO starts light detection after a **5-second delay** from the `A` command.

### Basic Functions

| Function        | Required behavior                                            |
| :-------------- | :----------------------------------------------------------- |
| **Lighting**    | In AUTO, the LED panel is driven from the light sensor value to make up for insufficient light. Darker than the dark threshold: full brightness. Brighter than the bright threshold: off. In between: on with a proportional duty. In mode='ALARM', the panel **blinks**. |
| **Ventilation** | In AUTO, when the temperature **or** humidity exceeds its upper threshold, the fan runs and the servo opens the window. The fan stops and the window closes only after **both** values drop below their lower thresholds. |
| **Moisture**    | In every state, `DRY` is raised when the reading stays below the dry threshold for **5 seconds**. It is cleared when the reading stays above the recovery threshold for **5 seconds**. Automatic watering is not required. |
| **Mode selection and alarm acknowledge** | The Bluetooth commands `A` / `M` switch between AUTO / MANUAL. The alarm is acknowledged over Bluetooth and shown on the LCD. |
| **LCD**         | Shows the current state and the specified information.       |

> Choose suitable thresholds for light, moisture, temperature and humidity. Ventilation is ordinary comfort control, so the threshold should be a slightly warm temperature, not a dangerous one.
>
> Breathing on the DHT11 or holding it in both hands changes the reading enough to start ventilation, so it can be demonstrated without extra equipment.
>
> **The alarm does not affect the ventilation and the window.** They always follow their own rules: the temperature/humidity thresholds in AUTO and the Bluetooth commands in MANUAL. `DRY` changes only the LED panel and the LCD.

### Light and Display Response

The LED panel is driven by **one PWM output**, and the duty sets the brightness. Only the **first matching row** below is applied.

- ALARM = DRY: **blink** every 1 second in every mode
- AUTO, too dark: **ON**, duty 100 %
- AUTO, very bright: **OFF**, duty 0 %
- AUTO, between the two levels: **ON**, the duty is set from the light sensor value and **decreases as the measured light gets stronger**
- MANUAL: follows the Bluetooth command

The LCD must show the following.

- State name: AUTO, MANUAL, ALARM
- State = AUTO, MANUAL
  - Temperature, humidity reading, LED duty (00°, 00%, LED 70%)
- State + ventilation
  - Temperature, humidity reading, VENT (00°, 00%, VENT)
- State = ALARM
  - ADD WATER (blinks every 1 second)

> If display conditions conflict, the priority may be chosen with a suitable explanation.
>
> **Shielding the light sensor from the LED panel light is a requirement, not a recommendation.** The sensor is inside the greenhouse, so the light of the panel it controls also reaches the sensor, and the duty is continuously set from that reading. Without shielding, the two form a closed loop: the panel gets brighter, the reading goes up, the duty goes down, the reading falls, and the brightness oscillates instead of settling. Point the sensor toward the greenhouse wall (glass side) or place it behind a small shade so that only part of the panel light reaches it. Report where the sensor was installed and how the brightness was confirmed to be stable.

### Communication Message to Server

Each time a condition changes, one line is sent over Bluetooth and shown on the laptop screen. All messages are sent through a single `send()` function, and the same string is output to USART6 (Bluetooth, 9600 baud) and USART2 (PC debug, `printf`) at the same time. Commands are also received in the same way on both ports.

| Role                  | Implementation in this project                               |
| :-------------------- | :----------------------------------------------------------- |
| State-change notice   | `report()` compares with the previous state every 500 ms and sends a message only at the moment the alarm or ventilation state changes. Mode changes are sent as command responses, and DHT11 errors and recovery are sent from `read_dht()`. |
| Remote control        | One-byte command keys select the mode and, in MANUAL, command the LED duty, fan and window. |
| Alarm acknowledge (ACK) | Sending `K` sets `alarmAck = 1`, which stops only the `ADD WATER` message repeated every 2 seconds. `alarmDry` remains set, so the LED blinking and the ALARM display on the LCD continue until the moisture recovers. |

#### Command Keys (Laptop → Board)

| Key     | Action                                | Accepted in | Response message                                 |
| :------ | :------------------------------------ | :---------- | :----------------------------------------------- |
| `A`     | Enter AUTO, wait 5 s for light detection | Always   | `MODE AUTO (light detect 5 s)`                   |
| `M`     | Enter MANUAL                          | Always      | `MODE MANUAL`                                    |
| `K`     | Acknowledge alarm (stop repeated message) | Always  | `ACK : ADD WATER stopped` / `ACK : no alarm`     |
| `S`     | Print the current status in one line  | Always      | `MANUAL L=14% M=36% T=24 H=43 LED=0% FAN=0 WIN=0 DHTerr=0` |
| `0`~`9` | LED duty 0 ~ 90 % (10 % steps)        | MANUAL      | `LED 50%`                                        |
| `F` / `G` | Fan ON / OFF                        | MANUAL      | `FAN ON` / `FAN OFF`                             |
| `O` / `C` | Window OPEN / CLOSE                 | MANUAL      | `WINDOW OPEN` / `WINDOW CLOSE`                   |

- Lower-case letters are converted to upper case, and CR and LF are discarded in the receive interrupt.
- A MANUAL-only key sent in AUTO is rejected with `in AUTO : send 'M' first`. Undefined keys are answered with `unknown command`.
- The first word of the `S` response is the mode, followed by `+ALARM` during an alarm (e.g., `AUTO+ALARM ...`). `DHTerr` is the total failure count `dhtFailTotal`.

#### State-Change Messages (Board → Laptop)

| Message                                       | When it is sent                                       | Sent by       |
| :-------------------------------------------- | :---------------------------------------------------- | :------------ |
| `SMART FARM READY (MANUAL)`                   | Once, right after initialization                      | `main()`      |
| `MODE AUTO (light detect 5 s)` / `MODE MANUAL` | When the mode changes                                | `command()`   |
| `ALARM DRY : ADD WATER`                       | Alarm raised: moisture stayed below `DRY_TH` (30 %) for 5 s | `report()` |
| `ADD WATER`                                   | Repeated every 2 s (4 ticks) during the alarm before ACK | `report()` |
| `ALARM CLEARED`                               | Alarm cleared: moisture stayed above `WET_TH` (40 %) for 5 s | `report()` |
| `VENT ON (T=24 H=55)` / `VENT OFF (T=24 H=49)` | When the fan or window state changes (both AUTO and MANUAL) | `report()` |
| `DHT11 invalid (err n) total k`               | On every DHT11 read failure (except `DHT11_ERR_TOOSOON`) | `read_dht()` |
| `DHT11 FAULT : AUTO -> fan ON, window OPEN`   | Once, at the moment of the 3rd consecutive failure    | `read_dht()`  |
| `DHT11 recovered`                             | On the first successful read after a fault            | `read_dht()`  |

> Sending messages and `sprintf` take time, so they are not done in an interrupt. The TIM1 interrupt only sets `uiFlag`, and the main loop calls `report()`. State changes are detected by comparing with the previous values stored in `pAlarm` and `pVent`, so the same message is not repeated every tick.

### Interrupt, Timing and Fault Handling

| Requirement                          | How this project meets it                                    |
| :----------------------------------- | :----------------------------------------------------------- |
| At least one timer update interrupt  | `TIM1_UP_TIM10_IRQHandler`, 500 ms. The alarm, ventilation and lighting decisions and the PWM outputs are all done in this control loop. |
| Use JADC with a suitable trigger period | The ADC1 injected group (JDR1 light, JDR2 moisture) is triggered by TIM5 TRGO every 125 ms on the rising edge. An 8-sample moving average is computed on JEOC in `ADC_IRQHandler`. Four new samples arrive in each control-loop period (500 ms), and the averaging window is about 1 second. |
| No long blocking delays              | Interrupts only do calculations and set flags. `DHT11_read()` (about 25 ms), `sprintf` and message sending, and LCD updates are handled in the main loop by checking the flags (`dhtFlag`, `uiFlag`, `cmdFlag`). There is no `delay_ms()` anywhere in the code. |
| Report invalid sensor values         | When the DHT11 returns `CHECKSUM`, `NO_REPLY` or `TIMEOUT`, `temp` and `hum` keep the last valid values. Then `DHT11 invalid (err n) total k` is sent, and `dhtFail` and `dhtFailTotal` are each increased by 1. `TOOSOON` is a call-interval issue, so it is not counted as a failure. |
| DHT11 keeps returning invalid values (AUTO) | After 3 consecutive failures (`dhtFail >= DHT_FAULT`), the sensor is judged faulty. The `DHT11 FAULT` message is sent, and the control loop sets `vent = 1` to run the fan and open the window. When one valid value arrives, `dhtFail = 0`, `DHT11 recovered` is sent, and the normal temperature/humidity rule is restored. |
| DHT11 keeps returning invalid values (MANUAL) | Only the error messages are sent. The fan and window keep following the `manFan`, `manWin` commands, and the fault decision does not override the commands. |

The interrupt configuration and periods are summarized below.

| Interrupt            | Period / trigger       | What it does                                                |
| :------------------- | :--------------------- | :---------------------------------------------------------- |
| TIM1 update          | 500 ms                 | Sensor value % conversion, alarm, ventilation and lighting decisions, PWM output. Toggles `blink`. `dhtFlag` every 6 ticks (3 s), `uiFlag` every tick |
| ADC1 JEOC            | 125 ms (TIM5 TRGO)     | Reads JDR1 and JDR2 and updates the moving averages `lightRaw`, `moistRaw` |
| USART6 RXNE          | One Bluetooth byte received | Drops CR and LF, stores `cmd`, `cmdFlag = 1`            |
| USART2 RXNE          | One PC byte received   | Same as USART6                                              |

> The DHT11 is read every **3 seconds**, not every 2 seconds as in the specification. The library returns `DHT11_ERR_TOOSOON` if less than 2 seconds have passed since the previous read, so with 4 ticks of 500 ms (exactly 2 seconds) a read could be skipped at the boundary. 6 ticks give a margin. It takes about 9 seconds (3 × 3 s) to detect a fault.

## III. Hardware Configuration

### MCU Configuration

| Function           | Peripheral                                      | Pin (Arduino)                    | Configuration (this project)                                 |
| :----------------- | :---------------------------------------------- | :------------------------------- | :----------------------------------------------------------- |
| Ventilation fan    | TIM2 CH1 (PWM)                                  | PA_15 (D32)                      | Period 1 ms (1 kHz). Duty 80 % when ON (`FAN_DUTY` 0.8), 0 % when OFF |
| Window servo       | TIM3 CH2 (PWM)                                  | PC_7 (D9)                        | Period 20 ms (50 Hz). Pulse width 500 µs closed, 1500 µs open |
| LED lighting panel | TIM4 CH2 (PWM)                                  | PB_7                             | Period 1 ms (1 kHz). Duty 0 ~ 100 %. Set to 0 % right after initialization |
| Control loop       | TIM1 (update interrupt)                         | none                             | 500 ms. Alarm, ventilation and lighting decisions and PWM output in this interrupt |
| Light sensor       | ADC1 injected, result in JDR1                   | PA_0 (A0)                        | TIM5 TRGO 125 ms, rising edge. 8-sample moving average in the JEOC interrupt |
| Moisture sensor    | ADC1 injected, result in JDR2                   | PA_1 (A1)                        | TIM5 TRGO 125 ms. 8-sample moving average. The ADC value rises as the soil dries, so it is inverted as 100 − value |
| DHT11              | GPIO, bit-banged (SysTick µs timing, `ecDHT11`) | PA_6 (D12)                       | Read once every 3 s (flag every 6 ticks of 500 ms). Called in the main loop |
| I2C LCD            | I2C1                                            | PB_8 (D21, SCL), PB_9 (D20, SDA) | Standard mode 100 kHz, address 0x27, 16×2. Updated every 500 ms |
| Bluetooth          | USART6                                          | PA_11 (D18, TX), PA_12 (D19, RX) | 9600 baud, 8-N-1. One command byte received by RX interrupt  |
| Debug serial       | USART2                                          | PA_2 (TX), PA_3 (RX)             | 9600 baud. Prints the same messages as Bluetooth with printf and receives the same commands |

> The default shield position of the LED panel is PB_5, but this pin is TIM3 CH2 and conflicts with the servo. The signal wire is moved to PB_7.

### Circuit Diagram

![Circuit diagram](img/circuit_diagram.png)

*Figure 3. Circuit diagram drawn in Fritzing (breadboard view).*

## IV. Algorithm

### Logic Design



![image-20261121112758330](./img/image-20261121112758330.png)

*Figure 4. State diagram. (a) The operating mode changes by Bluetooth commands, and (b) the alarm flag changes by the moisture value. The two states are independent, so when the alarm clears, the system goes straight back to the behavior of the current mode.*

#### State Transition Table

| Target             | Current state | Condition (input)               | Next state / output                      |
| :----------------- | :------------ | :------------------------------ | :--------------------------------------- |
| **Mode**           | MANUAL        | Command `A`                     | AUTO (detect), `autoWait = 10`           |
|                    | AUTO (detect) | `autoWait` reaches 0 (5 s)      | AUTO, start light-zone decision          |
|                    | AUTO          | Command `M`                     | MANUAL                                   |
| **Alarm**          | Normal        | Moisture < `DRY_TH` for 10 consecutive ticks | DRY, `alarmAck = 0`         |
|                    | DRY           | Moisture > `WET_TH` for 10 consecutive ticks | Normal                      |
| **Ventilation** (AUTO) | Stopped   | T > `T_HIGH` **or** H > `H_HIGH` | Fan ON, window OPEN                     |
|                    | Running       | T < `T_LOW` **and** H < `H_LOW` | Fan OFF, window CLOSE                    |
|                    | Any state     | DHT11 consecutive failures ≥ 3  | Fan ON, window OPEN (fail-safe)          |
| **Light zone** (AUTO) | MID        | L > `DARK_ON` (40)              | DARK, duty 100 %                         |
|                    | DARK          | L < `DARK_OFF` (35)             | MID, proportional duty                   |
|                    | MID           | L < `BRIGHT_ON` (15)            | BRIGHT, duty 0 % (after the minimum on-time) |
|                    | BRIGHT        | L > `BRIGHT_OFF` (20)           | MID, proportional duty                   |

L is the light sensor value (0 ~ 100 %), and **the higher it is, the darker**. The duty in the MID zone is (L − `BRIGHT_ON`) / (`DARK_ON` − `BRIGHT_ON`).

#### Flags and State Variables

All variables shared by interrupts and the main loop are declared `volatile`. Interrupts only set flags, and time-consuming work is done by the main loop after it checks the flags.

**(1) Event flags** (interrupt → main loop)

| Name              | Set by (= 1)                 | Handled by (= 0)        | Meaning                                      |
| :---------------- | :--------------------------- | :---------------------- | :------------------------------------------- |
| `cmdFlag`         | USART6 / USART2 RX interrupt | main → `command(cmd)`   | A new command character arrived              |
| `dhtFlag`         | TIM1 interrupt (every 6 ticks) | main → `read_dht()`   | Time to read the DHT11 (3 s)                 |
| `uiFlag`          | TIM1 interrupt (every tick)  | main → `report()`, `lcd_update()` | Time to update messages and LCD (500 ms) |

**(2) State variables**

| Name                 | Values                    | Changed by                 | Meaning                                            |
| :------------------- | :------------------------ | :------------------------- | :------------------------------------------------- |
| `mode`               | `MANUAL` / `AUTO`         | `command()`                | Operating mode. Initial value `MANUAL`             |
| `autoWait`           | 10 → 0                    | `command()`, TIM1          | Remaining light-detection wait ticks after entering AUTO (5 s) |
| `alarmDry`           | 0 / 1                     | TIM1                       | 1 during the dry alarm                             |
| `alarmAck`           | 0 / 1                     | TIM1 (0), `command()` (1)  | 1 if the user acknowledged the alarm with `K`. Stops the repeated message |
| `zone`               | `DARK` / `MID` / `BRIGHT` | TIM1                       | AUTO light zone (with hysteresis)                  |
| `vent`               | 0 / 1                     | TIM1                       | AUTO ventilation state                             |
| `manFan`, `manWin`   | 0 / 1                     | `command()`                | MANUAL fan and window commands                     |
| `fanOn`, `winOpen`   | 0 / 1                     | TIM1                       | Actual outputs (`vent` in AUTO, `manFan`, `manWin` in MANUAL) |
| `manDuty`, `autoDuty`, `ledDuty` | 0.0 ~ 1.0     | `command()`, TIM1          | MANUAL duty, AUTO duty, final LED duty             |

**(3) Counters**

| Name                   | Changed by    | Meaning                                                     |
| :--------------------- | :------------ | :---------------------------------------------------------- |
| `tick`                 | TIM1          | Increases by 1 every 500 ms. Used for the DHT11 period and message repeat interval |
| `blink`                | TIM1          | Toggles every tick. Phase of the alarm LED blink and the LCD `ADD WATER` blink |
| `dryCnt`, `wetCnt`     | TIM1          | Number of consecutive ticks the dry / recovery condition held (10 = 5 s) |
| `onTicks`              | TIM1          | Number of ticks the LED has been on. Not turned off below 20 (minimum on-time 10 s) |
| `dhtFail`              | `read_dht()`  | Consecutive DHT11 failures. Fault when 3 or more            |
| `dhtFailTotal`         | `read_dht()`  | Total DHT11 failures. Shown in the error message and the `S` response |

#### Execution Flow from Initialization

**(1) Initialization `setup()`**: runs once in the order below.

1. **Clock**: `RCC_PLL_init()` sets 84 MHz, and `SysTick_init()` creates the 1 ms time base. SysTick is also used for the µs timing of the DHT11.
2. **Turn outputs off first**: The LED (PB_7) and fan (PA_15) PWMs are initialized at 1 kHz and their duty is set to 0 % immediately, and the servo (PC_7) is initialized at 50 Hz and the closed pulse (500 µs) is written immediately. The default duty of `PWM_init()` is 50 %, so this is done first to keep the actuators from moving at power-on.
3. **LCD**: `LCD_init()` is called after `I2C1_init()`.
4. **Communication**: USART2 (PC) and USART6 (Bluetooth) are opened at 9600 baud with RX interrupts.
5. **Sensors**: `DHT11_init(PA_6)`. JADC groups the light (PA_0 → JDR1) and moisture (PA_1 → JDR2) channels, and the TIM5 TRGO 125 ms trigger is started.
6. **Start the control loop**: Finally, `TIM_UI_init(TIM1, 500)` is enabled. It is placed last so that control decisions start only after all other devices are ready.

After initialization, `SMART FARM READY (MANUAL)` is sent, and the main loop is entered with `mode = MANUAL`, LED OFF, fan OFF and window CLOSED.

**(2) During operation: roles of the interrupts and the main loop**

| Where it runs     | Period / condition | What it does                                                    |
| :---------------- | :----------------- | :-------------------------------------------------------------- |
| ADC JEOC interrupt | 125 ms (TIM5 TRGO) | Updates the light and moisture moving averages                 |
| USART RX interrupt | One command byte received | Stores the command → `cmdFlag = 1`                      |
| TIM1 interrupt    | 500 ms             | 1. Sensor value % conversion                                    |
|                   |                    | 2. Moisture alarm decision (`dryCnt` / `wetCnt`)                |
|                   |                    | 3. Ventilation decision (AUTO: temperature/humidity, MANUAL: command) |
|                   |                    | 4. Lighting decision (AUTO: 5 s wait → zone decision → minimum on-time) |
|                   |                    | 5. Apply the output priority and update the PWMs (alarm blink > AUTO > MANUAL) |
|                   |                    | 6. Set `dhtFlag` (every 6 ticks) and `uiFlag` (every tick)      |
| main `while(1)`   | `cmdFlag`          | 1. `command()`: mode change, command handling, response         |
|                   | `dhtFlag`          | 2. `read_dht()`: DHT11 read (~25 ms), error handling            |
|                   | `uiFlag`           | 3. `report()`: state-change messages                            |
|                   |                    | 4. `lcd_update()`: updates the two LCD lines                    |

The decisions and PWM outputs always finish inside the 500 ms TIM1 interrupt, so the control period is constant. All blocking work (DHT11 read, string transmission, LCD update) is done in the main loop, so the interrupts are not delayed.



### Code

Code (private repository) link goes here: add a code link such as GitHub

**(1) Main loop `main()`**

```c
int main(void){
	setup();
	send("SMART FARM READY (MANUAL)\r\n");

	while(1){
		if(cmdFlag){ cmdFlag = 0; command(cmd); }          // Bluetooth / PC command
		if(dhtFlag){ dhtFlag = 0; read_dht();   }          // DHT11 every 3 s, never inside an ISR
		if(uiFlag) { uiFlag  = 0; report(); lcd_update(); } // messages + LCD every 500 ms
	}
}
```

- **Initialization**: `setup()` prepares the clock, outputs, communication, sensors and timers, and then the start message is sent.
- **Flag method**: Interrupts only set flags. The main loop checks a flag, clears it to 0, and calls the matching function. The flag is cleared first, so a new event that arrives during processing is not lost.
- **Separating blocking work**: Command responses (`sprintf`, transmission), the DHT11 read (about 25 ms) and the LCD update (I2C) take time, so they are handled here instead of in an interrupt. As a result, the 500 ms TIM1 control period does not jitter.

**(2) Initialization `setup()`**

```c
	RCC_PLL_init();                         // 84 MHz
	SysTick_init();                         // 1 ms

	// Outputs first : LED OFF, fan OFF, window CLOSED (PWM_init gives 50 %)
	PWM_init_us(LED_PANEL, 1000);	PWM_duty(LED_PANEL, 0.0f);
	PWM_init_us(FAN_PIN, 1000);		PWM_duty(FAN_PIN, 0.0f);
	PWM_init(SERVO_PIN, 20);		PWM_pulsewidth_us(SERVO_PIN, SERVO_CLOSE);
```

- **Clock**: The PLL sets the system clock to 84 MHz, and the 1 ms SysTick is started. SysTick is also the time base for the µs timing of the DHT11 communication.
- **Outputs OFF first**: `PWM_init()` starts the output at a default duty of 50 %, so without changes the LED would turn on and the fan would run at power-on. The very next line therefore writes LED/fan duty 0 % and the servo closed pulse (500 µs) to match the required initial state (LED OFF, fan OFF, window CLOSED).
- **Periods**: The LED and fan use 1 kHz (1 ms) PWM, and the servo uses 50 Hz (20 ms) PWM.

```c
	I2C1_init();                            // LCD_init() does not start I2C1
	LCD_init();

	USART2_init();                          // PC        (9600, RX interrupt)
	USART6_init();                          // Bluetooth (9600, RX interrupt)

	DHT11_init(DHT_PIN);                    // PA_6
```

- **LCD**: The provided `LCD_init()` does not turn on the I2C peripheral, so `I2C1_init()` (PB_8 SCL, PB_9 SDA, 100 kHz) must be called first for the LCD to work.
- **Communication**: USART2 (PC) and USART6 (Bluetooth) are opened at 9600 baud with RX interrupts. Both ports accept the same commands.
- **DHT11**: The data pin is initialized as PA_6. It is different from the default pin of the example code (PB_12), so it must be changed.

```c
	JADC_init(LIGHT_PIN);
	JADC_init(MOIST_PIN);
	PinName_t seq[2] = {LIGHT_PIN, MOIST_PIN};
	JADC_sequence(seq, 2);
	JADC_trigger_init(TIM5, 125, ADC_RISE);

	TIM_UI_init(TIM1, 500);                 // control loop, last
```

- **JADC configuration**: Light (PA_0) and moisture (PA_1) are grouped into the ADC1 injected group, so one trigger converts both channels in order and stores the results in JDR1 and JDR2.
- **Trigger**: TIM5 TRGO starts the conversion every 125 ms on the rising edge. The CPU does not need to start or wait for the conversion. Four new samples arrive in each control-loop period (500 ms).
- **TIM1 last**: The control loop uses the PWMs, sensors and communication, so it must start after the other devices are ready to avoid accessing an uninitialized device.

**(3) JADC measurement and moving average `ADC_IRQHandler()`**

```c
void ADC_IRQHandler(void){
	if(is_ADC_JEOC()){                                       // JDR1, JDR2 conversion done
		lightRaw = (lightRaw * 7 + JADC_read(1)) / 8;       // light    : running average ~1 s
		moistRaw = (moistRaw * 7 + JADC_read(2)) / 8;       // moisture : running average ~1 s
		clear_ADC_JEOC();
	}
}
```

- **JEOC interrupt**: Occurs when both channels of the injected group have been converted. `JADC_read(1)` and `JADC_read(2)` read JDR1 (light) and JDR2 (moisture), and the flag is cleared.
- **Moving average**: `average = (average × 7 + new value) / 8` applies only 1/8 of each new value. It is computed with one variable and no array, and a new value is reflected over about 8 samples (≈ 1 s), so the duty and the alarm do not react to sensor noise or brief changes such as a hand shadow.
- **Separation of roles**: This interrupt only updates the averages and makes no decisions. The TIM1 control loop makes the decisions from these averages.

**(4) 500 ms control loop `TIM1_UP_TIM10_IRQHandler()`**

```c
	if(!is_UIF(TIM1)) return;
	tick++;
	blink ^= 1;                                              // 1 s blink period

	light = lightRaw * 100 / 4095;                           // the higher, the darker
	moist = moistRaw * 100 / 4095;
	if(MOIST_INVERT) moist = 100 - moist;                    // the higher, the wetter
```

- **Entry check**: If it is not a TIM1 update event, the handler returns immediately. `tick` increases by 1 every 500 ms and is the time base (DHT11 3 s, message 2 s), and `blink` toggles every tick and is used for the alarm blink (0.5 s ON + 0.5 s OFF = 1 s period).
- **% conversion**: The 12-bit ADC average (0 ~ 4095) is converted to 0 ~ 100 % so it is easy to compare with the thresholds. The light value L gets higher as it gets darker.
- **Moisture inversion**: The ADC value of this moisture sensor rises as the soil dries, so it is inverted with `100 - value` to mean "higher is wetter".

```c
	if(!alarmDry){
		dryCnt = (moist < DRY_TH) ? dryCnt + 1 : 0;
		if(dryCnt >= TICK_5S){ alarmDry = 1; alarmAck = 0; dryCnt = 0; }
	}
	else{
		wetCnt = (moist > WET_TH) ? wetCnt + 1 : 0;
		if(wetCnt >= TICK_5S){ alarmDry = 0; wetCnt = 0; }
	}
```

- **Continuous decision**: In the normal state, `moisture < DRY_TH (30 %)` is checked every tick, and during the alarm, `moisture > WET_TH (40 %)`. If the condition holds, the counter increases by 1, and if it breaks even once, the counter returns to 0. So the state changes only when the condition holds for 10 consecutive ticks (5 s).
- **Hysteresis**: The raise (30 %) and clear (40 %) thresholds are different, so the alarm does not toggle near the boundary.
- **ACK reset**: When a new alarm is raised, `alarmAck` is reset to 0 so that the repeated message is sent again.
- **All modes**: This runs regardless of the mode, so the alarm works in both AUTO and MANUAL.

```c
	if(mode == AUTO){
		if(dhtFail >= DHT_FAULT)               vent = 1;   // invalid DHT11 : fail-safe
		else if(temp > T_HIGH || hum > H_HIGH) vent = 1;   // OR  : start
		else if(temp < T_LOW  && hum < H_LOW)  vent = 0;   // AND : stop
		fanOn = winOpen = vent;
	}
	else{
		fanOn   = manFan;                                   // MANUAL : Bluetooth command
		winOpen = manWin;
	}
```

- **AUTO start (OR)**: Ventilation starts when temperature > 27 °C **or** humidity > 53 %.
- **AUTO stop (AND)**: It stops only when temperature < 25 °C **and** humidity < 50 %. Between the two conditions, `vent` is not changed and keeps its previous state, so the fan does not switch on and off frequently.
- **Fail-safe**: If the DHT11 fails 3 times in a row, its values cannot be trusted, so in AUTO the fan is forced on and the window is opened.
- **MANUAL**: Follows the Bluetooth commands (`manFan`, `manWin`) as they are. The alarm (`alarmDry`) is not used in this decision, so the alarm does not affect the ventilation.

```c
	if(mode == AUTO){
		if(autoWait > 0){                                   // 5 s detection, panel OFF
			autoWait--;
			autoDuty = 0;  onTicks = 0;
			if(autoWait == 0) zone = (light < DARK_ON) ? DARK : (light > BRIGHT_ON) ? BRIGHT : MID;
		}
		else{
			if(zone == DARK   && light < DARK_OFF)   zone = MID;
			if(zone == BRIGHT && light > BRIGHT_OFF) zone = MID;
			if(zone == MID){
				if(light > DARK_ON)        zone = DARK;
				else if(light < BRIGHT_ON) zone = BRIGHT;
			}
```

- **5 s detection wait**: When the `A` command sets `autoWait = 10`, the LED is kept off for 10 ticks (5 s). At the moment the wait ends, the first zone is decided from the current light value.
- **Zone decision with hysteresis**: The entry and exit values of each zone are different. DARK is entered at L > 40 % and left at L < 35 %, and BRIGHT is entered at L < 15 % and left at L > 20 %.
- **Effect**: Small fluctuations of the light value near a boundary do not change the zone, so the LED does not flicker.

```c
			float target;
			if(zone == DARK)        target = 1.0f;
			else if(zone == BRIGHT) target = 0.0f;
			else{
				target = (float)(light - BRIGHT_ON) / (DARK_ON - BRIGHT_ON);
				if(target > 1.0f) target = 1.0f;
				if(target < 0.0f) target = 0.0f;
			}

			if(autoDuty > 0) onTicks++;                     // minimum on-time (10 s)
			if(target == 0.0f && autoDuty > 0 && onTicks < TICK_MIN_ON) target = autoDuty;
			if(target == 0.0f) onTicks = 0;
			autoDuty = target;
		}
	}
```

- **Target duty**: DARK is 100 %, BRIGHT is 0 %, and MID is proportional to the light value as `(L − 15) / (40 − 15)`. The stronger the measured light (the smaller L), the lower the duty. The result is limited to 0 ~ 1.
- **Minimum on-time**: `onTicks` counts the ticks the LED has been on. Even if the target is 0 %, the previous duty is kept if fewer than 20 ticks (10 s) have passed since it turned on.
- **Effect**: Prevents the LED from turning off and on immediately because of short changes such as a hand shadow.

```c
	if(alarmDry)          ledDuty = blink ? 1.0f : 0.0f;   // 1 s blink period
	else if(mode == AUTO) ledDuty = autoDuty;
	else                  ledDuty = manDuty;

	PWM_duty(LED_PANEL, ledDuty);
	PWM_duty(FAN_PIN, fanOn ? FAN_DUTY : 0.0f);
	PWM_pulsewidth_us(SERVO_PIN, winOpen ? SERVO_OPEN : SERVO_CLOSE);

	if(tick % 6 == 0) dhtFlag = 1;                          // DHT11 every 3 s
	uiFlag = 1;                                             // messages + LCD every 500 ms
	clear_UIF(TIM1);
```

- **LED priority**: The "first matching row" rule of the assignment is implemented as the if-else order: alarm blink > AUTO duty > MANUAL duty. The alarm blink follows `blink` and alternates between 100 % and 0 % with a 1 s period.
- **PWM update**: The LED duty is written, and the fan duty is 80 % when ON and 0 % when OFF. The servo outputs a 1500 µs pulse when open and 500 µs when closed. All outputs are updated in one place every tick, so they never get out of step.
- **Setting flags**: `dhtFlag` is set every 6 ticks (3 s) and `uiFlag` every tick to hand work over to the main loop. UIF is cleared at the end.

**(5) DHT11 read and error handling `read_dht()`**

```c
void read_dht(void){
	char buf[48];
	int r = DHT11_read();                                    // ~25 ms blocking
	if(r == DHT11_OK){
		temp = DHT11_temperature();
		hum  = DHT11_humidity();
		if(dhtFail >= DHT_FAULT) send("DHT11 recovered\r\n");
		dhtFail = 0;
	}
	else if(r != DHT11_ERR_TOOSOON){                         // CHECKSUM, NO_REPLY, TIMEOUT
		dhtFail++;
		dhtFailTotal++;
		sprintf(buf, "DHT11 invalid (err %d) total %d\r\n", r, dhtFailTotal);
		send(buf);
		if(dhtFail == DHT_FAULT) send("DHT11 FAULT : AUTO -> fan ON, window OPEN\r\n");
	}
}
```

- **Where it is called**: Called from the main loop every 3 s. `DHT11_read()` takes about 25 ms, and about 5 ms of it blocks interrupts, so it must not be called inside an interrupt.
- **Success**: The temperature and humidity are updated. If the sensor was in the fault state, `DHT11 recovered` is sent, and the consecutive failure count is reset to 0.
- **Failure (CHECKSUM, NO_REPLY, TIMEOUT)**: `temp` and `hum` keep the last valid values. A message with the error code and the total count is sent, and the consecutive and total failure counts are increased. At the moment of the 3rd consecutive failure, `DHT11 FAULT` is sent once. The forced ventilation itself is done by the control loop by checking `dhtFail`.
- **TOOSOON excluded**: This means the read was refused because less than 2 s had passed since the previous read. It is not a sensor fault, so it is not counted as a failure.

**(6) Serial receive `USART6_IRQHandler()`**

```c
void USART6_IRQHandler(void){
	if(is_USART_RXNE(USART6)){
		char c = USART_read(USART6);
		if(c != '\r' && c != '\n'){ cmd = c; cmdFlag = 1; }    // handled in main
	}
}
```

- **Receive**: When one byte arrives (RXNE), it is read, stored in `cmd`, and only `cmdFlag` is set. Parsing and sending the response are done by `command()` in the main loop.
- **Ignore CR, LF**: Prevents the line-break characters that the terminal sends with Enter from being handled as commands and producing `unknown command`.
- **USART2**: The PC debug port uses the same code with the same `cmd` and `cmdFlag`, so the same commands can be sent from either Bluetooth or the PC.

**(7) Command parsing `command()`**

```c
void command(char c){
	char buf[80];
	if(c >= 'a' && c <= 'z') c -= 32;                        // accept lower case

	if		(c == 'A'){ autoWait = TICK_5S; mode = AUTO; 	send("MODE AUTO (light detect 5 s)\r\n"); }
	else if	(c == 'M'){ mode = MANUAL; 						send("MODE MANUAL\r\n"); }
	else if	(c == 'K'){ alarmAck = 1; 						send(alarmDry ? "ACK : ADD WATER stopped\r\n" : "ACK : no alarm\r\n"); }
	else if	(c == 'S'){                                      // one-line status
		sprintf(buf, "%s%s L=%d%% M=%d%% T=%d H=%d LED=%d%% FAN=%d WIN=%d DHTerr=%d\r\n",
		        mode == AUTO ? "AUTO" : "MANUAL", alarmDry ? "+ALARM" : "",
		        light, moist, temp, hum, (int)(ledDuty * 100 + 0.5f), fanOn, winOpen, dhtFailTotal);
		send(buf);
	}
```

- **Lower case accepted**: Lower-case letters are converted to upper case by subtracting 32.
- **Mode change**: `A` switches to AUTO with `autoWait = 10` and starts the 5 s detection wait, and `M` switches to MANUAL. The mode-change message is sent here as the response.
- **Alarm acknowledge**: `K` sets `alarmAck = 1` and stops only the repeated `ADD WATER` message. `alarmDry` is left unchanged, so the LED blink and the LCD ALARM continue until the moisture recovers.
- **Status output**: `S` sends the mode, alarm, light, moisture, temperature, humidity, LED duty, fan, window and total DHT11 errors in one line. It was used to measure the sensor values when choosing the thresholds.
- **`send()`**: Outputs the same string to Bluetooth (USART6) and to USART2 for debugging (`printf`) at the same time.

```c
	else if(mode != MANUAL){ send("in AUTO : send 'M' first\r\n"); }
	else if(c >= '0' && c <= '9'){
		manDuty = (c - '0') / 10.0f;                         // LED 0 ~ 90 %
		sprintf(buf, "LED %d%%\r\n", (c - '0') * 10);
		send(buf);
	}
	else if(c == 'F'){ manFan = 1; send("FAN ON\r\n");       }
	else if(c == 'G'){ manFan = 0; send("FAN OFF\r\n");      }
	else if(c == 'O'){ manWin = 1; send("WINDOW OPEN\r\n");  }
	else if(c == 'C'){ manWin = 0; send("WINDOW CLOSE\r\n"); }
	else send("unknown command\r\n");
}
```

- **Rejected in AUTO**: In AUTO, the LED, fan and window are controlled automatically by the sensors, so actuator commands are rejected with `in AUTO : send 'M' first`.
- **LED**: `0`~`9` are converted to a duty of 0 ~ 90 % (10 % steps) and stored in `manDuty`.
- **Fan, window**: `F`/`G` (fan ON/OFF) and `O`/`C` (window open/close) are stored in `manFan` and `manWin`. The actual outputs are applied at the next control-loop tick.
- **Response**: Every command gets a response message, and undefined keys get `unknown command`.

**(8) State-change messages `report()`**

```c
void report(void){
	static int pAlarm = 0, pVent = 0;                        // previous states
	static uint32_t lastMsg = 0;
	char buf[48];

	if(alarmDry != pAlarm){                                  // alarm raised / cleared
		send(alarmDry ? "ALARM DRY : ADD WATER\r\n" : "ALARM CLEARED\r\n");
		pAlarm = alarmDry;
		lastMsg = tick;
	}
	else if(alarmDry && !alarmAck && tick - lastMsg >= 4){   // repeat every 2 s until ACK
		send("ADD WATER\r\n");
		lastMsg = tick;
	}
```

- **State-change detection**: The previous alarm state is stored in the `static` variable `pAlarm`, and `ALARM DRY : ADD WATER` or `ALARM CLEARED` is sent only at the moment the value changes. The same message is not repeated every 500 ms.
- **Repeated alarm**: During the alarm and before ACK, `ADD WATER` is sent again each time 4 ticks (2 s) have passed since the last transmission. It stops when `K` is received.

```c
	int v = fanOn || winOpen;
	if(v != pVent){
		sprintf(buf, "VENT %s (T=%d H=%d)\r\n", v ? "ON" : "OFF", temp, hum);
		send(buf);
		pVent = v;
	}
}
```

- **Ventilation message**: Whether either the fan or the window is on is compared with `pVent`, and `VENT ON` / `VENT OFF` is sent only at the moment it changes.
- **Showing the cause**: The temperature and humidity at that moment are included in the message, so the terminal shows at which values ventilation started or stopped. This works in both AUTO and MANUAL.

**(9) LCD display `lcd_update()`**

```c
void lcd_update(void){
	char l1[17], l2[17];

	snprintf(l1, sizeof l1, "%-16s",
	         alarmDry ? "ALARM" : mode == MANUAL ? "MANUAL" : autoWait ? "AUTO (detect)" : "AUTO");

	if(alarmDry)                snprintf(l2, sizeof l2, "%-16s", blink ? "ADD WATER" : "");
	else if(fanOn || winOpen)   snprintf(l2, sizeof l2, "%2d%cC %2d%% VENT    ", temp, 0xDF, hum);
	else                        snprintf(l2, sizeof l2, "%2d%cC %2d%% LED%3d%%", temp, 0xDF, hum, (int)(ledDuty * 100 + 0.5f));

	LCD_setCursor(0, 0);	LCD_print(l1);
	LCD_setCursor(0, 1);	LCD_print(l2);
}
```

- **Line 1 (state)**: Shows one of ALARM > MANUAL > AUTO (detect) > AUTO in this order. The alarm needs immediate action from the user, so it comes first.
- **Line 2 (information)**: During the alarm, `ADD WATER` blinks with `blink` at a 1 s period. During ventilation, the temperature, humidity and `VENT` are shown; otherwise, the temperature, humidity and LED duty are shown. `0xDF` is the ° character of the LCD.
- **No leftover characters**: Both lines are always overwritten with a fixed width of 16 characters (`%-16s`, padded with spaces), so no old characters remain when the text becomes shorter.

## V. Results and Analysis

### Results

**Demo video link: [EC2026_SmartFarm_JuyoungLee_DaejinKim_Report - YouTube](https://www.youtube.com/watch?v=BB4Z35lSpI8)**

- **Structure**: One continuous, unedited take, with the Bluetooth terminal screen added in sync
- **Demo order**: Power ON → MANUAL control → enter AUTO → AUTO lighting → dry alarm → AUTO ventilation → DHT11 fault → back to MANUAL
- **Alarm demo**: The moisture sensor is moved between a dry cup and a wet cup

**(1) Demo scenes** (left: hardware, right: Bluetooth terminal)

| ![Power ON](img/result_01_power_on.jpg) | ![MANUAL LED 90 %](img/result_02_manual_led90.jpg) |
| :--: | :--: |
| *Figure 5. Power ON : MANUAL, LED 0 %, terminal READY* | *Figure 6. MANUAL : LED 90 % command, LCD and terminal match* |
| ![Enter AUTO](img/result_03_auto_enter.jpg) | ![Dry alarm](img/result_04_alarm_dry.jpg) |
| *Figure 7. Enter AUTO : MODE AUTO, 5-second detection wait* | *Figure 8. Dry alarm : LED blinking, LCD ALARM, ADD WATER repeated* |
| ![AUTO ventilation](img/result_05_auto_vent.jpg) | ![DHT11 fault](img/result_06_dht_fault.jpg) |
| *Figure 9. AUTO ventilation : VENT ON at H = 55 %* | *Figure 10. DHT11 fault : FAULT after 3 failures, forced ventilation* |

**(2) LCD display and sensor manipulation**

| ![LCD AUTO detect](img/result_07_lcd_auto_detect.jpg) | ![LCD VENT](img/result_08_lcd_vent.jpg) | ![LCD ALARM](img/result_09_lcd_alarm.jpg) |
| :--: | :--: | :--: |
| *Figure 11. LCD : AUTO (detect)* | *Figure 12. LCD : VENT during ventilation* | *Figure 13. LCD : ALARM* |
| ![LCD AUTO LED 0 %](img/result_10_lcd_auto_led0.jpg) | ![Light sensor covered](img/result_11_light_cover.jpg) | ![Moisture sensor in wet cup](img/result_12_moist_wet.jpg) |
| *Figure 14. LCD : AUTO, LED 0 %* | *Figure 15. Covering the light sensor to make it dark* | *Figure 16. Moving the moisture sensor to the wet cup* |

### Analysis

**(1) Why the LED brightness appears to converge even without a light shield**

- **Observation**: Even though no shield was attached to the light sensor, the LED brightness appeared to converge to one value without oscillating
- **Moving average**: Only 1/8 of each new light value is applied (about 1 s), so the sudden change at the moment the LED turns on is not reflected in the duty immediately
- **Hysteresis**: The entry and exit values of the DARK and BRIGHT zones differ by 5 %, so the zone does not change even if the LED light shifts the sensor value slightly. In these two zones, the duty is fixed at 100 % or 0 %
- **Minimum on-time**: Once the LED turns on, it does not turn off for 10 s, which prevents repeated ON/OFF
- **Limitation**: The feedback actually acts only in the MID zone (L 15 ~ 40 %), where proportional control is used, but the demo was mostly done under the lab lighting (L = 14 %, BRIGHT). It is hard to say that convergence is guaranteed without shielding, and this should be checked by logging the duty in the MID zone

**(2) Thresholds must be based on the measured range**

- **Problem**: The thresholds chosen arbitrarily at first (light dark 60 % / bright 35 %, humidity upper 70 %) were outside the actual sensor range, so covering the sensor did not reach full brightness and breathing on the sensor did not start ventilation
- **Solution**: The sensor values in the lab environment were measured with the `S` command, and the thresholds were placed again inside that range: light 40 % / 15 %, humidity upper 53 % (normal 43 %, breath 55 ~ 56 %)
- **Meaning**: Thresholds depend on the installation environment, so they must be measured again with the same procedure when the lighting or the sensor position changes

**(3) Timing error of tick-based decisions**

- **5 s decision**: The decision is made after 10 consecutive observations at 500 ms ticks, so the state changes 4.5 ~ 5.0 s after the condition actually becomes true. Changing `>=` to `>` guarantees at least 5.0 s
- **DHT11 period**: To avoid `TOOSOON`, the sensor is read every 3 s instead of the specified 2 s, so the ventilation response can be up to 3 s late and fault detection takes about 9 s
- **Meaning**: The control period (500 ms) and the sensor periods (125 ms, 3 s) set the resolution of the response time, so if the timing requirements are strict, the tick should be shortened or the number of decision counts adjusted

## VI. Reference

1. Y.-K. Kim, "Smart-Farm Management System", *Embedded Controller with STM32F4*, ch. 18. https://ykkimhgu.github.io/EC-STM32F4-Book/chapters/ch18-project/06-smart-farm.html (assignment specification, Figure 1, Figure 2)
2. Y.-K. Kim, EC-student repository (EC-STM32F4 library, `TU_DHT11.c`, `TU_I2C_LCD.c`). https://github.com/ykkimhgu/EC-student
3. STMicroelectronics, *RM0383 Reference manual: STM32F411xC/E advanced Arm-based 32-bit MCUs*.
4. STMicroelectronics, *UM1724 User manual: STM32 Nucleo-64 boards (MB1136)*, Rev 17. https://www.st.com/resource/en/user_manual/DM00105823-.pdf
5. Aosong (Guangzhou) Electronics, *DHT11 Temperature and Humidity Sensor datasheet*. https://www.lcsc.com/datasheet/lcsc_datasheet_1811061719_Aosong-Guangzhou-Elec-DHT11_C117051.pdf
6. I2C LCD : Hitachi, *HD44780U (LCD-II) Dot Matrix LCD Controller/Driver datasheet*. https://docs.rs-online.com/3a26/0900766b8001cfdd.pdf / Texas Instruments, *PCF8574 Remote 8-Bit I/O Expander for I2C Bus datasheet* (Rev. K). https://www.ti.com/product/PCF8574
7. ITead Studio, *HC-05 Bluetooth to Serial Port Module datasheet*. https://datasheetspdf.com/pdf/1418730/ITead/HC-05/1
8. *L9110 Motor Control Driver Chip datasheet*. https://elecrow.com/download/Datasheet-l9110.pdf
10. Fritzing parts (Nucleo-F411RE, DHT11, I2C LCD, L9110, fan), Fritzing Forum. https://forum.fritzing.org

### AI Tool Usage

**(1) Code review**

- **Materials provided**: The main code written by us (`PROJ_SmartFarm_main (2).c`), the assignment specification, and the EC library
- **Request**: We asked the AI to check, item by item, whether this code meets the conditions of the assignment specification (mode switching, AUTO lighting, ventilation, dry alarm, LCD display, Bluetooth messages, interrupts and timing, DHT11 error handling). The button (EXTI) item was excluded from the review.

**(2) Experiment checklist and demo order**

- **Checklist**: We asked for a list of the functions implemented in the code and the items to check in the experiment to confirm that each function actually works.
- **Demo order**: We asked, provided the code meets the conditions, for an easy-to-read order in which to show the required functions in the demo video.

**(3) Demo video editing**

- **Materials provided**: Two videos of the experiment (`IMG_1256.MOV`, `IMG_1257.MOV`) and one screen recording of the Bluetooth terminal
- **Request**: We asked for the three videos to be edited to meet the demo video criteria of the assignment, with the experiment scenes and the terminal screen shown together in sync. We then asked for all supplementary scenes at the end of the video to be cut.

**(4) Report translation**

- **Materials provided**: This report, written by us in Korean
- **Request**: We asked the AI to translate the whole report into English while keeping the structure, tables, code blocks and figures unchanged. The content of the report was written by us in Korean, and only the translation was done by the AI.



## Appendix

### 1. Additional Library

#### DHT11 API: `ecDHT11.h`

- [DHT example code](https://github.com/ykkimhgu/EC-student/blob/main/tutorial/tutorial-student/TU_DHT11.c)
  - The example sets `DHT11_PIN` to `PB_12`. This project connects the sensor to **PA_6**, so change that `#define` before running it.
- `DHT11_read()` blocks for about 25 ms, and about 5 ms of it runs with interrupts disabled.
- Do not call it inside an interrupt handler.
- `DHT11_ERR_CHECKSUM` and `DHT11_ERR_NO_REPLY` are treated as invalid readings. Keep the last valid value, report the error, and count the failures so they can be used in the report.

#### I2C API: `ecI2C2.h`

- [I2C LCD example code](https://github.com/ykkimhgu/EC-student/blob/main/tutorial/tutorial-student/TU_I2C_LCD.c)

### 2. Other Appendix

#### Sensor values measured to choose the thresholds

The sensor values in the lab environment were measured from the `S` command responses and the state-change messages, and the thresholds were placed inside that range.

| Sensor                       | Measurement condition    | Measured value          | Chosen threshold                    |
| :--------------------------- | :----------------------- | :---------------------- | :---------------------------------- |
| Light L (higher = darker)    | Lab lighting, normal     | 14 %                    | `BRIGHT_ON` 15 %, `BRIGHT_OFF` 20 % |
|                              | Sensor covered by hand   | Above 40 % (LED 100 %)  | `DARK_ON` 40 %, `DARK_OFF` 35 %     |
| Humidity H                   | Normal                   | 43 %                    | `H_LOW` 50 %                        |
|                              | Breathing on the sensor  | 55 ~ 56 %               | `H_HIGH` 53 %                       |
| Temperature T                | Normal                   | 24 °C                   | `T_HIGH` 27 °C, `T_LOW` 25 °C       |
| Moisture M (higher = wetter) | Start of the demo        | 36 %                    | `DRY_TH` 30 %, `WET_TH` 40 %        |

#### Control constants

| Constant                     | Value            | Meaning                                   |
| :--------------------------- | :--------------- | :---------------------------------------- |
| `TICK_5S`                    | 10 ticks         | AUTO detection wait, alarm raise/clear decision (5 s) |
| `TICK_MIN_ON`                | 20 ticks         | LED minimum on-time (10 s)                |
| `DHT_FAULT`                  | 3 times          | DHT11 consecutive-failure fault decision  |
| `FAN_DUTY`                   | 0.8              | Duty when the fan is ON                   |
| `SERVO_CLOSE` / `SERVO_OPEN` | 500 µs / 1500 µs | Window closed / open pulse width          |

### 3. Troubleshooting

**(1) The ventilation fan does not run**

- **Symptom**: With the fan command (`F`) or under the AUTO ventilation condition, the terminal correctly prints `FAN ON` and `VENT ON` and the LCD shows `VENT`, but the fan does not run
- **Cause**: The input signal wire of the fan driver (L9110) was plugged into a pin other than the fan PWM output pin **PA_15 (TIM2 CH1)**. The code was outputting PWM on PA_15, so the signal did not reach the driver
- **Diagnosis**: The messages and LCD were correct, so the problem was judged to be wiring, not the control logic. The position of the signal wire was checked against the MCU configuration table and the circuit diagram (Figure 3)
- **Solution**: After plugging the signal wire back into PA_15, the fan worked correctly when checked with the `F` / `G` commands and AUTO ventilation (breathing on the sensor)
- **Lesson**: On densely packed headers such as the Morpho header, a one-pin offset means a different pin, so if an actuator does not respond, check the pin position before the code

**(2) Missing parentheses in the threshold macros changed the MID-zone duty**

- **Symptom**: The LED duty in the MID zone did not match the designed formula `(L − 15) / (40 − 15)`
- **Diagnosis**: The thresholds were defined without parentheses, as in `#define BRIGHT_ON BRIGHT_OFF-5`. Macros are substituted literally, so `(light - BRIGHT_ON) / (DARK_ON - BRIGHT_ON)` was computed as `(light - 20-5) / (40 - 20-5)`, i.e., `(L − 25) / 15`. In the comparisons (`light < BRIGHT_ON`), the result was the same, so the zone decision had no problem and the bug was found late
- **Solution**: The macros were wrapped in parentheses, as in `#define DARK_OFF (DARK_ON - 5)` and `#define BRIGHT_ON (BRIGHT_OFF-5)`. A macro that contains an expression must always be wrapped in parentheses

**(3) DHT11 reads are skipped (`DHT11_ERR_TOOSOON`)**

- **Symptom**: When reading every 2 s (4 ticks) as specified, some reads are not performed
- **Diagnosis**: The library does not communicate with the sensor and returns `DHT11_ERR_TOOSOON` if less than 2 s have passed since the previous read. 4 ticks are exactly 2 s, so depending on when the main loop handles the flag, the interval can be slightly shorter than 2 s
- **Solution**: The sensor is read every 6 ticks (3 s) to leave a margin, and `TOOSOON` is not counted in the failure count (`dhtFail`) because it is not a sensor fault. As a trade-off, the ventilation response and the fault decision (about 9 s) are delayed accordingly

**(4) The LED and fan turn on right after power-on**

- **Symptom**: The initial state should be LED OFF, fan OFF and window CLOSED, but after initialization alone the LED turns on and the fan runs
- **Diagnosis**: `PWM_init()` starts the output at a default duty of 50 %
- **Solution**: In `setup()`, the line right after each PWM initialization writes LED/fan duty 0 % and the servo closed pulse (500 µs)

**(5) Nothing is shown on the LCD**

- **Diagnosis**: The provided `LCD_init()` only sends the LCD initialization commands and does not turn on the I2C peripheral (I2C1)
- **Solution**: `I2C1_init()` is called before `LCD_init()`. In addition, both lines are always written with a fixed width of 16 characters, which also removes the problem of old characters remaining when the text becomes shorter
