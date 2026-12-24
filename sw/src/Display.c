#include "Config.h"
#include "Display.h"
#include "SPI.h"
#include "Joystick.h"
#include "../inc/ST7735_SDC.h"
#include <stdio.h>
#include <string.h>

#define BOX_X   14      // joystick box position and size (pixels)
#define BOX_Y   72
#define BOX_W   100
#define BOX_H   64

extern volatile uint16_t joyRawX, joyRawY;   // Joystick.c

static uint16_t black, white, yellow, cyan, green, red, gray;
static int16_t dotX = -1, dotY = -1;
static uint8_t stage;
static char lastX[24], lastY[24], lastB[24], lastR[24], lastTitle[22];
static char rendered[22], renderedCue[22];

static void Text(int16_t x, int16_t y, const char *str,
                 uint16_t color, uint8_t size){
    while(*str){
        ST7735_DrawChar(x, y, *str++, color, black, size);
        x += 6*size;
    }
}

// Redraw a line only when its text changed.
static void TextIfChanged(char *last, int16_t x, int16_t y,
                          const char *t, uint16_t color, uint8_t size){
    if(!strcmp(last, t))
        return;
    strcpy(last, t);
    Text(x, y, t, color, size);
}

static void DrawBoxFrame(void){
    ST7735_DrawFastHLine(BOX_X, BOX_Y, BOX_W, gray);
    ST7735_DrawFastHLine(BOX_X, BOX_Y + BOX_H - 1, BOX_W, gray);
    ST7735_DrawFastVLine(BOX_X, BOX_Y, BOX_H, gray);
    ST7735_DrawFastVLine(BOX_X + BOX_W - 1, BOX_Y, BOX_H, gray);
    // center cross
    int16_t cx = BOX_X + BOX_W/2, cy = BOX_Y + BOX_H/2;
    ST7735_DrawFastHLine(cx - 4, cy, 9, gray);
    ST7735_DrawFastVLine(cx, cy - 4, 9, gray);
}

static float Clamp1(float v){
    return v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v);
}

void Display_Init(void){
    ST7735_InitR(INITR_REDTAB);

    black  = ST7735_Color565(0, 0, 0);
    white  = ST7735_Color565(255, 255, 255);
    yellow = ST7735_Color565(255, 255, 0);
    cyan   = ST7735_Color565(0, 255, 255);
    green  = ST7735_Color565(0, 255, 0);
    red    = ST7735_Color565(255, 0, 0);
    gray   = ST7735_Color565(100, 100, 100);

    ST7735_FillScreen(black);
    Text(2, 2, "CONDIMENT PLOTTER", white, 1);
    DrawBoxFrame();
}

