// scacchi.h - il motore degli Scacchi di giochi.c: scacchiera 0x88, mosse legali (arrocco, presa al passo, promozione a
// donna o cavallo...), ricerca alfa-beta con le prese e un limite di tempo. Non usa lo schermo: si prova anche da solo
// (test/test_scacchi.c, coi conteggi "perft" noti). Serve ch_ms(), un orologio in millisecondi.
enum { CP_P = 1, CP_N, CP_B, CP_R, CP_Q, CP_K, CP_BLACK = 8 };
struct chpos { unsigned char b[128], side, cast, king[2], half; signed char ep; };      // cast: bit 0-1 bianco (corto, lungo), 2-3 nero
typedef unsigned chmove;                        // da | a << 8 | promozione << 16 | tipo << 20
enum { CM_QUIET, CM_EP, CM_CASTLE, CM_DOUBLE };
#define CM_FROM(m) ((m) & 127)
#define CM_TO(m) ((m) >> 8 & 127)
#define CM_PROMO(m) ((m) >> 16 & 15)
#define CM_KIND(m) ((m) >> 20)
#define CH_MAXMV 256
#define CH_INF 30000
static const signed char ch_dn[8] = {33, 31, 18, 14, -33, -31, -18, -14}, ch_dk[8] = {1, -1, 16, -16, 17, 15, -15, -17};
static long ch_ms(void);

