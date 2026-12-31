/* wall.c - le immagini dell'app Wallpaper. E' foto.c (la griglia delle miniature, gli stessi comandi ed eventi) con in piu' l'anteprima da trascinare, la
 * sfocatura e lo sfondo pronto. Comandi in piu':
 *   A livello PERCORSO   prepara l'anteprima: l'immagine intera, a misura del riquadro PW x PH (dal lato piu' corto), nel file NSIPAD_SHM.w
 *   B livello            la stessa, con un'altra sfocatura: 0 no, 1 leggera, 2 media, 3 forte
 *   Q x y USCITA         scrive in USCITA lo sfondo, un JPEG grande FW x FH: la parte dell'anteprima che comincia in x, y
 * Eventi: A livello w h (pronta; -1 0 0 = non si apre) | Q 1 (scritto) o Q 0.
 * Tutto il lavoro e' qui, una volta sola: alla Home arriva un'immagine come le altre. GPL-2.0 o successiva. */
#define CON_PDF                                 /* i posti dove foto.c lascia aggiungere comandi */
#include "../foto/foto.c"
#define PW 683                                  /* il riquadro dell'anteprima, 4:3 */
#define PH 512
#define FW (2 * PW)                             /* lo sfondo: foto.c lo porta a 1024x768 con la riduzione del JPEG (6/8); in verticale ne usa il centro, 768x1024 */
#define FH (2 * PH)
#define LUNGO 2400                              /* oltre, i lati di un panorama si tagliano */
static uint32_t *orig, *tmp, *vista; static int vw, vh, liv; static char via[4096];      /* orig: a misura, com'e'; vista: quella che si vede */
static int pdf_e(const char *path) { (void)path; return 1; }       /* le miniature: tutte da pdf_pagina, qui sotto */
static int pdf_attesa(void) { return 0; }

