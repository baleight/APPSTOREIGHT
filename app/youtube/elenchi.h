// elenchi.h - quello che si vede nell'app fuori dal filmato: le voci (video, canali, playlist), le pagine che le contengono, il programma che le
// chiede a YouTube ("yt servizio", ../../youtube/elenco.h) e le miniature, che prepara lui in un file condiviso.
#include "comune/google.h"
#define YT_DIR DOCDIR "/YouTube"
#define NV 120                                  // voci in una pagina
struct voce { char tipo, id[64], tit[160], can[64], cid[28], dur[16], vis[40], qua[32], img[180]; int pos; };      // tipo: V video, S short, C canale, P playlist; pos: quanto se n'e' visto, in millesimi; -1 = un canale che viene dall'account Google
enum { P_ESPLORA, P_NOVITA, P_CANALI, P_CRONO, P_SALVATI, P_CERCA, P_CANALE, P_LISTA, P_CORR };
struct pag {                                    // st: 0 mai chiesta, 1 si aspetta, 2 c'e', 3 si aspetta il seguito
    int tipo, sotto, n, st, req, nreq, arr; long quando; struct scroll s;      // req, nreq: i numeri delle richieste, arr: quante hanno risposto
    char tit[100], id[64], q[120], isc[60], img[180], err[96], cont, segno[5000]; struct voce v[NV];
};
static struct pag esp, nov, can, cro, sal, ST[3], corr;       // ST: quelle aperte sopra, una dall'altra. Il tipo lo mette start_: coi valori qui il modulo peserebbe mezzo MB in piu'
static int tab, sub1, sub2, liv;                // la parte dell'app; Iscrizioni: novita' o canali; Raccolta: cronologia o salvati; quante in ST
static struct pag *cur(void) { return liv ? &ST[liv-1] : tab == 0 ? &esp : tab == 1 ? sub1 ? &can : &nov : sub2 ? &sal : &cro; }

