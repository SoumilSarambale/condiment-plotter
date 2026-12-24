#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    DISPLAY_NEUTRAL,
    DISPLAY_READY,
    DISPLAY_JOG,
    DISPLAY_PATTERN,
    DISPLAY_PRIMING,
    DISPLAY_COMPLETE,
    DISPLAY_CAL_WAITING,
    DISPLAY_CAL_LEFT,
    DISPLAY_CAL_RIGHT,
    DISPLAY_CAL_BOTTOM,
    DISPLAY_CAL_TOP,
    DISPLAY_CAL_SYR_BOTTOM,
    DISPLAY_CAL_SYR_TOP,
    DISPLAY_CAL_SAVED,
    DISPLAY_CAL_INVALID_SPAN,
    DISPLAY_CAL_TRACING,
    DISPLAY_DESIGN_CENTERING,
    DISPLAY_DESIGN_STRAIGHT,
    DISPLAY_DESIGN_ZIGZAG,
    DISPLAY_DESIGN_WAVE,
    DISPLAY_DESIGN_RUNNING,
    DISPLAY_DESIGN_DISPENSING,
    DISPLAY_CAL_MENU,
    DISPLAY_Z_JOG,
    DISPLAY_RELOADING,
    DISPLAY_STOPPED
} DisplayState;

enum {
    DISPLAY_BTN_LEFT = 1u << 0,
    DISPLAY_BTN_CENTER = 1u << 1,
    DISPLAY_BTN_RIGHT = 1u << 2
};

void Display_Init(void);
void Display_SetState(DisplayState state);
void Display_Update(uint8_t buttons, float x, float y, bool ok);
void Display_ShowEdges(const volatile int32_t edges[4]);
void Display_ResetDiagnostics(void);
void Display_ShowZ(int32_t steps);
void Display_ShowSyringeMarks(int32_t top, bool topSet, int32_t bottom, bool bottomSet);
void Display_Repaint(void);

#endif
