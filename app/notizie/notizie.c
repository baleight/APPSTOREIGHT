// notizie.c - l'app Notizie. I notiziari (RSS) e gli articoli li scarica e li ripulisce il browser (nw_start, in leggi.h del sistema); si
// leggono nel lettore del sistema. I notiziari sono quelli qui sotto, e prima quelli di DOCDIR/notizie.txt (righe "Nome|indirizzo").
#include "ipadui.h"
#include "icona.h"
#define NZ_SRC 16
#define NZ_MAX 60
#define NZ_OLD 600                              // dopo dieci minuti, tornando, si riscarica
#define NZ_TMP RUNDIR "/notizie.tmp"
#define NZ_ART RUNDIR "/notizia.dat"
#define NZ_CH 44                                // altezza delle linguette
#define NZ_ROW 74
static struct { char name[24], url[200]; long at; } nz_src[NZ_SRC]; static int nz_ns, nz_cur, nz_top = TOPH + 64;
static char nz_buf[98304]; static struct item { char *title, *url, *when, *sum; } nz_it[NZ_MAX]; static int nz_n, nz_sel = -1;
static int nz_pid, nz_job, nz_jsrc; static struct scroll sc_nz = {.dir = -1};     // nz_job: si scarica 1 un notiziario (nz_jsrc), 2 una notizia
static const char *const nz_def[][2] = {
    {"In primo piano", "https://www.ansa.it/sito/ansait_rss.xml"}, {"Mondo", "https://www.ansa.it/sito/notizie/mondo/mondo_rss.xml"},
    {"Sport", "https://www.ansa.it/sito/notizie/sport/sport_rss.xml"}, {"Tecnologia", "https://www.ansa.it/sito/notizie/tecnologia/tecnologia_rss.xml"},
    {"RaiNews", "https://www.rainews.it/rss/tutti"}, {"Repubblica", "https://www.repubblica.it/rss/homepage/rss2.0.xml"}, {"Sky TG24", "https://tg24.sky.it/rss/tg24.xml"}};

