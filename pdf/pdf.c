/* pdf.c - i PDF sull'iPad: lo stesso programma di ../foto/foto.c, piu' MuPDF 1.28.7 (AGPL-3.0, https://mupdf.com).
 *
 * Una pagina si chiede come un'immagine, col percorso FILE#N (N da 0). Comandi in piu':
 *   P PERCORSO     apre il documento; evento  P pagine  (0 = non si apre, -1 = vuole una password)
 *   I USCITA       l'indice del documento, righe  livello TAB pagina TAB titolo; evento  I righe
 *   T USCITA       il testo, un capoverso per riga e "# " davanti ai titoli; in USCITA.p dove comincia ogni pagina, un numero per
 *                  riga; eventi  T percento, poi  T -byte  alla fine
 *   L N x y        il collegamento sotto un punto della pagina N (millesimi di larghezza e altezza): evento  L pagina  o  L -1 indirizzo
 * Tra un comando e l'altro prepara la pagina seguente: girando avanti e' gia' pronta. */
#define _GNU_SOURCE
#define CON_PDF
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <mupdf/fitz.h>
#include "../foto/foto.c"

static fz_context *cx; static fz_document *dc; static char dp[600]; static int dn;
static struct { uint32_t *p; int n, bw, bh, w, h; unsigned eta; } pronte[4]; static unsigned eta;     /* pagine gia' disegnate */
static int ult_n = -1, ult_bw, ult_bh, ult_k;       /* l'ultima chiesta, e quante insieme */

static void zitto(void *u, const char *s) { (void)u; (void)s; }
static void butta(void) { for (int i = 0; i < 4; i++) { free(pronte[i].p); pronte[i].p = 0; } ult_n = -1; }
static int pdf_apri(const char *path)
{
    if (!cx) {
        struct rlimit r = { 150u << 20, 150u << 20 }; if (sizeof(long) == 4) setrlimit(RLIMIT_AS, &r);        /* un file malfatto non deve mangiarsi l'iPad */
        if (!(cx = fz_new_context(0, 0, 16 << 20))) return 0;
        fz_set_warning_callback(cx, zitto, 0); fz_set_error_callback(cx, zitto, 0);
        fz_register_document_handlers(cx);
    }
    if (!strcmp(dp, path)) return dn;
    butta(); fz_drop_document(cx, dc); dc = 0; dn = 0; snprintf(dp, sizeof dp, "%s", path);
    fz_try(cx) { dc = fz_open_document(cx, path); dn = fz_needs_password(cx, dc) ? -1 : fz_count_pages(cx, dc); }
    fz_catch(cx) { fz_ignore_error(cx); dn = 0; }
    if (dn > 9999) dn = 9999;
    return dn;
}
static int pdf_e(const char *path) { const char *q = strrchr(path, '#'); return q && q > path && q[1] >= '0' && q[1] <= '9'; }

