// Art.c - hot dog LCD art for the condiment plotter. Drawing only:
// main.c owns every motor move; these functions only paint the screen.
//
//  Splash : night sky, title, a hot dog gets a ketchup signature, steam,
//           twinkling stars, blinking PRESS START.
//  Menu   : one tile per design with a mini hot dog wearing that pattern,
//           pulsing selection frame.
//  Run    : ketchup-drip wipe, 3-2-1-GO, then the syringe nozzle draws the
//           pattern on a big hot dog in step with the real motion.
//  Finale : screen flash, fireworks, ORDER UP! ribbon in rainbow colors,
//           5-star rating, confetti, and a shine running along the ketchup.

#include "Art.h"
#include "Config.h"
#include "../inc/ST7735_SDC.h"
#include "../inc/Clock.h"
#include <string.h>

#define W LCD_WIDTH
#define H LCD_HEIGHT

static uint8_t (*ReadButtons)(void);
static uint32_t (*Millis)(void);
static uint8_t btn, btnLast;

// ---------------------------------------------------------------- colors
static uint16_t bg[H];   // night-sky gradient, one color per row
static uint16_t cBlack, cWhite, cGray, cDim, cYellow, cOrange, cRed, cKetchup,
                cKetchupDk, cMustard, cGreen, cCyan, cPink, cBun, cBunDk,
                cBunHi, cSaus, cSausDk, cSausHi, cPlate, cPlateDk, cCounter,
                cCounterHi, cTile, cRibbon, cRibbonDk;
static uint16_t rainbow[8];

static uint16_t C(uint8_t r, uint8_t g, uint8_t b){
    return ST7735_Color565(r, g, b);
}

static void Colors(void){
    for(int16_t y = 0; y < H; y++)   // deep navy -> purple
        bg[y] = C(10 + 60*y/(H-1), 8 + 10*y/(H-1), 40 + 30*y/(H-1));
    cBlack = C(0,0,0);          cWhite = C(255,255,255);
    cGray = C(170,170,180);     cDim = C(90,90,110);
    cYellow = C(255,230,0);     cOrange = C(255,140,0);
    cRed = C(255,40,40);        cKetchup = C(215,10,10);
    cKetchupDk = C(120,0,0);    cMustard = C(240,190,0);
    cGreen = C(60,255,90);      cCyan = C(0,230,255);
    cPink = C(255,90,200);
    cBun = C(235,165,80);       cBunDk = C(150,85,30);   cBunHi = C(255,215,150);
    cSaus = C(185,65,45);       cSausDk = C(100,30,20);  cSausHi = C(235,130,100);
    cPlate = C(235,235,245);    cPlateDk = C(150,150,170);
    cCounter = C(20,70,80);     cCounterHi = C(60,150,160);
    cTile = C(28,24,62);
    cRibbon = C(200,20,30);     cRibbonDk = C(110,0,10);
    rainbow[0] = cRed;  rainbow[1] = cOrange; rainbow[2] = cYellow; rainbow[3] = cGreen;
    rainbow[4] = cCyan; rainbow[5] = C(90,120,255); rainbow[6] = cPink; rainbow[7] = cWhite;
}

// ---------------------------------------------------------------- math
static const int8_t sinTab[64] = {
    0,12,25,37,49,60,71,81,90,98,106,112,117,122,125,126,127,126,125,122,117,
    112,106,98,90,81,71,60,49,37,25,12,0,-12,-25,-37,-49,-60,-71,-81,-90,-98,
    -106,-112,-117,-122,-125,-126,-127,-126,-125,-122,-117,-112,-106,-98,-90,
    -81,-71,-60,-49,-37,-25,-12};
static int16_t Sin(uint32_t a){ return sinTab[a & 63]; }        // 64 = full turn
static int16_t Cos(uint32_t a){ return sinTab[(a + 16) & 63]; }

static uint32_t seed = 0x1234567;
static uint16_t Rand(uint16_t n){
    seed = seed*1664525u + 1013904223u;
    return (uint16_t)((seed >> 16) % n);
}

static int16_t ISqrt(int32_t v){
    int16_t r = 0;
    while((int32_t)(r+1)*(r+1) <= v) r++;
    return r;
}
static int16_t Abs16(int16_t v){ return v < 0 ? -v : v; }

// ---------------------------------------------------------------- drawing
static void Rect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c){
    if(x < 0){ w += x; x = 0; }
    if(y < 0){ h += y; y = 0; }
    if(x + w > W) w = W - x;
    if(y + h > H) h = H - y;
    if(w > 0 && h > 0)
        ST7735_FillRect(x, y, w, h, c);
}
static void Pixel(int16_t x, int16_t y, uint16_t c){
    if(x >= 0 && x < W && y >= 0 && y < H)
        ST7735_DrawPixel(x, y, c);
}
static void Erase(int16_t x, int16_t y, int16_t w, int16_t h){   // restore sky
    if(y < 0){ h += y; y = 0; }
    for(int16_t r = 0; r < h && y + r < H; r++)
        Rect(x, y + r, w, 1, bg[y + r]);
}
static void FillBg(void){
    for(int16_t y = 0; y < H; y++)
        ST7735_FillRect(0, y, W, 1, bg[y]);
}
static void RoundRect(int16_t x, int16_t y, int16_t w, int16_t h,
                      int16_t r, uint16_t c){
    if(2*r > h) r = h/2;
    if(2*r > w) r = w/2;
    for(int16_t row = 0; row < h; row++){
        int16_t d = row < r ? r - row : (row > h-1-r ? row - (h-1-r) : 0);
        int16_t in = d ? r - ISqrt((int32_t)r*r - (int32_t)d*d) : 0;
        Rect(x + in, y + row, w - 2*in, 1, c);
    }
}
static void Ellipse(int16_t cx, int16_t cy, int16_t rx, int16_t ry, uint16_t c){
    for(int16_t dy = -ry; dy <= ry; dy++){
        int16_t hw = (int16_t)((int32_t)rx * ISqrt((int32_t)ry*ry - dy*dy) / ry);
        Rect(cx - hw, cy + dy, 2*hw + 1, 1, c);
    }
}
static void Circle(int16_t cx, int16_t cy, int16_t r, uint16_t c){
    Ellipse(cx, cy, r, r, c);
}
static void Frame(int16_t x, int16_t y, int16_t w, int16_t h, int16_t t, uint16_t c){
    Rect(x, y, w, t, c);
    Rect(x, y + h - t, w, t, c);
    Rect(x, y, t, h, c);
    Rect(x + w - t, y, t, h, c);
}
static void EraseFrame(int16_t x, int16_t y, int16_t w, int16_t h, int16_t t){
    Erase(x, y, w, t);
    Erase(x, y + h - t, w, t);
    Erase(x, y, t, h);
    Erase(x + w - t, y, t, h);
}

