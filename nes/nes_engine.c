/* SPDX-License-Identifier: MIT */
#include "nes_engine.h"
#include "nes_dmc.h"                           /* TND_MIX and the DMC's samples */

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
/* written by the main loop (one writer each), read by render: the pitch before the gate */
static struct {
    volatile uint32_t per;                      /* the timer period; the noise: rate 0..15 | 16 the short mode */
    volatile uint32_t vol;                      /* 0 off, 1..15 the volume a note starts at */
    volatile uint32_t trig;                     /* counts note-ons: render restarts the envelope */
} ch[NES_NCH];
static volatile uint32_t dmc_smp, dmc_trig;     /* the DMC's sample, and its note-ons */
static volatile int32_t param[NES_NPARAM] = {2, 0, NES_POLY, 0, 0, 0, 0, 0, 0, 2, 4, 15, 6, 0, 0, 0, 0, 0, 0, 0, 0};
const int8_t NES_LO[NES_NPARAM] = {0, 0, 0, 0, 0, -8, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, -12};
const int8_t NES_HI[NES_NPARAM] = {3, 15, NES_NMODE - 1, 15, NES_NARP - 1, 8, 15, 15, 15, 8, 15, 15, 15, 15, 2, NES_PWM_BUZZ,
                                   4, 15, 15, 15, 12};
#define NDMC (sizeof DMC / sizeof DMC[0])
/* DRUM: the drums of the games' sound drivers, a step per 1/60 s frame on the triangle and the noise at once:
 * {triangle key (0 silent), noise rate (0 high, | 16 short), noise volume | (frames - 1) << 4} */
static const uint8_t D_KICK[][3] = {{55, 10, 15}, {47, 13, 6}, {41, 0, 0}, {36, 0, 0}, {33, 0, 0}, {31, 0, 0}};
static const uint8_t D_SNARE[][3] = {{50, 5, 15}, {45, 6, 13}, {0, 6, 11}, {0, 6, 9}, {0, 6, 8}, {0, 6, 0x16},
                                     {0, 6, 0x14}, {0, 6, 0x12}, {0, 6, 0x11}};
static const uint8_t D_CHAT[][3] = {{0, 0, 10}, {0, 0, 6}, {0, 0, 3}, {0, 0, 1}};
static const uint8_t D_OHAT[][3] = {{0, 0, 0x1A}, {0, 0, 0x19}, {0, 0, 0x18}, {0, 0, 0x17}, {0, 0, 0x16}, {0, 0, 0x25},
                                    {0, 0, 0x24}, {0, 0, 0x23}, {0, 0, 0x32}, {0, 0, 0x31}};
static const uint8_t D_MHAT[][3] = {{0, 18, 9}, {0, 18, 6}, {0, 18, 3}, {0, 18, 1}};
static const uint8_t D_LTOM[][3] = {{45, 11, 8}, {43, 0, 0}, {41, 0, 0}, {40, 0, 0}, {39, 0, 0x10}, {38, 0, 0x10}, {37, 0, 0x20}};
static const uint8_t D_MTOM[][3] = {{50, 11, 8}, {48, 0, 0}, {46, 0, 0}, {45, 0, 0}, {44, 0, 0x10}, {43, 0, 0x10}, {42, 0, 0x20}};
static const uint8_t D_HTOM[][3] = {{55, 11, 8}, {53, 0, 0}, {51, 0, 0}, {50, 0, 0}, {49, 0, 0x10}, {48, 0, 0x10}, {47, 0, 0x20}};
static const uint8_t D_CRASH[][3] = {{0, 2, 0x3F}, {0, 2, 0x3E}, {0, 2, 0x3D}, {0, 2, 0x3C}, {0, 2, 0x3B}, {0, 2, 0x3A},
                                     {0, 2, 0x39}, {0, 2, 0x38}, {0, 2, 0x37}, {0, 2, 0x36}, {0, 2, 0x35}, {0, 2, 0x34},
                                     {0, 2, 0x33}, {0, 2, 0x32}, {0, 2, 0x31}};
#define D(x) {x, sizeof x / sizeof x[0]}
static const struct { const uint8_t (*s)[3]; uint32_t n; } DRUMS[] = {
    D(D_KICK), D(D_SNARE), D(D_CHAT), D(D_OHAT), D(D_MHAT), D(D_LTOM), D(D_MTOM), D(D_HTOM), D(D_CRASH)};
