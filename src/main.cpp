// Luopan Qi — 聚气罗盘. Tilt the board so the cinnabar needle points into the
// glowing auspicious sector; hold steady to gather qi and lock it in.
// Partial refresh: the ornate rings are drawn once per round; every frame only
// the inner disc (taiji + needle + gauges) is repainted. No full-screen clear.
#include "unihiker_k10.h"
#include "asr.h"
#include <Preferences.h>
#include <math.h>

UNIHIKER_K10 k10;
Music        music;
ASR          asr;
Preferences  prefs;
uint8_t      screen_dir = 2;

// ---- tunables (calibrate live) ----
#define TILT_SENS 1.0f
#define TILT_INV  1
// -----------------------------------

const int CX = 120, CY = 146;
const int R_OUT = 110, R_TICK_IN = 98, R_RING2 = 96, R_BAND_OUT = 94;
const int R_TRI = 72, R_BAND_IN = 50, R_IN = 46;
const int R_NEEDLE = 42, R_TAI = 18;
const int LUO_BB = 226;                 // luopan bounding box side

// feng-shui palette
const uint32_t BG    = 0x080604;        // ink near-black
const uint32_t GOLD  = 0xD4AF37;
const uint32_t GOLD2 = 0x8A6E1E;        // dim gold
const uint32_t CINNA = 0xE0392B;        // cinnabar red
const uint32_t JADE  = 0x2FBF8F;
const uint32_t CREAM = 0xF5ECD2;
const uint32_t INK   = 0x141414;
const uint32_t DISC  = 0x120D08;        // inner disc fill

// 8 trigrams, bit0=top line (1 solid / 0 broken)
const uint8_t TRIGRAM[8] = {0b111,0b011,0b101,0b001,0b110,0b010,0b100,0b000};

enum State { PLAYING, GAMEOVER };
State    state;
int      lives, score, level;
uint32_t hiScore;
int      targetIdx;                     // lucky direction (0..7)
float    halfWindowDeg, chargeMs, needDeg;
unsigned long roundDeadline, lastFrame;
bool     prevA;

// ===== math =====
float deg2rad(float d) { return d * 0.017453293f; }
// screen angle: 0 = up (north), clockwise positive
void polar(float deg, float r, int& x, int& y) {
    float a = deg2rad(deg);
    x = CX + (int)(r * sinf(a));
    y = CY - (int)(r * cosf(a));
}
float wrap180(float d) { while (d > 180) d -= 360; while (d < -180) d += 360; return d; }

// ===== primitives =====
void fillTriangle(int x0,int y0,int x1,int y1,int x2,int y2,uint32_t c){
    if(y0>y1){int t;t=y0;y0=y1;y1=t;t=x0;x0=x1;x1=t;}
    if(y0>y2){int t;t=y0;y0=y2;y2=t;t=x0;x0=x2;x2=t;}
    if(y1>y2){int t;t=y1;y1=y2;y2=t;t=x1;x1=x2;x2=t;}
    for(int y=y0;y<=y2;y++){
        int xa=x0+(x2-x0)*(y-y0)/((y2-y0)==0?1:(y2-y0));
        int xb=(y<y1)?x0+(x1-x0)*(y-y0)/((y1-y0)==0?1:(y1-y0))
                     :x1+(x2-x1)*(y-y1)/((y2-y1)==0?1:(y2-y1));
        k10.canvas->canvasLine(xa,y,xb,y,c);
    }
}
// thick ring arc from a0 to a1 (deg), radius r
void drawArc(float r, float a0, float a1, uint32_t c, int w) {
    k10.canvas->canvasSetLineWidth(w);
    int px, py; polar(a0, r, px, py);
    for (float a = a0 + 6; a <= a1; a += 6) {
        int x, y; polar(a, r, x, y);
        k10.canvas->canvasLine(px, py, x, y, c);
        px = x; py = y;
    }
}
// filled wedge from R_BAND_IN..R_BAND_OUT spanning [a0,a1]
void drawWedge(float a0, float a1, uint32_t c) {
    for (float a = a0; a <= a1; a += 2.0f) {
        int x1,y1,x2,y2;
        polar(a, R_BAND_IN, x1, y1);
        polar(a, R_BAND_OUT, x2, y2);
        k10.canvas->canvasSetLineWidth(4);
        k10.canvas->canvasLine(x1, y1, x2, y2, c);
    }
}