static void ch_start(struct chpos *p)
{
    static const unsigned char back[8] = {CP_R, CP_N, CP_B, CP_Q, CP_K, CP_B, CP_N, CP_R}; int i;
    memset(p, 0, sizeof *p);
    for (i = 0; i < 8; i++) { p->b[i] = back[i] | CP_BLACK; p->b[16 + i] = CP_P | CP_BLACK; p->b[96 + i] = CP_P; p->b[112 + i] = back[i]; }
    p->cast = 15; p->ep = -1; p->king[0] = 116; p->king[1] = 4;        // riga 0 = l'ottava traversa (in alto), il bianco in basso
}
static int ch_attacked(const struct chpos *p, int sq, int by)     // la casella e' attaccata dal colore by (0 bianco, 1 nero)?
{
    int i, t, c = by ? CP_BLACK : 0, d;
    d = by ? -16 : 16;                          // un pedone di "by" sta una riga "dietro" rispetto al suo avanzare
    if (!((sq + d - 1) & 0x88) && p->b[sq + d - 1] == (CP_P | c)) return 1;
    if (!((sq + d + 1) & 0x88) && p->b[sq + d + 1] == (CP_P | c)) return 1;
    for (i = 0; i < 8; i++) { t = sq + ch_dn[i]; if (!(t & 0x88) && p->b[t] == (CP_N | c)) return 1; t = sq + ch_dk[i]; if (!(t & 0x88) && p->b[t] == (CP_K | c)) return 1; }
    for (i = 0; i < 8; i++) {
        d = ch_dk[i];
        for (t = sq + d; !(t & 0x88); t += d) {
            int x = p->b[t]; if (!x) continue;
            if ((x & CP_BLACK) == c) { x &= 7; if (x == CP_Q || x == (i < 4 ? CP_R : CP_B)) return 1; }
            break;
        }
    }
    return 0;
}
static int ch_in_check(const struct chpos *p, int side) { return ch_attacked(p, p->king[side], !side); }
static int ch_add(chmove *o, int n, int from, int to, int kind) { o[n] = from | to << 8 | kind << 20; return n + 1; }
static int ch_add_pawn(chmove *o, int n, int from, int to, int kind)
{
    int r = to >> 4, i;
    if (r == 0 || r == 7) { for (i = CP_Q; i >= CP_N; i--) o[n++] = from | to << 8 | i << 16; return n; }
    return ch_add(o, n, from, to, kind);
}
// Tutte le mosse (anche quelle che lasciano il re sotto scacco: le scarta chi le prova). caps: solo prese e promozioni.
static int ch_gen(const struct chpos *p, chmove *o, int caps)
{
    int sq, n = 0, side = p->side, c = side ? CP_BLACK : 0, i, t, d, x;
    for (sq = 0; sq < 128; sq++) {
        if (sq & 0x88) { sq += 7; continue; }
        x = p->b[sq]; if (!x || (x & CP_BLACK) != c) continue;
        x &= 7;
        if (x == CP_P) {
            d = side ? 16 : -16;
            for (i = -1; i <= 1; i += 2) {
                t = sq + d + i; if (t & 0x88) continue;
                if (p->b[t] && (p->b[t] & CP_BLACK) != c) n = ch_add_pawn(o, n, sq, t, CM_QUIET);
                else if (t == p->ep) n = ch_add(o, n, sq, t, CM_EP);
            }
            t = sq + d;
            if (!(t & 0x88) && !p->b[t]) {
                if (!caps || (t >> 4) == 0 || (t >> 4) == 7) n = ch_add_pawn(o, n, sq, t, CM_QUIET);
                if (!caps && (sq >> 4) == (side ? 1 : 6) && !p->b[t + d]) n = ch_add(o, n, sq, t + d, CM_DOUBLE);
            }
        } else if (x == CP_N || x == CP_K) {
            for (i = 0; i < 8; i++) {
                t = sq + (x == CP_N ? ch_dn[i] : ch_dk[i]); if (t & 0x88) continue;
                if (!p->b[t] ? !caps : (p->b[t] & CP_BLACK) != c) n = ch_add(o, n, sq, t, CM_QUIET);
            }
        } else {
            for (i = x == CP_B ? 4 : 0; i < (x == CP_R ? 4 : 8); i++)
                for (t = sq + ch_dk[i]; !(t & 0x88); t += ch_dk[i]) {
                    if (!p->b[t]) { if (!caps) n = ch_add(o, n, sq, t, CM_QUIET); continue; }
                    if ((p->b[t] & CP_BLACK) != c) n = ch_add(o, n, sq, t, CM_QUIET);
                    break;
                }
        }
    }
    if (!caps) {                                // arrocco: caselle vuote, e il re non passa per caselle attaccate
        int k = side ? 4 : 116, bits = p->cast >> (side * 2);
        if (p->b[k] == (CP_K | c) && (bits & 3) && !ch_attacked(p, k, !side)) {
            if ((bits & 1) && !p->b[k + 1] && !p->b[k + 2] && p->b[k + 3] == (CP_R | c) && !ch_attacked(p, k + 1, !side)) n = ch_add(o, n, k, k + 2, CM_CASTLE);
            if ((bits & 2) && !p->b[k - 1] && !p->b[k - 2] && !p->b[k - 3] && p->b[k - 4] == (CP_R | c) && !ch_attacked(p, k - 1, !side)) n = ch_add(o, n, k, k - 2, CM_CASTLE);
        }
    }
    return n;
}
static int ch_make(struct chpos *p, chmove m)   // applica la mossa; 0 se lascia il proprio re sotto scacco
{
    static const unsigned char lost[8][2] = {{112, 2}, {119, 1}, {116, 3}, {0, 8}, {7, 4}, {4, 12}};
    int from = CM_FROM(m), to = CM_TO(m), k = CM_KIND(m), side = p->side, x = p->b[from], i;
    p->half = (x & 7) == CP_P || p->b[to] ? 0 : p->half + 1;
    p->b[to] = CM_PROMO(m) ? (CM_PROMO(m) | (x & CP_BLACK)) : x; p->b[from] = 0; p->ep = -1;
    if (k == CM_EP) p->b[to + (side ? -16 : 16)] = 0;
    else if (k == CM_DOUBLE) p->ep = (from + to) / 2;
    else if (k == CM_CASTLE) { if (to > from) { p->b[from + 1] = p->b[from + 3]; p->b[from + 3] = 0; } else { p->b[from - 1] = p->b[from - 4]; p->b[from - 4] = 0; } }
    if ((x & 7) == CP_K) p->king[side] = to;
    for (i = 0; i < 6; i++) if (from == lost[i][0] || to == lost[i][0]) p->cast &= ~lost[i][1];
    p->side = !side;
    return !ch_attacked(p, p->king[side], p->side);
}
static int ch_legal(const struct chpos *p, chmove *o)     // solo le mosse legali
{
    chmove t[CH_MAXMV]; int i, n = ch_gen(p, t, 0), k = 0; struct chpos q;
    for (i = 0; i < n; i++) { q = *p; if (ch_make(&q, t[i])) o[k++] = t[i]; }
    return k;
}
static unsigned ch_hash(const struct chpos *p)  // per riconoscere le posizioni ripetute
{
    unsigned h = 2166136261u; int i;
    for (i = 0; i < 128; i++) { if (i & 0x88) { i += 7; continue; } h = (h ^ p->b[i]) * 16777619u; }
    h = (h ^ p->side) * 16777619u; h = (h ^ p->cast) * 16777619u; return (h ^ (unsigned char)p->ep) * 16777619u;
}
static int ch_material_draw(const struct chpos *p)        // nessuno puo' piu' dare matto
{
    int i, minor = 0;
    for (i = 0; i < 128; i++) {
        if (i & 0x88) { i += 7; continue; }
        switch (p->b[i] & 7) { case CP_P: case CP_R: case CP_Q: return 0; case CP_N: case CP_B: minor++; }
    }
    return minor <= 1;
}
// ---------------------------------------------------------- valutazione
static const short ch_val[7] = {0, 100, 320, 330, 500, 900, 0};
static const signed char ch_pst[7][64] = {
    {0},
    { 0,  0,  0,  0,  0,  0,  0,  0,  50, 50, 50, 50, 50, 50, 50, 50,  10, 10, 20, 30, 30, 20, 10, 10,   5,  5, 10, 25, 25, 10,  5,  5,
      0,  0,  0, 20, 20,  0,  0,  0,   5, -5,-10,  0,  0,-10, -5,  5,   5, 10, 10,-20,-20, 10, 10,  5,   0,  0,  0,  0,  0,  0,  0,  0},
    {-50,-40,-30,-30,-30,-30,-40,-50, -40,-20,  0,  0,  0,  0,-20,-40, -30,  0, 10, 15, 15, 10,  0,-30, -30,  5, 15, 20, 20, 15,  5,-30,
     -30,  0, 15, 20, 20, 15,  0,-30, -30,  5, 10, 15, 15, 10,  5,-30, -40,-20,  0,  5,  5,  0,-20,-40, -50,-40,-30,-30,-30,-30,-40,-50},
    {-20,-10,-10,-10,-10,-10,-10,-20, -10,  0,  0,  0,  0,  0,  0,-10, -10,  0,  5, 10, 10,  5,  0,-10, -10,  5,  5, 10, 10,  5,  5,-10,
     -10,  0, 10, 10, 10, 10,  0,-10, -10, 10, 10, 10, 10, 10, 10,-10, -10,  5,  0,  0,  0,  0,  5,-10, -20,-10,-10,-10,-10,-10,-10,-20},
    { 0,  0,  0,  0,  0,  0,  0,  0,   5, 10, 10, 10, 10, 10, 10,  5,  -5,  0,  0,  0,  0,  0,  0, -5,  -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,  -5,  0,  0,  0,  0,  0,  0, -5,  -5,  0,  0,  0,  0,  0,  0, -5,   0,  0,  0,  5,  5,  0,  0,  0},
    {-20,-10,-10, -5, -5,-10,-10,-20, -10,  0,  0,  0,  0,  0,  0,-10, -10,  0,  5,  5,  5,  5,  0,-10,  -5,  0,  5,  5,  5,  5,  0, -5,
       0,  0,  5,  5,  5,  5,  0, -5, -10,  5,  5,  5,  5,  5,  0,-10, -10,  0,  5,  0,  0,  0,  0,-10, -20,-10,-10, -5, -5,-10,-10,-20},
    {-30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30,
     -20,-30,-30,-40,-40,-30,-30,-20, -10,-20,-20,-20,-20,-20,-20,-10,  20, 20,  0,  0,  0,  0, 20, 20,  20, 30, 10,  0,  0, 10, 30, 20}};
