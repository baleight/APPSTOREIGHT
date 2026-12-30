// ascolto.h - quello che si sente: la coda, i due lettori ("yt ascolta": quello di adesso e, negli ultimi secondi, il prossimo gia' pronto in pausa,
// cosi' fra un brano e l'altro non c'e' silenzio), la radio che allunga la coda, le parti senza musica, il testo e il timer.
static struct lett { int pid, in, ev, wait, fin, pos, dur, n; long pt; char id[12], err[96], b[1024]; } LE[2] = {{.in = -1, .ev = -1}, {.in = -1, .ev = -1}};
static int cu, a_ev = -1, a_pausa = 1, a_da, a_durata, a_usato, a_guasti, a_contato, a_io, a_drag = -1; static char a_err[96]; static long a_ferma;       // a_da: da dove si riprende, quando il lettore non c'e'; a_durata: del brano, anche senza lettore; a_ferma: da quando e' in pausa
static int casuale, ripeti, q_sporca;           // ripeti: 1 la coda, 2 il brano
static int rd_parti; static char rd_da[12];     // la radio: si parte appena arriva; il brano da cui e' stata chiesta l'ultima
static struct { int da, a; } SA[16]; static int sa_n;   // le parti da saltare, in millisecondi
static long tm_a; static int tm_brano;          // il timer: a che ora, o alla fine del brano
#define NT 220
static struct { int ms, y; short off; } TX[NT]; static char tx_b[12000], tx_id[12]; static int tx_n, tx_l, tx_st, tx_ora = -1, tx_h; static long tx_t;      // il testo: tx_st 1 si aspetta, 2 c'e' (o non c'e', se tx_n e' 0); tx_t: quando l'ha mosso il dito
static struct scroll s_t = {.dir = -1}, s_q = {.dir = -1}; static int al_testo;           // accanto alla copertina: 0 la coda, 1 il testo
static void a_parte(int da); static void a_inval(void); static void a_barra(void);

static void l_via(int i) { struct lett *l = LE + i; if (l->pid) kill(l->pid, SIGTERM); if (l->in >= 0) close(l->in); if (l->ev >= 0) close(l->ev); memset(l, 0, sizeof *l); l->in = l->ev = -1; if (i == cu) a_ev = -1; }
static void l_cmd(int i, const char *s) { if (LE[i].in >= 0) write(LE[i].in, s, strlen(s)); }
static void l_avvia(int i, const char *id, int da, int fermo)
{
    static char a2[16]; static char *av[] = {(char *)YTBIN, (char *)"ascolta", 0, a2, 0}, *ev[] = {(char *)"GABBIA=radio", 0}; struct lett *l = LE + i;
    l_via(i); strlcpy(l->id, id, sizeof l->id); av[2] = l->id; snprintf(a2, sizeof a2, "%d", da); l->wait = 1; l->pos = da;
    gb_cart(SP_CART, GB_RADIO, 1); if (exists(YTBIN)) l->pid = spawn(av, ev, RUNDIR "/spe-a.log", &l->in, &l->ev);
    if (!l->pid) { l->in = l->ev = -1; l->fin = 1; strcpy(l->err, "Il lettore non parte"); } else if (fermo) l_cmd(i, "P 1\n");
}
static int a_va(void) { return ora() && LE[cu].pid && !LE[cu].fin && !a_pausa; }
static int a_pos(void) { return LE[cu].pid ? LE[cu].pos : a_da; }
static int a_esatto(void) { return a_pos() + (a_va() && !LE[cu].wait ? imax(0, imin(1500, t_ms - LE[cu].pt)) : 0); }        // il lettore lo dice solo ogni tanto
#define a_attesa() (rd_parti || (LE[cu].pid && LE[cu].wait))
static void segna(void) { q_sporca = 1; }