static uint32_t *apri(const char *path, int w, int h, int *sw, int *sh)        /* decodificata, larga almeno w e alta almeno h se l'originale basta */
{
    FILE *f = fopen(path, "rb"); unsigned char m[4] = {0}; uint32_t *p = 0;
    if (!f) return 0;
    if (fread(m, 1, 4, f) == 4) { rewind(f); p = m[0] == 0xff && m[1] == 0xd8 ? load_jpeg(f, w, h, sw, sh, 1) : m[0] == 0x89 ? load_png(path, sw, sh) : 0; }
    fclose(f); if (p && (*sw < 2 || *sh < 2)) { free(p); p = 0; }
    return p;
}
/* Il pezzo di s che comincia in x0, y0 ed e' grande cw x ch, portato a dw x dh. Se si rimpicciolisce molto: la media; se no la sfumata fra i quattro punti vicini */
static void porta(uint32_t *d, int dw, int dh, const uint32_t *s, int sw, int sh, int x0, int y0, int cw, int ch)
{
    int x, y, keep = W; uint32_t px_ = ((uint64_t)cw << 16) / dw, py_ = ((uint64_t)ch << 16) / dh;
    if (cw == dw && ch == dh) { for (y = 0; y < dh; y++) memcpy(d + (size_t)y * dw, s + (size_t)(y0 + y) * sw + x0, (size_t)dw * 4); return; }
    if (cw >= 2 * dw || ch >= 2 * dh) { W = dw; put(d, dw, dh, s + (size_t)y0 * sw + x0, cw, ch, sw); W = keep; return; }
    for (y = 0; y < dh; y++) {
        int64_t v = (int64_t)y * py_ + py_ / 2 - 32768; int v0, v1, b; const uint32_t *p, *q; uint32_t *o = d + (size_t)y * dw;
        if (v < 0) v = 0;
        v0 = y0 + (int)(v >> 16); if (v0 > sh - 1) v0 = sh - 1;
        v1 = v0 + 1 < sh ? v0 + 1 : v0; b = v >> 8 & 255; p = s + (size_t)v0 * sw; q = s + (size_t)v1 * sw;
        for (x = 0; x < dw; x++) {
            int64_t u = (int64_t)x * px_ + px_ / 2 - 32768; int u0, u1, a; uint32_t rb, g, rb2, g2;
            if (u < 0) u = 0;
            u0 = x0 + (int)(u >> 16); if (u0 > sw - 1) u0 = sw - 1;
            u1 = u0 + 1 < sw ? u0 + 1 : u0; a = u >> 8 & 255;
            rb = ((p[u0] & 0xff00ff) * (256 - a) + (p[u1] & 0xff00ff) * a) >> 8 & 0xff00ff; g = ((p[u0] >> 8 & 255) * (256 - a) + (p[u1] >> 8 & 255) * a) >> 8;
            rb2 = ((q[u0] & 0xff00ff) * (256 - a) + (q[u1] & 0xff00ff) * a) >> 8 & 0xff00ff; g2 = ((q[u0] >> 8 & 255) * (256 - a) + (q[u1] >> 8 & 255) * a) >> 8;
            o[x] = ((rb * (256 - b) + rb2 * b) >> 8 & 0xff00ff) | (g * (256 - b) + g2 * b) >> 8 << 8;
        }
    }
}
/* Una miniatura: riempie tutta la casella, e quello che avanza dell'immagine si taglia */
static uint32_t *pdf_pagina(const char *path, int bw, int bh, double max, int *w, int *h)
{
    int sw = 0, sh = 0, cw, ch; uint32_t *d = 0, *p = max > 0 || bw < 1 || bh < 1 ? 0 : apri(path, bw, bh, &sw, &sh); if (!p) return 0;
    cw = sw; ch = (int64_t)sw * bh / bw; if (ch > sh) { ch = sh; cw = (int64_t)sh * bw / bh; }
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    if ((d = malloc((size_t)bw * bh * 4))) { porta(d, bw, bh, p, sw, sh, (sw - cw) / 2, (sh - ch) / 2, cw, ch); *w = bw; *h = bh; }
    free(p); return d;
}
/* Sfocatura: tre medie mobili di fila somigliano a una gaussiana, e il lavoro e' lo stesso con qualunque raggio */
static void righe(uint32_t *d, const uint32_t *s, int w, int h, int r, uint32_t k)
{
    int x, y;
    for (y = 0; y < h; y++, s += w, d += w) {
        uint32_t a = 0, b = 0, c = 0;
        for (x = -r; x <= r; x++) { uint32_t v = s[x < 0 ? 0 : x < w ? x : w - 1]; a += v >> 16 & 255; b += v >> 8 & 255; c += v & 255; }
        for (x = 0; x < w; x++) {
            uint32_t v = s[x + r + 1 < w ? x + r + 1 : w - 1], z = s[x - r > 0 ? x - r : 0];
            d[x] = (a * k + 32768) >> 16 << 16 | (b * k + 32768) >> 16 << 8 | (c * k + 32768) >> 16;
            a += (v >> 16 & 255) - (z >> 16 & 255); b += (v >> 8 & 255) - (z >> 8 & 255); c += (v & 255) - (z & 255);
        }
    }
}
static void colonne(uint32_t *d, const uint32_t *s, int w, int h, int r, uint32_t k)     /* una riga alla volta, con le somme di tutte le colonne insieme */
{
    static uint16_t t[4 * LUNGO]; int i, y, n = 4 * w;
    memset(t, 0, sizeof t);
    for (y = -r; y <= r; y++) { const uint8_t *p = (const uint8_t *)(s + (size_t)(y < 0 ? 0 : y < h ? y : h - 1) * w); for (i = 0; i < n; i++) t[i] += p[i]; }
    for (y = 0; y < h; y++) {
        const uint8_t *restrict v = (const uint8_t *)(s + (size_t)(y + r + 1 < h ? y + r + 1 : h - 1) * w), *restrict z = (const uint8_t *)(s + (size_t)(y - r > 0 ? y - r : 0) * w); uint8_t *restrict o = (uint8_t *)(d + (size_t)y * w);
        for (i = 0; i < n; i++) { o[i] = (t[i] * k + 32768) >> 16; t[i] += v[i] - z[i]; }
    }
}
/* Sopra allo sfondo le scritte sono bianche, e foto.c scurisce tutta l'immagine finche' il 99% dei punti sta sotto un grigio di 118. Qui lo si fa prima e meglio:
 * una curva porta a 118 il punto piu' chiaro e tocca sempre meno quelli scuri, cosi' restano colori e contrasto. Un'immagine gia' scura resta com'e'. */
