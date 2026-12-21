/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Juyoung Lee
Created          : 05-03-2021
Modified         : 12-09-2026
Language/ver     : C++ in VS Code

Description      : Stepper Motor Library (multi-motor version).
                   Each motor is a Stepper_t object, so 2+ motors can run.
/----------------------------------------------------------------*/

#ifndef __EC_STEPPER2_H
#define __EC_STEPPER2_H

#include "ecPinNames.h"     // PinName_t
#include "ecGPIO2.h"        // GPIO_init, GPIO_write
#include "ecSysTick2.h"     // delay_ms
// NOTE: do NOT include "ecSTM32F4v2.h" here (circular include)

#ifdef __cplusplus
 extern "C" {
#endif /* __cplusplus */

// Stepper Mode
#define STEPPER_MODE_HALF 0
#define STEPPER_MODE_FULL 1
// Stepper Direction
#define STEPPER_DIR_CW    0
#define STEPPER_DIR_CCW   1
#define STEPPER_DIR_HOLD  2     // this motor does not move (stepper_step2 only)

// Stepper Motor Spec
// 28BYJ-48 : 64 steps/rev x 1/32 gear = 2048
#define STEP_PER_REV  (64*32)

// State number
typedef enum {
	S0, S1, S2, S3, S4, S5, S6, S7
} StateNum;

// FSM state
typedef struct {
  uint32_t next[2];
  uint8_t  out[4];
} StateStepper_t;

// One stepper motor (one object per motor)
typedef struct {
	PinName_t              pin[4];      // A, B, A', B'
	const StateStepper_t  *fsm;         // fsm_Full or fsm_Half
	uint32_t               mode;        // HALF / FULL
	uint32_t               state;       // current FSM state
	uint32_t               step_delay;  // [ms] per step
} Stepper_t;

// Initialization of Stepper Motor
void stepper_init(Stepper_t *m, uint32_t mode, PinName_t *pinStepper);

// Converts Motor [rpm] to step delay in [msec]
void stepper_speed(Stepper_t *m, uint32_t speedRPM);

// Run ONE motor for given steps and direction (blocking)
void stepper_step(Stepper_t *m, uint32_t steps, uint32_t direction);

// Run TWO motors at the same time (blocking). dir = CW / CCW / HOLD
// Speed = step_delay of motor a
void stepper_step2(Stepper_t *a, Stepper_t *b, uint32_t steps, uint32_t dirA, uint32_t dirB);

// Move ONE step only (non-blocking, call it from your own loop or timer ISR)
void stepper_one_step(Stepper_t *m, uint32_t direction);

// Stepper Motor Output for given state
void stepper_out(Stepper_t *m, uint32_t state);

// Stop Stepper Motor (all coils off)
void stepper_stop(Stepper_t *m);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif // __EC_STEPPER2_H