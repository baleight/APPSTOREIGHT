/* cornice.c - prepara le foto per l'app Cornice di ipadui: le cerca, ne decide l'ordine e le disegna gia' grandi quanto lo schermo.
 * cornice CARTELLA...      dove cercarle, anche nelle cartelle dentro. Comandi su stdin, una riga ciascuno:
 *   R                      (ri)legge le cartelle e manda gli album
 *   X                      nessun album scelto, cioe' tutti;   + PERCORSO   scelto anche questo
 *   C w h intera coppie    la misura dello schermo; intera = 1: mai ritagliate; coppie = 1: quelle in piedi due alla volta
 *   V mescola seme         si comincia da capo con gli album scelti
 *   Q k                    lo schermo e' girato: dalla k in poi si ricompone
 *   P area k               la schermata k (una foto, o due in piedi affiancate) nell'area 0, 1 o 2
 *   Z area                 svuota l'area
 *   I area x y w h k       la schermata k in quel rettangolo dell'area
 *   M area x y w h n       la copertina dell'album n in quel rettangolo
 * Eventi sul descrittore 3:
 *   A n foto nome<TAB>percorso    un album;   T album foto    finiti: quanti album e quante foto in tutto
 *   N foto                 quante sono quelle scelte
 *   P area k foto data nome       pronta: quante foto ci sono dentro, data (AAAAMMGG o 0) e nome della prima;   E area k   non c'e'
 *   D area x y w h         il rettangolo e' disegnato
 * Disegna nel file NSIPAD_SHM: tre aree di AREAC pixel XRGB, righe lunghe quanto lo schermo; 0 = niente. */
#define main foto_main
#include "../foto/foto.c"
#undef main
#include <dirent.h>
#include <ctype.h>
#include <math.h>
#include <sys/resource.h>
#define AREAC (1024 * 768)
#define MAXFOTO 60000