void drawTrigram(float dirDeg, uint8_t bits, uint32_t c) {
    int tx, ty; polar(dirDeg, R_TRI, tx, ty);
    k10.canvas->canvasSetLineWidth(3);
    for (int row = 0; row < 3; row++) {
        int by = ty - 6 + row * 6;
        bool solid = (bits >> (2 - row)) & 1;
        if (solid) {
            k10.canvas->canvasLine(tx - 9, by, tx + 9, by, c);
        } else {
            k10.canvas->canvasLine(tx - 9, by, tx - 3, by, c);
            k10.canvas->canvasLine(tx + 3, by, tx + 9, by, c);
        }
    }
}

void drawTaiji(int cx, int cy, int R) {
    k10.canvas->canvasCircle(cx, cy, R, CREAM, CREAM, true);     // whole cream
    for (int dy = -R; dy <= R; dy++) {                           // left half ink
        int hw = (int)sqrtf((float)(R * R - dy * dy));
        k10.canvas->canvasLine(cx - hw, cy + dy, cx, cy + dy, INK);
    }
    k10.canvas->canvasCircle(cx, cy - R / 2, R / 2, CREAM, CREAM, true);  // cream head
    k10.canvas->canvasCircle(cx, cy + R / 2, R / 2, INK,   INK,   true);  // ink head
    k10.canvas->canvasCircle(cx, cy - R / 2, R / 6, INK,   INK,   true);  // eyes
    k10.canvas->canvasCircle(cx, cy + R / 2, R / 6, CREAM, CREAM, true);
}

// ===== layers =====
void drawLuopanStatic() {
    k10.canvas->clearLocalCanvas(CX - LUO_BB/2, CY - LUO_BB/2, LUO_BB, LUO_BB);

    float center = targetIdx * 45.0f;
    drawWedge(center - halfWindowDeg, center + halfWindowDeg, JADE);     // lucky sector

    k10.canvas->canvasSetLineWidth(3);
    k10.canvas->canvasCircle(CX, CY, R_OUT,  GOLD,  BG, false);
    k10.canvas->canvasSetLineWidth(2);
    k10.canvas->canvasCircle(CX, CY, R_RING2, GOLD2, BG, false);
    k10.canvas->canvasCircle(CX, CY, R_BAND_IN, GOLD2, BG, false);

    for (int i = 0; i < 24; i++) {                                       // 24 mountains
        int x1,y1,x2,y2;
        bool major = (i % 3 == 0);
        polar(i * 15.0f, major ? R_TICK_IN - 4 : R_TICK_IN, x1, y1);
        polar(i * 15.0f, R_OUT, x2, y2);
        k10.canvas->canvasSetLineWidth(major ? 3 : 1);
        k10.canvas->canvasLine(x1, y1, x2, y2, major ? GOLD : GOLD2);
    }

    for (int i = 0; i < 8; i++)                                          // 8 trigrams
        drawTrigram(i * 45.0f, TRIGRAM[i], i == targetIdx ? CINNA : GOLD);

    k10.canvas->canvasSetLineWidth(2);
    k10.canvas->canvasCircle(CX, CY, R_IN, GOLD, DISC, true);            // inner disc base
}

void drawInner() {
    // repaint inner disc (covers previous needle/gauges) — partial refresh
    k10.canvas->canvasCircle(CX, CY, R_IN, GOLD, DISC, true);

    float chargeFrac = chargeMs / 1200.0f; if (chargeFrac > 1) chargeFrac = 1;
    long rem = (long)(roundDeadline - millis()); if (rem < 0) rem = 0;
    float timeFrac = (float)rem / (level >= 1 ? (8000.0f - (level-1)*600.0f) : 8000.0f);
    if (timeFrac > 1) timeFrac = 1;

    if (timeFrac > 0)   drawArc(R_NEEDLE - 1, -180 + (1-timeFrac)*360, 180, CINNA, 3);
    if (chargeFrac > 0) drawArc(R_TAI + 8,    -180, -180 + chargeFrac*360, JADE, 4);

    // needle (cinnabar tip / cream tail), pivots at center
    float a = deg2rad(needDeg);
    float dx = sinf(a), dy = -cosf(a);
    float px = -dy, py = dx;                  // perpendicular
    int tipX = CX + (int)(dx * R_NEEDLE),  tipY = CY + (int)(dy * R_NEEDLE);
    int talX = CX - (int)(dx * (R_TAI - 2)), talY = CY - (int)(dy * (R_TAI - 2));
    int b1x = CX + (int)(px * 5), b1y = CY + (int)(py * 5);
    int b2x = CX - (int)(px * 5), b2y = CY - (int)(py * 5);
    fillTriangle(tipX, tipY, b1x, b1y, b2x, b2y, CINNA);
    fillTriangle(talX, talY, b1x, b1y, b2x, b2y, CREAM);
    k10.canvas->canvasCircle(CX, CY, 4, GOLD, GOLD2, true);

    drawTaiji(CX, CY, R_TAI);
}

