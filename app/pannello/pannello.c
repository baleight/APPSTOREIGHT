// pannello.c - app Pannello: lo stato del PC sulla scrivania, e i suoi comandi col tocco.
// Qui si disegna soltanto. Che cosa c'e' nelle pagine lo decide il PC (../../pannello/pannello.py): si collega dal cavo USB e manda riquadri
// gia' composti, fatti di righe, una per ogni cosa da disegnare. Da qui partono solo la pagina aperta e il nome di quello che si tocca: mai
// un comando. Quando l'app si chiude o lo schermo si spegne si chiude anche il collegamento, e il PC smette di lavorare.
//
// Dal PC:   V 1 nome                     comincia: la versione di queste righe e il nome del PC
//           N quante questa              le pagine;  n i simbolo Nome  ognuna (simbolo: un nome di pg_sym, o -)
//           Z                            via tutti i riquadri
//           Q k x y w h                  il riquadro k: seguono le sue righe, poi un punto da solo
//           X k                          via il riquadro k
//           I w h base64                 l'immagine (RGB565)
//           A 0|1                        1 = lo schermo resta acceso
//           M testo                      un avviso, in basso
//           K n                          fine: si risponde "k n". Se non arriva niente per 6 secondi il collegamento e' caduto
// Nei riquadri: c = colore (la lettera, in col), f = carattere (0-6, in fon), s = simbolo (il posto in simboli.txt; -1 = nessuno), id = il
// nome da rimandare, senza spazi
//           r c raggio x y w h           un rettangolo
//           l x y w                      una linea
//           t f lato c x y w testo       lato 0: comincia in x; 1: finisce in x; 2: al centro di x..x+w. Se w non e' 0, oltre si accorcia
//           + f c dx testo               va avanti dopo il testo di prima, sulla stessa riga
//           p f c x y w n testo          va a capo in w, al massimo n righe; \037 = a capo
//           s c x y s                    un simbolo
//           b c1 c2 x y s                un simbolo c2 in un cerchio c1
//           g c x y w v                  avanzamento, v da 0 a 1000
//           G c pieno x y w h dati       un grafico: due cifre esadecimali per ogni valore, da 00 a 64
//           i x y w h raggio             l'immagine
//           B tipo x y w h s id testo    un pulsante: 0 normale, 1 principale, 2 pericoloso, 3 contornato, 4 solo testo, 5 spento, 6 scelto
//           T x y w h s id testo         un pulsante grande, col simbolo sopra
//           L x y acceso id              un interruttore
//           H raggio x y w h id          una zona che si tocca
//           V x y w v id                 un cursore
// Al PC:    V 1 W H alto basso a0 h0 ... a6 h6      le misure: lo schermo, dove comincia e finisce la pagina, i caratteri (sopra la riga, in tutto)
//           p i   la pagina;   t id   toccato;   s id v   il cursore;   k n
#include "ipadui.h"
#include "icona.h"
#include "simboli.h"
#define PORT_PN 3131
#define PN_BOX 24                               // riquadri in una pagina, pulsanti in un riquadro, byte di un riquadro
#define PN_IDS 14
#define PN_LEN 4000
#define PN_PG 12
#define PN_IMG 128
enum { B_PN = B_APP + 80, B_PNPG, B_PNX = B_PNPG + PN_PG, S_PN = S_APP + 80 };
static struct { short x, y, w, h; int n; char t[PN_LEN]; } BX[PN_BOX];         // w = 0: non c'e'. t: le righe, ognuna chiusa da uno zero
static struct { const char *s; char lab[40]; } PG[PN_PG]; static int pg_n, pg;
static int ln = -1, cn = -1, st, awake, rk = -1, rn, il; static long rx_t, ln_t; static short rr[4];   // chi ascolta, il PC; st: 1 collegato, 2 e' di un'altra versione; rk: il riquadro che sta arrivando
static char in[PN_IMG * PN_IMG * 8 / 3 + 200], rt[PN_LEN], pc[40];
static unsigned im[PN_IMG * PN_IMG]; static int im_w, im_h;
static struct { char id[24]; int on, x, w, v; long t; } sl;                    // il cursore che si trascina; t: fin quando vale il nostro valore e non quello del PC

