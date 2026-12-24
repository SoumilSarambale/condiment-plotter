#ifndef PLOTTER_MOTION_H
#define PLOTTER_MOTION_H
#include <stdbool.h>
#include <stdint.h>

// Full-step settings. No driver wiring or coordinate scale changes.
#define MOTION_TICK_HZ 10000u
#define MOTION_MAX_RATE 100u             // dominant-axis steps / second
#define MOTION_ACCEL 500u                // steps / second squared
#define MOTION_JUNCTION_DELTA 10u        // allowed axis velocity change at a corner
#define MOTION_JOG_LEASE_MS 100u         // stale foreground commands ramp to zero
#define MOTION_PATH_CAPACITY 64u
#define MOTION_MAX_SEGMENT_STEPS 1000000u

// Axis masks are logical X=1, Y=2, syringe=4; board GPIO stays in main.c.
typedef struct { int32_t x, y, s; uint32_t tag; } MotionCommand;
typedef enum { MOTION_IDLE, MOTION_JOG, MOTION_PATH, MOTION_HALTED } MotionMode;
extern volatile MotionMode motionMode;
extern volatile int32_t motionJogVelocityXQ8, motionJogVelocityYQ8;
extern volatile uint32_t motionPathTag;
extern volatile bool motionLeaseExpired;

void Motion_Init(void);
// Foreground command publication must run in a short interrupt critical section.
void Motion_SetJog(int32_t x, int32_t y); // -1 / 0 / +1, constant top speed
void Motion_SetJogXYS(int32_t x, int32_t y, int32_t s); // same, plus syringe
// Syringe follows X/Y jog speed at this ratio (Q8, 0 = off). Free draw only.
void Motion_SetJogFeed(uint32_t sPerStepQ8);
// Steps done / total in the current path segment (for the LCD).
void Motion_Progress(uint32_t *done, uint32_t *steps);
void Motion_CancelJog(void);             // immediate stop for invalid ADC input
void Motion_Halt(void);                  // latched stop, reset required
bool Motion_IsIdle(void);
// Prepare while idle with interrupts enabled; publishes nothing until Start.
bool Motion_PreparePath(const MotionCommand *commands, uint32_t count);
bool Motion_StartPrepared(void);
// Called at 10 kHz. Caller clears old STEP pulses before calling, then applies
// Directions BEFORE setting returned STEP bits. Each STEP high lasts one tick.
uint8_t Motion_Tick(void);
uint8_t Motion_Directions(void);
#endif