// ---------------------------------------------------------- i file: una voce per riga, coi campi separati da tabulazioni
static int voce_da(struct voce *v, char *l)
{
    char *f[10]; nw_fields(l, f, 10); if (!f[0][0] || !f[1][0]) return 0;
    memset(v, 0, sizeof *v); v->tipo = f[0][0]; strlcpy(v->id, f[1], sizeof v->id); strlcpy(v->tit, f[2], sizeof v->tit); strlcpy(v->can, f[3], sizeof v->can); strlcpy(v->cid, f[4], sizeof v->cid);
    strlcpy(v->dur, f[5], sizeof v->dur); strlcpy(v->vis, f[6], sizeof v->vis); strlcpy(v->qua, f[7], sizeof v->qua); if (strlen(f[8]) < sizeof v->img) strcpy(v->img, f[8]); v->pos = imax(0, atoi(f[9]));
    return 1;
}
static const char *file_di(const struct pag *p) { return p == &cro ? YT_DIR "/cronologia.txt" : p == &sal ? YT_DIR "/salvati.txt" : YT_DIR "/iscrizioni.txt"; }
static char fb_[NV * 400];
static void leggi_file(struct pag *p)
{
    char *l, *e; p->n = 0; p->st = 2;
    fb_[0] = 0; rdfile(file_di(p), fb_, sizeof fb_);
    for (l = fb_; *l && p->n < NV; l = e) { if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l); if (voce_da(p->v + p->n, l)) p->n++; }
}
static int in_testo(const struct pag *p, int tutte)            // in fb_; tutte: anche i canali che vengono dall'account Google
{
    int i, n = 0;
    for (i = 0; i < p->n && n < (int)sizeof fb_ - 700; i++) { const struct voce *v = p->v + i; if (v->pos >= 0 || tutte) n += snprintf(fb_ + n, sizeof fb_ - n, "%c\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%d\n", v->tipo, v->id, v->tit, v->can, v->cid, v->dur, v->vis, p == &cro || p == &sal ? "" : v->qua, v->img, imax(0, v->pos)); }
    return n;
}
static void scrivi_file(const struct pag *p) { int n = in_testo(p, 0); mkdir(DOCDIR, 0755); mkdir(YT_DIR, 0755); if (put_file(file_di(p), fb_, n)) say("Salvataggio non riuscito"); }
static int trova(const struct pag *p, const char *id) { int i; for (i = 0; i < p->n; i++) if (!strcmp(p->v[i].id, id)) return i; return -1; }
static void togli(struct pag *p, int i) { if (i < 0 || i >= p->n) return; memmove(p->v + i, p->v + i + 1, (p->n - i - 1) * sizeof *p->v); p->n--; }
static void in_cima(struct pag *p, const struct voce *v)
{
    static struct voce t; int i = trova(p, v->id); t = *v; if (i >= 0) togli(p, i);
    if (p->n == NV) p->n--;
    memmove(p->v + 1, p->v, p->n * sizeof *p->v); p->v[0] = t; p->n++;
}
// I canali seguiti: quelli dell'iPad, e dopo quelli dell'account Google, se in AppStorEight ce n'e' uno e si e' scelto anche YouTube. Di quelli il sistema
// scarica l'elenco una volta al giorno (comune/google.h): qui si leggono soltanto, non finiscono nei Documenti e non si tolgono.
static long can_v;
static int can_dove(const char *cid) { return cid[0] ? trova(&can, cid) : -1; }
static int di_google(const char *cid) { int i = can_dove(cid); return i >= 0 && can.v[i].pos < 0; }
static void can_leggi(void)
{
    char *l, *e, *f[3]; struct voce *v; leggi_file(&can); fb_[0] = 0; rdfile(GL_DIR "/iscrizioni.txt", fb_, sizeof fb_);
    for (l = fb_; can.n < NV && (e = strchr(l, '\n')); l = e + 1) {
        *e = 0; nw_fields(l, f, 3); if (strlen(f[0]) != 24 || trova(&can, f[0]) >= 0) continue;
        v = can.v + can.n++; memset(v, 0, sizeof *v); v->tipo = 'C'; v->pos = -1; strcpy(v->id, f[0]); strcpy(v->cid, f[0]); strlcpy(v->tit, f[1], sizeof v->tit); if (strlen(f[2]) < sizeof v->img) strcpy(v->img, f[2]);
    }
}
// Quelle di YouTube si portano qui anche senza collegare niente: Google Takeout ne da' l'elenco in un file, "UC...,indirizzo,titolo" una per riga, che si chiama
// in un modo diverso in ogni lingua. Messo nei Documenti, si aggiunge alle nostre la prima volta che si apre l'app.
#define CSV_FATTO "iscrizioni importate.csv"
static int csv_c_e(char *p, int max)
{
    static const char *const dove[] = {DOCDIR, YT_DIR}; struct dirent de, *r; DIR *d; char b[700], *l; int i, si = 0;
    for (i = 0; i < 2 && !si; i++) if ((d = opendir(dove[i]))) {
        while (!si && !readdir_r(d, &de, &r) && r) {
            if (de.d_name[0] == '.' || !is_ext(de.d_name, ".csv") || !strcmp(de.d_name, CSV_FATTO) || snprintf(p, max, "%s/%s", dove[i], de.d_name) >= max) continue;
            b[0] = 0; rdfile(p, b, sizeof b); l = strchr(b, '\n'); si = l && !strncmp(l + 1, "UC", 2) && strlen(l) > 40 && l[25] == ',' && !strncmp(l + 26, "http", 4);
        }
        closedir(d);
    }
    return si;
}
static int can_csv(void)
{
    static char nome[420]; char *l, *e, *t, *o; struct voce *v; int q, n = 0, piu = 0; static char m[90];
    if (!csv_c_e(nome, sizeof nome)) return 0;
    leggi_file(&can); fb_[0] = 0; rdfile(nome, fb_, sizeof fb_);
    for (l = fb_; *l; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        if (!strncmp(l, "\xEF\xBB\xBF", 3)) l += 3;
        if (strncmp(l, "UC", 2) || !(t = strchr(l, ',')) || t - l != 24) continue;
        *t++ = 0; if (trova(&can, l) >= 0) continue;
        if (can.n == NV) { piu = 1; break; }
        t = (t = strchr(t, ',')) ? t + 1 : (char *)""; v = can.v + can.n++; n++; memset(v, 0, sizeof *v); v->tipo = 'C'; strcpy(v->id, l); strcpy(v->cid, l);
        q = *t == '"'; t += q;                  // fra virgolette, dove una virgoletta si scrive doppia
        for (o = v->tit; *t && *t != '\r' && o < v->tit + sizeof v->tit - 1; t++) { if (q && *t == '"' && *++t != '"') break; *o++ = *t == '\t' ? ' ' : *t; }
        if (!v->tit[0]) strcpy(v->tit, "Senza nome");
    }
    scrivi_file(&can); my_syscall2(__NR_rename, nome, YT_DIR "/" CSV_FATTO);
    if (piu) snprintf(m, sizeof m, "Aggiunte %d iscrizioni: di più non ci stanno", n); else if (n == 1) strcpy(m, "Aggiunta un'iscrizione dal file"); else if (n) snprintf(m, sizeof m, "Aggiunte %d iscrizioni dal file", n); else strcpy(m, "Nel file non c'erano iscrizioni nuove");
    say(m); return 1;
}
static unsigned can_somma(void) { unsigned k = 7; int i; const char *s; for (i = 0; i < can.n; i++) for (s = can.v[i].id; *s; s++) k = k * 31 + (unsigned char)*s; return k; }
static int can_dai(void)                        // l'elenco intero al programma, per le novita'. 0 = fatto
{ int n = in_testo(&can, 1), f = gb_apri(YT_CART "/iscrizioni.txt", GB_RADIO), r; if (f < 0) return -1; r = write(f, fb_, n); close(f); return r != n; }
static int mostra_di(const struct voce *v)      // quanto se n'e' visto: lo sa la cronologia
{ int i; if (v->tipo == 'C' || v->tipo == 'P') return 0; i = trova(&cro, v->id); return i < 0 ? 0 : cro.v[i].pos; }

