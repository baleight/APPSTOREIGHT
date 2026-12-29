// disegno.c - app Disegno: un foglio bianco, dieci colori, quattro spessori e la gomma. I disegni sono PNG nei Documenti: si comincia
// dall'elenco di quelli salvati (S_DLIST).
#include "ipadui.h"
#include "icona.h"
#define D_L 932                                 // foglio, a sinistra della tavolozza: 932x676, o 676x932 se nato in verticale
#define D_S 676
static int d_port;
#define D_W (d_port ? D_S : D_L)
#define D_H (d_port ? D_L : D_S)
#define D_UNDO 8
static unsigned cv[D_L*D_S], cv0[D_L*D_S];      // foglio; foglio prima del tratto in corso
static unsigned char dm[D_L*D_S];               // copertura del tratto in corso
static unsigned und[D_UNDO][D_L*D_S]; static struct { int x0, y0, x1, y1; } ub[D_UNDO]; static int un, uh;
static int d_ready, d_col, d_size = 1, d_er, stroke, d_mod; static char d_path[256];
static int bx0, by0, bx1, by1;                  // zona toccata dal tratto
static int px1, py1, px2, py2;                  // ultimi due punti, in quarti di pixel
static const unsigned d_pal[10] = {0x1a1a1e,0x8a8f98,0xe03a34,0xf58a1e,0xf7cf2a,0x3cb054,0x26b5b8,0x2f6fe4,0x8a4bd0,0x8a5a34};
static const unsigned char d_rad[4] = {2, 4, 8, 14};
static unsigned char disc[16][32*32]; static int disc_r;        // pennello, 4x4 posizioni frazionarie

