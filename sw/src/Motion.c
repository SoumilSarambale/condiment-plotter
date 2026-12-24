#include "Motion.h"
#include <math.h>
#include <stddef.h>

#define RATE_Q 256u
#define TICKS_PER_MS (MOTION_TICK_HZ / 1000u)
#define JOG_PHASE_LIMIT (MOTION_TICK_HZ * RATE_Q)

#if MOTION_TICK_HZ % 1000u || MOTION_ACCEL * RATE_Q % 1000u
#error "Motion tick and acceleration must support exact 1 ms ramp updates"
#endif

typedef struct {
    uint32_t axis[3], steps, tag;
    uint8_t directions;
    uint32_t entryQ, exitQ, peakQ;
    uint64_t accelEndQ16, decelStartQ16;
    uint32_t accelTicks, durationTicks;
} Segment;

volatile MotionMode motionMode;
volatile int32_t motionJogVelocityXQ8, motionJogVelocityYQ8;
volatile uint32_t motionPathTag;
volatile bool motionLeaseExpired;
static Segment segments[MOTION_PATH_CAPACITY];
static uint32_t boundaryRateQ[MOTION_PATH_CAPACITY + 1u];
static float boundaries[MOTION_PATH_CAPACITY + 1u]; // squared boundary rates
static uint32_t segmentCount, segmentIndex, preparedCount;
static uint32_t slot, accumulated[3], countdown, scheduledTime;
static bool loadNext;
static uint8_t directions;
static int32_t jogTarget[3], jogVelocity[3];   // X, Y, syringe
static uint32_t jogPhase[3], jogLease, rampTick;
static uint32_t jogFeedQ8;                     // syringe steps per X/Y step, Q8

static uint32_t Magnitude(int32_t value){
    return value < 0 ? (uint32_t)(-(int64_t)value) : (uint32_t)value;
}

// Integer square root: timer code performs no floating-point operations.
static uint32_t SquareRoot(uint32_t value){
    uint32_t result = 0, bit = 1u << 30;
    while(bit > value) bit >>= 2;
    while(bit){
        if(value >= result + bit){
            value -= result + bit;
            result = (result >> 1) + bit;
        }else result >>= 1;
        bit >>= 2;
    }
    return result;
}

void Motion_Init(void){
    motionMode = MOTION_IDLE;
    motionJogVelocityXQ8 = motionJogVelocityYQ8 = 0;
    motionPathTag = 0;
    motionLeaseExpired = false;
    preparedCount = segmentCount = segmentIndex = 0;
    directions = 0;
    for(uint32_t axis = 0; axis < 3; ++axis)
        jogTarget[axis] = jogVelocity[axis] = 0, jogPhase[axis] = 0;
    jogLease = rampTick = 0;
}

bool Motion_IsIdle(void){ return motionMode == MOTION_IDLE; }
void Motion_Halt(void){ motionMode = MOTION_HALTED; }
uint8_t Motion_Directions(void){ return directions; }

static int32_t JogRate(int32_t d){
    return d > 0 ? MOTION_MAX_RATE * RATE_Q : (d < 0 ? -(int32_t)(MOTION_MAX_RATE * RATE_Q) : 0);
}

void Motion_SetJog(int32_t x, int32_t y){
    Motion_SetJogXYS(x, y, 0);
}

void Motion_SetJogXYS(int32_t x, int32_t y, int32_t s){
    if(motionMode != MOTION_IDLE && motionMode != MOTION_JOG) return;
    if(x == 0 && y == 0 && s == 0 && motionMode == MOTION_IDLE) return;
    jogTarget[0] = JogRate(x);
    jogTarget[1] = JogRate(y);
    jogTarget[2] = JogRate(s);
    jogLease = MOTION_JOG_LEASE_MS * TICKS_PER_MS;
    motionLeaseExpired = false;
    motionMode = MOTION_JOG;
}

