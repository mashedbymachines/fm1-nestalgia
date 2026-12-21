/* SPDX-License-Identifier: GPL-3.0-only */
#include "nes_engine.h"

/* NTSC CPU clock 1789773 Hz. A pulse of timer period P (= t + 1, 8..2048) sounds at CPU / (16 P), the
 * triangle at CPU / (32 P). The phase step per frame (a cycle = 2^32) is CPU 2^32 / (16 P 44100):
 * (K16 / P) << 4 keeps it in 32 bits, 3 ppm off at worst. */
#define K16 680893610u                          /* CPU * 2^28 / (16 * 44100) */
static const uint32_t PER12[12] = {             /* the pulse period of MIDI keys 0..11, Q16; an octave up halves it */
    896659798u, 846334151u, 798833065u, 753998010u, 711679354u, 671735861u,
    634034224u, 598448617u, 564860277u, 533157106u, 503233297u, 474988982u};
static const uint32_t NOISE_INC[16] = {         /* LFSR steps per frame, Q16, for the chip's 16 noise periods */
    664935u, 332468u, 166234u, 83117u, 41558u, 27706u, 20779u, 16623u,
    13167u, 10471u, 6999u, 5236u, 3490u, 2618u, 1308u, 654u};
static const uint8_t DUTY[4] = {0x02, 0x06, 0x1E, 0xF9};   /* 12.5, 25, 50, 75 %: bit s is the output at step s */
/* the chip's mix, 40000 * 95.52 / (8128 / n + 100) and 40000 * 163.67 / (24329 / n + 100): the sum tops out at 25727 */
static const uint16_t PULSE_MIX[31] = {
    0, 464, 918, 1360, 1792, 2214, 2627, 3030, 3424, 3809, 4186, 4554, 4915, 5268, 5614, 5953, 6284, 6609, 6927,
    7239, 7545, 7845, 8139, 8427, 8710, 8988, 9260, 9527, 9790, 10047, 10301};
static const uint16_t TND_MIX[76] = {           /* n = 3 triangle + 2 noise (no DMC) */
    0, 268, 534, 797, 1059, 1318, 1576, 1831, 2084, 2335, 2585, 2832, 3077, 3321, 3562, 3802, 4040, 4276, 4510,
    4742, 4973, 5202, 5429, 5655, 5878, 6100, 6321, 6540, 6757, 6973, 7187, 7399, 7610, 7819, 8027, 8234, 8439,
    8642, 8844, 9045, 9244, 9442, 9638, 9833, 10027, 10219, 10410, 10600, 10788, 10975, 11161, 11346, 11529,
    11711, 11892, 12071, 12250, 12427, 12603, 12778, 12952, 13124, 13296, 13466, 13635, 13803, 13970, 14136,
    14301, 14465, 14628, 14790, 14950, 15110, 15269, 15426};

/* written by the main loop (one writer each), read by render: the pitch before the gate */
static struct {
    volatile uint32_t per;                      /* the timer period; the noise: rate 0..15 | 16 the short mode */
    volatile uint32_t vol;                      /* 0 off, 1..15 the volume a note starts at */
    volatile uint32_t trig;                     /* counts note-ons: render restarts the envelope */
} ch[NES_NCH];
static volatile int32_t param[NES_NPARAM] = {2, 0, NES_POLY, 0, 0, 0, 0, 0, 0, 2, 4, 15, 6, 0, 0, 0};
const int8_t NES_LO[NES_NPARAM] = {0, 0, 0, 0, 0, -8, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0};
const int8_t NES_HI[NES_NPARAM] = {3, 15, NES_NMODE - 1, 15, NES_NARP - 1, 8, 15, 15, 15, 8, 15, 15, 15, 15, 2, 1};
static const uint32_t ARP[NES_NARP][4] = {      /* steps, then each step's period ratio, 2^(-semitones / 12) Q16 */
    {1, 65536}, {2, 65536, 32768}, {3, 65536, 52016, 43740}, {3, 65536, 55109, 43740}, {2, 65536, 43740}};
static uint8_t key_of[NES_NCH];
static uint32_t age_of[NES_NCH], ages;

/* render's own */
static uint32_t ph[3], seen[NES_NCH], env[NES_NCH], ediv[NES_NCH];
static uint32_t peak[NES_NCH], stage[NES_NCH]; /* the note's own volume; 0 attack, 1 decay, 2 release: 4-bit steps, as the games' drivers */
static uint32_t tick[3], sp[3], mute[3];        /* 240 Hz ticks since the note-on; the swept period, Q8; swept out of range */
static uint32_t eacc, nacc, lfsr = 1, lfo;
static int32_t lp = 10219 << 8;                 /* TND_MIX[45], the idle triangle's level: no thump at the start */

