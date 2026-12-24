#include <ti/devices/msp/msp.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <limits.h>
#include "../inc/Clock.h"
#include "Display.h"
#include "Joystick.h"
#include "Motion.h"
#include "Art.h"

// Driver 2 - X (left/right)
#define X_STEP (1 << 6)
#define X_DIR  (1 << 7)

// Driver 1 - Y (front/back)
#define Y_STEP (1 << 16)
#define Y_DIR  (1 << 0)

// Driver 3 - Syringe
#define S_STEP (1 << 13)
#define S_DIR  (1 << 20)

// Left, center, and right buttons
#define BTN_LEFT (1 << 15)
#define BTN_CENTER (1 << 17)
#define BTN_RIGHT  (1 << 12)

#define STEP_MASK (X_STEP | Y_STEP | S_STEP)
#define DIR_MASK  (X_DIR | Y_DIR | S_DIR)
#define BTN_MASK  (BTN_LEFT | BTN_CENTER | BTN_RIGHT)

// Set an axis to -1 if its physical direction is reversed.
#define X_SIGN 1
#define Y_SIGN 1
#define S_SIGN 1

// Set to 0 to restore the fixed-pattern and syringe-prime buttons.
#define JOYSTICK_ONLY 1
// Enable edge calibration and the design menu.
#define EDGE_CALIBRATION 1
#define MIN_EDGE_SPAN_STEPS 4
#define DESIGN_MARGIN_PERCENT 10

// Syringe steps per design. Set to zero for a dry run.
#ifndef DESIGN_DISPENSE_STEPS
#define DESIGN_DISPENSE_STEPS 200
#endif
_Static_assert(DESIGN_DISPENSE_STEPS >= 0 && DESIGN_DISPENSE_STEPS <= INT32_MAX,
               "Invalid syringe step count");

// Extra sauce for the longer, curvy designs (zigzag, wave, crosshair, swirl)
// in percent of DESIGN_DISPENSE_STEPS. Straight stays at 100. Their paths are
// longer than straight, so the same steps spread thinner and break into blobs.
// Raise in small steps (115 -> 125 -> 135) until the line is continuous.
#define CURVY_FLOW_PERCENT 115
// Swirl's loops are the longest path, so it gets its own, slightly higher value.
#define SWIRL_FLOW_PERCENT 125

// Motor speed, timer frequency and acceleration are in Motion.h.

// Pattern calibration
#define X_SEGMENT_STEPS 10
#define Y_HALF_STEPS 5
#define S_SEGMENT_STEPS 10
#define PRIME_STEPS 5

// 1 = no dispensing, 0 = dispensing
#define DRY_RUN 0

volatile int32_t debugX = 0;
volatile int32_t debugY = 0;
volatile int32_t debugS = 0;

volatile uint32_t debugStage = 0;
volatile uint32_t debugSegment = 0;

volatile bool debugBusy = false;
volatile bool debugStopped = false;
volatile bool debugComplete = false;

static bool primed = false;

typedef enum {
    CAL_WAITING,
    CAL_LEFT,
    CAL_RIGHT,
    CAL_BOTTOM,
    CAL_TOP,
    CAL_SYR_BOTTOM,       // syringe plunger pushed all the way down (empty)
    CAL_SYR_TOP,          // syringe plunger pulled all the way up (full)
    CAL_SAVED,
    CAL_INVALID_SPAN,
    CAL_DESIGNS,
    CAL_MENU,
    CAL_Z_JOG,
    CAL_FREE_DRAW
} CalibrationStage;

static const DisplayState calibrationPrompts[] = {
    DISPLAY_CAL_WAITING, DISPLAY_CAL_LEFT, DISPLAY_CAL_RIGHT,
    DISPLAY_CAL_BOTTOM, DISPLAY_CAL_TOP,
    DISPLAY_CAL_SYR_BOTTOM, DISPLAY_CAL_SYR_TOP, DISPLAY_CAL_SAVED,
    DISPLAY_CAL_INVALID_SPAN
};

volatile int32_t calibrationEdges[4];

// Syringe plunger marks (debugS positions), steps 5 and 6 of calibration.
// Top = plunger pulled all the way up (full). Bottom = pushed down (empty).
volatile int32_t syringeTop, syringeBottom;
volatile bool syringeTopSet, syringeBottomSet;

typedef enum {
    DESIGN_STRAIGHT,
    DESIGN_ZIGZAG,
    DESIGN_WAVE,
    DESIGN_CROSSHAIR,
    DESIGN_SWIRL,
    DESIGN_FREE,          // steered with the joystick, not a planned path
    DESIGN_COUNT
} Design;

static const DisplayState designPrompts[DESIGN_COUNT] = {
    DISPLAY_DESIGN_STRAIGHT, DISPLAY_DESIGN_ZIGZAG, DISPLAY_DESIGN_WAVE
};

typedef struct {
    int32_t xMin, xMax, yMin, yMax;
    int32_t xCenter, yCenter;
    int32_t startY, endY;
    int32_t amplitude;
} DesignArea;