static const struct font *const fon[7] = {&f_small, &f_txt, &f_lab, &f_title, &f_mid, &f_big, &f_m10};        // f_mid: solo cifre; f_m10: a larghezza fissa
static const unsigned char col[] = {C_ON_SURFACE, C_ON_SURFACE_VAR, C_ACCENT, C_PRIMARY, C_ON_PRIMARY, C_PRIMARY_BOX, C_ON_PRIMARY_BOX, C_SECONDARY_BOX, C_ON_SECONDARY_BOX, C_TERTIARY, C_ON_TERTIARY,
    C_TERTIARY_BOX, C_ON_TERTIARY_BOX, C_GOOD, C_GOOD_BAR, C_GOOD_BOX, C_ON_GOOD_BOX, C_WARN, C_WARN_BAR, C_WARN_BOX, C_ON_WARN_BOX, C_ERROR, C_ERROR_BAR, C_ERROR_BOX, C_ON_ERROR_BOX, C_CARD,     // a-z
    C_SURFACE, C_BOX, C_BOX_HIGH, C_BOX_HIGHEST, C_OUTLINE, C_OUTLINE_VAR, C_ON_ERROR};                                                                                                              // A-G

// ---------------------------------------------------------- leggere le righe
static int num_(const char **p)
{
    const char *q = *p; int v = 0, m;
    while (*q == ' ') q++;
    if ((m = *q == '-')) q++;
    while (*q >= '0' && *q <= '9') { if (v < 100000) v = v * 10 + *q - '0'; q++; }
    if (*q == ' ') q++;
    *p = q; return m ? -v : v;
}
static int dim_(const char **p) { return imax(-2048, imin(2048, num_(p))); }      // una misura sullo schermo
static unsigned col_(const char **p)
{
    int c = **p, i = c >= 'a' && c <= 'z' ? c - 'a' : c >= 'A' && c <= 'Z' ? c - 'A' + 26 : 0;
    if (c) (*p)++;
    if (**p == ' ') (*p)++;
    return as_c[col[i < (int)sizeof col ? i : 0]];
}
static const struct font *fon_(const char **p) { return fon[(unsigned)num_(p) % 7]; }
struct hot { int op, st, x, y, w, h, v, s; char id[24]; const char *lab; };    // quello che si tocca
static int hot(const char *p, struct hot *o)    // 1 = in questa riga c'e' un pulsante, 2 = un cursore
{
    int i = 0; o->op = p[0]; o->st = o->v = o->h = 0; o->s = -1;
    if (!p[0] || !strchr("BTLHV", p[0])) return 0;
    p++;
    if (o->op == 'B' || o->op == 'H') o->st = num_(&p);
    o->x = dim_(&p); o->y = dim_(&p);
    if (o->op == 'V') { o->w = dim_(&p); o->v = num_(&p); }
    else if (o->op == 'L') { o->v = num_(&p); o->x -= 10; o->y -= 8; o->w = 72; o->h = 48; }
    else { o->w = dim_(&p); o->h = dim_(&p); if (o->op != 'H') o->s = num_(&p); }
    while (*p > ' ' && i < (int)sizeof o->id - 1) o->id[i++] = *p++;
    o->id[i] = 0; while (*p > ' ') p++;
    o->lab = *p ? p + 1 : p;
    return o->op == 'V' ? 2 : 1;
}
#define EACH(p, k) for ((p) = BX[k].t; *(p); (p) += strlen(p) + 1)

