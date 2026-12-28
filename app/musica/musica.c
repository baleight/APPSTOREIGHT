// musica.c - l'app Musica: brani, radio e podcast (podcast.h). L'elenco e' qui; il suono lo fa MUSICABIN (../../musica/musica.c), un processo a parte che
// continua anche fuori dall'app e a schermo spento. I brani si cercano in /archivio (anche nelle sottocartelle) e nei
// Documenti; le web radio sono quelle qui sotto, piu' quelle di DOCDIR/radio.txt (righe "Nome|indirizzo").
#include "ipadui.h"
#include "icona.h"
#define MUSICABIN PROG("musica", "musica")
#define M_MAX 600
#define M_PATH 200
static char m_path[M_MAX][M_PATH];
static int m_n, m_cur = -1, m_pos, m_dur, m_paused = 1, m_sent, m_pid, m_in = -1, m_ev = -1;
static struct scroll sc_mus = {.dir = -1};
#define R_MAX 60
static struct station { char name[40], url[200]; } r_st[R_MAX]; static int r_n;
static int m_view, m_src, m_buf; static char r_title[200];      // che cosa si vede e che cosa suona: 0 brani, 1 radio, 2 podcast
static struct { char title[200], show[80], url[500]; int len; } pd_now; static int pd_n; static long pd_t; static char pd_show[80];      // la puntata in ascolto (podcast.h); quelle in elenco; di chi sono
static void pd_mark(void); static void pd_heard(void); static void pd_go(void); static void pd_play(int i); static void pd_jump(int d); static void pd_row(int i, int y, int cur); static int pd_cur(int i); static int pd_followed(void);
static const char *const r_def[][2] = {
    {"Rai Radio 1", "https://icestreaming.rai.it/1.mp3"}, {"Rai Radio 2", "https://icestreaming.rai.it/2.mp3"}, {"Rai Radio 3", "https://icestreaming.rai.it/3.mp3"},
    {"Radio 105", "http://icecast.unitedradio.it/Radio105.mp3"}, {"Virgin Radio", "http://icecast.unitedradio.it/Virgin.mp3"},
    {"Radio Monte Carlo", "http://icecast.unitedradio.it/RMC.mp3"}, {"Radio Popolare", "https://livex.radiopopolare.it/radiopop"},
    {"Radio Paradise", "http://stream.radioparadise.com/mp3-128"}, {"FIP", "http://icecast.radiofrance.fr/fip-midfi.mp3"},
    {"Swiss Pop", "http://stream.srg-ssr.ch/m/rsp/mp3_128"}, {"Swiss Jazz", "http://stream.srg-ssr.ch/m/rsj/mp3_128"},
    {"Swiss Classic", "http://stream.srg-ssr.ch/m/rsc_it/mp3_128"}, {"BBC World Service", "https://stream.live.vc.bbcmedia.co.uk/bbc_world_service"}};
#define MC_Y (TOPH + 10)                        // riquadro del brano in ascolto
#define MC_H 168
#define ML_Y (MC_Y + MC_H + 10)                 // elenco
#define ML_H (NAVY - ML_Y - 8)
#define ML_ROW (m_view == 2 ? 66 : 52)
#define ML_N (m_view == 2 ? pd_n : m_view ? r_n : m_n)
#define MB_X 188                                // barra del tempo
#define MB_W (W - MB_X - 36)
#define MB_Y (MC_Y + 112)