static void nz_add(const char *name, const char *url)
{ if (nz_ns < NZ_SRC) { strlcpy(nz_src[nz_ns].name, name, sizeof nz_src[0].name); strcpy(nz_src[nz_ns].url, url); nz_src[nz_ns++].at = 0; } }
static void nz_sources(void)                    // prima i notiziari scelti da chi usa l'iPad, poi quelli di fabbrica
{
    static char b[4096]; char *l = b, *nm, *u; unsigned i;
    nz_ns = 0; rdfile(DOCDIR "/notizie.txt", b, sizeof b);
    while (nz_ns < NZ_SRC && next_pair(&l, &nm, &u, sizeof nz_src[0].url)) nz_add(nm, u);
    for (i = 0; i < sizeof nz_def / sizeof nz_def[0]; i++) nz_add(nz_def[i][0], nz_def[i][1]);
    if (nz_cur >= nz_ns) nz_cur = 0;
}
static void nz_stop(void) { if (nz_pid) KILL(nz_pid, SIGTERM); nz_pid = nz_job = 0; }
static void nz_run(int job, const char *mode, const char *arg, const char *out) { nz_stop(); if ((nz_pid = nw_start("notizie", mode, arg, out))) nz_job = job; }
static void nz_file(char *o, int n, int i) { snprintf(o, n, RUNDIR "/notizie%d.dat", i); }
static int nz_key(const char *w)                // "GG/MM HH:MM" in minuti, o -1
{
    int i; for (i = 0; i < 11; i++) if (i == 2 ? w[i] != '/' : i == 5 ? w[i] != ' ' : i == 8 ? w[i] != ':' : w[i] < '0' || w[i] > '9') return -1;
    return (((w[3] - '0') * 10 + w[4] - '0') * 31 + (w[0] - '0') * 10 + w[1] - '0') * 1440 + ((w[6] - '0') * 10 + w[7] - '0') * 60 + (w[9] - '0') * 10 + w[10] - '0';
}
static void nz_sort(void)                       // le piu' recenti in cima (certi notiziari mettono prima cose vecchie di giorni)
{
    static int k[NZ_MAX]; int i, j, top = 0;
    for (i = 0; i < nz_n; i++) { if ((k[i] = nz_key(nz_it[i].when)) < 0) return; top = imax(top, k[i]); }
    for (i = 0; i < nz_n; i++) if (top - k[i] > 200 * 1440) k[i] += 12 * 31 * 1440;          // gennaio viene dopo dicembre
    for (i = 1; i < nz_n; i++) {
        struct item t = nz_it[i]; int kt = k[i];
        for (j = i; j > 0 && k[j-1] < kt; j--) { nz_it[j] = nz_it[j-1]; k[j] = k[j-1]; }
        nz_it[j] = t; k[j] = kt;
    }
}
static void nz_parse(int i)                     // l'elenco del notiziario i, gia' scaricato
{
    char f[96], *l, *e, *fl[4];
    nz_file(f, sizeof f, i); nz_n = 0; nz_sel = -1;
    if (!nw_read(f, nz_buf, sizeof nz_buf)) return;
    for (l = nz_buf + 3; *l && nz_n < NZ_MAX; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        nw_fields(l, fl, 4);
        nz_it[nz_n].title = fl[0]; nz_it[nz_n].url = fl[1]; nz_it[nz_n].when = fl[2]; nz_it[nz_n++].sum = fl[3];
    }
    nz_sort();
}
static void nz_select(int i, int force)
{
    if (i < 0 || i >= nz_ns) return;
    nz_stop(); nz_cur = i; nw_err[0] = 0; nz_n = 0; nz_sel = -1; sc_nz.pos = sc_nz.v = 0;
    if (nz_src[i].at) nz_parse(i);              // intanto si vede quello di prima
    if (force || !nz_src[i].at || wall() - nz_src[i].at > NZ_OLD) { nz_jsrc = i; nz_run(1, "rss", nz_src[i].url, NZ_TMP); }
    inval_all();
}
static void nz_show(void)                       // la notizia scelta: il testo intero o almeno il sommario
{
    char sum[1024]; struct item *t = nz_it + nz_sel;
    if (nz_sel < 0 || nz_sel >= nz_n) return;
    if (!bk_article(S_NEWS, NZ_ART, t->title, t->when)) {        // il titolo del notiziario e' piu' pulito di quello della pagina
        strlcpy(sum, t->sum, sizeof sum); bk_take(S_NEWS); nw_err[0] = 0;
        bk_compose(t->title, t->when, sum, "Il testo intero non si legge qui: tocca «Sito» per aprire la pagina.");
    }
    bk_show(S_NEWS, "Notizie", t->url);
}
static void nz_reaped(int pid)
{
    static char head[128]; int job = nz_job; char f[96];
    if (!pid || pid != nz_pid) return;
    nz_pid = nz_job = 0;
    if (job == 2) { if (scr == S_NEWS) nz_show(); return; }
    if (nw_read(NZ_TMP, head, sizeof head)) {
        nz_file(f, sizeof f, nz_jsrc); my_syscall2(__NR_rename, NZ_TMP, f); nz_src[nz_jsrc].at = wall();
        if (nz_cur == nz_jsrc) { nz_parse(nz_cur); sc_nz.pos = sc_nz.v = 0; }
    } else if (scr == S_NEWS && nz_n) say(nw_err);
    if (scr == S_NEWS) inval_all();
}

