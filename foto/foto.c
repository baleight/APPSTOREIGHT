/* foto.c - decodifica JPEG e PNG per l'app Foto di ipadui. Comandi su stdin, una riga ciascuno:
 *   C w h                misura della pagina; svuota la griglia e lascia perdere le miniature ancora da fare
 *   M x y w h PERCORSO   miniatura nel rettangolo della griglia
 *   V PERCORSO           immagine intera
 *   H n PERCORSO         l'immagine grande (fino a ZPX pixel), nel file NSIPAD_SHM.z, per ingrandirla
 * Di un .ipv (video di archivio.py) la miniatura e' un suo fotogramma. Con "foto sfondo W H USCITA PERCORSO" scrive in USCITA
 * l'immagine ritagliata a W x H e scurita quanto basta per leggerci sopra (lo sfondo di ipadui), senza memoria condivisa.
 * Eventi sul descrittore 3: D area x y w h (area 0 griglia, 1 immagine) | E area (non si apre) | W w h (misura cambiata)
 * F area x y w h (dove sta l'immagine disegnata) | H n w h (misura di quella grande; 0 0 = non riuscita).
 * Le foto fatte col telefono o la fotocamera girati si raddrizzano da sole (EXIF).
 * Disegna nel file NSIPAD_SHM, due aree di AREA pixel XRGB, righe lunghe quanto la pagina; 0 = niente (il nero diventa 0x010101... con l'ultimo byte a 255). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <jpeglib.h>
#include <png.h>
#define AREA (768 * 932)                        /* come PG_AREA in ipadui: 1024x676 o 768x932 */
static int W = 1024, H = 676;
#define MAXPX 16000000                          /* 64 MB: oltre si rinuncia */
#define ZPX 6000000                             /* immagine grande, come ZM_PX in ipadui */
static uint32_t *px; static struct { struct jpeg_error_mgr m; jmp_buf j; } er;
static void jerr(j_common_ptr c) { (void)c; longjmp(er.j, 1); }
static void jmsg(j_common_ptr c) { (void)c; }
/* EXIF: da che parte sta il sopra (1-8, come nella norma; 1 = gia' diritta) e, se data non e' 0, quando e' stata fatta: "2019:08:12", o vuota */
static uint32_t ex_n(const uint8_t *b, int n, int le) { uint32_t v = 0; int i; for (i = 0; i < n; i++) v = v << 8 | b[le ? n - 1 - i : i]; return v; }
static int esif(struct jpeg_decompress_struct *c, char *data)
{
    jpeg_saved_marker_ptr m; int verso = 1;
    if (data) data[0] = 0;
    for (m = c->marker_list; m; m = m->next) {
        const uint8_t *t = m->data + 6; uint32_t n = m->data_length, ifd, k, i, giro; int le;
        if (m->marker != JPEG_APP0 + 1 || n < 20 || memcmp(m->data, "Exif\0", 6)) continue;
        n -= 6; le = t[0] == 'I'; ifd = ex_n(t + 4, 4, le);
        for (giro = 0; giro < 2 && ifd && ifd <= n - 2; giro++) {      /* prima l'indice principale, poi quello dello scatto */
            uint32_t poi = 0; k = ex_n(t + ifd, 2, le);
            for (i = 0; i < k && ifd + 2 + i * 12 + 12 <= n; i++) {
                const uint8_t *q = t + ifd + 2 + i * 12; uint32_t tag = ex_n(q, 2, le), v = ex_n(q + 8, 4, le);
                if (tag == 0x112) { int o = ex_n(q + 8, 2, le); if (o >= 1 && o <= 8) verso = o; }
                if (tag == 0x8769) poi = v;
                if (data && (tag == 0x9003 || (tag == 0x132 && !data[0])) && v < n && n - v >= 10 && t[v] >= '1' && t[v] <= '2') { memcpy(data, t + v, 10); data[10] = 0; }
            }
            ifd = poi;
        }
        break;
    }
    return verso;
}
/* una riga appena letta (la y di h, lunga w) al suo posto in d, nel verso giusto */
static void riga_verso(uint32_t *d, const uint32_t *r, int y, int w, int h, int verso)
{
    int x; long p = verso < 5 ? 1 : h, da;      /* di quanto ci si sposta a ogni pixel */
    switch (verso) {
    case 2: da = (long)y * w + w - 1; p = -p; break;
    case 3: da = (long)(h - 1 - y) * w + w - 1; p = -p; break;
    case 4: da = (long)(h - 1 - y) * w; break;
    case 5: da = y; break;
    case 6: da = h - 1 - y; break;
    case 7: da = (long)(w - 1) * h + h - 1 - y; p = -p; break;
    case 8: da = (long)(w - 1) * h + y; p = -p; break;
    default: memcpy(d + (long)y * w, r, (size_t)w * 4); return;
    }
    for (d += da, x = 0; x < w; x++, d += p) *d = r[x];
}
static void leggi_righe(struct jpeg_decompress_struct *c, uint32_t *d, uint32_t *r, int verso)
{
    int w = c->output_width, h = c->output_height;
    while (c->output_scanline < c->output_height) { int y = c->output_scanline; JSAMPROW q = (JSAMPROW)r; jpeg_read_scanlines(c, &q, 1); riga_verso(d, r, y, w, h, verso); }
}
static int troppo(struct jpeg_decompress_struct *c) { return jpeg_has_multiple_scans(c) && (uint64_t)c->image_width * c->image_height > 24000000; }      /* a piu' passate: va tenuta tutta in memoria */
static uint32_t *load_jpeg(FILE *f, int bw, int bh, int *w, int *h, int cover)     /* cover: deve coprire il riquadro */
{
    struct jpeg_decompress_struct c; uint32_t *volatile p = 0, *volatile r = 0; int s, v;
    c.err = jpeg_std_error(&er.m); er.m.error_exit = jerr; er.m.output_message = jmsg;
    if (setjmp(er.j)) { jpeg_destroy_decompress(&c); free(p); free(r); return 0; }
    jpeg_create_decompress(&c); jpeg_save_markers(&c, JPEG_APP0 + 1, 65535); jpeg_stdio_src(&c, f); jpeg_read_header(&c, TRUE);
    v = esif(&c, 0); if (v > 4) { s = bw; bw = bh; bh = s; }
    if (troppo(&c)) longjmp(er.j, 1);
    for (s = 1; s < 8; s++) if (cover ? (int)c.image_width * s / 8 >= bw && (int)c.image_height * s / 8 >= bh
                                       : (int)c.image_width * s / 8 >= bw || (int)c.image_height * s / 8 >= bh) break;     /* basta il lato che limita */
    if (!cover && s < 8 && ((int)c.image_width * s / 8 < bw && (int)c.image_height * s / 8 < bh)) s = 8;
    c.scale_num = s; c.scale_denom = 8; c.out_color_space = JCS_EXT_BGRX; c.dct_method = JDCT_IFAST; jpeg_calc_output_dimensions(&c);
    if ((uint64_t)c.output_width * c.output_height > MAXPX || !(p = malloc((size_t)c.output_width * c.output_height * 4)) || !(r = malloc((size_t)c.output_width * 4))) longjmp(er.j, 1);
    jpeg_start_decompress(&c); *w = v > 4 ? c.output_height : c.output_width; *h = v > 4 ? c.output_width : c.output_height;
    leggi_righe(&c, p, r, v);
    jpeg_finish_decompress(&c); jpeg_destroy_decompress(&c); free(r);
    return p;
}
static uint32_t *load_png(const char *path, int *w, int *h)
{
    png_image i; uint32_t *p; png_color bg = {24, 24, 24};
    memset(&i, 0, sizeof i); i.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&i, path)) return 0;
    i.format = PNG_FORMAT_BGR;                  /* la trasparenza si appoggia sul grigio scuro */
    if ((uint64_t)i.width * i.height > MAXPX || !(p = malloc((size_t)i.width * i.height * 4))) { png_image_free(&i); return 0; }
    *w = i.width; *h = i.height;
    {   uint8_t *b = (uint8_t *)p + (size_t)*w * *h; size_t k, n = (size_t)*w * *h;    /* BGR in coda, poi si allarga in avanti */
        if (!png_image_finish_read(&i, &bg, b, 0, 0)) { free(p); return 0; }
        for (k = 0; k < n; k++) p[k] = b[3 * k] | b[3 * k + 1] << 8 | b[3 * k + 2] << 16; }
    return p;
}
static void put(uint32_t *d, int dw, int dh, const uint32_t *s, int sw, int sh, int st)     /* media delle aree; st: passo di s */
{
    int x, y;
    if (dw == sw && dh == sh) { for (y = 0; y < dh; y++) for (x = 0; x < dw; x++) d[y * W + x] = s[(size_t)y * st + x] | 0xff000000u; return; }
    for (y = 0; y < dh; y++) {
        int y0 = (int64_t)y * sh / dh, y1 = (int64_t)(y + 1) * sh / dh; if (y1 <= y0) y1 = y0 + 1;
        for (x = 0; x < dw; x++) {
            int x0 = (int64_t)x * sw / dw, x1 = (int64_t)(x + 1) * sw / dw, i, j; uint32_t r = 0, g = 0, b = 0, n;
            if (x1 <= x0) x1 = x0 + 1;
            for (j = y0; j < y1; j++) for (i = x0; i < x1; i++) { uint32_t c = s[(size_t)j * st + i]; r += c >> 16 & 255; g += c >> 8 & 255; b += c & 255; }
            n = (x1 - x0) * (y1 - y0); d[y * W + x] = 0xff000000u | r / n << 16 | g / n << 8 | b / n;
        }
    }
}
static int ipv_seek(FILE *f)      /* .ipv: su un fotogramma a un decimo del video, al massimo a 10 secondi */
{
    struct { char magia[4]; uint16_t w, h; uint32_t fps, n, blocchi, blocco; uint64_t indice, audio; } t; uint64_t da; uint32_t k;
    rewind(f);
    if (fread(&t, 1, sizeof t, f) != sizeof t || !t.n || !t.fps || t.fps > 60) return -1;
    k = t.n / 10; if (k > t.fps * 10) k = t.fps * 10;
    return fseeko(f, t.indice + 8ull * k, SEEK_SET) || fread(&da, 1, 8, f) != 8 || fseeko(f, da, SEEK_SET) ? -1 : 0;
}
static int sfondo(int w, int h, const char *out, const char *path)
{
    FILE *f = fopen(path, "rb"); unsigned char m[4] = {0}; uint32_t *p = 0, *d; int sw = 0, sh = 0, cw, ch, fd; size_t i, n;
    if (w < 1 || h < 1 || w > 1024 || h > 1024 || !f || fread(m, 1, 4, f) != 4) return 1;
    rewind(f); p = m[0] == 0xff && m[1] == 0xd8 ? load_jpeg(f, w, h, &sw, &sh, 1) : m[0] == 0x89 ? load_png(path, &sw, &sh) : 0; fclose(f);
    n = (size_t)w * h; if (!p || !(d = malloc(n * 4))) return 1;
    cw = sw; ch = (int64_t)sw * h / w; if (ch > sh) { ch = sh; cw = (int64_t)sh * w / h; }     /* ritaglio centrale */
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    W = w; put(d, w, h, p + (size_t)((sh - ch) / 2) * sw + (sw - cw) / 2, cw, ch, sw);
    /* le scritte bianche vogliono sotto un grigio di 118 al massimo (contrasto 4,5): si guarda quanto e' chiaro il 99% dei pixel */
    {   uint32_t q[256] = {0}, s = 0, v = 1, k;
        for (i = 0; i < n; i++) { uint32_t c = d[i], r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255; q[(54 * r * r + 183 * g * g + 19 * b * b) >> 16]++; }
        for (k = 255; k > 0 && (s += q[k]) <= n / 100; k--);
        while (v * v < k * 256 + 255) v++;
        k = v > 118 ? 118 * 256 / v : 256;
        for (i = 0; i < n; i++) { uint32_t c = d[i]; d[i] = ((c >> 8 & 0xff00) * k >> 8 & 0xff00) << 8 | ((c >> 8 & 0xff) * k >> 8) << 8 | ((c & 0xff) * k >> 8); }
    }
    if ((fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0 || write(fd, d, n * 4) != (ssize_t)(n * 4)) return 1;
    return 0;
}
static void ev(const char *s, int n) { if (write(3, s, n) != n) exit(0); }
#ifdef CON_PDF                                  /* ../pdf/pdf.c: una pagina e' FILE.pdf#N */
static int pdf_e(const char *path);
static uint32_t *pdf_pagina(const char *path, int bw, int bh, double max, int *w, int *h);
static int pdf_comando(const char *b);
static int pdf_attesa(void);
#endif
static void draw(int area, int x, int y, int w, int h, const char *path)
{
    FILE *f = fopen(path, "rb"); unsigned char m[4] = {0}; uint32_t *p = 0; int sw = 0, sh = 0, dw, dh; char s[80];
    if (area) memset(px + AREA, 0, AREA * 4);
#ifdef CON_PDF
    if (pdf_e(path)) p = pdf_pagina(path, w, h, 0, &sw, &sh); else
#endif
    if (f && fread(m, 1, 4, f) == 4) {
        if (!memcmp(m, "IPV1", 4)) { if (!ipv_seek(f)) p = load_jpeg(f, w, h, &sw, &sh, 0); }
        else { rewind(f); p = m[0] == 0xff && m[1] == 0xd8 ? load_jpeg(f, w, h, &sw, &sh, 0) : m[0] == 0x89 ? load_png(path, &sw, &sh) : 0; }
    }
    if (f) fclose(f);
    if (!p) { ev(s, snprintf(s, sizeof s, "E %d\n", area)); return; }
    dw = w; dh = (int64_t)sh * w / sw; if (dh > h) { dh = h; dw = (int64_t)sw * h / sh; }
    if (dw > sw * 2) { dw = sw * 2; dh = sh * 2; }      /* un'icona non si gonfia piu' del doppio */
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    x += (w - dw) / 2; y += (h - dh) / 2;
    put(px + (size_t)area * AREA + (size_t)y * W + x, dw, dh, p, sw, sh, sw); free(p);
    ev(s, snprintf(s, sizeof s, "F %d %d %d %d %d\n", area, x, y, dw, dh));
    ev(s, area ? snprintf(s, sizeof s, "D 1 0 0 %d %d\n", W, H) : snprintf(s, sizeof s, "D 0 %d %d %d %d\n", x, y, dw, dh));
}
static void big_jpeg(FILE *f, uint32_t *z, int *w, int *h)      /* riga per riga nel file, alla scala piu' grande che ci sta */
{
    struct jpeg_decompress_struct c; uint32_t *volatile r = 0; int s, v;
    c.err = jpeg_std_error(&er.m); er.m.error_exit = jerr; er.m.output_message = jmsg;
    if (setjmp(er.j)) { jpeg_destroy_decompress(&c); free(r); *w = *h = 0; return; }
    jpeg_create_decompress(&c); jpeg_save_markers(&c, JPEG_APP0 + 1, 65535); jpeg_stdio_src(&c, f); jpeg_read_header(&c, TRUE); v = esif(&c, 0);
    if (troppo(&c)) longjmp(er.j, 1);
    for (s = 8; s > 1; s--) if (((uint64_t)c.image_width * s / 8 + 1) * ((uint64_t)c.image_height * s / 8 + 1) <= ZPX) break;
    c.scale_num = s; c.scale_denom = 8; c.out_color_space = JCS_EXT_BGRX; c.dct_method = JDCT_IFAST; jpeg_calc_output_dimensions(&c);
    if ((uint64_t)c.output_width * c.output_height > ZPX || !(r = malloc((size_t)c.output_width * 4))) longjmp(er.j, 1);
    jpeg_start_decompress(&c); *w = v > 4 ? c.output_height : c.output_width; *h = v > 4 ? c.output_width : c.output_height;
    leggi_righe(&c, z, r, v);
    jpeg_finish_decompress(&c); jpeg_destroy_decompress(&c); free(r);
}
static void big(int seq, const char *path)
{
    char zp[600], s[64]; const char *shm = getenv("NSIPAD_SHM"); int fd, w = 0, h = 0; uint32_t *z = MAP_FAILED, *p; FILE *f; unsigned char m[4] = {0}; struct stat st;
    snprintf(zp, sizeof zp, "%s.z", shm);
    if ((fd = open(zp, O_RDWR)) >= 0) { if (!fstat(fd, &st) && st.st_size >= ZPX * 4) z = mmap(0, ZPX * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); close(fd); }
    if (z != MAP_FAILED) {
#ifdef CON_PDF
        if (pdf_e(path)) { if ((p = pdf_pagina(path, 0, 0, ZPX, &w, &h))) { memcpy(z, p, (size_t)w * h * 4); free(p); } else w = h = 0; } else
#endif
        if ((f = fopen(path, "rb"))) {
            if (fread(m, 1, 4, f) == 4) {
                rewind(f);
                if (m[0] == 0xff && m[1] == 0xd8) big_jpeg(f, z, &w, &h);
                else if (m[0] == 0x89 && (p = load_png(path, &w, &h))) {
                    int dw = w, dh = h, keep = W;
                    while ((uint64_t)dw * dh > ZPX) { dw = dw * 7 / 8; dh = (int64_t)h * dw / w; }
                    if (dw == w) memcpy(z, p, (size_t)w * h * 4); else { W = dw; put(z, dw, dh, p, w, h, w); W = keep; }
                    w = dw; h = dh; free(p);
                }
            }
            fclose(f);
        }
        munmap(z, ZPX * 4);
    }
    ev(s, snprintf(s, sizeof s, "H %d %d %d\n", seq, w, h));
}
static char b[65536]; static int n;
int main(int argc, char **argv)
{
    if (argc == 6 && !strcmp(argv[1], "sfondo")) return sfondo(atoi(argv[2]), atoi(argv[3]), argv[4], argv[5]);
    const char *shm = getenv("NSIPAD_SHM"); int fd, r; char *e, *c;
    if (!shm || (fd = open(shm, O_RDWR)) < 0 || (px = mmap(0, AREA * 8, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)) == MAP_FAILED) return 1;
    for (;;) {
        fcntl(0, F_SETFL, O_NONBLOCK);
        while (n < (int)sizeof b - 1 && (r = read(0, b + n, sizeof b - 1 - n)) > 0) n += r;
        b[n] = 0;
        for (c = e = b; (e = strstr(e, "\nC ")); e++) c = e + 1;               /* l'ultima griglia annulla le precedenti */
        if (c != b) { n -= c - b; memmove(b, c, n + 1); }
        for (c = 0, e = strstr(b, "\nV "); e; e = strstr(e + 1, "\nV ")) if (strchr(e + 1, '\n')) c = e + 1;     /* l'immagine passa davanti alle miniature */
        if (c && *b == 'H' && (e = strchr(b, '\n'))) { n -= ++e - b; memmove(b, e, n + 1); continue; }    /* cambiata immagine: la grande non serve piu' */
        if (c && *b == 'M') { static char v[4096]; int l = strchr(c, '\n') - c; if (l < (int)sizeof v) { memcpy(v, c, l); v[l] = 0; } memmove(c, c + l + 1, n - (c - b) - l); n -= l + 1; if (l < (int)sizeof v) draw(1, 0, 0, W, H, v + 2); continue; }
        if (!(e = strchr(b, '\n'))) {
            if (n >= (int)sizeof b - 1) n = 0;
#ifdef CON_PDF
            if (pdf_attesa()) continue;
#endif
            fcntl(0, F_SETFL, 0); if ((r = read(0, b + n, sizeof b - 1 - n)) <= 0) return 0;
            n += r; continue;
        }
        *e++ = 0;
        if (*b == 'C') {
            int w, h; char s[80];
            if (sscanf(b, "C %d %d", &w, &h) == 2 && w > 0 && h > 0 && w <= 1024 && h <= 1024 && w * h <= AREA && (w != W || h != H)) { W = w; H = h; memset(px + AREA, 0, AREA * 4); }
            memset(px, 0, AREA * 4); ev(s, snprintf(s, sizeof s, "W %d %d\nD 0 0 0 %d %d\n", W, H, W, H));
        }
#ifdef CON_PDF
        pdf_comando(b);
#endif
        if (*b == 'V' && b[1]) draw(1, 0, 0, W, H, b + 2);
        if (*b == 'H') { int seq, k = 0; if (sscanf(b, "H %d %n", &seq, &k) == 1 && k) big(seq, b + k); }
        if (*b == 'M') { int x, y, w, h, k = 0; if (sscanf(b, "M %d %d %d %d %n", &x, &y, &w, &h, &k) == 4 && k && x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= W && y + h <= H) draw(0, x, y, w, h, b + k); }
        n -= e - b; memmove(b, e, n + 1);
    }
}