typedef struct {
    int32_t x, y;
} DesignPoint;

static void GPIO_Init(void){

    GPIOB->GPRCM.RSTCTL = 0xB1000003;
    GPIOB->GPRCM.PWREN = 0x26000001;

    Clock_Delay(24);

    GPIOB->DOUTCLR31_0 = STEP_MASK | DIR_MASK;

    // Driver 1 (Y): PB16 STEP, PB0 DIR
    IOMUX->SECCFG.PINCM[IOMUX_PINCM33] = 0x81;
    IOMUX->SECCFG.PINCM[IOMUX_PINCM12] = 0x81;

    // Driver 2 (X): PB6 STEP, PB7 DIR
    IOMUX->SECCFG.PINCM[IOMUX_PINCM23] = 0x81;
    IOMUX->SECCFG.PINCM[IOMUX_PINCM24] = 0x81;

    // Driver 3: PB13 STEP, PB20 DIR
    IOMUX->SECCFG.PINCM[IOMUX_PINCM30] = 0x81;
    IOMUX->SECCFG.PINCM[IOMUX_PINCM48] = 0x81;

    GPIOB->DOESET31_0 = STEP_MASK | DIR_MASK;

    // PB15, PB17, PB12 active-high switches with external pull-downs
    IOMUX->SECCFG.PINCM[IOMUX_PINCM32] = 0x40081;
    IOMUX->SECCFG.PINCM[IOMUX_PINCM43] = 0x40081;
    IOMUX->SECCFG.PINCM[IOMUX_PINCM29] = 0x40081;

    GPIOB->DOECLR31_0 = BTN_MASK;
}

static bool Pressed(uint32_t button){
    return (GPIOB->DIN31_0 & button) != 0;
}

// Center stops automatic motion only; otherwise it is a menu button.
static bool StopRequested(void){

    if(EDGE_CALIBRATION ? (debugBusy && Pressed(BTN_CENTER)) : Pressed(BTN_RIGHT))
        debugStopped = true;
    if(debugStopped) Motion_Halt();

    return debugStopped;
}

// Command publication is a short critical section; ADC/LCD and path planning
// run with interrupts enabled so they cannot pause STEP generation.
static void SetJog(int32_t x, int32_t y, int32_t s){
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    Motion_SetJogXYS(x, y, s);
    __set_PRIMASK(mask);
}

static void CancelJog(void){
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    Motion_CancelJog();
    __set_PRIMASK(mask);
}

static bool StopJogAndWait(void){
    SetJog(0, 0, 0);
    while(!Motion_IsIdle()){
        if(StopRequested()) return false;
        __WFI();
    }
    return !StopRequested();
}

static bool Delay(uint32_t ms){
    for(uint32_t i = 0; i < ms; ++i){
        if(StopRequested()) return false;
        Clock_Delay1ms(1);
    }
    return !StopRequested();
}

static uint32_t Abs(int32_t value){
    return value < 0 ? (uint32_t)(-(int64_t)value) : (uint32_t)value;
}

static MotionCommand queuedPath[MOTION_PATH_CAPACITY];
static uint32_t queuedCount;
static int32_t queuedX, queuedY, queuedS;

#if ART_ENABLE
// LCD animation while a path plays. Motion runs in the timer interrupt, so
// drawing here never delays a step.
static bool artRunning = false;
static uint32_t artSegments = 1;
#endif

static bool BeginPath(void){
    if(!StopJogAndWait()) return false;
    queuedCount = 0;
    queuedX = debugX; queuedY = debugY; queuedS = debugS;
    return true;
}

static bool AppendMove(int32_t x, int32_t y, int32_t s, uint32_t tag){
    if(x == 0 && y == 0 && s == 0) return true;
    int64_t nextX = (int64_t)queuedX + x;
    int64_t nextY = (int64_t)queuedY + y;
    int64_t nextS = (int64_t)queuedS + s;
    if(queuedCount == MOTION_PATH_CAPACITY ||
       Abs(x) > MOTION_MAX_SEGMENT_STEPS || Abs(y) > MOTION_MAX_SEGMENT_STEPS || Abs(s) > MOTION_MAX_SEGMENT_STEPS ||
       nextX < INT32_MIN || nextX > INT32_MAX || nextY < INT32_MIN || nextY > INT32_MAX ||
       nextS < INT32_MIN || nextS > INT32_MAX) return false;
    queuedPath[queuedCount++] = (MotionCommand){x, y, s, tag};
    queuedX = (int32_t)nextX; queuedY = (int32_t)nextY; queuedS = (int32_t)nextS;
    return true;
}

static bool PlayPath(void){
    if(queuedCount == 0) return !StopRequested();
    if(!Motion_PreparePath(queuedPath, queuedCount) || StopRequested()) return false;
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    bool started = Motion_StartPrepared();
    __set_PRIMASK(mask);
    if(!started) return false;
    while(!Motion_IsIdle()){
        if(StopRequested()) return false;
#if ART_ENABLE
        if(artRunning){
            uint32_t done, steps;
            Motion_Progress(&done, &steps);
            Art_RunTick(motionPathTag, artSegments, done, steps);
            continue;
        }
#endif
        __WFI();
    }
    return !StopRequested();
}

