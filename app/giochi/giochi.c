// giochi.c - app Giochi: Memoria, Quindici, Campo minato, Quattro in fila e Scacchi (contro l'iPad), Sudoku, Solitario, 2048. Le partite
// restano in RAM.
#include "ipadui.h"
#include "icona.h"
enum { G_MEM, G_15, G_MINE, G_4, G_CHESS, G_SUDOKU, G_SOL, G_2048, G_N };
static int gm, gm_on[G_N];                      // il gioco aperto (S_GAME); quali hanno gia' una partita
static const char *const gm_names[G_N] = {"Memoria", "Quindici", "Campo minato", "Quattro in fila", "Scacchi", "Sudoku", "Solitario", "2048"};
#define HUE(h, k) as_icon[h][as_dk][k]          // le tinte delle icone: 0 il fondo pastello, 1 quello che ci sta sopra
static unsigned rnd_s;
static int rnd(int n)
{
    if (!rnd_s) rnd_s = ((unsigned)now_ms() * 2654435761u ^ (unsigned)wall()) | 1;
    rnd_s ^= rnd_s << 13; rnd_s ^= rnd_s >> 17; rnd_s ^= rnd_s << 5; return rnd_s % (unsigned)n;
}

// ------------------------------------------------------------ griglia sullo schermo
static const int g_dim[G_N][2] = {{6, 4}, {4, 4}, {14, 9}, {7, 6}, {8, 8}, {9, 9}, {7, 1}, {4, 4}};      // colonne, righe
static int gx0, gy0, gcs, gcol, grow, gtr;      // gtr: righe e colonne scambiate (in verticale)
static void g_geom(void)
{
    int c = g_dim[gm][0], r = g_dim[gm][1];
    gtr = PORT && (gm == G_MEM || gm == G_MINE); gcol = gtr ? r : c; grow = gtr ? c : r;
    gcs = imin((W - 24) / gcol, (NAVY - TOPH - 16) / grow); if (gm == G_15 || gm == G_2048) gcs = imin(gcs, 150);
    gx0 = (W - gcs * gcol) / 2; gy0 = TOPH + (NAVY - TOPH - gcs * grow) / 2;
    if (gm == G_SUDOKU) {                       // la griglia da un lato (in verticale: in alto), le cifre dall'altro
        gcs = PORT ? imin((W - 24) / 9, (NAVY - TOPH - 200) / 9) : (NAVY - TOPH - 16) / 9;
        gx0 = PORT ? (W - 9 * gcs) / 2 : 24; gy0 = TOPH + (PORT ? 10 : (NAVY - TOPH - 9 * gcs) / 2);
    }
}
static void g_cell(int i, int *x, int *y)       // i = riga * colonne + colonna, nella disposizione del gioco
{
    int c = i % g_dim[gm][0], r = i / g_dim[gm][0];
    *x = gx0 + (gtr ? r : c) * gcs; *y = gy0 + (gtr ? c : r) * gcs;
}
static void g_inval(void) { g_geom(); if (gm == G_SUDOKU || gm == G_SOL || gm == G_2048) inval(0, TOPH, W, H - TOPH); else inval(gx0, gy0, gcs * gcol, gcs * grow); inval(0, 0, W, TOPH); }

// ------------------------------------------------------------ Memoria
static struct { char s[24], st[24]; int a, b, moves, found; long t; } me;      // st: 0 coperta, 1 girata, 2 trovata
static void me_new(void)
{
    int i, j, k;
    for (i = 0; i < 24; i++) { me.s[i] = i / 2; me.st[i] = 0; }
    for (i = 23; i > 0; i--) { j = rnd(i + 1); k = me.s[i]; me.s[i] = me.s[j]; me.s[j] = k; }
    me.a = me.b = -1; me.moves = me.found = 0;
}
static void me_close(void) { if (me.b >= 0) { me.st[me.a] = me.st[me.b] = 0; me.a = me.b = -1; g_inval(); } }
static void me_tap(int i)
{
    me_close();
    if (me.st[i]) return;
    me.st[i] = 1;
    if (me.a < 0) { me.a = i; return; }
    me.b = i; me.moves++; me.t = t_ms;
    if (me.s[me.a] != me.s[me.b]) return;
    me.st[me.a] = me.st[me.b] = 2; me.a = me.b = -1;
    if (++me.found == 12) say("Tutte le coppie trovate!");
}
static const struct { const struct icon *ic; char hue; } me_k[12] = {{&ic_favorite, 11}, {&ic_star, 15}, {&ic_sunny, 13}, {&ic_bolt, 5}, {&ic_pets, 9}, {&ic_sailing, 3}, {&ic_park, 19}, {&ic_cake, 8}, {&ic_rocket_launch, 6}, {&ic_umbrella, 1}, {&ic_key, 17}, {&ic_anchor, 22}};
static void me_draw(void)
{
    int i, x, y, s = gcs - 12, k = gcs / 2;
    for (i = 0; i < 24; i++) {
        int h = me_k[(int)me.s[i]].hue, st = me.st[i];
        g_cell(i, &x, &y);
        if (!st) { rrect(x + 6, y + 6, s, s, 16, down_on(B_ROW + i) ? held(C(PRIMARY_BOX), C(ON_PRIMARY_BOX)) : C(PRIMARY_BOX), 256); disk(x + gcs / 2, y + gcs / 2, 10, C(PRIMARY)); continue; }
        rrect(x + 6, y + 6, s, s, 16, st == 2 ? HUE(h, 0) : C(CARD), 256); if (st == 1) edge(x + 6, y + 6, s, s, 16, 2, C(OUTLINE_VAR));     // le coppie trovate prendono il loro colore
        mask_at(me_k[(int)me.s[i]].ic->px, ICON, x + (gcs - k) / 2, y + (gcs - k) / 2, k, HUE(h, 1));
    }
}