static void d_brush(int r)
{
    int s, x, y, k, l;
    if (disc_r == r) return;
    for (s = 0; s < 16; s++) for (y = 0; y < 32; y++) for (x = 0; x < 32; x++) {
        int in = 0, cx = 128 + (s & 3) * 2 , cy = 128 + (s >> 2) * 2;       // ottavi di pixel, centro in 16
        for (k = 0; k < 4; k++) for (l = 0; l < 4; l++) { int dx = x * 8 + l * 2 + 1 - cx, dy = y * 8 + k * 2 + 1 - cy; in += dx * dx + dy * dy <= r * r * 64; }
        disc[s][y * 32 + x] = imin(255, in * 16);
    }
    disc_r = r;
}
static void d_dab(int qx, int qy)               // un'impronta del pennello
{
    int s = (qx & 3) | (qy & 3) << 2, ox = (qx >> 2) - 16, oy = (qy >> 2) - 16, r = disc_r + 1, x, y; unsigned c = d_er ? 0xffffff : d_pal[d_col];
    int x0 = imax(0, ox + 16 - r), x1 = imin(D_W, ox + imin(32, 18 + r)), y0 = imax(0, oy + 16 - r), y1 = imin(D_H, oy + imin(32, 18 + r));
    if (x0 >= x1 || y0 >= y1) return;
    for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) {
        int v = disc[s][(y - oy) * 32 + x - ox], i = y * D_W + x;
        if (v > dm[i]) { dm[i] = v; cv[i] = v == 255 ? c : mix(cv0[i], c, v); }     // niente bordi ripassati due volte
    }
    bx0 = imin(bx0, x0); by0 = imin(by0, y0); bx1 = imax(bx1, x1); by1 = imax(by1, y1);
}
static void d_curve(int ax, int ay, int mx, int my, int ex, int ey)         // curva di Bezier quadratica
{
    int d = iabs(mx - ax) + iabs(my - ay) + iabs(ex - mx) + iabs(ey - my), n = imin(256, d / (disc_r > 5 ? 8 : 3) + 1), i;
    for (i = 1; i <= n; i++) {
        int t = i * 256 / n, u = 256 - t;
        d_dab((u * u * ax + 2 * u * t * mx + t * t * ex) >> 16, (u * u * ay + 2 * u * t * my + t * t * ey) >> 16);
    }
    i = disc_r + 3;
    ax >>= 2; ay >>= 2; mx >>= 2; my >>= 2; ex >>= 2; ey >>= 2;
    {   int x0 = imax(0, imin(ax, imin(mx, ex)) - i), y0 = imax(0, imin(ay, imin(my, ey)) - i);
        inval(x0, TOPH + y0, imin(D_W, imax(ax, imax(mx, ex)) + i) - x0, imin(D_H, imax(ay, imax(my, ey)) + i) - y0); }
}
static void d_begin(void) { bx0 = D_W; by0 = D_H; bx1 = by1 = 0; }
static void d_commit(void)                      // chiude il tratto: la zona cambiata va fra gli annullabili
{
    int x, y;
    if (bx0 >= bx1 || by0 >= by1) return;
    for (y = by0; y < by1; y++) for (x = bx0; x < bx1; x++) { int i = y * D_W + x; und[uh][i] = cv0[i]; cv0[i] = cv[i]; dm[i] = 0; }
    ub[uh].x0 = bx0; ub[uh].y0 = by0; ub[uh].x1 = bx1; ub[uh].y1 = by1;
    uh = (uh + 1) % D_UNDO; un = imin(un + 1, D_UNDO); d_mod = 1; nav_inval(292, 120); nav_inval(666, 110);
}
static void d_undo(void)
{
    int x, y;
    if (!un) return;
    un--; uh = (uh + D_UNDO - 1) % D_UNDO; d_mod = 1;
    for (y = ub[uh].y0; y < ub[uh].y1; y++) for (x = ub[uh].x0; x < ub[uh].x1; x++) { int i = y * D_W + x; cv[i] = cv0[i] = und[uh][i]; }
    inval(ub[uh].x0, TOPH + ub[uh].y0, ub[uh].x1 - ub[uh].x0, ub[uh].y1 - ub[uh].y0); nav_inval(292, 120);
}
static void d_white(void)
{
    int i;
    d_begin(); for (i = 0; i < D_W * D_H; i++) cv[i] = 0xffffff;
    bx0 = by0 = 0; bx1 = D_W; by1 = D_H; d_commit(); inval(0, TOPH, D_W, D_H);
}
static int d_blank(void) { return !d_ready || (!un && !d_mod && !d_path[0]); }
static void d_init(void) { if (!d_ready) { d_ready = 1; set32(cv, 0xffffff, D_L * D_S); set32(cv0, 0xffffff, D_L * D_S); } }
static void d_fit(void)                         // foglio bianco: prende il verso dello schermo; disegno iniziato: lo schermo prende il suo
{ if (d_blank()) { d_port = PORT; d_init(); } else if (d_port != PORT) set_orient(d_port ? 2 : 0); }
static int d_down(int x, int y)
{
    if (x >= D_W || y < TOPH || y >= NAVY) return 0;
    stroke = 1; d_begin(); d_brush(d_er ? imin(15, d_rad[d_size] * 2) : d_rad[d_size]);
    px1 = px2 = x * 4 + 2; py1 = py2 = (y - TOPH) * 4 + 2;
    d_dab(px1, py1); inval(x - 17, imax(TOPH, y - 17), imin(D_W - x + 17, 35), imin(NAVY - y + 17, 35));
    return 1;
}
static void d_move(int x, int y)                // liscia: la curva passa per i punti medi
{
    int nx = x * 4 + 2, ny = (y - TOPH) * 4 + 2;
    d_curve((px1 + px2) / 2, (py1 + py2) / 2, px2, py2, (px2 + nx) / 2, (py2 + ny) / 2);
    px1 = px2; py1 = py2; px2 = nx; py2 = ny;
}
static void d_up(void) { d_curve((px1 + px2) / 2, (py1 + py2) / 2, px2, py2, px2, py2); d_commit(); stroke = 0; }

