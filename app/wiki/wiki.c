// wiki.c - l'app Wiki: l'enciclopedia (it.wikipedia.org), il dizionario (Wikizionario) e il traduttore (MyMemory). Cerca, scarica e ripulisce
// tutto il browser (nw_start, in leggi.h del sistema); le voci si leggono nel lettore del sistema. Dal lettore, qualunque cosa si legga, una
// parola tenuta premuta si cerca nel dizionario e un pezzo di testo si traduce: sono i servizi wk_word e wk_trad.
#include "ipadui.h"
#include "icona.h"
enum { WK_ENC, WK_DIC, WK_TR };                 // le tre parti
static int wk_part, wk_was = -1, wk_auto;       // wk_was: la parte che si usava prima di essere chiamati dal lettore; wk_auto: la voce si apre da sola
static int tr_l, tr_rev;                        // Traduttore: la lingua, e se si traduce verso l'italiano
#define SR_Y (TOPH + (wk_part == WK_TR ? 124 : 70))     // nel Traduttore sotto il testo ci sono le lingue
#define SR_LEN (wk_part == WK_TR ? 420 : 80)
#define SR_APP "wiki"
#define SR_SYM (wk_part == WK_TR ? SY_translate : wk_part ? SY_dictionary : SY_language)
#include "comune/ricerca.h"
#define WK_OUT RUNDIR "/wiki.dat"
#define WK_ART RUNDIR "/voce.dat"
static const char *const tr_name[4] = {"Inglese", "Francese", "Spagnolo", "Tedesco"}, *const tr_code[4] = {"en", "fr", "es", "de"};
static const char *wk_name(void) { static const char *const t[3] = {"Wikipedia", "Dizionario", "Traduttore"}; return t[wk_part]; }

// ---------------------------------------------------------- la ricerca
static const char *sr_say(int w)
{
    static const char *const t[3][6] = {
        {"Cerca in Wikipedia: tocca qui", "Cosa cerchi? Scrivi e premi Invio", "Cerco...", "Nessuna voce trovata", 0, "L'enciclopedia libera, in italiano."},
        {"Cerca una parola: tocca qui", "Scrivi una parola e premi Invio", "Cerco...", "Nessuna voce trovata", 0, "Il Wikizionario. Nei libri basta tenere premuta una parola."},
        {"Traduci una frase: tocca qui", "Scrivi una frase e premi Invio", "Traduco...", "Nessuna voce trovata", 0, "Il testo viene mandato a MyMemory, un servizio gratuito."}};
    return w == SR_NAME ? wk_name() : t[wk_part][w];
}
static void sr_ask(const char *q)
{
    static char t[460];
    nw_err[0] = 0; if (!*q) { sr_stop(); return; }
    if (wk_part == WK_TR) { snprintf(t, sizeof t, tr_rev ? "%s|it\n%s" : "it|%s\n%s", tr_code[tr_l], q); sr_run(1, "tr", t, WK_OUT); }
    else sr_run(1, wk_part ? "dc" : "wc", q, WK_OUT);
}
static int sr_hot(int i) { return sr_job == 2 && sr_sel == i; }
static int sr_wait(void) { return sr_job != 0; }
static const char *sr_tag(int i, unsigned *c) { return 0; }