// ------------------------------------------------------------ Quindici
static struct { char q[16]; int moves, won; } pz;               // 0 = il posto vuoto
static int pz_solved(void) { int i; for (i = 0; i < 15; i++) if (pz.q[i] != i + 1) return 0; return 1; }
static void pz_new(void)                        // mosse a caso partendo dall'ordine: si puo' sempre risolvere
{
    int i, b = 15, k, n, last = -1, v[4], m;
    for (i = 0; i < 16; i++) pz.q[i] = (i + 1) % 16;
    do for (k = 0; k < 400; k++) {
        m = 0; if (b % 4) v[m++] = b - 1; if (b % 4 < 3) v[m++] = b + 1; if (b >= 4) v[m++] = b - 4; if (b < 12) v[m++] = b + 4;
        if ((n = v[rnd(m)]) == last) continue;
        last = b; pz.q[b] = pz.q[n]; pz.q[n] = 0; b = n;
    } while (pz_solved());
    pz.moves = pz.won = 0;
}
static void pz_tap(int i)                       // nella riga o colonna del vuoto: scorrono tutte le tessere in mezzo
{
    int b, d;
    if (pz.won) return;
    for (b = 0; pz.q[b]; b++) ;
    if (i == b) return;
    if (i / 4 == b / 4) d = i > b ? 1 : -1; else if (i % 4 == b % 4) d = i > b ? 4 : -4; else return;
    for (; b != i; b += d) { pz.q[b] = pz.q[b + d]; pz.q[b + d] = 0; pz.moves++; }
    if (pz_solved()) { pz.won = 1; say("Risolto!"); }
}
static void pz_draw(void)
{
    int i, x, y; char b[8];
    rrect(gx0 - 8, gy0 - 8, gcs * 4 + 16, gcs * 4 + 16, 28, C(BOX_HIGHEST), 256);
    for (i = 0; i < 16; i++) {
        int v = pz.q[i], odd = (v - 1) / 4 % 2 == (v - 1) % 2; unsigned c = pz.won ? C(GOOD_BOX) : odd ? C(PRIMARY) : C(PRIMARY_BOX), f = pz.won ? C(ON_GOOD_BOX) : odd ? C(ON_PRIMARY) : C(ON_PRIMARY_BOX);
        if (!v) continue;
        g_cell(i, &x, &y); rrect(x + 5, y + 5, gcs - 10, gcs - 10, 20, down_on(B_ROW + i) ? held(c, f) : c, 256);
        snprintf(b, sizeof b, "%d", v); textc(&f_mid, x, y, gcs, gcs, b, f);
    }
}

// ------------------------------------------------------------ Campo minato
#define MC 14
#define MR 9
#define MNC (MC * MR)
#define NMINE 20
static struct { char mine[MNC], open[MNC], flag[MNC]; int state, flagmode, nopen, nflag; long t0, secs; } mi;    // state: 0 da iniziare, 1 in corso, 2 vinto, 3 perso
static int mi_nbr(int i, int *o)
{
    int c = i % MC, r = i / MC, dc, dr, n = 0;
    for (dr = -1; dr <= 1; dr++) for (dc = -1; dc <= 1; dc++) if ((dc || dr) && c + dc >= 0 && c + dc < MC && r + dr >= 0 && r + dr < MR) o[n++] = i + dr * MC + dc;
    return n;
}
static int mi_count(int i) { int o[8], n = mi_nbr(i, o), k = 0; while (n--) k += mi.mine[o[n]]; return k; }
static void mi_new(void) { int f = mi.flagmode; memset(&mi, 0, sizeof mi); mi.flagmode = f; }
static void mi_place(int first)                 // il primo tocco e i suoi vicini sono sempre liberi
{
    int k = 0, i;
    while (k < NMINE) { i = rnd(MNC); if (mi.mine[i] || (iabs(i % MC - first % MC) <= 1 && iabs(i / MC - first / MC) <= 1)) continue; mi.mine[i] = 1; k++; }
}
static void mi_reveal(int i)
{
    static short st[MNC * 9]; int sp = 0, o[8], n;
    st[sp++] = i;
    while (sp) {
        i = st[--sp];
        if (mi.open[i] || mi.flag[i]) continue;
        mi.open[i] = 1; mi.nopen++;
        if (mi.mine[i]) { mi.state = 3; return; }
        if (!mi_count(i)) for (n = mi_nbr(i, o); n--; ) if (!mi.open[o[n]]) st[sp++] = o[n];
    }
}
static void mi_flag(int i) { if (mi.state < 2 && !mi.open[i]) { mi.flag[i] ^= 1; mi.nflag += mi.flag[i] ? 1 : -1; } }
static void mi_tap(int i)
{
    int o[8], n, k = 0;
    if (mi.state >= 2) return;
    if (mi.open[i]) {                           // un numero con le sue bandiere: si aprono gli altri vicini
        for (n = mi_nbr(i, o); n--; ) k += mi.flag[o[n]];
        if (!k || k != mi_count(i)) return;
        for (n = mi_nbr(i, o); n-- && mi.state < 2; ) mi_reveal(o[n]);
    } else if (mi.flagmode) { mi_flag(i); return; }
    else if (mi.flag[i]) return;
    else { if (!mi.state) { mi_place(i); mi.state = 1; mi.t0 = t_ms; } mi_reveal(i); }
    if (mi.state == 3) { mi.secs = (t_ms - mi.t0) / 1000; say("Hai trovato una mina!"); }
    else if (mi.nopen == MNC - NMINE) { mi.state = 2; mi.secs = (t_ms - mi.t0) / 1000; say("Campo liberato!"); }
}
static void mi_draw(void)
{
    static const signed char nh[9] = {0, 3, 19, 11, 6, 14, 22, -1, -1}; int i, x, y, j; char b[4] = {0};       // la tinta di ogni numero
    for (i = 0; i < MNC; i++) {
        int show = mi.open[i] || (mi.state == 3 && mi.mine[i]), bad = mi.mine[i] && mi.open[i];
        g_cell(i, &x, &y);
        if (x >= cx1 || y >= cy1 || x + gcs <= cx0 || y + gcs <= cy0) continue;
        rrect(x + 2, y + 2, gcs - 4, gcs - 4, 12, bad ? C(ERROR_BOX) : show ? C(CARD) : down_on(B_ROW + i) ? held(C(PRIMARY_BOX), C(ON_PRIMARY_BOX)) : C(PRIMARY_BOX), 256);
        if (mi.flag[i] && !(mi.state == 3 && mi.mine[i])) mask_at(ic_flag.px, ICON, x + gcs / 4, y + gcs / 4, gcs / 2, C(ERROR));
        else if (show && mi.mine[i]) mask_at(ic_bomb.px, ICON, x + gcs / 5, y + gcs / 5, gcs * 3 / 5, bad ? C(ON_ERROR_BOX) : C(ON_SURFACE));
        else if (mi.open[i] && (j = mi_count(i))) { b[0] = '0' + j; textc(&f_big, x, y, gcs, gcs, b, nh[j] < 0 ? C(ON_SURFACE) : HUE(nh[j], 1)); }
    }
}

