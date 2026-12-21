/* SYNTRX II fw 1.05 patch: spring reverb mode, selected per patch from the config menu.
 * Linked at a fixed address after the stock image. No .data, no .bss: globals live in a
 * small RAM block that the stock startup code zeroes (its .bss end is moved to cover it),
 * spring buffers are claimed once from the firmware's own SDRAM heap (_sbrk).
 */
#include <stdint.h>

/* ---------------- addresses in the stock firmware (1.05) ---------------- */
typedef uint32_t (*fx_fn)(const int16_t *in, uint32_t *out, uint32_t nbytes);
#define STOCK_REV_TAPE   ((fx_fn)0x6000e7a9)          /* FX table index 2 */
#define STOCK_REV_BBD    ((fx_fn)0x6000e2dd)          /* FX table index 4 */
#define FW_SBRK          ((void *(*)(int))0x60018cf1) /* heap in SDRAM, 0x80000000..0x80800000 */
#define PATCH_REC        ((volatile uint8_t *)0x2000103c)   /* current patch record, 0x90 bytes */
#define REV_TYPE_OFS     0x8f                               /* spare byte: 0 = HALL, else SPRING */
#define KNOB_TIME        (*(volatile int16_t *)0x20000070)  /* TIME controller value, offset by 0x8000 */
#define KNOB_FEEDBACK    (*(volatile int16_t *)0x200000d4)  /* FEEDBACK controller value */

/* ---------------- spring model (mono, one spring) ---------------- */
#define NLOW   64
#define K      6
#define NHIGH  24
#define DMAX   4096

typedef struct {
    float ap[NLOW][K];
    float hx[NHIGH], hy[NHIGH];
    float dl[DMAX];
    float lp1, lp2, dcx, dcy, drv, hfb;
    float bq0[4], bq1[4];
    float lfo, dly, dly_tgt, g, g_tgt;
    uint32_t dw, api;
} spring_t;

typedef struct {          /* lives in zeroed RAM at 0x200176f8 (16 bytes, startup zeroes it) */
    spring_t *s;
    uint32_t failed;
    void *rvx;
    uint32_t rvx_failed;
} glob_t;
#define G ((glob_t *)0x200176f8)

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float softclip(float x) { x = clampf(x, -1.5f, 1.5f); return x - x * x * x * (4.0f / 27.0f); }
static inline float tri(float p) { float t = p < 0.5f ? p * 4.0f - 1.0f : 3.0f - p * 4.0f; return t * (1.5f - 0.5f * t * t); }
static inline float biquad(float *z, float x) {           /* RBJ lowpass 4 kHz, Q .707, 48 kHz */
    float y = 0.0495005f * x + 0.0990011f * z[0] + 0.0495005f * z[1] + 1.2796324f * z[2] - 0.4776346f * z[3];
    z[1] = z[0]; z[0] = x; z[3] = z[2]; z[2] = y; return y;
}

#define A_LOW  (-0.62f)
#define A_HIGH (-0.58f)
#define LP_C   0.42f

static void spring_reset(spring_t *s) {
    uint32_t *p = (uint32_t *)s;
    for (uint32_t i = 0; i < sizeof(spring_t) / 4; i++) p[i] = 0;
    s->dly = s->dly_tgt = 1200.0f; s->g = s->g_tgt = 0.6f;
}

static void spring_params(spring_t *s) {
    float t = ((float)KNOB_TIME + 32768.0f) * (1.0f / 65535.0f);
    float f = ((float)KNOB_FEEDBACK + 32768.0f) * (1.0f / 65535.0f);
    t = clampf(t, 0.0f, 1.0f); f = clampf(f, 0.0f, 1.0f);
    s->dly_tgt = 400.0f + 2950.0f * t;        /* loop delay 8..70 ms on top of ~25 ms dispersion */
    s->g_tgt = 0.35f + 0.58f * f;             /* decay ~0.2 s .. ~6 s, never self-oscillates */
}

