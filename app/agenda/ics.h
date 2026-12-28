// ics.h - gli inviti e i calendari .ics (aperti da Posta, File o Internet): gli impegni che devono ancora venire finiscono in Agenda.
// Di quelli che si ripetono si mette la prossima volta. Le ore dei fusi che non si conoscono restano com'erano, col nome del posto.
static int ic_2(const char *s) { return (s[0] - '0') * 10 + s[1] - '0'; }
static int ic_dig(const char *s, int n) { while (n && *s >= '0' && *s <= '9') s++, n--; return !n; }
static int ic_dst(long m)                       // in quel minuto (UTC, dal 1970) da noi e' ora legale
{
    int y, mo, d; long a, b; d_civil(m / 1440, &y, &mo, &d);
    a = d_from(y, 3, 31); a -= (d_wd(a) + 1) % 7; b = d_from(y, 10, 31); b -= (d_wd(b) + 1) % 7;       // le ultime domeniche di marzo e ottobre
    return m >= a * 1440 + 60 && m < b * 1440 + 60;
}
// DTSTART o DTEND in minuti dal 1970, ora italiana; *all: un giorno intero; tz: il posto, se il fuso non e' il nostro. 0 = non si capisce
static int ic_when(const char *h, const char *v, long *m, int *all, char *tz, int n)
{
    static const struct { const char *z; short d; } zn[] = {{"LONDON", 60}, {"LISBON", 60}, {"DUBLIN", 60}, {"GMT STANDARD", 60}, {"ATHENS", -60}, {"HELSINKI", -60}, {"BUCHAREST", -60},
        {"SOFIA", -60}, {"KIEV", -60}, {"KYIV", -60}, {"GTB", -60}, {"FLE STANDARD", -60}, {"MOSCOW", 0}, {"ISTANBUL", 0}, {"MINSK", 0},
        {"EUROPE/", 1}, {"W. EUROPE", 1}, {"ROMANCE", 1}, {"CENTRAL EUROPE", 1}, {"(UTC+01:00)", 1}, {"CET", 1}, {"BERLIN", 1}, {"ROME", 1}}; // 1: come da noi
    const char *z = strstr(h, "TZID="), *e; int y, mo, d, hh, mm, i, utc;
    tz[0] = 0; while (*v == ' ') v++;
    if (!ic_dig(v, 8)) return 0;
    y = ic_2(v) * 100 + ic_2(v + 2); mo = ic_2(v + 4); d = ic_2(v + 6); if (y < 1970 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
    *m = d_from(y, mo, d) * 1440; *all = v[8] != 'T'; if (*all) return 1;
    if (!ic_dig(v + 9, 4) || (hh = ic_2(v + 9)) > 23 || (mm = ic_2(v + 11)) > 59) return 0;
    *m += hh * 60 + mm; utc = strchr(v + 13, 'Z') != 0;
    if (z) { z += 5; if (*z == '"') z++; if (!strncmp(z, "UTC", 3) || !strncmp(z, "ETC/UTC", 7) || !strcmp(z, "GMT")) utc = 1; }
    if (utc) { *m += ic_dst(*m) ? 120 : 60; return 1; }
    if (!z || !*z) return 1;
    for (i = 0; i < (int)(sizeof zn / sizeof zn[0]); i++) if (strstr(z, zn[i].z)) { if (zn[i].d == 1) return 1; if (!zn[i].d) break; *m += zn[i].d; return 1; }
    if ((e = strrchr(z, '/'))) z = e + 1;
    for (i = 0; z[i] && z[i] != '"' && z[i] != ';' && i < n - 1; i++) tz[i] = z[i] == '_' ? ' ' : i && tz[i-1] != ' ' && z[i] >= 'A' && z[i] <= 'Z' ? z[i] + 32 : z[i];
    tz[i] = 0; return 1;
}
static int ic_ex[40], ic_nx;                    // i giorni tolti da una serie (EXDATE)
static int ic_out(long x) { int i; for (i = 0; i < ic_nx; i++) if (ic_ex[i] == x) return 1; return 0; }
// La serie r (RRULE) che comincia in m: la prima volta da "da" in poi, in minuti; -1 se e' finita o non si capisce.
static long ic_next(const char *r, long m, long da)
{
    static const char wd[7][3] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
    const char *q; int iv = (q = strstr(r, "INTERVAL=")) ? atoi(q + 9) : 1, n = (q = strstr(r, "COUNT=")) ? atoi(q + 6) : 1 << 20, set = 0, pos = 0, md = 0, k = 0, i, y, mo, d, y2, mo2, t, c;
    long d0 = m / 1440, u = 0x7fffffff, x, a, b;                                                // u: l'ultimo giorno
    if (iv < 1 || iv > 1000) return -1;
    if ((q = strstr(r, "UNTIL=")) && ic_dig(q + 6, 8)) u = d_from(ic_2(q + 6) * 100 + ic_2(q + 8), ic_2(q + 10), ic_2(q + 12));
    if ((q = strstr(r, "BYDAY="))) for (q += 6; *q && *q != ';';) {                              // "MO,WE", "2TU", "-1FR"
        if (*q == '-' || *q == '+' || (*q >= '0' && *q <= '9')) { pos = atoi(*q == '+' ? q + 1 : q); q++; while (*q >= '0' && *q <= '9') q++; }
        for (i = 0; i < 7; i++) if (!strncmp(q, wd[i], 2)) set |= 1 << i;
        while (*q && *q != ';' && *q++ != ',') ;
    }
    if ((q = strstr(r, "BYSETPOS="))) pos = atoi(q + 9);
    if ((q = strstr(r, "BYMONTHDAY="))) md = atoi(q + 11);
    d_civil(d0, &y, &mo, &d);
    if (strstr(r, "FREQ=DAILY") || strstr(r, "FREQ=WEEKLY")) {
        int w = strstr(r, "FREQ=WEEKLY") != 0; long w0 = d0 - d_wd(d0);
        if (w && !set) set = 1 << d_wd(d0);
        for (x = d0; x < d0 + 60000; x++) {
            if ((set && !(set >> d_wd(x) & 1)) || (w ? (x - w0) / 7 % iv : (x - d0) % iv)) continue;
            if (++k > n || x > u) return -1;
            if (x * 1440 + m % 1440 >= da && !ic_out(x)) return x * 1440 + m % 1440;
        }
        return -1;
    }
    if (strstr(r, "FREQ=YEARLY")) iv *= 12; else if (!strstr(r, "FREQ=MONTHLY")) return -1;
    if (!md) md = d;
    for (t = mo - 1; t < 2400; t += iv) {
        y2 = y + t / 12; mo2 = t % 12 + 1; a = d_from(y2, mo2, 1); b = d_from(y2 + (mo2 == 12), mo2 % 12 + 1, 1) - 1;       // il primo e l'ultimo giorno di quel mese
        if (!set) { x = md > 0 ? a + md - 1 : b + 1 + md; if (x < a || x > b) continue; }                                   // il 31 non c'e' sempre
        else {
            if (!pos) pos = 1;
            for (x = pos > 0 ? a : b, c = pos > 0 ? pos : -pos; x >= a && x <= b; x += pos > 0 ? 1 : -1) if ((set >> d_wd(x) & 1) && !--c) break;
            if (x < a || x > b) continue;
        }
        if (x < d0) continue;
        if (++k > n || x > u) return -1;
        if (x * 1440 + m % 1440 >= da && !ic_out(x)) return x * 1440 + m % 1440;
    }
    return -1;
}
static void ic_file(const char *p)
{
    static char b[400000], s[300], loc[200], rr[200], t[700], uno[sizeof AG[0].t]; char tz[40], tz2[40], m_[60], *h, *v, *at = b; int in = 0, all = 0, all2 = 0, ok = 0, fin = 0, off = 0, cancel = 0, added = 0, had = 0, gone = 0, old = 0, full = 0, i, l, y, mo, d;
    long m = 0, m2 = 0, first = -1, now = wall() / 60;
    rdfile(p, b, sizeof b); ag_load(); tz[0] = 0;
    while ((h = co_line(&at, &v))) {
        if (co_is(h, "METHOD")) cancel = strstr(v, "CANCEL") != 0;
        else if (co_is(h, "BEGIN")) { if (in) in++; else if (!strncmp(v, "VEVENT", 6)) { in = 1; s[0] = loc[0] = rr[0] = tz[0] = 0; ok = fin = off = ic_nx = 0; } }
        else if (co_is(h, "END")) {
            if (!in || --in || !ok) continue;
            if (rr[0]) { long z = ic_next(rr, m, all ? today() * 1440L : now - 60); if (z < 0) { old++; continue; } m2 += z - m; m = z; }
            if (all ? m / 1440 < today() && (!fin || m2 / 1440 <= today()) : m < now - 60) { old++; continue; }       // e' gia' passato
            l = snprintf(t, sizeof t, "%s", s[0] ? s : "Impegno");
            if (tz[0]) l += snprintf(t + l, sizeof t - l, " (ora di %s)", tz);
            if (fin && !all && m2 > m && m2 / 1440 == m / 1440) { char q[8]; hhmm(q, m2 % 1440 * 60); l += snprintf(t + l, sizeof t - l, " (fino alle %s)", q); }
            if (fin && all && m2 - m > 1440) { d_civil(m2 / 1440 - 1, &y, &mo, &d); l += snprintf(t + l, sizeof t - l, " (fino al %d/%d)", d, mo); }
            if (loc[0]) l += snprintf(t + l, sizeof t - l, ", %s", loc);
            for (i = 0; t[i]; i++) if ((unsigned char)t[i] < 32) t[i] = ' ';
            if (l > (int)sizeof AG[0].t - 1) { for (l = sizeof AG[0].t - 1; l && (t[l] & 0xC0) == 0x80; l--) ; t[l] = 0; }
            for (i = 0; i < ag_n && !(AG[i].day == m / 1440 && AG[i].min == (all ? -1 : m % 1440) && !strcmp(AG[i].t, t)); i++) ;
            if (off || cancel) { if (i < ag_n) { memmove(AG + i, AG + i + 1, (ag_n - i - 1) * sizeof AG[0]); ag_n--; gone++; } continue; }
            if (first < 0 || m / 1440 < first) { first = m / 1440; strlcpy(uno, t, sizeof uno); }
            if (i < ag_n) had++; else if (ag_n == AG_MAX) full = 1; else { ag_add(m / 1440, all ? -1 : m % 1440, t); added++; }
        } else if (in != 1) continue;
        else if (co_is(h, "SUMMARY")) co_unesc(s, sizeof s, v, -1);
        else if (co_is(h, "LOCATION")) co_unesc(loc, sizeof loc, v, -1);
        else if (co_is(h, "RRULE")) strlcpy(rr, v, sizeof rr);
        else if (co_is(h, "STATUS")) off = strstr(v, "CANCELLED") != 0;
        else if (co_is(h, "DTSTART")) ok = ic_when(h, v, &m, &all, tz, sizeof tz);
        else if (co_is(h, "EXDATE")) { long z; int q; for (q = 1; q && *v && ic_nx < 40;) { q = ic_when(h, v, &z, &all2, tz2, sizeof tz2); if (q) ic_ex[ic_nx++] = z / 1440; while (*v && *v++ != ',') ; } }
        else if (co_is(h, "DTEND")) fin = ic_when(h, v, &m2, &all2, tz2, sizeof tz2);
    }
    if (added || gone) ag_save();
    if (!added && !had && !gone) { say(full ? "L'Agenda è piena" : old ? "Sono impegni già passati" : cancel ? "Un impegno annullato, che non c'è in Agenda" : "Qui dentro non ci sono impegni"); return; }
    ag_go(first < 0 ? today() : first); ag_edit = 0; go(S_AGENDA);
    if (first >= 0) for (i = 0; i < ag_n; i++) if (AG[i].day == first && !strcmp(AG[i].t, uno)) ag_sel = i;       // scelto: si legge per intero
    ag_vedi();
    if (added) snprintf(m_, sizeof m_, added == 1 ? "Impegno aggiunto" : "%d impegni aggiunti", added);
    else strcpy(m_, gone ? "Impegno annullato: tolto dall'Agenda" : "C'era già");
    say(m_);
}
