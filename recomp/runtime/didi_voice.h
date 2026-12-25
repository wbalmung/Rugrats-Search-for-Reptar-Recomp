/* DiDi's "Tommy!" (hub_table.h), made on the player's PC from the player's disc; included by spu.c. No audio is in this file.
   She says it in one cutscene only (CINEPAKC.BIN channel 2, "Tommy, you're too young for midnight snacks"), over loud
   music. The same music, sample for sample, runs under three other tracks (CINEPAKB channel 3, CINEPAKD channel 0,
   CINEPAKC channel 1), each with other talk on top. So: cut the same 1.1 s out of all four, and per moment and frequency
   take the music from the copy with the least on top, scale it to the level it has in her track (dv_gain: that track is
   compressed, the music ducks under her), subtract it, and turn down what is left where the music was the louder part.
   dv_make refuses the result if the music right after the word did not cancel (another disc version): she is silent then.
   RUGRATS_DVOICE=0 = off, RUGRATS_DVDUMP=<file> = the result as raw 16-bit mono at 37800 Hz (local checks only). */
enum { DV_N = 1024, DV_H = 256, DV_FR = 160, DV_LEN = (DV_FR - 1) * DV_H + DV_N, DV_BINS = DV_N / 2 + 1 };
enum { DV_FROM = 3330, DV_TO = 38300, DV_FADE = 662 };           /* the word inside the cut; 15 ms at 44100 Hz */
static const struct { const char *path; int chan, sector, skip; double scale; } dv_src[4] = {
    { "DATA/CINEMAT/CINEPAK/CINEPAKC.BIN", 2, 1557, 19664, 1 },  /* her track; first sector, samples to skip */
    { "DATA/CINEMAT/CINEPAK/CINEPAKB.BIN", 3, 1559, 19665, 1 / 3.05 },
    { "DATA/CINEMAT/CINEPAK/CINEPAKD.BIN", 0, 1553, 19665, 1 },
    { "DATA/CINEMAT/CINEPAK/CINEPAKC.BIN", 1, 1563, 18403, 1 / 1.82 },
};
static const short dv_gain[] = { 796, 784, 792, 569, 560, 557, 643, 691, 659, 653, 638, 607, 575, 531, 499, 487, 513, 532, 594, 626, 449, 348, 412, 433, 479, 461, 470, 472, 442, 449, 476, 484, 485, 488, 489, 505, 475, 475, 531, 495, 493 };                       /* x 100, every 4th frame */
#include <time.h>
typedef struct { double re, im; } DvC;
static int16_t *dv_word;
static int dv_n, dv_len, dv_pos = -1;