// Text. Transparent (over art) and opaque (fast, on solid panels).
static int16_t TextW(const char *s, uint8_t size){ return (int16_t)strlen(s)*6*size; }
static void TextT(int16_t x, int16_t y, const char *s, uint16_t c, uint8_t size){
    for(; *s; s++, x += 6*size)
        ST7735_DrawCharS(x, y, *s, (int16_t)c, (int16_t)c, size);
}
static void TextO(int16_t x, int16_t y, const char *s, uint16_t c, uint16_t b, uint8_t size){
    for(; *s; s++, x += 6*size)
        ST7735_DrawChar(x, y, *s, (int16_t)c, (int16_t)b, size);
}
static void TextShadow(int16_t x, int16_t y, const char *s, uint16_t c,
                       uint16_t shadow, uint8_t size){
    TextT(x + 1, y + 1, s, shadow, size);
    TextT(x, y, s, c, size);
}
static int16_t CenterX(const char *s, uint8_t size){ return (W - TextW(s, size))/2; }

// 7x7 star
static const uint8_t starBits[7] = {0x08,0x1C,0x7F,0x3E,0x1C,0x36,0x63};
static void Star(int16_t x, int16_t y, uint8_t s, uint16_t c){
    for(uint8_t r = 0; r < 7; r++)
        for(uint8_t k = 0; k < 7; k++)
            if(starBits[r] & (0x40 >> k))
                Rect(x + k*s, y + r*s, s, s, c);
}
static void Sparkle(int16_t x, int16_t y, uint16_t c){   // little + glint
    Pixel(x, y, c); Pixel(x-1, y, c); Pixel(x+1, y, c);
    Pixel(x, y-1, c); Pixel(x, y+1, c);
}

// ---------------------------------------------------------------- input
static void Poll(void){
    btnLast = btn;
    btn = ReadButtons();
}

static void Sleep(uint32_t ms){
    uint32_t t0 = Millis();
    while(Millis() - t0 < ms){}
}

// ---------------------------------------------------------------- hot dog
typedef struct {
    int16_t cx, cy, L, sr;          // center, half length, sausage radius
    int16_t x0, x1, yc, amp;        // ketchup band
    int16_t bunTop;
} Dog;

static Dog MakeDog(int16_t cx, int16_t cy, int16_t L){
    Dog d;
    d.cx = cx; d.cy = cy; d.L = L;
    d.sr = L/5 < 4 ? 4 : L/5;
    d.x0 = cx - L + d.sr/2 + 3;
    d.x1 = cx + L - d.sr/2 - 3;
    d.yc = cy - d.sr/3;
    d.amp = d.sr*2/3 < 3 ? 3 : d.sr*2/3;
    d.bunTop = cy - d.sr - 3;
    return d;
}

static void DrawDog(const Dog *d){
    int16_t cx = d->cx, cy = d->cy, L = d->L, sr = d->sr;
    bool big = L > 30;

    // plate
    Ellipse(cx, cy + sr + 8, L + 8, big ? 5 : 3, cPlateDk);
    Ellipse(cx, cy + sr + 7, L + 6, big ? 4 : 2, cPlate);

    // back half of the bun
    RoundRect(cx - L, cy - sr - 3, 2*L, 2*sr + 6, sr + 3, cBunDk);
    RoundRect(cx - L + 1, cy - sr - 2, 2*L - 2, 2*sr + 4, sr + 2, cBun);
    Rect(cx - L + sr, cy - sr - 1, 2*L - 2*sr, 1, cBunHi);

    // sausage, poking out both ends
    int16_t Ls = L + sr/2 + 2;
    RoundRect(cx - Ls, cy - sr, 2*Ls, 2*sr, sr, cSausDk);
    RoundRect(cx - Ls + 1, cy - sr + 1, 2*Ls - 2, 2*sr - 2, sr - 1, cSaus);
    Rect(cx - Ls + sr, cy - sr + 2, 2*Ls - 2*sr, 1, cSausHi);
    if(big){
        Rect(cx - Ls + sr + 4, cy - sr + 3, 2*Ls - 2*sr - 8, 1, cSausHi);
        for(int16_t k = -2; k <= 2; k++){          // grill marks
            int16_t gx = cx + k*(L/3);
            for(int16_t j = 0; j < 4; j++)
                Pixel(gx + j, cy - 2 + j, cSausDk);
        }
    }

    // front half of the bun
    int16_t fh = sr + 6;
    RoundRect(cx - L - 1, cy + 1, 2*L + 2, fh, fh/2, cBunDk);
    RoundRect(cx - L, cy + 2, 2*L, fh - 2, fh/2 - 1, cBun);
    Rect(cx - L + fh/2, cy + 3, 2*L - fh, 1, cBunHi);
    if(big){                                       // toasted speckles
        for(int16_t k = 0; k < 14; k++)
            Pixel(cx - L + 8 + (k*37) % (2*L - 16), cy + 6 + (k*5) % (fh - 6), cBunDk);
    }
}