static inline float spring_tick(spring_t *s, float x) {
    /* parameter smoothing, avoids zipper noise and delay-jump clicks */
    s->dly += 0.0005f * (s->dly_tgt - s->dly);
    s->g   += 0.0005f * (s->g_tgt - s->g);

    /* input: DC block + transducer lowpass */
    float y = x - s->dcx + 0.995f * s->dcy; s->dcx = x; s->dcy = y;
    s->drv += 0.6f * (y - s->drv);
    float d = s->drv * 0.7f;

    /* modulated loop delay read (linear interpolation) */
    s->lfo += 0.37f / 48000.0f; if (s->lfo >= 1.0f) s->lfo -= 1.0f;
    float rd = s->dly + 3.0f * tri(s->lfo);
    int ri = (int)rd; float fr = rd - (float)ri;
    uint32_t p0 = (s->dw - (uint32_t)ri) & (DMAX - 1), p1 = (p0 - 1u) & (DMAX - 1);
    float fb = s->dl[p0] + fr * (s->dl[p1] - s->dl[p0]);
    s->lp1 += LP_C * (fb - s->lp1);
    s->lp2 += LP_C * (s->lp1 - s->lp2);
    float u = d + s->g * softclip(s->lp2);

    /* low-chirp: stretched first-order allpass cascade */
    uint32_t idx = s->api;
    for (int i = 0; i < NLOW; i++) {
        float v = s->ap[i][idx];
        float w = u - A_LOW * v;
        u = A_LOW * w + v;
        s->ap[i][idx] = w;
    }
    s->api = (idx + 1 >= K) ? 0 : idx + 1;
    s->dl[s->dw] = u;
    s->dw = (s->dw + 1) & (DMAX - 1);
    float low = biquad(s->bq1, biquad(s->bq0, u));

    /* high-chirp: plain allpass cascade with light feedback */
    float h = d * 0.25f + s->hfb * (0.55f * s->g);
    for (int i = 0; i < NHIGH; i++) {
        float o = A_HIGH * h + s->hx[i] - A_HIGH * s->hy[i];
        s->hx[i] = h; s->hy[i] = o; h = o;
    }
    s->hfb = h + 1e-20f;   /* keep out of denormals */
    return low + 0.18f * h;
}

static spring_t *spring_get(void) {
    if (G->s) return G->s;
    if (G->failed) return 0;
    uint8_t *p = (uint8_t *)FW_SBRK((int)sizeof(spring_t) + 32);
    if (p == (uint8_t *)-1 || p == 0) { G->failed = 1; return 0; }
    p = (uint8_t *)(((uintptr_t)p + 31) & ~(uintptr_t)31);
    spring_reset((spring_t *)p);
    G->s = (spring_t *)p;
    return G->s;
}

/* Same contract as the stock FX: in = interleaved int16 stereo (reads 2nd slot, like stock),
   out = one 32-bit word per frame with the same int16 in both halves, returns clip flag. */
static uint32_t spring_fx(const int16_t *in, uint32_t *out, uint32_t nbytes) {
    spring_t *s = spring_get();
    if (!s) return STOCK_REV_TAPE(in, out, nbytes);
    spring_params(s);
    uint32_t clip = 0, n = nbytes >> 2;
    for (uint32_t i = 0; i < n; i++) {
        float x = (float)in[2 * i + 1] * (1.0f / 32768.0f);
        float yv = softclip(2.0f * spring_tick(s, x));
        if (yv >= 0.99f || yv <= -0.99f) clip = 1;
        int32_t q = (int32_t)(yv * 32767.0f);
        out[i] = ((uint32_t)q & 0xffffu) | ((uint32_t)q << 16);
    }
    return clip;
}

static inline int spring_selected(void) { return PATCH_REC[REV_TYPE_OFS] != 0; }

