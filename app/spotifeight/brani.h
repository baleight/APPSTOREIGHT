// brani.h - i dati di SpotifEight: le voci (brani, album, artisti, playlist, generi), le pagine a scaffali, i file nei Documenti, il programma che
// chiede a YouTube Music ("yt brani", ../../youtube/musica.h) e le copertine, che prepara lui in un file condiviso.
#define SP_DIR DOCDIR "/SpotifEight"
#define SP_CART RUNDIR "/spe"                   // la cartella del programma, l'unica che vede (comune/gabbia.h)
#define SP_MINI SP_CART "/copertine"
#define YTBIN PROG("spotifeight", "yt")
#define NV 200                                  // voci in una pagina, e nella coda
#define NS 24                                   // scaffali
struct voce { char tipo, id[64], tit[130], art[100], aid[40], alb[100], bid[40], dur[10], nota[80], img[200], par[200]; int ord; };       // tipo: B brano, A album, R artista, P playlist, G genere, M playlist dell'iPad (id: il suo nome); ord: il posto prima di mescolare
struct scaf { char tit[90], id[64], par[200]; int da, n, x; };             // da, n: quali voci; x: quanto e' scorso di lato
enum { P_HOME, P_CLASS, P_USCITE, P_GENERI, P_CERCA, P_PAG, P_MIA, P_PREF, P_LISTE, P_ARTISTI, P_ALBUM, P_CRONO, P_SCEGLI };
struct pag {                                    // st: 0 mai chiesta, 1 si aspetta, 2 c'e', 3 si aspetta il seguito
    int tipo, sotto, n, ns, st, req, fissi; long quando; struct scroll s; char che, q[120], id[64], par[200], err[90];    // che: di P_PAG, il tipo della voce da cui viene; fissi: le voci nostre in cima (gli ascoltati di recente)
    char tit[130], sot[120], nota[100], img[200], radio[64], cont, segno[5000];
    struct scaf sc[NS]; struct voce v[NV];
};
static struct pag pg[9], ST[4];                 // le nove fisse (P_HOME, P_CLASS, P_USCITE, P_GENERI, P_PREF, P_LISTE, P_ARTISTI, P_ALBUM, P_CRONO); quelle aperte sopra
static const char fisse[9] = {P_HOME, P_CLASS, P_USCITE, P_GENERI, P_PREF, P_LISTE, P_ARTISTI, P_ALBUM, P_CRONO};
#define pref (pg[4])
#define liste (pg[5])
#define seguiti (pg[6])
#define salvati (pg[7])
#define crono (pg[8])
static int tab, sub[3], liv;                    // Home, Cerca, Libreria; quale delle sue pagine; quante aperte sopra
static struct pag *cur(void) { return liv ? &ST[liv-1] : tab == 0 ? pg + sub[0] : tab == 1 ? pg + 3 : pg + 4 + sub[2]; }
static int op_testi = 1, op_salta = 1, op_radio = 1;     // i testi da LRCLIB, il salto delle parti senza musica, la radio quando la coda finisce
static struct voce coda[NV]; static int q_n, q_i = -1;   // quello che si ascolta: la coda, e a che punto
static struct voce *ora(void) { return q_i >= 0 && q_i < q_n ? coda + q_i : 0; }

