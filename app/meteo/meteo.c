// meteo.c - app Meteo. Le previsioni le scarica motore.c, che gira dentro il browser ("nsfb --app meteo"), da
// open-meteo.com: col Wi-Fi direttamente, altrimenti passando dal PC. La citta' si scrive a mano e resta nei Documenti.
#include "ipadui.h"
#include "icona.h"
#define WX_CITY DOCDIR "/meteo.txt"
#define WX_OUT RUNDIR "/meteo.dat"
#define WX_OLD 1800                             // dopo mezz'ora, riaprendo, si riscarica
static char wx_city[64], wx_in[64], wx_name[64], wx_where[80], wx_err[80]; static int wx_il, wx_edit, wx_pid, wx_ok, wx_n;
static long wx_at;                              // quando e' arrivata l'ultima previsione
static int wx_now[6];                           // temperatura, percepita, umidita', vento (per 10), codice, giorno
static struct { long day; int code, max, min, pop; } wx_d[6];
static int wx_deg(int t) { return t >= 0 ? (t + 5) / 10 : -((5 - t) / 10); }
static void wx_line(const char **s, char *o, int n) { const char *e = strchr(*s, '\n'); int l = e ? e - *s : (int)strlen(*s); strlcpy(o, *s, imin(n, l + 1)); *s += l + !!e; }
static void wx_load(void)                       // la risposta del programma che scarica
{
    static char b[2048]; char t[96]; const char *s = b; int i, n = rdfile(WX_OUT, b, sizeof b);
    if (n > 4 && !strncmp(b, "ERR ", 4)) { s += 4; wx_line(&s, wx_err, sizeof wx_err); return; }
    if (n < 4 || strncmp(b, "OK\n", 3)) { strlcpy(wx_err, "Il meteo non è arrivato", sizeof wx_err); return; }
    s += 3; wx_line(&s, wx_name, sizeof wx_name); wx_line(&s, wx_where, sizeof wx_where); wx_line(&s, t, sizeof t);
    if (t[0] != 'T') return;
    for (i = 0; i < 6; i++) wx_now[i] = atoi(skip(t, i + 1));
    for (wx_n = 0; wx_n < 6 && s[0] == 'D' && s[1] == ' '; wx_n++) {
        wx_line(&s, t, sizeof t);
        wx_d[wx_n].day = d_from(atoi(t + 2), atoi(t + 7), atoi(t + 10));
        wx_d[wx_n].code = atoi(skip(t, 2)); wx_d[wx_n].max = atoi(skip(t, 3)); wx_d[wx_n].min = atoi(skip(t, 4)); wx_d[wx_n].pop = atoi(skip(t, 5));
    }
    wx_ok = 1; wx_err[0] = 0; wx_at = wall();
}
static void wx_fetch(void)
{
    static char px[64]; static char *av[7];
    if (wx_pid || !wx_city[0]) return;
    if (!exists(NSDIR "/nsfb")) { strlcpy(wx_err, "Il meteo ha bisogno del browser, che non c'è", sizeof wx_err); return; }
    strlcpy(px, wifi_on() ? "-" : "http://" PROXY_IP ":3128", sizeof px);
    av[0] = (char *)NSDIR "/nsfb"; av[1] = (char *)"--app"; av[2] = (char *)"meteo"; av[3] = px; av[4] = (char *)WX_OUT; av[5] = wx_city; av[6] = 0;
    unlink(WX_OUT); wx_err[0] = 0; wx_pid = run_bg(av, 0);
    if (!wx_pid) strlcpy(wx_err, "Il meteo non parte", sizeof wx_err);
}
static void wx_reaped(int pid)
{
    if (!pid || pid != wx_pid) return;
    wx_pid = 0; wx_load();
    if (scr == S_METEO) inval_all(); else if (scr == S_HOME) inval(0, 70, W, 40);
}
static void wx_open(void)
{
    int n = rdfile(WX_CITY, wx_city, sizeof wx_city);
    while (n && (wx_city[n-1] == '\n' || wx_city[n-1] == ' ')) wx_city[--n] = 0;
    go(S_METEO); wx_edit = !wx_city[0]; shift = wx_edit; wx_in[wx_il = 0] = 0;        // dopo go(), che azzera le maiuscole
    if (!wx_ok || wall() - wx_at > WX_OLD) wx_fetch();
}
static const char *wx_text(int c)               // codici WMO
{
    return c == 0 ? "Sereno" : c == 1 ? "Quasi sereno" : c == 2 ? "Poco nuvoloso" : c == 3 ? "Coperto" : c <= 48 ? "Nebbia" : c <= 57 ? "Pioviggine" :
           c <= 65 ? "Pioggia" : c <= 67 ? "Pioggia gelata" : c <= 77 ? "Neve" : c <= 82 ? "Rovesci" : c <= 86 ? "Rovesci di neve" : "Temporale";
}
// ---------------------------------------------------------- disegno
static void wx_pic(int x, int y, int s, int c, int day)         // il tempo che fa: il suo simbolo, nel quadrato della sua tinta
{
    const struct icon *ic = &ic_rainy; int hue = 3;             // pioviggine, pioggia, rovesci
    if (!c) { ic = day ? &ic_sunny : &ic_bedtime; hue = day ? 15 : 5; }
    else if (c <= 2) { ic = day ? &ic_partly_cloudy_day : &ic_partly_cloudy_night; hue = day ? c == 1 ? 15 : 1 : 5; }
    else if (c <= 48) { ic = c == 3 ? &ic_cloud : &ic_foggy; hue = 2; }
    else if (c >= 95) { ic = &ic_thunderstorm; hue = 6; }
    else if ((c >= 71 && c <= 77) || c == 85 || c == 86) { ic = &ic_weather_snowy; hue = 0; }
    app_tile(ic, hue, "", 0, x, y, s, 0);
}
static int wx_big(int x, int y, const char *s, int draw)    // cifre grandi (quelle dell'orologio); restituisce la larghezza
{
    int w = 0; for (; *s; s++) { const struct glyph *g = nfind(*s); if (draw) glyph(&f_num, g, x + w, y + f_num.asc, C(ON_SURFACE)); w += g->adv; } return w;
}
static void wx_temp(int cx, int y, int t)                   // gradi grandi centrati, col cerchietto
{
    char s[12]; int w, x; snprintf(s, sizeof s, "%d", wx_deg(t)); w = wx_big(0, 0, s, 0); x = cx - (w + 34) / 2; wx_big(x, y, s, 1); edge(x + w + 4, y + 36, 30, 30, 15, 4, C(ON_SURFACE));
}
static void wx_fact(int x, int y, int w, const char *s, const char *k, const char *v)       // una riga: simbolo, che cos'e', quanto
{ sym(x, y + 14, s, C(ACCENT)); text(&f_txt, x + 38, y + (52 - f_txt.h) / 2, k, C(ON_SURFACE_VAR)); textr(&f_title, x + w, y + (52 - f_title.h) / 2, v, C(ON_SURFACE)); }
static void wx_layout(void)
{
    nav(B_WXCITY, 292, 190, wx_edit ? ST_NORM : ST_TXT, SY_edit_location_alt " Cambia città"); nav(B_WXREF, 490, 150, wx_pid || !wx_city[0] ? ST_DIS : ST_TXT, SY_refresh " Aggiorna");
}
static void wx_draw(void)
{
    static const char *wn[7] = {"Lunedì", "Martedì", "Mercoledì", "Giovedì", "Venerdì", "Sabato", "Domenica"}; char b[240], h[8], t[8]; int i, port = PORT;
    if (!wx_ok) empty(wx_edit ? TOPH + 90 : TOPH + PG_H / 2 - 110, SY_partly_cloudy_day, wx_pid ? "Chiedo le previsioni..." : !wx_city[0] ? "Di quale città?" : wx_err[0] ? wx_err : "Nessuna previsione",
        !wx_city[0] ? "Scrivi il nome e premi Invio." : wx_pid ? wx_city : "Serve Internet: Wi-Fi acceso, oppure il PC collegato.");
    else {
        int hc = port ? 484 : 372, tx = port ? 500 : 440, x = port ? 40 : 660, w = port ? 320 : 316, dx = port ? 368 : 0, dy = port ? 0 : 56, y = port ? TOPH + 356 : TOPH + 118, n = port ? 3 : 6, dw = (W - 12) / n, y0 = TOPH + hc + 20, dh = port ? (NAVY - y0) / 2 : NAVY - y0;
        card(12, TOPH + 8, W - 24, hc); text(&f_big, 40, TOPH + 22, clip(&f_big, wx_name, W - 80), C(ON_SURFACE));
        hhmm(h, wx_at % 86400); snprintf(b, sizeof b, "%s%saggiornato alle %s%s%s", wx_where, wx_where[0] ? "  •  " : "", h, wx_pid || wx_err[0] ? "  •  " : "", wx_pid ? "aggiorno..." : wx_err);
        text(&f_small, 40, TOPH + 64, clip(&f_small, b, W - 80), !wx_pid && wx_err[0] ? C(WARN) : C(ON_SURFACE_VAR));
        wx_pic(48, TOPH + (port ? 124 : 138), 184, wx_now[4], wx_now[5]); wx_temp(tx, TOPH + (port ? 94 : 108), wx_now[0]);
        textc(&f_big, tx - 190, TOPH + (port ? 262 : 276), 380, 40, wx_text(wx_now[4]), C(ON_SURFACE_VAR));
        snprintf(b, sizeof b, "%d°", wx_deg(wx_now[1])); wx_fact(x, y, w, SY_device_thermostat, "Percepita", b);
        snprintf(b, sizeof b, "%d%%", wx_now[2]); wx_fact(x + dx, y + dy, w, SY_humidity_percentage, "Umidità", b); y += port ? 56 : 112;
        snprintf(b, sizeof b, "%d km/h", wx_deg(wx_now[3])); wx_fact(x, y, w, SY_air, "Vento", b);
        snprintf(b, sizeof b, "%d%%", wx_n ? wx_d[0].pop : 0); wx_fact(x + dx, y + dy, w, SY_umbrella, "Pioggia oggi", b);
        for (i = 0; i < wx_n; i++) {
            int cx = 12 + i % n * dw, cy = y0 + i / n * dh, cw = dw - 12, m = port ? cx + 104 : cx, mw = port ? cw - 110 : cw;
            card(cx, cy, cw, dh - 12); textc(&f_lab, cx, cy + 12, cw, 28, wx_d[i].day == today() ? "Oggi" : wn[d_wd(wx_d[i].day)], C(ON_SURFACE));
            wx_pic(port ? cx + 20 : cx + (cw - 84) / 2, cy + (port ? 52 : 54), 84, wx_d[i].code, 1);
            snprintf(t, sizeof t, "%d°", wx_deg(wx_d[i].max)); textc(&f_big, m, cy + (port ? 50 : 148), mw, 40, t, C(ON_SURFACE));
            snprintf(t, sizeof t, "%d°", wx_deg(wx_d[i].min)); textc(&f_txt, m, cy + (port ? 90 : 186), mw, 28, t, C(ON_SURFACE_VAR));
            if (wx_d[i].pop > 0) { snprintf(t, sizeof t, "%d%%", wx_d[i].pop); w = width(&f_small, t) + 24; sym_at(cx + (cw - w) / 2, cy + (port ? 153 : 225), 18, SY_water_drop, C(ACCENT)); text(&f_small, cx + (cw - w) / 2 + 24, cy + (port ? 153 : 225), t, C(ACCENT)); }
        }
    }
    if (wx_edit) type_bar(SY_location_on, wx_in, "Nome della città, poi Invio");
}
static void wx_key(const struct keydef *k, int sp, int c)
{
    if (sp) { if (k->a == K_HIDE) wx_edit = 0; else if (k->a == K_DEL) wx_in[wx_il = 0] = 0; else return; inval_all(); return; }
    if (c == '\r') {
        while (wx_il && wx_in[wx_il-1] == ' ') wx_in[--wx_il] = 0;
        if (wx_il) {
            strlcpy(wx_city, wx_in, sizeof wx_city); if (put_file(WX_CITY, wx_city, strlen(wx_city))) say("Salvataggio non riuscito");
            if (wx_pid) { KILL(wx_pid, SIGTERM); wx_pid = 0; }          // la risposta di prima non serve piu'
            wx_ok = 0; wx_fetch();
        }
        wx_edit = 0; inval_all(); return;
    }
    if (c == 127) { while (wx_il && (wx_in[wx_il-1] & 0xC0) == 0x80) wx_il--; if (wx_il) wx_il--; wx_in[wx_il] = 0; }
    else if (c >= 32 && wx_il < 48) {
        if (c < 128) wx_in[wx_il++] = c; else if (c < 2048) { wx_in[wx_il++] = 0xC0 | c >> 6; wx_in[wx_il++] = 0x80 | (c & 63); }
        wx_in[wx_il] = 0;
    }
    inval(0, KBY - ADDR_H, W, ADDR_H);
}
static int wx_action(int id)
{
    switch (id) {
    case B_METEO: wx_open(); break;
    case B_WXCITY: wx_edit = !wx_edit; wx_in[wx_il = 0] = 0; shift = wx_edit; inval_all(); break;
    case B_WXREF: wx_fetch(); inval_all(); break;
    default: return 0;
    }
    return 1;
}
static void wx_leave(int to) { wx_edit = 0; }
static int wx_back(void) { if (!wx_edit) return 0; wx_edit = 0; inval_all(); return 1; }
static int wx_kb(void) { return wx_edit; }
static const char *wx_typing(void) { return wx_in; }
static int wx_home(int where, char *o, int n) { return where == L_HOME && wx_ok && wall() - wx_at < 3 * 3600 ? snprintf(o, n, "%s %d°", wx_name, wx_deg(wx_now[0])) : 0; }
static void wx_stop(void) { if (wx_pid) KILL(wx_pid, SIGTERM); wx_pid = 0; }
static const struct ap_word wx_words[] = {{B_METEO, "Meteo", "tempo previsioni pioggia temperatura gradi"}, {0}};
APP = {APP_HEAD("meteo", "Meteo"), .home = B_METEO, .ord = 120, .scr = {S_METEO}, .words = wx_words, .sym = &ic_partly_cloudy_day, .hue = 1, .stop = wx_stop, .leave = wx_leave, .layout = wx_layout, .draw = wx_draw, .action = wx_action,
    .back = wx_back, .kb = wx_kb, .key = wx_key, .typing = wx_typing, .reaped = wx_reaped, .line = wx_home};