__attribute__((used, section(".text.entry_tape")))
uint32_t rev_dispatch_tape(const int16_t *in, uint32_t *out, uint32_t nbytes) {
    return spring_selected() ? spring_fx(in, out, nbytes) : STOCK_REV_TAPE(in, out, nbytes);
}

__attribute__((used, section(".text.entry_bbd")))
uint32_t rev_dispatch_bbd(const int16_t *in, uint32_t *out, uint32_t nbytes) {
    return spring_selected() ? spring_fx(in, out, nbytes) : STOCK_REV_BBD(in, out, nbytes);
}

/* ================= dual-Revox tape loop (delay slot) ================= */
#include "revox_dsp.h"
#define STOCK_DLY_TAPE   ((fx_fn)0x6000dfe1)          /* FX table index 1 */
#define STOCK_DLY_BBD    ((fx_fn)0x6000deb1)          /* FX table index 3 */
#define DLY_TYPE_OFS     0x8e                         /* spare byte: 0 = stock delay, else Revox */

static revox_t *revox_get(void) {
    if (G->rvx) return (revox_t *)G->rvx;
    if (G->rvx_failed) return 0;
    static const uint32_t secs[3] = {20, 10, 5};    /* fall back to a shorter tape if the heap is short */
    for (int i = 0; i < 3; i++) {
        uint32_t len = secs[i] * RVX_FS + 1200u;
        uint8_t *p = (uint8_t *)FW_SBRK((int)(sizeof(revox_t) + len * 2u + 32u));
        if (p == (uint8_t *)-1 || p == 0) continue;
        p = (uint8_t *)(((uintptr_t)p + 31) & ~(uintptr_t)31);
        revox_t *r = (revox_t *)p;
        revox_init(r, (int16_t *)(p + ((sizeof(revox_t) + 31u) & ~31u)), len);
        G->rvx = r;
        return r;
    }
    G->rvx_failed = 1;
    return 0;
}

static uint32_t revox_fx(const int16_t *in, uint32_t *out, uint32_t nbytes, fx_fn fallback) {
    revox_t *r = revox_get();
    if (!r) return fallback(in, out, nbytes);
    float t = ((float)KNOB_TIME + 32768.0f) * (1.0f / 65535.0f);
    float f = ((float)KNOB_FEEDBACK + 32768.0f) * (1.0f / 65535.0f);
    revox_set(r, t, f);
    uint32_t n = nbytes >> 2;
    if (!revox_ready(r)) { for (uint32_t i = 0; i < n; i++) out[i] = 0; return 0; }
    uint32_t clip = 0;
    for (uint32_t i = 0; i < n; i++) {
        float L, R;
        revox_tick(r, (float)in[2 * i + 1] * (1.0f / 32768.0f), &L, &R);
        L = softclip(1.25f * L); R = softclip(1.25f * R);
        if (L >= 0.99f || L <= -0.99f || R >= 0.99f || R <= -0.99f) clip = 1;
        int32_t ql = (int32_t)(L * 32767.0f), qr = (int32_t)(R * 32767.0f);
        out[i] = ((uint32_t)ql & 0xffffu) | ((uint32_t)qr << 16);
    }
    return clip;
}

static inline int revox_selected(void) { return PATCH_REC[DLY_TYPE_OFS] != 0; }

__attribute__((used, section(".text.entry_dtape")))
uint32_t dly_dispatch_tape(const int16_t *in, uint32_t *out, uint32_t nbytes) {
    return revox_selected() ? revox_fx(in, out, nbytes, STOCK_DLY_TAPE) : STOCK_DLY_TAPE(in, out, nbytes);
}

__attribute__((used, section(".text.entry_dbbd")))
uint32_t dly_dispatch_bbd(const int16_t *in, uint32_t *out, uint32_t nbytes) {
    return revox_selected() ? revox_fx(in, out, nbytes, STOCK_DLY_BBD) : STOCK_DLY_BBD(in, out, nbytes);
}