static uint32_t period(uint32_t key, uint32_t halve)   /* halve 1: the triangle, an octave down on the same timer */
{
    uint32_t p = ((PER12[key % 12u] >> (key / 12u + halve)) + 32768u) >> 16;
    while (p > 2048u)                           /* below the chip's range (A1; the triangle A0): octaves up */
        p = (p + 1u) >> 1;
    while (p < 8u)
        p <<= 1;
    return p;
}

void nes_note(uint32_t c, uint32_t key, uint32_t vel)
{
    uint32_t i, pick, mode = (uint32_t)param[NES_MODE];
    if (key > 127u)
        return;
    c = c > 3u ? 0u : c;
    if (!c && mode == NES_UNI) {                /* both pulses on one key: render detunes the second */
        if (vel || key_of[NES_P1] == key)
            nes_note(1, key, vel);
        pick = NES_P1;
    } else if (c)
        pick = c;                               /* 1..3 are NES_P2, NES_TRI, NES_NOI */
    else if (mode != NES_POLY)
        pick = mode == NES_PULSE ? NES_P1 : mode;
    else {                                      /* POLY: the three pitched channels share the keys */
        if (!vel) {
            for (i = NES_P1; i <= NES_TRI; i++)
                if (ch[i].vol && key_of[i] == key)
                    ch[i].vol = 0;
            return;
        }
        for (pick = i = 0; i <= NES_TRI; i++) { /* a free one, else the oldest */
            if (!ch[i].vol) { pick = i; break; }
            if (age_of[i] < age_of[pick]) pick = i;
        }
    }
    if (!vel) {
        if (key_of[pick] == key)
            ch[pick].vol = 0;
        return;
    }
    key_of[pick] = (uint8_t)key;
    age_of[pick] = ++ages;
    ch[pick].per = pick == NES_NOI ? (15u - (key & 15u)) | (key & 16u) : period(key, pick == NES_TRI);
    ch[pick].vol = vel > 127u ? 15u : vel < 8u ? 1u : vel >> 3;
    ch[pick].trig++;
}

void nes_set(uint32_t p, int32_t v)
{
    if (p >= NES_NPARAM)
        return;
    v = v < NES_LO[p] ? NES_LO[p] : v > NES_HI[p] ? NES_HI[p] : v;
    if (p == NES_MODE && v != param[p])
        nes_off();                              /* the held keys' note-offs would go to another channel */
    param[p] = v;
}

int32_t nes_get(uint32_t p) { return p < NES_NPARAM ? param[p] : 0; }

void nes_off(void)
{
    uint32_t i;
    for (i = 0; i < NES_NCH; i++)
        ch[i].vol = 0;
}

uint32_t nes_active(void)
{
    return (env[0] ? 1u : 0u) | (env[1] ? 2u : 0u) | (ch[NES_TRI].vol && !mute[NES_TRI] ? 4u : 0u) | (env[3] ? 8u : 0u);
}