int m_playing(void) { return m_pid && m_cur >= 0 && !m_paused; }
static int m_count(void) { return m_src == 2 ? pd_now.url[0] != 0 : m_src ? r_n : m_n; }
static const char *m_kind(void) { return m_src == 2 ? "Podcast" : m_src ? "Radio" : "Musica"; }
static int m_has(void) { return m_cur >= 0 && m_cur < m_count(); }
static void r_load(void)                        // prima le radio scelte dall'utente, poi quelle di fabbrica
{
    static char b[8192]; char *l = b, *nm, *u; int i;
    r_n = 0; rdfile(DOCDIR "/radio.txt", b, sizeof b);
    while (r_n < R_MAX && next_pair(&l, &nm, &u, sizeof r_st[0].url)) { strlcpy(r_st[r_n].name, nm, sizeof r_st[0].name); strcpy(r_st[r_n++].url, u); }
    for (i = 0; i < (int)(sizeof r_def / sizeof r_def[0]) && r_n < R_MAX; i++) { strlcpy(r_st[r_n].name, r_def[i][0], sizeof r_st[0].name); strcpy(r_st[r_n++].url, r_def[i][1]); }
}
static int m_is(const char *n)
{
    const char *e = strrchr(n, '.'); char x[6]; int i;
    if (!e || strlen(e) != 4) return 0;
    for (i = 0; e[i]; i++) x[i] = e[i] >= 'A' && e[i] <= 'Z' ? e[i] + 32 : e[i];
    x[i] = 0; return !strcmp(x, ".mp3") || !strcmp(x, ".wav");
}
static void m_name(char *o, int n, int i)       // nome del file senza estensione
{ char *e; o[0] = 0; if (i < 0 || i >= m_n) return; strlcpy(o, base(m_path[i]), n); if ((e = strrchr(o, '.')) && e > o) *e = 0; }
static void m_title(char *o, int n, int i)      // quello che suona: il brano o la stazione
{ if (!m_src) m_name(o, n, i); else if (m_src == 2) strlcpy(o, pd_now.title, n); else if (i >= 0 && i < r_n) strlcpy(o, r_st[i].name, n); else o[0] = 0; }
static void m_changed(void)                     // e' cambiato il brano o la pausa: dove si vede si ridisegna
{
    if (scr == S_MUSIC) inval(0, TOPH, W, H - TOPH);
    if (scr == S_HOME) inval(0, 40, W, 70);
    inval(W - 340, 0, 340, TOPH); cc_inval();
}
static void m_add(const char *p)                // in ordine di percorso: gli album restano insieme
{
    int i;
    if (m_n == M_MAX || strlen(p) >= M_PATH) return;
    for (i = m_n++; i > 0 && strcmp(m_path[i-1], p) > 0; i--) memcpy(m_path[i], m_path[i-1], M_PATH);
    strcpy(m_path[i], p);
}
static void m_walk(const char *dir, int depth)
{
    struct dirent de, *r; struct stat st; DIR *d = opendir(dir); char p[420];
    if (!d) return;
    while (m_n < M_MAX && !readdir_r(d, &de, &r) && r) {
        if (de.d_name[0] == '.' || !strcmp(de.d_name, "lost+found")) continue;
        snprintf(p, sizeof p, "%s/%s", dir, de.d_name);
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (depth) m_walk(p, depth - 1); }
        else if (S_ISREG(st.st_mode) && m_is(de.d_name)) m_add(p);
    }
    closedir(d);
}
static void m_scan(void)
{
    static char cur[M_PATH]; static unsigned h; unsigned x = 5381; const char *s; int i;
    if (m_playing() && !m_src) return;          // non si cambia l'elenco sotto i piedi
    cur[0] = 0; if (!m_src && m_cur >= 0 && m_cur < m_n) strcpy(cur, m_path[m_cur]);
    m_n = 0; m_walk(ARCDIR, 3); m_walk(DOCDIR, 1);
    for (i = 0; i < m_n; i++) for (s = m_path[i]; *s; s++) x = x * 33 + (unsigned char)*s;
    if (x != h) { h = x; if (!m_src) m_sent = 0; }
    if (!m_sent && !m_src) for (m_cur = -1, i = 0; i < m_n; i++) if (!strcmp(m_path[i], cur)) m_cur = i;
}
static void m_cmd(const char *s) { if (m_in >= 0) write(m_in, s, strlen(s)); }
static int m_start(void)
{
    static char *av[] = {(char *)MUSICABIN, 0}, *ev[] = {(char *)"SUONO_SOCK=" RUNDIR "/suono.sock", (char *)"RADIOBIN=" NSDIR "/nsfb", 0, 0}; static char l[640]; static int rete; int i;
    if (m_pid && rete != !!m_src) { kill(m_pid, SIGTERM); m_pid = 0; if (m_in >= 0) close(m_in); if (m_ev >= 0) close(m_ev); m_in = m_ev = -1; }
    if (!m_pid) {                               // chi suona le radio ha la rete ma non vede i documenti; chi suona i brani li legge, ma non ha la rete
        rete = !!m_src; ev[2] = (char *)(rete ? "GABBIA=radio" : "GABBIA=ascolto");
        if (!exists(MUSICABIN) || !(m_pid = spawn(av, ev, RUNDIR "/musica.log", &m_in, &m_ev))) { m_pid = 0; say("Il lettore di musica non c'è"); return 0; }
        my_syscall3(__NR_fcntl, m_in, F_SETFL, 0);      // l'elenco deve arrivare intero
        m_sent = 0;
    }
    if (!m_sent) {
        m_cmd("L\n"); for (i = 0; i < m_count(); i++) { if (m_src == 2) snprintf(l, sizeof l, "A =%d %s\n", pd_now.len, pd_now.url); else snprintf(l, sizeof l, "A %s\n", m_src ? r_st[i].url : m_path[i]); m_cmd(l); }
        m_cmd(m_shuf && !m_src ? "C 1\n" : "C 0\n"); m_sent = 1;
    }
    return 1;
}
static void m_proxy(void)                       // col Wi-Fi le radio si prendono dirette, altrimenti passando dal PC
{ if (m_src) m_cmd(wifi_on() ? "X -\n" : "X http://" PROXY_IP ":3128\n"); }
static void m_play_from(int src, int i)         // src: 0 brani, 1 radio, 2 podcast (pd_now)
{
    char c[16];
    if (m_src == 2 && src != 2) pd_mark();
    if (src != m_src) { m_src = src; m_sent = 0; m_cur = -1; }
    if (i < 0 || i >= m_count() || !m_start()) return;
    m_proxy(); snprintf(c, sizeof c, "G %d\n", i); m_cmd(c); m_cur = i; m_paused = 0; m_pos = m_dur = 0; r_title[0] = 0; m_buf = src;
    if (src == 1) { r_last = i; save_conf(); }
    m_changed();
}
static void m_play(int i) { if (m_view == 2) pd_play(i); else m_play_from(m_view, i); }   // una riga dell'elenco che si vede
void m_toggle(void)
{
    if (!m_pid || !m_sent || m_cur < 0) {       // niente in corso: parte cio' che si vede (o l'ultima cosa sentita)
        int src = scr == S_MUSIC ? m_view : m_src;
        if (src == 2) { pd_go(); return; }
        if (!src && !m_n) m_scan();
        if (src && !r_n) r_load();
        m_play_from(src, src == m_src && m_cur >= 0 ? m_cur : src ? (r_last < r_n ? r_last : 0) : 0); return;
    }
    if (m_paused) { m_proxy(); m_buf = m_src; } else pd_mark();
    m_cmd(m_paused ? "P 0\n" : "P 1\n"); m_paused = !m_paused; m_changed();
}
void m_skip(int d)
{
    if (!m_pid || !m_sent || m_cur < 0) { m_toggle(); return; }
    if (m_src == 2) { pd_jump(d > 0 ? 30000 : -15000); return; }
    m_proxy(); m_cmd(d > 0 ? "N\n" : "B\n"); m_paused = 0; m_buf = m_src; r_title[0] = 0; m_changed();
}
static void m_pause(void) { if (m_playing()) { pd_mark(); m_cmd("P 1\n"); m_paused = 1; m_changed(); } }
static void m_open(const char *path)            // un brano aperto da File
{
    int i;
    pd_mark(); m_paused = 1; if (m_src) { m_src = 0; m_sent = 0; m_cur = -1; }
    m_view = 0; m_scan();
    for (i = 0; i < m_n && strcmp(m_path[i], path); i++) ;
    if (i == m_n) { m_n = 0; m_add(path); m_sent = 0; i = 0; }
    m_play_from(0, i); go(S_MUSIC);
}
static void m_event(char *l)
{
    if (l[0] == 'P') {
        const char *s = l + 2; int v[4], i, ch;
        for (i = 0; i < 4; i++) { v[i] = atoi(s); s = skip(s, 1); }
        ch = v[0] != m_cur || v[3] != m_paused; if (v[0] != m_cur) r_title[0] = 0;
        m_cur = v[0]; m_pos = v[1]; m_dur = v[2]; m_paused = v[3];
        if (ch) m_changed(); else if (scr == S_MUSIC) inval(0, MC_Y, W, MC_H);
        if (m_src == 2 && !m_paused && t_ms - pd_t > 240000) pd_mark();
    } else if (l[0] == 'R' && m_src) { strlcpy(r_title, l + 2, sizeof r_title); if (scr == S_MUSIC) inval(0, MC_Y, W, MC_H); }
    else if (l[0] == 'B') { m_buf = l[2] == '1'; if (scr == S_MUSIC) inval(0, MC_Y, W, MC_H); }
    else if (l[0] == 'E') say(l + 2);
    else if (l[0] == 'F') { m_paused = 1; if (m_src == 2) pd_heard(); m_changed(); }
}
static void m_tick(void)
{
    static char b[1024]; static int n; int r; char *s, *e;
    if (m_ev < 0) { n = 0; return; }
    while ((r = read(m_ev, b + n, sizeof b - 1 - n)) > 0) {
        n += r; b[n] = 0;
        for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; m_event(s); }
        n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
    }
}
static int m_bye;                               // chiuso apposta (dalle app recenti)
static void m_quit(void) { if (m_pid) { pd_mark(); m_bye = 1; kill(m_pid, SIGTERM); } }
static void m_reaped(int pid)
{
    if (!pid || pid != m_pid) return;
    pd_mark(); m_pid = 0; if (m_in >= 0) close(m_in); if (m_ev >= 0) close(m_ev); m_in = m_ev = -1; m_sent = 0; m_paused = 1;
    if (!m_bye) say("Il lettore di musica si è chiuso"); m_bye = 0; m_changed();
}
static void m_seek(int x, int y)                // tocco sulla barra del tempo
{
    char c[24];
    if (m_src == 1 || m_view != m_src || !m_has()) return;
    if (y < MB_Y - 24 || y > MB_Y + 36 || x < MB_X - 12 || x > MB_X + MB_W + 12 || !m_dur || !m_pid) return;
    m_pos = imax(0, imin(MB_W, x - MB_X)) * (m_dur / MB_W); snprintf(c, sizeof c, "S %d\n", m_pos); m_cmd(c); if (m_src && !m_paused) m_buf = m_src; inval(0, MC_Y, W, MC_H);
}
static void m_layout(void)
{
    int i, n = ML_N, any = n || m_has(), pod = m_src == 2 && m_has();
    nav(B_MPREV, 292, 130, any ? ST_TXT : ST_DIS, pod ? "-15 s" : SY_skip_previous_f " Precedente");
    nav(B_MPLAY, 430, 150, any ? ST_ACC : ST_DIS, m_playing() ? SY_pause_f " Pausa" : SY_play_arrow_f " Riproduci");
    nav(B_MNEXT, 588, 130, any ? ST_TXT : ST_DIS, pod ? "+30 s" : SY_skip_next_f " Successivo");
    if (!m_view) { nav(B_MSHUF, 726, 140, m_shuf ? ST_NORM : ST_TXT, m_shuf ? SY_shuffle " Casuale: sì" : SY_shuffle " Casuale: no"); nav(B_MRADIO, 874, 142, ST_TXT, SY_radio " Radio"); }
    else if (m_view == 1) { nav(B_MRADIO, 726, 140, ST_TXT, SY_music_note " Brani"); nav(B_POD, 874, 142, ST_TXT, SY_podcasts " Podcast"); }
    else { i = pd_followed(); nav(B_PDFOL, 726, 140, i ? ST_NORM : ST_TXT, i ? SY_check " Seguito" : SY_add " Segui"); nav(B_MRADIO, 874, 142, ST_TXT, SY_music_note " Brani"); }
    sc_mus.x = 12; sc_mus.y = ML_Y; sc_mus.w = W - 24; sc_mus.h = ML_H; sc_mus.max = imax(0, n * ML_ROW - ML_H); sc_mus.pos = imin(sc_mus.pos, sc_mus.max);
    for (i = 0; i < n; i++) {
        int a = ML_Y + i * ML_ROW - sc_mus.pos, b = imin(a + ML_ROW, ML_Y + ML_H); a = imax(a, ML_Y);
        if (b > a) add(B_ROW + i, 18, a, W - 40, b - a, ST_ROW, 0);
    }
}
static void m_art(const struct icon *ic)        // la copertina: il simbolo nel suo quadrato
{
    rrect(24, MC_Y + 12, 144, 144, 28, C(PRIMARY_BOX), 256); mask_at(ic->px, ICON, 58, MC_Y + 46, 76, C(ON_PRIMARY_BOX));
}
static void m_bar(int on)                       // la barra del tempo, se si sa quanto dura; on: e' quello che suona
{
    char t[16];
    if (!on || m_dur <= 0) return;
    slider(MB_X - 6, MB_Y - 18, MB_W + 12, imin(1000, m_pos * 10 / imax(1, m_dur / 100)));
    mmss(t, 16, m_pos); text(&f_small, MB_X, MB_Y + 28, t, C(ON_SURFACE_VAR)); mmss(t, 16, m_dur); textr(&f_small, MB_X + MB_W, MB_Y + 28, t, C(ON_SURFACE_VAR));
}
static void m_draw(void)
{
    char t[220], b[240]; int i, y, sy0 = cy0, sy1 = cy1, n = ML_N, mine = m_has() && m_src == m_view, up = mine ? 0 : 26; char *q;       // up: senza niente in ascolto le scritte stanno al centro del riquadro
    if (!m_view && !m_n) { empty(TOPH + PG_H / 2 - 110, SY_music_note, "Nessun brano", "Dal PC: python3 -I archivio.py CARTELLA, con dentro una cartella Musica"); return; }
    card(12, MC_Y, W - 24, MC_H); m_art(m_view == 2 ? &ic_podcasts : m_view ? &ic_radio : &ic_music_note);
    if (m_view == 2) {
        strlcpy(t, mine ? pd_now.title : pd_show, sizeof t);
        if (mine) snprintf(b, sizeof b, "%s%s", pd_now.show, m_paused ? "  •  in pausa" : m_buf ? "  •  collegamento..." : ""); else snprintf(b, sizeof b, n == 1 ? "1 puntata" : "Le ultime %d puntate", n);
    } else if (m_view) {
        strlcpy(t, mine ? r_st[m_cur].name : "Scegli una stazione", sizeof t);
        if (!mine) snprintf(b, sizeof b, "%d stazioni. Serve Internet: Wi-Fi, oppure il PC collegato.", r_n);
        else strlcpy(b, m_paused ? "In pausa" : m_buf ? "Collegamento..." : r_title[0] ? r_title : "In diretta", sizeof b);
        if (mine && !m_paused && !m_buf) { char c[40], d[16]; mmss(d, 16, m_pos); snprintf(c, sizeof c, "In diretta da %s", d); sym(MB_X, MB_Y - 2, SY_graphic_eq, C(ACCENT)); text(&f_small, MB_X + 32, MB_Y + 2, c, C(ON_SURFACE_VAR)); }
    } else {
        if (mine) m_name(t, sizeof t, m_cur); else strcpy(t, "Scegli un brano");
        if (mine) { char a[M_PATH]; strlcpy(a, m_path[m_cur], sizeof a); if ((q = strrchr(a, '/'))) *q = 0; snprintf(b, sizeof b, "%d di %d  •  %s", m_cur + 1, m_n, base(a)); }
        else snprintf(b, sizeof b, m_n == 1 ? "1 brano" : "%d brani", m_n);
    }
    text(&f_big, MB_X, MC_Y + 16 + up, clip(&f_big, t, MB_W), C(ON_SURFACE)); text(&f_txt, MB_X, MC_Y + 62 + up, clip(&f_txt, b, MB_W), C(ON_SURFACE_VAR));
    if (m_view != 1) m_bar(mine);
    card(12, ML_Y - 2, W - 24, ML_H + 4);
    cy0 = imax(cy0, ML_Y); cy1 = imin(cy1, ML_Y + ML_H);
    for (i = 0; i < n; i++) {
        int cur = mine && (m_view == 2 ? pd_cur(i) : i == m_cur), a = m_view == 2 ? 34 : 76; unsigned c = cur ? C(ON_PRIMARY_BOX) : C(ON_SURFACE), d = cur ? c : C(ON_SURFACE_VAR);
        y = ML_Y + i * ML_ROW - sc_mus.pos;
        if (y >= cy1 || y + ML_ROW <= cy0) continue;
        if (cur) rrect(18, y + 2, W - 40, ML_ROW - 4, 12, C(PRIMARY_BOX), 256); else { veil(B_ROW + i, 18, y + 2, W - 40, ML_ROW - 4, 12); if (i + 1 < n) line(a, y + ML_ROW - 1, W - 38 - a); }
        if (m_view == 2) { pd_row(i, y, cur); continue; }
        if (cur) sym(38, y + 14, SY_graphic_eq, c); else { snprintf(b, sizeof b, "%d", i + 1); textr(&f_small, 60, y + (52 - f_small.h) / 2, b, d); }
        if (m_view) { text(&f_txt, a, y + (52 - f_txt.h) / 2, clip(&f_txt, r_st[i].name, W - 200), c); if (cur && !m_paused) textr(&f_small, W - 40, y + (52 - f_small.h) / 2, "in onda", c); continue; }
        m_name(t, sizeof t, i); text(&f_txt, a, y + (52 - f_txt.h) / 2, clip(&f_txt, t, W - 360), c);
        strlcpy(t, m_path[i], sizeof t); if ((q = strrchr(t, '/'))) *q = 0;
        textr(&f_small, W - 40, y + (52 - f_small.h) / 2, clip(&f_small, base(t), 240), d);
    }
    cy0 = sy0; cy1 = sy1; bar(&sc_mus);
}
int m_now(char *t, int n, const char **sub)      // per il centro di controllo: che cosa c'e' da sentire
{
    if (!m_has()) return 0;
    m_title(t, n, m_cur); *sub = m_src == 2 ? (m_playing() ? pd_now.show : "Podcast in pausa") : m_src ? (m_playing() ? "Radio in onda" : "Radio in pausa") : m_playing() ? "Musica in riproduzione" : "Musica in pausa";
    return 1;
}
#include "podcast.h"
static int m_action(int id)
{
    if (pd_action(id)) return 1;
    if (id >= B_ROW) { if (scr != S_MUSIC) return 0; m_play(id - B_ROW); return 1; }
    switch (id) {
    case B_MUSIC: go(S_MUSIC); break;
    case B_MPREV: m_skip(-1); break;
    case B_MPLAY: m_toggle(); break;
    case B_MNEXT: m_skip(1); break;
    case B_MSHUF: m_shuf = !m_shuf; if (m_pid && !m_src) m_cmd(m_shuf ? "C 1\n" : "C 0\n"); save_conf(); inval_all(); break;
    case B_CCMUSIC: go(S_MUSIC); break;
    case B_MRADIO: m_view = !m_view; if (m_view) r_load(); sc_mus.pos = sc_mus.v = 0; inval_all(); break;
    default: return 0;
    }
    return 1;
}
// ---------------------------------------------------------- quello che chiama il sistema
static void mu_layout(void) { if (scr == S_POD) pd_layout(); else m_layout(); }
static void mu_draw(void) { if (scr == S_POD) sr_draw(); else m_draw(); }
static const char *mu_title(char *b, int n) { return scr == S_POD || m_view == 2 ? "Podcast" : m_view ? "Radio" : "Musica"; }
static int mu_back(void)
{
    if (scr == S_POD) { if (!sr_back()) { m_view = 1; if (!r_n) r_load(); go(S_MUSIC); } return 1; }
    if (m_view == 2) { pd_home(); return 1; }
    return 0;
}
static int mu_kb(void) { return scr == S_POD && SR.edit; }
static const char *mu_typing(void) { return SR.in; }
static struct scroll *mu_scroller(void) { return scr == S_POD ? &sc_sr : &sc_mus; }
static void mu_leave(int to) { if (to != S_POD) SR.edit = 0; }
static void mu_enter(int from) { if (scr == S_MUSIC) m_scan(); }
static int mu_touch(int ev, int x, int y) { if (ev == T_DOWN && scr == S_MUSIC) m_seek(x, y); return 0; }
static void mu_reaped(int pid) { m_reaped(pid); pd_reaped(pid); }
static void mu_sleep(int on) { if (on == 2) m_tick(); }          // a schermo spento la musica continua
static int mu_open(const char *path, int from) { if (!m_is(path)) return 0; m_open(path); return 1; }
static int mu_line(int where, char *o, int n) { char t[60]; if (where == L_BED || !m_playing()) return 0; m_title(t, sizeof t, m_cur); return snprintf(o, n, "%s: %s", m_kind(), t); }
static void mu_stop(void) { pd_mark(); sr_quit(); if (m_pid) kill(m_pid, SIGTERM); if (m_in >= 0) close(m_in); if (m_ev >= 0) close(m_ev); m_pid = 0; m_in = m_ev = -1; }
static void mu_find(int load)
{
    static char f[sizeof pd_fl]; char t[260], b[M_PATH], *e, *l, *nm, *u; int i, k, n;
    if (load) { m_scan(); r_load(); pd_follows(); return; }
    for (i = k = 0; i < m_n && k < 6; i++) {
        strlcpy(b, m_path[i], sizeof b); if ((e = strrchr(b, '/'))) *e = 0;
        m_name(t, 200, i); n = strlen(t); snprintf(t + n, sizeof t - n, " %s", base(b));    // il nome e la cartella (l'album)
        if (fd_all(t)) { t[n] = 0; fd_add("Brano", i, t, strcmp(base(b), "Musica") ? base(b) : ""); k++; }
    }
    for (i = k = 0; i < r_n && k < 4; i++) if (fd_all(r_st[i].name)) { fd_add("Radio", 1000 + i, r_st[i].name, ""); k++; }
    memcpy(f, pd_fl, sizeof f); for (l = f, i = k = 0; k < 4 && next_pair(&l, &nm, &u, sizeof pd_feed); i++) if (fd_all(nm)) { fd_add("Podcast", 2000 + i, nm, ""); k++; }
}
static int mu_found(int i)
{
    if (i == -1) { if (m_view != 2) m_view = 0; return 0; }
    if (i == -2) { m_view = 1; r_load(); go(S_MUSIC); sc_mus.pos = 0; return 1; }
    if (i < 0) return 0;
    if (i >= 2000) { go(S_POD); pd_own(); pd_open(i - 2000); return 1; }
    m_view = i >= 1000; m_play_from(m_view, i % 1000); go(S_MUSIC); return 1;
}
static const struct ap_word mu_words[] = {{B_MUSIC, "Musica", "canzoni brani mp3 audio ascoltare"}, {B_MRADIO, "Radio", "stazioni ascoltare"}, {B_POD, "Podcast", "puntate ascoltare"}, {0}};
APP = {APP_HEAD("musica", "Musica"), .home = B_MUSIC, .ord = 60, .scr = {S_MUSIC, S_POD}, .words = mu_words, .find_ord = 60, .ev = {&m_ev}, .sym = &ic_music_note, .hue = 7, .stop = mu_stop, .close = m_quit, .save = pd_mark, .leave = mu_leave, .enter = mu_enter,
    .layout = mu_layout, .draw = mu_draw, .title = mu_title, .action = m_action, .back = mu_back, .kb = mu_kb, .key = sr_key, .typing = mu_typing, .scroller = mu_scroller, .touch = mu_touch, .tick = m_tick, .reaped = mu_reaped,
    .line = mu_line, .open = mu_open, .hush = m_pause, .sleep = mu_sleep, .find = mu_find, .found = mu_found};