// ---------------------------------------------------------- i file: una voce per riga, coi campi separati da tabulazioni
static int voce_da(struct voce *v, char *l)
{
    char *f[11]; nw_fields(l, f, 11); if (!f[0][0] || f[0][1] || !strchr("BARPGM", f[0][0]) || !f[1][0] || !f[2][0] || strlen(f[1]) >= sizeof v->id) return 0;
    if (f[0][0] == 'B' && (strlen(f[1]) != 11 || strchr(f[1], ' ') || f[1][0] == '/')) return 0;
    memset(v, 0, sizeof *v); v->tipo = f[0][0]; strcpy(v->id, f[1]); strlcpy(v->tit, f[2], sizeof v->tit); strlcpy(v->art, f[3], sizeof v->art); if (strlen(f[4]) < sizeof v->aid) strcpy(v->aid, f[4]);
    strlcpy(v->alb, f[5], sizeof v->alb); if (strlen(f[6]) < sizeof v->bid) strcpy(v->bid, f[6]); strlcpy(v->dur, f[7], sizeof v->dur); strlcpy(v->nota, f[8], sizeof v->nota);
    if (strlen(f[9]) < sizeof v->img && !strncmp(f[9], "http", 4)) strcpy(v->img, f[9]); if (strlen(f[10]) < sizeof v->par) strcpy(v->par, f[10]);
    return 1;
}
static char fb_[NV * 700];
static int leggi_voci(const char *p, struct voce *v, int max)
{
    char *l, *e; int n = 0; fb_[0] = 0; rdfile(p, fb_, sizeof fb_);
    for (l = fb_; *l && n < max; l = e) { if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l); if (voce_da(v + n, l)) n++; }
    return n;
}
static int scrivi_voci(const char *p, const struct voce *v, int k)
{
    int i, n = 0; for (i = 0; i < k && n < (int)sizeof fb_ - 1100; i++, v++) n += snprintf(fb_ + n, sizeof fb_ - n, "%c\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n", v->tipo, v->id, v->tit, v->art, v->aid, v->alb, v->bid, v->dur, v->nota, v->img, v->par);
    mkdir(DOCDIR, 0755); mkdir(SP_DIR, 0755); if (!put_file(p, fb_, n)) return 1;
    say("Salvataggio non riuscito"); return 0;
}
static const char *file_di(const struct pag *p)
{
    static char b[200]; if (p->tipo == P_MIA) { snprintf(b, sizeof b, SP_DIR "/playlist/%s.txt", p->id); return b; }
    return p == &pref ? SP_DIR "/preferiti.txt" : p == &seguiti ? SP_DIR "/artisti.txt" : p == &salvati ? SP_DIR "/album.txt" : SP_DIR "/cronologia.txt";
}
static void uno_scaf(struct pag *p) { p->ns = 1; memset(p->sc, 0, sizeof p->sc[0]); p->sc[0].n = p->n; }
static void leggi_file(struct pag *p) { p->n = leggi_voci(file_di(p), p->v, NV); p->st = 2; uno_scaf(p); }
static void scrivi_file(struct pag *p) { uno_scaf(p); scrivi_voci(file_di(p), p->v, p->n); }
static int trova(const struct pag *p, const char *id) { int i; for (i = 0; i < p->n; i++) if (!strcmp(p->v[i].id, id)) return i; return -1; }
static void togli(struct pag *p, int i) { if (i < 0 || i >= p->n) return; memmove(p->v + i, p->v + i + 1, (p->n - i - 1) * sizeof *p->v); p->n--; uno_scaf(p); }
static void in_cima(struct pag *p, const struct voce *v, int max)
{
    static struct voce t; t = *v; togli(p, trova(p, v->id)); if (p->n >= max) p->n = max - 1;
    memmove(p->v + 1, p->v, p->n * sizeof *p->v); p->v[0] = t; p->n++; uno_scaf(p);
}
static int prima(const char *a, const char *b) { int x, y; do { x = *a++; y = *b++; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; } while (x && x == y); return (x & 255) < (y & 255); }       // in ordine alfabetico
static void leggi_liste(void)                   // le playlist dell'iPad: un file per una, il nome e' il titolo. La copertina e' quella del primo brano
{
    struct dirent de, *r; DIR *d; struct pag *p = &liste; int i, j, l; char b[260]; static struct voce t; static char riga[700]; p->n = 0; p->st = 2;
    if ((d = opendir(SP_DIR "/playlist"))) {
        while (p->n < 60 && !readdir_r(d, &de, &r) && r) {
            struct voce *v = p->v + p->n; if (de.d_name[0] == '.' || !is_ext(de.d_name, ".txt") || (l = strlen(de.d_name) - 4) >= (int)sizeof v->id) continue;
            memset(v, 0, sizeof *v); v->tipo = 'M'; memcpy(v->id, de.d_name, l); strcpy(v->tit, v->id); snprintf(b, sizeof b, SP_DIR "/playlist/%s", de.d_name);
            riga[0] = 0; rdfile(b, riga, sizeof riga); for (j = 0; riga[j] && riga[j] != '\n'; j++) ; riga[j] = 0; if (voce_da(&t, riga)) { strcpy(v->img, t.img); strcpy(v->par, t.id); }
            strcpy(v->nota, "Playlist dell'iPad"); p->n++;
        }
        closedir(d);
    }
    for (i = 1; i < p->n; i++) { t = p->v[i]; for (j = i; j > 0 && prima(t.tit, p->v[j-1].tit); j--) p->v[j] = p->v[j-1]; p->v[j] = t; }
    uno_scaf(p);
}
static void op_leggi(void) { char b[40]; const char *s = b; b[0] = 0; rdfile(SP_DIR "/opzioni.txt", b, sizeof b); if (b[0] == '1' && b[1] == ' ') { s = skip(s, 1); op_testi = *s == '1'; s = skip(s, 1); op_salta = *s == '1'; s = skip(s, 1); op_radio = *s == '1'; } }
static void op_scrivi(void) { char b[40]; int n = snprintf(b, sizeof b, "1 %d %d %d\n", op_testi, op_salta, op_radio); mkdir(DOCDIR, 0755); mkdir(SP_DIR, 0755); put_file(SP_DIR "/opzioni.txt", b, n); }

