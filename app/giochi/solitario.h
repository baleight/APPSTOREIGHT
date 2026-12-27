// solitario.h - Solitario (Klondike, una carta alla volta) e 2048, per l'app Giochi.
// Solitario: un tocco manda la carta al posto giusto, oppure la si trascina. Le carte valgono seme * 13 + valore (0 asso .. 12 re).

// ------------------------------------------------------------ Solitario
#define SO_UNDO 300
struct solit { signed char t[7][20], n[7], dn[7], st[24], wa[24], f[4], sn, wn; short moves; };     // t: colonne (le prime dn coperte); st mazzo, wa scarti, f quante carte per seme sono a posto
static struct { struct solit s, u[SO_UNDO]; int un, won, autop; long t; } so;
static int so_on, so_src, so_k, so_ox, so_oy, so_x, so_y;       // trascinamento: da dove (come in so_hit), quante carte, dove il dito tiene la prima
enum { SO_STOCK = 140, SO_WASTE, SO_FOUND };
static void so_new(void)
{
    int d[52], i, c, r; memset(&so.s, 0, sizeof so.s);
    for (i = 0; i < 52; i++) d[i] = i;
    sd_shuffle(d, 52);
    for (i = c = 0; c < 7; c++) { for (r = 0; r <= c; r++) so.s.t[c][r] = d[i++]; so.s.n[c] = c + 1; so.s.dn[c] = c; }
    while (i < 52) so.s.st[(int)so.s.sn++] = d[i++];
    so.un = so.won = so.autop = so_on = 0;
}
static void so_save(void) { if (so.un == SO_UNDO) { memmove(so.u, so.u + 1, (SO_UNDO - 1) * sizeof so.u[0]); so.un--; } so.u[so.un++] = so.s; so.s.moves++; }
static void so_undo(void) { if (so.un) { int m = so.s.moves; so.s = so.u[--so.un]; so.s.moves = m; so.won = so.autop = 0; } }
static int so_red(int c) { return c < 26; }                     // 0 cuori, 1 quadri, 2 fiori, 3 picche
static int so_fits(int c, int col)                              // la carta c puo' andare in fondo alla colonna?
{
    int n = so.s.n[col], u;
    if (!n) return c % 13 == 12;
    u = so.s.t[col][n-1]; return so.s.dn[col] < n && so_red(u) != so_red(c) && u % 13 == c % 13 + 1;
}
static int so_card(int src)                                     // la carta toccata, o -1
{
    if (src < SO_STOCK) return src % 20 < so.s.n[src / 20] && src % 20 >= so.s.dn[src / 20] ? so.s.t[src / 20][src % 20] : -1;
    if (src == SO_WASTE) return so.s.wn ? so.s.wa[so.s.wn-1] : -1;
    if (src >= SO_FOUND && src < SO_FOUND + 4) return so.s.f[src - SO_FOUND] ? (src - SO_FOUND) * 13 + so.s.f[src - SO_FOUND] - 1 : -1;
    return -1;
}
static int so_count(int src) { return src < SO_STOCK ? so.s.n[src / 20] - src % 20 : 1; }
static int so_can(int src, int dst)                             // dst: 0-6 colonna, 7 le basi
{
    int c = so_card(src);
    if (c < 0) return 0;
    if (dst == 7) return src < SO_FOUND && so_count(src) == 1 && so.s.f[c / 13] == c % 13;
    return !(src < SO_STOCK && src / 20 == dst) && so_fits(c, dst);
}
static void so_check(void)
{
    int i, up = !so.s.sn && !so.s.wn;
#ifdef UI_TEST
    { char seen[52] = {0}; int c, tot = 0;                      // le 52 carte devono esserci sempre tutte, una volta sola
      for (c = 0; c < 7; c++) for (i = 0; i < so.s.n[c]; i++) tot += !seen[(int)so.s.t[c][i]]++;
      for (i = 0; i < so.s.sn; i++) tot += !seen[(int)so.s.st[i]]++;
      for (i = 0; i < so.s.wn; i++) tot += !seen[(int)so.s.wa[i]]++;
      for (c = 0; c < 4; c++) for (i = 0; i < so.s.f[c]; i++) tot += !seen[c * 13 + i]++;
      for (c = i = 0; c < 52; c++) i += seen[c];
      if (tot != 52 || i != 52) abort(); }
#endif
    for (i = 0; i < 7; i++) if (so.s.dn[i]) up = 0;
    so.won = so.s.f[0] + so.s.f[1] + so.s.f[2] + so.s.f[3] == 52; so.autop = up && !so.won; so.t = t_ms;    // tutto scoperto: finisce da solo
    if (so.won) say("Solitario risolto!");
}
static void so_move(int src, int dst)
{
    int c = so_card(src), k = so_count(src), i, col = src / 20;
    so_save();
    if (dst == 7) so.s.f[c / 13]++;
    else for (i = 0; i < k; i++) so.s.t[dst][(int)so.s.n[dst]++] = src < SO_STOCK ? so.s.t[col][src % 20 + i] : c;
    if (src < SO_STOCK) { so.s.n[col] -= k; if (so.s.n[col] && so.s.dn[col] == so.s.n[col]) so.s.dn[col]--; }
    else if (src == SO_WASTE) so.s.wn--; else so.s.f[src - SO_FOUND]--;
    so_check();
}
static void so_tap(int src)
{
    int i, best = -1;
    if (so.won || so.autop) return;
    if (src == SO_STOCK) {
        if (!so.s.sn && !so.s.wn) return;
        so_save();
        if (so.s.sn) so.s.wa[(int)so.s.wn++] = so.s.st[--so.s.sn]; else while (so.s.wn) so.s.st[(int)so.s.sn++] = so.s.wa[--so.s.wn];
        so_check(); return;
    }
    if (so_card(src) < 0) return;
    if (so_can(src, 7)) { so_move(src, 7); return; }
    for (i = 0; i < 7; i++) if (so_can(src, i)) {
        if (!so.s.n[i] && src < SO_STOCK && src % 20 == 0) continue;        // un re gia' in cima non si sposta su un altro posto vuoto
        if (best < 0 || (so.s.n[i] && !so.s.n[best])) best = i; }
    if (best >= 0 && src < SO_FOUND) so_move(src, best); else say(src < SO_FOUND ? "Qui non c'è posto per questa carta" : "Trascinala su una colonna");
}
// ---- disposizione
static int so_w, so_h, so_x0, so_gap, so_top;
static void so_geom(void)
{
    if (PORT) { so_w = 98; so_h = 138; so_gap = 9; } else { so_w = 108; so_h = 148; so_gap = 28; }
    so_x0 = (W - 7 * so_w - 6 * so_gap) / 2; so_top = TOPH + 12;
}
static int so_cx(int col) { return so_x0 + col * (so_w + so_gap); }
static int so_ty(int col, int i)                                // l'altezza della carta i nella colonna: le scoperte si stringono se sono tante
{
    int dn = so.s.dn[col], y = so_top + so_h + 20, up = so.s.n[col] - dn, o = PORT ? 40 : 34;
    if (up > 1) o = imin(o, (NAVY - 8 - y - so_h - dn * 13) / (up - 1));
    return y + imin(i, dn) * 13 + imax(0, i - dn) * o;
}
static void so_layout(void)
{
    int c, i;
    so_geom();
    add(B_ROW + SO_STOCK, so_cx(0), so_top, so_w, so_h, ST_ROW, 0); add(B_ROW + SO_WASTE, so_cx(1), so_top, so_w, so_h, ST_ROW, 0);
    for (i = 0; i < 4; i++) add(B_ROW + SO_FOUND + i, so_cx(3 + i), so_top, so_w, so_h, ST_ROW, 0);
    for (c = 0; c < 7; c++) for (i = so.s.dn[c]; i < so.s.n[c]; i++) { int y = so_ty(c, i), y1 = i + 1 < so.s.n[c] ? so_ty(c, i + 1) : y + so_h; add(B_ROW + c * 20 + i, so_cx(c), y, so_w, y1 - y, ST_ROW, 0); }
}
static int so_poly(const short *v, int n, int x, int y)          // il punto e' dentro il poligono?
{ int i, j, in = 0; for (i = 0, j = n - 1; i < n; j = i++) if ((v[2*i+1] > y) != (v[2*j+1] > y) && x < (y - v[2*i+1]) * (v[2*j] - v[2*i]) / (v[2*j+1] - v[2*i+1]) + v[2*i]) in = !in; return in; }
static int so_dot(int x, int y, int r) { return x * x + y * y <= r * r; }
static int so_in(int s, int x, int y)           // cuori, quadri, fiori, picche, in un quadrato di mille per mille: cerchi, e le tangenti fino alla punta
{
    static const short dia[] = {500,40, 900,500, 500,960, 100,500}, cuo[] = {112,476, 290,330, 710,330, 888,476, 500,950}, pic[] = {127,452, 500,40, 873,452, 710,600, 290,600}, gam[] = {500,480, 640,960, 360,960};
    if (s == 1) return so_poly(dia, 4, x, y);
    if (!s) return so_dot(x - 290, y - 330, 230) || so_dot(x - 710, y - 330, 230) || so_poly(cuo, 5, x, y);
    if (so_poly(gam, 3, x, y)) return 1;
    if (s == 3) return so_dot(x - 290, y - 600, 220) || so_dot(x - 710, y - 600, 220) || so_poly(pic, 5, x, y);
    return so_dot(x - 500, y - 270, 230) || so_dot(x - 260, y - 590, 230) || so_dot(x - 740, y - 590, 230) || (iabs(x - 500) < 140 && iabs(y - 490) < 130);
}
static void so_suit(int x, int y, int k, int s, unsigned c)     // le quattro figure si preparano la prima volta, sedici punti per pixel
{
    static unsigned char m[4][ICON * ICON]; int i, j, t, u, n;
    if (!m[1][ICON * ICON / 2 + ICON / 2]) for (t = 0; t < 4; t++) for (j = 0; j < ICON; j++) for (i = 0; i < ICON; i++) { for (n = u = 0; u < 16; u++) n += so_in(t, (8 * i + u % 4 * 2 + 1) * 125 / ICON, (8 * j + u / 4 * 2 + 1) * 125 / ICON); m[t][j * ICON + i] = n * 255 / 16; }
    mask_at(m[s], ICON, x, y, k, c);
}
static void so_face(int x, int y, int c, int w, int h)          // c < 0: il dorso
{
    static const char *const v[13] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"}; unsigned col = so_red(c) ? C(ERROR) : C(ON_SURFACE); int i, k = w * 48 / 100;
    if (x >= cx1 || y >= cy1 || x + w <= cx0 || y + h <= cy0) return;
    rrect(x, y, w, h, 12, C(OUTLINE), 256);
    if (c < 0) { rrect(x + 1, y + 1, w - 2, h - 2, 11, C(PRIMARY_BOX), 256); rrect(x + 8, y + 8, w - 16, h - 16, 6, C(PRIMARY), 256); for (i = 0; i < 3; i++) so_suit(x + w / 2 - 9, y + h / 2 - 32 + i * 23, 18, 1, C(PRIMARY_BOX)); return; }
    rrect(x + 1, y + 1, w - 2, h - 2, 11, C(CARD), 256);
    text(&f_lab, x + 9, y + 6, v[c % 13], col); so_suit(x + 13 + width(&f_lab, v[c % 13]), y + 9, 16, c / 13, col);
    if (c % 13 > 9) textc(&f_big, x, y + h / 2 - 34, w, 40, v[c % 13], col);
    so_suit(x + (w - k) / 2, y + h - k - (c % 13 > 9 ? 12 : 24), c % 13 > 9 ? k * 9 / 10 : k, c / 13, col);
}
static void so_hole(int x, int y, int s) { rrect(x, y, so_w, so_h, 12, C(BOX), 256); edge(x, y, so_w, so_h, 12, 2, C(OUTLINE_VAR)); if (s >= 0) so_suit(x + so_w / 2 - 18, y + so_h / 2 - 18, 36, s, C(OUTLINE_VAR)); }
static void so_draw(void)
{
    int c, i, lift = so_on ? so_src : -1, n;
    so_geom();
    if (so.s.sn) so_face(so_cx(0), so_top, -1, so_w, so_h); else { so_hole(so_cx(0), so_top, -1); if (so.s.wn) sym(so_cx(0) + so_w / 2 - 12, so_top + so_h / 2 - 12, SY_refresh, C(ON_SURFACE_VAR)); }
    n = so.s.wn - (lift == SO_WASTE); if (n > 0) so_face(so_cx(1), so_top, so.s.wa[n-1], so_w, so_h); else so_hole(so_cx(1), so_top, -1);
    for (i = 0; i < 4; i++) { n = so.s.f[i] - (lift == SO_FOUND + i); if (n > 0) so_face(so_cx(3 + i), so_top, i * 13 + n - 1, so_w, so_h); else so_hole(so_cx(3 + i), so_top, i); }
    for (c = 0; c < 7; c++) {
        n = lift >= 0 && lift < SO_STOCK && lift / 20 == c ? lift % 20 : so.s.n[c];
        if (!n) so_hole(so_cx(c), so_top + so_h + 20, -1);
        for (i = 0; i < n; i++) so_face(so_cx(c), so_ty(c, i), i < so.s.dn[c] ? -1 : so.s.t[c][i], so_w, so_h);
    }
    if (so_on) for (i = 0; i < so_k; i++) so_face(so_x - so_ox, so_y - so_oy + i * 34, so_src < SO_STOCK ? so.s.t[so_src / 20][so_src % 20 + i] : so_card(so_src), so_w, so_h);
}
// ---- trascinamento
static void so_hinv(void) { inval(so_x - so_ox - 2, so_y - so_oy - 2, so_w + 4, so_h + (so_k - 1) * 34 + 4); }
static int so_grab(int src, int x, int y)
{
    if (so.won || so.autop || src == SO_STOCK || so_card(src) < 0) return 0;
    so_geom(); so_on = 1; so_src = src; so_k = so_count(src); so_x = x; so_y = y;
    so_ox = x - (src < SO_STOCK ? so_cx(src / 20) : src == SO_WASTE ? so_cx(1) : so_cx(3 + src - SO_FOUND)); so_oy = y - (src < SO_STOCK ? so_ty(src / 20, src % 20) : so_top);
    inval(0, TOPH, W, NAVY - TOPH); return 1;
}
static void so_drag(int x, int y) { so_hinv(); so_x = x; so_y = y; so_hinv(); }
static void so_drop(int cancel)                                 // la colonna piu' vicina fra quelle permesse
{
    int m = so_x - so_ox + so_w / 2, my = so_y - so_oy + so_h / 2, i, best = -1, bd = so_w, d;
    so_on = 0;
    if (!cancel) {
        for (i = 0; i < 7; i++) if (so_can(so_src, i) && (d = iabs(so_cx(i) + so_w / 2 - m)) < bd && my > so_top + so_h) { bd = d; best = i; }
        if (best < 0 && my < so_top + so_h + 60 && m > so_cx(3) - so_gap && so_can(so_src, 7)) best = 7;
        if (best >= 0) so_move(so_src, best);
    }
    inval_all();
}
static void so_tick(void)                                       // l'ultima parte va da sola
{
    int i;
    if (!so.autop || t_ms - so.t < 110) return;
    for (i = 0; i < 7; i++) if (so.s.n[i] && so_can(i * 20 + so.s.n[i] - 1, 7)) { so_move(i * 20 + so.s.n[i] - 1, 7); inval_all(); return; }
    so.autop = 0;
}