static bool Move(int32_t x, int32_t y, int32_t s){
    return BeginPath() && AppendMove(x, y, s, 0) && PlayPath();
}

static bool ReadEdgeSpans(int32_t *xSpan, int32_t *ySpan){
    int64_t x = (int64_t)calibrationEdges[CAL_RIGHT - CAL_LEFT] -
                calibrationEdges[CAL_LEFT - CAL_LEFT];
    int64_t y = (int64_t)calibrationEdges[CAL_TOP - CAL_LEFT] -
                calibrationEdges[CAL_BOTTOM - CAL_LEFT];
    if(x < -INT32_MAX || x > INT32_MAX ||
       y < -INT32_MAX || y > INT32_MAX ||
       (x > -MIN_EDGE_SPAN_STEPS && x < MIN_EDGE_SPAN_STEPS) ||
       (y > -MIN_EDGE_SPAN_STEPS && y < MIN_EDGE_SPAN_STEPS))
        return false;

    *xSpan = (int32_t)x;
    *ySpan = (int32_t)y;
    return true;
}

static bool TraceOutline(int32_t xSpan, int32_t ySpan){
    // All four sides are planned together; corners slow down without an
    // artificial 10 ms pause or a complete restart at each segment.
    return BeginPath() && AppendMove(-xSpan, 0, 0, 1) &&
           AppendMove(0, -ySpan, 0, 2) && AppendMove(xSpan, 0, 0, 3) &&
           AppendMove(0, ySpan, 0, 4) && PlayPath();
}

static DesignArea MakeDesignArea(int32_t xSpan, int32_t ySpan){
    int32_t left = calibrationEdges[CAL_LEFT - CAL_LEFT];
    int32_t right = calibrationEdges[CAL_RIGHT - CAL_LEFT];
    int32_t bottom = calibrationEdges[CAL_BOTTOM - CAL_LEFT];
    int32_t top = calibrationEdges[CAL_TOP - CAL_LEFT];
    int32_t width = (int32_t)Abs(xSpan);
    int32_t length = (int32_t)Abs(ySpan);
    int32_t xMargin = (int32_t)(((int64_t)width * DESIGN_MARGIN_PERCENT + 50) / 100);
    int32_t yMargin = (int32_t)(((int64_t)length * DESIGN_MARGIN_PERCENT + 50) / 100);
    if(xMargin == 0) xMargin = 1;
    if(yMargin == 0) yMargin = 1;
    if(ySpan < 0) yMargin = -yMargin;

    DesignArea area = {
        .xMin = left < right ? left : right,
        .xMax = left < right ? right : left,
        .yMin = bottom < top ? bottom : top,
        .yMax = bottom < top ? top : bottom,
        .startY = bottom + yMargin,
        .endY = top - yMargin,
        .amplitude = width / 2 - xMargin
    };
    area.xCenter = area.xMin + width / 2;
    area.yCenter = area.yMin + length / 2;
    return area;
}

static bool AppendTo(const DesignArea *area, int32_t x, int32_t y, int32_t s, uint32_t tag){
    int64_t dx = (int64_t)x - queuedX, dy = (int64_t)y - queuedY;
    return x >= area->xMin && x <= area->xMax && y >= area->yMin && y <= area->yMax &&
           dx >= INT32_MIN && dx <= INT32_MAX && dy >= INT32_MIN && dy <= INT32_MAX &&
           AppendMove((int32_t)dx, (int32_t)dy, s, tag);
}

static bool MoveTo(const DesignArea *area, int32_t x, int32_t y){
    return BeginPath() && AppendTo(area, x, y, 0, 0) && PlayPath();
}

#define SWIRL_LOOPS 4

static DesignPoint PointOnDesign(const DesignArea *area, Design design,
                                 uint32_t i, uint32_t segments){
    // One sine cycle at 16 evenly spaced points, scaled by 1000.
    static const int16_t sine[] = {
        0, 383, 707, 924, 1000, 924, 707, 383,
        0, -383, -707, -924, -1000, -924, -707, -383
    };
    int64_t advance = (int64_t)(area->endY - area->startY) * i;
    advance += advance < 0 ? -(int32_t)(segments / 2) : (int32_t)(segments / 2);
    DesignPoint point = {area->xCenter, area->startY + (int32_t)(advance / segments)};
    if(design == DESIGN_ZIGZAG && i > 0 && i < segments)
        point.x += i % 2 ? area->amplitude : -area->amplitude;
    else if(design == DESIGN_WAVE)
        point.x += (int32_t)((int64_t)area->amplitude * sine[i % 16] / 1000);
    else if(design == DESIGN_CROSSHAIR){
        // 0 -> 1: line down the middle. 1 -> 2: hop (no sauce).
        // 2 -> 3: line across the middle.
        static const int8_t crossX[4] = {0, 0, -1, 1};
        point.x = area->xCenter + crossX[i & 3] * area->amplitude;
        point.y = i == 0 ? area->startY : i == 1 ? area->endY : area->yCenter;
    }else if(design == DESIGN_SWIRL){
        // Four loop-de-loops: across = sine, along = line minus a cosine loop.
        double angle = 6.283185307 * SWIRL_LOOPS * i / segments;
        double loop = (area->endY - area->startY) * 0.075;
        point.x += (int32_t)lround(area->amplitude * sin(angle));
        point.y -= (int32_t)lround(loop * (1 - cos(angle)));
    }
    return point;
}

