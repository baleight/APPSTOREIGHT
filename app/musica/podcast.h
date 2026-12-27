// podcast.h - Podcast nell'app Musica. Il catalogo (schermata S_POD) e l'elenco delle puntate li scarica "nsfb --testo"
// (modi "pc" e "pf"); la puntata la suona MUSICABIN mentre arriva, con posizione e salti. I podcast seguiti stanno in
// DOCDIR/podcast.txt (righe "Nome|indirizzo", si puo' scrivere anche a mano), il punto di ogni puntata in DOCDIR/.podcast.
#define PD_MAX 100
#define PD_MK 160                               // puntate di cui si ricorda il punto
#define PD_EP RUNDIR "/puntate.dat"
#define PD_CAT RUNDIR "/podcast.dat"
#define PD_LIST DOCDIR "/podcast.txt"
#define PD_MARKS DOCDIR "/.podcast"
static struct { char *title, *url, *when, *sum; int len, mk; } pd_it[PD_MAX];     // mk: secondi gia' ascoltati, 0 da ascoltare, -1 tutta
static char pd_buf[98304], pd_feed[400], pd_fl[8192];                            // pd_feed: di chi sono le puntate; pd_fl: il file dei seguiti
static struct { int id, pos; } pd_mk[PD_MK]; static int pd_mn = -1;               // dalla piu' recente; -1 = file ancora da leggere