// ---------------------------------------------------------- le voci
static void wk_url(char *o, int n, const char *key)     // l'indirizzo della voce, per aprirla in Internet
{
    int l = snprintf(o, n, "https://it.%s.org/wiki/", wk_part ? "wiktionary" : "wikipedia");
    for (; *key && l < n - 4; key++) {
        unsigned char c = *key == ' ' ? '_' : *key;
        if (c > 127 || c == '%' || c == '?' || c == '#' || c == '"') { o[l++] = '%'; o[l++] = "0123456789ABCDEF"[c >> 4]; o[l++] = "0123456789ABCDEF"[c & 15]; } else o[l++] = c;
    }
    o[l] = 0;
}
static void tr_open(int i)                      // la traduzione a tutta pagina, col testo di partenza
{
    const char *s = SR.it[i].desc; int n = strlen(s), l = n; char t[72];
    if (l > 60) for (l = 57; l && (s[l] & 0xC0) == 0x80; l--) ;
    memcpy(t, s, l); strcpy(t + l, l < n ? "..." : "");                 // il titolo e' il testo di partenza, accorciato
    bk_take(S_WIKI); n = snprintf(bk_txt, BK_TXT, "# %s\n## %s\n%s\n", t, tr_rev ? "Italiano" : tr_name[tr_l], SR.it[i].title);
    if (s[l]) n += snprintf(bk_txt + n, BK_TXT - n, "\n## Testo di partenza\n%s\n", s);
    bk_len = n; memset(bk_txt + n, 0, 8); bk_show(S_WIKI, "Traduzione", "");
}
static void wk_tap(int i)
{
    if (i >= 600) {                             // le lingue: si ritraduce subito
        if (i == 604) tr_rev = !tr_rev; else tr_l = i - 600;
        if (!SR.edit && SR.q[0]) { sr_set(SR.q); sr_search(); } else SR.n = SR.done = 0;
        inval_all(); return;
    }
    if (i < 0 || i >= SR.n) return;
    if (SR.edit) { SR.edit = 0; shift = 0; }
    if (wk_part == WK_TR) { tr_open(i); return; }
    wk_auto = 0; sr_sel = i; sr_run(2, wk_part ? "dp" : "wp", SR.it[i].key, WK_ART);
    if (!sr_pid) { say(nw_err); sr_sel = -1; } else say("Apro la voce...");
    inval_all();
}
static void wk_reaped(int pid)
{
    static char url[400]; int job = sr_job;
    if (!pid || pid != sr_pid) return;
    sr_pid = sr_job = 0;
    if (job == 1) { sr_got(WK_OUT); if (scr == S_WIKI && wk_part == WK_TR && SR.n && width(&f_txt, SR.it[0].title) > W - 66) wk_tap(0); return; }     // una frase lunga si legge meglio a tutta pagina
    if (scr != S_WIKI) return;
    if (bk_article(S_WIKI, WK_ART, 0, 0)) {
        wk_url(url, sizeof url, wk_auto ? SR.q : sr_sel >= 0 && sr_sel < SR.n ? SR.it[sr_sel].key : "");
        rt_thru = wk_auto; bk_show(S_WIKI, wk_name(), url);        // la parola cercata dal lettore: "Indietro" torna subito li'
    } else if (wk_auto) { wk_auto = 0; sr_search(); inval_all(); }      // la parola esatta non c'e': quelle simili
    else { say(nw_err); sr_sel = -1; inval_all(); }
}

// ---------------------------------------------------------- chiamati dal lettore, da Internet e da Cerca
static void wk_go(int part)                     // si apre su quella parte, vuota
{
    if (wk_was < 0) wk_was = wk_part;
    sr_stop(); wk_part = part; wk_auto = 0; go(S_WIKI); SR.edit = SR.n = SR.done = 0; SR.err[0] = 0; sr_sel = -1; sc_sr.pos = sc_sr.v = 0;
}
int wk_word(const char *w)
{
    wk_go(WK_DIC); wk_auto = 1; sr_set(w); strcpy(SR.q, SR.in); sr_run(2, "dp", w, WK_ART); if (!sr_pid) sr_fail();
    inval_all(); return 1;
}
static int tr_guess(const char *s)              // in che lingua e' scritto: 0 italiano, poi come tr_code; -1 non si capisce
{
    static const char *const w[5] = {" il lo la gli le di che e è un una per non con sono del della dei nel si come più ma ", " the of and to in is that it for was with are this on not be by from ",
        " le les des est et une dans pour que pas qui sur au du il ", " el los las de que y en una por con para es del se no ", " der die und das ist nicht den mit ein eine zu von im auf für sich "};
    int n[5] = {0, 0, 0, 0, 0}, i, b = 0; char t[20];
    while (*s) {
        int k = 1; t[0] = ' ';
        while (*s && ((unsigned char)*s >= 128 || (*s | 32) >= 'a') && (*s | 32) != 127) { if (k < 16) t[k++] = *s >= 'A' && *s <= 'Z' ? *s + 32 : *s; s++; }
        if (k > 1 && k < 16) { t[k] = ' '; t[k+1] = 0; for (i = 0; i < 5; i++) n[i] += strstr(w[i], t) != 0; }
        if (*s) s++;
    }
    for (i = 1; i < 5; i++) if (n[i] > n[b]) b = i;
    return n[b] ? b : -1;
}
int wk_trad(const char *s)
{
    static char t[424]; int web = scr == S_WEB, n = strlen(s), g, big = n > 420;
    if (!n) return 1;
    if (big) { for (n = 420; n > 300 && s[n] != ' '; n--) ; while (n && (s[n] & 0xC0) == 0x80) n--; }
    memcpy(t, s, n); t[n] = 0;
    g = tr_guess(t); if (g < 0) g = web || bk_it ? 0 : 1;
    wk_go(WK_TR); tr_rev = g > 0; if (g) tr_l = g - 1;
    sr_set(t); sr_search(); inval_all();
    if (big) say("Traduco solo l'inizio: è troppo lungo");
    return 1;
}
static void wk_lookup(int k, const char *q) { wk_go(k ? WK_DIC : WK_ENC); sr_set(q); sr_search(); inval_all(); }