// ---------------------------------------------------------- la coda
static int prossimo(void)                       // dove si va quando questo finisce da solo: -1 = da nessuna parte
{ if (!q_n) return -1; if (ripeti == 2) return q_i; return q_i + 1 < q_n ? q_i + 1 : ripeti == 1 ? 0 : -1; }
static int ord_max(void) { int i, m = 0; for (i = 0; i < q_n; i++) m = imax(m, coda[i].ord + 1); return m; }
static int posto_in_coda(void)                  // la coda e' piena: se ne va il piu' vecchio, purche' gia' ascoltato
{ if (q_n < NV) return 1; if (q_i < 1) return 0; memmove(coda, coda + 1, (q_n - 1) * sizeof coda[0]); q_n--; q_i--; return 1; }
static int accoda(const struct voce *v, int dopo)
{
    int k, m; if (v->tipo != 'B' || !posto_in_coda()) return 0;
    m = ord_max(); k = dopo && ora() ? q_i + 1 : q_n; memmove(coda + k + 1, coda + k, (q_n - k) * sizeof coda[0]); coda[k] = *v; coda[k].ord = m; q_n++; if (q_i < 0) q_i = 0;
    segna(); return 1;
}
static void coda_togli(int i) { if (i < 0 || i >= q_n || i == q_i) return; memmove(coda + i, coda + i + 1, (q_n - i - 1) * sizeof coda[0]); q_n--; if (i < q_i) q_i--; segna(); }
static void coda_sposta(int a, int b)
{
    static struct voce t; if (a == b || a < 0 || b < 0 || a >= q_n || b >= q_n) return;
    t = coda[a]; if (a < b) memmove(coda + a, coda + a + 1, (b - a) * sizeof t); else memmove(coda + b + 1, coda + b, (a - b) * sizeof t);
    coda[b] = t; if (q_i == a) q_i = b; else if (a < q_i && b >= q_i) q_i--; else if (a > q_i && b <= q_i) q_i++;
    segna();
}
static unsigned a_caso(void) { static unsigned s; if (!s) s = now_ms() * 2654435761u + wall() | 1; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s >> 3; }
static void scambia(int a, int b) { static struct voce t; if (a == b) return; t = coda[a]; coda[a] = coda[b]; coda[b] = t; }
static void mescola(int on)                     // on: quello che si sente va in cima e gli altri a caso; off: tutti al posto di prima
{
    int i, j, k, o; casuale = on; segna(); if (!q_n) return;
    if (on) { for (i = 0; i < q_n; i++) coda[i].ord = i; if (q_i > 0) scambia(0, q_i); q_i = 0; for (i = q_n - 1; i > 1; i--) scambia(i, 1 + a_caso() % i); return; }
    o = coda[imax(0, q_i)].ord; for (i = 0; i < q_n; i++) { for (j = i, k = i + 1; k < q_n; k++) if (coda[k].ord < coda[j].ord) j = k; scambia(i, j); }
    for (q_i = i = 0; i < q_n; i++) { if (coda[i].ord == o) q_i = i; }
}
static void coda_scrivi(void)
{
    char b[60]; int n; q_sporca = 0; if (!scrivi_voci(SP_DIR "/coda.txt", coda, q_n)) return;
    n = snprintf(b, sizeof b, "1 %d %d %d %d %d\n", q_i, a_pos(), casuale, ripeti, a_durata); put_file(SP_DIR "/punto.txt", b, n);
}
static void coda_leggi(void)
{
    char b[60]; const char *s = b; int i; b[0] = 0; rdfile(SP_DIR "/punto.txt", b, sizeof b); q_n = leggi_voci(SP_DIR "/coda.txt", coda, NV); q_i = q_n ? 0 : -1; for (i = 0; i < q_n; i++) coda[i].ord = i;
    if (b[0] != '1' || b[1] != ' ' || !q_n) return;
    s = skip(s, 1); q_i = imax(0, imin(q_n - 1, atoi(s))); s = skip(s, 1); a_da = imax(0, atoi(s)); s = skip(s, 1); casuale = *s == '1'; s = skip(s, 1); ripeti = imax(0, imin(2, atoi(s))); s = skip(s, 1); a_durata = imax(0, atoi(s));
}

// ---------------------------------------------------------- la radio
static void radio_chiedi(const char *video, const char *lista, int parti)
{
    static char c[160]; rq_radio = ++sq; rd_parti = parti; strlcpy(rd_da, video, sizeof rd_da);
    snprintf(c, sizeof c, "R %d %s%s%s\n", rq_radio, video[0] ? video : "-", lista[0] ? " " : "", lista); s_cmd(c); if (!s_pid) { rq_radio = rd_parti = 0; say("Il programma di YouTube non parte"); }
}
static void radio_voce(const struct voce *v)
{
    int i, k = q_n; for (i = 0; i < q_n; i++) if (!strcmp(coda[i].id, v->id)) return;
    if (!accoda(v, 0) || !rd_parti) return;
    k = q_n - 1; rd_parti = 0; q_i = k; a_guasti = 0; a_parte(0);
}
static void radio_fine(const char *err) { if (rd_parti) { rd_parti = 0; a_pausa = 1; say(err[0] ? err : "La radio non ha trovato altro"); } a_inval(); }