// ------------------------------------------------------------ Quattro in fila
static struct { char g[6][7]; int turn, over, moves; long t; } q4;      // turn 1: tocca all'iPad. over: 1 hai vinto, 2 iPad, 3 patta
static const int q4_ord[7] = {3, 2, 4, 1, 5, 0, 6}, q4_d[4][2] = {{0, 1}, {1, 0}, {1, 1}, {1, -1}};
static void q4_new(void) { memset(&q4, 0, sizeof q4); }
static int q4_row(int c) { int r; for (r = 5; r >= 0; r--) if (!q4.g[r][c]) return r; return -1; }
static int q4_win(int r, int c, int w)          // la pedina in (r, c) chiude una fila di quattro?
{
    int k, s, n, i, j;
    for (k = 0; k < 4; k++) {
        for (n = 1, s = -1; s <= 1; s += 2) for (i = r + s * q4_d[k][0], j = c + s * q4_d[k][1]; i >= 0 && i < 6 && j >= 0 && j < 7 && q4.g[i][j] == w; i += s * q4_d[k][0], j += s * q4_d[k][1]) n++;
        if (n >= 4) return 1;
    }
    return 0;
}
static int q4_eval(int who)                     // quanto e' buona la posizione per who: le file di quattro ancora possibili
{
    int r, c, k, i, a, b, x, v = 0;
    for (r = 0; r < 6; r++) for (c = 0; c < 7; c++) for (k = 0; k < 4; k++) {
        int er = r + 3 * q4_d[k][0], ec = c + 3 * q4_d[k][1];
        if (er < 0 || er > 5 || ec < 0 || ec > 6) continue;
        for (a = b = i = 0; i < 4; i++) { x = q4.g[r + i * q4_d[k][0]][c + i * q4_d[k][1]]; if (x == who) a++; else if (x) b++; }
        if (!b) v += a == 3 ? 50 : a == 2 ? 8 : a; else if (!a) v -= b == 3 ? 60 : b == 2 ? 8 : b;
    }
    for (r = 0; r < 6; r++) v += q4.g[r][3] == who ? 6 : q4.g[r][3] ? -6 : 0;
    return v;
}
static int q4_search(int depth, int alpha, int beta, int who)
{
    int k, r, c, v, any = 0;
    if (!depth) return q4_eval(who);
    for (k = 0; k < 7 && alpha < beta; k++) {
        c = q4_ord[k]; if ((r = q4_row(c)) < 0) continue;
        any = 1; q4.g[r][c] = who;
        v = q4_win(r, c, who) ? 100000 + depth : -q4_search(depth - 1, -beta, -alpha, 3 - who);
        q4.g[r][c] = 0;
        if (v > alpha) alpha = v;
    }
    return any ? alpha : 0;
}
static int q4_best(void)
{
    int k, c, r, v, best = -1, bv = -1000000;
    for (k = 0; k < 7; k++) {
        c = q4_ord[k]; if ((r = q4_row(c)) < 0) continue;
        q4.g[r][c] = 2; v = q4_win(r, c, 2) ? 1000000 : -q4_search(5, -1000000, -bv, 1); q4.g[r][c] = 0;
        if (best < 0 || v > bv) { bv = v; best = c; }
    }
    return best;
}
static void q4_drop(int c, int who)
{
    int r = q4_row(c);
    if (r < 0) return;
    q4.g[r][c] = who; q4.moves++;
    if (q4_win(r, c, who)) { q4.over = who; say(who == 1 ? "Hai vinto!" : "Ha vinto l'iPad"); }
    else if (q4.moves == 42) { q4.over = 3; say("Patta"); }
}
static void q4_tap(int c) { if (q4.turn || q4.over || q4_row(c) < 0) return; q4_drop(c, 1); q4.turn = 1; q4.t = t_ms; }
static void q4_disk(int cx, int cy, int r, int who)     // 1 chi gioca, 2 l'iPad: diversi per tinta, per luce e per l'anello
{ int h = who == 1 ? 11 : 15, k = who == 1; disk(cx, cy, r, HUE(h, k)); disk(cx, cy, r * 3 / 4, HUE(h, !k)); disk(cx, cy, r * 3 / 4 - imax(2, r / 10), HUE(h, k)); }
static void q4_draw(void)
{
    int r, c, d = gcs - 14;
    rrect(gx0 - 6, gy0 - 6, gcs * 7 + 12, gcs * 6 + 12, 28, C(PRIMARY), 256);
    for (r = 0; r < 6; r++) for (c = 0; c < 7; c++) {
        int x = gx0 + c * gcs + gcs / 2, y = gy0 + r * gcs + gcs / 2, v = q4.g[r][c];
        disk(x, y, d / 2, down_on(B_ROW + c) && r == q4_row(c) ? C(PRIMARY_BOX) : C(SURFACE)); if (v) q4_disk(x, y, d / 2, v);
    }
}

