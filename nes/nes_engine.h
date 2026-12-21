/* SPDX-License-Identifier: GPL-3.0-only */
/* The NES APU (2A03) as a playable synth: two pulses, the triangle, the noise, the chip's own mix.
 * No host in here: tests/nes_host.c builds it on a computer. Integers only, no 64-bit division. */
#ifndef NES_ENGINE_H
#define NES_ENGINE_H
#include <stdint.h>

#define NES_SR 44100u

enum { NES_P1, NES_P2, NES_TRI, NES_NOI, NES_NCH };
enum { NES_DUTY, NES_DECAY, NES_MODE, NES_VIB, NES_ARP, NES_SWEEP, NES_ATTACK, NES_SUSTAIN, NES_RELEASE, NES_RATE,
       NES_DETUNE, NES_LEVEL, NES_VRATE, NES_VDELAY, NES_ORDER, NES_PWM, NES_NPARAM };   /* nes_set()'s params */
enum { NES_POLY, NES_PULSE, NES_TRIANGLE, NES_NOISE, NES_UNI, NES_NMODE };   /* NES_MODE: what channel 0 plays (UNI: both pulses, detuned) */
enum { NES_ARP_OFF, NES_ARP_OCT, NES_ARP_MAJ, NES_ARP_MIN, NES_ARP_5TH, NES_NARP };   /* a chord from one key, a step every 1/30 s */
extern const int8_t NES_LO[NES_NPARAM], NES_HI[NES_NPARAM];   /* duty 0..3, decay 0..15 (0 holds), mode, vibrato 0..15, arp, sweep -8..8 (+ up),
 * attack 0..15 (0 at once), sustain 0..15 (the level the decay stops at), release 0..15 (0 cuts), arp rate 1..8 (1/60 s a step),
 * detune 0..15 (UNI's second pulse, 3 cents a step), level 1..15, vibrato rate 1..15 Hz, its delay 0..15 (1/15 s a step),
 * the arp's order (up, down, both), pwm 0..1 (the duty steps at the vibrato's rate) */

/* main loop */
void nes_note(uint32_t ch, uint32_t key, uint32_t vel);   /* vel 0: off. ch 0: as NES_MODE says; 1 pulse 2, 2 triangle, 3 noise */
void nes_set(uint32_t param, int32_t val);                /* clamped to NES_LO..NES_HI */
int32_t nes_get(uint32_t param);
void nes_off(void);
uint32_t nes_active(void);                                /* bit c: channel c sounds now (for the screen) */
/* audio interrupt: adds n mono frames to both sides of out (L R, Q15) */
void nes_render(int32_t *out, uint32_t n);

#endif