static int pd_id(const char *u) { unsigned h = 5381; for (; *u && *u != '?'; u++) h = h * 33 + (unsigned char)*u; return (h & 0x7fffffff) | 1; }
static void pd_read(void)                       // righe "impronta secondi"
{
    static char b[4096]; char *l, *e;
    pd_mn = 0; rdfile(PD_MARKS, b, sizeof b);
    for (l = b; *l && pd_mn < PD_MK; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        if ((pd_mk[pd_mn].id = num(l))) pd_mk[pd_mn++].pos = atoi(skip(l, 1));
    }
}
static int pd_get(const char *url) { int h = pd_id(url), i; if (pd_mn < 0) pd_read(); for (i = 0; i < pd_mn; i++) if (pd_mk[i].id == h) return pd_mk[i].pos; return 0; }
static void pd_put(const char *url, int pos)
{
    static char o[PD_MK * 24]; int h = pd_id(url), i, n = 0;
    if (pd_mn < 0) pd_read();
    for (i = 0; i < pd_mn && pd_mk[i].id != h; i++) ;
    if (i == pd_mn) { if (pd_mn < PD_MK) pd_mn++; else i--; }
    for (; i > 0; i--) pd_mk[i] = pd_mk[i-1];
    pd_mk[0].id = h; pd_mk[0].pos = pos;
    for (i = 0; i < pd_mn; i++) n += snprintf(o + n, sizeof o - n, "%d %d\n", pd_mk[i].id, pd_mk[i].pos);
    mkdir(DOCDIR, 0755); put_file(PD_MARKS, o, n);
    for (i = 0; i < pd_n; i++) if (!strcmp(pd_it[i].url, url)) pd_it[i].mk = pos;
}
static int pd_cur(int i) { return !strcmp(pd_it[i].url, pd_now.url); }
static void pd_mark(void)                       // ricorda a che punto e' la puntata in ascolto
{
    int s = m_pos / 1000, o;
    pd_t = t_ms; if (m_src != 2 || !pd_now.url[0] || s < 10) return;
    if (m_dur && m_dur - m_pos < 20000) s = -1;               // restano solo i saluti
    o = pd_get(pd_now.url); if (iabs(o - s) > 3) pd_put(pd_now.url, s);
}
static void pd_heard(void) { if (pd_now.url[0]) pd_put(pd_now.url, -1); m_pos = 0; }
static void pd_start(void)                      // suona pd_now da dove si era rimasti
{
    int at = pd_get(pd_now.url); char c[24];
    m_play_from(2, 0); pd_t = t_ms;
    if (m_src != 2 || m_cur < 0 || m_paused || at <= 10) return;
    m_pos = (at - 3) * 1000; snprintf(c, sizeof c, "S %d\n", m_pos); m_cmd(c);
}
static void pd_play(int i)
{
    if (i < 0 || i >= pd_n) return;
    if (m_src == 2 && m_has() && m_pid && !strcmp(pd_it[i].url, pd_now.url)) { m_toggle(); return; }
    pd_mark();
    strlcpy(pd_now.title, pd_it[i].title, sizeof pd_now.title); strlcpy(pd_now.show, pd_show, sizeof pd_now.show); strlcpy(pd_now.url, pd_it[i].url, sizeof pd_now.url);
    pd_now.len = pd_it[i].len; m_sent = 0; m_cur = -1; pd_start();
}
static void pd_go(void)                         // Riproduci senza niente in corso: l'ultima puntata, o la prima ancora da sentire
{
    int i;
    if (pd_now.url[0]) { pd_start(); return; }
    for (i = 0; i < pd_n && pd_it[i].mk < 0; i++) ;
    pd_play(i < pd_n ? i : 0);
}
static void pd_jump(int d)                      // avanti o indietro di d millisecondi
{
    char c[24];
    if (!m_dur) return;
    m_pos = imax(0, imin(m_dur - 2000, m_pos + d)); snprintf(c, sizeof c, "S %d\n", m_pos); m_cmd(c); if (!m_paused) m_buf = 2;
    m_changed();
}
static int pd_parse(void)                       // le puntate appena scaricate
{
    char *l, *e, *f[5];
    pd_n = 0; if (!nw_read(PD_EP, pd_buf, sizeof pd_buf)) return 0;
    for (l = pd_buf + 3; *l && pd_n < PD_MAX; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        nw_fields(l, f, 5); if (!f[1][0] || strlen(f[1]) >= sizeof pd_now.url) continue;
        pd_it[pd_n].title = f[0]; pd_it[pd_n].url = f[1]; pd_it[pd_n].when = f[2]; pd_it[pd_n].len = atoi(f[3]); pd_it[pd_n].sum = f[4]; pd_it[pd_n].mk = pd_get(f[1]); pd_n++;
    }
    return 1;
}
// ---------------------------------------------------------- podcast seguiti
static void pd_follows(void) { rdfile(PD_LIST, pd_fl, sizeof pd_fl); }
static char *pd_isf(const char *url)            // la sua riga in pd_fl, o 0
{
    char *p = pd_fl; int n = strlen(url);
    if (n) for (; (p = strstr(p, url)); p++) if (p > pd_fl && p[-1] == '|' && (!p[n] || p[n] == '\n' || p[n] == '\r')) { while (p > pd_fl && p[-1] != '\n') p--; return p; }
    return 0;
}
static int pd_followed(void) { return pd_isf(pd_feed) != 0; }
static void pd_follow(void)                     // Segui / Seguito
{
    char *l, *e, nm[80]; int n, i;
    if (!pd_feed[0]) return;
    pd_follows(); n = strlen(pd_fl);
    if ((l = pd_isf(pd_feed))) { e = strchr(l, '\n'); e = e ? e + 1 : pd_fl + n; memmove(l, e, pd_fl + n - e + 1); }
    else {
        if (n + 500 > (int)sizeof pd_fl) { say("Segui già troppi podcast"); return; }
        strlcpy(nm, pd_show, sizeof nm); for (i = 0; nm[i]; i++) if (nm[i] == '|') nm[i] = '/';
        if (nm[0] == '#') nm[0] = ' ';
        snprintf(pd_fl + n, sizeof pd_fl - n, "%s%s|%s\n", n && pd_fl[n-1] != '\n' ? "\n" : "", nm, pd_feed);
    }
    mkdir(DOCDIR, 0755); if (put_file(PD_LIST, pd_fl, strlen(pd_fl))) say("Non si può salvare"); else say(l ? "Non lo segui più" : "Aggiunto ai tuoi podcast");
    inval_all();
}
// ---------------------------------------------------------- schermata
static void pd_row(int i, int y, int cur)
{
    char b[48]; int x = 34, mk = pd_it[i].mk, len = pd_it[i].len; unsigned c = cur ? C(ON_PRIMARY_BOX) : C(ON_SURFACE), d = cur ? c : C(ON_SURFACE_VAR);
    text(&f_txt, x, y + 9, clip(&f_txt, pd_it[i].title, W - 74), mk < 0 ? d : c);
    if (pd_it[i].when[0]) { text(&f_small, x, y + 37, pd_it[i].when, d); x += width(&f_small, pd_it[i].when) + 14; }
    if (len >= 60) { snprintf(b, sizeof b, "%d min", len / 60); text(&f_small, x, y + 37, b, d); x += width(&f_small, b) + 14; }
    b[0] = 0; if (mk < 0) strcpy(b, "Ascoltata"); else if (mk > 0 && len > mk) snprintf(b, sizeof b, "Restano %d min", (len - mk + 59) / 60); else if (mk > 0) strcpy(b, "Iniziata");
    if (b[0]) { text(&f_small, x, y + 37, b, cur ? c : mk < 0 ? C(GOOD) : C(ACCENT)); x += width(&f_small, b) + 14; }
    text(&f_small, x, y + 37, clip(&f_small, pd_it[i].sum, W - 40 - x), d);
}
// ---------------------------------------------------------- il catalogo: si cerca, o si vedono i podcast seguiti
#define SR_APP "musica"
#define SR_SYM SY_podcasts
#include "../comune/ricerca.h"
static int pd_mine; static char pd_wshow[80], pd_wfeed[400];     // l'elenco mostra i podcast seguiti; quello di cui si scaricano le puntate
static const char *sr_say(int w)
{
    switch (w) {
    case SR_HINT: return "Cerca un podcast: tocca qui";
    case SR_WRITE: return "Scrivi un nome o un argomento e premi Invio";
    case SR_BUSY: return "Leggo il catalogo...";
    case SR_NONE: return pd_mine ? "Ancora nessun podcast" : "Nessun podcast trovato";
    case SR_NAME: return "Podcast";
    }
    return pd_mine ? "Apri un podcast e tocca «Segui»: lo ritrovi qui." : "Il catalogo è quello di Apple Podcast.";
}
static void sr_ask(const char *q) { pd_mine = 0; sr_run(1, "pc", q, PD_CAT); }          // senza parole: i piu' ascoltati
static int sr_hot(int i) { return sr_job == 2 && sr_sel == i; }
static int sr_wait(void) { return sr_job == 1; }
static const char *sr_tag(int i, unsigned *c) { return !pd_mine && pd_isf(SR.it[i].key) ? "Seguito" : 0; }
static int pd_own(void)                         // il catalogo mostra i podcast seguiti: quanti sono
{
    char *l = SR.buf, *nm, *u;
    if (sr_job == 1) sr_stop();
    pd_follows(); memcpy(SR.buf, pd_fl, sizeof pd_fl); SR.n = 0; SR.err[0] = 0;
    while (SR.n < SR_MAX && next_pair(&l, &nm, &u, sizeof pd_wfeed)) { SR.it[SR.n].title = nm; SR.it[SR.n].desc = "Tocca per vedere le ultime puntate"; SR.it[SR.n++].key = u; }
    pd_mine = SR.done = 1; SR.edit = 0; SR.q[0] = SR.in[SR.il = 0] = 0; sc_sr.pos = sc_sr.v = 0; return SR.n;
}
static void pd_home(void)                       // chi non ne segue nessuno vede i piu' ascoltati
{
    go(S_POD); sr_sel = -1;
    if ((!SR.n || pd_mine) && !pd_own()) { SR.in[SR.il = 0] = 0; sr_search(); }
    pd_follows(); inval_all();
}
static void pd_open(int i)
{
    if (i < 0 || i >= SR.n) return;
    if (SR.edit) { SR.edit = 0; shift = 0; }
    strlcpy(pd_wshow, SR.it[i].title, sizeof pd_wshow); strlcpy(pd_wfeed, SR.it[i].key, sizeof pd_wfeed);
    sr_sel = i; sr_run(2, "pf", pd_wfeed, PD_EP);
    if (!sr_pid) { say(nw_err); sr_sel = -1; } else say("Cerco le puntate...");
    inval_all();
}
static void pd_reaped(int pid)
{
    int job = sr_job;
    if (!pid || pid != sr_pid) return;
    sr_pid = sr_job = 0;
    if (job == 1) sr_got(PD_CAT);
    else if (scr == S_POD) {
        sr_sel = -1;
        if (pd_parse()) { strcpy(pd_show, pd_wshow); strcpy(pd_feed, pd_wfeed); m_view = 2; sc_mus.pos = sc_mus.v = 0; go(S_MUSIC); }
        else { say(nw_err); inval_all(); }
    }
}
static void pd_layout(void)
{
    sr_layout();
    nav(B_LBTOP, 450, 200, !pd_mine && !SR.q[0] ? ST_NORM : ST_TXT, SY_star " I più ascoltati"); nav(B_PDMINE, 658, 200, pd_mine ? ST_NORM : ST_TXT, SY_bookmark " I tuoi podcast");
}
static int pd_action(int id)
{
    if (id >= B_ROW) { if (scr != S_POD) return 0; pd_open(id - B_ROW); return 1; }
    switch (id) {
    case B_POD: pd_home(); break;
    case B_PDMINE: pd_own(); inval_all(); break;
    case B_PDFOL: pd_follow(); break;
    case B_LBTOP: if (scr != S_POD) return 0; SR.edit = 0; SR.in[SR.il = 0] = 0; sr_search(); inval_all(); break;
    default: return scr == S_POD && sr_action(id);
    }
    return 1;
}