static uint32_t *disegna(int i, int bw, int bh, double max, int *w, int *h, fz_cookie *ck)
{
    fz_page *pg = 0; fz_pixmap *pm = 0; fz_device *dv = 0; uint32_t *o = 0; int rotto = 0;
    fz_var(pg); fz_var(pm); fz_var(dv); fz_var(o);
    fz_try(cx) {
        pg = fz_load_page(cx, dc, i);
        fz_rect r = fz_bound_page(cx, pg); double rw = r.x1 - r.x0, rh = r.y1 - r.y0, s;
        if (!(rw >= 1 && rh >= 1 && rw < 1e5 && rh < 1e5)) fz_throw(cx, FZ_ERROR_GENERIC, "misura");
        s = max > 0 ? fmin(sqrt(max * .995 / (rw * rh)), 5) : fmin(bw / rw, bh / rh);
        *w = fmax(1, rw * s + .01); *h = fmax(1, rh * s + .01);
        if (!(o = malloc((size_t)*w * *h * 4))) fz_throw(cx, FZ_ERROR_SYSTEM, "memoria");
        memset(o, 255, (size_t)*w * *h * 4);        /* foglio bianco */
        pm = fz_new_pixmap_with_data(cx, fz_device_bgr(cx), *w, *h, 0, 1, *w * 4, (unsigned char *)o);
        dv = fz_new_draw_device(cx, fz_concat(fz_translate(-r.x0, -r.y0), fz_scale(*w / rw, *h / rh)), pm);
        fz_run_page(cx, pg, dv, fz_identity, ck);
        fz_close_device(cx, dv);
    }
    fz_always(cx) { fz_drop_device(cx, dv); fz_drop_pixmap(cx, pm); fz_drop_page(cx, pg); }
    fz_catch(cx) { fz_ignore_error(cx); rotto = 1; }
    if (rotto || (ck && ck->abort)) { free(o); o = 0; }
    return o;
}
static int trova(int n, int bw, int bh) { for (int i = 0; i < 4; i++) if (pronte[i].p && pronte[i].n == n && pronte[i].bw == bw && pronte[i].bh == bh) return i; return -1; }
static void tieni(uint32_t *p, int n, int bw, int bh, int w, int h)
{
    int i, v = 0;
    for (i = 0; i < 4; i++) { if (!pronte[i].p) { v = i; break; } if (pronte[i].eta < pronte[v].eta) v = i; }
    free(pronte[v].p); pronte[v].p = p; pronte[v].n = n; pronte[v].bw = bw; pronte[v].bh = bh; pronte[v].w = w; pronte[v].h = h; pronte[v].eta = ++eta;
}
static uint32_t *pdf_pagina(const char *path, int bw, int bh, double max, int *w, int *h)      /* il chiamante la libera */
{
    char f[600]; const char *q = strrchr(path, '#'); int i = atoi(q + 1), k; uint32_t *o, *c;
    snprintf(f, sizeof f, "%.*s", (int)(q - path), path);
    if (i < 0 || i >= pdf_apri(f)) return 0;
    if (max > 0) return disegna(i, 0, 0, max, w, h, 0);
    ult_k = ult_n >= 0 && i == ult_n + 1 && bw == ult_bw && bh == ult_bh && ult_k == 1 ? 2 : 1; ult_n = i; ult_bw = bw; ult_bh = bh;
    if ((k = trova(i, bw, bh)) < 0) {
        if (!(o = disegna(i, bw, bh, 0, w, h, 0))) return 0;
        tieni(o, i, bw, bh, *w, *h); k = trova(i, bw, bh);
    }
    pronte[k].eta = ++eta; *w = pronte[k].w; *h = pronte[k].h;
    if ((c = malloc((size_t)*w * *h * 4))) memcpy(c, pronte[k].p, (size_t)*w * *h * 4);
    return c;
}

/* mentre l'utente legge: le pagine dopo. Se arriva un comando si smette subito. */
static fz_cookie ck;
static void guarda(int s) { struct pollfd p = { 0, POLLIN, 0 }; int e = errno; (void)s; if (poll(&p, 1, 0) > 0) ck.abort = 1; errno = e; }
static int pdf_attesa(void)
{
    struct pollfd p = { 0, POLLIN, 0 }; int i, w, h; uint32_t *o;
    if (!dc || ult_n < 0 || poll(&p, 1, 0)) return 0;
    for (i = 1; i <= ult_k; i++) if (ult_n + i < dn && trova(ult_n + i, ult_bw, ult_bh) < 0) {
        struct itimerval t = { { 0, 60000 }, { 0, 60000 } }, z = { { 0, 0 }, { 0, 0 } }; struct sigaction a; int n = ult_n + i;
        memset(&a, 0, sizeof a); a.sa_handler = guarda; a.sa_flags = SA_RESTART; sigaction(SIGALRM, &a, 0);
        memset(&ck, 0, sizeof ck); setitimer(ITIMER_REAL, &t, 0); o = disegna(n, ult_bw, ult_bh, 0, &w, &h, &ck); setitimer(ITIMER_REAL, &z, 0);
        if (o) tieni(o, n, ult_bw, ult_bh, w, h); else if (!ck.abort) { dn = n < dn && !poll(&p, 1, 0) ? dn : dn; return 0; }     /* pagina rotta: si dira' quando la si apre */
        return ck.abort ? 0 : 1;
    }
    return 0;
}

