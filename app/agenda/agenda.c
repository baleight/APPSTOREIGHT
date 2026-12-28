// agenda.c - l'app Agenda (calendario): il mese, gli impegni del giorno e i promemoria (suonano come la sveglia). Stanno in
// DOCDIR/agenda.txt, una riga "AAAA-MM-GG OO:MM testo" (l'ora puo' mancare). I compleanni vengono da Contatti, e gli impegni di Google
// Calendar dall'account collegato in AppStorEight, se c'e' (comune/google.h): si vedono e si cercano, ma non si cambiano e non suonano.
#include "ipadui.h"
#include "icona.h"
#include "comune/vcard.h"
#include "comune/google.h"
#define AGF DOCDIR "/agenda.txt"
#define AG_MAX 400
static struct agev { int day; short min; char t[90]; } AG[AG_MAX]; static int ag_n;
static int ag_y = 2026, ag_m = 1, ag_day, ag_sel = -1, ag_edit, ag_il; static char ag_in[90];
#define AG_X0 (PORT ? 20 : 16)                  // griglia del mese
#define AG_Y0 (TOPH + 88)
#define AG_CW (PORT ? 104 : 88)
#define AG_CH (PORT ? 76 : (NAVY - AG_Y0 - 16) / 6)
#define AG_PX (PORT ? 12 : 648)                 // riquadro del giorno
#define AG_PY (PORT ? AG_Y0 + 6 * AG_CH + 16 : TOPH + 8)
#define AG_PW (PORT ? 744 : W - 660)
#define AG_PH (NAVY - AG_PY - 8)
#define AG_TOP 60                               // sotto la data: la prima riga
#define AG_EV 52                                // riga di un impegno
#define AG_EY (AG_PY + AG_TOP)
#define AG_EH (AG_PH - AG_TOP - 8)
static struct scroll sc_ag = {.dir = -1};
#define GE_MAX 2000
static struct { int day; short da, a; const char *t, *dove, *cal; } GE[GE_MAX]; static int ge_n, ge_sel = -1; static char ge_b[600000]; static long ge_v;       // quelli di Google, in ordine come nel file: giorno, dalle, alle (-1: tutto il giorno, o piu' giorni), testo, luogo, calendario
static struct { char k; short i; } RG[80]; static int rg_n;     // le righe del giorno che si guarda: 'c' un compleanno, 'm' un impegno nostro, 'g' uno di Google