void nes_render(int32_t *out, uint32_t n)
{
    uint32_t i, c, inc[3], vol[NES_NCH];
    static const uint8_t PWM[4] = {0, 1, 2, 1};
    uint32_t order = (uint32_t)param[NES_ORDER], vdelay = 16u * (uint32_t)param[NES_VDELAY];
    int32_t level = param[NES_LEVEL] + 1;
    uint32_t duty, sustain = (uint32_t)param[NES_SUSTAIN], rate = 4u * (uint32_t)param[NES_RATE];
    uint32_t erate[3] = {(uint32_t)param[NES_ATTACK], (uint32_t)param[NES_DECAY], (uint32_t)param[NES_RELEASE]};
    uint32_t noi = ch[NES_NOI].per, ninc = NOISE_INC[noi & 15u], tap = noi & 16u ? 6u : 1u;
    int32_t tri_lfo, vib = param[NES_VIB], sweep = param[NES_SWEEP];
    const uint32_t *arp = ARP[param[NES_ARP]];

    lfo += n * 97392u * (uint32_t)param[NES_VRATE];   /* 2^32 / 44100 a frame for 1 Hz */
    duty = DUTY[((uint32_t)param[NES_DUTY] + (param[NES_PWM] ? PWM[lfo >> 30] : 0u)) & 3u];
    tri_lfo = (int32_t)(lfo >> 23) - 256;       /* a triangle, -256..255 */
    tri_lfo = (tri_lfo < 0 ? -tri_lfo : tri_lfo) - 128;   /* -128..128: +-0.7 semitone at vib 15 */
    for (c = 0; c < NES_NCH; c++) {
        vol[c] = ch[c].vol;
        if (ch[c].trig != seen[c]) {
            seen[c] = ch[c].trig; peak[c] = vol[c]; ediv[c] = 0;
            stage[c] = erate[0] ? 0u : 1u;
            env[c] = erate[0] && vol[c] ? 1u : vol[c];
            if (c < 3u) { tick[c] = 0; mute[c] = 0; sp[c] = ch[c].per << 8; }
        }
        if (c < 3u) {
            int32_t p = (int32_t)(sp[c] >> 8);
            if (sweep && (p < 8 || p > 2048))
                mute[c] = 1;                    /* swept out of the timer's range: the chip mutes it too */
            uint32_t st = tick[c] / rate, ns = arp[0];
            if (order == 2u && ns > 2u) { st %= 2u * ns - 2u; if (st >= ns) st = 2u * ns - 2u - st; }   /* up and down */
            else st = order == 1u ? ns - 1u - st % ns : st % ns;
            p = (int32_t)(((uint32_t)p * arp[1u + st]) >> 16);
            if (tick[c] >= vdelay)
                p += (p * vib * tri_lfo) >> 15;
            inc[c] = (K16 / (uint32_t)(p < 8 ? 8 : p)) << (c == NES_TRI ? 3 : 4);
            if (mute[c])
                vol[c] = env[c] = 0;
        }
        if (!vol[c]) {
            if (!erate[2] || c == NES_TRI)
                env[c] = 0;                     /* a key up cuts the note, as most games did */
            else if (stage[c] != 2u) { stage[c] = 2; ediv[c] = 0; }
        }
    }
    if (param[NES_MODE] == NES_UNI)
        inc[1] += (inc[1] >> 9) * (uint32_t)param[NES_DETUNE];   /* 3 cents a step up: the two pulses beat */
    for (i = 0; i < n; i++) {
        uint32_t t, x;
        if ((eacc += 240u) >= NES_SR) {         /* the envelope's clock, 240 Hz */
            eacc -= NES_SR;
            for (c = 0; c < NES_NCH; c++) {
                uint32_t r = erate[stage[c]];
                if (!r || ++ediv[c] < 16u - r)  /* decay 0 holds */
                    continue;
                ediv[c] = 0;
                if (stage[c] == 0u) { if (++env[c] >= peak[c]) { env[c] = peak[c]; stage[c] = 1; } }
                else if (env[c] > (stage[c] == 1u && sustain < peak[c] ? sustain : 0u)) env[c]--;
            }
            for (c = 0; c < 3u; c++)
                if (!(++tick[c] & 3u) && sweep) /* 60 Hz, as the games' own frame: 1.6 % of the period a step */
                    sp[c] = (uint32_t)((int32_t)sp[c] - (((int32_t)sp[c] * sweep) >> 6));
        }
        ph[0] += inc[0];
        ph[1] += inc[1];
        if (vol[NES_TRI])                       /* released, the triangle stops where it is */
            ph[2] += inc[2];
        for (nacc += ninc; nacc >= 65536u; nacc -= 65536u)   /* ponytail: the last step's bit, not their mean;
                                                 * average the steps if the top noise rates sound thin */
            lfsr = (lfsr >> 1) | (((lfsr ^ (lfsr >> tap)) & 1u) << 14);
        t = ph[2] >> 27;
        t = t < 16u ? 15u - t : t - 16u;
        /* ponytail: the pulses step at 44.1 kHz, so the highest notes alias; render 4x and decimate if heard */
        x = PULSE_MIX[((duty >> (ph[0] >> 29)) & 1u ? env[0] : 0u) + ((duty >> (ph[1] >> 29)) & 1u ? env[1] : 0u)]
          + TND_MIX[3u * t + 2u * (lfsr & 1u ? 0u : env[3])];
        lp += (((int32_t)x << 8) - lp) >> 7;    /* the chip's output is one-sided: a 55 Hz high-pass centres it */
        out[2u * i] += (((int32_t)x - (lp >> 8)) * level) >> 4;
        out[2u * i + 1u] += (((int32_t)x - (lp >> 8)) * level) >> 4;
    }
}