static void riga(FILE *f, const char *s, int max) { int k = 0; for (; s && *s && k < max; s++, k++) fputc((unsigned char)*s < 32 ? ' ' : *s, f); while (s && (*s & 0xC0) == 0x80) fputc(*s++, f); }
static int voci;
static void voce(FILE *f, fz_outline *o, int liv)
{
    for (; o && voci < 1500; o = o->next) {
        int n = fz_page_number_from_location(cx, dc, o->page);
        if (o->title && o->title[0]) { fprintf(f, "%d\t%d\t", liv, n < 0 ? 0 : n); riga(f, o->title, 180); fputc('\n', f); voci++; }
        if (o->down && liv < 4) voce(f, o->down, liv + 1);
    }
}
static int indice(const char *out)
{
    fz_outline *o = 0; FILE *f = fopen(out, "w");
    voci = 0; if (!f) return 0;
    fz_var(o);
    fz_try(cx) { o = fz_load_outline(cx, dc); voce(f, o, 0); }
    fz_always(cx) fz_drop_outline(cx, o);
    fz_catch(cx) fz_ignore_error(cx);
    fclose(f); return voci;
}
static void utf(FILE *f, int c)
{
    if (c < 32 || c == 0xA0 || (c >= 0x2000 && c <= 0x200A)) c = ' ';
    if (c == 0xAD || c == 0x200B || c == 0xFEFF || (c >= 0xE000 && c < 0xF900)) return;       /* invisibili, e segni di caratteri inventati */
    if (c < 0x80) fputc(c, f);
    else if (c < 0x800) { fputc(0xC0 | c >> 6, f); fputc(0x80 | (c & 63), f); }
    else if (c < 0x10000) { fputc(0xE0 | c >> 12, f); fputc(0x80 | (c >> 6 & 63), f); fputc(0x80 | (c & 63), f); }
}
/* ---- il testo: un capoverso per riga. MuPDF da' le righe stampate; qui si rimettono insieme i capoversi, si riconoscono i titoli dalla
 * misura e dal grassetto, e si tolgono numeri di pagina e scritte che si ripetono in cima e in fondo alle pagine */
