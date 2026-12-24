#include "Config.h"
#include "Joystick.h"
#include "../inc/Clock.h"

void Joystick_Init(void){

    IOMUX->SECCFG.PINCM[JOY_X_INDEX] = 0;
    IOMUX->SECCFG.PINCM[JOY_Y_INDEX] = 0;

    ADC0->ULLMEM.GPRCM.RSTCTL = 0xB1000003;
    ADC0->ULLMEM.GPRCM.PWREN = 0x26000001;

    Clock_Delay(24);

    ADC0->ULLMEM.GPRCM.CLKCFG = 0xA9000000;
    ADC0->ULLMEM.CLKFREQ = 7;

    ADC0->ULLMEM.CTL0 = 0x03010000;
    ADC0->ULLMEM.CTL1 = 0;
    ADC0->ULLMEM.CTL2 = 0;

    // Longer sample time: 0 was too short for the joystick pots and gave
    // random full-scale spikes (stick read as pushed the wrong way).
    ADC0->ULLMEM.SCOMP0 = 32;
    ADC0->ULLMEM.CPU_INT.IMASK = 0;
}

static bool ADC_Convert(uint8_t channel, uint32_t *value){

    uint32_t timeout = 200000;

    while((ADC0->ULLMEM.STATUS & 1) && --timeout){}

    if(!timeout)
        return false;

    ADC0->ULLMEM.CTL0 &= ~1;
    ADC0->ULLMEM.MEMCTL[0] = channel;

    // Clear "result ready", start, then wait for THIS conversion's result.
    // (Waiting on the busy flag could finish before busy even set, and
    // then MEMRES still held the other axis's value.)
    ADC0->ULLMEM.CPU_INT.ICLR = 0x100;

    ADC0->ULLMEM.CTL0 |= 1;
    ADC0->ULLMEM.CTL1 |= 0x100;

    timeout = 200000;

    while(!(ADC0->ULLMEM.CPU_INT.RIS & 0x100) && --timeout){}

    if(!timeout){
        ADC0->ULLMEM.CTL0 &= ~1u;
        return false;
    }

    *value = ADC0->ULLMEM.MEMRES[0] & 0xFFF;

    ADC0->ULLMEM.CTL0 &= ~1;

    return true;
}

// Discard the first conversion after switching channel, then take the
// median of 5, so a single spike can never decide the direction.
static bool ADC_Read(uint8_t channel, uint32_t *value){

    uint32_t v[5], t;

    if(!ADC_Convert(channel, &t))
        return false;

    for(uint8_t i = 0; i < 5; i++)
        if(!ADC_Convert(channel, &v[i]))
            return false;

    for(uint8_t i = 1; i < 5; i++){          // sort
        uint32_t k = v[i];
        int8_t j = i - 1;
        while(j >= 0 && v[j] > k){ v[j+1] = v[j]; j--; }
        v[j+1] = k;
    }

    *value = v[2];

    return true;
}

volatile uint16_t joyRawX, joyRawY;   // debug: last readings

// Rest position, measured at power-up (stick untouched).
static int32_t centerX = JOY_CENTER_X, centerY = JOY_CENTER_Y;

static bool Plausible(int32_t c){
    return c > JOY_DEADZONE + 200 && c < 4095 - JOY_DEADZONE - 200;
}

bool Joystick_Calibrate(void){

    uint32_t sumX = 0, sumY = 0;
    uint32_t minX = 4095, minY = 4095, maxX = 0, maxY = 0;

    for(uint8_t i = 0; i < 16; i++){
        uint32_t x, y;
        if(!ADC_Read(JOY_X_CHANNEL, &x) || !ADC_Read(JOY_Y_CHANNEL, &y))
            return false;

        sumX += x;
        sumY += y;
        if(x < minX) minX = x;
        if(x > maxX) maxX = x;
        if(y < minY) minY = y;
        if(y > maxY) maxY = y;
        Clock_Delay1ms(2);
    }

    int32_t cx = sumX / 16, cy = sumY / 16;

    if(!Plausible(cx) || !Plausible(cy) ||
       maxX - minX > JOY_DEADZONE || maxY - minY > JOY_DEADZONE)
        return false;

    centerX = cx;
    centerY = cy;
    return true;
}

void Joystick_GetCenter(int32_t *x, int32_t *y){
    *x = centerX;
    *y = centerY;
}

static float Normalize(uint32_t raw, int32_t center){

    int32_t value = (int32_t)raw - center;

    if(value >= -JOY_DEADZONE &&
       value <= JOY_DEADZONE)
        return 0;

    float output;

    if(value > 0){

        output = (float)(value - JOY_DEADZONE) /
                 (4095 - center - JOY_DEADZONE);
    }
    else{

        output = (float)(value + JOY_DEADZONE) /
                 (center - JOY_DEADZONE);
    }

    if(output > 1) output = 1;
    if(output < -1) output = -1;

    int32_t quantized = (int32_t)(
        output * 8 + (output > 0 ? 0.5f : -0.5f)
    );

    return quantized / 8.0f;
}

bool Joystick_Read(float *x, float *y){

    uint32_t rawX, rawY;

    *x = 0;
    *y = 0;

    if(!ADC_Read(JOY_X_CHANNEL, &rawX))
        return false;

    if(!ADC_Read(JOY_Y_CHANNEL, &rawY))
        return false;

    joyRawX = rawX;
    joyRawY = rawY;

    *x = Normalize(rawX, centerX) * JOY_X_SIGN;
    *y = Normalize(rawY, centerY) * JOY_Y_SIGN;

    return true;
}
