#ifndef JOYSTICK_H
#define JOYSTICK_H

#include <stdint.h>
#include <stdbool.h>

void Joystick_Init(void);
bool Joystick_Read(float *x, float *y);

// Measure the rest position. Call at power-up with the stick untouched.
bool Joystick_Calibrate(void);
void Joystick_GetCenter(int32_t *x, int32_t *y);

#endif