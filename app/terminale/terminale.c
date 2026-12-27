// terminale.c - app Terminale: una shell di Linux. L'emulatore (sequenze VT/ANSI, storico) e' in term.h; qui il disegno, i tasti e la scelta del testo.
#include "ipadui.h"
#include "icona.h"
#include "term.h"
static struct scroll sc_term = {.dir = 1}; static long dead_t;
static const struct font *tf[3] = {&f_m8, &f_m10, &f_m13}; static const int tcw[3] = {8, 10, 13}, tch[3] = {16, 20, 26};
static int ts_on, ts_a, ts_b;                   // il testo scelto
static void term_size(void)
{
    int h = (kbd_on ? KBY : NAVY) - TOPH - 8, rows = h / tch[tsz], cols = (W - 16) / tcw[tsz];
    sc_term.x = 0; sc_term.y = TOPH; sc_term.w = W; sc_term.h = h + 8;
    if (rows != t_rows || cols != t_cols) { t_resize(cols, rows); sc_term.pos = 0; }
    sc_term.max = t_hist() * tch[tsz];
}
static int ts_ga, ts_gb, ts_x, ts_y0, ts_y1;
#define TS_CH(l) ((int)(t_cell[(l) / T_MC % T_NL][(l) % T_MC] & 0xffff))
static int ts_at(int x, int y) { return (t_base + imax(0, imin((y - TOPH - 4) / tch[tsz], t_rows - 1)) - sc_term.pos / tch[tsz]) * T_MC + imax(0, imin((x - 8) / tcw[tsz], t_cols - 1)); }
static void ts_inval(void) { inval(0, TOPH, W, sc_term.h); }
static void ts_hold(int x, int y)
{
    int p = ts_at(x, y), r = p / T_MC * T_MC;
    for (ts_ga = p; ts_ga > r && TS_CH(ts_ga - 1) > ' '; ts_ga--) ;
    for (ts_gb = p; ts_gb < r + t_cols && TS_CH(ts_gb) > ' '; ts_gb++) ;
    ts_a = ts_ga; ts_b = ts_gb; ts_on = 1; ts_inval();
}
static void ts_drag(int x, int y)
{
    int p = ts_at(x, y), a = imin(p, ts_ga), b = imax(p + 1, ts_gb);
    if (ts_ga == ts_gb && iabs(x - d_x) < 14 && iabs(y - d_y) < 14) return;
    if (a != ts_a || b != ts_b) { ts_a = a; ts_b = b; ts_inval(); }
}
static void ts_end(void) { ts_on = 2; ts_x = (d_x + tx) / 2; ts_y0 = imin(d_y, ty) - 16; ts_y1 = imax(d_y, ty) + 16; ts_inval(); }
static int ts_text(char *o, int n)
{
    int l, e, k = 0;
    for (l = ts_a; l < ts_b; l = (l / T_MC + 1) * T_MC) {
        e = imin(ts_b, l / T_MC * T_MC + t_cols); if (e < ts_b) while (e > l && TS_CH(e - 1) <= ' ') e--;
        if (k + (e - l) * 3 + 2 > n) break;
        for (; l < e; l++) k += u8put(o + k, imax(' ', TS_CH(l)));
        if (e < ts_b && e % T_MC != t_cols) o[k++] = '\n';                     // una riga piena continua sotto
        l = e ? e - 1 : e;
    }
    o[k] = 0; return k;
}