// ------------------------------------------------------------ Scacchi (il motore e' in scacchi.h)
#include "scacchi.h"
static long ch_ms(void) { return now_ms(); }
#define CS_UNDO 256
static struct { struct chpos p, undo[CS_UNDO]; unsigned hh[CS_UNDO]; int n, sel, nl, over, level, think; chmove legal[CH_MAXMV], last; long t; } cs = {.level = 1};
static const char *const cs_lv[3] = {"facile", "normale", "difficile"};
static void cs_refresh(void)                    // mosse possibili ed eventuale fine della partita
{
    int i, seen = 0; unsigned h = ch_hash(&cs.p);
    cs.nl = ch_legal(&cs.p, cs.legal); cs.over = 0;
    for (i = 0; i < cs.n; i++) seen += cs.hh[i] == h;
    if (!cs.nl) cs.over = ch_in_check(&cs.p, cs.p.side) ? cs.p.side ? 1 : 2 : 3;   // 1 hai vinto, 2 iPad, 3 stallo
    else if (seen >= 2 || cs.p.half >= 100 || ch_material_draw(&cs.p)) cs.over = 4;
    if (cs.over) say(cs.over == 1 ? "Scacco matto: hai vinto!" : cs.over == 2 ? "Scacco matto: ha vinto l'iPad" : cs.over == 3 ? "Stallo: patta" : "Patta");
}
static void cs_new(void) { ch_start(&cs.p); cs.n = 0; cs.sel = -1; cs.think = 0; cs.last = 0; cs_refresh(); }
static void cs_play(chmove m)
{
    if (cs.n >= CS_UNDO) { memmove(cs.undo, cs.undo + 2, (CS_UNDO - 2) * sizeof cs.undo[0]); memmove(cs.hh, cs.hh + 2, (CS_UNDO - 2) * sizeof cs.hh[0]); cs.n -= 2; }
    cs.undo[cs.n] = cs.p; cs.hh[cs.n++] = ch_hash(&cs.p);
    ch_make(&cs.p, m); cs.last = m; cs.sel = -1; cs_refresh();
}
static int cs_sq(int i) { return i / 8 * 16 + i % 8; }          // casella dello schermo (0..63) -> scacchiera
static void cs_tap(int i)
{
    int sq = cs_sq(i), j, x = cs.p.b[sq];
    if (cs.over || cs.p.side || cs.think) return;
    if (cs.sel >= 0) for (j = 0; j < cs.nl; j++) if ((int)CM_FROM(cs.legal[j]) == cs.sel && (int)CM_TO(cs.legal[j]) == sq) {     // prima la donna
        cs_play(cs.legal[j]); if (!cs.over) { cs.think = 1; cs.t = t_ms; } return; }
    cs.sel = x && !(x & CP_BLACK) && sq != cs.sel ? sq : -1;
}
static void cs_back(void)                       // si torna a prima dell'ultima propria mossa
{
    cs.think = 0;
    while (cs.n > 0) { cs.p = cs.undo[--cs.n]; if (!cs.p.side) break; }
    cs.sel = -1; cs.last = 0; cs_refresh(); toast[0] = 0;
}
// riempie un poligono di n vertici in coordinate 0..100 dentro la casella (x, y) di lato k
#define CS_K 96
static unsigned char cs_m[8][2][CS_K * CS_K]; static int cs_k;      // per ogni pezzo la sua figura e la stessa piu' larga, che fa da contorno
static void cs_make(int k)
{
    static const struct icon *const ic[8] = {[CP_P] = &ic_chess_pawn, [CP_N] = &ic_chess_knight, [CP_B] = &ic_chess_bishop, [CP_R] = &ic_chess_rook, [CP_Q] = &ic_chess_queen, [CP_K] = &ic_chess_king}; int t, i, j, u, v, a;
    if (k == cs_k) return;
    for (cs_k = k, t = 0; t < 8; t++) if (ic[t]) {
        unsigned char *m = cs_m[t][0], *o = cs_m[t][1];
        for (j = 0; j < k; j++) for (i = 0; i < k; i++) m[j * k + i] = mask_px(ic[t]->px, ICON, i, j, k);
        for (j = 0; j < k; j++) for (i = 0; i < k; i++) { for (a = 0, v = imax(0, j - 2); v <= imin(k - 1, j + 2); v++) for (u = imax(0, i - 2); u <= imin(k - 1, i + 2); u++) if (iabs(u - i) + iabs(v - j) < 4) a = imax(a, m[v * k + u]); o[j * k + i] = a; }
    }
}
static void cs_piece(int x, int y, int k, int v)           // v: tipo | colore. I bianchi sono bianchi e i neri neri con qualunque tema: contano solo la tinta e il contorno
{
    const unsigned *q = as_roles[as_hue][0]; unsigned w = q[C_BOX_LOWEST], b = q[C_ON_SURFACE];
    k = imin(k, CS_K); cs_make(k); mask_at(cs_m[v & 7][1], k, x, y, k, v & CP_BLACK ? w : b); mask_at(cs_m[v & 7][0], k, x, y, k, v & CP_BLACK ? b : w);
}
static void cs_draw(void)
{
    int i, j, x, y, chk = !cs.over || cs.over < 3 ? ch_in_check(&cs.p, cs.p.side) : 0; unsigned lt = as_dk ? C(OUTLINE) : C(BOX_LOWEST), dk = as_dk ? C(OUTLINE_VAR) : C(TRACK), a = C(ACCENT);
    rrect(gx0 - 8, gy0 - 8, gcs * 8 + 16, gcs * 8 + 16, 12, C(BOX_HIGHEST), 256);
    for (i = 0; i < 64; i++) {
        int sq = cs_sq(i), v = cs.p.b[sq]; unsigned c = (i + i / 8) & 1 ? dk : lt;
        g_cell(i, &x, &y);
        if (x >= cx1 || y >= cy1 || x + gcs <= cx0 || y + gcs <= cy0) continue;
        if (cs.last && (sq == (int)CM_FROM(cs.last) || sq == (int)CM_TO(cs.last))) c = mix(c, C(PRIMARY), 90);
        if (sq == cs.sel || (press == B_ROW + i && press_in && v && !(v & CP_BLACK))) c = mix(c, C(PRIMARY), 190);
        if (chk && sq == cs.p.king[cs.p.side]) c = mix(c, C(ERROR), 130);
        fill(x, y, gcs, gcs, c);
        if (v) cs_piece(x + 2, y + 2, gcs - 4, v);
        if (cs.sel >= 0) for (j = 0; j < cs.nl; j++) if ((int)CM_FROM(cs.legal[j]) == cs.sel && (int)CM_TO(cs.legal[j]) == sq) {
            if (v || CM_KIND(cs.legal[j]) == CM_EP) { int e = gcs / 5; fill(x, y, e, 4, a); fill(x, y, 4, e, a); fill(x + gcs - e, y, e, 4, a); fill(x + gcs - 4, y, 4, e, a); fill(x, y + gcs - 4, e, 4, a); fill(x, y + gcs - e, 4, e, a); fill(x + gcs - e, y + gcs - 4, e, 4, a); fill(x + gcs - 4, y + gcs - e, 4, e, a); }
            else disk(x + gcs / 2, y + gcs / 2, gcs / 8, a);
            break;
        }
    }
}