static uint16_t curva[256];
#define LUCE(v) ((54 * ((v) >> 16 & 255) * ((v) >> 16 & 255) + 183 * ((v) >> 8 & 255) * ((v) >> 8 & 255) + 19 * ((v) & 255) * ((v) & 255)) >> 16)
static uint32_t radice(uint32_t v) { uint32_t r = 0; while (r * r < v) r++; return r; }
static void misura_luce(const uint32_t *d, size_t n)
{
    uint32_t q[256] = {0}, s = 0, k, p, y; size_t i, m = 0;
    for (i = 0; i < n; i += 5, m++) q[LUCE(d[i])]++;
    for (k = 255; k > 0 && (s += q[k]) <= m / 100; k--) {}
    p = radice(k * 256 + 255);
    for (k = 0; k < 256; k++) { y = radice(k * 256 + 128); curva[k] = p <= 118 ? 256 : 256 * 118 * p / (118 * p + y * (p - 118)); }
}
static void attenua(uint32_t *d, size_t n)
{
    size_t i;
    if (curva[255] < 256) for (i = 0; i < n; i++) { uint32_t v = d[i], k = curva[LUCE(v)]; d[i] = ((v >> 16 & 255) * k >> 8) << 16 | ((v >> 8 & 255) * k >> 8) << 8 | (v & 255) * k >> 8; }
    else for (i = 0; i < n; i++) d[i] &= 0xffffff;
}
static void detto(const char *f, int a, int b, int c) { char s[60]; ev(s, snprintf(s, sizeof s, f, a, b, c)); }
static void mostra(int l)                       /* la vista, col livello l */
{
    static const unsigned char raggio[4] = {0, 2, 6, 14}; size_t n = (size_t)vw * vh; int i, r; const uint32_t *da = orig; uint32_t k;
    if (!orig || l < 0 || l > 3) { detto("A %d %d %d\n", -1, 0, 0); return; }
    if ((r = raggio[l])) for (k = 65536 / (2 * r + 1), i = 0; i < 3; i++) { righe(tmp + n, da, vw, vh, r, k); colonne(tmp, tmp + n, vw, vh, r, k); da = tmp; }
    else memcpy(tmp, orig, n * 4);
    misura_luce(tmp, n); attenua(tmp, n); memcpy(vista, tmp, n * 4); liv = l; detto("A %d %d %d\n", l, vw, vh);
}
static int mappa(void)
{
    char p[600]; int fd; struct stat st;
    if (vista) return 1;
    snprintf(p, sizeof p, "%s.w", getenv("NSIPAD_SHM")); if ((fd = open(p, O_RDWR)) < 0) return 0;
    if (!fstat(fd, &st) && st.st_size >= LUNGO * PW * 4) { vista = mmap(0, LUNGO * PW * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); if (vista == MAP_FAILED) vista = 0; }
    close(fd); return vista != 0;
}
static void taglio(int sw, int sh, int *x, int *y, int *w, int *h)      /* la parte dell'originale che sta nell'anteprima: tutto, se non e' troppo lungo */
{
    int64_t m;
    *w = sw; *h = sh; if ((m = (int64_t)sh * LUNGO / PH) < sw) *w = m; if ((m = (int64_t)sw * LUNGO / PW) < sh) *h = m;
    *x = (sw - *w) / 2; *y = (sh - *h) / 2;
}
static void prendi(int l, const char *path)
{
    int sw, sh, x, y, cw, ch; uint32_t *p; size_t n;
    free(orig); free(tmp); orig = tmp = 0; via[0] = 0;
    if (!mappa() || strlen(path) >= sizeof via || !(p = apri(path, PW, PH, &sw, &sh))) { mostra(-1); return; }
    taglio(sw, sh, &x, &y, &cw, &ch);
    if ((int64_t)cw * PH >= (int64_t)ch * PW) { vh = PH; vw = ((int64_t)cw * PH + ch / 2) / ch; } else { vw = PW; vh = ((int64_t)ch * PW + cw / 2) / cw; }
    if (vw < PW) vw = PW;
    if (vh < PH) vh = PH;
    if (vw > LUNGO) vw = LUNGO;
    if (vh > LUNGO) vh = LUNGO;
    n = (size_t)vw * vh; orig = malloc(n * 4); tmp = malloc(n * 8);
    if (!orig || !tmp) { free(p); free(orig); free(tmp); orig = tmp = 0; mostra(-1); return; }
    porta(orig, vw, vh, p, sw, sh, x, y, cw, ch); free(p); strcpy(via, path); mostra(l);
}
static int scrivi(const char *out, const uint32_t *d)
{
    struct jpeg_compress_struct c; FILE *volatile f = fopen(out, "wb"); int male;
    if (!f) return 0;
    c.err = jpeg_std_error(&er.m); er.m.error_exit = jerr; er.m.output_message = jmsg;
    if (setjmp(er.j)) { jpeg_destroy_compress(&c); fclose(f); return 0; }
    jpeg_create_compress(&c); jpeg_stdio_dest(&c, f); c.image_width = FW; c.image_height = FH; c.input_components = 4; c.in_color_space = JCS_EXT_BGRX;
    jpeg_set_defaults(&c); jpeg_set_quality(&c, 88, TRUE); c.dct_method = JDCT_IFAST; jpeg_start_compress(&c, TRUE);
    while (c.next_scanline < c.image_height) { JSAMPROW r = (JSAMPROW)(d + (size_t)c.next_scanline * FW); jpeg_write_scanlines(&c, &r, 1); }
    jpeg_finish_compress(&c); jpeg_destroy_compress(&c); male = ferror(f); return !fclose(f) && !male;
}
static int pronto(int x, int y, const char *out)
{
    uint32_t *d, *p = 0; int sw, sh, ox, oy, cw, ch, r;
    if (!orig || !via[0]) return 0;
    x = x < 0 ? 0 : x > vw - PW ? vw - PW : x; y = y < 0 ? 0 : y > vh - PH ? vh - PH : y;
    if (!(d = malloc(FW * FH * 4))) return 0;
    if (liv) porta(d, FW, FH, vista, vw, vh, x, y, PW, PH);        /* sfocata: ingrandire quella dell'anteprima da' la stessa cosa, e costa molto meno */
    else {
        if (!(p = apri(via, FW, FH, &sw, &sh))) { free(d); return 0; }
        taglio(sw, sh, &ox, &oy, &cw, &ch); ox += (int64_t)x * cw / vw; oy += (int64_t)y * ch / vh; cw = (int64_t)cw * PW / vw; ch = (int64_t)ch * PH / vh;
        if (cw > FW - 3 && cw < FW + 3 && ch > FH - 3 && ch < FH + 3 && sw >= FW && sh >= FH) { cw = FW; ch = FH; if (ox > sw - cw) ox = sw - cw; if (oy > sh - ch) oy = sh - ch; }      /* e' gia' a misura: punto per punto */
        if (cw < 1) cw = 1;
        if (ch < 1) ch = 1;
        porta(d, FW, FH, p, sw, sh, ox, oy, cw, ch); free(p); attenua(d, FW * FH);
    }
    r = scrivi(out, d); free(d); return r;
}
static int pdf_comando(const char *s)
{
    int a, c, k = 0;
    if (*s == 'A' && sscanf(s, "A %d %n", &a, &k) == 1 && k) prendi(a, s + k);
    if (*s == 'B' && sscanf(s, "B %d", &a) == 1) mostra(a);
    if (*s == 'Q' && sscanf(s, "Q %d %d %n", &a, &c, &k) == 2 && k) detto("Q %d %d %d\n", pronto(a, c, s + k), 0, 0);
    return 0;
}