// False for a segment that only travels (pen up, no sauce).
static bool PenDown(Design design, uint32_t i){
    return !(design == DESIGN_CROSSHAIR && i == 2);
}

static uint32_t DesignSegments(Design design){
    return design == DESIGN_STRAIGHT ? 1 :
           design == DESIGN_ZIGZAG ? 8 :
           design == DESIGN_CROSSHAIR ? 3 : 48;
}

static double SegmentLength(DesignPoint from, DesignPoint to){
    return hypot((double)to.x - from.x, (double)to.y - from.y);
}

static double DesignLength(const DesignArea *area, Design design, uint32_t segments){
    double length = 0;
    DesignPoint previous = PointOnDesign(area, design, 0, segments);
    for(uint32_t i = 1; i <= segments; i++){
        DesignPoint point = PointOnDesign(area, design, i, segments);
        if(PenDown(design, i))
            length += SegmentLength(previous, point);
        previous = point;
    }
    return length;
}

// The whole design (approach, drawing, return) is one planned path.
// Tags: 0 = approach, 1..segments = drawing, segments+1 = return.
static int32_t DesignDispenseSteps(Design design){
    if(design == DESIGN_STRAIGHT)
        return DESIGN_DISPENSE_STEPS;
    int32_t percent = design == DESIGN_SWIRL ? SWIRL_FLOW_PERCENT : CURVY_FLOW_PERCENT;
    return (int32_t)(((int64_t)DESIGN_DISPENSE_STEPS * percent + 50) / 100);
}

static bool RunDesign(const DesignArea *area, Design design){
    const uint32_t segments = DesignSegments(design);
    const int32_t dispenseSteps = DesignDispenseSteps(design);
    double totalLength = dispenseSteps ? DesignLength(area, design, segments) : 0;
    DesignPoint first = PointOnDesign(area, design, 0, segments);
    if(!BeginPath() || !AppendTo(area, first.x, first.y, 0, 0))
        return false;

    double length = 0;
    int32_t dispensed = 0;
    DesignPoint previous = PointOnDesign(area, design, 0, segments);
    for(uint32_t i = 1; i <= segments; i++){
        DesignPoint point = PointOnDesign(area, design, i, segments);
        int32_t target = dispensed;
        if(dispenseSteps && PenDown(design, i)){
            length += SegmentLength(previous, point);
            // Round the cumulative target so short segments carry their fraction forward.
            target = i == segments ? dispenseSteps :
                     (int32_t)round(dispenseSteps * (length / totalLength));
        }
        if(!AppendTo(area, point.x, point.y, target - dispensed, i))
            return false;
        dispensed = target;
        previous = point;
    }

#if ART_ENABLE
    artSegments = segments;
#endif
    return AppendTo(area, area->xCenter, area->yCenter, 0, segments + 1u) && PlayPath();
}

static bool Zigzag(void){

    const int32_t pathY[8] = {
         Y_HALF_STEPS,
        -2 * Y_HALF_STEPS,
         2 * Y_HALF_STEPS,
        -2 * Y_HALF_STEPS,
         2 * Y_HALF_STEPS,
        -2 * Y_HALF_STEPS,
         2 * Y_HALF_STEPS,
        -Y_HALF_STEPS
    };

    int32_t dispense = DRY_RUN ? 0 : S_SEGMENT_STEPS;

    debugStage = 2;

    if(!BeginPath()) return false;
    for(uint32_t i = 0; i < 8; i++){
        if(!AppendMove(X_SEGMENT_STEPS, pathY[i], dispense, i + 1))
            return false;
    }

    // Return to origin without dispensing
    debugStage = 3;

    return AppendMove(-8 * X_SEGMENT_STEPS, 0, 0, 9) && PlayPath();
}

static volatile uint32_t milliseconds;

