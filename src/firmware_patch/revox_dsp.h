/* Dual-Revox tape loop (Frippertronics / Discreet Music style), header-only so the
 * firmware patch and the host test compile the exact same code.
 *
 * Deck A records, the tape travels to deck B's playback head (the long delay), B's output
 * is mixed back into A's record input. Every pass goes through A's record electronics
 * (tape saturation, low cut, HF loss, hiss) and B's playback electronics (head bump, HF loss),
 * and both transports add wow and flutter, so repeats wear down like real tape.
 * TIME sets the distance between the decks (1.5 .. ~20 s). Moving it varispeeds the loop:
 * the read head glides at most +-0.5 samples/sample, so pitch bends while the length changes.
 * FEEDBACK sets regeneration; at the top it holds a loop almost indefinitely, limited by
 * the saturation and wear rather than blowing up.
 * Storage is 16-bit (1.92 MB for 20 s), cleared a slice per block so startup never stalls.
 */
#ifndef REVOX_DSP_H
#define REVOX_DSP_H
#include <stdint.h>

#define RVX_FS        48000
#define RVX_MIN_S     1.5f
#define RVX_CLEAR_PER_CALL 8192u     /* samples zeroed per audio block while starting */

typedef struct {
    int16_t *tape;
    uint32_t len;          /* samples in tape */
    uint32_t w;            /* record head */
    uint32_t cleared;      /* samples zeroed so far */
    float dly, dly_tgt, dly_max;
    float g, g_tgt;
    float wow_ph, flt_ph, wow2_ph, flt2_ph;
    float rec_lp, rec_hp_x, rec_hp_y, pb_lp, pb_lp2, pb_bump, pb_lpR, pb_lpR2;
    uint32_t rng;
    uint32_t snap;         /* set dly straight to target on first block */
} revox_t;

static inline float rvx_clamp(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float rvx_tri(float p) {               /* smooth triangle ~ sine, p in 0..1 */
    float t = p < 0.5f ? p * 4.0f - 1.0f : 3.0f - p * 4.0f;
    return t * (1.5f - 0.5f * t * t);
}
static inline float rvx_sat(float x) {               /* tape-ish soft saturation, |y| < 1 */
    x = rvx_clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);   /* Pade tanh */
}
static inline float rvx_noise(revox_t *r) {
    r->rng = r->rng * 1664525u + 1013904223u;
    return (float)(int32_t)r->rng * (1.0f / 2147483648.0f);
}

static inline void revox_init(revox_t *r, int16_t *tape, uint32_t len) {
    uint8_t *p = (uint8_t *)r;
    for (uint32_t i = 0; i < sizeof(*r); i++) p[i] = 0;
    r->tape = tape; r->len = len; r->rng = 0x2545F491u;
    r->dly_max = (float)len - 1200.0f;
    r->dly = r->dly_tgt = RVX_MIN_S * RVX_FS;
    r->wow2_ph = 0.31f; r->flt2_ph = 0.57f;
    r->snap = 1;
}

/* time, feedback 0..1. Quadratic taper gives fine control of the short (1.5-5 s) range. */
static inline void revox_set(revox_t *r, float time, float feedback) {
    time = rvx_clamp(time, 0.0f, 1.0f); feedback = rvx_clamp(feedback, 0.0f, 1.0f);
    float secs = RVX_MIN_S + 18.5f * time * time;
    r->dly_tgt = rvx_clamp(secs * RVX_FS, 4800.0f, r->dly_max);
    r->g_tgt = 1.0f * feedback;
    if (r->snap) { r->dly = r->dly_tgt; r->g = r->g_tgt; r->snap = 0; }
}

static inline float rvx_read(const revox_t *r, float back) {
    float rp = (float)r->w - back;
    if (rp < 0.0f) rp += (float)r->len;
    uint32_t i0 = (uint32_t)rp; float fr = rp - (float)i0;
    if (i0 >= r->len) i0 -= r->len;
    uint32_t i1 = i0 + 1u; if (i1 >= r->len) i1 = 0;
    float a = (float)r->tape[i0], b = (float)r->tape[i1];
    return (a + fr * (b - a)) * (1.0f / 32768.0f);
}