// ---------------------------------------------------------- schermata
static void nz_layout(void)
{
    int i, x = 12, y = TOPH + 8, h;
    if (scr == S_READ) { bk_nav(B_BWEB, SY_language " Sito"); return; }
    for (i = 0; i < nz_ns; i++) {
        int w = width(&f_lab, nz_src[i].name) + 32;
        if (x + w > W - 12 && x > 12) { x = 12; y += NZ_CH + 6; }
        add(B_ROW + 500 + i, x, y, w, NZ_CH, i == nz_cur ? ST_CHON : ST_CHIP, nz_src[i].name);
        x += w + 8;
    }
    nz_top = y + NZ_CH + 12; h = NAVY - 8 - nz_top;
    nav(B_NWREF, 292, 150, nz_job == 1 ? ST_DIS : ST_TXT, SY_refresh " Aggiorna");
    sc_nz.x = 12; sc_nz.y = nz_top; sc_nz.w = W - 24; sc_nz.h = h; sc_nz.max = imax(0, nz_n * NZ_ROW - h); sc_nz.pos = imin(sc_nz.pos, sc_nz.max);
    for (i = 0; i < nz_n; i++) { int a = nz_top + i * NZ_ROW - sc_nz.pos, b = imin(a + NZ_ROW, nz_top + h); a = imax(a, nz_top); if (b > a) add(B_ROW + i, 18, a, W - 40, b - a, ST_ROW, 0); }
}
static void nz_draw(void)
{
    int i, y, x, h = NAVY - 8 - nz_top, sy0 = cy0, sy1 = cy1;
    if (!nz_n) { empty(nz_top + h / 2 - 100, nz_job == 1 || !nw_err[0] ? SY_newspaper : SY_wifi_off, nz_job == 1 ? "Carico le notizie..." : nw_err[0] ? nw_err : "Nessuna notizia", nz_job == 1 ? 0 : "Serve Internet: Wi-Fi acceso, oppure il PC collegato."); return; }
    card(12, nz_top - 4, W - 24, h + 8);
    cy0 = imax(cy0, nz_top); cy1 = imin(cy1, nz_top + h);
    for (i = 0; i < nz_n; i++) {
        int on = nz_job == 2 && nz_sel == i; unsigned c = on ? C(ON_PRIMARY_BOX) : C(ON_SURFACE); y = nz_top + i * NZ_ROW - sc_nz.pos;
        if (y >= cy1 || y + NZ_ROW <= cy0) continue;
        if (on) rrect(18, y + 2, W - 40, NZ_ROW - 4, 12, C(PRIMARY_BOX), 256); else { veil(B_ROW + i, 18, y + 2, W - 40, NZ_ROW - 4, 12); if (i + 1 < nz_n) line(34, y + NZ_ROW - 1, W - 72); }
        text(&f_txt, 34, y + 11, clip(&f_txt, nz_it[i].title, W - 74), c);
        x = 34;
        if (nz_it[i].when[0]) { text(&f_small, x, y + 42, nz_it[i].when, on ? c : C(ACCENT)); x += width(&f_small, nz_it[i].when) + 14; }
        text(&f_small, x, y + 42, clip(&f_small, nz_it[i].sum, W - 40 - x), on ? c : C(ON_SURFACE_VAR));
    }
    cy0 = sy0; cy1 = sy1; bar(&sc_nz);
}
static void nz_tap(int i)
{
    if (i >= 500) { nz_select(i - 500, i - 500 == nz_cur); return; }
    if (i < 0 || i >= nz_n) return;
    nz_sel = i; nz_run(2, "art", nz_it[i].url, NZ_ART);
    if (!nz_pid) { nz_show(); return; }
    say("Apro la notizia..."); inval_all();
}
static int nz_action(int id)
{
    if (scr == S_NEWS && id >= B_ROW) { nz_tap(id - B_ROW); return 1; }
    if (id == B_NEWS) { if (!nz_ns) nz_sources(); go(S_NEWS); nz_select(nz_cur, 0); return 1; }
    if (id == B_NWREF) { nz_select(nz_cur, 1); return 1; }
    return 0;
}
static struct scroll *nz_scroller(void) { return scr == S_NEWS ? &sc_nz : 0; }
static const struct ap_word nz_words[] = {{B_NEWS, "Notizie", "giornali ansa"}, {0}};
APP = {APP_HEAD("notizie", "Notizie"), .home = B_NEWS, .ord = 140, .scr = {S_NEWS}, .words = nz_words, .sym = &ic_newspaper, .hue = 10, .stop = nz_stop,
    .layout = nz_layout, .draw = nz_draw, .action = nz_action, .scroller = nz_scroller, .reaped = nz_reaped};