// ---------------------------------------------------------- il programma che parla con YouTube
static int s_pid, s_in = -1, s_ev = -1, sq = 1, s_nuovo; static long s_via;           // sq: il numero dell'ultima richiesta; s_nuovo: le miniature sono da rifare; s_via: da quando si e' fuori dall'app
#define NM 24                                   // caselle delle miniature, larghe MW: come in elenco.h
#define MW 360
#define MH 204
static unsigned *mi_px; static struct { char k[64]; short w, h, st; int g; long t; } MI[NM]; static int mi_g, mi_due;      // st: 1 chiesta, 2 c'e', 3 non c'e'; g: il numero dato alla richiesta
static void s_close(void) { if (s_in >= 0) close(s_in); if (s_ev >= 0) close(s_ev); s_in = s_ev = -1; s_pid = 0; }
static void s_libera(void)
{
    if (s_pid) kill(s_pid, SIGTERM);
    s_close(); memset(MI, 0, sizeof MI);
    if (mi_px) { my_syscall2(__NR_munmap, mi_px, NM * MW * MH * 4); mi_px = 0; unlink(YT_MINI); }
}
static void s_ferma(void)                       // quello che si aspettava non arriva piu': tornando si chiede di nuovo
{
    struct pag *t[] = {&esp, &nov, &corr, ST, ST + 1, ST + 2}; int i;
    s_libera(); for (i = 0; i < 6; i++) if (t[i]->st & 1) t[i]->st = t[i]->n ? 2 : 0;
}
static int s_avvia(void)
{
    static char *av[] = {(char *)YTBIN, (char *)"servizio", 0}, *ev[] = {(char *)"YT_MINI=" YT_MINI, (char *)"GABBIA=radio", 0}; int fd; long p;
    if (s_pid) return 1;
    s_libera(); if (!exists(YTBIN)) return 0;
    gb_cart(YT_CART, GB_RADIO, 1); if ((fd = gb_apri(YT_MINI, GB_RADIO)) < 0) return 0;
    if (!my_syscall2(__NR_ftruncate, fd, NM * MW * MH * 4)) { p = my_syscall6(__NR_mmap2, 0, NM * MW * MH * 4, PROT_READ, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) mi_px = (unsigned *)p; }
    close(fd); if (!mi_px || !(s_pid = spawn(av, ev, RUNDIR "/yt.log", &s_in, &s_ev))) return 0;
    my_syscall3(__NR_fcntl, s_in, F_SETFL, 0); mi_due = 1; return 1;           // le richieste devono arrivare intere
}
static void s_cmd(const char *s) { if (s_avvia()) write(s_in, s, strlen(s)); }