static int dv_cut(int s, double *out) {     /* DV_LEN samples of one track: 4-bit stereo XA, 37.8 kHz, both sides alike */
    static const int xk0[4] = { 0, 60, 115, 98 }, xk1[4] = { 0, 0, -52, -55 };
    uint32_t lba, size;
    uint8_t sec[2352];
    int32_t pv[2][2] = { { 0, 0 }, { 0, 0 } };
    int n = -dv_src[s].skip;
    if (!cd_disc_file(dv_src[s].path, &lba, &size)) return 0;
    for (uint32_t i = (uint32_t)dv_src[s].sector; i * 2048 < size && n < DV_LEN; i++) {
        if (!cd_disc_read(lba + i, sec)) return 0;
        if (!(sec[18] & 4) || sec[17] != dv_src[s].chan || (sec[19] & 0x15) != 1) continue;
        for (int g = 0; g < 18; g++) for (int pair = 0; pair < 4; pair++) {
            const uint8_t *gp = sec + 24 + g * 128;
            int32_t sum[28] = { 0 };
            for (int ch = 0; ch < 2; ch++) {
                const uint8_t hdr = gp[4 + pair * 2 + ch];
                int shift = hdr & 15; const int filt = (hdr >> 4) & 3;
                if (shift > 12) shift = 9;
                for (int k = 0; k < 28; k++) {
                    const uint8_t b = gp[16 + pair + k * 4];
                    int32_t v = (int16_t)((ch ? b >> 4 : b & 15) << 12) >> shift;
                    v += (pv[ch][0] * xk0[filt] + pv[ch][1] * xk1[filt] + 32) >> 6;
                    v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
                    pv[ch][1] = pv[ch][0]; pv[ch][0] = v;
                    sum[k] += v;
                }
            }
            for (int k = 0; k < 28; k++, n++) if (n >= 0 && n < DV_LEN) out[n] = sum[k] / 2 * dv_src[s].scale;
        }
    }
    return n >= DV_LEN;
}
static void dv_fft(DvC *a, int inverse) {   /* DV_N points, in place, not scaled */
    for (int i = 1, j = 0; i < DV_N; i++) {
        int bit = DV_N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { const DvC t = a[i]; a[i] = a[j]; a[j] = t; }
    }
    for (int len = 2; len <= DV_N; len <<= 1) {
        const double an = (inverse ? 2 : -2) * 3.14159265358979 / len, cs = cos(an), sn = sin(an);
        for (int i = 0; i < DV_N; i += len) {
            double wr = 1, wi = 0;
            for (int k = 0; k < len / 2; k++) {
                DvC *p = &a[i + k], *q = &a[i + k + len / 2];
                const double xr = q->re * wr - q->im * wi, xi = q->re * wi + q->im * wr;
                q->re = p->re - xr; q->im = p->im - xi; p->re += xr; p->im += xi;
                const double t = wr * cs - wi * sn; wi = wr * sn + wi * cs; wr = t;
            }
        }
    }
}
static double dv_sum9(const float *a, int f, int b) {            /* 3 x 3 around it, edges repeated */
    double s = 0;
    for (int i = -1; i <= 1; i++) for (int k = -1; k <= 1; k++) {
        const int y = f + i < 0 ? 0 : f + i >= DV_FR ? DV_FR - 1 : f + i, x = b + k < 0 ? 0 : b + k >= DV_BINS ? DV_BINS - 1 : b + k;
        s += a[y * DV_BINS + x];
    }
    return s;
}
static int dv_make(void) {
    static int tried;
    if (tried) return dv_len != 0;
    tried = 1;
    const clock_t t0 = clock();
    const char *e = getenv("RUGRATS_DVOICE");
    if (e && !atoi(e)) return 0;
    double *in = calloc(DV_LEN * 4, sizeof *in), *out = calloc(DV_LEN * 2, sizeof *out), *wt = out ? out + DV_LEN : NULL;
    DvC *r = malloc(sizeof *r * DV_FR * DV_BINS);
    float *pr = malloc(sizeof *pr * DV_FR * DV_BINS), *pn = malloc(sizeof *pn * DV_FR * DV_BINS);
    static DvC z[4][DV_N];
    int ok = in && out && r && pr && pn;
    double after = 0, was = 0, win[DV_N];
    for (int i = 0; i < DV_N; i++) win[i] = 0.5 - 0.5 * cos(2 * 3.14159265358979 * i / DV_N);
    for (int s = 0; ok && s < 4; s++) ok = dv_cut(s, in + s * DV_LEN);
    for (int f = 0; ok && f < DV_FR; f++) {
        const int n = sizeof dv_gain / sizeof *dv_gain, gi = f / 4;
        const double g0 = dv_gain[gi < n ? gi : n - 1], g1 = dv_gain[gi + 1 < n ? gi + 1 : n - 1], g = (g0 + (g1 - g0) * (f % 4) / 4) / 100;
        for (int s = 0; s < 4; s++) {
            for (int i = 0; i < DV_N; i++) { z[s][i].re = in[s * DV_LEN + f * DV_H + i] * win[i] * (s ? g : 1); z[s][i].im = 0; }
            dv_fft(z[s], 0);
        }
        for (int b = 0; b < DV_BINS; b++) {
            double m[4], sw = 0, nr = 0, ni = 0;
            int lo = 1;
            for (int s = 1; s < 4; s++) { m[s] = hypot(z[s][b].re, z[s][b].im); if (m[s] < m[lo]) lo = s; }
            for (int s = 1; s < 4; s++) {        /* the quietest copy, averaged with any that agrees with it */
                const double d = hypot(z[s][b].re - z[lo][b].re, z[s][b].im - z[lo][b].im) / (0.35 * m[lo] + 1e-6), w = exp(-d * d);
                sw += w; nr += w * z[s][b].re; ni += w * z[s][b].im;
            }
            nr /= sw; ni /= sw;
            const int at = f * DV_BINS + b;
            r[at].re = z[0][b].re - nr; r[at].im = z[0][b].im - ni;
            pr[at] = (float)(r[at].re * r[at].re + r[at].im * r[at].im); pn[at] = (float)(nr * nr + ni * ni);
            if (f >= DV_FR - 14 && f < DV_FR - 8) { after += pr[at]; was += z[0][b].re * z[0][b].re + z[0][b].im * z[0][b].im; }
        }
    }
    if (ok && after > was * 0.09) ok = 0;        /* the music did not cancel: not the audio this was made for */
    for (int f = 0; ok && f < DV_FR; f++) {
        for (int b = 0; b < DV_BINS; b++) {
            double k = 1 - 0.15 * dv_sum9(pn, f, b) / (dv_sum9(pr, f, b) + 1e-6);
            if (k < 0.06) k = 0.06;
            z[0][b].re = r[f * DV_BINS + b].re * k; z[0][b].im = r[f * DV_BINS + b].im * k;
            if (b && b < DV_N / 2) { z[0][DV_N - b].re = z[0][b].re; z[0][DV_N - b].im = -z[0][b].im; }
        }
        dv_fft(z[0], 1);
        for (int i = 0; i < DV_N; i++) { out[f * DV_H + i] += z[0][i].re / DV_N * win[i]; wt[f * DV_H + i] += win[i] * win[i]; }
    }
    if (ok && (dv_word = malloc(sizeof *dv_word * (DV_TO - DV_FROM))) != NULL) {
        for (int i = DV_FROM; i < DV_TO; i++) {
            const double v = out[i] / (wt[i] > 0.05 ? wt[i] : 0.05);
            dv_word[dv_n++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        dv_len = (int)((int64_t)(dv_n - 2) * 44100 / 37800);
        if ((e = getenv("RUGRATS_DVDUMP"))) { FILE *f = fopen(e, "wb"); if (f) { fwrite(dv_word, 2, (size_t)dv_n, f); fclose(f); } }
    }
    rt_logf("spu: DiDi's line %s (music left %.1f%%, %d ms)\n", dv_len ? "made" : "not found on this disc", was > 0 ? 100 * sqrt(after / was) : 100.0, (int)((clock() - t0) * 1000 / CLOCKS_PER_SEC));
    free(in); free(out); free(r); free(pr); free(pn);
    return dv_len != 0;
}
int spu_didi_line(int play) {     /* 0 = only get it ready */
    if (!dv_make()) return 0;
    if (play) dv_pos = 0;
    return 1;
}
static void dv_mix(int32_t *L, int32_t *R, int32_t g) {           /* per 44.1 kHz output sample; g = Dialogue volume, 32768 = 1 */
    if (dv_pos < 0) return;
    if (dv_pos >= dv_len) { dv_pos = -1; return; }
    const int32_t p = dv_pos++;
    const int64_t at = (int64_t)p * 37800;
    const int i = (int)(at / 44100), fr = (int)(at % 44100), left = dv_len - p;
    int32_t s = dv_word[i] + (int32_t)((int64_t)(dv_word[i + 1] - dv_word[i]) * fr / 44100);
    if (p < DV_FADE / 4) s = s * p / (DV_FADE / 4);               /* short: the T */
    if (left < DV_FADE) s = s * left / DV_FADE;
    s = (int32_t)((int64_t)s * g >> 15);
    *L += s; *R += s;
}