#define RIGHE 3000
typedef struct { fz_stext_line *l; float x0, x1, y, m, w1; int n, pri, sec, ult, gr, mono, num, tit, primo; } rg;      /* m misura, w1 larghezza della prima parola, gr grassetto, mono a passo fisso (codice) */
static rg rr[RIGHE]; static int nr, tutto_mono;
static char orlo[4][12][40]; static int norlo[4];       /* scritte agli orli: [0] questa pagina, [1] e [2] le due prima, [3] quelle ripetute nelle prime pagine */
static int minu(int c) { return (c >= 'a' && c <= 'z') || (c >= 0xDF && c < 0x100 && c != 0xF7); }
static int cifra(int c) { return c >= '0' && c <= '9'; }
static int trat(int c) { return c == '-' || c == 0xAD || c == 0x2010; }
static int leggi_riga(fz_stext_line *l, rg *r)
{
    fz_stext_char *c, *u = 0; int gr = 0, parola = 1, tot = 0; float s = 0, p0 = 1e9, p1 = 0;     /* p0, p1: il passo piu' corto e il piu' lungo */
    memset(r, 0, sizeof *r); r->l = l;
    if (l->wmode || l->dir.x < .9f) return 0;
    for (c = l->first_char; c; c = c->next) {
        if (c->next) { float p = c->next->origin.x - c->origin.x; if (p < p0) p0 = p; if (p > p1) p1 = p; tot++; }
        if (c->c <= 32 || c->c == 0xA0) { if (r->n) parola = 0; continue; }
        if (!r->n) { r->pri = c->c; r->x0 = c->quad.ul.x; r->y = c->origin.y; } else if (r->n == 1) r->sec = c->c;
        r->n++; s += c->size; gr += (c->flags & FZ_STEXT_BOLD) != 0; u = c; if (parola) r->w1 = c->quad.ur.x - r->x0;
    }
    if (!u) return 0;
    r->x1 = u->quad.ur.x; r->ult = u->c; r->m = s / r->n; r->gr = gr >= r->n * .9; r->mono = (tot > 5 && p1 - p0 < r->m * .04) || (l->first_char->font && fz_font_is_monospaced(cx, l->first_char->font)); return r->m > .5 && r->m < 500 && fabs(r->y) < 1e5;
}
static void impronta(const rg *r, char *o)      /* la scritta senza spazi, con ogni numero ridotto a un # */
{
    int n = 0, k = 0;
    for (fz_stext_char *c = r->l->first_char; c && n < 38; c = c->next) if (c->c > 32) { if (!cifra(c->c)) o[n++] = c->c < 127 ? c->c : '?'; else if (!k) o[n++] = '#'; k = cifra(c->c); }
    o[n] = 0;
}
static int in_orlo(const char *s, int k) { for (int i = 0; i < norlo[k]; i++) if (!strcmp(orlo[k][i], s)) return 1; return 0; }
static void metti_orlo(const char *s, int k) { if (norlo[k] < 12 && !in_orlo(s, k)) strcpy(orlo[k][norlo[k]++], s); }
static int all_orlo(const rg *r, fz_rect b) { float h = (b.y1 - b.y0) * .14; return r->n < 100 && (r->y < b.y0 + h || r->y > b.y1 - h); }
static float corpo(void)                        /* la misura dei caratteri del testo normale: la piu' usata nelle prime pagine */
{
    static int q[200]; int i, m = 0, mo = 0, al = 0; rg r; char s[40];
    memset(q, 0, sizeof q); memset(norlo, 0, sizeof norlo);
    for (i = 0; i < dn && i < 12; i++) {
        fz_stext_page *st = 0; fz_stext_options op = { 0 };
        fz_var(st);
        fz_try(cx) {
            norlo[0] = 0; st = fz_new_stext_page_from_page_number(cx, dc, i, &op);
            for (fz_stext_block *b = st->first_block; b; b = b->next) if (b->type == FZ_STEXT_BLOCK_TEXT)
                for (fz_stext_line *l = b->u.t.first_line; l; l = l->next) if (leggi_riga(l, &r)) {
                    if (r.m < 100) q[(int)(r.m * 2 + .5)] += r.n;
                    if (r.mono) mo += r.n; else al += r.n;
                    if (all_orlo(&r, st->mediabox)) { impronta(&r, s); if (in_orlo(s, 1) || in_orlo(s, 2)) metti_orlo(s, 3); metti_orlo(s, 0); }
                }
        }
        fz_always(cx) fz_drop_stext_page(cx, st);
        fz_catch(cx) fz_ignore_error(cx);
        memcpy(orlo[2], orlo[1], sizeof orlo[1]); norlo[2] = norlo[1]; memcpy(orlo[1], orlo[0], sizeof orlo[0]); norlo[1] = norlo[0];
    }
    norlo[0] = norlo[1] = norlo[2] = 0; tutto_mono = mo > al;
    for (i = 0; i < 200; i++) if (q[i] > q[m]) m = i;
    return q[m] ? m / 2. : 0;
}
static int elenco(const rg *r)                  /* comincia con un pallino, un trattino o un numero: e' una voce a se' */
{
    int c = r->pri, d = r->sec;
    if (c == 0x2022 || c == 0x25CF || c == 0x25AA || c == 0x25A0 || c == 0x25E6 || c == 0x2023 || c == 0xB7 || (c >= 0xF000 && c < 0xF900) || ((c == '-' || c == '*' || c == 0x2013 || c == 0x2014) && r->w1 < r->m * 1.2)) return 1;
    if (cifra(c) || (d == ')' && c > 32 && c < 127)) for (fz_stext_char *k = r->l->first_char; k; k = k->next) { if (k->c <= 32 || cifra(k->c)) continue; if (k->c == '.' || k->c == ')') return !k->next || !cifra(k->next->c) || r->w1 < r->m * 4; if (!cifra(k->c) && k->c != c) return 0; }
    return 0;
}
static int fine_frase(int c) { return c == '.' || c == ':' || c == '!' || c == '?' || c == 0x201D || c == 0xBB || c == 0x2026; }
static float gtip;                              /* la distanza piu' comune fra due righe della pagina */
static int per_dist(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
static int piena(const rg *a, const rg *b)      /* la prima parola di B, in fondo ad A, non ci stava: si e' andati a capo per forza */
{
    float dx = a->x1; int i;
    for (i = 0; i < nr; i++) if (fabsf(rr[i].x0 - a->x0) < a->m * 4 && rr[i].x1 > dx && fabsf(rr[i].m - a->m) < a->m * .13 && (tutto_mono || !rr[i].mono)) dx = rr[i].x1;
    return a->x1 + a->m * .25 + b->w1 > dx - a->m * .4;
}
static int unite(const rg *a, const rg *b, int nuova)   /* la riga B continua il capoverso della riga A? nuova: B e' in un'altra pagina */
{
    float g = b->y - a->y;
    if (a->tit != b->tit) return a->n == 1 && a->m > b->m * 1.8 && !nuova;       /* un capolettera */
    if (!nuova && fabsf(g) < a->m * .4) return b->x0 > a->x1 - a->m * .5;        /* la stessa riga in due pezzi */
    if (a->tit) return !nuova && g > 0 && g < a->m * 1.9 && a->n + b->n < 160 && fabsf(a->m - b->m) < a->m * .1 && !elenco(b);
    if (fabsf(a->m - b->m) > a->m * .13 || elenco(b) || (!tutto_mono && (a->mono || b->mono))) return 0;       /* il codice resta riga per riga */
    if (nuova || g < 0 || b->x0 > a->x1) return !fine_frase(a->ult) && (minu(b->pri) || a->ult == ',' || trat(a->ult));      /* un'altra colonna o pagina: solo se la frase va avanti */
    if (g > a->m * 2.2 || (gtip > 0 && g > gtip * 1.22)) return 0;
    if (b->x0 > a->x0 + a->m * .8 && !(a->primo && elenco(a))) return 0;                         /* rientro: capoverso nuovo */
    if (b->x0 < a->x0 - a->m * .8 && !a->primo) return 0;
    return piena(a, b);
}
static void scrivi_riga(FILE *f, const rg *r, int senza)        /* senza: togli l'ultimo trattino */
{
    static int v[4000]; int n = 0, i, j; fz_stext_char *c;
    for (c = r->l->first_char; c && n < 4000; c = c->next) { int k = c->c <= 32 || c->c == 0xA0 || (c->c >= 0x2000 && c->c <= 0x200A) ? 32 : c->c; if (k != 32 || (n && v[n-1] != 32)) v[n++] = k; }
    while (n && v[n-1] == 32) n--;
    if (senza && n && trat(v[n-1])) n--;
    for (i = 0; i < n; i++) {
        for (j = i; j < n && (v[j] == '.' || (v[j] == 32 && j + 1 < n && v[j+1] == '.')); j++) ;
        if (j - i > 6) { fputs(!i || v[i-1] == 32 ? "\xE2\x80\xA6" : " \xE2\x80\xA6", f); i = j - 1; continue; }       /* i puntini degli indici */
        utf(f, v[i]);
    }
}
static void testo(const char *out)
{
    static float d[RIGHE]; static rg ultima;
    char s[80], op_[600]; int i, k, v = -1, aperto = 0, tr = 0; float base = corpo(); FILE *f = fopen(out, "w"), *g;        /* aperto: manca la fine riga; tr: e il trattino */
    snprintf(op_, sizeof op_, "%s.p", out); g = fopen(op_, "w");
    for (i = 0; f && i < dn && ftell(f) < 4000000; i++) {
        fz_stext_page *st = 0; fz_stext_options op = { 0 }; int p = i * 100 / dn; long inizio = -1;
        if (p != v) { ev(s, snprintf(s, sizeof s, "T %d\n", v = p)); }
        fz_var(st); fz_var(aperto); fz_var(tr); fz_var(inizio);
        fz_try(cx) {
            nr = 0; norlo[0] = 0; st = fz_new_stext_page_from_page_number(cx, dc, i, &op);
            for (fz_stext_block *b = st->first_block; b; b = b->next) if (b->type == FZ_STEXT_BLOCK_TEXT)
                for (fz_stext_line *l = b->u.t.first_line; l && nr < RIGHE; l = l->next) {
                    rg *r = rr + nr; char o[40];
                    if (!leggi_riga(l, r)) continue;
                    if (all_orlo(r, st->mediabox)) { impronta(r, o); metti_orlo(o, 0); if ((base <= 0 || r->m < base * 1.15) && (in_orlo(o, 1) || in_orlo(o, 2) || in_orlo(o, 3))) continue; r->num = !strcmp(o, "#"); }
                    nr++;
                }
            for (k = p = 0; k < nr; k++) {          /* un numero da solo in cima o in fondo e' quello della pagina */
                if (rr[k].num && !(k && fabsf(rr[k].y - rr[k-1].y) < rr[k].m * .4) && !(k + 1 < nr && fabsf(rr[k].y - rr[k+1].y) < rr[k].m * .4)) continue;
                if (p++ != k) rr[p-1] = rr[k];
            }
            nr = p;
            for (k = 1, p = 0; k < nr; k++) { float y = rr[k].y - rr[k-1].y, m = rr[k].m; if (y > m * .8 && y < m * 2.2 && fabsf(rr[k-1].m - m) < m * .1 && rr[k-1].mono == rr[k].mono && !(rr[k].mono && !tutto_mono) && piena(rr + k - 1, rr + k)) d[p++] = y; }
            qsort(d, p, sizeof *d, per_dist); gtip = p > 2 ? d[p * 2 / 5] : 0;
            for (k = 0; k < nr; k++) {
                rg *r = rr + k; float sopra = k ? r->y - rr[k-1].y : 1e6, sotto = k + 1 < nr ? rr[k+1].y - r->y : 1e6; int corta = r->n < 90 && r->n > 1 && !fine_frase(r->ult) && r->ult != ',' && r->ult != ';';
                r->tit = base <= 0 || r->n > 150 || r->n < 2 || (r->pri < 'A' && r->n < 4) ? 0 : r->m > base * 1.6 ? 1 : r->m > base * 1.12 && corta ? 2 : r->gr && corta && r->m > base * .95 && fabsf(sopra) > r->m * 1.5 && fabsf(sotto) > r->m * .9 && !(k && fabsf(sopra) < r->m * .4) ? 2 : 0;
                if (r->n == 1 && r->m > base * 1.8 && base > 0) r->tit = 3;         /* un capolettera: si attacca a quello che segue */
            }
            for (k = 0; k + 1 < nr; k++) if (!rr[k].tit && cifra(rr[k].pri) && rr[k].n < 6 && rr[k].m > base * 1.12 && rr[k+1].tit && rr[k+1].tit < 3 && fabsf(rr[k+1].y - rr[k].y) < rr[k].m * .4) rr[k].tit = rr[k+1].tit;      /* "3" e, staccato, "Titolo" */
            for (k = 0; k < nr; k++) {
                rg *r = rr + k, *a = k ? r - 1 : &ultima; int u = aperto && unite(a, r, !k), h;
                r->primo = !u;
                if (aperto) { if (u) { if (!tr && !(a->tit == 3)) fputc(' ', f); } else { if (tr) fputc('-', f); fputc('\n', f); } }
                if (inizio < 0) inizio = ftell(f);
                if (!u && r->tit && r->tit < 3) fputs(r->tit == 1 ? "# " : "## ", f);
                h = trat(r->ult) && r->n > 2 && (k + 1 == nr ? 1 : minu(rr[k+1].pri) && unite(r, r + 1, 0)); scrivi_riga(f, r, h); tr = h; aperto = 1;
            }
            if (nr) ultima = rr[nr-1];
        }
        fz_always(cx) fz_drop_stext_page(cx, st);
        fz_catch(cx) fz_ignore_error(cx);
        if (g) fprintf(g, "%ld\n", inizio < 0 ? ftell(f) + aperto + tr : inizio);
        memcpy(orlo[2], orlo[1], sizeof orlo[1]); norlo[2] = norlo[1]; memcpy(orlo[1], orlo[0], sizeof orlo[0]); norlo[1] = norlo[0];
    }
    if (g) fclose(g);
    if (f) { if (aperto) fputs(tr ? "-\n" : "\n", f); i = ftell(f); fclose(f); }
    ev(s, snprintf(s, sizeof s, "T -%d\n", f && i > 0 ? i : 0));
}
static void collegamento(int n, int mx, int my)
{
    fz_page *pg = 0; fz_link *l = 0, *k; char s[700]; int m = -2;
    fz_var(pg); fz_var(l); s[0] = 0;
    fz_try(cx) {
        pg = fz_load_page(cx, dc, n); fz_rect r = fz_bound_page(cx, pg); float x = r.x0 + (r.x1 - r.x0) * mx / 1000, y = r.y0 + (r.y1 - r.y0) * my / 1000;
        l = fz_load_links(cx, pg);
        for (k = l; k && m == -2; k = k->next) if (x >= k->rect.x0 - 2 && x <= k->rect.x1 + 2 && y >= k->rect.y0 - 2 && y <= k->rect.y1 + 2 && k->uri) {
            if (fz_is_external_link(cx, k->uri)) { m = -1; snprintf(s, sizeof s, "L -1 %.600s\n", k->uri); }
            else { fz_location o = fz_resolve_link(cx, dc, k->uri, 0, 0); m = fz_page_number_from_location(cx, dc, o); if (m < 0) m = -2; }
        }
    }
    fz_always(cx) { fz_drop_link(cx, l); fz_drop_page(cx, pg); }
    fz_catch(cx) fz_ignore_error(cx);
    if (m == -1) { for (char *q = s; q[1]; q++) if ((unsigned char)*q < 32) *q = ' '; ev(s, strlen(s)); } else ev(s, snprintf(s, sizeof s, "L %d\n", m));
}
static int pdf_comando(const char *b)
{
    char s[64]; int n, x, y;
    if (*b == 'P' && b[1] == ' ') {
        ev(s, snprintf(s, sizeof s, "P %d\n", pdf_apri(b + 2))); return 1;
    }
    if (!dc || dn < 1) return 0;
    if (*b == 'I' && b[1] == ' ') { ev(s, snprintf(s, sizeof s, "I %d\n", indice(b + 2))); return 1; }
    if (*b == 'T' && b[1] == ' ') { testo(b + 2); return 1; }
    if (*b == 'L' && sscanf(b, "L %d %d %d", &n, &x, &y) == 3 && n >= 0 && n < dn) { collegamento(n, x, y); return 1; }
    return 0;
}