// Triangle wave, period 1024, range -256..256.
static int32_t Tri(int32_t ph){
    ph %= 1024;
    return ph < 256 ? ph : (ph < 768 ? 512 - ph : ph - 1024);
}

// Point on a pattern, t = 0..1024.
static void PatternXY(uint8_t p, const Dog *d, int16_t t, int16_t *x, int16_t *y){
    int32_t span = d->x1 - d->x0;
    *x = d->x0 + (int16_t)(span*t/1024);
    *y = d->yc;
    switch(p){
    case ART_WAVE:
        *y = d->yc - d->amp*Sin((uint32_t)t*3*64/1024)/127;
        break;
    case ART_ZIGZAG:
        *y = d->yc - (int16_t)(d->amp*Tri((int32_t)t*4)/256);
        break;
    case ART_CROSSHAIR: {          // long line, hop, short cross line
        int16_t mid = (d->x0 + d->x1)/2;
        if(t <= 341){
            *x = d->x0 + (int16_t)(span*t/341);
        }else if(t < 683){
            int32_t u = t - 341;
            *x = d->x1 + (int16_t)((mid - d->x1)*u/342);
            *y = d->yc - (int16_t)(d->amp*u/342);
        }else{
            *x = mid;
            *y = d->yc - d->amp + (int16_t)(2*d->amp*(t - 683)/341);
        }
        break;
    }
    case ART_SWIRL: {              // 4 loop-de-loops
        int32_t b = span*75/1000;
        uint32_t a = (uint32_t)t/4;
        *x -= (int16_t)(b*(127 - Cos(a))/127);
        *y = d->yc - d->amp*Sin(a)/127;
        break;
    }
    case ART_FREE:                 // a hand-drawn looking doodle
        *y = d->yc - d->amp*(Sin((uint32_t)t*2*64/1024) + Sin((uint32_t)t*5*64/1024))/254;
        break;
    default: break;
    }
}

// True while the pattern hops between strokes (no sauce).
static bool PatternTravel(uint8_t p, int16_t t){
    return p == ART_CROSSHAIR && t > 341 && t < 683;
}

// Ketchup pen: interpolates between points so lines are solid.
typedef struct { int16_t x, y; bool down; bool big; } Pen;

#define PATH_MAX 160
static int16_t pathX[PATH_MAX], pathY[PATH_MAX];
static uint16_t pathN;

static void Dab(const Pen *p, int16_t x, int16_t y){
    if(p->big){
        Rect(x - 1, y + 2, 3, 1, cKetchupDk);
        Rect(x - 1, y - 1, 3, 3, cKetchup);
    }else{
        Rect(x, y, 2, 2, cKetchup);
    }
}
static void PenTo(Pen *p, int16_t x, int16_t y){
    if(!p->down){
        Dab(p, x, y);
    }else{
        int16_t dx = x - p->x, dy = y - p->y;
        int16_t n = Abs16(dx) > Abs16(dy) ? Abs16(dx) : Abs16(dy);
        for(int16_t i = 1; i <= n; i++)
            Dab(p, p->x + dx*i/n, p->y + dy*i/n);
    }
    if(p->big && pathN < PATH_MAX &&
       (pathN == 0 || Abs16(x - pathX[pathN-1]) + Abs16(y - pathY[pathN-1]) >= 3)){
        pathX[pathN] = x; pathY[pathN] = y; pathN++;
    }
    p->x = x; p->y = y; p->down = true;
}

static void DrawPattern(uint8_t p, const Dog *d, int16_t from, int16_t to, Pen *pen){
    for(int16_t t = from; t <= to; t += 8){
        int16_t x, y;
        if(PatternTravel(p, t)){
            pen->down = false;
            continue;
        }
        PatternXY(p, d, t, &x, &y);
        PenTo(pen, x, y);
    }
}

// Syringe nozzle above the dog, with a ketchup stream down to the bun.
static int16_t nozX = -1;
static void NozzleErase(const Dog *d, int16_t top){
    if(nozX >= 0)
        Erase(nozX - 4, top - 5, 9, d->bunTop - 1 - (top - 5));
    nozX = -1;
}
static void NozzleDraw(const Dog *d, int16_t top, int16_t x, bool squirt){
    if(x == nozX)
        return;
    NozzleErase(d, top);
    nozX = x;
    Rect(x - 3, top - 5, 7, 2, cGray);           // plunger cap
    Rect(x - 1, top - 3, 2, 3, cGray);           // plunger rod
    Rect(x - 4, top, 9, 14, cGray);              // barrel
    Rect(x - 3, top + 1, 7, 12, cWhite);
    Rect(x - 3, top + 5, 7, 8, cKetchup);        // ketchup inside
    Rect(x - 2, top + 3, 1, 1, cDim);
    Rect(x - 1, top + 14, 3, 4, cGray);          // tip
    if(squirt)
        Rect(x, top + 18, 1, d->bunTop - 1 - (top + 18), cKetchup);
}