/* ---- le foto e gli album (una cartella che ne contiene almeno una) */
static struct album { char *path; int da, n, scelto; } *al; static int n_al;
static struct foto { uint32_t nome; int al; uint16_t w, h; } *fo; static int n_fo;      /* w: 0 = non ancora guardata, 1 = non si apre */
static char *nomi; static size_t n_nomi, c_nomi;
static void *cresci(void *p, size_t n) { p = realloc(p, n); if (!p) exit(1); return p; }
static int naturale(const char *a, const char *b)       /* "foto 9" prima di "foto 10" */
{
    while (*a && *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            const char *p, *q; long d;
            while (*a == '0') a++;
            while (*b == '0') b++;
            for (p = a; isdigit((unsigned char)*p); p++) ;
            for (q = b; isdigit((unsigned char)*q); q++) ;
            if ((d = (p - a) - (q - b)) || (d = strncmp(a, b, p - a))) return d < 0 ? -1 : 1;
            a = p; b = q; continue;
        }
        { int x = tolower((unsigned char)*a++), y = tolower((unsigned char)*b++); if (x != y) return x < y ? -1 : 1; }
    }
    return *a ? 1 : *b ? -1 : 0;
}
static int per_nome(const void *a, const void *b) { int d = naturale(nomi + ((const struct foto *)a)->nome, nomi + ((const struct foto *)b)->nome); return d ? d : strcmp(nomi + ((const struct foto *)a)->nome, nomi + ((const struct foto *)b)->nome); }
static int per_testo(const void *a, const void *b) { return naturale(*(char *const *)a, *(char *const *)b); }
static int immagine(const char *n)
{
    const char *e = strrchr(n, '.');
    return e && n[0] != '.' && strncmp(n, "schermata-", 10) && (!strcasecmp(e, ".jpg") || !strcasecmp(e, ".jpeg") || !strcasecmp(e, ".png"));
}
static void cerca(const char *dir, int giu)
{
    DIR *d = opendir(dir); struct dirent *e; char **sotto = 0, p[600]; int n = 0, i, da = n_fo; struct stat st;
    if (!d) return;
    while ((e = readdir(d))) {
        int t = e->d_type; size_t l = strlen(e->d_name) + 1;
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "lost+found") || snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p) continue;
        if (t != DT_DIR && t != DT_REG) { if (stat(p, &st)) continue; t = S_ISDIR(st.st_mode) ? DT_DIR : S_ISREG(st.st_mode) ? DT_REG : 0; }
        if (t == DT_DIR && giu && (l < 8 || strcmp(e->d_name + l - 8, ".pagine"))) {         /* non le pagine di un libro */
            sotto = cresci(sotto, (n + 1) * sizeof *sotto); sotto[n++] = strdup(p);
        }
        if (t != DT_REG || !immagine(e->d_name) || n_fo >= MAXFOTO) continue;
        if (n_nomi + l > c_nomi) nomi = cresci(nomi, c_nomi += 65536);
        if (!(n_fo % 512)) fo = cresci(fo, (n_fo + 512) * sizeof *fo);
        memcpy(nomi + n_nomi, e->d_name, l); fo[n_fo].nome = n_nomi; fo[n_fo].al = n_al; fo[n_fo].w = fo[n_fo].h = 0; n_nomi += l; n_fo++;
    }
    closedir(d);
    if (n_fo > da) {
        qsort(fo + da, n_fo - da, sizeof *fo, per_nome);
        al = cresci(al, (n_al + 1) * sizeof *al); al[n_al].path = strdup(dir); al[n_al].da = da; al[n_al].n = n_fo - da; al[n_al++].scelto = 0;
    }
    if (n) qsort(sotto, n, sizeof *sotto, per_testo);
    for (i = 0; i < n; i++) { cerca(sotto[i], giu - 1); free(sotto[i]); }
    free(sotto);
}
static void percorso(char *o, int n, int i) { snprintf(o, n, "%s/%s", al[fo[i].al].path, nomi + fo[i].nome); }
static void guarda(int i)                       /* quanto e' grande, dritta come va guardata */
{
    char p[900]; FILE *f; unsigned char m[24]; struct jpeg_decompress_struct c; int w = 1, h = 1;
    if (fo[i].w) return;
    percorso(p, sizeof p, i);
    if ((f = fopen(p, "rb"))) {
        if (fread(m, 1, 24, f) == 24) {
            if (m[0] == 0x89 && m[1] == 'P') { w = ex_n(m + 16, 4, 0); h = ex_n(m + 20, 4, 0); }
            else if (m[0] == 0xff && m[1] == 0xd8) {
                rewind(f); c.err = jpeg_std_error(&er.m); er.m.error_exit = jerr; er.m.output_message = jmsg;
                if (!setjmp(er.j)) {
                    jpeg_create_decompress(&c); jpeg_save_markers(&c, JPEG_APP0 + 1, 65535); jpeg_stdio_src(&c, f); jpeg_read_header(&c, TRUE);
                    if (!troppo(&c)) { w = c.image_width; h = c.image_height; if (esif(&c, 0) > 4) { int t = w; w = h; h = t; } }
                }
                jpeg_destroy_decompress(&c);
            }
        }
        fclose(f);
    }
    if (w < 2 || h < 2 || w > 65535 || h > 65535) w = h = 1;
    fo[i].w = w; fo[i].h = h;
}
static int rotta(int i) { guarda(i); return fo[i].w < 2; }
static int data_di(int i)                       /* quando e' stata scattata, AAAAMMGG; 0 = non si sa */
{
    char p[900], d[12]; FILE *f; struct jpeg_decompress_struct c; volatile int r = 0; int a, m, g;
    percorso(p, sizeof p, i); if (!(f = fopen(p, "rb"))) return 0;
    if (fgetc(f) == 0xff && fgetc(f) == 0xd8) {
        rewind(f); c.err = jpeg_std_error(&er.m); er.m.error_exit = jerr; er.m.output_message = jmsg;
        if (!setjmp(er.j)) {
            jpeg_create_decompress(&c); jpeg_save_markers(&c, JPEG_APP0 + 1, 65535); jpeg_stdio_src(&c, f); jpeg_read_header(&c, TRUE); esif(&c, d);
            if (sscanf(d, "%4d%*c%2d%*c%2d", &a, &m, &g) == 3 && a > 1900 && a < 2100 && m >= 1 && m <= 12 && g >= 1 && g <= 31) r = a * 10000 + m * 100 + g;
        }
        jpeg_destroy_decompress(&c);
    }
    fclose(f); return r;
}