// ---------------------------------------------------------- il programma che parla con YouTube Music
static int s_pid, s_in = -1, s_ev = -1, sq = 1; static long s_via;            // sq: il numero dell'ultima richiesta; s_via: da quando si e' fuori dall'app
#define NM 48                                   // le copertine: quadrate da MQ, e in fondo una da MG (musica.h)
#define MQ 176
#define MG 448
static unsigned *mi_px; static struct { char k[200]; short st; int g; long t; } MI[NM + 1]; static int mi_g, mi_due;       // st: 1 chiesta, 2 c'e', 3 non c'e'
static void s_close(void) { if (s_in >= 0) close(s_in); if (s_ev >= 0) close(s_ev); s_in = s_ev = -1; s_pid = 0; }
#define MI_TOT ((NM * MQ * MQ + MG * MG) * 4)
static void s_libera(void)
{
    if (s_pid) kill(s_pid, SIGTERM);
    s_close(); memset(MI, 0, sizeof MI);
    if (mi_px) { my_syscall2(__NR_munmap, mi_px, MI_TOT); mi_px = 0; unlink(SP_MINI); }
}
static int rq_radio, rq_sug, rq_testo, rq_salti;         // le richieste che non sono pagine
static void ogni_attesa(int guasto)             // quello che si aspettava non arriva piu'
{
    int i; struct pag *p; rq_radio = rq_sug = rq_testo = rq_salti = 0;
    for (i = 0; i < 13; i++) { p = i < 9 ? pg + i : ST + i - 9; if (p->st & 1) { p->st = p->n > p->fissi || guasto ? 2 : 0; if (guasto && p->n == p->fissi) strcpy(p->err, "Il programma di YouTube si è fermato"); } }
}
static void s_ferma(void) { s_libera(); ogni_attesa(0); }
static int s_avvia(void)
{
    static char *av[] = {(char *)YTBIN, (char *)"brani", 0}, *ev[] = {(char *)"YT_MINI=" SP_MINI, (char *)"GABBIA=radio", 0}; int fd; long p;
    if (s_pid) return 1;
    s_libera(); if (!exists(YTBIN)) return 0;
    gb_cart(SP_CART, GB_RADIO, 1); if ((fd = gb_apri(SP_MINI, GB_RADIO)) < 0) return 0;
    if (!my_syscall2(__NR_ftruncate, fd, MI_TOT)) { p = my_syscall6(__NR_mmap2, 0, MI_TOT, PROT_READ, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) mi_px = (unsigned *)p; }
    close(fd); if (!mi_px || !(s_pid = spawn(av, ev, RUNDIR "/spe.log", &s_in, &s_ev))) return 0;
    my_syscall3(__NR_fcntl, s_in, F_SETFL, 0); mi_due = 1; return 1;           // le richieste devono arrivare intere
}
static void s_cmd(const char *s) { if (s_avvia()) write(s_in, s, strlen(s)); }