void Display_SetState(DisplayState state){
    if(!SPI1_Healthy())
        return;

    const char *text;
    const char *title = "CONDIMENT PLOTTER";
    const char *cue = "";
    uint16_t color = green;
    switch(state){
    case DISPLAY_NEUTRAL:  text = "CENTER JOYSTICK"; color = yellow; break;
    case DISPLAY_READY:    text = "READY"; break;
    case DISPLAY_JOG:      text = "JOYSTICK X/Y"; break;
    case DISPLAY_PATTERN:  text = "DRAWING ZIGZAG"; color = yellow; break;
    case DISPLAY_PRIMING:  text = "PRIMING"; color = yellow; break;
    case DISPLAY_COMPLETE: text = "PATTERN COMPLETE"; break;
    case DISPLAY_CAL_WAITING: text = "EDGE CALIBRATION"; cue = "RIGHT TO START"; break;
    case DISPLAY_CAL_LEFT:   text = "1/6 LEFT EDGE (X)"; break;
    case DISPLAY_CAL_RIGHT:  text = "2/6 RIGHT EDGE (X)"; break;
    case DISPLAY_CAL_BOTTOM: text = "3/6 BOTTOM EDGE (Y)"; break;
    case DISPLAY_CAL_TOP:    text = "4/6 TOP EDGE (Y)"; break;
    case DISPLAY_CAL_SYR_BOTTOM: text = "5/6 SYRINGE BOTTOM"; color = yellow; break;
    case DISPLAY_CAL_SYR_TOP:    text = "6/6 SYRINGE TOP"; color = yellow; break;
    case DISPLAY_CAL_SAVED:  text = "ALL 6 SAVED"; cue = "LEFT SKIP RIGHT TRACE"; break;
    case DISPLAY_CAL_INVALID_SPAN: text = "MIN 4 STEPS PER AXIS"; cue = "RIGHT RECALIBRATE"; color = red; break;
    case DISPLAY_CAL_TRACING: text = "TRACING OUTLINE"; cue = "CENTER TO STOP"; color = yellow; break;
    case DISPLAY_DESIGN_CENTERING: text = "MOVING TO CENTER"; cue = "CENTER TO STOP"; color = yellow; break;
    case DISPLAY_DESIGN_STRAIGHT: text = "DESIGN STRAIGHT"; break;
    case DISPLAY_DESIGN_ZIGZAG: text = "DESIGN ZIGZAG"; break;
    case DISPLAY_DESIGN_WAVE: text = "DESIGN WAVE"; break;
    case DISPLAY_DESIGN_RUNNING: text = "DRY RUN"; cue = "CENTER TO STOP"; color = yellow; break;
    case DISPLAY_DESIGN_DISPENSING: text = "DISPENSING"; cue = "CENTER TO STOP"; color = yellow; break;
    case DISPLAY_CAL_MENU: text = "LEFT BACK  CENTER Z"; title = "CALIBRATION MENU";
                           cue = "RIGHT RECALIBRATE XY"; break;
    case DISPLAY_Z_JOG: text = "STICK MOVES PLUNGER"; cue = "RIGHT DONE"; break;
    case DISPLAY_RELOADING: text = "RELOADING"; cue = "CENTER TO STOP"; color = yellow; break;
    default:               text = "STOPPED"; color = red; break;
    }
    char line[22];
    snprintf(line, sizeof(line), "%-21s", text);
    TextIfChanged(rendered, 2, 14, line, color, 1);
    if(state >= DISPLAY_CAL_LEFT && state <= DISPLAY_CAL_SYR_TOP)
        cue = "STICK MID RIGHT SAVE";
    if(state >= DISPLAY_DESIGN_STRAIGHT && state <= DISPLAY_DESIGN_WAVE){
        title = "CENTER CALIBRATION";
        cue = "STICK PICK L RELOAD";
    }
    snprintf(line, sizeof(line), "%-21s", cue);
    TextIfChanged(renderedCue, 0, 22, line, white, 1);
    // Syringe screens show the plunger position in the title line instead.
    if(state != DISPLAY_Z_JOG && state != DISPLAY_CAL_SYR_BOTTOM &&
       state != DISPLAY_CAL_SYR_TOP){
        snprintf(line, sizeof(line), "%-21s", title);
        TextIfChanged(lastTitle, 2, 2, line, white, 1);
    }
}

void Display_ShowZ(int32_t steps){
    if(!SPI1_Healthy())
        return;
    char line[22];
    snprintf(line, sizeof(line), "SYRINGE %-12ld", (long)steps);
    TextIfChanged(lastTitle, 2, 2, line, cyan, 1);
}

static char markTop[22], markBottom[22];

void Display_ShowSyringeMarks(int32_t top, bool topSet, int32_t bottom, bool bottomSet){
    if(!SPI1_Healthy())
        return;
    char line[22];
    if(topSet) snprintf(line, sizeof(line), "TOP (FULL)  %-9ld", (long)top);
    else       snprintf(line, sizeof(line), "%-21s", "TOP (FULL)  NOT SET");
    TextIfChanged(markTop, 2, 100, line, topSet ? green : yellow, 1);
    if(bottomSet) snprintf(line, sizeof(line), "BOTTOM      %-9ld", (long)bottom);
    else          snprintf(line, sizeof(line), "%-21s", "BOTTOM      NOT SET");
    TextIfChanged(markBottom, 2, 114, line, bottomSet ? green : yellow, 1);
}

