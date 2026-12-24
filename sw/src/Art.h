#ifndef ART_H
#define ART_H

// Hot dog LCD art for the condiment plotter (ST7735, 128 x 160).
// Drawing only: it never touches the motor pins. main.c keeps all of the
// motor, calibration, and dispensing logic and calls these for the screen.
//
// ART_ENABLE 0 brings back the plain text screens everywhere.

#include <stdint.h>
#include <stdbool.h>

#define ART_ENABLE 1

// Same order as Design in main.c
enum {
    ART_STRAIGHT,
    ART_ZIGZAG,
    ART_WAVE,
    ART_CROSSHAIR,
    ART_SWIRL,
    ART_FREE,
    ART_DESIGN_COUNT
};

// Button bits returned by the read callback
#define ART_BTN_LEFT   (1u << 0)   // PB15
#define ART_BTN_CENTER (1u << 1)   // PB17
#define ART_BTN_RIGHT  (1u << 2)   // PB12

void Art_Init(uint8_t (*buttons)(void), uint32_t (*millis)(void));

// Title animation. Blocks until any button is pressed and released.
void Art_Splash(void);

// Design menu. Call every loop pass while the design menu is active.
// level = syringe sauce 0..100 %, or -1 if unknown (top/bottom not marked).
void Art_DesignMenu(uint8_t design, int8_t level);

// Short message box over the menu (blocks about 1.3 s).
void Art_Toast(const char *msg);

// Free draw, after Art_RunBegin(ART_FREE, ...). Call every loop pass.
// along = 0..1000 along the hot dog, across = -1000..1000 across it.
void Art_FreeTick(int16_t along, int16_t across, bool squirt, int8_t level);

// True if the art owned the screen; the caller then repaints its own screen.
bool Art_Release(void);

// Run screen + 3-2-1-GO. Returns false if CENTER was pressed (stop).
bool Art_RunBegin(uint8_t design, bool dispensing);

// Live drawing during motion. phase 0 = moving to the start,
// 1..segments = drawing segment, segments+1 = returning to center.
// step/total = progress inside the current move.
void Art_RunTick(uint32_t phase, uint32_t segments, uint32_t step, uint32_t total);

// Finale. Blocks until any button is pressed and released.
void Art_RunEnd(void);

// Reload screen: a syringe fills up while the plunger is pulled back.
// Progress comes through Art_RunTick (step/total) during the move.
void Art_ReloadBegin(void);
void Art_ReloadEnd(void);            // "LOCKED & LOADED", then back to menu

// STOPPED screen (motion stopped until reset). Draws once.
void Art_Stopped(void);

#endif
