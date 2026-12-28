/* scala.h - da un fotogramma YUV 4:2:0 a pixel XRGB della misura voluta, in un passaggio solo: ingrandimento sfumato (bilineare) e colori.
 * Le righe si allargano una volta sola e si tengono le ultime due: fra quelle si sfuma in verticale. Il colore ha meta' risoluzione, come nel
 * filmato. NEON sull'iPad; sul PC le stesse funzioni in C, con risultati identici (scala_prova.c). Pesi a 7 bit, 128 = tutto. */
#include <stdint.h>
#include <string.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#define SC_W 1024                               /* larghezza massima dell'uscita: un multiplo di 16 */
#define SC_S 2048                               /* e dell'ingresso */

struct sc_otto { uint8_t a[8], b[8], pa[8], pb[8]; };           /* otto pixel d'uscita: da quali due vicini, e quanto pesano */
struct sc_asse { int da, a; struct sc_otto t[SC_W / 8]; uint16_t o[SC_W / 8]; };
struct scala {
    int sw, sh, dw, dh; struct sc_asse y, c;
    int ky, kr, kgu, kgv, kb, nero;             /* i colori: a 6 bit, kb a 5 */
    uint8_t ly[2][SC_W + 16], lu[2][SC_W / 2 + 16], lv[2][SC_W / 2 + 16], my[SC_W + 16], mu[SC_W / 2 + 16], mv[SC_W / 2 + 16], orlo[SC_S / 2 + 48];
    int ny[2], nc[2];                           /* quali righe del filmato ci sono dentro; -1 nessuna */
};

/* da (larghezza del filmato) a (dell'uscita): il centro di ogni pixel d'uscita cade fra due del filmato */
static void sc_asse(struct sc_asse *x, int da, int a)
{
    int i, k;
    x->da = da; x->a = a;
    for (i = 0; i < a; i += 8) {
        struct sc_otto *t = &x->t[i / 8]; int base = -1;
        for (k = 0; k < 8; k++) {
            int64_t p = ((int64_t)(2 * (i + k) + 1) * da * 128 / (2 * a)) - 64; int s, f;
            if (p < 0) p = 0;
            if (p > (int64_t)(da - 1) * 128) p = (int64_t)(da - 1) * 128;
            s = (int)(p >> 7); f = (int)(p & 127);
            if (base < 0) base = s;
            t->a[k] = s - base; t->b[k] = s + (f > 0) - base; t->pa[k] = 128 - f; t->pb[k] = f;
        }
        x->o[i / 8] = base;
    }
}

/* meta' misura: la media di quattro pixel. Serve quando si rimpicciolisce piu' di due volte, dove sc_allarga non arriva (guarda 16 byte per farne 8), e
 * viene anche piu' pulito. Le misure dispari si arrotondano in su. o puo' essere p */
static void sc_meta(const uint8_t *p, int pp, int w, int h, uint8_t *o, int po)
{
    int r, i;
    for (r = 0; r < (h + 1) / 2; r++) {
        const uint8_t *a = p + (size_t)(2 * r) * pp, *b = 2 * r + 1 < h ? a + pp : a; uint8_t *d = o + (size_t)r * po; i = 0;
#ifdef __ARM_NEON
        for (; i + 16 <= w; i += 16) { vst1_u8(d + i / 2, vrshrn_n_u16(vpadalq_u8(vpaddlq_u8(vld1q_u8(a + i)), vld1q_u8(b + i)), 2)); __builtin_prefetch(a + i + 128); __builtin_prefetch(b + i + 128); }
#endif
        for (; i + 1 < w; i += 2) d[i / 2] = (a[i] + a[i + 1] + b[i] + b[i + 1] + 2) >> 2;
        if (w & 1) d[w / 2] = (a[w - 1] + b[w - 1] + 1) >> 1;
    }
}

/* bt709: la matrice dei colori; pieno: i valori vanno da 0 a 255 e non da 16 a 235 */
static void sc_prepara(struct scala *s, int sw, int sh, int dw, int dh, int bt709, int pieno)
{
    s->sw = sw; s->sh = sh; s->dw = dw; s->dh = dh;
    sc_asse(&s->y, sw, dw); sc_asse(&s->c, (sw + 1) / 2, (dw + 1) / 2);
    s->ny[0] = s->ny[1] = s->nc[0] = s->nc[1] = -1;
    s->nero = pieno ? 0 : 16; s->ky = pieno ? 64 : 75;
    if (bt709) { s->kr = pieno ? 101 : 115; s->kgu = pieno ? 12 : 14; s->kgv = pieno ? 30 : 34; s->kb = pieno ? 59 : 68; }
    else { s->kr = pieno ? 90 : 102; s->kgu = pieno ? 22 : 25; s->kgv = pieno ? 46 : 52; s->kb = pieno ? 57 : 65; }
}