// ------------------------------------------------------------ Sudoku
static struct { char v[81], given[81]; short notes[81]; int sel, level, won, pencil; long t0, secs; } sd = {.level = 0};
static const char *const sd_lv[3] = {"facile", "medio", "difficile"};
static int sd_rm[9], sd_cm[9], sd_bm[9]; static char sd_g[81];
static int sd_bits(int m) { int n = 0; for (; m; m &= m - 1) n++; return n; }
static void sd_mark(int i, int d, int on) { int r = i / 9, c = i % 9, b = r / 3 * 3 + c / 3, x = 1 << (d - 1); if (on) { sd_rm[r] |= x; sd_cm[c] |= x; sd_bm[b] |= x; } else { sd_rm[r] &= ~x; sd_cm[c] &= ~x; sd_bm[b] &= ~x; } }
static int sd_solve(int limit)                  // quante soluzioni ha sd_g (si ferma a limit)
{
    int i, best = -1, bc = 10, bm = 0, n = 0;
    for (i = 0; i < 81; i++) if (!sd_g[i]) {
        int m = 511 & ~(sd_rm[i / 9] | sd_cm[i % 9] | sd_bm[i / 27 * 3 + i % 9 / 3]), c = sd_bits(m);
        if (c < bc) { bc = c; best = i; bm = m; if (c < 2) break; }
    }
    if (best < 0) return 1;
    while (bm && n < limit) {
        int x = bm & -bm, d = sd_bits(x - 1) + 1; bm ^= x;
        sd_g[best] = d; sd_mark(best, d, 1); n += sd_solve(limit - n); sd_mark(best, d, 0); sd_g[best] = 0;
    }
    return n;
}
static void sd_shuffle(int *v, int n) { int i, j, t; for (i = n - 1; i > 0; i--) { j = rnd(i + 1); t = v[i]; v[i] = v[j]; v[j] = t; } }
static void sd_new(void)
{
    static const int clue[3] = {40, 32, 26}; int digit[9], row[9], col[9], band[3], in[3], cells[81], i, j, k, left = 81, tr = rnd(2);
    for (i = 0; i < 9; i++) digit[i] = i + 1;
    sd_shuffle(digit, 9);
    for (k = 0; k < 2; k++) {                    // righe (e colonne) mescolate fascia per fascia
        int *o = k ? col : row; for (i = 0; i < 3; i++) band[i] = i; sd_shuffle(band, 3);
        for (i = 0; i < 3; i++) { for (j = 0; j < 3; j++) in[j] = j; sd_shuffle(in, 3); for (j = 0; j < 3; j++) o[i * 3 + j] = band[i] * 3 + in[j]; }
    }
    for (i = 0; i < 81; i++) { int r = row[i / 9], c = col[i % 9], v = digit[(r * 3 + r / 3 + c) % 9]; sd.given[tr ? i % 9 * 9 + i / 9 : i] = v; }
    for (i = 0; i < 81; i++) cells[i] = i;
    sd_shuffle(cells, 81);
    for (i = 0; i < 9; i++) sd_rm[i] = sd_cm[i] = sd_bm[i] = 0;
    for (i = 0; i < 81; i++) { sd_g[i] = sd.given[i]; sd_mark(i, sd_g[i], 1); }
    for (i = 0; i < 81 && left > clue[sd.level]; i++) {     // si toglie finche' la soluzione resta una sola
        int p = cells[i], d = sd_g[p];
        sd_g[p] = 0; sd_mark(p, d, 0);
        if (sd_solve(2) != 1) { sd_g[p] = d; sd_mark(p, d, 1); } else left--;
    }
    for (i = 0; i < 81; i++) { sd.given[i] = sd_g[i]; sd.v[i] = sd_g[i]; sd.notes[i] = 0; }
    sd.sel = -1; sd.won = 0; sd.t0 = t_ms; sd.secs = 0;
}
static int sd_clash(int i)                      // la stessa cifra nella riga, colonna o riquadro
{
    int j, d = sd.v[i];
    if (d) for (j = 0; j < 81; j++) if (j != i && sd.v[j] == d && (j / 9 == i / 9 || j % 9 == i % 9 || (j / 27 == i / 27 && j % 9 / 3 == i % 9 / 3))) return 1;
    return 0;
}
static int sd_count(int d) { int i, n = 0; for (i = 0; i < 81; i++) n += sd.v[i] == d; return n; }
static void sd_put(int d)                       // 0 = cancella
{
    int i = sd.sel, j;
    if (i < 0 || sd.given[i] || sd.won) return;
    if (sd.pencil && d) { if (!sd.v[i]) sd.notes[i] ^= 1 << (d - 1); return; }
    sd.v[i] = sd.v[i] == d ? 0 : d; sd.notes[i] = 0;
    if (!sd.v[i]) return;
    for (j = 0; j < 81; j++) if (j / 9 == i / 9 || j % 9 == i % 9 || (j / 27 == i / 27 && j % 9 / 3 == i % 9 / 3)) sd.notes[j] &= ~(1 << (d - 1));
    for (j = 0; j < 81; j++) if (!sd.v[j] || sd_clash(j)) return;
    sd.won = 1; sd.secs = (t_ms - sd.t0) / 1000; say("Risolto!");
}
static void sd_pad(int d, int *x, int *y, int *w, int *h)       // il tasto della cifra d (0 = cancella)
{
    g_geom();
    if (PORT) { int k = d ? d - 1 : 9; *w = 142; *h = 70; *x = 14 + k % 5 * 149; *y = gy0 + 9 * gcs + 18 + k / 5 * 78; }
    else { int px = gx0 + 9 * gcs + 40; *w = 90; *h = 90; *x = px + (d ? (d - 1) % 3 * 98 : 0); *y = gy0 + 90 + (d ? (d - 1) / 3 * 98 : 3 * 98); if (!d) { *w = 286; *h = 70; } }
}
static void sd_draw(void)
{
    int i, j, x, y, w, h, sel = sd.sel >= 0 ? sd.v[sd.sel] : 0; char b[24] = {0};
    for (i = 0; i < 81; i++) {
        unsigned c = C(CARD);
        g_cell(i, &x, &y);
        if (x >= cx1 || y >= cy1 || x + gcs <= cx0 || y + gcs <= cy0) continue;
        if (sd.sel >= 0 && (i / 9 == sd.sel / 9 || i % 9 == sd.sel % 9 || (i / 27 == sd.sel / 27 && i % 9 / 3 == sd.sel % 9 / 3))) c = as_dk ? C(BOX_HIGHEST) : C(BOX_HIGH);
        if (sel && sd.v[i] == sel) c = C(SECONDARY_BOX);
        if (i == sd.sel) c = C(PRIMARY_BOX);
        if (press == B_ROW + i && press_in) c = held(c, C(ON_SURFACE));
        fill(x, y, gcs, gcs, c);
        if (sd.v[i]) { b[0] = '0' + sd.v[i]; b[1] = 0; textc(&f_big, x, y, gcs, gcs, b, sd_clash(i) ? C(ERROR) : sd.given[i] ? C(ON_SURFACE) : C(ACCENT)); }
        else if (sd.notes[i]) for (j = 0; j < 9; j++) if (sd.notes[i] & (1 << j)) { b[0] = '1' + j; b[1] = 0; textc(&f_small, x + 4 + j % 3 * ((gcs - 8) / 3), y + 3 + j / 3 * ((gcs - 8) / 3), (gcs - 8) / 3, (gcs - 8) / 3, b, C(ON_SURFACE_VAR)); }
    }
    for (i = 1; i < 9; i++) if (i % 3) { fill(gx0 + i * gcs - 1, gy0, 1, 9 * gcs, C(OUTLINE_VAR)); fill(gx0, gy0 + i * gcs - 1, 9 * gcs, 1, C(OUTLINE_VAR)); }
    for (i = 0; i <= 9; i += 3) { fill(gx0 + i * gcs - 1, gy0 - 1, 2, 9 * gcs + 2, C(ON_SURFACE_VAR)); fill(gx0 - 1, gy0 + i * gcs - 1, 9 * gcs + 2, 2, C(ON_SURFACE_VAR)); }
    for (i = 0; i <= 9; i++) {
        unsigned c = sd.pencil && i ? C(TERTIARY_BOX) : C(SECONDARY_BOX), f = sd.pencil && i ? C(ON_TERTIARY_BOX) : C(ON_SECONDARY_BOX);
        sd_pad(i, &x, &y, &w, &h); rrect(x, y, w, h, 28, down_on(B_ROW + 100 + i) ? held(c, f) : c, 256);
        if (i) { b[0] = '0' + i; b[1] = 0; textc(&f_big, x, y, w, h, b, sd_count(i) >= 9 ? mix(c, f, 97) : f); } else textc(&f_lab, x, y, w, h, SY_backspace " Cancella", f);      // le cifre gia' tutte messe sono spente
    }
    if (!PORT) { sd_pad(1, &x, &y, &w, &h); snprintf(b, sizeof b, "Livello %s", sd_lv[sd.level]); text(&f_big, x, gy0 + 4, sd.won ? "Risolto!" : b, sd.won ? C(GOOD) : C(ON_SURFACE));
        if (sd.won) { snprintf(b, sizeof b, "in %ld:%ld%ld", sd.secs / 60, sd.secs % 60 / 10, sd.secs % 10); text(&f_txt, x, gy0 + 46, b, C(ON_SURFACE_VAR)); }
        else text(&f_txt, x, gy0 + 46, sd.pencil ? "Appunti: le cifre si annotano" : "Scegli una casella e la cifra", C(ON_SURFACE_VAR)); }
}