void Motion_CancelJog(void){
    if(motionMode != MOTION_JOG) return;
    for(uint32_t axis = 0; axis < 3; ++axis)
        jogTarget[axis] = jogVelocity[axis] = 0, jogPhase[axis] = 0;
    motionJogVelocityXQ8 = motionJogVelocityYQ8 = 0;
    motionMode = MOTION_IDLE;
}

static uint8_t JogTick(void){
    if(jogLease) --jogLease;
    if(!jogLease){
        jogTarget[0] = jogTarget[1] = jogTarget[2] = 0;
        motionLeaseExpired = true;
    }
    if(++rampTick == TICKS_PER_MS){
        rampTick = 0;
        const int32_t increment = MOTION_ACCEL * RATE_Q / 1000u;
        for(uint32_t axis = 0; axis < 3; ++axis){
            int32_t target = jogTarget[axis];
            int32_t current = jogVelocity[axis];
            // Reverse only after braking through zero; discard old step phase.
            if((current > 0 && target < 0) || (current < 0 && target > 0)) target = 0;
            if(current < target){
                current += increment;
                if(current > target) current = target;
            }else if(current > target){
                current -= increment;
                if(current < target) current = target;
            }
            jogVelocity[axis] = current;
            if(current == 0) jogPhase[axis] = 0;
        }
        if(jogFeedQ8){
            uint32_t vx = Magnitude(jogVelocity[0]), vy = Magnitude(jogVelocity[1]);
            uint64_t feed = ((uint64_t)(vx > vy ? vx : vy) * jogFeedQ8) >> 8;
            if(feed > MOTION_MAX_RATE * RATE_Q) feed = MOTION_MAX_RATE * RATE_Q;
            jogVelocity[2] = (int32_t)feed;
            if(feed == 0) jogPhase[2] = 0;
        }
        motionJogVelocityXQ8 = jogVelocity[0];
        motionJogVelocityYQ8 = jogVelocity[1];
    }
    uint8_t pulse = 0;
    for(uint32_t axis = 0; axis < 3; ++axis){
        int32_t velocity = jogVelocity[axis];
        if(velocity == 0) continue;
        if(velocity > 0) directions |= 1u << axis;
        else directions &= ~(1u << axis);
        jogPhase[axis] += Magnitude(velocity);
        if(jogPhase[axis] >= JOG_PHASE_LIMIT){
            jogPhase[axis] -= JOG_PHASE_LIMIT;
            pulse |= 1u << axis;
        }
    }
    if(jogTarget[0] == 0 && jogTarget[1] == 0 && jogTarget[2] == 0 &&
       jogVelocity[0] == 0 && jogVelocity[1] == 0 && jogVelocity[2] == 0)
        motionMode = MOTION_IDLE;
    return pulse;
}

static float UnitAxis(const Segment *segment, uint32_t axis){
    float value = (float)segment->axis[axis] / segment->steps;
    return segment->directions & (1u << axis) ? value : -value;
}