// PNG non compresso (blocchi deflate "stored"): lo legge qualsiasi programma.
#define RAW (D_H * (D_W * 3 + 1))
#define NBLK ((RAW + 65534) / 65535)
#define IDAT (2 + NBLK * 5 + RAW + 4)
static unsigned char pb[8 + 25 + 12 + 2 + 29 * 5 + D_L * (D_S * 3 + 1) + 4 + 12 + 1];      // il caso piu' grande, piu' uno
static unsigned char *be32(unsigned char *p, unsigned v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; return p + 4; }
static unsigned crc(const unsigned char *p, int n)
{
    static unsigned t[256]; unsigned c; int i, k;
    if (!t[1]) for (i = 0; i < 256; i++) { c = i; for (k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; }
    for (c = ~0u; n--; p++) c = t[(c ^ *p) & 255] ^ c >> 8;
    return ~c;
}
static unsigned char *chunk(unsigned char *p, const char *ty, int n) { p = be32(p, n); memcpy(p, ty, 4); return p + 4; }
static int d_quiet; static long d_ms;
static int d_save(void)
{
    unsigned char *p = pb, *z; int x, y, left = RAW, blk = 0; unsigned a = 1, b = 0; char m[96];
    if (!d_path[0]) new_name(d_path, sizeof d_path, "disegno-", ".png");
    memcpy(p, "\x89PNG\r\n\x1a\n", 8); p += 8;
    z = p = chunk(p, "IHDR", 13); p = be32(p, D_W); p = be32(p, D_H); *p++ = 8; *p++ = 2; *p++ = 0; *p++ = 0; *p++ = 0; p = be32(p, crc(z - 4, 17));
    z = p = chunk(p, "IDAT", IDAT); *p++ = 0x78; *p++ = 1;
#define OUT(v) do { unsigned v_ = (v); \
        if (!blk) { blk = imin(left, 65535); *p++ = left <= 65535; *p++ = blk; *p++ = blk >> 8; *p++ = ~blk; *p++ = ~blk >> 8; } \
        *p++ = v_; blk--; left--; a += v_; if (a >= 65521) a -= 65521; b += a; if (b >= 65521) b -= 65521; } while (0)
    for (y = 0; y < D_H; y++) { OUT(0); for (x = 0; x < D_W; x++) { unsigned c = cv[y * D_W + x]; OUT(c >> 16 & 255); OUT(c >> 8 & 255); OUT(c & 255); } }
#undef OUT
    p = be32(p, b << 16 | a); p = be32(p, crc(z - 4, IDAT + 4));
    z = p = chunk(p, "IEND", 0); p = be32(p, crc(z - 4, 4));
    if (put_file(d_path, pb, p - pb)) { say("Salvataggio non riuscito"); return -1; }
    d_mod = 0; snprintf(m, sizeof m, "Salvato in Documenti: %s", base(d_path)); if (!d_quiet) say(m);
    inval(0, 0, W, TOPH);
    return 0;
}
// Salva da solo il disegno dopo ms di pausa (0 = subito)
static void d_auto(int ms)
{
    static int was;
    if (!d_mod || stroke || (!d_path[0] && !un)) { was = 0; return; }        // un foglio ancora bianco non si salva
    if (!was || tdown) { was = 1; d_ms = t_ms; if (ms) return; }
    if (t_ms - d_ms < ms) return;
    was = 0; d_quiet = 1; if (d_save()) d_ms = t_ms + 10000, was = 1; d_quiet = 0;
}
int d_open(const char *path)                    // solo i PNG scritti da d_save: 1 = aperto
{
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC), n = 0, r, i, x, y, blk = 0, last = -1, op = d_port; const unsigned char *p = pb + 8 + 25 + 8 + 2;
    unsigned char h[29], *q = h;
    if (fd < 0) return 0;
    while (n < (int)sizeof pb && (r = read(fd, pb + n, sizeof pb - n)) > 0) n += r;
    close(fd);
    for (d_port = 0; d_port < 2; d_port++) { be32(h, D_W); be32(h + 4, D_H); if (n == 57 + IDAT && !memcmp(pb + 16, h, 8)) break; }
    if (d_port == 2) { d_port = op; return 0; }
    memcpy(q, "\x89PNG\r\n\x1a\n", 8); q = chunk(q + 8, "IHDR", 13); q = be32(q, D_W); q = be32(q, D_H); *q++ = 8; *q++ = 2; *q++ = 0; *q++ = 0; *q++ = 0;
    if (memcmp(pb, h, 29) || memcmp(pb + 37, "IDAT", 4)) { d_port = op; return 0; }
    d_init(); d_begin();
#define IN(v) do { if (!blk) { last = p[0]; blk = p[1] | p[2] << 8; if (last > 1 || !blk || p + 5 + blk > pb + sizeof pb) { cpy32(cv, cv0, D_L * D_S); d_port = op; return 0; } p += 5; } (v) = *p++; blk--; } while (0)
    for (y = 0; y < D_H; y++) { IN(r); for (x = 0; x < D_W; x++) { IN(r); IN(i); IN(n); cv[y * D_W + x] = r << 16 | i << 8 | n; } }