static const uint8_t KIT[12] = {               /* by key % 12: a DRUMS entry, or 0x80 | a DMC sample */
    0, 0x80, 1, 0x81, 0x82, 5, 2, 6, 4, 7, 3, 8};   /* C kick, C# DMC kick, D snare, D# DMC snare, E DMC timpani,
                                                 * F low tom, F# closed hat, G mid tom, G# metal hat, A high tom,
                                                 * A# open hat, B crash */
static volatile uint32_t drum_id, drum_trig;
static const uint32_t ARP[NES_NARP][4] = {      /* steps, then each step's period ratio, 2^(-semitones / 12) Q16 */
    {1, 65536}, {2, 65536, 32768}, {3, 65536, 52016, 43740}, {3, 65536, 55109, 43740}, {2, 65536, 43740}};
static const uint32_t SEMI[25] = {             /* START: 2^(-semitones / 12) Q16, -12..12 */
    131072, 123715, 116772, 110218, 104032, 98193, 92682, 87480, 82570, 77936, 73562, 69433, 65536,
    61858, 58386, 55109, 52016, 49097, 46341, 43740, 41285, 38968, 36781, 34716, 32768};
static uint8_t key_of[NES_NCH];
static uint32_t age_of[NES_NCH], ages;

/* render's own */
static uint32_t ph[3], seen[NES_NCH], env[NES_NCH], ediv[NES_NCH];
static uint32_t peak[NES_NCH], stage[NES_NCH]; /* the note's own volume; 0 attack, 1 decay, 2 release: 4-bit steps, as the games' drivers */
static uint32_t tick[3], sp[3], tp[3], mute[3]; /* 240 Hz ticks since the note-on; the period heard and the one it
                                                 * glides to (swept), Q8; swept out of range */
static const uint8_t (*dseq)[3];               /* the drum playing: its steps, the step, its frames left, */
static uint32_t dn, dstep, dleft, dtk, drseen, dron, dtinc, dninc, dtap, dvol, dtri;   /* and what the step plays */
static uint32_t eacc, nacc, lfsr = 1, lfo;
static uint16_t hist[128];                      /* pulse 1 by 240 Hz tick, for the echo: env | duty << 4 */
static uint32_t hinc[128], hp, einc, eenv, eduty;
static const uint8_t *dsrc;                     /* the DMC: its sample, the bit it is at, its level (0..127) */
static uint32_t dpos, dlen, dacc, dinc, dlev, dseen, dplay;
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
    uint32_t i, pick, mode = (uint32_t)param[NES_MODE], echo = param[NES_ECHO] != 0;
    if (key > 127u)
        return;
    c = c > NES_DMC ? 0u : c;
    if (!c && mode == NES_DRUM) {
        uint32_t k = KIT[key % 12u];
        if (!vel)
            return;                             /* a drum plays out: no key up */
        if (!(k & 0x80u)) { drum_id = k; drum_trig++; return; }
        c = NES_DMC;
        key = k & 0x7Fu;
    }
    if (c == NES_DMC) {
        if (vel) { dmc_smp = key % NDMC; dmc_trig++; }
        return;
    }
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
            if (echo && i == NES_P2)
                continue;                       /* the echo has it */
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
    return (env[0] ? 1u : 0u) | ((param[NES_ECHO] ? eenv : env[1]) ? 2u : 0u) | ((dron ? dtri : ch[NES_TRI].vol && !mute[NES_TRI]) ? 4u : 0u)
         | ((dron ? dvol : env[3]) ? 8u : 0u) | (dplay ? 16u : 0u);
}

static void drum_step(void)                     /* what the drum's step plays */
{
    const uint8_t *st = dseq[dstep];
    dleft = (st[2] >> 4) + 1u;
    dtri = st[0];
    dtinc = st[0] ? (K16 / period(st[0], 1)) << 3 : 0u;
    dninc = NOISE_INC[st[1] & 15u];
    dtap = st[1] & 16u ? 6u : 1u;
    dvol = st[2] & 15u;
}