static void draw_term(void)
{
    // i sedici colori dei programmi; il fondo, la scelta e il cursore sono del sistema
    static const unsigned pal[16] = {0x10141e,0xe05a50,0x5cc878,0xe0b050,0x5090f0,0xc070d8,0x50c0d0,0xd0d6e0,
                                     0x5a6478,0xff7a70,0x80e898,0xffd070,0x78b0ff,0xe090f8,0x78e0f0,0xffffff};
    int cw = tcw[tsz], ch = tch[tsz], off = sc_term.pos / ch, r, i, y;
    const struct font *f = tf[tsz];
    fill(0, TOPH, W, sc_term.h, C(SURFACE));
    for (r = 0; r < t_rows; r++) {
        unsigned *l = t_cell[(t_base + r - off) % T_NL];
        y = TOPH + 4 + r * ch;
        if (y >= cy1 || y + ch <= cy0) continue;
        for (i = 0; i < t_cols; i++) {
            unsigned c = l[i], cp = c & 0xffff; int x = 8 + i * cw, fg = c >> 20 & 15, bg = c >> 16 & 15;
            if (ts_on && (t_base + r - off) * T_MC + i >= ts_a && (t_base + r - off) * T_MC + i < ts_b) { fill(x, y, cw, ch, C(PRIMARY_BOX)); fg = 16; }
            else if (t_show && !off && r == t_y && i == imin(t_x, t_cols - 1)) { fill(x, y, cw, ch, C(PRIMARY)); fg = 17; }
            else if (bg) fill(x, y, cw, ch, pal[bg]);
            if (cp > 32) glyph(f, find(f, cp), x, y + (ch - f->h) / 2 + f->asc, fg == 16 ? C(ON_PRIMARY_BOX) : fg == 17 ? C(ON_PRIMARY) : pal[fg]);
        }
    }
    if (sc_term.pos && sc_term.max) {           // indicatore di posizione
        int hh = imax(30, sc_term.h * sc_term.h / (sc_term.max + sc_term.h));
        rrect(W - 7, TOPH + (sc_term.h - hh) * (sc_term.max - sc_term.pos) / sc_term.max, 4, hh, 2, C(OUTLINE), 256);
    }
}
static void tm_layout(void)
{
    nav(B_BOTTOM, 508, 130, sc_term.pos ? ST_NORM : ST_DIS, SY_arrow_downward " In fondo");
    nav(B_CLEAR, 646, 110, ST_TXT, SY_delete_sweep " Pulisci");
    nav(B_FONT, 764, 100, ST_TXT, SY_text_fields " Testo");
    nav(B_KBD, 872, 144, kbd_on ? ST_NORM : ST_TXT, SY_keyboard " Tastiera");
}
static void tm_key(const struct keydef *k, int sp, int c)
{
    char s[4] = {27, t_appkeys ? 'O' : '[', 0, 0};
    if (special(k)) switch (k->a) {
        case K_CTRL: ctrl = !ctrl; inval(0, NAVY - KBH, W, KBH); return;
        case K_HIDE: kbd_on = 0; inval_all(); return;
        case K_INT: t_send("\003", 1); break;
        case K_DEL: t_send("\033[3~", 4); break;
        default: s[2] = "ABDC"[k->a - K_UP]; t_send(s, 3);
    } else {
        char ch = c;
        if (ctrl) { if (ch == ' ') ch = 0; else if (ch >= '@' && ch < 127) ch &= 31; else if (ch == '/') ch = 31; }
        t_send(&ch, 1);
        if (shift == 1 || ctrl) { if (shift == 1) shift = 0; ctrl = 0; inval(0, NAVY - KBH, W, KBH); }
    }
    if (sc_term.pos) scroll_to(&sc_term, 0);    // si torna alla riga di comando
}
static int tm_action(int id)
{
    switch (id) {
    case B_TERM: go(S_TERM); break;
    case B_KBD: kbd_on = !kbd_on; save_conf(); inval_all(); break;
    case B_FONT: tsz = (tsz + 1) % 3; save_conf(); inval_all(); break;
    case B_CLEAR: t_clear_all(); sc_term.pos = 0; t_send("\014", 1); inval_all(); break;
    case B_BOTTOM: sc_term.v = 0; scroll_to(&sc_term, 0); inval_btn(B_BOTTOM); break;
    default: return 0;
    }
    return 1;
}
static int tm_back(void) { if (!kbd_on) return 0; kbd_on = 0; inval_all(); return 1; }
static int tm_kb(void) { return kbd_on; }
static struct scroll *tm_scroller(void) { return &sc_term; }
static int tm_pick(int ev, int x, int y)
{
    if (ev == T_HOLD) { if (d_sc != &sc_term) return 0; ts_hold(x, y); return 1; }
    if (ev == T_MOVE) ts_drag(x, y); else if (ev == T_UP) ts_end(); else if (ts_on) { ts_on = 0; ts_inval(); }
    return 0;
}
static int tm_menu(int *x, int *ya, int *yb) { *x = ts_x; *ya = ts_y0; *yb = ts_y1; return (ts_b > ts_a ? CM(COPY) : 0) | (cb_n ? CM(PASTE) : 0); }
static void tm_paste(void)
{
    int i, n;
    for (i = n = 0; i < cb_n && n < 4000; i++) n += u8put(io + n, cb[i] == '\n' ? '\r' : cb[i]);
    while (n && io[n-1] == '\r') n--;
    t_send(io, n); if (sc_term.pos) scroll_to(&sc_term, 0);
}
static void tm_start(void) { term_size(); t_clear_all(); t_spawn(); }
static void tm_stop(void) { if (t_pid > 0) kill(t_pid, SIGHUP); if (t_fd >= 0) close(t_fd); t_fd = t_pid = -1; }
static void tm_sleep(int on) { if (on == 2) { if (t_fd >= 0) t_pump(); } else sc_term.v = 0; }        // quello che gira nella shell continua anche a schermo spento
static void tm_turned(void) { sc_term.v = 0; }
static void tm_tick(void)
{
    int i;
    // terminale
    if (t_fd >= 0) {
        t_new = 0; i = t_pump();
        if (sc_term.pos && t_new) sc_term.pos = imin(sc_term.pos + t_new * tch[tsz], t_hist() * tch[tsz]);   // la vista resta ferma
        if (i < 0) { dead_t = t_ms; static const unsigned char m[] = "\r\n[sessione chiusa, ne apro un'altra]\r\n"; t_feed(m, sizeof m - 1); }
    } else if (t_ms - dead_t > 1500) { t_reset(); if (t_spawn()) dead_t = t_ms; }
    i = sc_term.pos; term_size(); if (i && !sc_term.pos && scr == S_TERM) inval_all();
    if (t_d1 >= t_d0) {
        if (scr == S_TERM && !dlg_on) {
            if (sc_term.pos) inval(0, TOPH, W, sc_term.h);
            else inval(0, TOPH + 4 + imax(t_d0, 0) * tch[tsz], W, (imin(t_d1, t_rows - 1) - imax(t_d0, 0) + 1) * tch[tsz]);
        }
        t_d0 = 1 << 20; t_d1 = -1;
    }
    {   static int ob; int nb_ = sc_term.pos > 0; if (nb_ != ob) { ob = nb_; if (scr == S_TERM) nav_inval(508, 130); } }
}
static const struct ap_word tm_words[] = {{B_TERM, "Terminale", "shell linux comandi"}, {0}};
APP = {APP_HEAD("terminale", "Terminale"), .flags = APP_DARK | APP_USKB, .home = B_TERM, .ord = 230, .scr = {S_TERM}, .words = tm_words, .ev = {&t_fd}, .sym = &ic_terminal, .hue = 6, .start = tm_start, .stop = tm_stop, .layout = tm_layout,
    .draw = draw_term, .action = tm_action, .back = tm_back, .kb = tm_kb, .key = tm_key, .scroller = tm_scroller, .pick = tm_pick, .menu = tm_menu, .copy = ts_text, .paste = tm_paste, .turned = tm_turned, .tick = tm_tick, .sleep = tm_sleep};
