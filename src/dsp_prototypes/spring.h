/* Spring reverb for SYNTRX II firmware patch.
 * Model after Valimaki, Parker & Abel (2010), "Parametric spring reverberation effect":
 * per spring, a low-chirp branch (cascade of stretched first-order allpasses inside a
 * modulated feedback delay) plus a high-chirp branch (cascade of plain allpasses).
 * Two springs with different lengths give a decorrelated stereo tank.
 * Static memory only, no libc, no heap: safe to link into a bare-metal image.
 */
#ifndef SPRING_H
#define SPRING_H
#include <stdint.h>

#define SPR_FS          48000
#define SPR_NLOW        64      /* stretched allpass stages, low chirp branch */
#define SPR_K           6       /* allpass stretch factor (sets chirp cut-off ~ fs/(2K)) */
#define SPR_NHIGH       24      /* high-chirp allpass stages */
#define SPR_DMAX        4096    /* max loop delay, samples (~85 ms) */

typedef struct {
    float ap_buf[SPR_NLOW][SPR_K];   /* stretched allpass states */
    uint16_t ap_idx;
    float hp_x[SPR_NHIGH], hp_y[SPR_NHIGH];
    float dl[SPR_DMAX];               /* loop delay */
    uint32_t dw;
    float lp1, lp2, dc_x, dc_y, hfb;
    float lfo_ph, lfo_inc;
    float delay_s;                    /* loop delay in samples */
    float bq[2][4];                   /* 4th-order 4 kHz lowpass on low-chirp output */
} spring_t;

typedef struct {
    spring_t s[2];
    float time;      /* 0..1 : tank length */
    float feedback;  /* 0..1 : decay */
    float drive_lp;
    uint32_t seed;
} spring_tank_t;

void spring_init(spring_tank_t *t);
/* time, feedback 0..1 (from the FX knobs). Call once per block. */
void spring_set(spring_tank_t *t, float time, float feedback);
/* Mono in, wet-only stereo out (the SYNTRX FX outputs are wet only). */
void spring_process(spring_tank_t *t, const float *in, float *outL, float *outR, int n);

#endif