bool Motion_PreparePath(const MotionCommand *commands, uint32_t count){
    if(!Motion_IsIdle() || !commands || count > MOTION_PATH_CAPACITY) return false;
    preparedCount = 0;
    uint32_t used = 0;
    for(uint32_t i = 0; i < count; ++i){
        const int32_t values[3] = {commands[i].x, commands[i].y, commands[i].s};
        Segment next = {0};
        for(uint32_t axis = 0; axis < 3; ++axis){
            next.axis[axis] = Magnitude(values[axis]);
            if(next.axis[axis] > next.steps) next.steps = next.axis[axis];
            if(values[axis] > 0) next.directions |= 1u << axis;
        }
        if(next.steps == 0) continue;
        if(next.steps > MOTION_MAX_SEGMENT_STEPS) return false;
        next.tag = commands[i].tag;
        segments[used++] = next;
    }
    if(used == 0) return false;
    boundaries[0] = boundaries[used] = 0;
    for(uint32_t i = 1; i < used; ++i){
        float delta = 0;
        for(uint32_t axis = 0; axis < 3; ++axis){
            float change = fabsf(UnitAxis(&segments[i], axis) - UnitAxis(&segments[i-1], axis));
            if(change > delta) delta = change;
        }
        float rate = delta < 0.00001f ? MOTION_MAX_RATE : MOTION_JUNCTION_DELTA / delta;
        if(rate > MOTION_MAX_RATE) rate = MOTION_MAX_RATE;
        boundaries[i] = rate * rate;
    }
    // Look ahead in both directions: every segment has enough distance to
    // accelerate from its entry speed and brake to the following corner speed.
    for(uint32_t i = 0; i < used; ++i){
        float limit = boundaries[i] + 2.0f * MOTION_ACCEL * segments[i].steps;
        if(boundaries[i+1] > limit) boundaries[i+1] = limit;
    }
    for(uint32_t i = used; i > 0; --i){
        float limit = boundaries[i] + 2.0f * MOTION_ACCEL * segments[i-1].steps;
        if(boundaries[i-1] > limit) boundaries[i-1] = limit;
    }
    for(uint32_t i = 0; i <= used; ++i)
        boundaryRateQ[i] = (uint32_t)(sqrtf(boundaries[i]) * RATE_Q);
    // Recheck reachability AFTER quantization. Otherwise a rounded triangular
    // peak can exceed the available distance by a fraction of a step.
    for(uint32_t i = 0; i < used; ++i){
        uint64_t limit = (uint64_t)boundaryRateQ[i] * boundaryRateQ[i] +
                        2ull * MOTION_ACCEL * segments[i].steps * RATE_Q * RATE_Q;
        if((uint64_t)boundaryRateQ[i+1] * boundaryRateQ[i+1] > limit)
            boundaryRateQ[i+1] = SquareRoot((uint32_t)limit);
    }
    for(uint32_t i = used; i > 0; --i){
        uint64_t limit = (uint64_t)boundaryRateQ[i] * boundaryRateQ[i] +
                        2ull * MOTION_ACCEL * segments[i-1].steps * RATE_Q * RATE_Q;
        if((uint64_t)boundaryRateQ[i-1] * boundaryRateQ[i-1] > limit)
            boundaryRateQ[i-1] = SquareRoot((uint32_t)limit);
    }
    for(uint32_t i = 0; i < used; ++i){
        Segment *segment = &segments[i];
        segment->entryQ = boundaryRateQ[i];
        segment->exitQ = boundaryRateQ[i+1];
        uint64_t peakLimit = (2ull * MOTION_ACCEL * segment->steps * RATE_Q * RATE_Q +
                             (uint64_t)segment->entryQ * segment->entryQ +
                             (uint64_t)segment->exitQ * segment->exitQ) / 2u;
        uint32_t maximumSquare = MOTION_MAX_RATE * MOTION_MAX_RATE * RATE_Q * RATE_Q;
        if(peakLimit > maximumSquare) peakLimit = maximumSquare;
        segment->peakQ = SquareRoot((uint32_t)peakLimit);
        uint64_t peakSquare = (uint64_t)segment->peakQ * segment->peakQ;
        segment->accelEndQ16 = (peakSquare - (uint64_t)segment->entryQ * segment->entryQ) / (2u * MOTION_ACCEL);
        uint64_t decelDistance = (peakSquare - (uint64_t)segment->exitQ * segment->exitQ) / (2u * MOTION_ACCEL);
        uint64_t distance = (uint64_t)segment->steps << 16;
        segment->decelStartQ16 = distance - decelDistance;
        if(segment->accelEndQ16 > segment->decelStartQ16) return false;
        segment->accelTicks = ((uint64_t)(segment->peakQ - segment->entryQ) * MOTION_TICK_HZ) / (MOTION_ACCEL * RATE_Q);
        uint32_t decelTicks = ((uint64_t)(segment->peakQ - segment->exitQ) * MOTION_TICK_HZ) / (MOTION_ACCEL * RATE_Q);
        uint32_t coastTicks = ((segment->decelStartQ16 - segment->accelEndQ16) * MOTION_TICK_HZ) / ((uint64_t)segment->peakQ * RATE_Q);
        segment->durationTicks = segment->accelTicks + coastTicks + decelTicks;
    }
    if(!Motion_IsIdle()) return false; // A stop may have arrived while planning.
    preparedCount = used;
    return true;
}