#undef IN
    bx0 = by0 = 0; bx1 = D_W; by1 = D_H; d_commit(); d_mod = 0;
    strlcpy(d_path, path, sizeof d_path); go(S_DRAW);
    return 1;
}

// ---------------------------------------------------------- si comincia da qui: i disegni salvati, dall'ultimo
// Le miniature si leggono dal PNG saltando punti e righe, una per giro del ciclo principale; in memoria restano solo quelle che servono adesso.
#define S_DLIST (S_APP + 40)
#define E_MAX 200
#define E_COL (PORT ? 3 : 4)
#define E_CW ((W - 24 - (E_COL - 1) * 14 - 16) / E_COL)
#define E_CH 222                                // miniatura, nome e data
#define E_IW (E_CW - 20)
#define E_IH 168
#define E_Y (TOPH + 10)
#define E_H (NAVY - 8 - E_Y)
#define E_X(i) (12 + (i) % E_COL * (E_CW + 14))
#define E_YY(i) (E_Y + (i) / E_COL * (E_CH + 12) - sc_e.pos)
#define E_MIN 20                                // quante miniature si tengono
static struct foglio { char f[120]; long m; int n, port; } e_f[E_MAX]; static short e_o[E_MAX]; static int e_n;
static struct { int di, w, h; unsigned uso; unsigned px[236 * E_IH]; } e_m[E_MIN]; static unsigned e_uso; static struct scroll sc_e = {.dir = -1};
static int e_prima(const struct foglio *a, const struct foglio *b)      // senza data (l'orologio non era ancora regolato) in fondo, per numero
{ return a->m != b->m ? a->m > b->m : a->n != b->n ? a->n > b->n : strcmp(a->f, b->f) < 0; }
static int e_nostro(const char *p, long n)      // un PNG scritto da d_save? 0 no, 1 coricato, 2 in piedi
{
    unsigned char h[41]; int fd, r, k, op = d_port, si = 0; unsigned char t[8];
    if (n < D_L * D_S * 3 || n > D_L * D_S * 3 + 4096 || (fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) return 0;
    r = read(fd, h, sizeof h); close(fd); if (r != sizeof h || memcmp(h, "\x89PNG\r\n\x1a\n", 8) || memcmp(h + 24, "\10\2\0\0\0", 5) || memcmp(h + 37, "IDAT", 4)) return 0;
    for (k = 0; k < 2; k++) { d_port = k; be32(t, D_W); be32(t + 4, D_H); if (n == 57 + IDAT && !memcmp(h + 16, t, 8)) si = k + 1; }
    d_port = op; return si;
}
static void e_leggi(void)
{
    struct dirent de, *r; struct stat st; DIR *d = opendir(DOCDIR); char p[300]; const char *q; int i, k, v; struct foglio x;
    for (i = 0; i < E_MIN; i++) e_m[i].di = -1;
    for (e_n = 0; d && !readdir_r(d, &de, &r) && r; ) {
        if (de.d_name[0] == '.' || !is_ext(de.d_name, ".png") || strlen(de.d_name) >= sizeof x.f) continue;
        snprintf(p, sizeof p, DOCDIR "/%s", de.d_name); if (stat(p, &st) || !S_ISREG(st.st_mode) || !(v = e_nostro(p, st.st_size))) continue;
        strcpy(x.f, de.d_name); q = strrchr(x.f, '-'); x.n = q ? atoi(q + 1) : 0; x.m = st.st_mtime > 1700000000 ? st.st_mtime : 0; x.port = v - 1;
        if (e_n < E_MAX) k = e_n++;
        else { for (k = 0, i = 1; i < E_MAX; i++) if (e_prima(e_f + k, e_f + i)) k = i; if (!e_prima(&x, e_f + k)) continue; }
        e_f[k] = x;
    }
    if (d) closedir(d);
    for (i = 0; i < e_n; i++) { for (k = i; k > 0 && e_prima(e_f + i, e_f + e_o[k-1]); k--) e_o[k] = e_o[k-1]; e_o[k] = i; }
}
static int e_ha(int di) { int i; for (i = 0; i < E_MIN; i++) if (e_m[i].di == di) return i; return -1; }
static void e_mini(int di)                      // una miniatura: di ogni riga che serve si legge solo quella
{
    static unsigned char l[D_L * 3 + 6]; char p[300]; int i, k = 0, x, y, fd, sw = e_f[di].port ? D_S : D_L, sh = e_f[di].port ? D_L : D_S, w, h, rb = sw * 3 + 1;
    for (i = 1; i < E_MIN; i++) if (e_m[i].uso < e_m[k].uso) k = i;
    if (sw * E_IH > sh * E_IW) { w = E_IW; h = E_IW * sh / sw; } else { h = E_IH; w = E_IH * sw / sh; }
    w = imin(w, 236); e_m[k].di = di; e_m[k].w = w; e_m[k].h = h; e_m[k].uso = ++e_uso; set32(e_m[k].px, 0xffffff, w * h);
    snprintf(p, sizeof p, DOCDIR "/%s", e_f[di].f); if ((fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) return;
    for (y = 0; y < h; y++) {                   // la media di due punti per due: le linee sottili non spariscono
        unsigned s[236][3]; int j; memset(s, 0, sizeof s);
        for (j = 0; j < 2; j++) {
            int r = (y * 2 + j) * sh / (h * 2) * rb, a = r + r / 65535 * 5, z = r + rb - 1, n = rb + (z / 65535 - r / 65535) * 5, o, c;      // ogni 65535 byte cinque di intestazione
            if (lseek(fd, 43 + 5 + a, SEEK_SET) < 0 || read(fd, l, n) != n) { close(fd); return; }
            if (n > rb) { o = 65535 - r % 65535; memmove(l + o, l + o + 5, rb - o); }
            for (x = 0; x < w; x++) for (i = 0; i < 2; i++) { const unsigned char *q = l + 1 + (x * 2 + i) * sw / (w * 2) * 3; for (c = 0; c < 3; c++) s[x][c] += q[c]; }
        }
        for (x = 0; x < w; x++) e_m[k].px[y * w + x] = s[x][0] / 4 << 16 | s[x][1] / 4 << 8 | s[x][2] / 4;
    }
    close(fd);
}
static void e_layout(void)
{
    int i, a, b, r = (e_n + E_COL - 1) / E_COL;
    nav(B_DNEW, 846, 170, ST_ACC, SY_note_add "  Nuovo disegno");
    sc_e.x = 0; sc_e.y = E_Y; sc_e.w = W; sc_e.h = E_H; sc_e.max = imax(0, r * (E_CH + 12) - 12 - E_H); sc_e.pos = imax(0, imin(sc_e.pos, sc_e.max));
    for (i = 0; i < e_n; i++) { a = E_YY(i); b = imin(a + E_CH, E_Y + E_H); a = imax(a, E_Y); if (b > a) add(B_ROW + i, E_X(i), a, E_CW, b - a, ST_ROW, 0); }
}
static void e_data(char *o, int n, long m)
{
    static const char *const me[12] = {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre"}; int y, k, g, y2, a, b;
    o[0] = 0; if (!m) return;
    if (m / 86400 == today()) { hhmm(o, m % 86400); return; }
    if (m / 86400 == today() - 1) { strlcpy(o, "ieri", n); return; }
    d_civil(today(), &y2, &a, &b); d_civil(m / 86400, &y, &k, &g); if (y == y2) snprintf(o, n, "%d %s", g, me[k-1]); else snprintf(o, n, "%d %s %d", g, me[k-1], y);
}
static void e_draw(void)
{
    int i, k, j, x, y, px, py, s0 = cy0, s1 = cy1, w; char t[120], d[40]; unsigned bg;
    if (!e_n) { empty(PORT ? 330 : 230, SY_palette, "Nessun disegno", "Tocca Nuovo disegno per cominciare."); return; }
    cy0 = imax(cy0, E_Y); cy1 = imin(cy1, E_Y + E_H);
    for (i = 0; i < e_n; i++) {
        x = E_X(i); y = E_YY(i); if (y >= cy1 || y + E_CH <= cy0) continue;
        bg = down_on(B_ROW + i) ? held(C(CARD), C(ON_SURFACE)) : C(CARD); rrect(x, y, E_CW, E_CH, 16, bg, 256);
        if ((k = e_ha(e_o[i])) >= 0) {
            w = e_m[k].w; e_m[k].uso = ++e_uso; px = x + (E_CW - w) / 2; py = y + 10 + (E_IH - e_m[k].h) / 2;
            for (j = imax(0, cy0 - py); j < e_m[k].h && py + j < cy1; j++) { int a = imax(0, cx0 - px), b = imin(w, cx1 - px); if (b > a) cpy32(bb + (py + j) * W + px + a, e_m[k].px + j * w + a, b - a); }
            edge(px, py, w, e_m[k].h, 4, 1, C(OUTLINE_VAR));
        } else sym(x + E_CW / 2 - 12, y + 10 + E_IH / 2 - 12, SY_image, C(ON_SURFACE_VAR));
        stem(t, sizeof t, e_f[e_o[i]].f); e_data(d, sizeof d, e_f[e_o[i]].m);
        text(&f_txt, x + 14, y + E_IH + 20, clip(&f_txt, t, E_CW - 36 - width(&f_small, d)), C(ON_SURFACE)); textr(&f_small, x + E_CW - 12, y + E_IH + 23, d, C(ON_SURFACE_VAR));
    }
    cy0 = s0; cy1 = s1; bar(&sc_e);
}
static void e_tick(void)                        // la prima che si vede e non c'e' ancora
{
    int i, y; if (scr != S_DLIST || rc_on || tdown) return;
    for (i = 0; i < e_n; i++) { y = E_YY(i); if (y < E_Y + E_H && y + E_CH > E_Y && e_ha(e_o[i]) < 0) { e_mini(e_o[i]); inval(E_X(i), imax(E_Y, y), E_CW, E_CH); return; } }
}
static void e_nuovo(void) { d_auto(0); d_white(); un = d_mod = 0; d_path[0] = 0; d_port = PORT; }

static int d_file(const char *path, int from) { return from == S_FILE && in_docs(path) && is_ext(path, ".png") && d_open(path); }        // se c'e' Foto lo chiede lei
int d_gone(const char *path) { if (strcmp(path, d_path)) return 0; d_white(); d_path[0] = 0; un = d_mod = 0; return 1; }        // eliminato da File o da Foto: anche qui, senno' si salverebbe di nuovo da solo
static void d_layout(void)
{
    int i; if (scr == S_DLIST) { e_layout(); return; }
    nav(B_UNDO, 292, 120, un ? ST_TXT : ST_DIS, SY_undo " Annulla"); nav(B_DNEW, 420, 120, ST_TXT, SY_note_add " Nuovo");
    nav(B_DOPEN, 548, 110, ST_TXT, SY_folder_f " Apri..."); nav(B_DSAVE, 666, 110, d_mod ? ST_ACC : ST_DIS, "Salva");
    for (i = 0; i < 10; i++) add(B_COL + i, D_W + 2 + (i % 2) * 45, TOPH + 6 + i / 2 * 72, 44, 68, ST_SW, 0);
    for (i = 0; i < 4; i++) add(B_SIZE + i, D_W + 2 + (i % 2) * 45, TOPH + 384 + i / 2 * 64, 44, 60, ST_SW, 0);
    add(B_ERASE, D_W + 4, TOPH + 530, 84, 60, d_er ? ST_ACC : ST_NORM, "Gomma");
}
static void d_draw(void)
{
    int y, i; if (scr == S_DLIST) { e_draw(); return; }
    for (y = imax(cy0, TOPH); y < imin(cy1, NAVY); y++) cpy32(bb + y * W + cx0, cv + (y - TOPH) * D_W + cx0, imin(cx1, D_W) - cx0);
    fill(D_W, TOPH, W - D_W, D_H, C(BOX));
    for (i = 0; i < nb; i++) {              // colori e spessori
        struct btn *b = B + i; int cx = b->x + 22, cy = b->y + b->h / 2, on = press == b->id && press_in;
        if (b->st != ST_SW) continue;
        if (b->id < B_SIZE) { int r = on ? 12 : 15, k = b->id - B_COL; if (k == d_col && !d_er) edge(cx - 21, cy - 21, 42, 42, 21, 3, C(ACCENT)); disk(cx, cy, r, d_pal[k]); }
        else { int k = b->id - B_SIZE, r = d_rad[k], s = k == d_size; if (s || on) rrect(b->x + 1, b->y + 9, 42, 42, 21, s ? C(PRIMARY_BOX) : C(BOX_HIGHEST), 256); disk(cx, cy, r, s ? C(ON_PRIMARY_BOX) : C(ON_SURFACE_VAR)); }
    }
}
static const char *d_title(char *b, int n) { if (scr == S_DLIST) { if (!e_n) return "Disegno"; snprintf(b, n, "Disegno  •  %d", e_n); return b; } snprintf(b, n, "%s", d_path[0] ? base(d_path) : "Disegno"); return b; }
static int d_action(int id)
{
    if (scr == S_DLIST && id >= B_ROW && id < B_ROW + e_n) {
        char p[300]; snprintf(p, sizeof p, DOCDIR "/%s", e_f[e_o[id - B_ROW]].f); d_auto(0);
        if (!strcmp(p, d_path) && d_ready) go(S_DRAW); else if (!d_open(p)) { say("Non si può aprire"); e_leggi(); inval_all(); }
        return 1;
    }
    if (id >= B_COL && id < B_COL + 10) { d_col = id - B_COL; d_er = 0; inval(D_W, TOPH, W - D_W, D_H); return 1; }
    if (id >= B_SIZE && id < B_SIZE + 4) { d_size = id - B_SIZE; inval(D_W, TOPH, W - D_W, D_H); return 1; }
    switch (id) {
    case B_DRAW: go(S_DLIST); break;
    case B_DOPEN: action(B_FDOC); break;
    case B_UNDO: d_undo(); nav_inval(666, 110); break;
    case B_DNEW:
        if (scr == S_DLIST) { e_nuovo(); go(S_DRAW); break; }
        if (d_mod) { ask(id, "Iniziare un nuovo disegno?", "Le modifiche non salvate andranno perse.", "Nuovo", 1); break; }
        d_white(); un = d_mod = 0; d_path[0] = 0; inval_all(); break;
    case B_DSAVE: d_save(); inval_btn(B_DSAVE); break;
    case B_ERASE: d_er = !d_er; inval(D_W, TOPH, W - D_W, D_H); break;
    default: return 0;
    }
    return 1;
}
static int d_confirm(int act) { if (act != B_DNEW) return 0; d_white(); un = d_mod = 0; d_path[0] = 0; return 1; }
static int d_touch(int ev, int x, int y)
{
    if (scr != S_DRAW) return 0;
    if (ev == T_DOWN) return d_down(x, y);
    if (ev == T_MOVE) { if (stroke) d_move(x, y); } else if ((ev == T_UP || ev == T_CANCEL) && stroke) d_up();
    return 0;
}
static void d_enter(int from) { if (scr == S_DLIST) { d_auto(0); if (from != S_DRAW) sc_e.pos = 0; e_leggi(); } else d_fit(); }
static int d_back(void) { if (scr != S_DRAW || rt_here()) return 0; go(S_DLIST); return 1; }        // all'elenco, se non l'ha aperto un'altra app
static int d_reopen(int s) { if (s == S_DRAW) { go(s); return 1; } return 0; }
static struct scroll *d_scroller(void) { return scr == S_DLIST ? &sc_e : 0; }
static int d_turn(int o) { return scr == S_DRAW && !d_blank() && (o >= 2) != d_port; }           // un disegno resta nel verso in cui e' nato
static void d_turned(void) { int i; if (scr == S_DRAW) d_fit(); for (i = 0; i < E_MIN; i++) e_m[i].di = -1; }
static void d_tick(void) { d_auto(4000); e_tick(); }
static void d_flush(void) { d_auto(0); }
static const struct ap_word d_words[] = {{B_DRAW, "Disegno", "disegnare colori dipingere"}, {0}};
APP = {APP_HEAD("disegno", "Disegno"), .home = B_DRAW, .ord = 180, .scr = {S_DRAW, S_DLIST}, .words = d_words, .sym = &ic_palette, .hue = 8, .stop = d_flush, .save = d_flush, .enter = d_enter, .layout = d_layout, .draw = d_draw,
    .title = d_title, .action = d_action, .confirm = d_confirm, .touch = d_touch, .back = d_back, .reopen = d_reopen, .scroller = d_scroller, .turn = d_turn, .turned = d_turned, .tick = d_tick, .open = d_file};