// ---------------------------------------------------------- schermata
static void wk_set(int part)                    // la stessa parola, dall'altra parte
{
    if (wk_part == part) return;
    wk_part = part; sr_stop(); wk_auto = 0; sr_sel = -1; SR.n = SR.done = 0; SR.err[0] = 0;
    if (!SR.edit) { sr_set(SR.q); if (SR.il) sr_search(); }
    inval_all();
}
static void wk_open(void)
{
    go(S_WIKI); sc_sr.pos = 0;
    if (!SR.q[0]) { SR.edit = 1; SR.in[SR.il = 0] = 0; shift = 1; inval_all(); }
}
static void wk_layout(void)
{
    static const char *const m[3] = {SY_language " Enciclopedia", SY_dictionary " Dizionario", SY_translate " Traduttore"}; int i, w = (W - 24) / 6;
    if (scr == S_READ) { bk_nav(B_BWEB, SY_language " Sito"); return; }
    sr_layout(); for (i = 0; i < 3; i++) nav(B_WKDICT + i, 450 + i * 190, 184, wk_part == i ? ST_NORM : ST_TXT, m[i]);
    if (wk_part != WK_TR) return;
    add(B_ROW + 604, 12, TOPH + 64, w * 2 - 6, 46, ST_OUT, tr_rev ? SY_swap_horiz "  In italiano da" : SY_swap_horiz "  Dall'italiano in");
    for (i = 0; i < 4; i++) add(B_ROW + 600 + i, 12 + w * (i + 2), TOPH + 64, w - 6, 46, tr_l == i ? ST_CHON : ST_CHIP, tr_name[i]);
}
static const char *wk_title(char *b, int n) { return wk_name(); }
static int wk_action(int id)
{
    if (scr == S_WIKI && id >= B_ROW) { wk_tap(id - B_ROW); return 1; }
    if (id == B_WIKI) { wk_open(); return 1; }
    if (id >= B_WKDICT && id < B_WKDICT + 3) { wk_set(id - B_WKDICT); return 1; }
    return scr == S_WIKI && sr_action(id);
}
static void wk_leave(int to)
{
    if (to != S_WIKI) SR.edit = 0;
    if (to == S_WIKI || (to == S_READ && bk_from == S_WIKI)) return;
    if (wk_was >= 0) { wk_part = wk_was; wk_was = -1; sr_quit(); }      // com'era prima di essere chiamati
}
static int wk_back(void) { return scr == S_WIKI && sr_back(); }
static int wk_kb(void) { return scr == S_WIKI && SR.edit; }
static const char *wk_typing(void) { return wk_part == WK_TR && tr_rev ? 0 : SR.in; }       // in un'altra lingua, niente parole italiane
static struct scroll *wk_scroller(void) { return scr == S_WIKI ? &sc_sr : 0; }
static int wk_found(int i) { if (i >= 0) return 0; if (wk_part != -1 - i) sr_quit(); wk_part = -1 - i; wk_open(); return 1; }
static const struct ap_word wk_words[] = {{B_WIKI, "Wikipedia", "wiki enciclopedia"}, {B_WIKI, "Dizionario", "significato parole wikizionario"}, {B_WIKI, "Traduttore", "tradurre traduzione lingue inglese francese spagnolo tedesco"}, {0}};
APP = {APP_HEAD("wiki", "Wiki"), .home = B_WIKI, .ord = 150, .scr = {S_WIKI}, .words = wk_words, .seek = {"Wikipedia", "Dizionario"}, .seek_w = {140, 142}, .sym = &ic_dictionary, .hue = 2, .stop = sr_stop, .leave = wk_leave,
    .layout = wk_layout, .draw = sr_draw, .title = wk_title, .action = wk_action, .back = wk_back, .kb = wk_kb, .key = sr_key, .typing = wk_typing, .scroller = wk_scroller, .reaped = wk_reaped, .found = wk_found, .lookup = wk_lookup};