bool Motion_StartPrepared(void){
    if(!Motion_IsIdle() || preparedCount == 0) return false;
    segmentCount = preparedCount;
    preparedCount = 0;
    segmentIndex = 0;
    loadNext = true;
    motionMode = MOTION_PATH;
    return true;
}

// Absolute tick time at the next integer step boundary of the scalar path.
// Integrate acceleration/coast/deceleration analytically; even a one-step
// triangular move completes without a minimum-speed hack or rounding stall.
static uint32_t BoundaryTime(const Segment *segment, uint32_t position){
    if(position >= segment->steps) return segment->durationTicks;
    uint64_t distance = (uint64_t)position << 16;
    if(distance <= segment->accelEndQ16){
        uint64_t square = (uint64_t)segment->entryQ * segment->entryQ + 2u * MOTION_ACCEL * distance;
        uint32_t rate = SquareRoot((uint32_t)square);
        return ((uint64_t)(rate - segment->entryQ) * MOTION_TICK_HZ) / (MOTION_ACCEL * RATE_Q);
    }
    if(distance >= segment->decelStartQ16){
        uint64_t remaining = ((uint64_t)segment->steps << 16) - distance;
        uint64_t square = (uint64_t)segment->exitQ * segment->exitQ + 2u * MOTION_ACCEL * remaining;
        uint32_t rate = SquareRoot((uint32_t)square);
        return segment->durationTicks - ((uint64_t)(rate - segment->exitQ) * MOTION_TICK_HZ) / (MOTION_ACCEL * RATE_Q);
    }
    return segment->accelTicks + ((distance - segment->accelEndQ16) * MOTION_TICK_HZ) / ((uint64_t)segment->peakQ * RATE_Q);
}

static void ScheduleNext(const Segment *segment){
    uint32_t next = BoundaryTime(segment, slot + 1u);
    countdown = next > scheduledTime ? next - scheduledTime : 2u;
    if(countdown < 2u) countdown = 2u; // STEP high one tick, low at least one.
    scheduledTime = next;
}

static uint8_t PathTick(void){
    Segment *segment = &segments[segmentIndex];
    if(loadNext){
        loadNext = false;
        slot = scheduledTime = 0;
        for(uint32_t axis = 0; axis < 3; ++axis){
            accumulated[axis] = segment->steps / 2;
            if(segment->axis[axis]){
                directions = (directions & ~(1u << axis)) | (segment->directions & (1u << axis));
            }
        }
        motionPathTag = segment->tag;
        ScheduleNext(segment);
    }
    if(--countdown) return 0;
    uint8_t pulse = 0;
    for(uint32_t axis = 0; axis < 3; ++axis){
        accumulated[axis] += segment->axis[axis];
        if(accumulated[axis] >= segment->steps){
            accumulated[axis] -= segment->steps;
            pulse |= 1u << axis;
        }
    }
    if(++slot == segment->steps){
        if(++segmentIndex == segmentCount) motionMode = MOTION_IDLE;
        else loadNext = true; // Change DIR on the FOLLOWING tick, after this pulse.
    }else ScheduleNext(segment);
    return pulse;
}

void Motion_SetJogFeed(uint32_t sPerStepQ8){
    jogFeedQ8 = sPerStepQ8;
}

void Motion_Progress(uint32_t *done, uint32_t *steps){
    // Display only; a torn read just shows a slightly old position.
    if(motionMode != MOTION_PATH || loadNext){ *done = 0; *steps = 0; return; }
    *done = slot;
    *steps = segments[segmentIndex].steps;
}

uint8_t Motion_Tick(void){
    if(motionMode == MOTION_JOG) return JogTick();
    if(motionMode == MOTION_PATH) return PathTick();
    return 0;
}
