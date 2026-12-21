#include "spring.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>

static spring_tank_t T;

static void wav(const char *fn, float *L, float *R, int n) {
    FILE *f = fopen(fn, "wb");
    int ds = n * 4; int v;
    fwrite("RIFF", 1, 4, f); v = 36 + ds; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    v = 16; fwrite(&v, 4, 1, f); short s = 1; fwrite(&s, 2, 1, f); s = 2; fwrite(&s, 2, 1, f);
    v = 48000; fwrite(&v, 4, 1, f); v = 48000 * 4; fwrite(&v, 4, 1, f); s = 4; fwrite(&s, 2, 1, f);
    s = 16; fwrite(&s, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f);
    for (int i = 0; i < n; i++) {
        short a = (short)fmaxf(-32767, fminf(32767, L[i] * 32767)), b = (short)fmaxf(-32767, fminf(32767, R[i] * 32767));
        fwrite(&a, 2, 1, f); fwrite(&b, 2, 1, f);
    }
    fclose(f);
}

int main(void) {
    const int N = 48000 * 6, B = 32;
    float *in = calloc(N, 4), *L = calloc(N, 4), *R = calloc(N, 4);
    float settings[][2] = {{0, 0}, {0.5f, 0.5f}, {1, 1}, {0.2f, 1}, {1, 0}};
    for (int s = 0; s < 5; s++) {
        memset(in, 0, N * 4); in[100] = 1.0f;
        spring_init(&T); spring_set(&T, settings[s][0], settings[s][1]);
        for (int i = 0; i < N; i += B) spring_process(&T, in + i, L + i, R + i, B);
        float pk = 0, e1 = 0, e2 = 0; int nan = 0;
        for (int i = 0; i < N; i++) { float a = fabsf(L[i]); if (a > pk) pk = a; if (isnan(L[i])) nan = 1;
            if (i < 48000) e1 += L[i] * L[i]; else if (i >= 4 * 48000) e2 += L[i] * L[i]; }
        /* RT60 estimate via energy decay */
        double tot = 0; for (int i = 0; i < N; i++) tot += L[i] * L[i];
        double acc = tot; int rt = -1; for (int i = 0; i < N; i++) { acc -= L[i] * L[i]; if (acc < tot * 1e-6) { rt = i; break; } }
        printf("time=%.1f fb=%.1f peak=%.3f nan=%d tail(4-6s)/first=%.2e RT60~%.2fs\n",
               settings[s][0], settings[s][1], pk, nan, e2 / (e1 + 1e-20), rt / 48000.0);
    }
    /* loud sustained noise burst at max feedback: stability under drive */
    srand(1); spring_init(&T); spring_set(&T, 1, 1);
    for (int i = 0; i < N; i++) in[i] = i < 48000 * 2 ? ((rand() / (float)RAND_MAX) * 2 - 1) : 0;
    for (int i = 0; i < N; i += B) spring_process(&T, in + i, L + i, R + i, B);
    float pk = 0; for (int i = 0; i < N; i++) if (fabsf(L[i]) > pk) pk = fabsf(L[i]);
    printf("full-scale noise, max fb: peak=%.3f\n", pk);
    /* demo: plucked saw notes */
    memset(in, 0, N * 4);
    for (int n = 0; n < 4; n++) { float f = 110.0f * (n + 1); int st = n * 48000 * 3 / 2;
        for (int i = 0; i < 9000; i++) { float ph = fmodf(i * f / 48000.0f, 1.0f); in[st + i] = (2 * ph - 1) * 0.5f * expf(-i / 2500.0f); } }
    spring_init(&T); spring_set(&T, 0.5f, 0.6f);
    for (int i = 0; i < N; i += B) spring_process(&T, in + i, L + i, R + i, B);
    for (int i = 0; i < N; i++) { L[i] = 0.5f * in[i] + 0.6f * L[i]; R[i] = 0.5f * in[i] + 0.6f * R[i]; }
    wav("spring_demo.wav", L, R, N);
    memset(in, 0, N * 4); in[100] = 1; spring_init(&T); spring_set(&T, 0.5f, 0.5f);
    for (int i = 0; i < N; i += B) spring_process(&T, in + i, L + i, R + i, B);
    wav("spring_ir.wav", L, R, N);
    return 0;
}