// ---------------------------------------------------------- le copertine: il nome di una e' il suo indirizzo, cosi' i brani di un album ne hanno una sola
static const char *mi_nome(const struct voce *v) { return v->img[0] ? v->img : v->tipo == 'M' ? v->par : v->tipo == 'B' ? v->id : ""; }
static int mi_trova(const char *k) { int i; if (k[0]) for (i = 0; i < NM; i++) if (MI[i].st && !strcmp(MI[i].k, k)) return i; return -1; }
static const unsigned *mi_di(const char *k) { int i = mi_trova(k); return i >= 0 && MI[i].st == 2 && mi_px ? mi_px + i * MQ * MQ : 0; }
static void mi_url(char *o, int n, const char *k, int q)
{
    if (strncmp(k, "http", 4)) snprintf(o, n, "https://i.ytimg.com/vi/%s/%sdefault.jpg", k, q > MQ ? "hq" : "mq");
    else if (strstr(k, "googleusercontent.com/") || strstr(k, "ggpht.com/")) snprintf(o, n, "%s=w%d-h%d-p-l90-rj", k, q, q);
    else strlcpy(o, k, n);
}
static void mi_manda(int i, const char *k, int q)
{ static char c[400], u[260]; strlcpy(MI[i].k, k, sizeof MI[i].k); MI[i].st = 1; MI[i].t = t_ms; MI[i].g = ++mi_g; mi_url(u, sizeof u, k, q); snprintf(c, sizeof c, "M %d %d %d %d %s\n", i, mi_g, q, q, u); s_cmd(c); }
static void mi_vuole(const char *k)             // fa in modo che ci sia, al posto di quella che non serve da piu' tempo
{
    int i = mi_trova(k), j; if (!k[0]) return;
    if (i >= 0) { MI[i].t = t_ms; return; }
    for (i = j = 0; j < NM; j++) { if (!MI[j].st) { i = j; break; } if (MI[j].t < MI[i].t) i = j; }
    if (!(MI[i].st && MI[i].t == t_ms)) mi_manda(i, k, MQ);
}
static void mi_vuole_g(const char *k) { if (k[0] && (!MI[NM].st || strcmp(MI[NM].k, k))) mi_manda(NM, k, MG); }
static const unsigned *mi_grande(const char *k) { return MI[NM].st == 2 && mi_px && !strcmp(MI[NM].k, k) ? mi_px + NM * MQ * MQ : 0; }
static void mi_disegna(const unsigned *m, int l, int x, int y, int q)          // la copertina larga l, in un quadrato q: uguale, piu' piccola (la media di quattro punti) o piu' grande (sfumata)
{
    int i, j, x0 = imax(0, cx0 - x), x1 = imin(q, cx1 - x), f = ((l - 1) << 8) / q;
    for (j = imax(0, cy0 - y); j < imin(q, cy1 - y); j++) {
        unsigned *d = bb + (y + j) * W + x; const unsigned *a, *b; int v;
        if (q == l) { if (x1 > x0) cpy32(d + x0, m + j * l + x0, x1 - x0); continue; }
        a = m + (j * f >> 8) * l; b = a + l; v = q < l ? 128 : j * f & 255;
        for (i = x0; i < x1; i++) { int k = i * f >> 8, u = q < l ? 128 : i * f & 255; d[i] = mix(mix(a[k], a[k+1], u), mix(b[k], b[k+1], u), v); }
    }
}

