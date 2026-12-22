/* SPDX-License-Identifier: MIT */
/* NESTALGIA: the 2A03's two pulses, triangle and noise.
 *   keys / MIDI ch 1   what KEYS says: POLY (pulse 1, pulse 2, triangle share the keys), PULSE, TRI, NOISE, UNI, DRUM
 *   MIDI ch 2, 3, 4, 5 pulse 2, triangle, noise, the DMC's samples (with KEYS on PULSE: the chip's channels on ch 1..5)
 *   PRESETS            a sound; the knobs then change it
 *   KNOB1 duty, KNOB2 KEYS, KNOB3 detune (UNI), KNOB4 level (CC 74 71 73 72 the same)
 *   ALGORITHM the arp's chord, SELECT sweep, on every page
 *   ENV                a page (a cartridge): KNOB1..4 attack, decay, sustain, release; ENV again: back
 *   ARP                a page: KNOB1..4 the arp's chord, rate, sweep, order
 *   LFO                a page: KNOB1..4 the vibrato's depth, rate, delay, and how the duty moves
 *   FX                 a page: KNOB1..4 pulse 2's own duty, the echo, the glide, the DMC's level */
#include "hb_module.h"
#include "nes_engine.h"

static const hb_host_t *H;

static const struct { const char *name; int8_t p[NES_NPARAM]; } PRESET[] = {
    /*               duty decay keys     vib arp      sweep att sus rel rate det lvl vrate vdel order pwm          duty2 dac echo glide start */
    /* synth */
    {"SQUARE LEAD", {2, 0, NES_POLY,     0, 0,           0, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    {"THIN LEAD",   {0, 0, NES_POLY,     5, 0,           0, 0, 0, 0, 2,  4, 15, 6, 4, 0, 0}},
    {"PWM LEAD",    {0, 0, NES_POLY,     0, 0,           0, 0, 0, 0, 2,  4, 15, 3, 0, 0, 1}},
    {"ECHO LEAD",   {1, 0, NES_PULSE,    4, 0,           0, 0, 0, 0, 2,  4, 15, 6, 6, 0, 0,            0, 0, 5, 0}},
    {"VOICED LEAD", {2, 0, NES_PULSE,    3, 0,           0, 0, 0, 0, 2,  4, 15, 6, 6, 0, NES_PWM_RISE, 0, 0, 0, 0}},
    {"GLIDE LEAD",  {0, 0, NES_PULSE,    3, 0,           0, 0, 0, 0, 2,  4, 15, 6, 6, 0, 0,            0, 0, 0, 8}},
    {"HOLLOW",      {1, 5, NES_POLY,     0, 0,           0, 0, 4, 10, 2, 4, 15, 6, 0, 0, 0}},
    {"PLUCK",       {1, 12, NES_POLY,    0, 0,           0, 0, 3, 9, 2,  4, 15, 6, 0, 0, 0}},
    {"BELL",        {0, 10, NES_PULSE,   0, 0,           0, 0, 0, 8, 2,  4, 15, 6, 0, 0, 0,            0, 0, 4, 0}},
    {"BRASS",       {1, 4, NES_POLY,     4, 0,           0, 4, 10, 4, 2, 4, 15, 6, 8, 0, NES_PWM_RISE, 0, 0, 0, 0}},
    {"FAT UNISON",  {2, 0, NES_UNI,      3, 0,           0, 0, 0, 0, 2,  5, 15, 5, 3, 0, 0}},
    {"SOFT PAD",    {2, 0, NES_UNI,      4, 0,           0, 10, 0, 9, 2, 8, 15, 4, 6, 0, 0}},
    {"ARP MAJOR",   {1, 0, NES_PULSE,    0, NES_ARP_MAJ, 0, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    {"ARP MINOR",   {1, 0, NES_PULSE,    0, NES_ARP_MIN, 0, 0, 0, 0, 2,  4, 15, 6, 0, 2, 0}},
    {"FAST ARP",    {0, 0, NES_PULSE,    0, NES_ARP_MAJ, 0, 0, 0, 0, 1,  4, 15, 6, 0, 0, 0}},
    {"OCTAVE ARP",  {0, 8, NES_PULSE,    0, NES_ARP_OCT, 0, 0, 0, 0, 3,  4, 15, 6, 0, 0, 0}},
    {"POWER FIFTH", {2, 3, NES_UNI,      0, NES_ARP_5TH, 0, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    /* bass */
    {"TRI BASS",    {2, 0, NES_TRIANGLE, 0, 0,           0, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    {"PULSE BASS",  {1, 6, NES_PULSE,    0, 0,           0, 0, 6, 3, 2,  4, 15, 6, 0, 0, 0,            0, 0, 0, 0}},
    /* noise */
    {"TRI TOM",     {2, 0, NES_TRIANGLE, 0, 0,          -8, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    {"NOISE HAT",   {2, 15, NES_NOISE,   0, 0,           0, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    {"NOISE SNARE", {2, 12, NES_NOISE,   0, 0,           0, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    {"DRUM KIT",    {2, 0, NES_DRUM,     0, 0,           0, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0,            0, 0, 0, 0}},
    {"WIND",        {2, 0, NES_NOISE,    0, 0,           0, 12, 15, 12, 2, 4, 15, 6, 0, 0, 0,          0, 0, 0, 0}},
    /* fx */
    {"JUMP",        {2, 11, NES_PULSE,   0, 0,           3, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    {"LASER",       {1, 12, NES_PULSE,   0, 0,          -6, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    {"POWER UP",    {2, 9, NES_PULSE,    0, NES_ARP_MAJ, 1, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
    {"COIN",        {1, 5, NES_PULSE,    0, 0,           0, 0, 0, 6, 4,  4, 15, 6, 0, 0, 0,            0, 0, 0, 0, -5}},
    {"BLIP",        {2, 15, NES_PULSE,   0, 0,           0, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0,            0, 0, 0, 0}},
    {"HURT",        {1, 9, NES_PULSE,    0, 0,          -4, 0, 0, 0, 2,  4, 15, 6, 0, 0, NES_PWM_BUZZ, 0, 0, 0, 0}},
    {"EXPLOSION",   {2, 4, NES_NOISE,    0, 0,           0, 0, 0, 0, 2,  4, 15, 6, 0, 0, 0}},
};
#define NPRESET (sizeof PRESET / sizeof PRESET[0])
enum { PG_PAD, PG_ENV, PG_ARP, PG_LFO, PG_FX, PG_N };
static const uint8_t KNOB[PG_N][4] = {          /* KNOB1..4 by page */
    {NES_DUTY, NES_MODE, NES_DETUNE, NES_LEVEL}, {NES_ATTACK, NES_DECAY, NES_SUSTAIN, NES_RELEASE},
    {NES_ARP, NES_RATE, NES_START, NES_ORDER}, {NES_VIB, NES_VRATE, NES_VDELAY, NES_PWM},
    {NES_DUTY2, NES_ECHO, NES_GLIDE, NES_DAC}};
static uint32_t preset, page;

/* the presets as played, in the module's flash bank: SAVE, PRESETS for the slot, SAVE again overwrites it.
 * shortcut: a new param or preset count makes the bank's presets the factory's again; keep them if users ask */
#define USR_MAGIC (0x4E450000u | (uint32_t)NPRESET << 8 | NES_NPARAM)
static struct { uint32_t magic; int8_t p[NPRESET][NES_NPARAM]; } usr;
static uint32_t arm, arm_slot, said_at;         /* SAVE asked (for arm_slot); SAVED shows until said_at */

static void load_preset(uint32_t i)
{
    uint32_t p;
    preset = i;
    for (p = 0; p < NES_NPARAM; p++)
        nes_set(p, usr.p[i][p]);
}

static void usr_load(void)
{
    uint32_t i, p;
    if (HB_HOST_HAS(H, bank_load) && !H->bank_load(&usr, sizeof usr) && usr.magic == USR_MAGIC) {
        H->log("nes: presets from the bank");
        return;
    }
    for (i = 0; i < NPRESET; i++)
        for (p = 0; p < NES_NPARAM; p++)
            usr.p[i][p] = PRESET[i].p[p];
}

static void save_do(void)                       /* the sound as it plays into arm_slot; a failed save changes nothing */
{
    int8_t was[NES_NPARAM];
    uint32_t p, s = arm_slot;
    arm = 0;
    for (p = 0; p < NES_NPARAM; p++) {
        was[p] = usr.p[s][p];
        usr.p[s][p] = (int8_t)nes_get(p);
    }
    usr.magic = USR_MAGIC;
    if (!HB_HOST_HAS(H, bank_save) || H->bank_save(&usr, sizeof usr)) {
        for (p = 0; p < NES_NPARAM; p++)
            usr.p[s][p] = was[p];
        H->log("nes: not saved");               /* (the host says NOT SAVED on the screen) */
        return;
    }
    preset = s;
    said_at = H->ms() + 1500u;
    H->log_u32("nes: saved to", s + 1u);
}

static void note(uint32_t ch, uint32_t key, uint32_t vel) { nes_note(ch, key, vel); }
static void render(int32_t *out, uint32_t n) { nes_render(out, n); }
static void release(void) { nes_off(); }

static void cc(uint32_t ch, uint32_t num, uint32_t val)
{
    uint32_t p = num == 74u ? KNOB[0][0] : num == 71u ? KNOB[0][1] : num == 73u ? KNOB[0][2] : num == 72u ? KNOB[0][3] : 99u;
    (void)ch;
    if (num == 123u)
        nes_off();
    else if (p < NES_NPARAM)
        nes_set(p, (int32_t)(val * ((uint32_t)NES_HI[p] + 1u) >> 7));
}

static void ui(uint32_t ev, int32_t arg)
{
    uint32_t id = HB_EV_ID(ev), p;
    if (HB_EV_KIND(ev) == HB_EV_BTN_DOWN && id == HB_BTN_SAVE) {   /* SAVE asks, on the main page; SAVE again saves */
        if (arm)
            save_do();
        else {
            arm = 1; arm_slot = preset; said_at = 0; page = PG_PAD;
        }
        return;
    }
    if (HB_EV_KIND(ev) == HB_EV_BTN_DOWN)
        arm = 0;                                /* any other button: no */
    if (HB_EV_KIND(ev) == HB_EV_BTN_DOWN && (id == HB_BTN_ENV || id == HB_BTN_ARP || id == HB_BTN_LFO || id == HB_BTN_FX)) {
        uint32_t pg = id == HB_BTN_ENV ? PG_ENV : id == HB_BTN_ARP ? PG_ARP : id == HB_BTN_LFO ? PG_LFO : PG_FX;
        page = page == pg ? PG_PAD : pg;
    }
    if (HB_EV_KIND(ev) != HB_EV_ENC || id > HB_ENC_PRESETS)
        return;
    if (id == HB_ENC_PRESETS) {
        int32_t i = ((int32_t)(arm ? arm_slot : preset) + arg) % (int32_t)NPRESET;
        i = i < 0 ? i + (int32_t)NPRESET : i;
        if (arm)
            arm_slot = (uint32_t)i;             /* the slot to save to: the sound stays */
        else
            load_preset((uint32_t)i);
        return;
    }
    p = id == HB_ENC_SELECT ? NES_SWEEP : id == HB_ENC_ALGORITHM ? NES_ARP : KNOB[page][id - HB_ENC_KNOB1];
    nes_set(p, nes_get(p) + arg);
}

/* ---- the screen: a control pad in the console's colours. Four strips, each a canvas (240 x 64 at most), redrawn
 * when its own state changes; the text is the module's own 8 x 8 font */
#define RED   HB_RGB(216, 40, 0)
#define DRED  HB_RGB(92, 20, 0)
#define GREY  HB_RGB(188, 188, 188)
#define MID   HB_RGB(124, 124, 124)
#define DARK  HB_RGB(56, 56, 56)
#define WHITE 0xFFFFu
#define CYAN  HB_RGB(60, 188, 252)
#define GREEN HB_RGB(88, 216, 84)
#define ORANGE HB_RGB(252, 160, 68)
#define YELLOW HB_RGB(248, 184, 0)
#define BLUE  HB_RGB(0, 88, 248)
#define PURPLE HB_RGB(104, 68, 252)
#define PINK  HB_RGB(248, 120, 248)

static const uint8_t FONT[59][7] = {           /* ' '..'Z', 7 x 7 in an 8 x 8 cell, bit 6 the left column */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x62,0x66,0x0C,0x18,0x30,0x66,0x46}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x0C,0x0C,0x3F,0x0C,0x0C,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x3E,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x18,0x18}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x3E,0x67,0x6F,0x7B,0x73,0x63,0x3E}, {0x0C,0x1C,0x0C,0x0C,0x0C,0x0C,0x3F}, {0x3E,0x63,0x03,0x1E,0x30,0x60,0x7F}, {0x3E,0x63,0x03,0x1E,0x03,0x63,0x3E},
    {0x0E,0x1E,0x36,0x66,0x7F,0x06,0x06}, {0x7F,0x60,0x7E,0x03,0x03,0x63,0x3E}, {0x3E,0x60,0x7E,0x63,0x63,0x63,0x3E}, {0x7F,0x03,0x06,0x0C,0x18,0x18,0x18},
    {0x3E,0x63,0x63,0x3E,0x63,0x63,0x3E}, {0x3E,0x63,0x63,0x3F,0x03,0x03,0x3E}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x1C,0x36,0x63,0x63,0x7F,0x63,0x63}, {0x7E,0x63,0x63,0x7E,0x63,0x63,0x7E}, {0x3E,0x63,0x60,0x60,0x60,0x63,0x3E},
    {0x7C,0x66,0x63,0x63,0x63,0x66,0x7C}, {0x7F,0x60,0x60,0x7E,0x60,0x60,0x7F}, {0x7F,0x60,0x60,0x7E,0x60,0x60,0x60}, {0x3E,0x63,0x60,0x6F,0x63,0x63,0x3E},
    {0x63,0x63,0x63,0x7F,0x63,0x63,0x63}, {0x3F,0x0C,0x0C,0x0C,0x0C,0x0C,0x3F}, {0x07,0x03,0x03,0x03,0x63,0x63,0x3E}, {0x63,0x66,0x6C,0x78,0x6C,0x66,0x63},
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7F}, {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63}, {0x63,0x73,0x7B,0x6F,0x67,0x63,0x63}, {0x3E,0x63,0x63,0x63,0x63,0x63,0x3E},
    {0x7E,0x63,0x63,0x7E,0x60,0x60,0x60}, {0x3E,0x63,0x63,0x63,0x6B,0x66,0x3B}, {0x7E,0x63,0x63,0x7E,0x6C,0x66,0x63}, {0x3E,0x63,0x60,0x3E,0x03,0x63,0x3E},
    {0x3F,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C}, {0x63,0x63,0x63,0x63,0x63,0x63,0x3E}, {0x63,0x63,0x63,0x63,0x36,0x1C,0x08}, {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63},
    {0x63,0x36,0x1C,0x1C,0x1C,0x36,0x63}, {0x33,0x33,0x33,0x1E,0x0C,0x0C,0x0C}, {0x7F,0x06,0x0C,0x18,0x30,0x60,0x7F},
};

static void txt_k(int32_t x, int32_t y, const char *s, uint16_t col, int32_t k)   /* k: the pixel's size */
{
    for (; *s; s++, x += 8 * k) {
        uint32_t c = (uint32_t)*s - 0x20u, r, b;
        if (c >= 59u)
            continue;
        for (r = 0; r < 7u; r++)
            for (b = 0; b < 7u; b++)
                if (FONT[c][r] >> (6u - b) & 1u)
                    H->cv_rect(x + (int32_t)b * k, y + (int32_t)r * k, k, k, col);
    }
}
static void txt(int32_t x, int32_t y, const char *s, uint16_t col) { txt_k(x, y, s, col, 1); }

static int32_t len8(const char *s) { int32_t n = 0; while (*s++) n += 8; return n; }
static void txt_c(int32_t cx, int32_t y, const char *s, uint16_t col) { txt(cx - len8(s) / 2, y, s, col); }
static void txt_r(int32_t xr, int32_t y, const char *s, uint16_t col) { txt(xr - len8(s), y, s, col); }

static void num(char *s, int32_t v, uint32_t sign, uint32_t two)   /* -99..99; two: both digits */
{
    uint32_t a = (uint32_t)(v < 0 ? -v : v);
    if (sign) *s++ = v < 0 ? '-' : '+';
    if (a >= 10u || two) *s++ = (char)('0' + a / 10u);
    *s++ = (char)('0' + a % 10u);
    *s = 0;
}

static const char *val(uint32_t p, char *n)     /* a param as the screen says it (n: room for a number) */
{
    static const char *const DUTY[4] = {"12.5%", "25%", "50%", "75%"};
    static const char *const MODE[NES_NMODE] = {"POLY", "PULSE", "TRI", "NOISE", "UNI", "DRUM"};
    static const char *const PWM[NES_PWM_BUZZ + 1] = {"OFF", "LFO", "RISE", "FALL", "BUZZ"};
    static const char *const ARP[NES_NARP] = {"OFF", "OCT", "MAJ", "MIN", "5TH"};
    static const char *const ORDER[3] = {"UP", "DOWN", "BOTH"};
    int32_t v = nes_get(p);
    num(n, v, p == NES_SWEEP || p == NES_START, 0);
    return p == NES_DUTY ? DUTY[v] : p == NES_MODE ? MODE[v] : p == NES_ARP ? ARP[v] : p == NES_ORDER ? ORDER[v]
         : p == NES_PWM ? PWM[v] : p == NES_DUTY2 ? (v ? DUTY[v - 1] : "SAME") : p == NES_DECAY && !v ? "HOLD"
         : v || p == NES_SUSTAIN || p == NES_DETUNE ? n : "OFF";
}

static void strip(int32_t h)                    /* the pad's black face between the grey edges */
{
    H->cv_begin(240, h, 0);
    H->cv_rect(0, 0, 8, h, GREY);
    H->cv_rect(232, 0, 8, h, GREY);
}

static void corners(int32_t y, int32_t dir)     /* the face's rounded corners, from row y on */
{
    static const uint8_t IN[4] = {4, 2, 1, 1};
    int32_t i;
    for (i = 0; i < 4; i++) {
        H->cv_rect(8, y + dir * i, IN[i], 1, GREY);
        H->cv_rect(232 - IN[i], y + dir * i, IN[i], 1, GREY);
    }
}

static void disc(int32_t cx, int32_t cy, int32_t r, uint16_t col)
{
    int32_t dy, w = 0;
    for (dy = -r; dy < r; dy++) {
        int32_t d = 2 * dy + 1;                 /* the row's centre, in half pixels */
        for (w = 0; (2 * w + 1) * (2 * w + 1) + d * d <= 4 * r * r; w++) {}
        H->cv_rect(cx - w, cy + dy, 2 * w, 1, col);
    }
}

static void pill(int32_t x, int32_t y)
{
    H->cv_rect(x + 3, y, 22, 10, MID);
    H->cv_rect(x + 1, y + 1, 26, 8, MID);
    H->cv_rect(x, y + 3, 28, 4, MID);
}

/* the sound as a scope would show it: the duty, the decay (it shrinks), the arp and the sweep (the cycles' widths) */
static void trace(int32_t x0, int32_t x1, int32_t mid, int32_t top, int32_t w, uint16_t col)
{
    static const uint8_t DUTY[4] = {0x02, 0x06, 0x1E, 0xF9};
    static const uint8_t ARPW[NES_NARP][4] = {{1, 16}, {2, 16, 8}, {3, 16, 13, 11}, {3, 16, 14, 11}, {2, 16, 11}};   /* widths / 16 */
    int32_t mode = nes_get(NES_MODE) == NES_DRUM ? NES_NOISE : nes_get(NES_MODE);   /* the kit drawn as the noise */
    int32_t decay = nes_get(NES_DECAY), sweep = nes_get(NES_SWEEP);
    const uint8_t *arp = ARPW[nes_get(NES_ARP)];
    uint32_t duty = DUTY[nes_get(NES_DUTY)], cyc = 0, lfsr = 0x2A5u;
    int32_t x = x0, prev = -1, v = 16;
    while (x < x1 && w >= 3 && w <= 400) {
        int32_t cw = mode == NES_NOISE ? 3 : w * arp[1u + cyc % arp[0]] >> 4, k;
        if (mode == NES_NOISE) {
            lfsr = (lfsr >> 1) | (((lfsr ^ (lfsr >> 1)) & 1u) << 14);
            v = lfsr & 1u ? 16 : -16;
        }
        for (k = 0; k < cw && x < x1; k++, x++) {
            int32_t ph = k * 32 / cw, amp = top - (x - x0) * decay * top * 4 / (15 * (x1 - x0)), y;
            if (mode == NES_TRIANGLE)
                v = (ph < 16 ? 15 - ph : ph - 16) * 2 - 15, amp = top;   /* the triangle has no volume */
            else if (mode != NES_NOISE)
                v = (duty >> (ph >> 2)) & 1u ? 16 : -16;
            y = mid - v * (amp < 0 ? 0 : amp) / 16;
            if (prev < 0) prev = y;
            H->cv_line(x - 1, prev, x, y, col);
            H->cv_line(x - 1, prev + 1, x, y + 1, col);
            prev = y;
        }
        w -= w * sweep >> 4;
        cyc++;
    }
}

static void led(int32_t y, const char *name, uint32_t on)
{
    H->cv_rect(170, y, 8, 8, on ? RED : DARK);
    txt(184, y, name, on ? WHITE : MID);
}

static void draw_scope(uint32_t on)             /* rows 24..87: the scope, the triangle's and the noise's lights */
{
    int32_t mode = nes_get(NES_MODE), x;
    H->cv_begin(240, 64, GREY);
    H->cv_rect(8, 8, 224, 56, 0);
    corners(8, 1);
    H->cv_rect(20, 18, 200, 1, MID); H->cv_rect(20, 61, 200, 1, MID);
    H->cv_rect(20, 18, 1, 44, MID); H->cv_rect(219, 18, 1, 44, MID);
    for (x = 28; x < 160; x += 6)
        H->cv_pixel(x, 40, DARK);
    if (mode == NES_UNI)
        trace(26, 160, 40, 15, 33, ORANGE);
    trace(26, 160, 40, 15, 30, mode == NES_TRIANGLE ? GREEN : mode == NES_NOISE || mode == NES_DRUM ? GREY : CYAN);
    led(27, "TRI", on >> NES_TRI & 1u);
    led(45, "NOI", on >> NES_NOI & 1u);
}

static void draw_name(void)                     /* rows 88..111: the name, or SAVE's question, then its answer */
{
    char s[24];
    const char *a = arm ? "SAVE TO " : said_at ? "SAVED " : "", *b = PRESET[arm ? arm_slot : preset].name;
    char *d = s;
    while (*a) *d++ = *a++;
    while ((*d++ = *b++)) {}
    strip(24);
    txt_c(120, 8, s, arm ? YELLOW : said_at ? GREEN : RED);
    H->cv_rect(20, 20, 200, 2, DARK);
}

static void draw_pad(uint32_t on)               /* rows 112..175: the cross (the preset), the pills, the two buttons */
{
    char n[4];
    int32_t c;
    strip(64);
    H->cv_rect(44, 8, 16, 48, MID);
    H->cv_rect(28, 24, 48, 16, MID);
    num(n, (int32_t)(arm ? arm_slot : preset) + 1, 0, 1);
    txt(44, 29, n, 0);
    txt(94, 12, "ARP", RED); txt(128, 12, "SWP", RED);
    pill(92, 26); pill(126, 26);
    txt_c(106, 42, val(NES_ARP, n), WHITE);
    txt_c(140, 42, val(NES_SWEEP, n), WHITE);
    for (c = 0; c < 2; c++) {                   /* pulse 1, pulse 2: red while they sound */
        uint32_t lit = on >> c & 1u;
        disc(178 + c * 34, 26, 16, lit ? GREY : MID);
        disc(178 + c * 34, 26, 14, lit ? RED : DRED);
        txt_c(178 + c * 34, 50, c ? "P2" : "P1", lit ? WHITE : MID);
    }
}

static void draw_params(void)                   /* rows 176..239: what the four knobs set here */
{
    static const char *const NAME[4] = {"DUTY", "KEYS", "DETUNE", "LEVEL"};
    int32_t i;
    strip(64);
    H->cv_rect(0, 56, 240, 8, GREY);
    corners(55, -1);
    H->cv_rect(20, 6, 200, 2, DARK);
    for (i = 0; i < 4; i++) {
        char n[4];
        int32_t x = i & 1 ? 128 : 32, y = i < 2 ? 18 : 36;
        txt(x, y, NAME[i], MID);
        txt_r(x + 80, y, val(KNOB[PG_PAD][i], n), WHITE);
    }
}

/* ---- the ENV, ARP and LFO pages: a cartridge, its label the page's picture. Rows 24..87, 88..151, 152..215, 216..239 */
static void cart(int32_t h, int32_t top, int32_t bottom)   /* the shell's part in one strip */
{
    int32_t y;
    H->cv_begin(240, h, 0);
    H->cv_rect(14, top ? 6 : 0, 212, h - (top ? 6 : 0) - (bottom ? 4 : 0), MID);
    H->cv_rect(18, top ? 10 : 0, 204, h - (top ? 10 : 0) - (bottom ? 8 : 0), GREY);
    for (y = top ? 20 : 4; !bottom && y < (top ? 64 : 60); y += 12)
        H->cv_rect(24, y, 24, 4, MID);          /* the grip's grooves */
}

static void cart_top(void)
{
    char n[8] = "NO.";
    num(n + 3, (int32_t)preset + 1, 0, 1);
    cart(64, 1, 0);
    H->cv_rect(56, 16, 160, 48, 0);
    txt(62, 22, n, YELLOW);
    txt_r(210, 22, PRESET[preset].name, MID);
    txt_k(62, 38, page == PG_ENV ? "ENVELOPE" : page == PG_ARP ? "ARPEGGIO" : page == PG_LFO ? "VIBRATO" : "CHIP FX", WHITE, 2);
}

static void bar(int32_t x, int32_t w, int32_t level, uint16_t col)   /* a volume 0..15, three rows a step */
{
    if (x < 210 && level > 0)
        H->cv_rect(x, 56 - level * 3, x + w > 210 ? 210 - x : w, level * 3, col);
}

static void cart_art(void)
{
    cart(64, 0, 0);
    H->cv_rect(56, 0, 160, 64, 0);
    H->cv_rect(62, 57, 148, 1, DARK);
    if (page == PG_ENV) {                       /* the volume's steps: the attack up, the decay down to the sustain, the release */
        int32_t a = nes_get(NES_ATTACK), d = nes_get(NES_DECAY), su = nes_get(NES_SUSTAIN), r = nes_get(NES_RELEASE);
        int32_t x = 62, l, hold = d ? su : 15;
        for (l = 1; a && l < 15; l++, x += (19 - a) / 4)
            bar(x, (19 - a) / 4, l, RED);
        for (l = 15; d && l > su; l--, x += (19 - d) / 4)
            bar(x, (19 - d) / 4, l, RED);
        bar(x, 24, hold, RED);                  /* the key held */
        x += 24;
        for (l = hold - 1; r && l > 0; l--, x += (19 - r) / 4)
            bar(x, (19 - r) / 4, l, ORANGE);
    } else if (page == PG_LFO) {                /* a second of the pitch: flat for the delay, then the triangle */
        int32_t depth = nes_get(NES_VIB) * 20 / 15, per = 148 / nes_get(NES_VRATE), x0 = 62 + nes_get(NES_VDELAY) * 9, x, prev = 30;
        for (x = 62; x < 210; x++) {
            int32_t ph = x < x0 ? 0 : (x - x0) % per * 4 * depth / per;   /* 0..4 depth over a cycle */
            int32_t y = 30 - (ph < depth ? ph : ph < 3 * depth ? 2 * depth - ph : ph - 4 * depth);
            H->cv_line(x - 1 < 62 ? 62 : x - 1, prev, x, y, PINK);
            H->cv_line(x - 1 < 62 ? 62 : x - 1, prev + 1, x, y + 1, PINK);
            prev = y;
        }
        if (nes_get(NES_PWM))                   /* the duty's steps under it */
            for (x = 62; x + per / 4 <= 210; x += per / 4 ? per / 4 : 1)
                H->cv_rect(x, 54 - "\0\2\4\2"[(x - 62) / (per / 4 ? per / 4 : 1) & 3], per / 4 > 1 ? per / 4 - 1 : 1, 2, CYAN);
    } else if (page == PG_FX) {                 /* pulse 1's duty, and pulse 2's under it: later by the echo, softer */
        static const uint8_t DUTY[4] = {0x02, 0x06, 0x1E, 0xF9};
        int32_t d2 = nes_get(NES_DUTY2), echo = nes_get(NES_ECHO), x, row;
        for (row = 0; row < 2; row++) {
            uint32_t duty = DUTY[row && d2 ? d2 - 1 : nes_get(NES_DUTY)];
            int32_t x0 = 62 + (row ? echo * 4 : 0), h = row && echo ? 6 : 12, base = row ? 52 : 26, prev = base;
            for (x = x0; x < 210; x++) {
                int32_t y = (duty >> ((x - x0) / 3 & 7)) & 1u ? base - h : base;
                H->cv_line(x - 1 < x0 ? x0 : x - 1, prev, x, y, row ? ORANGE : CYAN);
                prev = y;
            }
        }
        if (nes_get(NES_GLIDE))                 /* the glide: a slope between two notes */
            H->cv_line(62, 4, 62 + 8 * nes_get(NES_GLIDE), 0, PINK);
        if (nes_get(NES_DAC))                   /* the DMC's level: a bar at the right */
            H->cv_rect(204, 57 - 3 * nes_get(NES_DAC), 6, 3 * nes_get(NES_DAC), YELLOW);
    } else {                                    /* the notes as a piano roll: a block a step, the sweep tilts them */
        static const uint8_t SEMI[NES_NARP][4] = {{1, 0}, {2, 0, 12}, {3, 0, 4, 7}, {3, 0, 3, 7}, {2, 0, 7}};
        const uint8_t *st = SEMI[nes_get(NES_ARP)];
        int32_t w = nes_get(NES_RATE) * 5 + 3, sweep = nes_get(NES_SWEEP), order = nes_get(NES_ORDER), x, k;
        for (x = 62, k = 0; x < 210; x += w, k++) {
            uint32_t ns = st[0], i = (uint32_t)k;
            int32_t y;
            if (order == 2 && ns > 2u) { i %= 2u * ns - 2u; if (i >= ns) i = 2u * ns - 2u - i; }
            else i = order == 1 ? ns - 1u - i % ns : i % ns;
            y = (sweep < 0 ? 12 : 50) - st[1u + i] * 3 - k * sweep;
            if (k == 0) {                       /* START moves the first block only, kept on the label */
                y -= nes_get(NES_START) * 3;
                y = y < 2 ? 2 : y > 52 ? 52 : y;
            }
            if (y < 2 || y > 52)
                break;                          /* swept out of range: the note ends */
            H->cv_rect(x, y, (x + w > 210 ? 210 - x : w) - 1, 4, CYAN);
        }
    }
}

static void cart_plate(void)
{
    static const uint16_t STRIPE[4][3] = {{RED, ORANGE, YELLOW}, {BLUE, CYAN, GREEN}, {PURPLE, PINK, WHITE}, {GREEN, YELLOW, RED}};
    static const char *const NAME[4][4] = {{"ATTACK", "DECAY", "SUSTAIN", "RELEASE"}, {"CHORD", "RATE", "START", "ORDER"},
                                           {"DEPTH", "RATE", "DELAY", "PWM"}, {"DUTY2", "ECHO", "GLIDE", "DAC"}};
    int32_t i;
    cart(64, 0, 0);
    H->cv_rect(24, 0, 24, 20, GREY);            /* (no grooves beside the plate) */
    for (i = 0; i < 3; i++)
        H->cv_rect(56, i * 4, 160, 4, STRIPE[page - 1u][i]);
    H->cv_rect(24, 20, 192, 44, DARK);
    for (i = 0; i < 4; i++) {
        char n[4];
        int32_t x = i & 1 ? 124 : 32, y = i < 2 ? 30 : 48;
        txt(x, y, NAME[page - 1u][i], GREY);
        txt_r(x + 84, y, val(KNOB[page][i], n), WHITE);
    }
}

static void draw(uint32_t full)
{
    static uint32_t d_page = ~0u, d_name, d_par, d_scope, d_pad;
    uint32_t par = 0, on = nes_active(), p, scope, pad, name;
    if (said_at && (int32_t)(H->ms() - said_at) >= 0)
        said_at = 0;
    name = (arm ? arm_slot : preset) | arm << 8 | (said_at != 0) << 9;
    for (p = 0; p < NES_NPARAM; p++)
        par = par * 31u + (uint32_t)(nes_get(p) + 8);
    scope = par << 2 | on >> 2;                 /* (its lights: the triangle, the noise) */
    pad = (uint32_t)nes_get(NES_ARP) << 12 | (uint32_t)(nes_get(NES_SWEEP) + 8) << 7 | (name & 255u) << 2 | (on & 3u);
    if (full || page != d_page) {
        d_page = page;
        d_name = d_par = d_scope = d_pad = ~0u;
        H->led(HB_BTN_ENV, page == PG_ENV ? 1u : 2u);   /* 2: the glow, a page to open */
        H->led(HB_BTN_ARP, page == PG_ARP ? 1u : 2u);
        H->led(HB_BTN_LFO, page == PG_LFO ? 1u : 2u);
        H->led(HB_BTN_FX, page == PG_FX ? 1u : 2u);
        H->led(HB_BTN_SAVE, arm ? 1u : 2u);
        H->led(HB_BTN_HOME, page == PG_PAD ? 1u : 2u);   /* (pressed, it is the host's: the picker) */
        if (page != PG_PAD) { cart(24, 0, 1); H->cv_rect(24, 0, 192, 10, DARK); H->cv_blit(0, HB_TOP + 192); }
    }
    if (page != PG_PAD) {
        if (preset != d_name) { d_name = preset; cart_top(); H->cv_blit(0, HB_TOP); }
        if (par != d_par) {
            d_par = par;
            cart_art(); H->cv_blit(0, HB_TOP + 64);
            cart_plate(); H->cv_blit(0, HB_TOP + 128);
        }
        return;
    }
    if (scope != d_scope) { d_scope = scope; draw_scope(on); H->cv_blit(0, HB_TOP); }
    if (name != d_name) { d_name = name; draw_name(); H->led(HB_BTN_SAVE, arm ? 1u : 2u); H->cv_blit(0, HB_TOP + 64); }
    if (pad != d_pad) { d_pad = pad; draw_pad(on); H->cv_blit(0, HB_TOP + 88); }
    if (par != d_par) { d_par = par; draw_params(); H->cv_blit(0, HB_TOP + 152); }
}

static int init(const hb_host_t *h)
{
    H = h;
    usr_load();
    load_preset(0);
    page = PG_PAD;
    H->log("nes: ready");
    return 0;
}

HB_DESC = {HB_ABI, "NESTALGIA", init, release, note, cc, render, ui, draw, 0, 0, 0, 0, 0};