void drawStatus() {
    k10.canvas->canvasText("聚气罗盘", 28, 284, GOLD,
                           k10.canvas->eCNAndENFont16, 60, true);
    k10.canvas->canvasText((String("Lv") + level + "   Score " + score + "   Best " + (int)hiScore).c_str(),
                           18, 302, CREAM, k10.canvas->eCNAndENFont16, 60, true);
}

void showLivesLEDs() {
    for (int i = 0; i < 3; i++) k10.rgb->write(i, i < lives ? JADE : 0x000000);
}

void newRound(bool keepScore) {
    level = score / 3 + 1;
    halfWindowDeg = 24.0f - (level - 1) * 2.0f; if (halfWindowDeg < 11) halfWindowDeg = 11;
    targetIdx = random(0, 8);
    chargeMs = 0;
    float rt = 8000.0f - (level - 1) * 600.0f; if (rt < 3500) rt = 3500;
    roundDeadline = millis() + (unsigned long)rt;
    drawLuopanStatic();
    drawStatus();
}

void resetGame() {
    lives = 3; score = 0;
    state = PLAYING;
    showLivesLEDs();
    newRound(false);
}

void setup() {
    k10.begin();
    k10.initScreen(screen_dir);
    k10.creatCanvas();
    k10.setScreenBackground(BG);
    k10.rgb->brightness(6);
    prefs.begin("luopan", false);
    hiScore = prefs.getUInt("hi", 0);
    asr.setAsrSpeed(2);              // init TTS
    randomSeed(esp_random());
    prevA = false;
    lastFrame = millis();
    resetGame();
}

void onLock() {
    score++;
    music.playTone(990, 700);
    k10.rgb->write(-1, GOLD);
    if ((uint32_t)score > hiScore) { hiScore = score; prefs.putUInt("hi", hiScore); }
    newRound(true);
    showLivesLEDs();
}

void onTimeout() {
    lives--;
    music.playTone(160, 1500);
    showLivesLEDs();
    if (lives <= 0) {
        state = GAMEOVER;
        k10.canvas->canvasClear();
        k10.canvas->canvasText("气数已尽", 60, 120, CINNA, k10.canvas->eCNAndENFont24, 40, true);
        k10.canvas->canvasText((String("Score ") + score).c_str(), 70, 165, CREAM, k10.canvas->eCNAndENFont16, 40, true);
        k10.canvas->canvasText((String("Best  ") + (int)hiScore).c_str(), 70, 188, GOLD, k10.canvas->eCNAndENFont16, 40, true);
        k10.canvas->canvasText("Press A", 78, 230, JADE, k10.canvas->eCNAndENFont16, 40, true);
        k10.canvas->updateCanvas();
        asr.speak("气数已尽");
    } else {
        newRound(true);
    }
}

void loop() {
    unsigned long now = millis();
    float dt = now - lastFrame; lastFrame = now;
    bool a = k10.buttonA->isPressed();
    bool aEdge = a && !prevA; prevA = a;

    if (state == GAMEOVER) {
        if (aEdge) resetGame();
        delay(30);
        return;
    }

    // tilt -> needle direction
    int ax = k10.getAccelerometerX(), ay = k10.getAccelerometerY();
    float target = atan2f(TILT_INV * ax * TILT_SENS, -ay) * 57.29578f;  // deg, 0=up
    needDeg += wrap180(target - needDeg) * 0.35f;                        // smooth

    // gather qi when aimed at lucky sector
    float diff = fabsf(wrap180(needDeg - targetIdx * 45.0f));
    if (diff <= halfWindowDeg) {
        chargeMs += dt;
        if (chargeMs >= 1200) onLock();
    } else {
        chargeMs -= dt * 0.8f; if (chargeMs < 0) chargeMs = 0;
    }

    if (state == PLAYING && now > roundDeadline) onTimeout();

    if (state == PLAYING) { drawInner(); k10.canvas->updateCanvas(); }
    delay(20);
}