// ---------------------------------------------------------- il collegamento
struct sa { unsigned short fam, port; unsigned char ip[4]; char z[8]; };
static void out(const char *s) { if (cn >= 0) write(cn, s, strlen(s)); }       // se il PC non c'e' piu' lo dice la prossima lettura
static void hello(void)
{
    char b[240]; int i, n = snprintf(b, sizeof b, "V 1 %d %d %d %d", W, H, TOPH, NAVY);
    for (i = 0; i < 7; i++) n += snprintf(b + n, sizeof b - n, " %d %d", fon[i]->asc, fon[i]->h);
    snprintf(b + n, sizeof b - n, "\np %d\n", pg); out(b);
}
static void wipe(void) { int k; for (k = 0; k < PN_BOX; k++) BX[k].w = 0; sl.on = 0; sl.t = 0; rk = -1; if (scr == S_PN) inval_all(); }
static void drop(void) { if (cn < 0) return; close(cn); cn = -1; il = awake = im_w = 0; if (st == 1) st = 0; wipe(); }
static void shut(void) { drop(); if (ln >= 0) close(ln); ln = -1; st = 0; }
static void listen_(void)                       // solo dal cavo: l'indirizzo e' quello della rete USB, e il kernel scarta quello che arriva da altre parti
{
    struct sa a = {2, PORT_PN >> 8 | (PORT_PN & 255) << 8, {192, 168, 7, 2}}; int on = 1;
    if (ln >= 0) close(ln);
    ln_t = t_ms; if ((ln = my_syscall3(__NR_socket, 2, 1 | O_NONBLOCK | O_CLOEXEC, 0)) < 0) { ln = -1; return; }
    my_syscall5(__NR_setsockopt, ln, 1, 2, &on, 4);                            // SO_REUSEADDR
#ifdef UI_TEST
    a.ip[0] = 127; a.ip[1] = a.ip[2] = 0; a.ip[3] = 1;
#else
    if (my_syscall5(__NR_setsockopt, ln, 1, 25, "usb0", 5) < 0) goto bad;      // SO_BINDTODEVICE
#endif
    if (my_syscall3(__NR_bind, ln, &a, sizeof a) >= 0 && my_syscall2(__NR_listen, ln, 2) >= 0) return;
bad: close(ln); ln = -1;
}
static void answer(void)                        // il PC si e' collegato. Se ce n'era gia' uno, il programma e' ripartito: vale quello nuovo
{
    struct sa a; unsigned n = sizeof a; int on = 1, s = my_syscall4(__NR_accept4, ln, &a, &n, O_NONBLOCK | O_CLOEXEC);
    if (s < 0) return;
#ifndef UI_TEST
    if (a.fam != 2 || a.ip[0] != 192 || a.ip[1] != 168 || a.ip[2] != 7) { close(s); return; }
#endif
    drop(); cn = s; rx_t = t_ms; my_syscall5(__NR_setsockopt, s, 6, 1, &on, 4); hello();      // TCP_NODELAY
}
static void page(int i) { char b[16]; if (st != 1 || i < 0 || i >= pg_n || i == pg) return; pg = i; wipe(); snprintf(b, sizeof b, "p %d\n", i); out(b); }

// ---------------------------------------------------------- quello che arriva
static const struct { const char *n, *s; } pg_sym[] = {     // la barra in basso la disegna il sistema: questi sono fra i suoi simboli
    {"monitoring", SY_monitoring}, {"tune", SY_tune}, {"robot_2", SY_robot_2}, {"apps", SY_apps}, {"music_note", SY_music_note}, {"volume_up", SY_volume_up}, {"terminal", SY_terminal}, {"language", SY_language},
    {"desktop_windows", SY_desktop_windows}, {"home", SY_home}, {"star", SY_star}, {"settings", SY_settings}, {"schedule", SY_schedule}, {"bolt", SY_bolt}, {"memory", SY_memory}, {"storage", SY_storage}, {"lan", SY_lan},
    {"mail", SY_mail}, {"work", SY_work}, {"checklist", SY_checklist}, {"flag", SY_flag}, {"error", SY_error}, {"info", SY_info}, {"light_mode", SY_light_mode}, {"folder", SY_folder_f}, {"timer", SY_timer}, {"mic", SY_mic}};