// ---------------------------------------------------------------- effects
static void DripWipe(uint16_t color){
    int16_t len[16];
    for(uint8_t i = 0; i < 16; i++) len[i] = -(int16_t)Rand(30);
    bool done = false;
    while(!done){
        done = true;
        for(uint8_t i = 0; i < 16; i++){
            if(len[i] >= H + 4) continue;
            done = false;
            int16_t n = len[i] + 6 + (int16_t)Rand(8);
            int16_t a = len[i] < 0 ? 0 : len[i];
            if(n > 0){
                Rect(i*8, a, 8, n - a, color);
                Circle(i*8 + 4, n, 4, color);
            }
            len[i] = n;
        }
        Sleep(15);
    }
}

static void Flash(uint8_t times){
    for(uint8_t i = 0; i < times; i++){
        ST7735_InvertDisplay(1); Sleep(70);
        ST7735_InvertDisplay(0); Sleep(70);
    }
}

static void Firework(int16_t cx, int16_t cy, uint16_t c, int16_t rmax){
    int16_t prev = -1;
    for(int16_t r = 3; r <= rmax + 4; r += 4){
        if(prev > 0)
            for(uint8_t a = 0; a < 64; a += 4){
                int16_t x = cx + prev*Cos(a)/127, y = cy + prev*Sin(a)/127;
                Erase(x - 1, y - 1, 3, 3);
            }
        if(r <= rmax)
            for(uint8_t a = 0; a < 64; a += 4)
                Sparkle(cx + r*Cos(a)/127, cy + r*Sin(a)/127, r > rmax - 6 ? cWhite : c);
        prev = r <= rmax ? r : -1;
        Sleep(35);
    }
}

static void WaitRelease(void);

// ================================================================ SPLASH
static const uint8_t starPos[][2] = {
    {6,58},{20,66},{118,60},{104,68},{40,62},{90,56},{3,4},{124,6},{60,2},
    {14,52},{112,50},{70,64},{30,56},{98,64}};
#define NSTARS (sizeof(starPos)/sizeof(starPos[0]))

typedef struct { int16_t x, y, phase; } Wisp;

static void Counter(int16_t top){
    Rect(0, top, W, 1, cCounterHi);
    Rect(0, top + 1, W, H - top - 1, cCounter);
}

static void Splash(void){
    Dog d = MakeDog(64, 90, 50);
    FillBg();
    for(uint8_t i = 0; i < NSTARS; i++)
        Pixel(starPos[i][0], starPos[i][1], cGray);
    Counter(113);
    DrawDog(&d);

    // title pops in letter by letter
    const char *t1 = "CONDIMENT", *t2 = "PLOTTER";
    int16_t x1 = CenterX(t1, 2), x2 = CenterX(t2, 2);
    for(uint8_t i = 0; t1[i]; i++){
        char s[2] = {t1[i], 0};
        TextT(x1 + i*12, 10, s, cWhite, 2);
        Sleep(30);
        TextShadow(x1 + i*12, 10, s, cYellow, cOrange, 2);
    }
    for(uint8_t i = 0; t2[i]; i++){
        char s[2] = {t2[i], 0};
        TextShadow(x2 + i*12, 30, s, cRed, cKetchupDk, 2);
        Sleep(40);
    }

    // ketchup signature across the dog
    Pen pen = {0, 0, false, true};
    pathN = 0;
    for(int16_t t = 0; t <= 1024; t += 32){
        int16_t x, y;
        PatternXY(ART_WAVE, &d, t, &x, &y);
        NozzleDraw(&d, 54, x, true);
        DrawPattern(ART_WAVE, &d, t - 24 < 0 ? 0 : t - 24, t, &pen);
        Sleep(20);
    }
    NozzleErase(&d, 54);

    TextO(CenterX("* KETCHUP ARTIST *", 1), 119, "* KETCHUP ARTIST *", cYellow, cCounter, 1);

    // idle loop: steam, twinkles, blinking prompt
    Wisp w[3] = {{44, 72, 0}, {64, 64, 20}, {84, 70, 40}};
    int16_t wx[3] = {-1,-1,-1}, wy[3] = {0,0,0};
    uint32_t frame = 0;
    while(1){
        Poll();
        if(btn & ~btnLast){                         // any new press
            WaitRelease();
            return;
        }

        for(uint8_t i = 0; i < 3; i++){             // steam wisps
            if(wx[i] >= 0) Erase(wx[i], wy[i], 2, 2);
            w[i].y--;
            if(w[i].y < 54) w[i].y = 73;
            w[i].phase += 3;
            wx[i] = w[i].x + 3*Sin(w[i].phase)/127;
            wy[i] = w[i].y;
            Rect(wx[i], wy[i], 2, 2, w[i].y > 62 ? cGray : cDim);
        }
        if((frame & 3) == 0){                       // twinkle
            uint8_t s = Rand(NSTARS);
            bool on = Rand(2);
            int16_t sx = starPos[s][0], sy = starPos[s][1];
            Erase(sx - 1, sy - 1, 3, 3);
            if(on) Sparkle(sx, sy, cWhite); else Pixel(sx, sy, cGray);
        }
        if((frame & 15) == 0){                      // blinking pill
            bool on = (frame & 16) == 0;
            uint16_t pill = on ? cKetchup : cCounter;
            RoundRect(28, 135, 72, 15, 7, pill);
            if(on) TextO(CenterX("PRESS START", 1), 139, "PRESS START", cWhite, pill, 1);
        }
        frame++;
        Sleep(40);
    }
}

