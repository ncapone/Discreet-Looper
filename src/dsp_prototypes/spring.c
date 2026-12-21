#include "spring.h"

/* tiny helpers, no libm */
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float softclip(float x) {             /* cubic soft limiter, |y| <= 2/3*1.5 */
    x = clampf(x, -1.5f, 1.5f);
    return x - (x * x * x) * (4.0f / 27.0f);
}
static inline float fsin_tri(float ph) {             /* cheap sine-ish LFO from phase 0..1 */
    float t = ph < 0.5f ? ph * 4.0f - 1.0f : 3.0f - ph * 4.0f;   /* triangle -1..1 */
    return t * (1.5f - 0.5f * t * t);                              /* soften corners */
}

static const float A_LOW  = -0.62f;   /* stretched allpass coefficient: sets dispersion */
static const float A_HIGH = -0.58f;   /* high-chirp allpass coefficient */
static const float LP_C   = 0.42f;    /* one-pole lowpass ~4.5 kHz at 48 kHz */

/* RBJ lowpass, fc 4 kHz, Q 0.707, fs 48 kHz (direct form I) */
static const float BQ_B0 = 0.0495005f, BQ_B1 = 0.0990011f, BQ_B2 = 0.0495005f;
static const float BQ_A1 = -1.2796324f, BQ_A2 = 0.4776346f;
static inline float biquad(float *z, float x) {
    float y = BQ_B0 * x + BQ_B1 * z[0] + BQ_B2 * z[1] - BQ_A1 * z[2] - BQ_A2 * z[3];
    z[1] = z[0]; z[0] = x; z[3] = z[2]; z[2] = y;
    return y;
}

static void spring_one_init(spring_t *s, float lfo_hz, float a_jit) {
    float *p = (float *)s;
    for (unsigned i = 0; i < sizeof(spring_t) / sizeof(float); i++) p[i] = 0.0f;
    s->ap_idx = 0; s->dw = 0;
    s->lfo_ph = a_jit;                                 /* different start phase per spring */
    s->lfo_inc = lfo_hz / (float)SPR_FS;
    s->delay_s = 1200.0f;
}

void spring_init(spring_tank_t *t) {
    spring_one_init(&t->s[0], 0.37f, 0.0f);
    spring_one_init(&t->s[1], 0.53f, 0.41f);
    t->time = 0.5f; t->feedback = 0.5f; t->drive_lp = 0.0f; t->seed = 0x1234567u;
}

void spring_set(spring_tank_t *t, float time, float feedback) {
    t->time = clampf(time, 0.0f, 1.0f);
    t->feedback = clampf(feedback, 0.0f, 1.0f);
    /* TIME -> extra loop delay 8..70 ms on top of the allpass dispersion (~25 ms).
       Second spring is ~1.27x longer for stereo decorrelation. */
    float d = 400.0f + t->time * 2950.0f;
    t->s[0].delay_s = d;
    t->s[1].delay_s = clampf(d * 1.27f, 16.0f, (float)(SPR_DMAX - 8));
}

static inline float spring_tick(spring_t *s, float x, float g) {
    /* ---- low-chirp branch: feedback loop around stretched-allpass cascade ---- */
    /* read modulated loop delay (linear interpolation) */
    s->lfo_ph += s->lfo_inc; if (s->lfo_ph >= 1.0f) s->lfo_ph -= 1.0f;
    float rd = s->delay_s + 3.0f * fsin_tri(s->lfo_ph);
    int   ri = (int)rd; float fr = rd - (float)ri;
    uint32_t p0 = (s->dw - (uint32_t)ri) & (SPR_DMAX - 1);
    uint32_t p1 = (p0 - 1u) & (SPR_DMAX - 1);
    float fb = s->dl[p0] + fr * (s->dl[p1] - s->dl[p0]);

    /* loop damping: two one-pole lowpasses (spring HF loss) */
    s->lp1 += LP_C * (fb - s->lp1);
    s->lp2 += LP_C * (s->lp1 - s->lp2);
    float u = x + g * softclip(s->lp2);

    /* stretched allpass cascade H(z) = (a + z^-K) / (1 + a z^-K) */
    unsigned idx = s->ap_idx;
    for (int i = 0; i < SPR_NLOW; i++) {
        float v = s->ap_buf[i][idx];
        float w = u - A_LOW * v;
        u = A_LOW * w + v;
        s->ap_buf[i][idx] = w;
    }
    s->ap_idx = (uint16_t)(idx + 1 >= SPR_K ? 0 : idx + 1);

    s->dl[s->dw] = u;
    s->dw = (s->dw + 1) & (SPR_DMAX - 1);
    float low = biquad(s->bq[1], biquad(s->bq[0], u));

    /* ---- high-chirp branch: plain first-order allpass cascade with light feedback ---- */
    float h = x * 0.25f + s->hfb * (0.55f * g);
    for (int i = 0; i < SPR_NHIGH; i++) {
        float y = A_HIGH * h + s->hp_x[i] - A_HIGH * s->hp_y[i];
        s->hp_x[i] = h; s->hp_y[i] = y; h = y;
    }
    s->hfb = h;

    return low + 0.18f * h;
}

void spring_process(spring_tank_t *t, const float *in, float *outL, float *outR, int n) {
    /* FEEDBACK knob -> loop gain 0.35..0.93 (kept below 1: a spring cannot drone forever) */
    float g = 0.35f + 0.58f * t->feedback;
    for (int k = 0; k < n; k++) {
        float x = in[k];
        /* DC blocker + gentle pre-emphasis lowpass on the drive (input transducer) */
        float y = x - t->s[0].dc_x + 0.995f * t->s[0].dc_y;
        t->s[0].dc_x = x; t->s[0].dc_y = y;
        t->drive_lp += 0.6f * (y - t->drive_lp);
        float d = t->drive_lp * 0.7f;
        float a = spring_tick(&t->s[0], d, g);
        float b = spring_tick(&t->s[1], d, g);
        outL[k] = softclip(0.85f * a + 0.28f * b);
        outR[k] = softclip(0.85f * b + 0.28f * a);
    }
}