// ---------------------------------------------------------- suonare
static void testo_chiedi(void)                  // solo quando lo si guarda
{
    static char c[400]; struct voce *v = ora(); if (!v || !al_testo || !op_testi || scr != S_SA || !strcmp(tx_id, v->id)) return;
    strlcpy(tx_id, v->id, sizeof tx_id); tx_n = tx_l = 0; tx_ora = -1; s_t.pos = s_t.max = 0; tx_st = 1; rq_testo = ++sq;
    snprintf(c, sizeof c, "T %d %d\t%s\t%s\n", rq_testo, a_durata / 1000, v->art, v->tit); s_cmd(c); if (!s_pid) tx_st = 2;
}
static void a_parte(int da)                     // il brano q_i, da questo punto
{
    struct voce *v = ora(); char c[40]; int alt = !cu; if (!v) return;
    a_io = 1; ap_hush(); a_io = 0;              // le altre app tacciono
    if (!da && LE[alt].pid && !LE[alt].fin && !strcmp(LE[alt].id, v->id)) { l_via(cu); cu = alt; l_cmd(cu, "P 0\n"); }
    else { l_via(alt); l_avvia(cu, v->id, da, 0); }
    a_ev = LE[cu].ev; a_pausa = 0; a_usato = 1; a_err[0] = 0; a_da = da; a_drag = -1; a_contato = sa_n = 0; a_durata = LE[cu].dur; if (!da) segna();
    if (!a_durata) { const char *s = v->dur; int d = 0, n = 0; for (; *s; s++) if (*s == ':') { d = (d + n) * 60; n = 0; } else if (*s >= '0' && *s <= '9') n = n * 10 + *s - '0'; else break; a_durata = (d + n) * 1000; }
    if (op_salta) { rq_salti = ++sq; snprintf(c, sizeof c, "S %d %s\n", rq_salti, v->id); s_cmd(c); }
    testo_chiedi(); a_inval();
}
static void a_suona(int i) { q_i = i; a_guasti = 0; a_parte(0); }
static void a_fermo(void) { a_da = a_pos(); l_via(0); l_via(1); a_pausa = 1; a_ferma = 0; }            // i programmi si chiudono, il punto resta
static void a_metti(int on)
{
    if (!ora() || (on == a_pausa && (on || a_va()))) return;
    if (!on && (!LE[cu].pid || LE[cu].fin)) { a_guasti = 0; a_parte(a_err[0] || a_da < a_durata - 1000 ? a_da : 0); return; }
    if (!on) { a_io = 1; ap_hush(); a_io = 0; }
    a_pausa = on; a_ferma = on ? now_ms() : 0; l_cmd(cu, on ? "P 1\n" : "P 0\n"); segna(); a_inval();
}
static void a_vai(int ms)
{
    char c[24]; ms = imax(0, imin(imax(0, a_durata - 500), ms)); if (!ora()) return;
    if (!LE[cu].pid || LE[cu].fin) { a_da = ms; a_barra(); return; }
    snprintf(c, sizeof c, "G %d\n", ms); l_cmd(cu, c); LE[cu].pos = ms; LE[cu].wait = 1; a_barra();
}
static void a_salta(int d)                      // il brano dopo o quello prima, chiesto col dito
{
    if (!ora()) return;
    if (d < 0) { if (a_pos() > 4000 || (!q_i && ripeti != 1)) { if (LE[cu].pid && !LE[cu].fin) a_vai(0); else a_parte(0); return; } a_suona(q_i ? q_i - 1 : q_n - 1); return; }
    if (q_i + 1 < q_n) a_suona(q_i + 1); else if (ripeti == 1) a_suona(0);
    else if (op_radio) { l_via(cu); a_da = 0; a_pausa = 0; if (rq_radio) rd_parti = 1; else radio_chiedi(ora()->id, "", 1); a_inval(); } else say("È l'ultimo brano della coda");
}
static void a_finito(void)                      // da solo: per la fine, o per un guasto
{
    int k; strlcpy(a_err, LE[cu].err, sizeof a_err); a_da = a_err[0] ? LE[cu].pos : 0; l_via(cu); a_guasti = a_err[0] ? a_guasti + 1 : 0;
    if (a_err[0]) say(a_err);
    if (tm_brano || a_guasti >= 3) { if (tm_brano) say("Il timer ha fermato la musica"); tm_brano = 0; a_fermo(); segna(); a_inval(); return; }
    k = prossimo(); if (a_err[0] && k == q_i) k = q_i + 1 < q_n ? q_i + 1 : -1;
    if (k >= 0) { q_i = k; a_parte(0); return; }
    if (op_radio && !a_err[0]) { a_pausa = 0; if (rq_radio) rd_parti = 1; else radio_chiedi(ora()->id, "", 1); } else a_fermo();
    a_inval();
}
static void salto_riga(const char *l) { int a = atoi(l), b = atoi(skip(l, 1)); if (sa_n < 16 && b > a + 500 && a >= 0) { SA[sa_n].da = a; SA[sa_n++].a = b; } }
static void l_riga(int i, char *s)
{
    struct lett *l = LE + i; int k, v = atoi(s + 2);
    switch (s[0]) {
    case 'P':
        l->pos = v; l->pt = t_ms; l->dur = atoi(skip(s + 2, 1)); if (i != cu) break;
        if (l->dur >= 1000 && a_durata != l->dur) { a_durata = l->dur; a_inval(); }
        if (!a_pausa && op_salta) for (k = 0; k < sa_n; k++) if (v >= SA[k].da && v < SA[k].a - 300) { if (l->dur && SA[k].a >= l->dur - 2000) { l->err[0] = 0; a_finito(); return; } a_vai(SA[k].a); SA[k].da = SA[k].a; break; }
        if (!a_contato && v - a_da > 5000) { a_contato = 1; a_guasti = 0; in_cima(&crono, ora(), 100); scrivi_file(&crono); }
        if (a_drag < 0) a_barra(); break;
    case 'L': if (l->wait != v) { l->wait = v; if (i == cu) a_barra(); } break;
    case 'E': strlcpy(l->err, s + 2, sizeof l->err); break;
    case 'F': l->fin = 1; l->wait = 0; if (i == cu) a_finito(); break;
    }
}
static void l_leggi(int i)
{
    struct lett *l = LE + i; int r, pid = l->pid; char *s, *e; if (l->ev < 0) return;
    if ((r = read(l->ev, l->b + l->n, sizeof l->b - 1 - l->n)) <= 0) {
        if (r) return;
        if (i != cu || l->fin) { l_via(i); return; }
        strcpy(l->err, "Il lettore si è fermato"); a_finito(); return;
    }
    l->n += r; l->b[l->n] = 0;
    for (s = l->b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; if (e > s) l_riga(i, s); if (l->pid != pid) return; }
    l->n -= s - l->b; memmove(l->b, s, l->n); if (l->n == (int)sizeof l->b - 1) l->n = 0;
}
static void a_tick(void)                        // anche a schermo spento
{
    int k, alt; l_leggi(cu); l_leggi(!cu); if (!a_va()) return;
    if (tm_a && now_ms() >= tm_a) { tm_a = 0; a_metti(1); if (!asleep) say("Il timer ha fermato la musica"); return; }
    if (a_durata < 1000 || LE[cu].wait || tm_brano) return;
    if (a_pos() > a_durata - 40000 && prossimo() < 0 && op_radio && !rq_radio && strcmp(rd_da, ora()->id)) radio_chiedi(ora()->id, "", 0);
    alt = !cu; if (a_pos() > a_durata - 25000 && (k = prossimo()) >= 0 && k != q_i && strcmp(LE[alt].id, coda[k].id)) l_avvia(alt, coda[k].id, 0, 1);
}

// ---------------------------------------------------------- il testo
static void testo_riga(char *l)
{
    char *t = strchr(l, '\t'); int n; if (!t || tx_n == NT) return;
    *t++ = 0; n = strlen(t); if (tx_l + n + 1 > (int)sizeof tx_b) return;
    TX[tx_n].ms = atoi(l); TX[tx_n].off = tx_l; strcpy(tx_b + tx_l, t); tx_l += n + 1; tx_n++;
}