/* ---- le schermate: che foto c'e' in ognuna. Si decidono una alla volta, e tornando indietro si ritrovano le stesse */
#define NSCH 16384
static struct sch { int a, b, ia, ib, giro; } sc[NSCH]; static int n_sc;
static int *ord_, n_ord, pos_, giro_, mescola, sw_ = 1024, sh_ = 768, intera, coppie = 1; static char *usata; static uint32_t seme;
static uint32_t caso(void) { seme ^= seme << 13; seme ^= seme >> 17; return seme ^= seme << 5; }
static void prepara(int g)                      /* l'ordine del giro g: sempre lo stesso, a parita' di seme */
{
    static uint32_t s0; int i, k, t, n = 0, tutti = 1;
    if (g < 0) { s0 = seme ? seme : 1; g = 0; }
    for (i = 0; i < n_al; i++) if (al[i].scelto) tutti = 0;
    ord_ = cresci(ord_, (n_fo + 1) * sizeof *ord_); usata = cresci(usata, n_fo + 1); memset(usata, 0, n_fo + 1);
    for (i = 0; i < n_al; i++) if (tutti || al[i].scelto) for (k = 0; k < al[i].n; k++) ord_[n++] = al[i].da + k;
    n_ord = n; giro_ = g; pos_ = 0; if (!mescola) return;
    seme = s0 + (uint32_t)g * 2654435761u; if (!seme) seme = 1; for (i = 0; i < 8; i++) caso();
    for (i = n - 1; i > 0; i--) { k = caso() % (i + 1); t = ord_[i]; ord_[i] = ord_[k]; ord_[k] = t; }
}
static int stretta(int i) { return sw_ > sh_ ? fo[i].w * 10 < fo[i].h * 9 : fo[i].w * 9 > fo[i].h * 10; }     /* occupa meno di meta' schermo: ce ne stanno due */
static int aggiungi(void)
{
    struct sch *s = sc + (n_sc & (NSCH - 1)); int j, giri = 0;
    for (;;) {
        while (pos_ < n_ord && (usata[pos_] || rotta(ord_[pos_]))) pos_++;
        if (pos_ < n_ord) break;
        if (giri++) return 0;                   /* un giro intero senza trovarne una buona */
        prepara(giro_ + 1);
    }
    s->ia = pos_; s->ib = s->b = -1; s->a = ord_[pos_]; s->giro = giro_; usata[pos_] = 1;
    if (coppie && stretta(s->a)) for (j = pos_ + 1; j < n_ord && j <= pos_ + 8; j++) if (!usata[j] && !rotta(ord_[j]) && stretta(ord_[j])) { s->ib = j; s->b = ord_[j]; usata[j] = 1; break; }
    n_sc++; return 1;
}
static void tronca(int k)                       /* dalla k in poi si decide di nuovo, ricominciando dalla sua foto */
{
    struct sch s; int q;
    if (k >= n_sc || k < 0 || k < n_sc - NSCH) return;
    s = sc[k & (NSCH - 1)]; prepara(s.giro); n_sc = k; pos_ = s.ia;
    for (q = k - 1; q >= 0 && q > k - NSCH && sc[q & (NSCH - 1)].giro == s.giro; q--) { usata[sc[q & (NSCH - 1)].ia] = 1; if (sc[q & (NSCH - 1)].ib >= 0) usata[sc[q & (NSCH - 1)].ib] = 1; }
}