/* una riga del filmato alla larghezza dell'uscita. Si leggono sempre 16 byte alla volta: vicino al bordo destro da una copia */
static void sc_allarga(struct scala *s, const struct sc_asse *x, const uint8_t *r, uint8_t *o)
{
    int n = (x->a + 7) / 8, i, sicuri = n;
    if (x->da == x->a) { memcpy(o, r, x->a); return; }
    while (sicuri > 0 && x->o[sicuri - 1] + 16 > x->da) sicuri--;
    if (sicuri < n) { int b = x->o[sicuri], l = x->da - b; memcpy(s->orlo, r + b, l); memset(s->orlo + l, r[x->da - 1], 24); }
#ifdef __ARM_NEON
    for (i = 0; i < n; i++) {
        const struct sc_otto *t = &x->t[i]; const uint8_t *p = i < sicuri ? r + x->o[i] : s->orlo + (x->o[i] - x->o[sicuri]);
        uint8x16_t q = vld1q_u8(p); uint8x8x2_t w = {{vget_low_u8(q), vget_high_u8(q)}}; uint16x8_t m;
        m = vmull_u8(vtbl2_u8(w, vld1_u8(t->a)), vld1_u8(t->pa));
        m = vmlal_u8(m, vtbl2_u8(w, vld1_u8(t->b)), vld1_u8(t->pb));
        vst1_u8(o + i * 8, vrshrn_n_u16(m, 7));
        __builtin_prefetch(p + 64);
    }
#else
    for (i = 0; i < n * 8; i++) {
        const struct sc_otto *t = &x->t[i / 8]; int k = i & 7; const uint8_t *p = i / 8 < sicuri ? r + x->o[i / 8] : s->orlo + (x->o[i / 8] - x->o[sicuri]);
        o[i] = (p[t->a[k]] * t->pa[k] + p[t->b[k]] * t->pb[k] + 64) >> 7;
    }
#endif
}
static const uint8_t *sc_sfuma(const uint8_t *a, const uint8_t *b, int f, uint8_t *o, int n)       /* a * (128 - f) + b * f */
{
    int i = 0;
    if (!f) return a;
    if (f == 128) return b;
#ifdef __ARM_NEON
    {   uint8x8_t pa = vdup_n_u8(128 - f), pb = vdup_n_u8(f);
        for (; i < n; i += 16) {
            uint8x16_t x = vld1q_u8(a + i), y = vld1q_u8(b + i);
            uint16x8_t l = vmlal_u8(vmull_u8(vget_low_u8(x), pa), vget_low_u8(y), pb), h = vmlal_u8(vmull_u8(vget_high_u8(x), pa), vget_high_u8(y), pb);
            vst1q_u8(o + i, vcombine_u8(vrshrn_n_u16(l, 7), vrshrn_n_u16(h, 7)));
        } }
#else
    for (; i < n; i++) o[i] = (a[i] * (128 - f) + b[i] * f + 64) >> 7;
#endif
    return o;
}
#ifndef __ARM_NEON
static uint8_t sc_8(int v) { v = (v > 32767 ? 32767 : v < -32768 ? -32768 : v) + 32; v >>= 6; return v < 0 ? 0 : v > 255 ? 255 : v; }
#endif
static void sc_colori(const struct scala *s, const uint8_t *y, const uint8_t *u, const uint8_t *v, uint32_t *o)
{
    int i, n = s->dw;
#ifdef __ARM_NEON
    uint8x8_t ky = vdup_n_u8(s->ky), al = vdup_n_u8(255); uint8x16_t nero = vdupq_n_u8(s->nero); uint8x8_t m = vdup_n_u8(128);
    int8x8_t kr = vdup_n_s8(s->kr), kgu = vdup_n_s8(s->kgu), kgv = vdup_n_s8(s->kgv), kb = vdup_n_s8(s->kb);
    uint32_t coda[16], *d = o;
    for (i = 0; i < n; i += 16) {
        uint8x16_t l = vqsubq_u8(vld1q_u8(y + i), nero); int8x8_t a = vreinterpret_s8_u8(vsub_u8(vld1_u8(u + i / 2), m)), b = vreinterpret_s8_u8(vsub_u8(vld1_u8(v + i / 2), m));
        int16x8_t y0 = vreinterpretq_s16_u16(vmull_u8(vget_low_u8(l), ky)), y1 = vreinterpretq_s16_u16(vmull_u8(vget_high_u8(l), ky));
        int16x8_t r = vmull_s8(b, kr), g = vmlal_s8(vmull_s8(a, kgu), b, kgv), w = vshlq_n_s16(vmull_s8(a, kb), 1);
        int16x8x2_t r2 = vzipq_s16(r, r), g2 = vzipq_s16(g, g), b2 = vzipq_s16(w, w); uint8x8x4_t p;
        if (i + 16 > n) d = coda;
        p.val[0] = vqrshrun_n_s16(vqaddq_s16(y0, b2.val[0]), 6); p.val[1] = vqrshrun_n_s16(vqsubq_s16(y0, g2.val[0]), 6); p.val[2] = vqrshrun_n_s16(vqaddq_s16(y0, r2.val[0]), 6); p.val[3] = al;
        vst4_u8((uint8_t *)d, p);
        p.val[0] = vqrshrun_n_s16(vqaddq_s16(y1, b2.val[1]), 6); p.val[1] = vqrshrun_n_s16(vqsubq_s16(y1, g2.val[1]), 6); p.val[2] = vqrshrun_n_s16(vqaddq_s16(y1, r2.val[1]), 6);
        vst4_u8((uint8_t *)(d + 8), p);
        if (d == coda) memcpy(o + i, coda, (n - i) * 4); else d += 16;
    }
#else
    for (i = 0; i < n; i++) {
        int l = y[i] > s->nero ? (y[i] - s->nero) * s->ky : 0, a = u[i / 2] - 128, b = v[i / 2] - 128;
        o[i] = 0xff000000u | sc_8(l + b * s->kr) << 16 | sc_8(l - (a * s->kgu + b * s->kgv)) << 8 | sc_8(l + a * s->kb * 2);
    }
#endif
}
/* la riga r del filmato, gia' larga giusta: una delle due tenute, o la meno utile si butta. tieni: l'altra che serve adesso */
static int sc_tieni(int *n, int r, int tieni) { int i = n[0] == r ? 0 : n[1] == r ? 1 : -1; if (i >= 0) return i; i = n[0] == tieni ? 1 : 0; n[i] = -2 - r; return i; }
static void sc_posto(int da, int a, int r, int *s, int *f)      /* riga d'uscita r: la riga s del filmato e quanto (0..127) di quella dopo */
{
    int64_t p = ((int64_t)(2 * r + 1) * da * 128 / (2 * a)) - 64;
    if (p < 0) p = 0;
    if (p > (int64_t)(da - 1) * 128) p = (int64_t)(da - 1) * 128;
    *s = (int)(p >> 7); *f = (int)(p & 127);
}
/* disegna le righe d'uscita da r0 a r1 (escluso) in o, distanti passo pixel */
static void sc_disegna(struct scala *s, const uint8_t *y, int py, const uint8_t *u, const uint8_t *v, int pc, uint32_t *o, int passo, int r0, int r1)
{
    int r, ch = (s->sh + 1) / 2;
    s->ny[0] = s->ny[1] = s->nc[0] = s->nc[1] = -1;             /* un fotogramma nuovo: le righe tenute non valgono piu' */
    for (r = r0; r < r1; r++) {
        int a, f, i, j; const uint8_t *ry, *ru, *rv;
        sc_posto(s->sh, s->dh, r, &a, &f);
        i = sc_tieni(s->ny, a, f ? a + 1 : -1); if (s->ny[i] != a) { sc_allarga(s, &s->y, y + a * py, s->ly[i]); s->ny[i] = a; }
        j = i; if (f) { j = sc_tieni(s->ny, a + 1, a); if (s->ny[j] != a + 1) { sc_allarga(s, &s->y, y + (a + 1) * py, s->ly[j]); s->ny[j] = a + 1; } }
        ry = sc_sfuma(s->ly[i], s->ly[j], f, s->my, s->dw);
        sc_posto(ch, s->dh, r, &a, &f);
        i = sc_tieni(s->nc, a, f ? a + 1 : -1); if (s->nc[i] != a) { sc_allarga(s, &s->c, u + a * pc, s->lu[i]); sc_allarga(s, &s->c, v + a * pc, s->lv[i]); s->nc[i] = a; }
        j = i; if (f) { j = sc_tieni(s->nc, a + 1, a); if (s->nc[j] != a + 1) { sc_allarga(s, &s->c, u + (a + 1) * pc, s->lu[j]); sc_allarga(s, &s->c, v + (a + 1) * pc, s->lv[j]); s->nc[j] = a + 1; } }
        ru = sc_sfuma(s->lu[i], s->lu[j], f, s->mu, (s->dw + 1) / 2); rv = sc_sfuma(s->lv[i], s->lv[j], f, s->mv, (s->dw + 1) / 2);
        sc_colori(s, ry, ru, rv, o + (size_t)(r - r0) * passo);
    }
}