static const char *ag_gg(long day) { return g_nm[((day + 4) % 7 + 7) % 7]; }           // il giorno della settimana, anche prima del 1970
static int ag_data(const char *s) { return d_from(imax(1, imin(9999, atoi(s))), imax(1, imin(12, atoi(s + 5))), imax(1, imin(31, atoi(s + 8)))); }         // "AAAA-MM-GG"
static const char *ag_time(const char *s, int *min)                 // "OO:MM" in testa: i minuti, senno' -1
{
    int h = 0, i = 0;
    *min = -1;
    while (s[i] >= '0' && s[i] <= '9' && i < 2) h = h * 10 + s[i++] - '0';
    if (!i || (s[i] != ':' && s[i] != '.') || s[i+1] < '0' || s[i+1] > '5' || s[i+2] < '0' || s[i+2] > '9' || h > 23) return s;
    *min = h * 60 + (s[i+1] - '0') * 10 + s[i+2] - '0'; for (s += i + 3; *s == ' '; s++) ;
    return s;
}
static void ag_add(int day, int min, const char *t)                 // in ordine di giorno e ora
{
    int i;
    if (ag_n == AG_MAX) return;
    for (i = ag_n++; i > 0 && (AG[i-1].day > day || (AG[i-1].day == day && AG[i-1].min > min)); i--) AG[i] = AG[i-1];
    AG[i].day = day; AG[i].min = min; strlcpy(AG[i].t, t, sizeof AG[i].t);
}
static void ag_load(void)
{
    static char b[48000]; char *l, *e; const char *t; int min;
    ag_n = 0; rdfile(AGF, b, sizeof b);
    for (l = b; *l; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        if (strlen(l) < 11 || l[4] != '-' || l[7] != '-') continue;
        for (t = l + 10; *t == ' '; t++) ;
        t = ag_time(t, &min);
        if (*t) ag_add(ag_data(l), min, t);
    }
}
static void ag_save(void)
{
    static char b[48000]; int i, n = 0, y, m, d; char *o;
    for (i = 0; i < ag_n && n < (int)sizeof b - 128; i++) {
        d_civil(AG[i].day, &y, &m, &d); o = two(two(b + n, y / 100), y % 100); *o++ = '-'; o = two(o, m); *o++ = '-'; o = two(o, d); *o++ = ' ';
        if (AG[i].min >= 0) { o = two(o, AG[i].min / 60); *o++ = ':'; o = two(o, AG[i].min % 60); *o++ = ' '; }
        n = o - b; n += snprintf(b + n, 100, "%s\n", AG[i].t);
    }
    if (put_file(AGF, b, n)) say("Salvataggio non riuscito");
}
static int ge_load(void)                        // 1 = sono cambiati
{
    char *l, *e, *f[6]; int da, a;
    if (!gl_nuovo("agenda.txt", &ge_v)) return 0;
    ge_n = 0; ge_sel = -1; ge_b[0] = 0; rdfile(GL_DIR "/agenda.txt", ge_b, sizeof ge_b);
    for (l = ge_b; ge_n < GE_MAX && (e = strchr(l, '\n')); l = e + 1) {
        *e = 0; nw_fields(l, f, 6); if (strlen(f[0]) != 10 || !f[3][0]) continue;
        ag_time(f[1], &da); ag_time(f[2], &a); GE[ge_n].day = ag_data(f[0]); GE[ge_n].da = da; GE[ge_n].a = a; GE[ge_n].t = f[3]; GE[ge_n].dove = f[4]; GE[ge_n++].cal = f[5];
    }
    return 1;
}
static void ge_sotto(int i, char *o, int n)     // la seconda riga: fino a quando, e dove; se non c'e' altro, di quale calendario
{
    int k = 0; o[0] = 0;
    if (GE[i].a >= 0) { char h[8]; hhmm(h, GE[i].a * 60L); k = snprintf(o, n, "fino alle %s", h); }
    if (GE[i].dove[0]) snprintf(o + k, n - k, "%s%s", k ? ", " : "", GE[i].dove); else if (!k) strlcpy(o, GE[i].cal[0] ? GE[i].cal : "Google Calendar", n);
}
static void ge_tutto(int i, char *o, int n)     // per intero
{
    char a[8], b[8]; int k = snprintf(o, n, "%s\n", GE[i].t); hhmm(a, imax(0, GE[i].da) * 60L); hhmm(b, imax(0, GE[i].a) * 60L);
    if (GE[i].da >= 0) k += snprintf(o + k, n - k, GE[i].a >= 0 ? "Dalle %s alle %s" : "Dalle %s, per più giorni", a, b); else k += snprintf(o + k, n - k, GE[i].a >= 0 ? "Fino alle %s" : "Tutto il giorno", b);
    snprintf(o + k, n - k, "%s%s\nDa Google Calendar%s%s", GE[i].dove[0] ? "\n" : "", GE[i].dove, GE[i].cal[0] ? ": " : "", GE[i].cal);
}
static int ag_next(char *o, int n)              // il prossimo impegno di oggi, per la Home; quelli di Google di tutto il giorno solo se non c'e' altro
{
    int i, j, z, now = wall() % 86400 / 60, m = -1; long t = today(); char h[8]; const char *s = 0;
    for (i = 0; i < ag_n && !(AG[i].day == t && (AG[i].min < 0 || AG[i].min >= now)); i++) ;
    for (j = 0, z = -1; j < ge_n && GE[j].day <= t; j++) if (GE[j].day == t) { if (GE[j].da >= now) break; if (z < 0 && GE[j].da < 0) z = j; }
    if (j < ge_n && GE[j].day > t) j = ge_n;
    if (i < ag_n && (j == ge_n || AG[i].min <= GE[j].da)) { s = AG[i].t; m = AG[i].min; } else if (j < ge_n) { s = GE[j].t; m = GE[j].da; } else if (z >= 0) s = GE[z].t;
    if (s) { if (m < 0) snprintf(o, n, "Oggi: %s", s); else { hhmm(h, m * 60L); snprintf(o, n, "Oggi alle %s: %s", h, s); } return 1; }
    if (co_bday(t, 0, o + 6, n - 6)) { memcpy(o, "Oggi: ", 6); return 1; }
    return 0;
}
static void ag_tick(void)                       // il promemoria suona al minuto giusto, anche a schermo spento
{
    static long last = -1; static char l[96]; long m; int i;
    if (wall() < 1700000000) return;
    m = wall() / 60; if (m == last) return;
    if (last >= 0) for (i = 0; i < ag_n; i++) if (AG[i].min >= 0 && AG[i].day * 1440L + AG[i].min == m) { strlcpy(l, AG[i].t, sizeof l); ck_ring("Promemoria", l); break; }
    last = m;
}
static long ag_first(void) { long f = d_from(ag_y, ag_m, 1); return f - d_wd(f); }       // il lunedi' in alto a sinistra
static void ag_go(long day) { int d; ag_day = day; d_civil(day, &ag_y, &ag_m, &d); ag_sel = ge_sel = -1; sc_ag.pos = sc_ag.v = 0; }
static void ag_righe(void)                      // prima i compleanni, poi gli impegni per ora
{
    int i, j; for (rg_n = 0; rg_n < 20 && co_bday(ag_day, rg_n, 0, 0); rg_n++) { RG[rg_n].k = 'c'; RG[rg_n].i = rg_n; }
    for (i = 0; i < ag_n && AG[i].day < ag_day; i++) ;
    for (j = 0; j < ge_n && GE[j].day < ag_day; j++) ;
    while (rg_n < (int)(sizeof RG / sizeof RG[0])) {
        int a = i < ag_n && AG[i].day == ag_day, b = j < ge_n && GE[j].day == ag_day;
        if (!a && !b) break;
        if (a && (!b || AG[i].min <= GE[j].da)) { RG[rg_n].k = 'm'; RG[rg_n++].i = i++; } else { RG[rg_n].k = 'g'; RG[rg_n++].i = j++; }
    }
}
static int ag_riga(void) { int r; for (r = 0; r < rg_n; r++) if ((RG[r].k == 'm' && RG[r].i == ag_sel) || (RG[r].k == 'g' && RG[r].i == ge_sel)) return r; return -1; }       // quella scelta
static void ag_vedi(void) { int r; ag_righe(); if ((r = ag_riga()) >= 0) sc_ag.pos = imax(0, (r + 1) * AG_EV - AG_EH); }        // in vista, venendo da fuori
static void ag_layout(void)
{
    int i;
    nav(B_APREV, 292, 120, ST_TXT, SY_chevron_left " Mese"); nav(B_ATODAY, 420, 100, ST_TXT, SY_today " Oggi"); nav(B_ANEXT, 528, 120, ST_TXT, "Mese " SY_chevron_right);
    nav(B_ANEW, 690, 190, ag_edit ? ST_NORM : ST_ACC, SY_add " Nuovo impegno"); nav(B_ADEL, 888, 128, ag_sel >= 0 ? ST_RED : ST_DIS, SY_delete " Elimina");
    if (ag_edit) return;                        // c'e' la tastiera
    for (i = 0; i < 42; i++) add(B_ROW + i, AG_X0 + i % 7 * AG_CW, AG_Y0 + i / 7 * AG_CH, AG_CW, AG_CH, ST_ROW, 0);
    ag_righe(); sc_ag.x = AG_PX; sc_ag.y = AG_EY; sc_ag.w = AG_PW; sc_ag.h = AG_EH; sc_ag.max = imax(0, rg_n * AG_EV - AG_EH); sc_ag.pos = imax(0, imin(sc_ag.pos, sc_ag.max));
    for (i = sc_ag.pos / AG_EV; i < rg_n && i * AG_EV - sc_ag.pos < AG_EH; i++) { int a = AG_EY + i * AG_EV - sc_ag.pos, b = imin(a + AG_EV, AG_EY + AG_EH); a = imax(a, AG_EY); if (b > a) add(B_ROW + 100 + i, AG_PX + 6, a, AG_PW - 12, b - a, ST_ROW, 0); }
}
static void ag_draw(void)
{
    static const char *wn[7] = {"lun", "mar", "mer", "gio", "ven", "sab", "dom"}; char b[700], h[8]; int i, k, y, m, d, r, sy0 = cy0, sy1 = cy1; long first = ag_first(), t = today(); const struct font *f; const char *s;
    card(12, TOPH + 8, 7 * AG_CW + 2 * (AG_X0 - 12), AG_Y0 - TOPH + 6 * AG_CH - 4);
    snprintf(b, sizeof b, "%s %d", m_nm[ag_m - 1], ag_y); b[0] -= 'a' - 'A'; textc(&f_big, AG_X0, TOPH + 16, 7 * AG_CW, 40, b, C(ON_SURFACE));
    for (i = 0; i < 7; i++) textc(&f_small, AG_X0 + i * AG_CW, AG_Y0 - 26, AG_CW, 20, wn[i], i > 4 ? C(TERTIARY) : C(ON_SURFACE_VAR));
    for (i = 0; i < 42; i++) {
        long day = first + i; int x = AG_X0 + i % 7 * AG_CW, cy = AG_Y0 + i / 7 * AG_CH, cw = AG_CW, ch = AG_CH, ne = 0, nb = 0, on = day == ag_day;
        d_civil(day, &y, &m, &d);
        if (on) rrect(x + 2, cy + 2, cw - 4, ch - 4, 16, C(PRIMARY_BOX), 256); else veil(B_ROW + i, x + 2, cy + 2, cw - 4, ch - 4, 16);
        if (day == t) disk(x + cw / 2, cy + 26, 18, C(PRIMARY));
        snprintf(b, sizeof b, "%d", d); textc(day == t ? &f_lab : &f_txt, x, cy + 12, cw, 28, b, day == t ? C(ON_PRIMARY) : on ? C(ON_PRIMARY_BOX) : m == ag_m ? C(ON_SURFACE) : C(OUTLINE));
        while (ne < 4 && co_bday(day, ne, 0, 0)) ne++;
        nb = ne; for (k = 0; k < ag_n; k++) ne += AG[k].day == day;
        for (k = 0; k < ge_n && GE[k].day <= day && ne < 4; k++) ne += GE[k].day == day;
        for (k = 0; k < ne && k < 4; k++) rrect(x + cw / 2 - (imin(ne, 4) * 12 - 4) / 2 + k * 12, cy + ch - 20, 8, 8, 4, k < nb ? C(TERTIARY) : C(ACCENT), 256);        // i compleanni, poi gli impegni
    }
    card(AG_PX, AG_PY, AG_PW, AG_PH);
    d_civil(ag_day, &y, &m, &d); snprintf(b, sizeof b, "%s %d %s", ag_gg(ag_day), d, m_nm[m - 1]); b[0] -= 'a' - 'A';
    text(&f_title, AG_PX + 20, AG_PY + 18, b, C(ON_SURFACE));
    if (ag_edit) ag_righe();                    // la disposizione non l'ha fatto
    cy0 = imax(cy0, AG_EY); cy1 = imin(cy1, AG_EY + AG_EH);
    for (r = sc_ag.pos / AG_EV; r < rg_n; r++) {
        int on = r == ag_riga(), g = RG[r].k == 'g', x = AG_PX + 80; unsigned c; k = RG[r].i;
        if ((y = AG_EY + r * AG_EV - sc_ag.pos) >= cy1) break;
        if (on) rrect(AG_PX + 6, y + 2, AG_PW - 12, AG_EV - 4, 12, C(PRIMARY_BOX), 256); else veil(B_ROW + 100 + r, AG_PX + 6, y + 2, AG_PW - 12, AG_EV - 4, 12);
        if (RG[r].k == 'c') { co_bday(ag_day, k, b, sizeof b); f = width(&f_txt, b) > AG_PW - 72 ? &f_small : &f_txt; sym(AG_PX + 20, y + (AG_EV - 24) / 2, SY_cake, C(TERTIARY)); text(f, AG_PX + 56, y + (AG_EV - f->h) / 2, clip(f, b, AG_PW - 72), C(ON_SURFACE)); continue; }
        c = on ? C(ON_PRIMARY_BOX) : C(ACCENT); m = g ? GE[k].da : AG[k].min;
        if (m >= 0) { hhmm(h, m * 60L); text(&f_lab, AG_PX + 20, y + (AG_EV - f_lab.h) / 2, h, c); } else sym(AG_PX + 28, y + (AG_EV - 24) / 2, SY_event, c);
        if (g) ge_sotto(k, b, sizeof b);
        text(&f_txt, x, g ? y + 5 : y + (AG_EV - f_txt.h) / 2, clip(&f_txt, g ? GE[k].t : AG[k].t, AG_PW - 98), on ? c : C(ON_SURFACE)); if (g) text(&f_small, x, y + 28, clip(&f_small, b, AG_PW - 98), on ? c : C(ON_SURFACE_VAR));
    }
    cy0 = sy0; cy1 = sy1; bar(&sc_ag);
    if (!rg_n) { sym(AG_PX + AG_PW / 2 - 12, AG_PY + 96, SY_event_available, C(ON_SURFACE_VAR)); textc(&f_txt, AG_PX, AG_PY + 128, AG_PW, 30, "Nessun impegno", C(ON_SURFACE_VAR)); }
    if ((r = ag_riga()) >= 0 && (ge_sel >= 0 || width(&f_txt, AG[ag_sel].t) > AG_PW - 98)) {         // quello scelto non sta nella sua riga: per intero, in fondo
        int h_; if (ge_sel >= 0) ge_tutto(ge_sel, b, sizeof b); s = ge_sel >= 0 ? b : AG[ag_sel].t; h_ = para_h(&f_txt, AG_PW - 56, s) + 26;
        y = AG_PY + AG_PH - h_ - 10; if (AG_EY + (r + 1) * AG_EV - sc_ag.pos > y) y = AG_EY - 4;      // senza coprire la riga
        rrect(AG_PX + 10, y, AG_PW - 20, h_, 16, C(BOX_HIGHEST), 256); para(&f_txt, AG_PX + 28, y + 13, AG_PW - 56, s, C(ON_SURFACE));
    }
    if (ag_edit) type_bar(SY_event, ag_in, PORT ? "Ora (se serve) e testo: 18:30 Cena. Poi Invio." : "Ora (se serve) e testo, per esempio: 18:30 Cena. Poi Invio.");
}
static void ag_key(const struct keydef *k, int sp, int c)
{
    if (sp) { if (k->a == K_HIDE) ag_edit = 0; else if (k->a == K_DEL) ag_in[ag_il = 0] = 0; else return; inval_all(); return; }
    if (c == '\r') { int min; const char *t = ag_time(ag_in, &min); if (*t) { ag_add(ag_day, min, t); ag_save(); } ag_edit = 0; inval_all(); return; }
    if (c == 127) { while (ag_il && (ag_in[ag_il-1] & 0xC0) == 0x80) ag_il--; if (ag_il) ag_il--; ag_in[ag_il] = 0; }
    else if (c >= 32 && ag_il < (int)sizeof ag_in - 4) {
        if (c < 128) ag_in[ag_il++] = c; else if (c < 2048) { ag_in[ag_il++] = 0xC0 | c >> 6; ag_in[ag_il++] = 0x80 | (c & 63); }
        ag_in[ag_il] = 0;
    }
    inval(0, KBY - ADDR_H, W, ADDR_H);
}
static int ag_action(int id)
{
    if (scr == S_AGENDA && id >= B_ROW) {
        int i = id - B_ROW;
        if (i < 42) ag_go(ag_first() + i);
        else if ((i -= 100) < 0 || i >= rg_n) return 1;
        else if (RG[i].k == 'c') { i = co_bday(ag_day, RG[i].i, 0, 0); if (i) co_look(i - 1); return 1; }
        else if (RG[i].k == 'g') { ge_sel = ge_sel == RG[i].i ? -1 : RG[i].i; ag_sel = -1; }
        else { ag_sel = ag_sel == RG[i].i ? -1 : RG[i].i; ge_sel = -1; }
        inval_all(); return 1;
    }
    switch (id) {
    case B_AGENDA: ag_load(); ge_load(); ag_go(today()); ag_edit = 0; go(S_AGENDA); break;
    case B_APREV: ag_go(d_from(ag_y - (ag_m == 1), ag_m == 1 ? 12 : ag_m - 1, 1)); inval_all(); break;
    case B_ANEXT: ag_go(d_from(ag_y + (ag_m == 12), ag_m == 12 ? 1 : ag_m + 1, 1)); inval_all(); break;
    case B_ATODAY: ag_go(today()); inval_all(); break;
    case B_ANEW: ag_edit = !ag_edit; ag_in[ag_il = 0] = 0; shift = 0; inval_all(); break;
    case B_ADEL: if (ag_sel >= 0) { ask(id, "Eliminare l'impegno?", 0, "Elimina", 1); strlcpy(dlg.l2, AG[ag_sel].t, sizeof dlg.l2); } break;
    default: return 0;
    }
    return 1;
}
static int ag_confirm(int act)
{
    if (act != B_ADEL) return 0;
    if (ag_sel >= 0 && ag_sel < ag_n) { memmove(AG + ag_sel, AG + ag_sel + 1, (ag_n - ag_sel - 1) * sizeof AG[0]); ag_n--; ag_save(); }
    ag_sel = -1; return 1;
}
#include "ics.h"