/* ---- disegnare. Rimpicciolire bene conta piu' che fare in fretta: filtro bicubico, prima in verticale e poi in orizzontale */
struct pesi { int da, n; int16_t p[64]; };
static struct pesi *filtro(int s, int d)        /* per ognuno dei d pixel: da quali degli s, e quanto (la somma fa 1024) */
{
    struct pesi *v = malloc(d * sizeof *v); double k = (double)s / d, r = k > 1 ? k : 1; int x, i;
    if (!v) return 0;
    if (r > 15) r = 15;                         /* oltre basta un campione */
    for (x = 0; x < d; x++) {
        double c = (x + .5) * k - .5, w[64], t = 0; int a = ceil(c - 2 * r), b = floor(c + 2 * r), m = 0, q = 0;
        if (a < 0) a = 0;
        if (b > s - 1) b = s - 1;
        if (b < a) a = b = a > s - 1 ? s - 1 : a;
        if (b - a > 63) b = a + 63;
        for (i = a; i <= b; i++) { double z = fabs(i - c) / r; t += w[i-a] = z < 1 ? (1.5 * z - 2.5) * z * z + 1 : z < 2 ? ((-.5 * z + 2.5) * z - 4) * z + 2 : 0; }
        v[x].da = a; v[x].n = b - a + 1;
        for (i = 0; i <= b - a; i++) { v[x].p[i] = lrint(w[i] / t * 1024); q += v[x].p[i]; if (v[x].p[i] > v[x].p[m]) m = i; }
        v[x].p[m] += 1024 - q;
    }
    return v;
}
static int scala(uint32_t *d, int dst, int dw, int dh, const uint32_t *s, int sst, int sw, int sh)
{
    struct pesi *a = filtro(sw, dw), *b = filtro(sh, dh); int32_t *r = malloc((size_t)sw * 16); int x, y, i;
    if (!a || !b || !r) { free(a); free(b); free(r); return -1; }
    for (y = 0; y < dh; y++) {
        memset(r, 0, (size_t)sw * 16);
        for (i = 0; i < b[y].n; i++) { const uint8_t *q = (const uint8_t *)(s + (size_t)(b[y].da + i) * sst); int p = b[y].p[i]; if (p) for (x = 0; x < sw * 4; x++) r[x] += q[x] * p; }
        for (x = 0; x < sw * 4; x++) r[x] = (r[x] + 8) >> 4;        /* 0..255 per 64 */
        for (x = 0; x < dw; x++) {
            const int32_t *q = r + a[x].da * 4; int32_t t[4] = {32768, 32768, 32768, 32768}; const int16_t *p = a[x].p; int n = a[x].n, c;
            for (i = 0; i < n; i++, q += 4) for (c = 0; c < 4; c++) t[c] += q[c] * p[i];
            for (c = 0; c < 3; c++) { t[c] >>= 16; t[c] = t[c] < 0 ? 0 : t[c] > 255 ? 255 : t[c]; }
            d[(size_t)y * dst + x] = 0xff000000u | t[2] << 16 | t[1] << 8 | t[0];
        }
    }
    free(a); free(b); free(r); return 0;
}
/* Il fondo dietro a una foto che non riempie: la foto stessa, ingrandita, sfocata e scurita */
#define FO 48
static void fondo(uint32_t *d, int dst, int dw, int dh, const uint32_t *s, int sst, int sw, int sh)
{
    static uint32_t q[FO * FO]; static int v[2][FO][FO][3]; int cw = sw, ch = (int64_t)sw * dh / dw, x, y, c, k, g, i; static const unsigned char di[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    if (ch > sh) { ch = sh; cw = (int64_t)sh * dw / dh; }
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    if (scala(q, FO, FO, FO, s + (size_t)((sh - ch) / 2) * sst + (sw - cw) / 2, sst, cw, ch)) memset(q, 0, sizeof q);
    for (y = 0; y < FO; y++) for (x = 0; x < FO; x++) for (c = 0; c < 3; c++) v[0][y][x][c] = (q[y * FO + x] >> 8 * c & 255) * 128;      /* a meta' luce, per 256 */
    for (g = k = 0; g < 6; g++, k = !k) for (y = 0; y < FO; y++) for (x = 0; x < FO; x++) for (c = 0; c < 3; c++) {    /* tre volte per verso */
        int t = 0; for (i = -3; i <= 3; i++) { int z = (g & 1 ? y : x) + i; z = z < 0 ? 0 : z > FO - 1 ? FO - 1 : z; t += g & 1 ? v[k][z][x][c] : v[k][y][z][c]; } v[!k][y][x][c] = t / 7; }
    for (y = 0; y < dh; y++) {
        int fy = (int64_t)y * (FO - 1) * 256 / dh, y0 = fy >> 8, r[FO][3]; fy &= 255;
        for (x = 0; x < FO; x++) for (c = 0; c < 3; c++) r[x][c] = (v[k][y0][x][c] * (256 - fy) + v[k][y0+1][x][c] * fy) >> 8;
        for (x = 0; x < dw; x++) {
            int fx = (int64_t)x * (FO - 1) * 256 / dw, x0 = fx >> 8, z = di[y & 3][x & 3] * 16; uint32_t o = 0xff000000u; fx &= 255;
            for (c = 0; c < 3; c++) o |= (uint32_t)(((r[x0][c] * (256 - fx) + r[x0+1][c] * fx) >> 8) + z) >> 8 << 8 * c;      /* z: un velo di grana, senno' si vedono i gradini */
            d[(size_t)y * dst + x] = o;
        }
    }
}
static int cella(uint32_t *d, int st, int w, int h, int i, int taglia)     /* la foto i in w x h; taglia: riempie comunque */
{
    char p[900]; FILE *f; uint32_t *q = 0; int qw = 0, qh = 0, pieno, png, r = 0; int64_t a, b;
    if (rotta(i)) return -1;
    a = (int64_t)fo[i].w * h; b = (int64_t)fo[i].h * w; if (a > b) { int64_t t = a; a = b; b = t; }
    pieno = taglia || a * 100 >= b * (intera ? 97 : 62);        /* ritagliata per riempire, se se ne perde poco */
    percorso(p, sizeof p, i); if (!(f = fopen(p, "rb"))) return -1;
    png = fgetc(f) == 0x89; rewind(f);
    q = png ? load_png(p, &qw, &qh) : load_jpeg(f, w, h, &qw, &qh, pieno); fclose(f);
    if (!q || qw < 1 || qh < 1) { free(q); return -1; }
    if (pieno) {
        int cw = qw, ch = (int64_t)qw * h / w; if (ch > qh) { ch = qh; cw = (int64_t)qh * w / h; }
        if (cw < 1) cw = 1;
        if (ch < 1) ch = 1;
        r = scala(d, st, w, h, q + (size_t)((qh - ch) * 2 / 5) * qw + (qw - cw) / 2, qw, cw, ch);      /* le facce stanno piu' spesso in alto */
    } else {
        int dw = w, dh = (int64_t)qh * w / qw; if (dh > h) { dh = h; dw = (int64_t)qw * h / qh; }
        if (dw > qw * 3) { dw = qw * 3; dh = qh * 3; }
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
        fondo(d, st, w, h, q, qw, qw, qh);
        r = scala(d + (size_t)((h - dh) / 2) * st + (w - dw) / 2, st, dw, dh, q, qw, qw, qh);
    }
    free(q); return r;
}
static int componi(uint32_t *d, int st, int w, int h, int k)    /* la schermata k; se una foto non si apre si passa a quella dopo */
{
    int prove;
    for (prove = 0; prove < 200; prove++) {
        struct sch *s; int g = w > h ? w / 170 : h / 170, m, no = -1;
        if (k < 0 || k < n_sc - NSCH) return -1;
        while (n_sc <= k) if (!aggiungi()) return -1;
        s = sc + (k & (NSCH - 1));
        if (s->b < 0) { if (!cella(d, st, w, h, s->a, 0)) return 0; no = s->a; }
        else if (w > h) {
            m = (w - g) / 2; for (int y = 0; y < h; y++) for (int x = m; x < w - m; x++) d[(size_t)y * st + x] = 0xff000000u;
            if (cella(d, st, m, h, s->a, 0)) no = s->a; else if (cella(d + w - m, st, m, h, s->b, 0)) no = s->b; else return 0;
        } else {
            m = (h - g) / 2; for (int y = m; y < h - m; y++) for (int x = 0; x < w; x++) d[(size_t)y * st + x] = 0xff000000u;
            if (cella(d, st, w, m, s->a, 0)) no = s->a; else if (cella(d + (size_t)(h - m) * st, st, w, m, s->b, 0)) no = s->b; else return 0;
        }
        fo[no].w = fo[no].h = 1; tronca(k);
    }
    return -1;
}

/* ---- i comandi */
static uint32_t *ar;
static char cb[65536] = "\n"; static int cn = 1;     /* i comandi non ancora fatti; davanti a tutti c'e' sempre un ritorno a capo */
static void leggi_comandi(int aspetta)
{
    int r; fcntl(0, F_SETFL, aspetta ? 0 : O_NONBLOCK);
    while (cn < (int)sizeof cb - 1 && (r = read(0, cb + cn, sizeof cb - 1 - cn)) != 0) { if (r < 0) break; cn += r; if (aspetta) { cb[cn] = 0; return; } }
    cb[cn] = 0; if (aspetta) exit(0);           /* chi ci usa se n'e' andato */
}
static int dopo(const char *che) { return strstr(cb, che) != 0; }      /* fra quelli che aspettano ce n'e' gia' uno che comincia cosi' */
static void rileggi(int n, char **v)
{
    int i; char **pr = 0; int np = 0; char s[1000];
    for (i = 0; i < n_al; i++) { if (al[i].scelto) { pr = cresci(pr, (np + 1) * sizeof *pr); pr[np++] = strdup(al[i].path); } free(al[i].path); }
    n_al = n_fo = n_sc = 0; n_nomi = 0;
    for (i = 0; i < n; i++) cerca(v[i], 7);
    for (i = 0; i < np; i++) { for (int k = 0; k < n_al; k++) if (!strcmp(al[k].path, pr[i])) al[k].scelto = 1; free(pr[i]); }
    free(pr);
    for (i = 0; i < n_al; i++) { char *b = strrchr(al[i].path, '/'); ev(s, snprintf(s, sizeof s, "A %d %d %s\t%s\n", i, al[i].n, b ? b + 1 : al[i].path, al[i].path)); }
    ev(s, snprintf(s, sizeof s, "T %d %d\n", n_al, n_fo));
}
static int rett(int a, int x, int y, int w, int h) { return a >= 0 && a < 3 && x >= 0 && y >= 0 && w > 1 && h > 1 && x + w <= sw_ && y + h <= sh_; }
static void esegui(char *b, int argc, char **argv)
{
    char s[1300]; int a, x, y, w, h, k; unsigned u;
    switch (*b) {
    case 'R': rileggi(argc - 1, argv + 1); break;
    case 'X': for (k = 0; k < n_al; k++) al[k].scelto = 0; break;
    case '+': for (k = 0; k < n_al; k++) if (!strcmp(al[k].path, b + 2)) al[k].scelto = 1; break;
    case 'C': if (sscanf(b, "C %d %d %d %d", &w, &h, &k, &a) == 4 && w > 63 && h > 63 && w <= 1024 && h <= 1024 && w * h <= AREAC) { sw_ = w; sh_ = h; intera = k; coppie = a; } break;
    case 'V': if (sscanf(b, "V %d %u", &k, &u) == 2) { mescola = k; seme = u; n_sc = 0; prepara(-1); ev(s, snprintf(s, sizeof s, "N %d\n", n_ord)); } break;
    case 'Q': tronca(atoi(b + 1)); break;
    case 'Z': if ((a = atoi(b + 1)) >= 0 && a < 3) memset(ar + a * AREAC, 0, AREAC * 4); break;
    case 'P':
        if (sscanf(b, "P %d %d", &a, &k) != 2 || a < 0 || a > 2) break;
        snprintf(s, sizeof s, "\nP %d ", a); if (dopo(s) || dopo("\nV ") || dopo("\nC ")) break;
        if (componi(ar + a * AREAC, sw_, sw_, sh_, k)) ev(s, snprintf(s, sizeof s, "E %d %d\n", a, k));
        else { struct sch *c = sc + (k & (NSCH - 1)); ev(s, snprintf(s, sizeof s, "P %d %d %d %d %s\n", a, k, 1 + (c->b >= 0), data_di(c->a), nomi + fo[c->a].nome)); }
        break;
    case 'I':
        if (sscanf(b, "I %d %d %d %d %d %d", &a, &x, &y, &w, &h, &k) != 6 || !rett(a, x, y, w, h) || dopo("\nI ") || dopo("\nV ") || dopo("\nC ")) break;
        if (componi(ar + a * AREAC + (size_t)y * sw_ + x, sw_, w, h, k)) ev(s, snprintf(s, sizeof s, "E %d %d\n", a, k)); else ev(s, snprintf(s, sizeof s, "D %d %d %d %d %d\n", a, x, y, w, h));
        break;
    case 'M':
        if (sscanf(b, "M %d %d %d %d %d %d", &a, &x, &y, &w, &h, &k) != 6 || !rett(a, x, y, w, h) || k < 0 || k >= n_al || dopo("\nZ ")) break;
        for (u = 0; u < 5 && (int)u < al[k].n; u++) if (!cella(ar + a * AREAC + (size_t)y * sw_ + x, sw_, w, h, al[k].da + u, 1)) { ev(s, snprintf(s, sizeof s, "D %d %d %d %d %d\n", a, x, y, w, h)); break; }
        break;
    }
}
int main(int argc, char **argv)
{
    const char *shm = getenv("NSIPAD_SHM"); int fd, l; char *e; static char riga[1400]; struct rlimit lim = {150 << 20, 150 << 20};
    if (!shm || (fd = open(shm, O_RDWR)) < 0 || (ar = mmap(0, AREAC * 12, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)) == MAP_FAILED) return 1;
    close(fd);
#ifndef __SANITIZE_ADDRESS__
    setrlimit(RLIMIT_AS, &lim);                 /* una foto smisurata non deve togliere la memoria al resto */
#else
    (void)lim;
#endif
    for (;;) {
        leggi_comandi(0);
        if (!(e = strchr(cb + 1, '\n'))) { if (cn >= (int)sizeof cb - 1) cn = 1; leggi_comandi(1); continue; }
        l = e - cb - 1; if (l < (int)sizeof riga) { memcpy(riga, cb + 1, l); riga[l] = 0; } else riga[0] = 0;
        cn -= e - cb; memmove(cb, e, cn + 1);
        esegui(riga, argc, argv);
    }
}