/* Returns 0 while the tape is still being cleared (output silence, nothing recorded). */
static inline int revox_ready(revox_t *r) {
    if (r->cleared >= r->len) return 1;
    uint32_t n = r->len - r->cleared; if (n > RVX_CLEAR_PER_CALL) n = RVX_CLEAR_PER_CALL;
    for (uint32_t i = 0; i < n; i++) r->tape[r->cleared + i] = 0;
    r->cleared += n;
    return 0;
}

static inline void revox_tick(revox_t *r, float x, float *outL, float *outR) {
    /* transport: varispeed glide of the head distance, limited to +-0.5 sample/sample */
    float step = 0.001f * (r->dly_tgt - r->dly);
    r->dly += rvx_clamp(step, -0.5f, 0.5f);
    r->g += 0.0002f * (r->g_tgt - r->g);

    /* wow (0.55 Hz, ~0.1 %) and flutter (6.3 Hz, ~0.05 %) per deck, combined at the B head */
    r->wow_ph += 0.55f / RVX_FS; if (r->wow_ph >= 1.0f) r->wow_ph -= 1.0f;
    r->flt_ph += 6.3f / RVX_FS;  if (r->flt_ph >= 1.0f) r->flt_ph -= 1.0f;
    r->wow2_ph += 0.43f / RVX_FS; if (r->wow2_ph >= 1.0f) r->wow2_ph -= 1.0f;
    r->flt2_ph += 7.1f / RVX_FS;  if (r->flt2_ph >= 1.0f) r->flt2_ph -= 1.0f;
    float modL = 14.0f * rvx_tri(r->wow_ph) + 0.6f * rvx_tri(r->flt_ph) + 9.0f * rvx_tri(r->wow2_ph);
    float modR = 14.0f * rvx_tri(r->wow_ph) + 0.6f * rvx_tri(r->flt2_ph) + 9.0f * rvx_tri(r->wow2_ph + (r->wow2_ph < 0.75f ? 0.25f : -0.75f));

    /* deck B playback head(s): L is the loop, R a second read 11 ms later with its own flutter */
    float bL = rvx_read(r, r->dly + 40.0f + modL);
    float bR = rvx_read(r, r->dly + 40.0f + 528.0f + modR);

    /* playback electronics: gentle head bump (~90 Hz) and HF roll-off (~11 kHz) */
    r->pb_bump += 0.0118f * (bL - r->pb_bump);
    r->pb_lp  += 0.75f * (bL + 0.25f * r->pb_bump - r->pb_lp);
    r->pb_lp2 += 0.75f * (r->pb_lp - r->pb_lp2);
    r->pb_lpR  += 0.75f * (bR + 0.25f * r->pb_bump - r->pb_lpR);
    r->pb_lpR2 += 0.75f * (r->pb_lpR - r->pb_lpR2);
    float playL = r->pb_lp2, playR = r->pb_lpR2;

    /* deck A record chain: input + regenerated loop -> saturation -> low cut -> HF loss -> hiss */
    float rec = 0.8f * x + r->g * playL;
    rec = rvx_sat(1.15f * rec) * 0.87f;
    float hp = rec - r->rec_hp_x + 0.996f * r->rec_hp_y;           /* ~30 Hz low cut */
    r->rec_hp_x = rec; r->rec_hp_y = hp;
    r->rec_lp += 0.62f * (hp - r->rec_lp);                          /* ~7.5 kHz per-pass HF loss */
    float wv = r->rec_lp + 0.00012f * rvx_noise(r);                 /* tape hiss, also dithers */
    int32_t q = (int32_t)(wv * 32767.0f);
    q = q > 32767 ? 32767 : (q < -32767 ? -32767 : q);
    r->tape[r->w] = (int16_t)q;
    r->w = (r->w + 1u >= r->len) ? 0u : r->w + 1u;

    *outL = playL; *outR = playR;
}
#endif
