/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Juyoung Lee
Created          : 05-03-2021
Modified         : 12-09-2026
Language/ver     : C++ in VS Code

Description      : Stepper Motor Library (multi-motor version).
/----------------------------------------------------------------*/

#include "ecStepper2.h"

// Output: A B A' B'      next = {CW, CCW}
static const StateStepper_t fsm_Full[4] = {
	{{S3,S1},{1,1,0,0}},
	{{S0,S2},{0,1,1,0}},
	{{S1,S3},{0,0,1,1}},
	{{S2,S0},{1,0,0,1}},
};

static const StateStepper_t fsm_Half[8] = {
	{{S7,S1},{1,0,0,0}},
	{{S0,S2},{1,1,0,0}},
	{{S1,S3},{0,1,0,0}},
	{{S2,S4},{0,1,1,0}},
	{{S3,S5},{0,0,1,0}},
	{{S4,S6},{0,0,1,1}},
	{{S5,S7},{0,0,0,1}},
	{{S6,S0},{1,0,0,1}},
};


// Initialization of Stepper Motor
void stepper_init(Stepper_t *m, uint32_t mode, PinName_t *pinStepper){
	m->mode       = mode;
	m->fsm        = (mode == STEPPER_MODE_HALF) ? fsm_Half : fsm_Full;
	m->state      = 0;
	m->step_delay = 100;

	// GPIO Digital Out : A, B, A', B'
	for (int i = 0; i < 4; i++){
		m->pin[i] = pinStepper[i];
		GPIO_init  (m->pin[i], OUTPUT);
		GPIO_pupd  (m->pin[i], NO_PUPD);
		GPIO_otype (m->pin[i], PUSH_PULL);
		GPIO_ospeed(m->pin[i], SPEED_FAST);
	}
	stepper_stop(m);
}


// Converts Motor [rpm] to step delay in [msec]
void stepper_speed(Stepper_t *m, uint32_t speedRPM){
	m->step_delay = 60*1000 / (STEP_PER_REV * speedRPM);
	if (m->mode == STEPPER_MODE_HALF) m->step_delay /= 2;
	if (m->step_delay == 0) m->step_delay = 1;
}


// Move ONE step only
void stepper_one_step(Stepper_t *m, uint32_t direction){
	if (m->fsm == 0 || direction > STEPPER_DIR_CCW) return;   // not initialized or HOLD
	m->state = m->fsm[m->state].next[direction];
	stepper_out(m, m->state);
}


// Run ONE motor (blocking)
void stepper_step(Stepper_t *m, uint32_t steps, uint32_t direction){
	if (m->mode == STEPPER_MODE_HALF) steps *= 2;

	for (uint32_t i = 0; i < steps; i++){
		stepper_one_step(m, direction);
		delay_ms(m->step_delay);
	}
}


// Run TWO motors at the same time (blocking)
void stepper_step2(Stepper_t *a, Stepper_t *b, uint32_t steps, uint32_t dirA, uint32_t dirB){
	if (a->mode == STEPPER_MODE_HALF) steps *= 2;

	for (uint32_t i = 0; i < steps; i++){
		stepper_one_step(a, dirA);      // HOLD -> skipped
		stepper_one_step(b, dirB);
		delay_ms(a->step_delay);
	}
}


// Stepper Motor Output for given state
void stepper_out(Stepper_t *m, uint32_t state){
	for (int i = 0; i < 4; i++)
		GPIO_write(m->pin[i], m->fsm[state].out[i]);
}


// Stop Stepper Motor : all coils off
void stepper_stop(Stepper_t *m){
	for (int i = 0; i < 4; i++)
		GPIO_write(m->pin[i], 0);
}