// agenda.c - l'app Agenda (calendario): il mese, gli impegni del giorno e i promemoria (suonano come la sveglia). Stanno in
// DOCDIR/agenda.txt, una riga "AAAA-MM-GG OO:MM testo" (l'ora puo' mancare). I compleanni vengono da Contatti.
#include "ipadui.h"
#include "icona.h"
#include "comune/vcard.h"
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
        if (*t) ag_add(d_from(atoi(l), atoi(l + 5), atoi(l + 8)), min, t);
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
static int ag_next(char *o, int n)              // il prossimo impegno di oggi, per la Home
{
    int i, now = wall() % 86400 / 60; long t = today(); char h[8];
    for (i = 0; i < ag_n; i++) if (AG[i].day == t && (AG[i].min < 0 || AG[i].min >= now)) {
        if (AG[i].min < 0) snprintf(o, n, "Oggi: %s", AG[i].t); else { hhmm(h, AG[i].min * 60L); snprintf(o, n, "Oggi alle %s: %s", h, AG[i].t); }
        return 1;
    }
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
static void ag_go(long day) { int d; ag_day = day; d_civil(day, &ag_y, &ag_m, &d); ag_sel = -1; }
static int ag_nth(int k) { int i; for (i = 0; i < ag_n; i++) if (AG[i].day == ag_day && !k--) return i; return -1; }
static int co_nday(int day) { int k = 0; while (co_bday(day, k, 0, 0) && AG_TOP + (k + 1) * AG_EV <= AG_PH) k++; return k; }       // quanti compleanni si vedono sopra gli impegni
static void ag_layout(void)
{
    int i, k = 0, nc_;
    nav(B_APREV, 292, 120, ST_TXT, SY_chevron_left " Mese"); nav(B_ATODAY, 420, 100, ST_TXT, SY_today " Oggi"); nav(B_ANEXT, 528, 120, ST_TXT, "Mese " SY_chevron_right);
    nav(B_ANEW, 690, 190, ag_edit ? ST_NORM : ST_ACC, SY_add " Nuovo impegno"); nav(B_ADEL, 888, 128, ag_sel >= 0 ? ST_RED : ST_DIS, SY_delete " Elimina");
    if (ag_edit) return;                        // c'e' la tastiera
    for (i = 0; i < 42; i++) add(B_ROW + i, AG_X0 + i % 7 * AG_CW, AG_Y0 + i / 7 * AG_CH, AG_CW, AG_CH, ST_ROW, 0);
    for (nc_ = 0; nc_ < co_nday(ag_day); nc_++) add(B_ROW + 600 + nc_, AG_PX + 6, AG_PY + AG_TOP + nc_ * AG_EV, AG_PW - 12, AG_EV, ST_ROW, 0);       // prima i compleanni
    for (i = 0; i < ag_n; i++) if (AG[i].day == ag_day) { int y = AG_PY + AG_TOP + (nc_ + k) * AG_EV; if (y + AG_EV > AG_PY + AG_PH) break; add(B_ROW + 100 + k++, AG_PX + 6, y, AG_PW - 12, AG_EV, ST_ROW, 0); }
}
static void ag_draw(void)
{
    static const char *wn[7] = {"lun", "mar", "mer", "gio", "ven", "sab", "dom"}; char b[120], h[8]; int i, k, y, m, d, nc_ = co_nday(ag_day); long first = ag_first(), t = today(); const struct font *f;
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
        for (k = 0; k < ne && k < 4; k++) rrect(x + cw / 2 - (imin(ne, 4) * 12 - 4) / 2 + k * 12, cy + ch - 20, 8, 8, 4, k < nb ? C(TERTIARY) : C(ACCENT), 256);        // i compleanni, poi gli impegni
    }
    card(AG_PX, AG_PY, AG_PW, AG_PH);
    d_civil(ag_day, &y, &m, &d); snprintf(b, sizeof b, "%s %d %s", g_nm[(ag_day + 4) % 7], d, m_nm[m - 1]); b[0] -= 'a' - 'A';
    text(&f_title, AG_PX + 20, AG_PY + 18, b, C(ON_SURFACE));
    for (k = 0; k < nc_ && co_bday(ag_day, k, b, sizeof b); k++) {
        y = AG_PY + AG_TOP + k * AG_EV; veil(B_ROW + 600 + k, AG_PX + 6, y + 2, AG_PW - 12, AG_EV - 4, 12); f = width(&f_txt, b) > AG_PW - 72 ? &f_small : &f_txt;
        sym(AG_PX + 20, y + (AG_EV - 24) / 2, SY_cake, C(TERTIARY)); text(f, AG_PX + 56, y + (AG_EV - f->h) / 2, clip(f, b, AG_PW - 72), C(ON_SURFACE));
    }
    for (i = 0; i < ag_n; i++) {
        int on = ag_sel == i; if (AG[i].day != ag_day) continue;
        y = AG_PY + AG_TOP + k * AG_EV; if (y + AG_EV > AG_PY + AG_PH) break;
        if (on) rrect(AG_PX + 6, y + 2, AG_PW - 12, AG_EV - 4, 12, C(PRIMARY_BOX), 256); else veil(B_ROW + 100 + k - nc_, AG_PX + 6, y + 2, AG_PW - 12, AG_EV - 4, 12);
        if (AG[i].min >= 0) { hhmm(h, AG[i].min * 60L); text(&f_lab, AG_PX + 20, y + (AG_EV - f_lab.h) / 2, h, on ? C(ON_PRIMARY_BOX) : C(ACCENT)); } else sym(AG_PX + 28, y + (AG_EV - 24) / 2, SY_event, on ? C(ON_PRIMARY_BOX) : C(ACCENT));
        text(&f_txt, AG_PX + 80, y + (AG_EV - f_txt.h) / 2, clip(&f_txt, AG[i].t, AG_PW - 98), on ? C(ON_PRIMARY_BOX) : C(ON_SURFACE));
        k++;
    }
    if (!k) { sym(AG_PX + AG_PW / 2 - 12, AG_PY + 96, SY_event_available, C(ON_SURFACE_VAR)); textc(&f_txt, AG_PX, AG_PY + 128, AG_PW, 30, "Nessun impegno", C(ON_SURFACE_VAR)); }
    if (ag_sel >= 0 && ag_sel < ag_n && AG[ag_sel].day == ag_day && width(&f_txt, AG[ag_sel].t) > AG_PW - 98) {         // quello scelto non sta nella sua riga: per intero, in fondo
        int h_ = para_h(&f_txt, AG_PW - 56, AG[ag_sel].t) + 26;
        for (k = nc_, i = 0; i < ag_sel; i++) k += AG[i].day == ag_day;
        y = AG_PY + AG_PH - h_ - 10; if (AG_PY + AG_TOP + (k + 1) * AG_EV > y) y = AG_PY + AG_TOP - 4;      // senza coprire la riga
        rrect(AG_PX + 10, y, AG_PW - 20, h_, 16, C(BOX_HIGHEST), 256); para(&f_txt, AG_PX + 28, y + 13, AG_PW - 56, AG[ag_sel].t, C(ON_SURFACE));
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
        if (i >= 600) { i = co_bday(ag_day, i - 600, 0, 0); if (i) co_look(i - 1); return 1; }
        if (i < 42) ag_go(ag_first() + i); else { i = ag_nth(i - 100); ag_sel = ag_sel == i ? -1 : i; }
        inval_all(); return 1;
    }
    switch (id) {
    case B_AGENDA: ag_load(); ag_go(today()); ag_edit = 0; go(S_AGENDA); break;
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
static int ag_back(void) { if (!ag_edit) return 0; ag_edit = 0; inval_all(); return 1; }
static int ag_kb(void) { return ag_edit; }
static const char *ag_typing(void) { return ag_in; }
static int ag_line(int where, char *o, int n) { return ag_next(o, n) ? strlen(o) : 0; }
static void ag_sleep(int on) { if (on == 2) ag_tick(); }
static int ag_open(const char *path, int from) { if (!is_ext(path, ".ics")) return 0; ic_file(path); return 1; }
static void ag_find(int load)                   // prima i futuri, dal piu' vicino; anche per data: "domani", "27 dicembre"
{
    char t[260], b[120]; int i, k, n, pass, y, m, g, day = today();
    if (load) { if (!ag_edit) ag_load(); return; }
    for (pass = k = 0; pass < 2; pass++) for (i = pass ? ag_n - 1 : 0; pass ? i >= 0 : i < ag_n; i += pass ? -1 : 1) {
        if ((AG[i].day < day) != pass || k == 6) continue;
        d_civil(AG[i].day, &y, &m, &g); n = snprintf(b, sizeof b, "%s %d %s %d", g_nm[(AG[i].day + 4) % 7], g, m_nm[m-1], y); b[0] -= 'a' - 'A';
        if (AG[i].min >= 0) { strcpy(b + n, ", ore "); hhmm(b + n + 6, AG[i].min * 60L); }
        snprintf(t, sizeof t, "%s %s%s", AG[i].t, b, AG[i].day == day ? " oggi" : AG[i].day == day + 1 ? " domani" : "");
        if (fd_all(t)) { fd_add("Agenda", i, AG[i].t, b); k++; }
    }
}
static int ag_found(int i) { long d; if (i < 0 || i >= ag_n) return 0; d = AG[i].day; ag_show(d); ag_sel = i; return 1; }
static void ag_icon(int x, int y, int s, unsigned c, unsigned bg)       // il giorno, dentro il foglio
{ char g[4]; int yy, mm, dd; (void)bg; d_civil(today(), &yy, &mm, &dd); snprintf(g, sizeof g, "%d", dd); textc(s > 80 ? &f_title : &f_small, x, y + s * 9 / 92, s, s, g, c); }
static const struct ap_word ag_words[] = {{B_AGENDA, "Agenda", "calendario impegni appuntamenti promemoria date"}, {0}};
APP = {APP_HEAD("agenda", "Agenda"), .home = B_AGENDA, .ord = 90, .scr = {S_AGENDA}, .words = ag_words, .find_ord = 10, .sym = &ic_calendar_today, .hue = 12, .icon = ag_icon, .start = ag_load, .leave = ag_leave, .layout = ag_layout, .draw = ag_draw, .action = ag_action,
    .confirm = ag_confirm, .reopen = ag_reopen, .back = ag_back, .kb = ag_kb, .key = ag_key, .typing = ag_typing, .tick = ag_tick, .sleep = ag_sleep, .line = ag_line, .open = ag_open, .find = ag_find, .found = ag_found};