void SysTick_Handler(void){
    static uint32_t submillisecond;
    // A pulse is high for one 100 us tick. The next tick always clears it.
    GPIOB->DOUTCLR31_0 = STEP_MASK;
    if(StopRequested()) Motion_Halt();
    uint8_t pulse = Motion_Tick();
    uint8_t positive = Motion_Directions();
    uint32_t dirPins = 0;
    if(!!(positive & 1u) == (X_SIGN > 0)) dirPins |= X_DIR;
    if(!!(positive & 2u) == (Y_SIGN > 0)) dirPins |= Y_DIR;
    if(!!(positive & 4u) == (S_SIGN > 0)) dirPins |= S_DIR;
    GPIOB->DOUTSET31_0 = dirPins;
    GPIOB->DOUTCLR31_0 = DIR_MASK & ~dirPins;
    // Keep commanded positions tied exclusively to actual emitted STEP edges.
    if(((pulse & 1u) && debugX == ((positive & 1u) ? INT32_MAX : INT32_MIN)) ||
       ((pulse & 2u) && debugY == ((positive & 2u) ? INT32_MAX : INT32_MIN)) ||
       ((pulse & 4u) && debugS == ((positive & 4u) ? INT32_MAX : INT32_MIN))){
        debugStopped = true;
        Motion_Halt();
        pulse = 0;
    }
    uint32_t pins = 0;
    if(pulse & 1u){ pins |= X_STEP; debugX += positive & 1u ? 1 : -1; }
    if(pulse & 2u){ pins |= Y_STEP; debugY += positive & 2u ? 1 : -1; }
    if(pulse & 4u){ pins |= S_STEP; debugS += positive & 4u ? 1 : -1; }
    GPIOB->DOUTSET31_0 = pins;
    if(motionMode == MOTION_PATH || pulse) debugSegment = motionPathTag;
    if(++submillisecond == MOTION_TICK_HZ / 1000u){
        submillisecond = 0;
        milliseconds++;
    }
}

static int32_t JogDirection(float value, int32_t *candidate, uint8_t *count){
    int32_t direction = value > 0 ? 1 : (value < 0 ? -1 : 0);
    if(direction != *candidate){
        *candidate = direction;
        *count = 0;
    }
    if(*count < 3)
        ++*count;

    return *count == 3 ? direction : 0;
}

typedef struct {
    bool sample;
    bool stable;
    uint32_t changed;
} ButtonDebounce;

static bool NewPress(ButtonDebounce *button, bool pressed, uint32_t now){
    if(pressed != button->sample){
        button->sample = pressed;
        button->changed = now;
    }
    if(button->sample == button->stable || now - button->changed < 30u)
        return false;
    button->stable = button->sample;
    return button->stable;
}

// Syringe steps left before the bottom mark (unlimited if not marked).
static int32_t SauceLeft(void){
    if(!syringeBottomSet)
        return INT32_MAX;
    return syringeBottom - debugS;
}

// Syringe level 0..100 %, or -1 if top and bottom are not both marked.
static int8_t SauceLevel(void){
    if(!syringeTopSet || !syringeBottomSet || syringeBottom <= syringeTop)
        return -1;
    int32_t pct = (int32_t)((int64_t)(syringeBottom - debugS) * 100 /
                            (syringeBottom - syringeTop));
    return (int8_t)(pct < 0 ? 0 : (pct > 100 ? 100 : pct));
}

// Free draw: syringe steps per X/Y step (Q8), so a stroke as long as the
// straight design uses the same amount of sauce.
static uint32_t FreeFeedQ8(const DesignArea *area){
    uint32_t length = Abs(area->endY - area->startY);
    if(!DESIGN_DISPENSE_STEPS || length == 0)
        return 0;
    return (uint32_t)(((uint64_t)DESIGN_DISPENSE_STEPS * 256u + length / 2) / length);
}

// Braking distance at top speed, so a free-draw stroke stops inside the area.
#define FREE_EDGE_STEPS ((int32_t)((MOTION_MAX_RATE * MOTION_MAX_RATE) / (2 * MOTION_ACCEL) + 2))

static int32_t FreeLimit(int32_t d, int32_t pos, int32_t lo, int32_t hi){
    if(d > 0 && pos >= hi - FREE_EDGE_STEPS) return 0;
    if(d < 0 && pos <= lo + FREE_EDGE_STEPS) return 0;
    return d;
}

static void SetFeed(uint32_t q8){
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    Motion_SetJogFeed(q8);
    __set_PRIMASK(mask);
}

#if ART_ENABLE
static uint8_t ArtButtons(void){
    return (Pressed(BTN_LEFT) ? ART_BTN_LEFT : 0) |
           (Pressed(BTN_CENTER) ? ART_BTN_CENTER : 0) |
           (Pressed(BTN_RIGHT) ? ART_BTN_RIGHT : 0);
}

static uint32_t ArtMillis(void){
    return milliseconds;
}
#endif