static int ch_eval(const struct chpos *p)       // in centesimi di pedone, dal punto di vista di chi muove
{
    int i, v = 0, big = 0, wk, bk;
    for (i = 0; i < 128; i++) {
        int x, t, s;
        if (i & 0x88) { i += 7; continue; }
        if (!(x = p->b[i])) continue;
        t = x & 7; s = (i >> 4) * 8 + (i & 7);
        if (t != CP_P && t != CP_K) big += ch_val[t];
        if (t == CP_K) continue;
        if (x & CP_BLACK) v -= ch_val[t] + ch_pst[t][(7 - (s >> 3)) * 8 + (s & 7)];
        else v += ch_val[t] + ch_pst[t][s];
    }
    wk = (p->king[0] >> 4) * 8 + (p->king[0] & 7); bk = (p->king[1] >> 4) * 8 + (p->king[1] & 7);
    if (big > 1500) v += ch_pst[CP_K][wk] - ch_pst[CP_K][(7 - (bk >> 3)) * 8 + (bk & 7)];    // mediogioco: re al riparo
    else {                                      // finale: i re verso il centro, e chi vince spinge l'altro nell'angolo
        int wc = iabs(2 * (wk & 7) - 7) + iabs(2 * (wk >> 3) - 7), bc = iabs(2 * (bk & 7) - 7) + iabs(2 * (bk >> 3) - 7);
        int near = 14 - iabs((wk & 7) - (bk & 7)) - iabs((wk >> 3) - (bk >> 3));
        v += (bc - wc) * 5 + (v > 200 ? near * 6 : v < -200 ? -near * 6 : 0);
    }
    return p->side ? -v : v;
}
// ---------------------------------------------------------- ricerca
static long ch_nodes, ch_deadline; static int ch_stop;
static unsigned ch_hist[1024]; static int ch_nhist;          // le posizioni gia' viste nella partita
static int ch_score_move(const struct chpos *p, chmove m, chmove best)
{
    int x = p->b[CM_TO(m)] & 7;
    if (m == best) return 100000;
    if (x) return 10000 + ch_val[x] * 10 - ch_val[p->b[CM_FROM(m)] & 7] / 10;
    if (CM_PROMO(m)) return 9000 + ch_val[CM_PROMO(m)];
    if (CM_KIND(m) == CM_EP) return 10900;
    return CM_KIND(m) == CM_CASTLE ? 50 : 0;
}
static void ch_pick(chmove *m, int *s, int i, int n)     // porta in posizione i la migliore fra quelle rimaste
{
    int j, b = i; chmove t; int ts;
    for (j = i + 1; j < n; j++) if (s[j] > s[b]) b = j;
    if (b != i) { t = m[i]; m[i] = m[b]; m[b] = t; ts = s[i]; s[i] = s[b]; s[b] = ts; }
}
static int ch_quiet(const struct chpos *p, int alpha, int beta, int ply)
{
    chmove m[CH_MAXMV]; int s[CH_MAXMV], i, n, v = ch_eval(p); struct chpos q;
    if (v >= beta || ply > 30) return v;
    if (v > alpha) alpha = v;
    n = ch_gen(p, m, 1); for (i = 0; i < n; i++) s[i] = ch_score_move(p, m[i], 0);
    for (i = 0; i < n; i++) {
        ch_pick(m, s, i, n); q = *p; if (!ch_make(&q, m[i])) continue;
        v = -ch_quiet(&q, -beta, -alpha, ply + 1);
        if (v >= beta) return v;
        if (v > alpha) alpha = v;
    }
    return alpha;
}
static int ch_search(const struct chpos *p, int depth, int alpha, int beta, int ply)
{
    chmove m[CH_MAXMV]; int s[CH_MAXMV], i, n, v, any = 0, check; struct chpos q;
    if (!(++ch_nodes & 2047) && ch_deadline && ch_ms() > ch_deadline) ch_stop = 1;
    if (ch_stop) return 0;
    if (p->half >= 100) return 0;
    check = ch_in_check(p, p->side);
    if (check && ply < 12) depth++;             // sotto scacco si guarda una mossa piu' in la'
    if (depth <= 0) return ch_quiet(p, alpha, beta, ply);
    n = ch_gen(p, m, 0); for (i = 0; i < n; i++) s[i] = ch_score_move(p, m[i], 0);
    for (i = 0; i < n; i++) {
        ch_pick(m, s, i, n); q = *p; if (!ch_make(&q, m[i])) continue;
        any = 1;
        v = -ch_search(&q, depth - 1, -beta, -alpha, ply + 1);
        if (ch_stop) return 0;
        if (v >= beta) return v;
        if (v > alpha) alpha = v;
    }
    if (!any) return check ? -CH_INF + ply : 0;           // matto (prima e' meglio) o stallo
    return alpha;
}
// La mossa del computer: approfondisce finche' c'e' tempo. level 0 = facile (poca vista, un po' di caso).
static chmove ch_think(const struct chpos *p, int level, unsigned seed)
{
    static const int dmax[3] = {2, 4, 7}, tmax[3] = {400, 900, 2500};
    chmove m[CH_MAXMV], best = 0; int s[CH_MAXMV], i, n = ch_legal(p, m), d; struct chpos q;
    if (n <= 1) return n ? m[0] : 0;
    ch_nodes = 0; ch_stop = 0; ch_deadline = ch_ms() + tmax[level];
    for (i = 0; i < n; i++) s[i] = ch_score_move(p, m[i], 0);
    best = m[0];
    for (d = 1; d <= dmax[level] && !ch_stop; d++) {
        int alpha = -CH_INF - 1; chmove b = 0;
        for (i = 0; i < n; i++) if (m[i] == best) s[i] = 1000000;
        for (i = 0; i < n; i++) {
            int v, j, seen = 0; unsigned h;
            ch_pick(m, s, i, n); q = *p; ch_make(&q, m[i]); h = ch_hash(&q);
            for (j = 0; j < ch_nhist; j++) seen += ch_hist[j] == h;
            if (seen >= 2) v = 0;                                    // ripetuta per la terza volta: patta
            else {
                v = -ch_search(&q, d - 1, -CH_INF - 1, -alpha + (level ? 0 : 60), 1);
                if (seen && v > 0) v = v / 2;                        // ripetere non fa fare progressi
                if (!level) { seed = seed * 1103515245u + 12345; v += (int)(seed >> 20) % 61 - 30; }
            }
            if (ch_stop) break;
            if (v > alpha) { alpha = v; b = m[i]; }
        }
        if (b && (!ch_stop || d > 1)) best = b;
        if (alpha > CH_INF - 100) break;                              // matto trovato
    }
    return best;
}