void nes_render(int32_t *out, uint32_t n)
{
    uint32_t i, c, inc[3], vol[NES_NCH], dt[2];
    static const uint8_t PWM[4] = {0, 1, 2, 1};
    static const int8_t MACRO[2][3] = {{-2, -1, 0}, {0, -1, -2}};   /* RISE, FALL: duty steps from DUTY, the last held */
    uint32_t order = (uint32_t)param[NES_ORDER], vdelay = 16u * (uint32_t)param[NES_VDELAY];
    int32_t level = param[NES_LEVEL] + 1;
    uint32_t sustain = (uint32_t)param[NES_SUSTAIN], rate = 4u * (uint32_t)param[NES_RATE];
    uint32_t erate[3] = {(uint32_t)param[NES_ATTACK], (uint32_t)param[NES_DECAY], (uint32_t)param[NES_RELEASE]};
    uint32_t noi = ch[NES_NOI].per, ninc = NOISE_INC[noi & 15u], tap = noi & 16u ? 6u : 1u;
    uint32_t pwm = (uint32_t)param[NES_PWM], echo = 8u * (uint32_t)param[NES_ECHO], own2 = param[NES_DUTY2] != 0;
    uint32_t base[2] = {(uint32_t)param[NES_DUTY], own2 ? (uint32_t)param[NES_DUTY2] - 1u : (uint32_t)param[NES_DUTY]};
    int32_t tri_lfo, vib = param[NES_VIB], sweep = param[NES_SWEEP], glide = param[NES_GLIDE], start = param[NES_START];
    const uint32_t *arp = ARP[param[NES_ARP]];

    lfo += n * 97392u * (uint32_t)param[NES_VRATE];   /* 2^32 / 44100 a frame for 1 Hz */
    tri_lfo = (int32_t)(lfo >> 23) - 256;       /* a triangle, -256..255 */
    tri_lfo = (tri_lfo < 0 ? -tri_lfo : tri_lfo) - 128;   /* -128..128: +-0.7 semitone at vib 15 */
    if (dmc_trig != dseen) {                    /* a sample starts from the level the DMC is at */
        uint32_t k = dmc_smp;
        dseen = dmc_trig;
        dsrc = DMC[k].d; dlen = 8u * DMC[k].len; dinc = DMC[k].inc; dpos = dacc = 0; dplay = 1;
    }
    if (!dplay)
        dlev = 8u * (uint32_t)param[NES_DAC];
    if (drum_trig != drseen) {                  /* a drum takes the triangle and the noise, cutting the last */
        drseen = drum_trig;
        dseq = DRUMS[drum_id].s; dn = DRUMS[drum_id].n; dstep = 0; dtk = 0; dron = 1;
        drum_step();
    }
    for (c = 0; c < NES_NCH; c++) {
        vol[c] = ch[c].vol;
        if (ch[c].trig != seen[c]) {
            seen[c] = ch[c].trig; peak[c] = vol[c]; ediv[c] = 0;
            stage[c] = erate[0] ? 0u : 1u;
            env[c] = stage[c] == 0u && vol[c] ? 1u : vol[c];
            if (c < 3u) {
                tick[c] = 0; mute[c] = 0; tp[c] = ch[c].per << 8;
                if (!glide || !sp[c])
                    sp[c] = tp[c];
            }
            if (c < 2u)
                ph[c] = 0;                      /* the chip restarts the duty's steps on a note: each starts alike */
        }
        if (c < 3u) {
            int32_t p = (int32_t)(sp[c] >> 8);
            if (sweep && (p < 8 || p > 2048))
                mute[c] = 1;                    /* swept out of the timer's range: the chip mutes it too */
            uint32_t st = tick[c] / rate, ns = arp[0], r;
            if (start && st == 0u)
                r = SEMI[start + 12];           /* START: the first step only, then the arp from its own first */
            else {
                st -= start != 0;
                if (order == 2u && ns > 2u) { st %= 2u * ns - 2u; if (st >= ns) st = 2u * ns - 2u - st; }   /* up and down */
                else st = order == 1u ? ns - 1u - st % ns : st % ns;
                r = arp[1u + st];
            }
            p = (int32_t)(((uint32_t)p * r) >> 16);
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
    for (c = 0; c < 2u; c++) {                  /* each pulse's duty, and how it moves */
        int32_t d = (int32_t)base[c];
        uint32_t s = tick[c] >> 3;              /* 1/30 s steps since the note-on */
        if (pwm == NES_PWM_LFO)
            d += PWM[lfo >> 30];
        else if (pwm == NES_PWM_BUZZ)
            d += (int32_t)(s & 1u);
        else if (pwm) {
            d += MACRO[pwm - NES_PWM_RISE][s > 2u ? 2u : s];
            d = d < 0 ? 0 : d;
        }
        dt[c] = DUTY[d & 3];
    }
    if (param[NES_MODE] == NES_UNI)
        inc[1] += (inc[1] >> 9) * (uint32_t)param[NES_DETUNE];   /* 3 cents a step up: the two pulses beat */
    if (!echo)
        eenv = 0;
    for (i = 0; i < n; i++) {
        uint32_t t, x, e1, d1;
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
            for (c = 0; c < 3u; c++) {
                if (!(++tick[c] & 3u) && sweep && !mute[c])   /* 60 Hz, as the games' own frame: 1.6 % of the period a step */
                    tp[c] = (uint32_t)((int32_t)tp[c] - (((int32_t)tp[c] * sweep) >> 6) - (c == 0u && sweep > 0 ? 256 : 0));
                    /* pulse 1 sweeps up one more: its adder negates in ones' complement, pulse 2's in two's */
                if (glide) {              /* the driver's portamento: a part of the way each tick */
                    int32_t d = (int32_t)(tp[c] - sp[c]);
                    sp[c] = d > -128 && d < 128 ? tp[c] : sp[c] + (uint32_t)((d * (16 - glide)) >> 7);
                } else
                    sp[c] = tp[c];
            }
            if (dron && !(++dtk & 3u) && !--dleft) {   /* the drum's next frame */
                if (++dstep < dn)
                    drum_step();
                else
                    dron = 0;
            }
            hist[hp & 127u] = (uint16_t)(env[0] | dt[0] << 4);
            hinc[hp++ & 127u] = inc[0];
            if (echo) {                         /* the games' echo: pulse 2 plays pulse 1 again, later and softer */
                uint32_t k = (hp - 1u - echo) & 127u;
                einc = hinc[k]; eenv = ((hist[k] & 15u) + 1u) >> 1; eduty = hist[k] >> 4;
            }
        }
        if (dplay && (dacc += dinc) >= 65536u) {   /* the DMC: a bit moves its level 2 up or down */
            dacc -= 65536u;
            if (dsrc[dpos >> 3] >> (dpos & 7u) & 1u) { if (dlev <= 125u) dlev += 2u; }
            else if (dlev >= 2u) dlev -= 2u;
            if (++dpos >= dlen)
                dplay = 0;
        }
        ph[0] += inc[0];
        ph[1] += echo ? einc : inc[1];          /* shortcut: the echo doesn't restart pulse 2's steps; do if it clicks */
        if (dron ? dtri : vol[NES_TRI])         /* released, the triangle stops where it is */
            ph[2] += dron ? dtinc : inc[2];
        for (nacc += dron ? dninc : ninc; nacc >= 65536u; nacc -= 65536u)   /* ponytail: the last step's bit, not their mean;
                                                 * average the steps if the top noise rates sound thin */
            lfsr = (lfsr >> 1) | (((lfsr ^ (lfsr >> (dron ? dtap : tap))) & 1u) << 14);
        t = ph[2] >> 27;
        t = t < 16u ? 15u - t : t - 16u;
        e1 = echo ? eenv : env[1];
        d1 = echo && !own2 ? eduty : dt[1];
        /* ponytail: the pulses step at 44.1 kHz, so the highest notes alias; render 4x and decimate if heard */
        x = PULSE_MIX[((dt[0] >> (ph[0] >> 29)) & 1u ? env[0] : 0u) + ((d1 >> (ph[1] >> 29)) & 1u ? e1 : 0u)]
          + TND_MIX[3u * t + 2u * (lfsr & 1u ? 0u : dron ? dvol : env[3]) + dlev];
        lp += (((int32_t)x << 8) - lp) >> 7;    /* the chip's output is one-sided: a 55 Hz high-pass centres it */
        out[2u * i] += (((int32_t)x - (lp >> 8)) * level) >> 4;
        out[2u * i + 1u] += (((int32_t)x - (lp >> 8)) * level) >> 4;
    }
}