static void picture(const char *p)
{
    int w = num_(&p), h = num_(&p), i, n = 0, v = 0, b = 0, k = 0; im_w = 0;
    if (w < 1 || h < 1 || w > PN_IMG || h > PN_IMG) return;
    for (; *p && k < w * h; p++) {
        i = *p >= 'A' && *p <= 'Z' ? *p - 'A' : *p >= 'a' && *p <= 'z' ? *p - 'a' + 26 : *p >= '0' && *p <= '9' ? *p - '0' + 52 : *p == '+' ? 62 : *p == '/' ? 63 : -1;
        if (i < 0) break;
        v = v << 6 | i; b += 6; if (b < 8) continue;
        b -= 8; i = v >> b & 255; v &= (1 << b) - 1;
        if (!(n++ & 1)) im[k] = i;
        else { unsigned q = im[k] | i << 8, r = q >> 11, g = q >> 5 & 63, a = q & 31; im[k++] = RGB(r << 3 | r >> 2, g << 2 | g >> 4, a << 3 | a >> 2); }
    }
    if (k == w * h) { im_w = w; im_h = h; }
}
static void box_end(void)                       // e' arrivato tutto un riquadro: se e' cambiato si ridisegna
{
    int k = rk; rk = -1; rt[rn++] = 0;
    if (BX[k].w == rr[2] && BX[k].x == rr[0] && BX[k].y == rr[1] && BX[k].h == rr[3] && BX[k].n == rn && !memcmp(BX[k].t, rt, rn)) return;
    if (BX[k].w && scr == S_PN) inval(BX[k].x, BX[k].y, BX[k].w, BX[k].h);
    BX[k].x = rr[0]; BX[k].y = rr[1]; BX[k].w = rr[2]; BX[k].h = rr[3]; BX[k].n = rn; memcpy(BX[k].t, rt, rn);
    if (scr == S_PN) inval(rr[0], rr[1], rr[2], rr[3]);
}
static void row(char *l)
{
    const char *p = l + (l[0] ? 1 : 0); int i, k; char b[24];
    if (rk >= 0) {
        if (l[0] == '.' && !l[1]) box_end();
        else if (l[0] && (k = strlen(l) + 1) < PN_LEN - 1 - rn) { memcpy(rt + rn, l, k); rn += k; }        // quello che non ci sta si perde
        return;
    }
    switch (l[0]) {
    case 'V': i = num_(&p) == 1; strlcpy(pc, p, sizeof pc); st = i ? 1 : 2; inval_all(); if (!i) drop(); break;
    case 'N': pg_n = imax(0, imin(PN_PG, num_(&p))); pg = imax(0, imin(pg_n - 1, num_(&p))); for (i = 0; i < pg_n; i++) { PG[i].s = 0; PG[i].lab[0] = 0; } if (scr == S_PN) inval_all(); break;
    case 'n': i = num_(&p); if (i < 0 || i >= PN_PG) break;
        for (k = 0; p[k] && p[k] != ' '; k++) ;
        PG[i].s = 0; for (int j = 0; j < (int)(sizeof pg_sym / sizeof *pg_sym); j++) if (!strncmp(pg_sym[j].n, p, k) && !pg_sym[j].n[k]) PG[i].s = pg_sym[j].s;
        if (p[k]) k++;
        snprintf(PG[i].lab, sizeof PG[i].lab, "%s%s%s", PG[i].s ? PG[i].s : "", PG[i].s ? "  " : "", p + k); break;
    case 'Z': wipe(); break;
    case 'Q': rk = num_(&p); for (i = 0; i < 4; i++) rr[i] = dim_(&p); rn = 0; if (rk < 0 || rk >= PN_BOX || rr[2] < 1 || rr[3] < 1) drop(); break;
    case 'X': i = num_(&p); if (i >= 0 && i < PN_BOX && BX[i].w) { if (scr == S_PN) inval(BX[i].x, BX[i].y, BX[i].w, BX[i].h); BX[i].w = 0; } break;
    case 'I': picture(p); break;
    case 'A': awake = num_(&p); break;
    case 'M': if (scr == S_PN && p[0]) say(p); break;
    case 'K': snprintf(b, sizeof b, "k %d\n", num_(&p)); out(b); break;
    }
}
static void receive(void)
{
    char *l, *e; int n;
    while (cn >= 0 && (n = my_syscall3(__NR_read, cn, in + il, sizeof in - 1 - il)) != -11 && n != -4) {        // EAGAIN, EINTR: per ora non c'e' altro
        if (n <= 0) { drop(); return; }
        rx_t = t_ms; il += n; in[il] = 0;
        for (l = in; cn >= 0 && (e = strchr(l, '\n')); l = e + 1) { *e = 0; row(l); }
        if (cn < 0) return;
        il -= l - in; memmove(in, l, il); if (il >= (int)sizeof in - 1) { drop(); return; }                     // una riga senza fine non viene dal nostro programma
    }
    if (cn >= 0 && t_ms - rx_t > 6000) drop();
}

