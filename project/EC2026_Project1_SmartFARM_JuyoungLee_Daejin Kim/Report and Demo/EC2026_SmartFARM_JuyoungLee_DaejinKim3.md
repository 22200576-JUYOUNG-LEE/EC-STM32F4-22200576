# 스마트팜 관리 시스템 (Smart-Farm Management System)

**Date:** 2026-11-21

**Author/Partner:** Juyoung Lee/ Daejin Kim

**Github:** 

**Demo Video:** 

## I. 서론 (Introduction)

### 개요 (Overview)

조도에 따라 켜지는 보조 조명, 온도·습도에 따른 환기, 토양 건조 경보 기능을 갖춘 STM32 기반 스마트팜 시스템을 설계한다.

![프로젝트 개념도](https://ykkimhgu.github.io/EC-STM32F4-Book/assets/ch18/Smart_Farm_Overview.webp)

*Figure 1. 스마트팜 개념도.*

![시스템 구성도](https://ykkimhgu.github.io/EC-STM32F4-Book/assets/ch18/Smart_Farm_System_Overview.webp)

*Figure 2. 주어진 센서, 표시 장치, 구동기로 구성한 시스템 개요.*

### 요구 사항 (Requirements)

#### 하드웨어 (Hardware)

| 분류               | 부품                                                         |    수량 | 비고                                                         |
| :----------------- | :----------------------------------------------------------- | ------: | :----------------------------------------------------------- |
| **MCU**            | STM32 Nucleo-F411RE 보드                                     |       1 | 모든 제어 판단을 담당                                        |
| **디지털 센서**    | DHT11 온도 / 습도 센서                                       |       1 | 데이터선에 외부 풀업 저항 필요                               |
| **아날로그 센서**  | 조도 센서                                                    |       1 | 온실 **안쪽**에 설치하고, LED 패널의 직사광을 가릴 것        |
|                    | 수분 센서                                                    |       1 | 토양의 수분을 측정                                           |
| **표시 장치**      | I2C LCD                                                      |       1 | 제공된 I2C 라이브러리 사용                                   |
| **구동기**         | LED 조명 패널                                                |       1 | PWM 입력 1개. duty로 밝기를 정함                             |
|                    | 환기 팬                                                      |       1 | DC 모터 드라이버 필요                                        |
|                    | 창문 서보 모터                                               |       1 | 환기창을 여닫음. 별도 전원 사용                              |
| **통신**           | Bluetooth 모듈                                               |       1 | USART6에 시리얼 연결                                         |
| **기타**           | 아크릴 온실, 수경 재배 용기, 재배 컵 4개, 배양토, 고정용 부품 | 지급분 |                                                              |

> 키트에 물 펌프가 없으므로, 토양이 건조하면 급수 대신 `DRY` 경보를 발생시킨다.

#### 소프트웨어 (Software)

- IDE: VS Code
- 컴파일러: PlatformIO `framework = cmsis`
- 라이브러리: EC-STM32F4
- 추가 라이브러리: EC-STM32F4 `ecDHT11`, `ecI2C2`
  - `TU_DHT11.c`와 `TU_I2C_LCD.c` 참고

## II. 문제 (Problem)

### 개요 (Overview)

다음 조건에 따라 보조 조명, 환기, 경보를 제어하는 스마트팜 시스템을 만든다.

| 상태       | 조건             | 요구 동작                                                    |
| :--------- | :--------------- | :----------------------------------------------------------- |
| **AUTO**   | `mode == AUTO`   | 조도 센서 값으로 보조 LED 조명을 설정한다. 환기창과 팬을 자동으로 제어한다. |
| **MANUAL** | `mode == MANUAL` | 조명, 환기, 팬이 Bluetooth 명령을 따른다.                    |
| **ALARM**  | `alarm == DRY`   | 토양이 너무 건조할 때. 경보가 해제되면 직전에 선택된 모드(AUTO 또는 MANUAL)로 돌아간다. |

- AUTO / MANUAL은 Bluetooth 명령 `A` / `M`으로 선택한다.
- 기본 모드는 MANUAL이다.
- 전원을 켜면 출력은 **LED OFF, 팬 OFF, 창문 CLOSED** 상태에서 시작한다.
- **LED 패널 밝기는 조도 센서 값만으로 정한다.**
- 두 임계값 경계에 히스테리시스를 두어 경계에서 패널이 깜빡이지 않게 하고, 패널에 **최소 점등 시간**을 두어 식물이나 시연에 필요한 것보다 빠르게 전환되지 않게 한다.
- AUTO는 `A` 명령을 받은 뒤 **5초 지연** 후에 조도 감지를 시작한다.

### 기본 기능 (Basic Functions)

| 기능            | 요구 동작                                                    |
| :-------------- | :----------------------------------------------------------- |
| **조명**        | AUTO에서는 조도 센서 값으로 LED 패널을 구동해 부족한 빛을 LED로 보충한다. 어두움 임계값보다 어두우면 최대 밝기, 밝음 임계값보다 밝으면 소등, 그 사이에서는 비례하는 duty로 켠다. mode='ALARM'에서는 패널을 **점멸**한다. |
| **환기**        | AUTO에서는 온도 **또는** 습도가 상한 임계값을 넘으면 환기 팬을 돌리고 서보로 창문을 연다. 두 값이 **모두** 하한 임계값 아래로 내려간 뒤에만 팬을 멈추고 창문을 닫는다. |
| **수분**        | 모든 상태에서, 측정값이 건조 임계값 아래로 **5초** 유지되면 `DRY`를 발생시킨다. 회복 임계값 위로 **5초** 유지되면 해제한다. 자동 급수는 필요 없다. |
| **모드 선택과 경보 확인** | Bluetooth 명령 `A` / `M`으로 AUTO / MANUAL을 전환한다. 경보는 Bluetooth로 확인(acknowledge)하고, LCD에 표시한다. |
| **LCD**         | 현재 상태와 지시된 특정 정보를 표시한다.                     |

> 조도 센서, 수분, 온도, 습도에 적절한 임계값을 정한다. 환기는 일반적인 쾌적 제어이므로, 위험한 온도가 아니라 약간 따뜻한 온도를 기준으로 고른다.
>
> DHT11에 입김을 불거나 두 손으로 감싸면 환기가 시작될 만큼 측정값이 변하므로, 별도 장비 없이 시연할 수 있다.
>
> **경보는 환기와 창문에 영향을 주지 않는다.** 이들은 항상 자기 규칙을 따른다. AUTO에서는 온도·습도 임계값, MANUAL에서는 Bluetooth 명령이다. `DRY`는 LED 패널과 LCD만 바꾼다.

### 조명과 표시 응답 (Light and Display Response)

LED 패널은 **PWM 출력 하나**로 구동하며, duty가 밝기를 정한다. 아래 항목 중 **처음으로 해당하는 행** 하나만 적용한다.

- ALARM = DRY: 모든 모드에서 1초마다 **점멸**
- AUTO, 너무 어두움: **ON**, duty 100 %
- AUTO, 매우 밝음: **OFF**, duty 0 %
- AUTO, 두 수준 사이: **ON**, duty는 조도 센서 값으로 정하며 **측정된 빛이 강해질수록 낮아진다**
- MANUAL: Bluetooth 명령을 따른다

LCD에는 다음 내용을 표시해야 한다.

- 상태 이름: AUTO, MANUAL, ALARM
- 상태 = AUTO, MANUAL
  - 온도, 습도 측정값, LED duty (00°, 00%, LED 70%)
- 상태 + 환기
  - 온도, 습도 측정값, VENT (00°, 00%, VENT)
- 상태 = ALARM
  - ADD WATER (1초 점멸)

> 표시 조건 사이에 우선순위가 충돌하면, 적절한 설명과 함께 우선순위를 직접 정할 수 있다.
>
> **조도 센서를 LED 패널 빛으로부터 가리는 것은 권장 사항이 아니라 필수 요구 사항이다.** 센서가 온실 안에 있으므로 센서가 제어하는 패널의 빛도 센서에 닿고, duty는 그 측정값으로 계속 정해진다. 가리지 않으면 둘이 폐루프를 이룬다. 패널이 밝아지면 측정값이 올라가고, duty가 내려가고, 측정값이 떨어지면서, 밝기가 안정되지 못하고 출렁인다. 센서를 온실 벽(유리면) 쪽으로 향하게 하거나 작은 가림막 뒤에 두어, 패널 빛의 일부만 닿게 한다. 센서를 어디에 설치했는지, 밝기가 안정되는 것을 어떻게 확인했는지 보고한다.

### 서버로 보내는 통신 메시지 (Communication Message to server)

조건이 바뀔 때마다 Bluetooth로 메시지를 한 줄 보내 노트북 화면에 표시한다. 모든 메시지는 `send()` 함수 하나로 보내며, 같은 문자열이 USART6(Bluetooth, 9600 baud)과 USART2(PC 디버그, `printf`)에 동시에 출력된다. 명령도 두 포트에서 똑같이 받는다.

| 역할            | 이 프로젝트의 구현                                           |
| :-------------- | :----------------------------------------------------------- |
| 상태 변화 알림  | `report()`가 500 ms마다 직전 상태와 비교해, 경보와 환기 상태가 바뀐 순간에만 메시지를 보낸다. 모드 전환은 명령 응답으로, DHT11 오류와 복구는 `read_dht()`에서 보낸다. |
| 원격 제어       | 1바이트 명령 키로 모드를 선택하고, MANUAL에서 LED duty, 팬, 창문을 명령한다. |
| 경보 확인 (ACK) | `K`를 보내면 `alarmAck = 1`이 되어 2초마다 반복되는 `ADD WATER`만 멈춘다. `alarmDry`는 그대로 남으므로, LED 점멸과 LCD의 ALARM 표시는 수분이 회복될 때까지 유지된다. |

#### 명령 키 (노트북 → 보드)

| 키      | 동작                                  | 받는 모드 | 응답 메시지                                      |
| :------ | :------------------------------------ | :-------- | :----------------------------------------------- |
| `A`     | AUTO 모드 진입, 5초 동안 조도 감지 대기 | 항상      | `MODE AUTO (light detect 5 s)`                   |
| `M`     | MANUAL 모드 진입                      | 항상      | `MODE MANUAL`                                    |
| `K`     | 경보 확인 (반복 메시지 정지)          | 항상      | `ACK : ADD WATER stopped` / `ACK : no alarm`     |
| `S`     | 현재 상태 한 줄 출력                  | 항상      | `MANUAL L=14% M=36% T=24 H=43 LED=0% FAN=0 WIN=0 DHTerr=0` |
| `0`~`9` | LED duty 0 ~ 90 % (10 % 단위)          | MANUAL    | `LED 50%`                                        |
| `F` / `G` | 팬 ON / OFF                         | MANUAL    | `FAN ON` / `FAN OFF`                             |
| `O` / `C` | 창문 OPEN / CLOSE                   | MANUAL    | `WINDOW OPEN` / `WINDOW CLOSE`                   |

- 소문자도 대문자로 바꿔 인식하고, CR과 LF는 수신 인터럽트에서 버린다.
- AUTO에서 MANUAL 전용 키를 보내면 `in AUTO : send 'M' first`로 거부한다. 정의되지 않은 키에는 `unknown command`로 답한다.
- `S` 응답의 첫 단어는 모드이고, 경보 중이면 `+ALARM`이 붙는다(예: `AUTO+ALARM ...`). `DHTerr`는 누적 실패 횟수 `dhtFailTotal`이다.

#### 상태 변화 메시지 (보드 → 노트북)

| 메시지                                        | 보내는 시점                                           | 보내는 함수   |
| :-------------------------------------------- | :---------------------------------------------------- | :------------ |
| `SMART FARM READY (MANUAL)`                   | 초기화 완료 직후 1회                                  | `main()`      |
| `MODE AUTO (light detect 5 s)` / `MODE MANUAL` | 모드가 바뀔 때                                        | `command()`   |
| `ALARM DRY : ADD WATER`                       | 수분이 `DRY_TH`(30 %) 아래로 5초 유지되어 경보 발생    | `report()`    |
| `ADD WATER`                                   | 경보 중이고 ACK 전이면 2초(4 tick)마다 반복            | `report()`    |
| `ALARM CLEARED`                               | 수분이 `WET_TH`(40 %) 위로 5초 유지되어 경보 해제      | `report()`    |
| `VENT ON (T=24 H=55)` / `VENT OFF (T=24 H=49)` | 팬 또는 창문 상태가 바뀔 때 (AUTO, MANUAL 모두)        | `report()`    |
| `DHT11 invalid (err n) total k`               | DHT11 읽기 실패 시마다 (`DHT11_ERR_TOOSOON` 제외)      | `read_dht()`  |
| `DHT11 FAULT : AUTO -> fan ON, window OPEN`   | 3회 연속 실패한 순간 1회                              | `read_dht()`  |
| `DHT11 recovered`                             | 고장 판정 뒤 처음으로 읽기에 성공했을 때              | `read_dht()`  |

> 메시지 전송과 `sprintf`는 시간이 걸리므로 인터럽트에서 하지 않는다. TIM1 인터럽트는 `uiFlag`만 세우고, main 루프가 `report()`를 호출한다. 상태 변화는 `pAlarm`, `pVent`에 저장한 직전 값과 비교해 판단하므로, 같은 메시지가 매 tick 반복되지 않는다.

### 인터럽트, 타이밍, 오류 처리 (Interrupt, Timing and Fault Handling)

| 요구 조건                          | 이 프로젝트의 대응                                           |
| :--------------------------------- | :----------------------------------------------------------- |
| 타이머 update 인터럽트 최소 1개    | `TIM1_UP_TIM10_IRQHandler`, 500 ms. 경보, 환기, 조명 판단과 PWM 출력을 모두 이 제어 루프에서 한다. |
| JADC 사용, 적절한 트리거 주기      | ADC1 injected 그룹(JDR1 조도, JDR2 수분)을 TIM5 TRGO 125 ms, rising edge로 트리거한다. `ADC_IRQHandler`의 JEOC에서 8회 이동 평균을 낸다. 제어 루프 1주기(500 ms)에 새 샘플이 4개 들어오고, 평균 창은 약 1초다. |
| 긴 blocking 지연 금지              | 인터럽트에서는 계산과 flag 설정만 한다. 약 25 ms가 걸리는 `DHT11_read()`, `sprintf`와 메시지 전송, LCD 갱신은 main 루프에서 flag(`dhtFlag`, `uiFlag`, `cmdFlag`)를 보고 처리한다. 코드 어디에도 `delay_ms()`가 없다. |
| 잘못된 센서 값 보고                | DHT11이 `CHECKSUM`, `NO_REPLY`, `TIMEOUT`을 반환하면 `temp`, `hum`은 마지막 정상값을 유지한다. 그리고 `DHT11 invalid (err n) total k`를 보내고 `dhtFail`, `dhtFailTotal`을 1씩 늘린다. `TOOSOON`은 호출 간격 문제이므로 실패로 세지 않는다. |
| DHT11 값이 계속 잘못될 때 (AUTO)   | 3회 연속 실패(`dhtFail >= DHT_FAULT`)하면 고장으로 판정한다. 이때 `DHT11 FAULT` 메시지를 보내고, 제어 루프가 `vent = 1`로 팬을 돌리고 창문을 연다. 정상 값이 한 번 들어오면 `dhtFail = 0`, `DHT11 recovered`를 보내고 원래 온습도 규칙으로 돌아간다. |
| DHT11 값이 계속 잘못될 때 (MANUAL) | 오류 메시지만 보낸다. 팬과 창문은 계속 `manFan`, `manWin` 명령을 따르며, 고장 판정이 명령을 덮어쓰지 않는다. |

인터럽트 구성과 주기를 정리하면 다음과 같다.

| 인터럽트             | 주기 / 발생 조건       | 하는 일                                                     |
| :------------------- | :--------------------- | :---------------------------------------------------------- |
| TIM1 update          | 500 ms                 | 센서 값 % 변환, 경보, 환기, 조명 판단, PWM 출력. `blink` 반전. 6 tick마다 `dhtFlag`(3 s), 매 tick `uiFlag` |
| ADC1 JEOC            | 125 ms (TIM5 TRGO)     | JDR1, JDR2를 읽어 이동 평균 `lightRaw`, `moistRaw` 갱신      |
| USART6 RXNE          | Bluetooth 1바이트 수신 | CR, LF를 빼고 `cmd` 저장, `cmdFlag = 1`                       |
| USART2 RXNE          | PC 1바이트 수신        | USART6과 같음                                               |

> DHT11은 명세의 2초가 아니라 **3초**마다 읽는다. 라이브러리가 직전 읽기 후 2초가 지나지 않으면 `DHT11_ERR_TOOSOON`을 반환하므로, 500 ms tick 4회(정확히 2초)로 두면 경계에서 읽기가 건너뛰어질 수 있어 6 tick으로 여유를 두었다. 고장 판정까지는 약 9초(3회 × 3초)가 걸린다.

## III. 하드웨어 구성 (Hardware Configuration)

### MCU 구성 (MCU Configuration)

| Function           | Peripheral                                      | Pin (Arduino)                    | Configuration (이 프로젝트)                                  |
| :----------------- | :---------------------------------------------- | :------------------------------- | :----------------------------------------------------------- |
| Ventilation fan    | TIM2 CH1 (PWM)                                  | PA_15 (D32)                      | 주기 1 ms (1 kHz). ON일 때 duty 80 % (`FAN_DUTY` 0.8), OFF일 때 0 % |
| Window servo       | TIM3 CH2 (PWM)                                  | PC_7 (D9)                        | 주기 20 ms (50 Hz). 닫힘 펄스폭 500 µs, 열림 1500 µs         |
| LED lighting panel | TIM4 CH2 (PWM)                                  | PB_7                             | 주기 1 ms (1 kHz). duty 0 ~ 100 %. 초기화 직후 0 %로 설정    |
| Control loop       | TIM1 (update interrupt)                         | none                             | 500 ms. 경보, 환기, 조명 판단과 PWM 출력을 이 인터럽트에서 수행 |
| Light sensor       | ADC1 injected, result in JDR1                   | PA_0 (A0)                        | TIM5 TRGO 125 ms, rising edge. JEOC 인터럽트에서 8회 이동 평균 |
| Moisture sensor    | ADC1 injected, result in JDR2                   | PA_1 (A1)                        | TIM5 TRGO 125 ms. 8회 이동 평균. 마를수록 ADC가 커지는 센서라 100 - 값으로 반전 |
| DHT11              | GPIO, bit-banged (SysTick µs timing, `ecDHT11`) | PA_6 (D12)                       | 3초에 1회 읽기 (500 ms tick 6회마다 flag). main 루프에서 호출 |
| I2C LCD            | I2C1                                            | PB_8 (D21, SCL), PB_9 (D20, SDA) | Standard mode 100 kHz, 주소 0x27, 16×2. 500 ms마다 갱신      |
| Bluetooth          | USART6                                          | PA_11 (D18, TX), PA_12 (D19, RX) | 9600 baud, 8-N-1. RX 인터럽트로 명령 1바이트 수신            |
| Debug serial       | USART2                                          | PA_2 (TX), PA_3 (RX)             | 9600 baud. Bluetooth와 같은 메시지를 printf로 출력하고 같은 명령을 수신 |

> LED 패널의 기본 실드 위치는 PB_5인데, 이 핀은 TIM3 CH2라서 서보와 충돌한다. 신호선을 PB_7로 옮긴다.

### 회로도 (Circuit Diagram)

![회로도](img/circuit_diagram.png)

*Figure 3. Fritzing으로 그린 회로도 (브레드보드 뷰).*

## IV. 알고리즘 (Algorithm)

### 논리 설계 (Logic Design)



![image-20261121112758330](./img/image-20261121112758330.png)

*Figure 4. 상태도. (a) 운전 모드는 Bluetooth 명령으로 바뀌고, (b) 경보 플래그는 수분 값으로 바뀐다. 두 상태는 서로 독립적이므로, 경보가 풀리면 그때의 모드 동작으로 그대로 돌아간다.*

#### 상태 전이표

| 대상               | 현재 상태     | 조건 (입력)                     | 다음 상태 / 출력                         |
| :----------------- | :------------ | :------------------------------ | :--------------------------------------- |
| **모드**           | MANUAL        | 명령 `A`                        | AUTO (detect), `autoWait = 10`           |
|                    | AUTO (detect) | `autoWait`가 0이 됨 (5 s)       | AUTO, 조도 구역 판정 시작                |
|                    | AUTO          | 명령 `M`                        | MANUAL                                   |
| **경보**           | 정상          | 수분 < `DRY_TH`가 10 tick 연속  | DRY, `alarmAck = 0`                      |
|                    | DRY           | 수분 > `WET_TH`가 10 tick 연속  | 정상                                     |
| **환기** (AUTO)    | 정지          | T > `T_HIGH` **또는** H > `H_HIGH` | 팬 ON, 창문 OPEN                      |
|                    | 동작          | T < `T_LOW` **그리고** H < `H_LOW` | 팬 OFF, 창문 CLOSE                    |
|                    | 모든 상태     | DHT11 연속 실패 ≥ 3회           | 팬 ON, 창문 OPEN (안전 동작)             |
| **조도 구역** (AUTO) | MID         | L > `DARK_ON` (40)              | DARK, duty 100 %                         |
|                    | DARK          | L < `DARK_OFF` (35)             | MID, 비례 duty                           |
|                    | MID           | L < `BRIGHT_ON` (15)            | BRIGHT, duty 0 % (최소 점등 시간 후)     |
|                    | BRIGHT        | L > `BRIGHT_OFF` (20)           | MID, 비례 duty                           |

L은 조도 센서 값(0 ~ 100 %)이며 **클수록 어둡다**. MID 구역의 duty는 (L − `BRIGHT_ON`) / (`DARK_ON` − `BRIGHT_ON`)이다.

#### 플래그와 상태 변수

인터럽트와 main 루프가 함께 쓰는 변수는 모두 `volatile`로 선언했다. 인터럽트는 flag만 세우고, 시간이 걸리는 일은 main 루프가 flag를 확인한 뒤 처리한다.

**(1) 이벤트 flag** (인터럽트 → main 루프)

| 이름              | 세우는 곳 (= 1)              | 처리하는 곳 (= 0)       | 의미                                         |
| :---------------- | :--------------------------- | :---------------------- | :------------------------------------------- |
| `cmdFlag` | USART6 / USART2 RX 인터럽트  | main → `command(cmd)`   | 새 명령 문자가 들어옴                        |
| `dhtFlag`         | TIM1 인터럽트 (6 tick마다)   | main → `read_dht()`     | DHT11을 읽을 시간 (3 s)                      |
| `uiFlag`          | TIM1 인터럽트 (매 tick)      | main → `report()`, `lcd_update()` | 메시지와 LCD를 갱신할 시간 (500 ms) |

**(2) 상태 변수**

| 이름                 | 값                        | 바꾸는 곳                  | 의미                                               |
| :------------------- | :------------------------ | :------------------------- | :------------------------------------------------- |
| `mode`               | `MANUAL` / `AUTO`         | `command()`                | 운전 모드. 초기값 `MANUAL`                         |
| `autoWait`           | 10 → 0                    | `command()`, TIM1          | AUTO 진입 후 남은 조도 감지 대기 tick (5 s)        |
| `alarmDry`           | 0 / 1                     | TIM1                       | 건조 경보 중이면 1                                 |
| `alarmAck`           | 0 / 1                     | TIM1 (0), `command()` (1)  | 사용자가 `K`로 경보를 확인했으면 1. 반복 메시지 정지 |
| `zone`               | `DARK` / `MID` / `BRIGHT` | TIM1                       | AUTO 조도 구역 (히스테리시스 적용)                 |
| `vent`               | 0 / 1                     | TIM1                       | AUTO 환기 상태                                     |
| `manFan`, `manWin`   | 0 / 1                     | `command()`                | MANUAL 팬, 창문 명령                               |
| `fanOn`, `winOpen`   | 0 / 1                     | TIM1                       | 실제 출력 (AUTO면 `vent`, MANUAL이면 `manFan`, `manWin`) |
| `manDuty`, `autoDuty`, `ledDuty` | 0.0 ~ 1.0     | `command()`, TIM1          | MANUAL duty, AUTO duty, 최종 LED duty              |

**(3) 카운터**

| 이름                   | 바꾸는 곳     | 의미                                                        |
| :--------------------- | :------------ | :---------------------------------------------------------- |
| `tick`                 | TIM1          | 500 ms마다 1 증가. DHT11 주기와 메시지 반복 간격 계산에 사용 |
| `blink`                | TIM1          | 매 tick 반전. 경보 LED 점멸과 LCD `ADD WATER` 점멸 위상     |
| `dryCnt`, `wetCnt`     | TIM1          | 건조 / 회복 조건이 연속으로 유지된 tick 수 (10이면 5 s)     |
| `onTicks`              | TIM1          | LED가 켜져 있던 tick 수. 20 미만이면 끄지 않음 (최소 점등 10 s) |
| `dhtFail`              | `read_dht()`  | DHT11 연속 실패 횟수. 3 이상이면 고장 판정                  |
| `dhtFailTotal`         | `read_dht()`  | DHT11 누적 실패 횟수. 오류 메시지와 `S` 응답에 표시         |

#### 초기화부터의 실행 흐름

**(1) 초기화 `setup()`**: 아래 순서로 한 번 실행한다.

1. **클록**: `RCC_PLL_init()`으로 84 MHz, `SysTick_init()`으로 1 ms 기준을 만든다. SysTick은 DHT11의 µs 타이밍에도 쓰인다.
2. **출력 먼저 끄기**: LED(PB_7)와 팬(PA_15) PWM을 1 kHz로 초기화한 직후 duty를 0 %로 쓰고, 서보(PC_7)는 50 Hz로 초기화한 직후 닫힘 펄스(500 µs)를 쓴다. `PWM_init()`의 기본 duty가 50 %이므로, 전원을 켠 순간 구동기가 움직이지 않도록 가장 먼저 한다.
3. **LCD**: `I2C1_init()` 뒤에 `LCD_init()`을 호출한다.
4. **통신**: USART2(PC)와 USART6(Bluetooth)을 9600 baud, RX 인터럽트로 연다.
5. **센서**: `DHT11_init(PA_6)`. JADC로 조도(PA_0 → JDR1)와 수분(PA_1 → JDR2)을 묶고, TIM5 TRGO 125 ms로 트리거를 시작한다.
6. **제어 루프 시작**: 마지막으로 `TIM_UI_init(TIM1, 500)`을 켠다. 다른 장치가 모두 준비된 뒤에 제어 판단이 시작되도록 맨 뒤에 둔다.

초기화가 끝나면 `SMART FARM READY (MANUAL)`을 보내고, `mode = MANUAL`, LED OFF, 팬 OFF, 창문 CLOSED 상태로 main 루프에 들어간다.

**(2) 동작 중: 인터럽트와 main 루프의 역할 분담**

| 실행 위치         | 주기 / 조건        | 하는 일                                                         |
| :---------------- | :----------------- | :-------------------------------------------------------------- |
| ADC JEOC 인터럽트 | 125 ms (TIM5 TRGO) | 조도·수분 이동 평균 갱신                                        |
| USART RX 인터럽트 | 명령 1바이트 수신  | 명령 저장 → `cmdFlag = 1`                                       |
| TIM1 인터럽트     | 500 ms             | 1. 센서 값 % 변환                                               |
|                   |                    | 2. 수분 경보 판정 (`dryCnt` / `wetCnt`)                         |
|                   |                    | 3. 환기 판정 (AUTO: 온습도, MANUAL: 명령)                       |
|                   |                    | 4. 조명 판정 (AUTO: 5 s 대기 → 구역 판정 → 최소 점등)           |
|                   |                    | 5. 출력 우선순위 적용 후 PWM 갱신 (경보 점멸 > AUTO > MANUAL)   |
|                   |                    | 6. `dhtFlag` (6 tick마다), `uiFlag` (매 tick) 세우기            |
| main `while(1)`   | `cmdFlag`          | 1. `command()`: 모드 전환, 명령 처리, 응답 전송                 |
|                   | `dhtFlag`          | 2. `read_dht()`: DHT11 읽기 (~25 ms), 오류 처리                 |
|                   | `uiFlag`           | 3. `report()`: 상태 변화 메시지 전송                            |
|                   |                    | 4. `lcd_update()`: LCD 2줄 갱신                                 |

판단과 PWM 출력은 항상 500 ms 주기의 TIM1 인터럽트 안에서 끝나므로 제어 주기가 일정하다. blocking이 있는 작업(DHT11 읽기, 문자열 전송, LCD 갱신)은 모두 main 루프에서 하므로 인터럽트가 늦어지지 않는다.



### 코드 (Code)

코드(비공개 저장소) 링크를 여기에 적는다: GitHub 같은 코드 링크 추가

**(1) main 루프 `main()`**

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

- **초기화**: `setup()`으로 클록, 출력, 통신, 센서, 타이머를 모두 준비한 뒤 시작 메시지를 보낸다.
- **flag 방식**: 인터럽트는 flag만 세우고, main 루프는 flag를 확인해 0으로 지운 뒤 해당 함수를 호출한다. flag를 먼저 지우므로 처리 중에 새 이벤트가 들어와도 놓치지 않는다.
- **blocking 분리**: 명령 응답(`sprintf`, 전송), DHT11 읽기(약 25 ms), LCD 갱신(I2C)은 시간이 걸리므로 인터럽트가 아닌 여기서 처리한다. 그래서 TIM1 제어 주기 500 ms가 흔들리지 않는다.

**(2) 초기화 `setup()`**

```c
	RCC_PLL_init();                         // 84 MHz
	SysTick_init();                         // 1 ms

	// Outputs first : LED OFF, fan OFF, window CLOSED (PWM_init gives 50 %)
	PWM_init_us(LED_PANEL, 1000);	PWM_duty(LED_PANEL, 0.0f);
	PWM_init_us(FAN_PIN, 1000);		PWM_duty(FAN_PIN, 0.0f);
	PWM_init(SERVO_PIN, 20);		PWM_pulsewidth_us(SERVO_PIN, SERVO_CLOSE);
```

- **클록**: PLL로 시스템 클록 84 MHz를 만들고, SysTick 1 ms를 시작한다. SysTick은 DHT11 통신의 µs 단위 타이밍 기준으로도 쓰인다.
- **출력 먼저 OFF**: `PWM_init()`은 기본 duty 50 %로 출력을 시작하므로, 그대로 두면 전원을 켠 순간 LED가 켜지고 팬이 돈다. 그래서 초기화 바로 다음 줄에서 LED·팬 duty 0 %, 서보 닫힘 펄스(500 µs)를 써서 요구 사항의 초기 상태(LED OFF, 팬 OFF, 창문 CLOSED)를 맞춘다.
- **주기**: LED·팬은 1 kHz(1 ms), 서보는 50 Hz(20 ms) PWM이다.

```c
	I2C1_init();                            // LCD_init() does not start I2C1
	LCD_init();

	USART2_init();                          // PC        (9600, RX interrupt)
	USART6_init();                          // Bluetooth (9600, RX interrupt)

	DHT11_init(DHT_PIN);                    // PA_6
```

- **LCD**: 제공 라이브러리의 `LCD_init()`은 I2C 주변장치를 켜지 않으므로 `I2C1_init()`(PB_8 SCL, PB_9 SDA, 100 kHz)을 먼저 호출해야 LCD가 동작한다.
- **통신**: USART2(PC)와 USART6(Bluetooth)을 9600 baud로 열고 RX 인터럽트를 켠다. 두 포트 모두 같은 명령을 받는다.
- **DHT11**: 데이터 핀을 PA_6으로 초기화한다. 예제 코드의 기본 핀(PB_12)과 다르므로 반드시 바꿔야 한다.

```c
	JADC_init(LIGHT_PIN);
	JADC_init(MOIST_PIN);
	PinName_t seq[2] = {LIGHT_PIN, MOIST_PIN};
	JADC_sequence(seq, 2);
	JADC_trigger_init(TIM5, 125, ADC_RISE);

	TIM_UI_init(TIM1, 500);                 // control loop, last
```

- **JADC 구성**: 조도(PA_0)와 수분(PA_1)을 ADC1 injected 그룹으로 묶어, 한 번 트리거로 두 채널을 차례로 변환하고 결과를 JDR1, JDR2에 저장한다.
- **트리거**: TIM5 TRGO 125 ms, rising edge로 변환을 시작한다. CPU가 변환을 시작하거나 기다릴 필요가 없다. 제어 루프 1주기(500 ms)마다 새 샘플이 4개 들어온다.
- **TIM1은 마지막**: 제어 루프가 PWM, 센서, 통신을 모두 쓰므로, 다른 장치가 준비된 뒤에 시작해야 초기화되지 않은 장치에 접근하지 않는다.

**(3) JADC 측정과 이동 평균 `ADC_IRQHandler()`**

```c
void ADC_IRQHandler(void){
	if(is_ADC_JEOC()){                                       // JDR1, JDR2 conversion done
		lightRaw = (lightRaw * 7 + JADC_read(1)) / 8;       // light    : running average ~1 s
		moistRaw = (moistRaw * 7 + JADC_read(2)) / 8;       // moisture : running average ~1 s
		clear_ADC_JEOC();
	}
}
```

- **JEOC 인터럽트**: injected 그룹 두 채널의 변환이 모두 끝나면 발생한다. `JADC_read(1)`, `JADC_read(2)`로 JDR1(조도), JDR2(수분)를 읽고 flag를 지운다.
- **이동 평균**: `평균 = (평균 × 7 + 새 값) / 8`로 새 값을 1/8만 반영한다. 배열 없이 변수 하나로 계산되고, 새 값이 약 8회(≈ 1 s)에 걸쳐 반영되므로 센서 잡음이나 손 그림자 같은 순간 변화에 duty와 경보가 흔들리지 않는다.
- **역할 분리**: 이 인터럽트는 평균만 갱신하고, 판단은 하지 않는다. 판단은 TIM1 제어 루프가 이 평균값으로 한다.

**(4) 500 ms 제어 루프 `TIM1_UP_TIM10_IRQHandler()`**

```c
	if(!is_UIF(TIM1)) return;
	tick++;
	blink ^= 1;                                              // 1 s blink period

	light = lightRaw * 100 / 4095;                           // the higher, the darker
	moist = moistRaw * 100 / 4095;
	if(MOIST_INVERT) moist = 100 - moist;                    // the higher, the wetter
```

- **진입 확인**: TIM1 update 이벤트가 아니면 바로 빠져나온다. `tick`은 500 ms마다 1씩 늘어 시간 계산(DHT11 3 s, 메시지 2 s)의 기준이 되고, `blink`는 매 tick 반전되어 경보 점멸(0.5 s ON + 0.5 s OFF = 1 s 주기)에 쓰인다.
- **% 변환**: 12비트 ADC 평균값(0 ~ 4095)을 0 ~ 100 %로 바꿔 임계값과 비교하기 쉽게 한다. 조도 L은 클수록 어둡다.
- **수분 반전**: 이 수분 센서는 마를수록 ADC 값이 커지므로 `100 - 값`으로 뒤집어 "클수록 촉촉함"으로 맞춘다.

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

- **연속 판정**: 정상일 때는 `수분 < DRY_TH(30 %)`, 경보 중일 때는 `수분 > WET_TH(40 %)`를 매 tick 확인한다. 조건이 맞으면 카운터를 1 늘리고, 한 번이라도 깨지면 0으로 되돌린다. 그래서 10 tick(5 s) 연속으로 유지될 때만 상태가 바뀐다.
- **히스테리시스**: 발생(30 %)과 해제(40 %) 기준이 달라, 경계 근처에서 경보가 켜졌다 꺼졌다 하지 않는다.
- **ACK 초기화**: 새 경보가 발생하면 `alarmAck = 0`으로 되돌려, 반복 메시지가 다시 나가게 한다.
- **모든 모드**: 모드와 관계없이 실행되므로 AUTO와 MANUAL 모두에서 경보가 동작한다.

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

- **AUTO 시작 (OR)**: 온도 > 27 °C **또는** 습도 > 53 %이면 환기를 시작한다.
- **AUTO 정지 (AND)**: 온도 < 25 °C **그리고** 습도 < 50 %일 때만 멈춘다. 두 조건 사이 구간에서는 `vent`를 바꾸지 않아 직전 상태가 유지되므로 팬이 자주 켜졌다 꺼지지 않는다.
- **고장 안전 동작**: DHT11이 3회 연속 실패하면 값이 믿을 수 없으므로 AUTO에서 강제로 팬을 돌리고 창문을 연다.
- **MANUAL**: Bluetooth 명령(`manFan`, `manWin`)을 그대로 따른다. 경보(`alarmDry`)는 이 판단에 쓰지 않으므로 경보가 환기에 영향을 주지 않는다.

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

- **5 s 감지 대기**: `A` 명령으로 `autoWait = 10`이 설정되면 10 tick(5 s) 동안 LED를 끄고 기다린다. 대기가 끝나는 순간 현재 조도로 첫 구역을 정한다.
- **히스테리시스 구역 판정**: 구역에 들어가는 값과 나오는 값을 다르게 두었다. DARK는 L > 40 %에서 들어가 L < 35 %에서 나오고, BRIGHT는 L < 15 %에서 들어가 L > 20 %에서 나온다.
- **효과**: 조도가 경계 근처에서 조금 흔들려도 구역이 바뀌지 않으므로 LED가 깜빡이지 않는다.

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

- **목표 duty**: DARK는 100 %, BRIGHT는 0 %, MID는 `(L − 15) / (40 − 15)`로 조도에 비례한다. 측정된 빛이 강할수록(L이 작을수록) duty가 낮아진다. 계산 결과는 0 ~ 1로 제한한다.
- **최소 점등 시간**: LED가 켜져 있던 tick을 `onTicks`로 센다. 목표가 0 %여도 켜진 지 20 tick(10 s)이 안 됐으면 이전 duty를 유지한다.
- **효과**: 손 그림자처럼 짧은 변화로 LED가 바로 꺼졌다 켜지는 것을 막는다.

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

- **LED 우선순위**: 과제의 "처음 해당하는 행" 규칙을 if-else 순서로 옮겼다. 경보 점멸 > AUTO duty > MANUAL duty 순이다. 경보 점멸은 `blink`를 따라 1 s 주기로 100 % / 0 %를 반복한다.
- **PWM 갱신**: LED duty를 쓰고, 팬은 ON이면 duty 80 %, OFF면 0 %로 한다. 서보는 열림 1500 µs, 닫힘 500 µs 펄스를 낸다. 모든 출력을 매 tick 한곳에서 갱신하므로 출력이 서로 어긋나지 않는다.
- **flag 세우기**: 6 tick(3 s)마다 `dhtFlag`, 매 tick `uiFlag`를 세워 main 루프에 일을 넘긴다. 마지막에 UIF를 지운다.

**(5) DHT11 읽기와 오류 처리 `read_dht()`**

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

- **호출 위치**: main 루프에서 3 s마다 호출한다. `DHT11_read()`는 약 25 ms 걸리고 그중 약 5 ms는 인터럽트를 막으므로 인터럽트 안에서 부르면 안 된다.
- **성공**: 온도와 습도를 갱신한다. 고장 판정 상태였다면 `DHT11 recovered`를 보내고, 연속 실패 횟수를 0으로 되돌린다.
- **실패 (CHECKSUM, NO_REPLY, TIMEOUT)**: `temp`, `hum`은 마지막 정상값을 그대로 둔다. 오류 번호와 누적 횟수를 담아 메시지를 보내고, 연속·누적 실패 횟수를 늘린다. 3회 연속이 되는 순간 `DHT11 FAULT`를 한 번 보낸다. 실제 강제 환기는 제어 루프가 `dhtFail`을 보고 수행한다.
- **TOOSOON 제외**: 직전 읽기 후 2 s가 안 돼서 거부된 경우라 센서 고장이 아니므로 실패로 세지 않는다.

**(6) 시리얼 수신 `USART6_IRQHandler()`**

```c
void USART6_IRQHandler(void){
	if(is_USART_RXNE(USART6)){
		char c = USART_read(USART6);
		if(c != '\r' && c != '\n'){ cmd = c; cmdFlag = 1; }    // handled in main
	}
}
```

- **수신**: 1바이트가 들어오면(RXNE) 읽어서 `cmd`에 저장하고 `cmdFlag`만 세운다. 해석과 응답 전송은 main 루프의 `command()`가 한다.
- **CR, LF 무시**: 터미널이 Enter와 함께 보내는 줄바꿈 문자가 명령으로 처리되어 `unknown command`가 나가는 것을 막는다.
- **USART2**: PC 디버그 포트도 같은 코드로 같은 `cmd`, `cmdFlag`를 사용하므로, Bluetooth와 PC 어느 쪽에서도 같은 명령을 보낼 수 있다.

**(7) 명령 해석 `command()`**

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

- **소문자 허용**: 소문자는 32를 빼서 대문자로 바꾼다.
- **모드 전환**: `A`는 `autoWait = 10`과 함께 AUTO로 바꿔 5 s 감지 대기를 시작하고, `M`은 MANUAL로 바꾼다. 모드 전환 메시지는 여기서 응답으로 보낸다.
- **경보 확인**: `K`는 `alarmAck = 1`로 반복 `ADD WATER` 메시지만 멈춘다. `alarmDry`는 그대로 두므로 LED 점멸과 LCD ALARM은 수분이 회복될 때까지 유지된다.
- **상태 출력**: `S`는 모드, 경보, 조도, 수분, 온도, 습도, LED duty, 팬, 창문, DHT11 누적 오류를 한 줄로 보낸다. 임계값을 정할 때 센서 값을 측정하는 데 사용했다.
- **`send()`**: 같은 문자열을 Bluetooth(USART6)와 디버깅용 USART2(`printf`)에 동시에 출력한다.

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

- **AUTO에서 거부**: AUTO에서는 LED, 팬, 창문이 센서로 자동 제어되므로, 구동기 명령을 받으면 `in AUTO : send 'M' first`로 거부한다.
- **LED**: `0`~`9`를 duty 0 ~ 90 %(10 % 단위)로 바꿔 `manDuty`에 저장한다.
- **팬, 창문**: `F`/`G`로 팬 ON/OFF, `O`/`C`로 창문 열기/닫기를 `manFan`, `manWin`에 저장한다. 실제 출력은 다음 제어 루프 tick에서 반영된다.
- **응답**: 모든 명령에 응답 메시지를 보내고, 정의되지 않은 키에는 `unknown command`를 보낸다.

**(8) 상태 변화 메시지 `report()`**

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

- **상태 변화 감지**: `static` 변수 `pAlarm`에 직전 경보 상태를 저장해 두고, 값이 바뀐 순간에만 `ALARM DRY : ADD WATER` 또는 `ALARM CLEARED`를 보낸다. 같은 메시지가 500 ms마다 반복되지 않는다.
- **반복 경보**: 경보 중이고 ACK 전이면 마지막 전송 후 4 tick(2 s)이 지날 때마다 `ADD WATER`를 다시 보낸다. `K`를 받으면 멈춘다.

```c
	int v = fanOn || winOpen;
	if(v != pVent){
		sprintf(buf, "VENT %s (T=%d H=%d)\r\n", v ? "ON" : "OFF", temp, hum);
		send(buf);
		pVent = v;
	}
}
```

- **환기 메시지**: 팬 또는 창문 중 하나라도 켜졌는지를 `pVent`와 비교해, 바뀐 순간에만 `VENT ON` / `VENT OFF`를 보낸다.
- **원인 표시**: 메시지에 그때의 온도와 습도를 함께 넣어, 어떤 값에서 환기가 시작·정지했는지 터미널에서 바로 확인할 수 있다. AUTO와 MANUAL 모두에서 동작한다.

**(9) LCD 표시 `lcd_update()`**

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

- **1행 (상태)**: ALARM > MANUAL > AUTO (detect) > AUTO 순으로 하나를 표시한다. 경보는 사용자가 바로 조치해야 하므로 가장 앞에 둔다.
- **2행 (정보)**: 경보 중에는 `ADD WATER`를 `blink`에 맞춰 1 s 주기로 점멸한다. 환기 중이면 온도·습도와 `VENT`, 그 외에는 온도·습도와 LED duty를 보여 준다. `0xDF`는 LCD의 ° 문자다.
- **잔상 방지**: 두 줄을 항상 16글자 고정 폭(`%-16s`, 공백 채움)으로 덮어써서, 짧은 문자열로 바뀌어도 이전 글자가 남지 않는다.

## V. 결과 및 분석 (Results and Analysis)

### 결과 (Results)

**데모 영상 링크: [데모 영상 링크 추가]**

- **구성**: 한 번의 연속 촬영(무편집)에 Bluetooth 터미널 화면을 시간에 맞춰 붙인 본편 + 주요 장면 클로즈업
- **시연 순서**: 전원 ON → MANUAL 제어 → AUTO 진입 → AUTO 조명 → 건조 경보 → AUTO 환기 → DHT11 고장 → MANUAL 복귀
- **경보 시연**: 수분 센서를 마른 컵과 젖은 컵 사이로 옮김

**(1) 시연 장면** (왼쪽: 실물, 오른쪽: Bluetooth 터미널)

| ![전원 ON](img/result_01_power_on.jpg) | ![MANUAL LED 90 %](img/result_02_manual_led90.jpg) |
| :--: | :--: |
| *Figure 5. 전원 ON : MANUAL, LED 0 %, 터미널 READY* | *Figure 6. MANUAL : LED 90 % 명령, LCD와 터미널 일치* |
| ![AUTO 진입](img/result_03_auto_enter.jpg) | ![건조 경보](img/result_04_alarm_dry.jpg) |
| *Figure 7. AUTO 진입 : MODE AUTO, 5초 감지 대기* | *Figure 8. 건조 경보 : LED 점멸, LCD ALARM, ADD WATER 반복* |
| ![AUTO 환기](img/result_05_auto_vent.jpg) | ![DHT11 고장](img/result_06_dht_fault.jpg) |
| *Figure 9. AUTO 환기 : H = 55 %에서 VENT ON* | *Figure 10. DHT11 고장 : 3회 실패 후 FAULT, 강제 환기* |

**(2) LCD 표시와 센서 조작**

| ![LCD AUTO detect](img/result_07_lcd_auto_detect.jpg) | ![LCD VENT](img/result_08_lcd_vent.jpg) | ![LCD ALARM](img/result_09_lcd_alarm.jpg) |
| :--: | :--: | :--: |
| *Figure 11. LCD : AUTO (detect)* | *Figure 12. LCD : 환기 중 VENT* | *Figure 13. LCD : ALARM* |
| ![LCD AUTO LED 0 %](img/result_10_lcd_auto_led0.jpg) | ![조도 센서 가림](img/result_11_light_cover.jpg) | ![수분 센서 젖은 컵](img/result_12_moist_wet.jpg) |
| *Figure 14. LCD : AUTO, LED 0 %* | *Figure 15. 조도 센서를 덮어 어두운 상태를 만듦* | *Figure 16. 수분 센서를 젖은 컵으로 이동* |

### 분석 (Analysis)

**(1) 차광막 없이도 LED 밝기가 수렴하는 것 처럼 보이는 이유**

- **관찰**: 조도 센서에 차광막을 달지 않았는데도 LED 밝기가 출렁이지 않고 한 값으로 수렴하는 것처럼 보임
- **이동 평균**: 새 조도 값을 1/8만 반영(약 1 s)하므로, LED가 켜진 순간의 급격한 변화가 바로 duty에 반영되지 않음
- **히스테리시스**: DARK·BRIGHT 구역은 진입값과 이탈값이 5 % 차이 나므로, LED 빛이 센서 값을 조금 바꿔도 구역이 바뀌지 않음. 두 구역에서 duty는 100 % 또는 0 %로 고정
- **최소 점등 시간**: LED가 켜지면 10 s 동안 꺼지지 않아 ON/OFF 반복이 막힘
- **한계**: 피드백이 실제로 작용하는 곳은 비례 제어를 하는 MID 구역(L 15 ~ 40 %)뿐인데, 시연은 주로 실험실 조명(L = 14 %, BRIGHT)에서 진행함. 수렴이 차광 없이도 보장된다고 보기는 어려우며, MID 구역에서 duty를 기록해 확인해야 함

**(2) 임계값은 측정한 범위를 기준으로 정해야 함**

- **문제**: 처음 임의로 정한 임계값(조도 어두움 60 % / 밝음 35 %, 습도 상한 70 %)은 실제 센서 값 범위 밖에 있어, 센서를 가려도 최대 밝기가 되지 않고 입김을 불어도 환기가 시작되지 않음
- **해결**: `S` 명령으로 실험 환경의 센서 값을 측정한 뒤 그 범위 안에 다시 배치. 조도 40 % / 15 %, 습도 상한 53 %(평상시 43 %, 입김 55 ~ 56 %)
- **의미**: 임계값은 설치 환경에 따라 달라지므로, 조명이나 센서 위치가 바뀌면 같은 절차로 다시 측정해야 함

**(3) tick 기반 판정의 시간 오차**

- **5 s 판정**: 500 ms tick을 10번 연속 관측해 판정하므로, 조건이 실제로 성립한 시점부터는 4.5 ~ 5.0 s 뒤에 상태가 바뀜. `>=`를 `>`로 바꾸면 5.0 s 이상 보장
- **DHT11 주기**: `TOOSOON`을 피하려 명세의 2 s 대신 3 s마다 읽으므로, 환기 반응이 최대 3 s 늦고 고장 판정까지 약 9 s 걸림
- **의미**: 제어 주기(500 ms)와 센서 주기(125 ms, 3 s)가 응답 시간의 해상도를 정하므로, 요구 시간이 엄격하면 tick을 줄이거나 판정 횟수를 조정해야 함

## VI. 참고 문헌 (Reference)

1. Y.-K. Kim, "Smart-Farm Management System", *Embedded Controller with STM32F4*, ch. 18. https://ykkimhgu.github.io/EC-STM32F4-Book/chapters/ch18-project/06-smart-farm.html (과제 명세, Figure 1, Figure 2)
2. Y.-K. Kim, EC-student repository (EC-STM32F4 library, `TU_DHT11.c`, `TU_I2C_LCD.c`). https://github.com/ykkimhgu/EC-student
3. STMicroelectronics, *RM0383 Reference manual: STM32F411xC/E advanced Arm-based 32-bit MCUs*.
4. STMicroelectronics, *UM1724 User manual: STM32 Nucleo-64 boards (MB1136)*, Rev 17. https://www.st.com/resource/en/user_manual/DM00105823-.pdf
5. Aosong (Guangzhou) Electronics, *DHT11 Temperature and Humidity Sensor datasheet*. https://www.lcsc.com/datasheet/lcsc_datasheet_1811061719_Aosong-Guangzhou-Elec-DHT11_C117051.pdf
6. I2C LCD : Hitachi, *HD44780U (LCD-II) Dot Matrix LCD Controller/Driver datasheet*. https://docs.rs-online.com/3a26/0900766b8001cfdd.pdf / Texas Instruments, *PCF8574 Remote 8-Bit I/O Expander for I2C Bus datasheet* (Rev. K). https://www.ti.com/product/PCF8574
7. ITead Studio, *HC-05 Bluetooth to Serial Port Module datasheet*. https://datasheetspdf.com/pdf/1418730/ITead/HC-05/1
8. *L9110 Motor Control Driver Chip datasheet*. https://elecrow.com/download/Datasheet-l9110.pdf
10. Fritzing 부품 (Nucleo-F411RE, DHT11, I2C LCD, L9110, 팬), Fritzing Forum. https://forum.fritzing.org

### AI 도구 사용 내역

| 도구               | 사용한 범위                                                  | 프롬프트 링크 |
| :----------------- | :----------------------------------------------------------- | :------------ |
| Claude | 코드가 과제 조건을 충족하는지 검토, 실험 체크리스트와 시연 순서 정리, 데모 영상 편집(화면 영상과 촬영 영상의 시간 동기화, 자막) | [링크]        |

## 부록 (Appendix)

### 1. 추가 라이브러리 (Additional Library)

#### DHT11 API: `ecDHT11.h`

- [DHT 예제 코드](https://github.com/ykkimhgu/EC-student/blob/main/tutorial/tutorial-student/TU_DHT11.c)
  - 예제는 `DHT11_PIN`을 `PB_12`로 설정한다. 이 프로젝트는 센서를 **PA_6**에 연결하므로, 실행하기 전에 해당 `#define`을 바꾼다.
- `DHT11_read()`는 약 25 ms 동안 blocking되며, 그중 약 5 ms는 인터럽트가 꺼진 상태로 실행된다.
- 인터럽트 핸들러 안에서 호출하지 말 것.
- `DHT11_ERR_CHECKSUM`과 `DHT11_ERR_NO_REPLY`는 잘못된 측정값으로 처리한다. 마지막 정상값을 유지하고, 오류를 보고하고, 보고서에 쓸 수 있도록 실패 횟수를 센다.

#### I2C API: `ecI2C2.h`

- [I2C LCD 예제 코드](https://github.com/ykkimhgu/EC-student/blob/main/tutorial/tutorial-student/TU_I2C_LCD.c)

### 3. 문제 해결 (Troubleshooting)

**(1) 환기 팬이 돌지 않음**

- **증상**: 팬을 켜는 명령(`F`)이나 AUTO 환기 조건에서 터미널에는 `FAN ON`, `VENT ON`이 정상으로 출력되고 LCD에도 `VENT`가 표시되지만, 팬은 돌지 않음
- **원인**: 팬 드라이버(L9110)의 입력 신호선이 팬 PWM 출력 핀인 **PA_15 (TIM2 CH1)** 가 아닌 다른 핀에 꽂혀 있었음. 코드는 PA_15로 PWM을 내보내고 있었으므로 드라이버에 신호가 전달되지 않음
- **진단**: 메시지와 LCD가 정상이므로 제어 로직이 아니라 배선 문제로 판단. MCU 구성 표와 회로도(Figure 3)를 보며 신호선이 꽂힌 위치를 확인함
- **해결**: 신호선을 PA_15에 다시 꽂은 뒤 `F` / `G` 명령과 AUTO 환기(입김)로 확인한 결과 팬이 정상 동작함
- **교훈**: Morpho 헤더처럼 핀이 촘촘한 곳은 한 칸만 어긋나도 다른 핀이 되므로, 구동기가 반응하지 않으면 코드보다 먼저 핀 위치를 확인함