// ---------------------------------------------------------- quello che chiama il sistema
int ag_show(long day) { ag_action(B_AGENDA); ag_go(day); inval_all(); return 1; }       // da Contatti
static void ag_leave(int to) { if (to != S_AGENDA) ag_edit = 0; }
static int ag_reopen(int s) { go(S_AGENDA); return 1; }         // sul giorno che si guardava
static void ag_start(void) { ag_load(); ge_load(); }
static void ag_second(void) { if (ge_load() && scr == S_AGENDA) inval_all(); }          // il sistema ha scaricato quelli nuovi
static struct scroll *ag_scroller(void) { return ag_edit ? 0 : &sc_ag; }
static int ag_back(void) { if (!ag_edit) return 0; ag_edit = 0; inval_all(); return 1; }
static int ag_kb(void) { return ag_edit; }
static const char *ag_typing(void) { return ag_in; }
static int ag_line(int where, char *o, int n) { return ag_next(o, n) ? strlen(o) : 0; }
static void ag_sleep(int on) { if (on == 2) ag_tick(); }
static int ag_open(const char *path, int from) { if (!is_ext(path, ".ics")) return 0; ic_file(path); return 1; }
static void ag_find(int load)                   // prima i futuri, dal piu' vicino; anche per data: "domani", "27 dicembre"
{
    char t[640], b[120]; int i, k, n, pass, y, m, g, day = today();
    if (load) { if (!ag_edit) ag_load(); return; }
    for (pass = k = 0; pass < 2; pass++) for (i = pass ? ag_n - 1 : 0; pass ? i >= 0 : i < ag_n; i += pass ? -1 : 1) {
        if ((AG[i].day < day) != pass || k == 6) continue;
        d_civil(AG[i].day, &y, &m, &g); n = snprintf(b, sizeof b, "%s %d %s %d", ag_gg(AG[i].day), g, m_nm[m-1], y); b[0] -= 'a' - 'A';
        if (AG[i].min >= 0) { strcpy(b + n, ", ore "); hhmm(b + n + 6, AG[i].min * 60L); }
        snprintf(t, sizeof t, "%s %s%s", AG[i].t, b, AG[i].day == day ? " oggi" : AG[i].day == day + 1 ? " domani" : "");
        if (fd_all(t)) { fd_add("Agenda", i, AG[i].t, b); k++; }
    }
    for (pass = k = 0; pass < 2; pass++) for (i = pass ? ge_n - 1 : 0; pass ? i >= 0 : i < ge_n; i += pass ? -1 : 1) {       // e quelli di Google: di uno che si ripete solo la prossima volta
        static int ga[6]; int j;
        if ((GE[i].day < day) != pass || k == 6) continue;
        for (j = 0; j < k && strcmp(GE[ga[j]].t, GE[i].t); j++) ;
        if (j < k) continue;
        d_civil(GE[i].day, &y, &m, &g); n = snprintf(b, sizeof b, "%s %d %s %d", ag_gg(GE[i].day), g, m_nm[m-1], y); b[0] -= 'a' - 'A';
        if (GE[i].da >= 0) { strcpy(b + n, ", ore "); hhmm(b + n + 6, GE[i].da * 60L); }
        snprintf(t, sizeof t, "%s %s %s%s", GE[i].t, GE[i].dove, b, GE[i].day == day ? " oggi" : GE[i].day == day + 1 ? " domani" : "");
        if (fd_all(t)) { ga[k++] = i; fd_add("Agenda", 10000 + i, GE[i].t, b); }
    }
}
static int ag_found(int i)
{
    if (i < 0 || i >= (i < 10000 ? ag_n : 10000 + ge_n)) return 0;
    ag_show(i < 10000 ? AG[i].day : GE[i - 10000].day); if (i < 10000) ag_sel = i; else ge_sel = i - 10000;
    ag_vedi(); return 1;
}
static void ag_icon(int x, int y, int s, unsigned c, unsigned bg)       // il giorno, dentro il foglio
{ char g[4]; int yy, mm, dd; (void)bg; d_civil(today(), &yy, &mm, &dd); snprintf(g, sizeof g, "%d", dd); textc(s > 80 ? &f_title : &f_small, x, y + s * 9 / 92, s, s, g, c); }
static const struct ap_word ag_words[] = {{B_AGENDA, "Agenda", "calendario impegni appuntamenti promemoria date"}, {0}};
APP = {APP_HEAD("agenda", "Agenda"), .home = B_AGENDA, .ord = 90, .scr = {S_AGENDA}, .words = ag_words, .find_ord = 10, .sym = &ic_calendar_today, .hue = 12, .icon = ag_icon, .start = ag_start, .leave = ag_leave, .layout = ag_layout, .draw = ag_draw, .action = ag_action,
    .confirm = ag_confirm, .reopen = ag_reopen, .back = ag_back, .kb = ag_kb, .key = ag_key, .typing = ag_typing, .scroller = ag_scroller, .tick = ag_tick, .second = ag_second, .sleep = ag_sleep, .line = ag_line, .open = ag_open, .find = ag_find, .found = ag_found};