// ================================================================ SCREEN OWNER
enum { SCR_NONE, SCR_MENU, SCR_RUN, SCR_FINALE, SCR_STOPPED, SCR_RELOAD };
static uint8_t screen = SCR_NONE;

bool Art_Release(void){
    if(screen == SCR_NONE)
        return false;
    screen = SCR_NONE;
    return true;
}

void Art_Init(uint8_t (*buttons)(void), uint32_t (*millis)(void)){
    ReadButtons = buttons;
    Millis = millis;
    Colors();
    seed ^= Millis();
    Poll(); Poll();
}

void Art_Splash(void){
    Splash();
    screen = SCR_NONE;
}

// ================================================================ MENU
static const char *const names[ART_DESIGN_COUNT] = {
    "STRAIGHT", "ZIGZAG", "WAVE", "CROSSHAIR", "SWIRL", "FREE DRAW"};

// 2 x 3 grid, filled down the left column first so stick down = next.
#define TILE_W 60
#define TILE_H 42
static int16_t TileX(uint8_t i){ return 2 + (i/3)*64; }
static int16_t TileY(uint8_t i){ return 16 + (i%3)*45; }

static void DrawTile(uint8_t i){
    int16_t x = TileX(i), y = TileY(i);
    RoundRect(x, y, TILE_W, TILE_H, 6, cTile);
    Dog d = MakeDog(x + 30, y + 14, 19);
    DrawDog(&d);
    Pen pen = {0, 0, false, false};
    DrawPattern(i, &d, 0, 1024, &pen);
    if(i == ART_FREE){                            // a little joystick
        Rect(x + 49, y + 3, 2, 6, cGray);
        Circle(x + 50, y + 3, 2, cRed);
    }
    TextO(x + (TILE_W - TextW(names[i], 1))/2, y + 32, names[i], cWhite, cTile, 1);
}

static void Gauge(int8_t level){                  // sauce left, under the header
    if(level < 0){
        Erase(4, 12, 120, 2);
        return;
    }
    int16_t w = (int16_t)(120*level/100);
    Rect(4, 12, w, 2, level <= 15 ? cRed : cKetchup);
    Rect(4 + w, 12, 120 - w, 2, cDim);
}

static bool menuNoWipe;

static void SelFrame(uint8_t i, uint16_t c, bool on){
    int16_t x = TileX(i) - 2, y = TileY(i) - 2;
    if(on) Frame(x, y, TILE_W + 4, TILE_H + 4, 2, c);
    else   EraseFrame(x, y, TILE_W + 4, TILE_H + 4, 2);
}

void Art_DesignMenu(uint8_t design, int8_t level){
    static uint8_t shown = 0xFF, pulse;
    static int8_t levelShown;
    static uint32_t tick;
    if(design >= ART_DESIGN_COUNT)
        return;
    if(screen != SCR_MENU){
        if(!menuNoWipe)
            DripWipe(cMustard);
        menuNoWipe = false;
        FillBg();
        levelShown = -2;
        TextShadow(CenterX("PICK YOUR SAUCE", 1), 4, "PICK YOUR SAUCE",
                   cYellow, cKetchupDk, 1);
        for(uint8_t i = 0; i < ART_DESIGN_COUNT; i++)
            DrawTile(i);
        TextT(CenterX("L RELOAD R GO C SETUP", 1), 152, "L RELOAD R GO C SETUP", cGray, 1);
        TextT(116, 4, "\x18", cGray, 1);         // stick up/down picks
        TextT(4, 4, "\x19", cGray, 1);
        screen = SCR_MENU;
        shown = 0xFF;
    }
    if(level != levelShown){
        Gauge(level);
        levelShown = level;
    }
    if(design != shown){
        if(shown < ART_DESIGN_COUNT)
            SelFrame(shown, 0, false);
        shown = design;
        tick = Millis() - 1000;
    }
    if(Millis() - tick >= 120){                  // pulsing red/orange/yellow frame
        static const uint8_t seq[] = {0, 1, 2, 1};
        const uint16_t c[3] = {cRed, cOrange, cYellow};
        tick = Millis();
        SelFrame(shown, c[seq[pulse++ & 3]], true);
    }
}

void Art_Toast(const char *msg){
    RoundRect(6, 58, 116, 40, 7, cWhite);
    RoundRect(8, 60, 112, 36, 6, cKetchupDk);
    TextShadow(CenterX("HOLD UP!", 1), 66, "HOLD UP!", cWhite, cBlack, 1);
    TextT(CenterX(msg, 1), 80, msg, cYellow, 1);
    Sleep(1300);
    if(screen == SCR_MENU){                       // repaint the menu, no wipe
        screen = SCR_NONE;
        menuNoWipe = true;
    }
}

// ================================================================ RUN
#define NOZ_TOP 48

static bool SleepOrStop(uint32_t ms){
    uint32_t t0 = Millis();
    while(Millis() - t0 < ms){
        Poll();
        if(btn & ART_BTN_CENTER)
            return false;
    }
    return true;
}

static bool Countdown(void){
    static const char *const nums[] = {"3", "2", "1"};
    const uint16_t col[3] = {cRed, cOrange, cYellow};
    for(uint8_t i = 0; i < 3; i++){
        Circle(64, 58, 21, cWhite);
        Circle(64, 58, 19, col[i]);
        TextT(53, 43, nums[i], cBlack, 4);  // drop shadow
        TextT(52, 42, nums[i], cWhite, 4);
        bool ok = SleepOrStop(650);
        Erase(42, 36, 45, 45);
        if(!ok) return false;
    }
    TextShadow(CenterX("GO!", 3), 46, "GO!", cGreen, cBlack, 3);
    for(uint8_t a = 0; a < 64; a += 8)
        for(int16_t r = 22; r <= 26; r += 2)
            Pixel(64 + r*Cos(a)/127, 58 + r*Sin(a)/127, cYellow);
    bool ok = SleepOrStop(450);
    Erase(20, 32, 88, 53);
    return ok;
}