// ---------------------------------------------------------- le richieste
static void pag_inval(void) { mi_due = 1; if (scr == S_SP) inval_all(); }
static int rapida(void) { return iabs(cur()->s.v) > 2600; }
static struct pag *q_pag; static int accoda(const struct voce *v, int dopo); static void recenti(struct pag *p);
static void pag_carica(struct pag *p)           // da capo
{
    static char c[400]; int i;
    if (p->tipo >= P_MIA) { if (p == &liste) leggi_liste(); else if (p->tipo == P_MIA) leggi_file(p); p->st = 2; pag_inval(); return; }          // sono nei Documenti
    if (q_pag == p) q_pag = 0;
    p->n = p->ns = p->fissi = p->s.pos = p->s.v = 0; p->st = 1; if (p->tipo == P_HOME) recenti(p);
    p->err[0] = p->cont = 0; p->req = ++sq; p->quando = t_ms;
    if (!s_avvia()) { p->st = 2; strcpy(p->err, "Il programma di YouTube non parte"); pag_inval(); return; }
    switch (p->tipo) {
    case P_HOME: snprintf(c, sizeof c, "H %d\n", p->req); break;
    case P_CLASS: snprintf(c, sizeof c, "K %d\n", p->req); break;
    case P_USCITE: snprintf(c, sizeof c, "N %d\n", p->req); break;
    case P_GENERI: snprintf(c, sizeof c, "G %d\n", p->req); break;
    case P_CERCA: snprintf(c, sizeof c, "C %d %c %s\n", p->req, "tbarpv"[p->sotto], p->q); break;
    default: i = snprintf(c, sizeof c, "B %d %s", p->req, p->id); snprintf(c + i, sizeof c - i, "%s%s\n", p->par[0] ? " " : "", p->par);
    }
    s_cmd(c); pag_inval();
}
static void pag_altre(struct pag *p, int forza) // il seguito, quando si arriva vicino al fondo, o quando la coda lo aspetta
{
    static char c[5100];
    if (p->st != 2 || !p->cont || !p->n || p->n >= NV - 5 || p->ns >= NS - 1 || (!forza && p->s.pos < p->s.max - 800)) return;
    p->st = 3; p->req = ++sq; snprintf(c, sizeof c, "A %d %c %s\n", p->req, p->cont, p->segno); p->cont = 0; s_cmd(c);
}
static void in_pagina(struct pag *p, const struct voce *v)
{
    if (p->n == NV) return;
    if (!p->ns) { p->ns = 1; memset(p->sc, 0, sizeof p->sc[0]); }
    p->v[p->n++] = *v; p->sc[p->ns-1].n++; if (p == q_pag && v->tipo == 'B') accoda(v, 0);
}
static void sug_riga(char *l); static void testo_riga(char *l); static void testo_fine(void); static void salto_riga(const char *l); static void radio_voce(const struct voce *v); static void radio_fine(const char *err); static void mi_arrivata(int i);
static void s_riga(char *l)
{
    int n = atoi(l + 2), i; struct pag *p = 0; char *a = strchr(l + 2, strchr("kefs", l[0]) ? ' ' : '\t'), *f[5]; static struct voce v;
    a = a ? a + 1 : l + strlen(l); if (!l[0] || l[1] != ' ') return;
    if (strchr("hvckfe", l[0])) for (i = 0; i < 13; i++) { struct pag *q = i < 9 ? pg + i : ST + i - 9; if ((q->st & 1) && q->req == n) p = q; }
    switch (l[0]) {
    case 'm': case 'q': if (n >= 0 && n <= NM && MI[n].st == 1 && MI[n].g == atoi(skip(l + 2, 1))) { MI[n].st = l[0] == 'm' ? 2 : 3; mi_arrivata(n); } break;
    case 'u': if (n == rq_sug) sug_riga(a); break;
    case 't': if (n && n == rq_testo) testo_riga(a); break;
    case 's': if (n && n == rq_salti) salto_riga(a); break;
    case 'h':
        if (!p) break;
        nw_fields(a, f, 3); if (p->ns && !p->sc[p->ns-1].n) p->ns--;                      // quello di prima era vuoto
        if (p->ns == NS) break;
        memset(p->sc + p->ns, 0, sizeof p->sc[0]); strlcpy(p->sc[p->ns].tit, f[0], sizeof p->sc[0].tit); p->sc[p->ns].da = p->n;
        if (strlen(f[1]) < sizeof p->sc[0].id && strlen(f[2]) < sizeof p->sc[0].par) { strcpy(p->sc[p->ns].id, f[1]); strcpy(p->sc[p->ns].par, f[2]); } p->ns++; break;
    case 'v':
        if (!voce_da(&v, a)) break;
        if (n && n == rq_radio) { radio_voce(&v); break; }
        if (p) in_pagina(p, &v);
        break;
    case 'c':
        if (!p || p->tipo != P_PAG) break;
        nw_fields(a, f, 5); if (f[0][0]) strlcpy(p->tit, f[0], sizeof p->tit); strlcpy(p->sot, f[1], sizeof p->sot); strlcpy(p->nota, f[2], sizeof p->nota); if (f[3][0] && strlen(f[3]) < sizeof p->img) strcpy(p->img, f[3]); if (strlen(f[4]) < sizeof p->radio) strcpy(p->radio, f[4]); break;
    case 'k': if (p && a[0] && a[1] == ' ' && strlen(a + 2) < sizeof p->segno) { p->cont = a[0]; strcpy(p->segno, a + 2); } break;
    case 'e': case 'f':
        if (n && n == rq_radio) { rq_radio = 0; radio_fine(l[0] == 'e' ? a : ""); break; }
        if (n && n == rq_testo) { rq_testo = 0; testo_fine(); break; }
        if (n && n == rq_salti) { rq_salti = 0; break; }
        if (!p) break;
        if (l[0] == 'e' && p->n == p->fissi) strlcpy(p->err, a, sizeof p->err);
        if (p->ns && !p->sc[p->ns-1].n) p->ns--;
        if (p->tipo == P_PAG) for (i = 0; i < p->n; i++) if (p->v[i].tipo == 'B') {        // in un album i brani non dicono di chi sono, ne' che copertina hanno
            if (p->che == 'A' && p->sc[0].n > i) { if (!p->v[i].img[0]) strcpy(p->v[i].img, p->img); if (!p->v[i].alb[0]) { strlcpy(p->v[i].alb, p->tit, sizeof p->v[i].alb); if (strlen(p->id) < sizeof p->v[i].bid) strcpy(p->v[i].bid, p->id); } }
            if (!p->v[i].art[0]) { strlcpy(p->v[i].art, p->che == 'R' ? p->tit : p->sot, sizeof p->v[i].art); if (p->che == 'R' && strlen(p->id) < sizeof p->v[i].aid) strcpy(p->v[i].aid, p->id); } }
        p->st = 2; if (p == q_pag) { if (p->cont && l[0] == 'f') pag_altre(p, 1); else q_pag = 0; }
        pag_inval(); break;
    }
}
static void s_tick(void)
{
    static char b[16384]; static int n, own; int r; char *s, *e;
    if (s_ev < 0) { n = 0; return; }
    if (own != s_pid) { own = s_pid; n = 0; }
    while (s_ev >= 0 && (r = read(s_ev, b + n, sizeof b - 1 - n)) > 0) {
        n += r; b[n] = 0;
        for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; if (e > s) s_riga(s); }
        n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
    }
}
static void s_morto(int pid) { if (!pid || pid != s_pid) return; s_tick(); s_libera(); ogni_attesa(1); pag_inval(); }       // si e' chiuso da solo