#include "solitario.h"
// ------------------------------------------------------------ menu e aggancio
static void gm_new(int g)
{
#ifdef UI_TEST
    { char b[16]; if (rdfile(RUNDIR "/seme", b, sizeof b) > 0) rnd_s = atoi(b); }
#endif
    if (g == G_MEM) me_new(); else if (g == G_15) pz_new(); else if (g == G_MINE) mi_new(); else if (g == G_4) q4_new(); else if (g == G_CHESS) cs_new(); else if (g == G_SUDOKU) sd_new(); else if (g == G_SOL) so_new(); else tw_new();
    gm_on[g] = 1;
}
#define GM_CW 236
#define GM_CH (PORT ? 290 : 300)
static void gm_card(int i, int *x, int *y)      // tre per tre in verticale, quattro per due in orizzontale
{
    int n = PORT ? 3 : 4, r = (G_N + n - 1) / n;
    *x = (W - n * GM_CW - (n - 1) * 14) / 2 + i % n * (GM_CW + 14); *y = TOPH + (NAVY - TOPH - r * GM_CH - (r - 1) * 14) / 2 + i / n * (GM_CH + 14);
}
static void gm_layout(void)
{
    int i, x, y, w, h;
    if (scr == S_GAMES) { for (i = 0; i < G_N; i++) { gm_card(i, &x, &y); add(B_GM + i, x, y, GM_CW, GM_CH, ST_ROW, 0); } return; }
    g_geom();
    if (gm == G_CHESS) {
        static const char *const l[3] = {SY_tune " Livello: facile", SY_tune " Livello: normale", SY_tune " Livello: difficile"};
        nav(B_GNEW, 292, 190, ST_ACC, SY_refresh " Nuova partita"); nav(B_GUNDO, 490, 200, cs.n ? ST_TXT : ST_DIS, SY_undo " Torna indietro"); nav(B_GLEV, 698, 220, ST_TXT, l[cs.level]);
    } else if (gm == G_SUDOKU) {
        static const char *const l[3] = {SY_tune " Livello: facile", SY_tune " Livello: medio", SY_tune " Livello: difficile"};
        nav(B_GNEW, 292, 190, ST_ACC, SY_refresh " Nuova partita"); nav(B_GFLAG, 490, 200, sd.pencil ? ST_NORM : ST_TXT, sd.pencil ? SY_edit " Appunti: sì" : SY_edit " Appunti: no"); nav(B_GLEV, 698, 220, ST_TXT, l[sd.level]);
        for (i = 0; i <= 9; i++) { sd_pad(i, &x, &y, &w, &h); add(B_ROW + 100 + i, x, y, w, h, ST_ROW, 0); }
    } else if (gm == G_SOL || gm == G_2048) {
        nav(B_GNEW, 292, 190, ST_ACC, SY_refresh " Nuova partita"); nav(B_GUNDO, 490, 200, (gm == G_SOL ? so.un : tw.can) ? ST_TXT : ST_DIS, SY_undo " Annulla mossa");
        if (gm == G_SOL) so_layout();
        return;
    } else {
        nav(B_GNEW, 420, 200, ST_ACC, SY_refresh " Nuova partita");
        if (gm == G_MINE) nav(B_GFLAG, 640, 220, mi.flagmode ? ST_NORM : ST_TXT, mi.flagmode ? SY_flag " Bandiere: sì" : SY_flag " Bandiere: no");
    }
    if (gm == G_4) for (i = 0; i < 7; i++) add(B_ROW + i, gx0 + i * gcs, gy0, gcs, gcs * 6, ST_ROW, 0);
    else for (i = 0; i < g_dim[gm][0] * g_dim[gm][1]; i++) { g_cell(i, &x, &y); add(B_ROW + i, x, y, gcs, gcs, ST_ROW, 0); }
}
static void gm_draw(void)
{
    static const struct icon *const gi[G_N] = {&ic_neurology, &ic_view_module, &ic_bomb, &ic_counter_4, &ic_chess_knight, &ic_grid_3x3, &ic_playing_cards, &ic_looks_two}; static const char gh[G_N] = {6, 3, 11, 15, 13, 21, 19, 9}; int i, x, y;
    if (scr == S_GAME) { g_geom(); if (gm == G_MEM) me_draw(); else if (gm == G_15) pz_draw(); else if (gm == G_MINE) mi_draw(); else if (gm == G_4) q4_draw(); else if (gm == G_CHESS) cs_draw(); else if (gm == G_SUDOKU) sd_draw(); else if (gm == G_SOL) so_draw(); else tw_draw(); return; }
    for (i = 0; i < G_N; i++) {
        gm_card(i, &x, &y); card(x, y, GM_CW, GM_CH); veil(B_GM + i, x, y, GM_CW, GM_CH, 16);
        app_tile(gi[i], gh[i], gm_names[i], 0, x + (GM_CW - 136) / 2, y + (GM_CH - 136) / 2 - 26, 136, 0); textc(&f_title, x, y + GM_CH - 68, GM_CW, 36, gm_names[i], C(ON_SURFACE));
    }
}
static const char *gm_title(char *o, int n)
{
    if (scr == S_GAMES) return "Giochi";
    if (gm == G_MEM) snprintf(o, n, "Memoria  •  %d %s  •  %d di 12", me.moves, me.moves == 1 ? "mossa" : "mosse", me.found);
    else if (gm == G_15) snprintf(o, n, pz.won ? "Quindici  •  risolto in %d %s" : "Quindici  •  %d %s", pz.moves, pz.moves == 1 ? "mossa" : "mosse");
    else if (gm == G_MINE) snprintf(o, n, mi.state == 2 ? "Liberato in %ld s" : mi.state == 3 ? "Campo minato  •  persa" : "Campo minato  •  %ld mine", mi.state == 2 ? mi.secs : (long)(NMINE - mi.nflag));
    else if (gm == G_4) snprintf(o, n, "Quattro in fila  •  %s", q4.over == 1 ? "hai vinto" : q4.over == 2 ? "ha vinto l'iPad" : q4.over ? "patta" : q4.turn ? "tocca all'iPad" : "tocca a te");
    else if (gm == G_CHESS) snprintf(o, n, "Scacchi  •  %s", cs.over == 1 ? "hai vinto" : cs.over == 2 ? "ha vinto l'iPad" : cs.over ? "patta" : cs.think ? "l'iPad pensa..." : ch_in_check(&cs.p, cs.p.side) ? "scacco!" : "tocca a te");
    else if (gm == G_SOL) snprintf(o, n, so.won ? "Solitario  •  risolto in %d mosse" : "Solitario  •  %d %s", so.s.moves, so.s.moves == 1 ? "mossa" : "mosse");
    else if (gm == G_2048) snprintf(o, n, "2048  •  %d punti", tw.score);
    else snprintf(o, n, "Sudoku %s", sd_lv[sd.level]);
    return o;
}
static void gm_tap(int i)
{
    if (gm == G_MEM) me_tap(i); else if (gm == G_15) pz_tap(i); else if (gm == G_MINE) mi_tap(i); else if (gm == G_4) q4_tap(i); else if (gm == G_CHESS) cs_tap(i); else if (gm == G_SOL) so_tap(i);
    else if (i >= 100) sd_put(i - 100); else sd.sel = i;
    g_inval();
    if (gm == G_CHESS) inval(0, NAVY, W, H - NAVY);
}
static int gm_swipe(int dx, int dy)             // 2048: il dito che scorre
{
    if (gm != G_2048 || imax(iabs(dx), iabs(dy)) < 40) return 0;
    tw_move(iabs(dx) > iabs(dy) ? dx > 0 : dy > 0 ? 3 : 2); g_inval(); inval(0, 0, W, TOPH); return 1;
}
static void gm_tick(void)                       // carte da richiudere, mossa dell'iPad
{
    if (scr != S_GAME) return;
    if (gm == G_SOL) so_tick();
    if (gm == G_MEM && me.b >= 0 && t_ms - me.t > 900) me_close();
    if (gm == G_4 && q4.turn && !q4.over && t_ms - q4.t > 350) { q4_drop(q4_best(), 2); q4.turn = 0; g_inval(); }
    if (gm == G_CHESS && cs.think && t_ms - cs.t > 250) {      // dopo un quarto di secondo: la propria mossa e' gia' disegnata
        chmove m; ch_nhist = imin(cs.n, 1024); memcpy(ch_hist, cs.hh + cs.n - ch_nhist, ch_nhist * sizeof ch_hist[0]);
        m = ch_think(&cs.p, cs.level, (unsigned)t_ms); cs.think = 0; if (m) cs_play(m); g_inval(); inval(0, NAVY, W, H - NAVY);
    }
}
static int gm_action(int id)
{
    if (id >= B_ROW) { if (scr != S_GAME) return 0; gm_tap(id - B_ROW); return 1; }
    if (id == B_GAMES) { go(S_GAMES); return 1; }
    if (id >= B_GM && id < B_GM + G_N) { gm = id - B_GM; if (!gm_on[gm]) gm_new(gm); go(S_GAME); return 1; }
    if (scr != S_GAME) return 0;
    if (id == B_GNEW) { gm_new(gm); inval_all(); return 1; }
    if (id == B_GFLAG) { if (gm == G_SUDOKU) sd.pencil = !sd.pencil; else mi.flagmode = !mi.flagmode; inval_all(); return 1; }
    if (id == B_GUNDO) { if (gm == G_CHESS) cs_back(); else if (gm == G_SOL) so_undo(); else tw_undo(); inval_all(); return 1; }
    if (id == B_GLEV) { if (gm == G_CHESS) cs.level = (cs.level + 1) % 3; else { sd.level = (sd.level + 1) % 3; sd_new(); } inval_all(); return 1; }
    return 0;
}
static int gm_touch(int ev, int x, int y)
{
    if (scr != S_GAME) return 0;
    if (ev == T_HOLD && gm == G_MINE) { mi_flag(press - B_ROW); g_inval(); return 1; }       // fermo sulla casella: la bandiera
    if (ev == T_SWIPE) return gm_swipe(x, y);
    if (gm != G_SOL) return 0;                  // le carte si trascinano
    if (ev == T_GRAB) return press >= B_ROW && so_grab(press - B_ROW, x, y);
    if (ev == T_MOVE) so_drag(x, y); else if (ev == T_UP || ev == T_CANCEL) so_drop(ev == T_CANCEL);
    return 0;
}
static int gm_goback(void) { if (scr != S_GAME) return 0; go(S_GAMES); return 1; }
static int gm_reopen(int s) { if (s != S_GAME) return 0; go(s); return 1; }
static const struct ap_word gm_words[] = {{B_GAMES, "Giochi", "giocare"}, {B_GM, "Memoria", "gioco carte coppie", "Gioco"}, {B_GM + 1, "Quindici", "gioco 15", "Gioco"}, {B_GM + 2, "Campo minato", "gioco mine bombe", "Gioco"},
    {B_GM + 3, "Quattro in fila", "gioco forza 4", "Gioco"}, {B_GM + 4, "Scacchi", "gioco scacchiera", "Gioco"}, {B_GM + 5, "Sudoku", "gioco numeri", "Gioco"}, {B_GM + 6, "Solitario", "gioco carte klondike", "Gioco"},
    {B_GM + 7, "2048", "gioco numeri", "Gioco"}, {0}};
APP = {APP_HEAD("giochi", "Giochi"), .home = B_GAMES, .ord = 80, .scr = {S_GAMES, S_GAME}, .words = gm_words, .sym = &ic_sports_esports, .hue = 5, .reopen = gm_reopen, .layout = gm_layout, .draw = gm_draw, .title = gm_title,
    .action = gm_action, .back = gm_goback, .touch = gm_touch, .tick = gm_tick};