static int16_t barShown = -1;
static void Bar(int16_t permille, uint16_t c){
    if(permille < 0){ barShown = -1; return; }     // reset
    int16_t w = (int16_t)(104L*permille/1000);
    if(barShown < 0){
        RoundRect(10, 128, 108, 10, 4, cWhite);
        RoundRect(11, 129, 106, 8, 3, cCounter);
        barShown = 0;
    }
    if(w > barShown) Rect(12 + barShown, 130, w - barShown, 6, c);
    if(w < barShown) Rect(12 + w, 130, barShown - w, 6, cCounter);
    barShown = w;
}

static void Status(const char *s, uint16_t c){
    char line[22];
    int16_t n = (int16_t)strlen(s), pad = (21 - n)/2;
    memset(line, ' ', 21);
    memcpy(line + pad, s, n);
    line[21] = 0;
    TextO(1, 150, line, c, cCounter, 1);
}

static void Percent(int16_t v){
    char s[8];
    s[0] = v >= 100 ? '1' : ' ';
    s[1] = v >= 10 ? '0' + (v/10) % 10 : ' ';
    s[2] = '0' + v % 10;
    s[3] = '%'; s[4] = 0;
    TextO(CenterX(s, 1), 140, s, cWhite, cCounter, 1);
}

static Dog runDog;
static Pen runPen;
static uint8_t runDesign;
static bool runSquirt;
static int16_t runDrawn, runPct, runMsg;
static uint32_t runPhase, runLast;

static void RunScreen(const char *header){
    runDog = MakeDog(64, 98, 54);
    FillBg();
    Counter(122);
    DrawDog(&runDog);
    TextShadow(CenterX(header, 1), 3, header, cYellow, cKetchupDk, 1);
    TextShadow(CenterX(names[runDesign], 2), 14, names[runDesign], cWhite, cRibbon, 2);
}

bool Art_RunBegin(uint8_t design, bool dispensing){
    runDesign = design < ART_DESIGN_COUNT ? design : 0;
    runSquirt = dispensing;
    DripWipe(cKetchup);
    RunScreen(dispensing ? "NOW SERVING" : "DRY RUN");
    Bar(-1, 0);
    Bar(0, cKetchup);
    Percent(0);
    Status("GET READY...", cGray);
    screen = SCR_RUN;
    Poll(); Poll();
    if(!Countdown())
        return false;
    runPen = (Pen){0, 0, false, true};
    pathN = 0;
    nozX = -1;
    runDrawn = -8;
    runPct = -1;
    runMsg = -1;
    runPhase = 0xFFFFFFFFu;
    runLast = Millis();
    if(runDesign == ART_FREE){
        runDrawn = 1024;                          // nothing pre-planned to draw
        runPct = -1;
        Status("STEER THE SAUCE!", cYellow);
        TextT(CenterX("R DONE  C STOP", 1), 34, "R DONE  C STOP", cGray, 1);
    }else{
        Status("MOVING TO START", cGray);
    }
    return true;
}

void Art_FreeTick(int16_t along, int16_t across, bool squirt, int8_t level){
    static bool lastSquirt;
    static int8_t lastLevel;
    if(screen != SCR_RUN || runDesign != ART_FREE)
        return;
    uint32_t now = Millis();
    if(now - runLast < 30)
        return;
    runLast = now;
    const Dog *d = &runDog;
    int32_t x = d->x0 + (int32_t)(d->x1 - d->x0)*along/1000;
    int32_t y = d->yc - (int32_t)d->amp*across/1000;
    if(x < d->x0 - 4) x = d->x0 - 4;
    if(x > d->x1 + 4) x = d->x1 + 4;
    if(y < d->yc - d->amp - 3) y = d->yc - d->amp - 3;
    if(y > d->yc + d->amp + 3) y = d->yc + d->amp + 3;
    if(squirt)
        PenTo(&runPen, (int16_t)x, (int16_t)y);
    else
        runPen.down = false;                      // lift: next stroke starts fresh
    if(squirt != lastSquirt || runPct < 0)
        nozX = -1;                                // redraw the stream on/off
    NozzleDraw(d, NOZ_TOP, (int16_t)x, squirt);
    if(runPct < 0 || squirt != lastSquirt || level != lastLevel){
        if(level >= 0){
            Bar((int16_t)(level*10), level <= 15 ? cRed : cKetchup);
            Percent(level);
        }
        Status(level == 0 ? "OUT OF SAUCE!" : squirt ? "SQUEEZING..." : "STEER THE SAUCE!",
               level == 0 ? cRed : cYellow);
        lastSquirt = squirt;
        lastLevel = level;
        runPct = 0;
    }
}

static void RunFinishDrawing(void){
    if(runDrawn < 1024){
        DrawPattern(runDesign, &runDog, runDrawn + 8 < 0 ? 0 : runDrawn + 8, 1024, &runPen);
        runDrawn = 1024;
    }
    NozzleErase(&runDog, NOZ_TOP);
    Bar(1000, cKetchup);
    Percent(100);
}

// Called between motor steps. Each call does a small, bounded amount of
// drawing (a few ketchup dabs, the nozzle, the bar).
static void ReloadTick(uint32_t step, uint32_t total);