// ---------------------------------------------------------- disegnare
static void psym(int x, int y, int s, unsigned c) { if (s >= 0 && s < f_mio.n) glyph(&f_mio, f_mio.g + s, x, y + 24, c); }
static void graph(int x, int y, int w, int h, const char *d, unsigned c, int pieno)
{
    static unsigned char v[256]; int n = 0, i, k, y0 = 0;
    for (; d[0] && d[1] && n < 256; d += 2) { for (k = i = 0; i < 2; i++) k = k * 16 + (d[i] >= 'a' ? d[i] - 'a' + 10 : d[i] - '0'); v[n++] = imax(0, imin(100, k)); }
    if (n < 2 || w < 2) return;
    for (i = 0; i < w; i++) {
        int a = i * (n - 1) * 256 / (w - 1), b = a >> 8, lo, hi, j; a &= 255;
        k = b < n - 1 ? v[b] * (256 - a) + v[b+1] * a : v[n-1] * 256; k = h * 256 - k * h / 100;        // l'altezza, in 256esimi di pixel
        if (pieno) fill_a(x + i, y + (k >> 8) + 1, 1, h - (k >> 8) - 1, c, 46);
        if (!i) y0 = k;
        lo = imin(k, y0) - 200; hi = imax(k, y0) + 200;                         // il tratto, sfumato sopra e sotto
        for (j = lo >> 8; j <= hi >> 8; j++) { int q = imin(256, imin((j + 1) * 256 - lo, hi - j * 256)); if (j >= 0 && j < h && q > 0) fill_a(x + i, y + j, 1, 1, c, q); }
        y0 = k;
    }
}
static void wrap(const struct font *f, int x, int y, int w, int n, const char *s, unsigned c)      // a capo fra le parole; dentro, se una non ci sta (percorsi, comandi)
{
    while (*s && n-- > 0) {
        const char *p = s, *sp = 0, *q; char l[200]; int a = 0, k;
        while (*p && *p != 31 && p - s < 190) { q = p; a += find(f, utf8(&q))->adv; if (a > w && p > s) break; if (*p == ' ') sp = p; p = q; }
        if (*p && *p != 31 && sp) p = sp;
        k = p - s; memcpy(l, s, k); l[k] = 0;
        if (!n && *p) { strlcpy(l, s, sizeof l); for (k = 0; l[k]; k++) if (l[k] == 31) l[k] = ' '; text(f, x, y, clip(f, l, w), c); return; }        // l'ultima riga finisce coi puntini
        text(f, x, y, l, c); y += f->h + 2; s = *p == ' ' || *p == 31 ? p + 1 : p;
    }
}
static void draw_hot(int id, const struct hot *h)
{
    int on = down_on(id), x = h->x, y = h->y, w = h->w, k, a = 256, r = imin(h->h / 2, 28); unsigned bg, fg; const struct font *f = &f_lab;
    if (h->op == 'L') { lever(x + 10, y + 8, h->v, 0); return; }
    if (h->op == 'H') { veil(id, x, y, w, h->h, h->st); return; }
    if (h->op == 'T') {
        bg = C(SECONDARY_BOX); rrect(x, y, w, h->h, 16, on ? held(bg, C(ON_SECONDARY_BOX)) : bg, 256); k = y + h->h / 2 - 48;
        rrect(x + w / 2 - 28, k, 56, 56, 28, C(PRIMARY_BOX), 256); psym(x + w / 2 - 12, k + 16, h->s, C(ON_PRIMARY_BOX));
        if (width(f, h->lab) > w - 8) f = &f_small;
        textc(f, x, k + 68, w, 26, clip(f, h->lab, w - 8), C(ON_SECONDARY_BOX)); return;
    }
    switch (h->st) {
    case 1: bg = C(PRIMARY); fg = C(ON_PRIMARY); break;
    case 2: bg = C(ERROR); fg = C(ON_ERROR); break;
    case 3: edge(x, y, w, h->h, r, 1, C(OUTLINE));
    case 4: bg = fg = C(ACCENT); a = on ? 30 : 0; break;
    case 5: bg = C(ON_SURFACE); a = 20; fg = mix(C(CARD), C(ON_SURFACE), 97); break;
    case 6: bg = C(PRIMARY_BOX); fg = C(ON_PRIMARY_BOX); break;
    default: bg = C(SECONDARY_BOX); fg = C(ON_SECONDARY_BOX);
    }
    rrect(x, y, w, h->h, r, on && a == 256 ? held(bg, fg) : bg, a);
    k = (h->s >= 0 ? 24 : 0) + (h->s >= 0 && h->lab[0] ? 8 : 0); if (k + width(f, h->lab) > w - 16) f = &f_small;
    {   const char *t = clip(f, h->lab, w - 16 - k); x += (w - k - width(f, t)) / 2; psym(x, y + (h->h - 24) / 2, h->s, fg); text(f, x + k, y + (h->h - f->h) / 2, t, fg); }
}
static void draw_box(int k)
{
    const char *p, *q; int j = 0, ty = 0, tx = 0, x, y, w, h, n; unsigned c, d; const struct font *f = &f_txt, *g; struct hot o;
    if (BX[k].x >= cx1 || BX[k].y >= cy1 || BX[k].x + BX[k].w <= cx0 || BX[k].y + BX[k].h <= cy0) return;
    EACH(p, k) {
        q = p + 2; if (!p[1]) continue;
        if ((n = hot(p, &o))) {
            if (n == 1) { if (j < PN_IDS) draw_hot(B_PNX + k * PN_IDS + j, &o); j++; }
            else slider(o.x, o.y, o.w, (sl.on || t_ms < sl.t) && !strcmp(sl.id, o.id) ? sl.v : imax(0, imin(1000, o.v)));
            continue;
        }
        switch (p[0]) {
        case 'r': c = col_(&q); n = num_(&q); x = dim_(&q); y = dim_(&q); w = dim_(&q); h = dim_(&q); rrect(x, y, w, h, n, c, 256); break;
        case 'l': x = dim_(&q); y = dim_(&q); line(x, y, dim_(&q)); break;
        case 't': f = fon_(&q); n = num_(&q); c = col_(&q); x = dim_(&q); ty = dim_(&q); w = dim_(&q); if (w) q = clip(f, q, w);
            if (n == 1) { tx = x; textr(f, x, ty, q, c); } else tx = text(f, n == 2 ? x + (w - width(f, q)) / 2 : x, ty, q, c);
            break;
        case '+': g = fon_(&q); c = col_(&q); tx += dim_(&q); tx = text(g, tx, ty + f->asc - g->asc, q, c); break;
        case 'p': g = fon_(&q); c = col_(&q); x = dim_(&q); y = dim_(&q); w = dim_(&q); n = num_(&q); wrap(g, x, y, w, n, q, c); break;
        case 's': c = col_(&q); x = dim_(&q); y = dim_(&q); psym(x, y, num_(&q), c); break;
        case 'b': c = col_(&q); d = col_(&q); x = dim_(&q); y = dim_(&q); rrect(x, y, 40, 40, 20, c, 256); psym(x + 8, y + 8, num_(&q), d); break;
        case 'g': c = col_(&q); x = dim_(&q); y = dim_(&q); w = dim_(&q); gauge(x, y, w, num_(&q), c); break;
        case 'G': c = col_(&q); n = num_(&q); x = dim_(&q); y = dim_(&q); w = dim_(&q); h = dim_(&q); graph(x, y, w, h, q, c, n); break;
        case 'i': x = dim_(&q); y = dim_(&q); w = dim_(&q); h = dim_(&q); n = num_(&q); if (!im_w) break;
            for (int i, b = imax(0, cy0 - y); b < imin(h, cy1 - y); b++) for (i = imax(0, cx0 - x); i < imin(w, cx1 - x); i++) bb[(y + b) * W + x + i] = im[b * im_h / h * im_w + i * im_w / w];
            frame(x, y, w, h, n, C(CARD)); break;
        }
    }
}
static void waiting(void)                       // il PC non c'e': che cosa fare
{
    int w = imin(W - 48, 720), x = (W - w) / 2, y = PORT ? 220 : 130; const char *t;
    if (st == 2) { empty(y, SY_warning, "Il programma sul PC è di un'altra versione", "Aggiorna quello sul PC, o quest'app da AppStorEight."); return; }
    if (!usb_up) { empty(y, SY_cable, "Collega l'iPad al PC", "Il Pannello funziona solo col cavo USB."); return; }
    empty(y, SY_desktop_windows, "Il PC non risponde ancora", "Appena si collega, le pagine compaiono da sole.");
    t = "Se non l'hai già fatto, avvia sul PC il programma del Pannello: è nel repository di AppStorEight. Da quella cartella:"; y += 190; w = para_h(&f_txt, imin(W - 48, 720) - 48, t);
    card(x, y, imin(W - 48, 720), w + 92); y = para(&f_txt, x + 24, y + 20, imin(W - 48, 720) - 48, t, C(ON_SURFACE_VAR)); rrect(x + 24, y + 8, imin(W - 48, 720) - 48, 44, 8, C(BOX_HIGHEST), 256);
    text(&f_m10, x + 40, y + 8 + (44 - f_m10.h) / 2, "python3 pannello/pannello.py", C(ON_SURFACE));
}
static void draw_all(void) { int k; if (st != 1) { waiting(); return; } for (k = 0; k < PN_BOX; k++) if (BX[k].w) draw_box(k); }