// ---------------------------------------------------------- le miniature
static int mi_url(char *o, int n, const struct voce *v, int w)
{
    if (v->tipo == 'V' || v->tipo == 'S') { snprintf(o, n, "https://i.ytimg.com/vi/%s/%sdefault.jpg", v->id, w > 320 ? "hq" : "mq"); return 1; }
    strlcpy(o, v->img, n); return v->img[0] != 0;
}
static int mi_trova(const char *id, int w) { int i; for (i = 0; i < NM; i++) if (MI[i].st && MI[i].w == w && !strcmp(MI[i].k, id)) return i; return -1; }
static const unsigned *mi_di(const char *id, int w) { int i = mi_trova(id, w); return i >= 0 && MI[i].st == 2 && mi_px ? mi_px + i * MW * MH : 0; }
static void mi_vuole(const struct voce *v, int w, int h)       // fa in modo che ci sia, al posto di quella che non serve da piu' tempo
{
    static char c[400], u[260]; int i = mi_trova(v->id, w), k;
    if (i >= 0) { MI[i].t = t_ms; return; }
    for (i = k = 0; k < NM; k++) { if (!MI[k].st) { i = k; break; } if (MI[k].t < MI[i].t) i = k; }
    if ((MI[i].st && MI[i].t == t_ms) || !mi_url(u, sizeof u, v, w)) return;
    strlcpy(MI[i].k, v->id, sizeof MI[i].k); MI[i].w = w; MI[i].h = h; MI[i].st = 1; MI[i].t = t_ms; MI[i].g = ++mi_g;
    snprintf(c, sizeof c, "M %d %d %d %d %s\n", i, mi_g, w, h, u); s_cmd(c);
}
static void mi_copia(const unsigned *m, int x, int y, int w, int h)
{ int j, a = imax(cx0, x), b = imin(cx1, x + w); if (b > a) for (j = imax(0, cy0 - y); j < imin(h, cy1 - y); j++) cpy32(bb + (y + j) * W + a, m + j * MW + a - x, b - a); }
static void mi_grande(const unsigned *m, int sw, int sh, int x, int y, int w, int h)           // allargata, al posto del filmato che deve ancora arrivare
{
    int i, j, x0 = imax(0, cx0 - x), x1 = imin(w, cx1 - x), fx = ((sw - 1) << 8) / imax(1, w), fy = ((sh - 1) << 8) / imax(1, h);
    for (j = imax(0, cy0 - y); j < imin(h, cy1 - y); j++) {
        const unsigned *a = m + (j * fy >> 8) * MW, *b = a + MW; unsigned *d = bb + (y + j) * W + x; int v = j * fy & 255, u = x0 * fx;
        for (i = x0; i < x1; i++, u += fx) { int k = u >> 8, f = u & 255; d[i] = mix(mix(a[k], a[k+1], f), mix(b[k], b[k+1], f), v); }
    }
}
static void tondo(int x, int y, int d, unsigned c)             // di un quadrato resta il cerchio: fuori il colore c
{
    int i, j, r = d * 2, k = r * r;             // in quarti di pixel, dal centro
    for (j = imax(0, cy0 - y); j < imin(d, cy1 - y); j++) for (i = imax(0, cx0 - x); i < imin(d, cx1 - x); i++) {
        int a = i * 4 + 2 - r, b = j * 4 + 2 - r, q = a * a + b * b - k;        // quanto si e' fuori: q / (2 r) quarti di pixel
        if (q > -4 * r) { q = imin(256, 128 + q * 256 / (8 * r)); if (q > 0) { unsigned *p = bb + (y + j) * W + x + i; *p = mix(*p, c, q); } }
    }
}