void Art_RunTick(uint32_t phase, uint32_t segments, uint32_t step, uint32_t total){
    if(screen == SCR_RELOAD){
        ReloadTick(step, total);
        return;
    }
    if(screen != SCR_RUN || segments == 0 || total == 0)
        return;
    uint32_t now = Millis();
    bool changed = phase != runPhase;
    if(!changed && now - runLast < 30)
        return;
    runLast = now;
    runPhase = phase;

    if(phase == 0)
        return;                                  // still moving to the start
    if(phase > segments){                        // heading back to center
        if(changed){
            RunFinishDrawing();
            Status("HEADING HOME", cGreen);
        }
        return;
    }

    int32_t t = (int32_t)((((uint64_t)(phase - 1) << 10) +
                           ((uint64_t)step << 10) / total) / segments);
    if(t > 1024) t = 1024;
    int16_t target = (int16_t)(t - t % 8);
    if(target > runDrawn + 48) target = runDrawn + 48;   // bounded work per call
    if(target > runDrawn){
        DrawPattern(runDesign, &runDog, runDrawn + 8 < 0 ? 0 : runDrawn + 8, target, &runPen);
        runDrawn = target;
    }
    int16_t x, y;
    PatternXY(runDesign, &runDog, runDrawn < 0 ? 0 : runDrawn, &x, &y);
    NozzleDraw(&runDog, NOZ_TOP, x, runSquirt && !PatternTravel(runDesign, runDrawn));

    int16_t pct = (int16_t)(runDrawn < 0 ? 0 : (int32_t)runDrawn*100/1024);
    if(pct != runPct){
        Bar((int16_t)((int32_t)runDrawn*1000/1024), cKetchup);
        Percent(pct);
        runPct = pct;
    }
    static const char *const msg[] = {"SQUEEZING...", "SAUCING UP!", "STEADY HANDS",
                                      "ALMOST THERE"};
    int16_t m = pct/25 > 3 ? 3 : pct/25;
    if(m != runMsg){
        Status(runSquirt ? msg[m] : "DRY RUN - NO SAUCE", cYellow);
        runMsg = m;
    }
}

// ================================================================ FINALE
typedef struct { int16_t x, y, vx; uint16_t c; } Bit;

static void Ribbon(void){
    Erase(0, 0, W, 34);
    Rect(0, 10, 12, 20, cRibbonDk);   Rect(116, 10, 12, 20, cRibbonDk);
    for(int16_t k = 0; k < 6; k++){   // notched tails
        Erase(0, 20 - k, 6 - k, 1);   Erase(0, 20 + k, 6 - k, 1);
        Erase(122 + k, 20 - k, 6 - k, 1); Erase(122 + k, 20 + k, 6 - k, 1);
    }
    RoundRect(6, 4, 116, 22, 3, cRibbon);
    Rect(6, 6, 116, 1, cRed);
}

static void WaitRelease(void){
    Sleep(30);
    while(1){
        Poll();
        if(!btn) return;
        Sleep(10);
    }
}

void Art_RunEnd(void){
    if(screen != SCR_RUN)
        return;
    const Dog *d = &runDog;
    RunFinishDrawing();
    int16_t skyTop = 34, skyBot = d->bunTop - 2;

    Flash(2);
    Ribbon();
    TextO(CenterX("ORDER UP!", 2), 8, "ORDER UP!", cWhite, cRibbon, 2);
    Firework(32, 54, cYellow, 18);
    Firework(96, 50, cCyan, 18);
    Firework(64, 58, cPink, 22);
    for(uint16_t i = 0; i < pathN; i += 5)          // ketchup glisten
        Pixel(pathX[i], pathY[i] - 1, cWhite);
    Rect(0, 123, W, H - 123, cCounter);
    for(uint8_t s = 0; s < 5; s++){                  // 5-star rating
        Star(10 + s*22, 125, 2, cYellow);
        Sparkle(10 + s*22 + 14, 126, cWhite);
        Sleep(140);
    }
    TextO(CenterX("BON APPETIT!", 1), 142, "BON APPETIT!", cWhite, cCounter, 1);
    screen = SCR_FINALE;

    Bit b[14];
    for(uint8_t i = 0; i < 14; i++){
        b[i].x = Rand(W - 2); b[i].y = skyTop + Rand(skyBot - skyTop - 2);
        b[i].vx = (int16_t)Rand(3) - 1; b[i].c = rainbow[Rand(7)];
    }
    uint16_t shine = 0;
    uint32_t frame = 0;
    Poll(); Poll();
    while(1){
        Poll();
        if(btn & ~btnLast){                          // any new press
            WaitRelease();
            return;
        }
        for(uint8_t i = 0; i < 14; i++){            // confetti
            Erase(b[i].x, b[i].y, 2, 2);
            b[i].y += 1 + (i & 1);
            b[i].x += b[i].vx;
            if(b[i].x < 0) b[i].x = W - 2;
            if(b[i].x > W - 2) b[i].x = 0;
            if(b[i].y > skyBot - 2){ b[i].y = skyTop; b[i].c = rainbow[Rand(7)]; }
            Rect(b[i].x, b[i].y, 2, 2, b[i].c);
        }
        if((frame & 3) == 0){                        // rainbow title
            const char *s = "ORDER UP!";
            int16_t x = CenterX(s, 2);
            for(uint8_t k = 0; s[k]; k++)
                ST7735_DrawChar(x + k*12, 8, s[k],
                    (int16_t)rainbow[(k + (frame >> 2)) & 7], (int16_t)cRibbon, 2);
        }
        if(pathN > 1){                               // shine runs along the ketchup
            Pixel(pathX[shine], pathY[shine] - 1, shine % 5 ? cKetchup : cWhite);
            Pixel(pathX[shine], pathY[shine], cKetchup);
            shine = (shine + 1) % pathN;
            Pixel(pathX[shine], pathY[shine] - 1, cWhite);
            Pixel(pathX[shine], pathY[shine], cWhite);
        }
        if((frame & 15) == 0){
            bool on = (frame & 16) == 0;
            TextO(CenterX("ANY BUTTON = MENU", 1), 152, "ANY BUTTON = MENU",
                  on ? cYellow : cCounter, cCounter, 1);
        }
        frame++;
        Sleep(40);
    }
}