// ------------------------------------------------------------ 2048
static struct { short v[16], u[16]; int score, us, best, can, over, won, last; } tw;     // v: 0 vuota, altrimenti l'esponente; u: la mossa di prima
static void tw_add(void) { int e[16], n = 0, i; for (i = 0; i < 16; i++) if (!tw.v[i]) e[n++] = i; if (n) { tw.last = e[rnd(n)]; tw.v[tw.last] = rnd(10) ? 1 : 2; } }
static void tw_new(void) { int b = tw.best; memset(&tw, 0, sizeof tw); tw.best = b; tw_add(); tw_add(); tw.last = -1; }
static int tw_slide(short *v, int d, int *pts)                  // d: 0 sinistra, 1 destra, 2 su, 3 giu'. 1 se qualcosa si e' mosso
{
    int l, i, moved = 0;
    for (l = 0; l < 4; l++) {
        short o[4] = {0, 0, 0, 0}; int n = 0, join = 0;
        #define TW_I(k) (d == 0 ? l * 4 + (k) : d == 1 ? l * 4 + 3 - (k) : d == 2 ? (k) * 4 + l : (3 - (k)) * 4 + l)
        for (i = 0; i < 4; i++) { int x = v[TW_I(i)]; if (!x) continue; if (n && o[n-1] == x && join != n) { o[n-1]++; join = n; *pts += 1 << (x + 1); } else o[n++] = x; }
        for (i = 0; i < 4; i++) { if (v[TW_I(i)] != o[i]) moved = 1; v[TW_I(i)] = o[i]; }
    }
    return moved;
}
static void tw_move(int d)
{
    short o[16]; int i, p = 0, was = tw.won;
    if (tw.over) return;
    memcpy(o, tw.v, sizeof o);
    if (!tw_slide(tw.v, d, &p)) return;
    memcpy(tw.u, o, sizeof o); tw.us = tw.score; tw.can = 1; tw.score += p; if (tw.score > tw.best) tw.best = tw.score;
    tw_add();
    for (i = 0; i < 16; i++) if (tw.v[i] >= 11) tw.won = 1;
    if (tw.won && !was) say("Hai fatto 2048! Puoi continuare.");
    for (i = 0; i < 4; i++) { int q = 0; memcpy(o, tw.v, sizeof o); if (tw_slide(o, i, &q)) return; }
    tw.over = 1; say("Non ci sono più mosse");
}
static void tw_undo(void) { if (tw.can) { memcpy(tw.v, tw.u, sizeof tw.v); tw.score = tw.us; tw.can = tw.over = 0; tw.last = -1; } }
static void tw_draw(void)
{
    static const char th[12] = {0, 17, 16, 15, 14, 13, 11, 9, 7, 5, 3, 0}; int i, x, y; char b[12];       // ogni numero ha la sua tinta
    rrect(gx0 - 8, gy0 - 8, gcs * 4 + 16, gcs * 4 + 16, 28, C(BOX_HIGHEST), 256);
    for (i = 0; i < 16; i++) {
        int v = tw.v[i], h = th[imin(v, 11)], k = v > 11; unsigned c = v ? HUE(h, k) : C(BOX), f = HUE(h, !k);
        g_cell(i, &x, &y); rrect(x + 6, y + 6, gcs - 12, gcs - 12, 20, c, 256); if (v && i == tw.last) edge(x + 6, y + 6, gcs - 12, gcs - 12, 20, 3, f);       // l'ultimo arrivato
        if (v) { snprintf(b, sizeof b, "%d", 1 << v); textc(v < 14 ? &f_mid : &f_big, x, y, gcs, gcs, b, f); }
    }
    if (!PORT) { text(&f_txt, 24, TOPH + 30, "Punti", C(ON_SURFACE_VAR)); snprintf(b, sizeof b, "%d", tw.score); text(&f_big, 24, TOPH + 54, b, C(ON_SURFACE)); text(&f_txt, 24, TOPH + 110, "Record", C(ON_SURFACE_VAR)); snprintf(b, sizeof b, "%d", tw.best); text(&f_big, 24, TOPH + 134, b, C(ON_SURFACE));
        if (tw.over) text(&f_big, 24, TOPH + 210, "Finita", C(ERROR)); }
}