// ---------------------------------------------------------- le richieste
static const struct { const char *nome, *q; } TEMI[] = {{"Consigliati", 0}, {"Per te", 0}, {"Musica", "r musica italiana"}, {"Notizie", "g notizie di oggi telegiornale"}, {"Sport", "g calcio serie a highlights"}, {"Cucina", "m ricette facili"},
    {"Scienza", "r scienza spiegata"}, {"Documentari", "l documentario italiano"}, {"Giochi", "r gameplay italiano"}, {"Viaggi", "r viaggio vlog italiano"}, {"Fai da te", "r fai da te casa"}, {"Film", "r trailer italiano ufficiale"}};
#define NTEMI ((int)(sizeof TEMI / sizeof *TEMI))
static const struct { const char *nome; char f; } FILTRI[] = {{"Tutto", 't'}, {"Video", 'v'}, {"Canali", 'c'}, {"Playlist", 'p'}, {"Lunghi", 'l'}, {"Oggi", 'g'}};
static void pag_inval(void) { mi_due = 1; if (scr == S_YT || scr == S_YV) inval_all(); }
static void pag_carica(struct pag *p)           // da capo
{
    static char c[400]; int i, k;
    if (p == &can || p == &cro || p == &sal) { p->st = 2; pag_inval(); return; }        // sono nei Documenti
    p->n = p->arr = p->s.pos = p->s.v = 0; p->st = 1; p->err[0] = p->cont = 0; p->req = ++sq; p->nreq = 1; p->quando = t_ms; c[0] = 0;
    if (!s_avvia()) { p->st = 2; strcpy(p->err, "Il programma di YouTube non parte"); pag_inval(); return; }
    switch (p->tipo) {
    case P_ESPLORA:
        if (p->sotto == 1) {                    // quello che YouTube mostra accanto agli ultimi video visti
            for (i = k = 0; i < cro.n && k < 4; i++) if (cro.v[i].tipo == 'V') { snprintf(c, sizeof c, "D %d %s\n", p->req + k++, cro.v[i].id); s_cmd(c); }
            p->nreq = k; sq += imax(0, k - 1); if (!k) p->st = 2; pag_inval(); return;
        }
        if (TEMI[p->sotto].q) snprintf(c, sizeof c, "C %d %s\n", p->req, TEMI[p->sotto].q); else snprintf(c, sizeof c, "H %d\n", p->req);
        break;
    case P_NOVITA: if (!can.n) { p->st = 2; pag_inval(); return; } if (can_dai()) { p->st = 2; strcpy(p->err, "Il programma di YouTube non parte"); pag_inval(); return; } snprintf(c, sizeof c, "F %d " YT_CART "/iscrizioni.txt\n", p->req); break;
    case P_CERCA: snprintf(c, sizeof c, "C %d %c %s\n", p->req, FILTRI[p->sotto].f, p->q); break;
    case P_CANALE: snprintf(c, sizeof c, "I %d %s\n", p->req, p->id); break;
    case P_LISTA: snprintf(c, sizeof c, "P %d %s\n", p->req, p->id); break;
    case P_CORR: snprintf(c, sizeof c, "D %d %s\n", p->req, p->id); break;
    }
    s_cmd(c); pag_inval();
}
static void pag_altre(struct pag *p)            // il seguito, quando si arriva vicino al fondo
{
    static char c[5100];
    if (p->st != 2 || !p->cont || !p->n || p->n >= NV - 10 || p->s.pos < p->s.max - 700) return;
    p->st = 3; p->req = ++sq; p->nreq = 1; p->arr = 0; snprintf(c, sizeof c, "A %d %c %s\n", p->req, p->cont, p->segno); p->cont = 0; s_cmd(c);
}
static struct pag *di_chi(int n)                // la pagina che aveva fatto la richiesta n; 0: nessuna, non serve piu'
{
    struct pag *t[] = {&esp, &nov, &corr, ST, ST + 1, ST + 2}; int i;
    for (i = 0; i < 6; i++) if ((t[i]->st & 1) && n >= t[i]->req && n < t[i]->req + t[i]->nreq) return t[i];
    return 0;
}
static void in_ordine(struct pag *p)            // "Per te": le voci delle varie richieste una per parte (qua: il posto in cui erano)
{
    static struct voce t; int i, j;
    for (i = 1; i < p->n; i++) { t = p->v[i]; for (j = i; j > 0 && p->v[j-1].pos > t.pos; j--) p->v[j] = p->v[j-1]; p->v[j] = t; }
    for (i = 0; i < p->n; i++) p->v[i].pos = 0;
}
static void vd_riga(int n, char tipo, char *l); // visore.h: i dettagli del filmato
static void sug_riga(int n, char *l);           // youtube.c: i suggerimenti
static void mi_arrivata(int i);
static void s_riga(char *l)
{
    int n = atoi(l + 2); struct pag *p = strchr("vcdDkfe", l[0]) ? di_chi(n) : 0; char *a = strchr(l + 2, l[0] == 'k' || l[0] == 'e' || l[0] == 'f' ? ' ' : '\t'), *f[4]; static struct voce v;
    a = a ? a + 1 : l + strlen(l);
    switch (l[0]) {
    case 'm': case 'q': if (n >= 0 && n < NM && MI[n].st == 1 && MI[n].g == atoi(skip(l + 2, 1))) { MI[n].st = l[0] == 'm' ? 2 : 3; mi_arrivata(n); } break;
    case 'u': sug_riga(n, a); break;
    case 'd': case 'D': if (p == &corr) vd_riga(n, l[0], a); break;
    case 'c': if (!p || p->tipo != P_CANALE) break; nw_fields(a, f, 4); if (f[0][0]) strlcpy(p->tit, f[0], sizeof p->tit); strlcpy(p->isc, f[2], sizeof p->isc); if (strlen(f[3]) < sizeof p->img) strcpy(p->img, f[3]); break;
    case 'v':
        if (!p || p->n == NV || !voce_da(&v, a) || trova(p, v.id) >= 0 || (p == &corr && !strcmp(v.id, corr.id))) break;
        if (p == &esp && (v.tipo == 'S' || !strncmp(v.dur, "0:", 2))) break;       // gli Short: qui no, si vedono cercandoli o nel loro canale
        if (p == &esp && p->sotto == 1) { static int k[2]; if (v.tipo != 'V' || trova(&cro, v.id) >= 0) break; if (k[0] != n) k[1] = 0; k[0] = n; if (k[1] > 13) break; v.pos = k[1]++ * 8 + n - p->req; }
        else v.pos = 0;
        if (p->tipo == P_CANALE && !v.can[0]) { strlcpy(v.can, p->tit, sizeof v.can); strlcpy(v.cid, p->id, sizeof v.cid); }
        p->v[p->n++] = v; break;
    case 'k': if (p && a[0] && a[1] == ' ' && strlen(a + 2) < sizeof p->segno && !(p == &esp && p->sotto == 1)) { p->cont = a[0]; strcpy(p->segno, a + 2); } break;
    case 'e': if (p && !p->n) strlcpy(p->err, a, sizeof p->err);       // senza break: e' finita anche cosi'
    case 'f':
        if (!p || ++p->arr < p->nreq) break;
        if (p == &esp && p->sotto == 1) { in_ordine(p); if (p->n) p->err[0] = 0; }
        p->st = 2; pag_inval(); break;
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
static void s_morto(int pid)                    // si e' chiuso da solo: quello che si aspettava non arriva piu'
{
    struct pag *t[] = {&esp, &nov, &corr, ST, ST + 1, ST + 2}; int i;
    if (!pid || pid != s_pid) return;
    s_tick(); s_libera(); for (i = 0; i < 6; i++) if (t[i]->st & 1) { t[i]->st = 2; if (!t[i]->n) strcpy(t[i]->err, "Il programma di YouTube si è fermato"); }
    pag_inval();
}