// ================================================================ RELOAD
// Big syringe: barrel inside x 48..80, y 70..128. The plunger head rises
// from the bottom (empty) to the top (full) and ketchup fills in below it.
#define BAR_L 48
#define BAR_W 33
#define BAR_TOP 70
#define BAR_BOT 128
#define HEAD_EMPTY (BAR_BOT - 3)
#define HEAD_FULL BAR_TOP
static int16_t headY;
static uint32_t reloadLast;
static uint16_t cGlass;

static void DrawPlunger(int16_t head){          // rod + thumb cap above the head
    Rect(61, head - 40, 7, 40, cGray);
    Rect(52, head - 44, 25, 4, cWhite);
    Rect(52, head - 41, 25, 1, cDim);
}

static void ReloadHead(int16_t head){
    if(head >= headY)
        return;
    for(int16_t y = headY - 44; y < headY - 40; y++){   // old thumb cap
        if(y >= BAR_TOP) Rect(52, y, 25, 1, cGlass);
        else             Erase(52, y, 25, 1);
    }
    for(int16_t y = head; y < headY + 4 && y <= BAR_BOT; y++)
        Rect(BAR_L, y, BAR_W, 1, y < head + 4 ? cDim : cKetchup);
    // rod: the part above the barrel sits on the sky, inside on the glass
    DrawPlunger(head);
    Rect(38, BAR_TOP - 4, 53, 3, cGray);         // flange stays in front
    Rect(61, BAR_TOP - 4, 7, 3, cGray);
    headY = head;
}

void Art_ReloadBegin(void){
    cGlass = C(215, 225, 235);
    FillBg();
    Counter(142);
    TextShadow(CenterX("RELOADING", 2), 4, "RELOADING", cYellow, cKetchupDk, 2);
    Rect(BAR_L - 2, BAR_TOP - 1, BAR_W + 4, BAR_BOT - BAR_TOP + 4, cGray);  // barrel
    Rect(BAR_L, BAR_TOP, BAR_W, BAR_BOT - BAR_TOP + 1, cGlass);
    for(int16_t y = BAR_TOP + 8; y < BAR_BOT; y += 10)                     // marks
        Rect(BAR_L + BAR_W - 6, y, 5, 1, cDim);
    Rect(61, BAR_BOT + 3, 7, 4, cGray);                                    // tip
    Rect(63, BAR_BOT + 7, 3, 4, cGray);
    Rect(BAR_L, HEAD_EMPTY, BAR_W, 4, cDim);
    DrawPlunger(HEAD_EMPTY);
    Rect(38, BAR_TOP - 4, 53, 3, cGray);
    headY = HEAD_EMPTY;
    Percent(0);
    Status("SLURPING UP SAUCE", cYellow);
    reloadLast = Millis();
    screen = SCR_RELOAD;
}

static void ReloadTick(uint32_t step, uint32_t total){
    if(total == 0 || Millis() - reloadLast < 30)
        return;
    reloadLast = Millis();
    int16_t head = HEAD_EMPTY -
        (int16_t)((int32_t)(HEAD_EMPTY - HEAD_FULL) * (int32_t)step / (int32_t)total);
    ReloadHead(head);
    Percent((int16_t)((uint64_t)step*100/total));
}

void Art_ReloadEnd(void){
    if(screen != SCR_RELOAD)
        Art_ReloadBegin();
    ReloadHead(HEAD_FULL);
    Percent(100);
    Flash(1);
    Status("LOCKED & LOADED!", cGreen);
    for(uint8_t k = 0; k < 6; k++){
        Sparkle(30 + Rand(70), 40 + Rand(80), k & 1 ? cWhite : cYellow);
        Sleep(120);
    }
    Sleep(400);
}

// ================================================================ STOPPED
void Art_Stopped(void){
    if(screen == SCR_STOPPED)
        return;
    if(screen == SCR_RUN){
        NozzleErase(&runDog, NOZ_TOP);
        Erase(0, 34, W, runDog.bunTop - 2 - 34);
    }else{
        runDesign = 0;
        runDog = MakeDog(64, 98, 54);
        FillBg();
        Counter(122);
        DrawDog(&runDog);
    }
    RoundRect(14, 42, 100, 28, 4, cWhite);
    RoundRect(16, 44, 96, 24, 3, cRibbon);
    TextO(CenterX("STOPPED", 2), 49, "STOPPED", cWhite, cRibbon, 2);
    Rect(0, 123, W, H - 123, cCounter);
    TextO(CenterX("MOTION STOPPED", 1), 132, "MOTION STOPPED", cWhite, cCounter, 1);
    TextO(CenterX("ANY BUTTON = RESUME", 1), 146, "ANY BUTTON = RESUME", cYellow, cCounter, 1);
    screen = SCR_STOPPED;
}