void Display_ResetDiagnostics(void){
    if(!SPI1_Healthy())
        return;
    ST7735_FillRect(0, 30, LCD_WIDTH, LCD_HEIGHT - 30, black);
    DrawBoxFrame();
    lastX[0] = lastY[0] = lastB[0] = lastR[0] = '\0';
    dotX = dotY = -1;
    stage = 0;
}

// Full redraw after another screen (the art) used the LCD.
void Display_Repaint(void){
    if(!SPI1_Healthy())
        return;
    ST7735_FillScreen(black);
    rendered[0] = renderedCue[0] = lastTitle[0] = '\0';
    markTop[0] = markBottom[0] = '\0';
    Display_ResetDiagnostics();
}

void Display_ShowEdges(const volatile int32_t edges[4]){
    if(!SPI1_Healthy())
        return;

    static const char *const labels[] = {"LEFT", "RIGHT", "BOTTOM", "TOP"};
    ST7735_FillRect(0, 30, LCD_WIDTH, LCD_HEIGHT - 30, black);
    Text(2, 32, "POSITIONS IN STEPS", white, 1);
    for(uint8_t i = 0; i < 4; i++){
        char line[22];
        snprintf(line, sizeof(line), "%-7s %ld", labels[i], (long)edges[i]);
        Text(2, 48 + 12*i, line, i < 2 ? cyan : yellow, 1);
    }
}

void Display_Update(uint8_t buttons, float x, float y, bool ok){
    if(!SPI1_Healthy())
        return;

    char t[24];

    switch(stage){
    case 0:
        if(ok) snprintf(t, sizeof(t), "X %4u", joyRawX);
        else   snprintf(t, sizeof(t), "X  ERR");
        TextIfChanged(lastX, 2, 30, t, ok ? cyan : red, 2);
        break;

    case 1:
        if(ok) snprintf(t, sizeof(t), "Y %4u", joyRawY);
        else   snprintf(t, sizeof(t), "Y  ERR");
        TextIfChanged(lastY, 2, 50, t, ok ? yellow : red, 2);
        break;

    case 2: {
        int16_t nx = -1, ny = -1;
        if(ok){
            nx = BOX_X + 2 + (int16_t)((Clamp1(x) + 1.0f) * 0.5f * (BOX_W - 8));
            ny = BOX_Y + 2 + (int16_t)((1.0f - Clamp1(y)) * 0.5f * (BOX_H - 8));
        }
        if(nx == dotX && ny == dotY)
            break;
        if(dotX >= 0)
            ST7735_FillRect(dotX, dotY, 4, 4, black);
        DrawBoxFrame();
        dotX = nx;
        dotY = ny;
        if(dotX >= 0)
            ST7735_FillRect(dotX, dotY, 4, 4, green);
        break;
    }
    case 3: {
        int32_t cx, cy;
        Joystick_GetCenter(&cx, &cy);
        snprintf(t, sizeof(t), "rest X%4ld Y%4ld", (long)cx, (long)cy);
        TextIfChanged(lastR, 2, 138, t, gray, 1);
        break;
    }

    default:
        snprintf(t, sizeof(t), "L%d  C%d  R%d",
                 !!(buttons & DISPLAY_BTN_LEFT), !!(buttons & DISPLAY_BTN_CENTER),
                 !!(buttons & DISPLAY_BTN_RIGHT));
        TextIfChanged(lastB, 2, 148, t, white, 1);
        break;
    }

    stage = stage >= 4 ? 0 : stage + 1;
}
