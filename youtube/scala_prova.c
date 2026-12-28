/* scala_prova.c - controlla scala.h con immagini a caso contro un conto fatto pixel per pixel, e ne stampa l'impronta: sul PC (in C) e
 * sull'iPad (NEON) deve uscire la stessa.  scala_prova [tempi] */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "scala.h"
static double ora(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static uint32_t caso = 1; static int rnd(int n) { caso = caso * 1664525u + 1013904223u; return (caso >> 8) % n; }
static int campione(const uint8_t *p, int passo, int w, int h, int x, int y, int dw, int dh)       /* lento, scritto da zero: serve da confronto */
{
    double fx = (x + .5) * w / dw - .5, fy = (y + .5) * h / dh - .5; int a, b, c, d; double u, v;
    fx = fx < 0 ? 0 : fx > w - 1 ? w - 1 : fx; fy = fy < 0 ? 0 : fy > h - 1 ? h - 1 : fy;
    a = (int)fx; c = (int)fy; u = fx - a; v = fy - c; b = a + 1 < w ? a + 1 : a; d = c + 1 < h ? c + 1 : c;
    return (int)((p[c * passo + a] * (1 - u) + p[c * passo + b] * u) * (1 - v) + (p[d * passo + a] * (1 - u) + p[d * passo + b] * u) * v + .5);
}
static int sat(double v) { return v < 0 ? 0 : v > 255 ? 255 : (int)(v + .5); }
int main(int argc, char **argv __attribute__((unused)))
{
    static struct scala s; static uint8_t y[1960 * 1090], u[1000 * 545], v[1000 * 545]; static uint32_t o[1024 * 768 + 64]; uint32_t imp = 2166136261u; int g, i, x, peggio = 0; long righe = 0;
    static const int misure[][4] = {{640, 360, 1024, 576}, {640, 360, 768, 432}, {854, 480, 1024, 576}, {854, 480, 768, 432}, {426, 240, 1024, 576}, {640, 360, 640, 360}, {640, 360, 512, 288}, {480, 360, 768, 576}, {360, 640, 432, 768}, {202, 360, 431, 768}, {1280, 720, 1024, 576}, {640, 268, 1022, 428}, {1920, 1080, 1024, 576}};
    for (g = 0; g < (int)(sizeof misure / sizeof *misure) + 60; g++) {
        int n = sizeof misure / sizeof *misure, sw = g < n ? misure[g][0] : 2 + 2 * rnd(700), sh = g < n ? misure[g][1] : 2 + 2 * rnd(400), dw = g < n ? misure[g][2] : 16 + rnd(1008), dh = g < n ? misure[g][3] : 8 + rnd(700), py = sw + rnd(32), pc = (sw + 1) / 2 + rnd(32), k709 = g & 1, pieno = g % 5 == 4;
        if (dw * 19 < sw * 10) dw = (sw * 10 + 18) / 19;
        if (dw > 1024) dw = 1024;
        int liscio = g % 3;
        for (i = 0; i < sh; i++) for (x = 0; x < py; x++) y[i * py + x] = liscio ? (x * 3 + i * 2) / 4 : rnd(256);
        for (i = 0; i < (sh + 1) / 2; i++) for (x = 0; x < pc; x++) { u[i * pc + x] = liscio ? 255 - x / 2 : rnd(256); v[i * pc + x] = liscio ? x + i : rnd(256); }
        for (i = 0; i < 1024 * 768 + 64; i++) o[i] = 0x12345678;
        sc_prepara(&s, sw, sh, dw, dh, k709, pieno); sc_disegna(&s, y, py, u, v, pc, o, dw, 0, dh);
        for (i = 0; i < dw * dh; i++) imp = (imp ^ o[i]) * 16777619u;
        if (o[dw * dh] != 0x12345678) { printf("ERR scrive oltre la fine: %dx%d -> %dx%d\n", sw, sh, dw, dh); return 1; }
        if (argc < 2) for (i = 0; i < dh; i += 7) for (x = 0; x < dw; x += 3, righe++) {
            double l = pieno ? campione(y, py, sw, sh, x, i, dw, dh) : 1.164 * (campione(y, py, sw, sh, x, i, dw, dh) - 16), a = campione(u, pc, (sw + 1) / 2, (sh + 1) / 2, x / 2, i, (dw + 1) / 2, dh) - 128, b = campione(v, pc, (sw + 1) / 2, (sh + 1) / 2, x / 2, i, (dw + 1) / 2, dh) - 128, q = pieno ? 1 / 1.138 : 1, k = 0; int e;
            if (l < 0) l = 0;
            int r_ = sat(l + (k709 ? 1.793 : 1.596) * q * b), g_ = sat(l - (k709 ? .213 : .391) * q * a - (k709 ? .533 : .813) * q * b), b_ = sat(l + (k709 ? 2.112 : 2.018) * q * a); unsigned p = o[i * dw + x]; (void)k;
            e = abs((int)(p >> 16 & 255) - r_); if (e > peggio) peggio = e; e = abs((int)(p >> 8 & 255) - g_); if (e > peggio) peggio = e; e = abs((int)(p & 255) - b_); if (e > peggio) peggio = e;
            if (peggio > 9) { printf("ERR %dx%d -> %dx%d in %d,%d: %06x invece di %02x%02x%02x\n", sw, sh, dw, dh, x, i, p & 0xffffff, r_, g_, b_); return 1; }
        }
    }
    for (g = 0; g < 200; g++) {                 /* meta' misura: contro il conto per esteso, da un'altra parte e sul posto */
        int w = 1 + rnd(900), h = 1 + rnd(200), pp = w + rnd(20), po = (w + 1) / 2 + rnd(16), k; static uint8_t t[920 * 200];
        if (po > pp) po = pp;
        for (i = 0; i < pp * h; i++) y[i] = t[i] = rnd(256);
        for (i = 0; i < 1000 * 545; i++) u[i] = 77;
        sc_meta(t, pp, w, h, u, po); sc_meta(y, pp, w, h, y, po);
        for (i = 0; i < (h + 1) / 2; i++) for (x = 0; x < (w + 1) / 2; x++) {
            int a = 2 * i * pp + 2 * x, d = 2 * x + 1 < w, b = a + (2 * i + 1 < h ? pp : 0); k = d ? (t[a] + t[a + 1] + t[b] + t[b + 1] + 2) >> 2 : (t[a] + t[b] + 1) >> 1;
            if (u[i * po + x] != k || y[i * po + x] != k) { printf("ERR meta' di %dx%d in %d,%d\n", w, h, x, i); return 1; }
        }
        if (u[((h + 1) / 2 - 1) * po + (w + 1) / 2] != 77 && po > (w + 1) / 2) { printf("ERR meta' di %dx%d: scrive oltre la riga\n", w, h); return 1; }
        imp = (imp ^ u[rnd(po * ((h + 1) / 2))]) * 16777619u;
    }
    printf("OK  impronta %08x, scarto massimo %d su %ld pixel\n", imp, peggio, righe);
    if (argc > 1) for (g = 0; g < 7; g++) {
        double t; sc_prepara(&s, misure[g][0], misure[g][1], misure[g][2], misure[g][3], 1, 0); t = ora();
        for (i = 0; i < 20; i++) sc_disegna(&s, y, misure[g][0], u, v, misure[g][0] / 2, o, misure[g][2], 0, misure[g][3]);
        printf("%dx%d -> %dx%d: %.1f ms\n", misure[g][0], misure[g][1], misure[g][2], misure[g][3], (ora() - t) / 20);
    }
    if (argc > 1) { double t = ora(); for (i = 0; i < 20; i++) { sc_meta(y, 864, 854, 480, y + 960 * 540, 432); sc_meta(u, 432, 427, 240, v, 224); sc_meta(u, 432, 427, 240, v, 224); } printf("meta' di 854x480: %.1f ms\n", (ora() - t) / 20); }
    return 0;
}