// ---------------------------------------------------------- toccare
static void lay(void)
{
    int i, k, j, w; const char *p; struct hot o;
    if (st != 1) return;
    for (i = 0, w = pg_n > 4 ? 724 / pg_n : 176; i < pg_n; i++) nav(B_PNPG + i, 292 + i * w, w - 8, i == pg ? ST_NORM : ST_TXT, pg_n > 5 && PG[i].s ? PG[i].s : PG[i].lab);
    for (k = 0; k < PN_BOX; k++) if (BX[k].w) { j = 0; EACH(p, k) if (hot(p, &o) == 1 && j < PN_IDS) { add(B_PNX + k * PN_IDS + j, o.x, o.y, o.w, o.h, o.op == 'B' && o.st == 5 ? ST_OFF : ST_ROW, ""); j++; } }
}
static int act(int id)
{
    const char *p; struct hot o; char b[40]; int k = (id - B_PNX) / PN_IDS, j = (id - B_PNX) % PN_IDS;
    if (id == B_PN) { go(S_PN); return 1; }
    if (id >= B_PNPG && id < B_PNPG + PN_PG) { page(id - B_PNPG); return 1; }
    if (scr != S_PN || id < B_PNX || k >= PN_BOX) return 0;
    if (BX[k].w) EACH(p, k) if (hot(p, &o) == 1 && !j--) { snprintf(b, sizeof b, "t %s\n", o.id); out(b); break; }
    return 1;
}
static void slide(int x, int fine)              // si manda al massimo venti volte al secondo, e sempre dove ci si ferma
{
    static long at; char b[48]; int v = imax(0, imin(1000, (x - sl.x - 6) * 1000 / imax(1, sl.w - 12)));
    sl.t = t_ms + 900; if (v != sl.v) { sl.v = v; for (int k = 0; k < PN_BOX; k++) if (BX[k].w) inval(BX[k].x, BX[k].y, BX[k].w, BX[k].h); }
    if (!fine && t_ms - at < 50) return;
    at = t_ms; snprintf(b, sizeof b, "s %s %d\n", sl.id, sl.v); out(b);
}
static int touch(int ev, int x, int y)
{
    const char *p; struct hot o; int k;
    if (ev == T_DOWN) {
        for (k = 0; k < PN_BOX; k++) if (BX[k].w) EACH(p, k) if (hot(p, &o) == 2 && x >= o.x - 12 && x < o.x + o.w + 12 && y >= o.y - 6 && y < o.y + 50) {
            strlcpy(sl.id, o.id, sizeof sl.id); sl.on = 1; sl.x = o.x; sl.w = o.w; sl.v = -1; slide(x, 0); return 1; }
        return 0;
    }
    if (ev == T_MOVE && sl.on) { slide(x, 0); return 1; }
    if ((ev == T_UP || ev == T_CANCEL) && sl.on) { sl.on = 0; slide(x, 1); return 1; }
    if (ev == T_SWIPE && iabs(x) > 100 && iabs(x) > 2 * iabs(y)) { page(pg + (x < 0 ? 1 : -1)); return 1; }
    return 0;
}
static void enter(int from) { (void)from; if (ln < 0) listen_(); }
static void leave(int to) { if (to != S_PN) shut(); }
static void asl(int on) { if (on == 1) shut(); else if (!on && scr == S_PN && ln < 0) listen_(); }
static void tick_(void) { if (ln >= 0) answer(); if (cn >= 0) receive(); if (sl.t && !sl.on && t_ms >= sl.t) { sl.t = 0; for (int k = 0; k < PN_BOX; k++) if (BX[k].w && scr == S_PN) inval(BX[k].x, BX[k].y, BX[k].w, BX[k].h); } }
static void sec(void)
{
    static int up;
    if (scr != S_PN || asleep) return;
    if (up != usb_up) { up = usb_up; if (st != 1) inval_all(); }
    if (cn < 0 && t_ms - ln_t > 10000) listen_();   // la rete del cavo puo' essere nata, o rinata, dopo
}
static void turned(void) { if (cn >= 0) { wipe(); hello(); } }
static int busy(void) { return awake && st == 1 && scr == S_PN; }
static const char *tit(char *b, int n) { if (st != 1 || !pc[0]) return "Pannello"; snprintf(b, n, "Pannello  •  %s", pc); return b; }
static const struct ap_word words[] = {{B_PN, "Pannello", "pc computer comandi scrivania claude volume del processore", 0}, {0}};
APP = {APP_HEAD("pannello", "Pannello"), .home = B_PN, .ord = 240, .scr = {S_PN}, .words = words, .ev = {&ln, &cn}, .sym = &ic_space_dashboard, .hue = 16, .stop = shut, .leave = leave, .enter = enter, .layout = lay,
    .draw = draw_all, .title = tit, .action = act, .touch = touch, .turned = turned, .tick = tick_, .second = sec, .busy = busy, .sleep = asl};