int main(void){

    __disable_irq();

    Clock_Init80MHz(0);

    GPIO_Init();
    GPIOA->GPRCM.RSTCTL = 0xB1000003;
    GPIOA->GPRCM.PWREN = 0x26000001;
    Clock_Delay(24);

    Joystick_Init();
    Display_Init();
    Display_SetState(DISPLAY_NEUTRAL);

    bool calibrated = false;
    for(uint8_t i = 0; i < 5 && !calibrated; i++){
        calibrated = Joystick_Calibrate();
        if(!calibrated)
            Clock_Delay1ms(50);
    }

    Clock_Delay1ms(100);

    debugStage = 1;

    // Wait for the original breadboard buttons to be released.
    while(GPIOB->DIN31_0 & BTN_MASK){}

    Motion_Init();
    SysTick_Config(Clock_Freq() / MOTION_TICK_HZ);
    NVIC_SetPriority(SysTick_IRQn, 0);
    __enable_irq();

#if ART_ENABLE
    Art_Init(ArtButtons, ArtMillis);
    Art_Splash();
    Display_Repaint();
#endif

    uint32_t lastInput = milliseconds;
    uint32_t lastDisplay = lastInput;
    float x = 0, y = 0;
    bool ok = false;
    bool jogArmed = false;
    int32_t candidateX = 0, candidateY = 0;
    uint8_t pollsX = 0, pollsY = 0;
    CalibrationStage edge = CAL_WAITING;
    ButtonDebounce leftButton = {0}, centerButton = {0}, rightButton = {0};
    int32_t xSpan = 0, ySpan = 0;
    DesignArea area = {0};
    Design selected = DESIGN_STRAIGHT;
    bool pickArmed = false;
    bool resumeArmed = false;

    while(1){

        if(StopRequested()){
            GPIOB->DOUTCLR31_0 = STEP_MASK;
            debugStage = 5;
            debugBusy = false;
        }

        uint32_t now = milliseconds;
        if((uint32_t)(now - lastInput) < 10u)
            continue;
        lastInput = now;

        bool start = Pressed(BTN_LEFT);
        bool prime = Pressed(BTN_CENTER);
        bool select = Pressed(BTN_RIGHT);
        uint8_t buttons = (start ? DISPLAY_BTN_LEFT : 0) |
                          (prime ? DISPLAY_BTN_CENTER : 0) |
                          (select ? DISPLAY_BTN_RIGHT : 0);

        ok = Joystick_Read(&x, &y);
        bool neutral = calibrated && ok && x == 0 && y == 0;
        // Stop issuing jog commands before a button operation. Captures
        // below wait for the ramp to settle before sampling positions.
        if(!ok) CancelJog();
        if(select || start || prime || (!neutral && !jogArmed)) SetJog(0, 0, 0);

        // Stopped: let go of every button, then any press resumes. Positions
        // stay valid (they count real STEP pulses), so calibration is kept.
        if(debugStopped){
            if(!start && !prime && !select){
                resumeArmed = true;
            }else if(resumeArmed){
                while(GPIOB->DIN31_0 & BTN_MASK){}
                resumeArmed = false;
                uint32_t mask = __get_PRIMASK();
                __disable_irq();
                debugStopped = false;
                Motion_Init();
                Motion_CancelJog();
                Motion_SetJogFeed(0);
                __set_PRIMASK(mask);
                if(edge == CAL_FREE_DRAW)
                    edge = CAL_DESIGNS;
                debugBusy = false;
                debugStage = 1;
                jogArmed = false;
                continue;
            }
        }
        if(EDGE_CALIBRATION && !StopRequested()){
            bool left = NewPress(&leftButton, start, now) && !prime && !select;
            bool center = NewPress(&centerButton, prime, now) && !start && !select;
            bool right = NewPress(&rightButton, select, now) && !start && !prime;
            switch(edge){
            case CAL_SAVED:
                if(neutral && (left || right)){
                    debugBusy = true;
                    if(right)
                        Display_SetState(DISPLAY_CAL_TRACING);
                    if(!right || TraceOutline(xSpan, ySpan)){
                        Display_SetState(DISPLAY_DESIGN_CENTERING);
                        if(MoveTo(&area, area.xCenter, area.yCenter))
                            edge = CAL_DESIGNS;
                        else
                            debugStopped = true;
                    }
                    debugBusy = false;
                }
                break;
            case CAL_DESIGNS:
                // Joystick up/down picks the design (Y reads positive when
                // pushed down on this board). Return to center between picks.
                if(neutral){
                    pickArmed = true;
                }else if(pickArmed && ok && (y >= 0.5f || y <= -0.5f)){
                    pickArmed = false;
                    selected = y > 0 ? (selected + 1) % DESIGN_COUNT :
                                       (selected + DESIGN_COUNT - 1) % DESIGN_COUNT;
                }
                if(left && neutral){
                    // Reload: pull the plunger back up to the top mark,
                    // from wherever it is now.
                    if(!syringeTopSet){
#if ART_ENABLE
                        Art_Toast("SYRINGE NOT SET");
#endif
                    }else{
                        debugBusy = true;
#if ART_ENABLE
                        Art_ReloadBegin();
                        artSegments = 1;
                        artRunning = true;
#else
                        Display_SetState(DISPLAY_RELOADING);
#endif
                        bool done = Move(0, 0, syringeTop - debugS);
#if ART_ENABLE
                        artRunning = false;
#endif
                        if(!done)
                            debugStopped = true;
                        debugBusy = false;
#if ART_ENABLE
                        if(done)
                            Art_ReloadEnd();
#endif
                    }
                }else if(center){
                    edge = CAL_MENU;
                }else if(right && neutral){
                    if(DESIGN_DISPENSE_STEPS && SauceLeft() < DesignDispenseSteps(selected)){
#if ART_ENABLE
                        Art_Toast("RELOAD FIRST!");
#endif
                        break;
                    }
                    debugBusy = true;
                    if(selected == DESIGN_FREE){
                        // Steer with the stick; sauce flows while moving.
#if ART_ENABLE
                        if(!Art_RunBegin(selected, DESIGN_DISPENSE_STEPS != 0)){
                            debugStopped = true;
                            debugBusy = false;
                            break;
                        }
#else
                        Display_SetState(DISPLAY_DESIGN_DISPENSING);
#endif
                        jogArmed = false;
                        edge = CAL_FREE_DRAW;
                        break;
                    }
#if ART_ENABLE
                    // Countdown first; CENTER during it stops like any other stop.
                    bool done = Art_RunBegin(selected, DESIGN_DISPENSE_STEPS != 0);
                    artRunning = done;
                    done = done && RunDesign(&area, selected);
                    artRunning = false;
#else
                    Display_SetState(DESIGN_DISPENSE_STEPS ?
                        DISPLAY_DESIGN_DISPENSING : DISPLAY_DESIGN_RUNNING);
                    bool done = RunDesign(&area, selected);
#endif
                    if(!done)
                        debugStopped = true;
                    debugBusy = false;
#if ART_ENABLE
                    if(done)
                        Art_RunEnd();   // finale, waits for a button
#endif
                }
                break;
            case CAL_MENU:
                if(left){
                    edge = CAL_DESIGNS;
                }else if(center){
                    edge = CAL_Z_JOG;
                }else if(right){
                    Display_ResetDiagnostics();
                    edge = CAL_LEFT;
                }
                break;
            case CAL_Z_JOG:
                if(right && neutral){
                    if(!StopJogAndWait()) continue;
                    jogArmed = false;
                    edge = CAL_DESIGNS;
                }
                break;
            case CAL_FREE_DRAW:
                // Right finishes: brake, go back to the center, finale.
                if(right){
                    SetFeed(0);
                    bool done = StopJogAndWait() &&
                                MoveTo(&area, area.xCenter, area.yCenter);
                    if(!done)
                        debugStopped = true;
                    debugBusy = false;
                    jogArmed = false;
                    edge = CAL_DESIGNS;
#if ART_ENABLE
                    if(done)
                        Art_RunEnd();
#endif
                }
                break;
            case CAL_INVALID_SPAN:
                if(right && neutral){
                    Display_ResetDiagnostics();
                    edge = CAL_LEFT;
                }
                break;
            default:
                if(right && neutral){
                    if(!StopJogAndWait()) continue;
                    jogArmed = false;
                    if(edge >= CAL_LEFT && edge <= CAL_TOP){
                        calibrationEdges[edge - CAL_LEFT] =
                            edge <= CAL_RIGHT ? debugX : debugY;
                    }else if(edge == CAL_SYR_BOTTOM){
                        syringeBottom = debugS;
                        syringeBottomSet = true;
                    }else if(edge == CAL_SYR_TOP){
                        syringeTop = debugS;
                        syringeTopSet = true;
                    }
                    edge++;
                    // Redoing XY from the menu keeps the syringe marks.
                    if(edge == CAL_SYR_BOTTOM && syringeTopSet && syringeBottomSet)
                        edge = CAL_SAVED;
                    // Top must be above bottom (positive steps push down).
                    if(edge == CAL_SAVED && syringeTop + MIN_EDGE_SPAN_STEPS > syringeBottom){
                        syringeTopSet = syringeBottomSet = false;
                        edge = CAL_SYR_BOTTOM;
                    }
                    if(edge == CAL_SAVED){
                        if(ReadEdgeSpans(&xSpan, &ySpan))
                            area = MakeDesignArea(xSpan, ySpan);
                        else
                            edge = CAL_INVALID_SPAN;
                        Display_ShowEdges(calibrationEdges);
                    }
                }
                break;
            }
        }

        // Joystick jogging shares the step and position logic.
        // After a button operation or bad reading, require neutral again.
        bool jogZ = EDGE_CALIBRATION &&
                    (edge == CAL_Z_JOG || edge == CAL_SYR_BOTTOM || edge == CAL_SYR_TOP);
        bool jogFree = EDGE_CALIBRATION && edge == CAL_FREE_DRAW && !debugStopped;
        // Free draw: sauce follows the stick until the bottom mark is reached.
        SetFeed(jogFree && SauceLeft() > FREE_EDGE_STEPS ? FreeFeedQ8(&area) : 0);
        if(!ok || !calibrated ||
           (EDGE_CALIBRATION && (start || prime || select ||
                                 leftButton.stable || centerButton.stable ||
                                 rightButton.stable ||
                                 (edge >= CAL_SAVED && !jogZ && !jogFree))) ||
           (!EDGE_CALIBRATION && !JOYSTICK_ONLY && (start || prime))){
            SetJog(0, 0, 0);
            jogArmed = false;
            candidateX = candidateY = 0;
            pollsX = pollsY = 0;
        }else if(!jogArmed){
            jogArmed = neutral;
            candidateX = candidateY = 0;
            pollsX = pollsY = 0;
        }else{
            bool allowX = jogFree || (!jogZ && (!EDGE_CALIBRATION || edge <= CAL_RIGHT));
            bool allowY = !EDGE_CALIBRATION || edge == CAL_WAITING ||
                          edge >= CAL_BOTTOM;
            int32_t dx = JogDirection(allowX ? x : 0, &candidateX, &pollsX);
            int32_t dy = JogDirection(allowY ? y : 0, &candidateY, &pollsY);
            if(jogFree){
                // Stay on the hot dog (calibrated edges minus braking room).
                dx = FreeLimit(dx, debugX, area.xMin, area.xMax);
                dy = FreeLimit(dy, debugY, area.yMin, area.yMax);
            }
            if(jogZ)
                SetJog(0, 0, dy);
            else
                SetJog(dx, dy, 0);
        }

        if(StopRequested()){
#if ART_ENABLE
            Art_Stopped();
#else
            Display_SetState(DISPLAY_STOPPED);
#endif
        }else if(EDGE_CALIBRATION){
#if ART_ENABLE
            // Leaving the art menu: bring back the text screen and edge review.
            if(edge != CAL_DESIGNS && edge != CAL_FREE_DRAW && Art_Release()){
                Display_Repaint();
                if(edge >= CAL_SAVED)
                    Display_ShowEdges(calibrationEdges);
            }
#endif
            if(edge == CAL_FREE_DRAW){
#if ART_ENABLE
                int32_t lenY = area.endY - area.startY;
                int32_t along = lenY ? (int32_t)((int64_t)(debugY - area.startY) * 1000 / lenY) : 500;
                int32_t across = area.amplitude ?
                    (int32_t)((int64_t)(debugX - area.xCenter) * 1000 / area.amplitude) : 0;
                along = along < -200 ? -200 : along > 1200 ? 1200 : along;
                across = across < -1500 ? -1500 : across > 1500 ? 1500 : across;
                Art_FreeTick((int16_t)along, (int16_t)across,
                             motionJogVelocityXQ8 || motionJogVelocityYQ8 ?
                             FreeFeedQ8(&area) && SauceLeft() > FREE_EDGE_STEPS : false,
                             SauceLevel());
#endif
            }else if(edge == CAL_DESIGNS){
#if ART_ENABLE
                Art_DesignMenu(selected, SauceLevel());
#else
                Display_SetState(designPrompts[selected]);
#endif
            }else if(edge == CAL_MENU){
                Display_SetState(DISPLAY_CAL_MENU);
            }else if(edge == CAL_Z_JOG){
                Display_SetState(DISPLAY_Z_JOG);
                Display_ShowZ(debugS);
                Display_ShowSyringeMarks(syringeTop, syringeTopSet,
                                         syringeBottom, syringeBottomSet);
            }else{
                Display_SetState((calibrated && ok) || edge >= CAL_SAVED ?
                    calibrationPrompts[edge] : DISPLAY_NEUTRAL);
                if(edge == CAL_SYR_BOTTOM || edge == CAL_SYR_TOP)
                    Display_ShowZ(debugS);
            }
        }else if(debugComplete){
            Display_SetState(DISPLAY_COMPLETE);
        }else{
            Display_SetState(calibrated && ok ?
                (JOYSTICK_ONLY ? DISPLAY_JOG : DISPLAY_READY) : DISPLAY_NEUTRAL);
        }
        if((!EDGE_CALIBRATION || edge < CAL_SAVED) &&
           (uint32_t)(now - lastDisplay) >= 40u){
            lastDisplay = now;
            Display_Update(buttons, x, y, ok);
        }

        if(debugStopped)
            continue;

        // Switch 1: original automatic pattern.
        if(!EDGE_CALIBRATION && !JOYSTICK_ONLY && start && !debugComplete){
            jogArmed = false;
            if(!Delay(30))
                continue;
            if(Pressed(BTN_LEFT)){
                debugBusy = true;
                Display_SetState(DISPLAY_PATTERN);
                bool success = Zigzag();
                debugBusy = false;
                debugComplete = success;
                debugStage = success ? 4 : 5;
                if(!success)
                    debugStopped = true;
            }
            continue;
        }

        // Switch 2: original one-time prime.
        if(!EDGE_CALIBRATION && !JOYSTICK_ONLY && prime && !primed &&
           !debugComplete && !DRY_RUN){
            jogArmed = false;
            if(!Delay(30))
                continue;
            if(Pressed(BTN_CENTER)){
                debugBusy = true;
                primed = true;
                Display_SetState(DISPLAY_PRIMING);
                if(!Move(0, 0, PRIME_STEPS))
                    debugStopped = true;
                debugBusy = false;
            }
            continue;
        }
    }
}
