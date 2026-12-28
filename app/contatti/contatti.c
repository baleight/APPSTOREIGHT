// contatti.c - l'app Contatti. La rubrica sta in DOCDIR/contatti.vcf (vCard, il formato dei telefoni). In memoria ogni scheda e' un testo con
// una proprieta' per riga ("TEL;TYPE=CELL:333..."), gia' ripulito; le righe che l'app non conosce restano, le foto si tolgono.
// Da qui vengono anche i destinatari suggeriti in Posta e i compleanni in Agenda (servizi.h). Se in AppStorEight c'e' un account Google
// (comune/google.h) si vedono anche i suoi contatti: stanno in un file del sistema, e qui non si cambiano e non si copiano.
#include "ipadui.h"
#include "icona.h"
#include "comune/iniziali.h"
#include "comune/vcard.h"
#include "comune/parole.h"
#include "comune/google.h"
#define CO_FILE DOCDIR "/contatti.vcf"
#define CO_MAX 2000
#define CO_TXT 800000
#define CO_F 10                                 // campi della scheda in scrittura
#define CO_LW (PORT ? 290 : 388)                // elenco a sinistra, scheda a destra
#define CO_CX (24 + CO_LW)
#define CO_CW (W - CO_CX - 12)
#define CO_LY (TOPH + 62)
#define CO_ROW 56
#define CO_RH (PORT ? 60 : 56)                  // riga della scheda
#define CO_RY (TOPH + 120)
static char co_tx[CO_TXT + 8]; static int co_tl;        // le schede, ognuna chiusa da uno zero
static struct card { int at; char name[60]; short by; char bm, bd, gg; } CO[CO_MAX]; static int co_n, co_misti;      // gg: e' di Google; co_misti: ce n'e' di nostri e di Google
static long co_gv;                              // il file di Google com'era l'ultima volta
static short co_fi[CO_MAX]; static int co_nf, co_sel = -1, co_ed, co_nr; static char co_q[48];     // co_fi: quelli che si vedono
static struct { char k; const char *l; char v[200]; } co_r[14];      // le righe della scheda aperta
static char co_v[CO_F][200], co_o[CO_F][200]; static int co_src[CO_F];       // scheda in scrittura: i campi, com'erano, e la riga da cui vengono (piu' uno)
static struct scroll sc_co = {.dir = -1};

static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static int co_emit(char *o, int max, const char *h, const char *v)     // una riga ripulita; quanti byte, 0 se non serve
{
    static const char *const no[] = {"PHOTO", "LOGO", "SOUND", "KEY", "VERSION", "PRODID", "BEGIN", "END", "X-ABLABEL", "X-ABADR"}, *const typ[] = {"TEL", "EMAIL", "ADR"}, *const one[] = {"N", "FN", "ORG", "NOTE", "TITLE", "URL"};
    const char *t = 0, *p; int n = 0, i, l1 = strstr(h, "8859") || strstr(h, "1252"), qp = strstr(h, "QUOTED-PRINTABLE") != 0;
    for (p = v; *p == ' ' || *p == ';'; p++) ;
    if (!*p || max < 64) return 0;
    for (i = 0; i < 10; i++) if (co_is(h, no[i])) return 0;
    for (i = 0; i < 3 && !co_is(h, typ[i]); i++) ;
    if (i < 3) { t = strstr(h, "FAX") ? "FAX" : strstr(h, "CELL") || strstr(h, "IPHONE") || strstr(h, "MOBILE") ? "CELL" : strstr(h, "WORK") ? "WORK" : strstr(h, "HOME") ? "HOME" : ""; n = snprintf(o, max, "%s%s%s:", typ[i], t[0] ? ";TYPE=" : "", t); }
    else {
        for (i = 0; i < 6 && !co_is(h, one[i]); i++) ;
        if (i < 6) n = snprintf(o, max, "%s:", one[i]);
        else { while (h[n] && (!qp || h[n] != ';') && n < 200 && n < max - 8) { o[n] = h[n]; n++; } o[n++] = ':'; }
    }
    if (co_is(h, "BDAY")) {                     // sempre AAAA-MM-GG, o --MM-GG senza l'anno
        int d[8], k = 0; n = 5; strcpy(o, "BDAY:");
        for (p = v; *p && *p != 'T' && k < 8; p++) if (*p >= '0' && *p <= '9') d[k++] = *p - '0';
        if (k != 8 && k != 4) return 0;
        if (k == 4 || (d[0] == 1 && d[1] == 6 && d[2] == 0)) { i = k - 4; k = 0; o[n++] = '-'; } else { for (k = 0; k < 4; k++) o[n++] = '0' + d[k]; i = 4; }
        o[n++] = '-'; o[n++] = '0' + d[i]; o[n++] = '0' + d[i+1]; o[n++] = '-'; o[n++] = '0' + d[i+2]; o[n++] = '0' + d[i+3]; o[n++] = '\n'; return n;
    }
    for (p = v; *p && n < max - 8 && n < 3000; p++) {
        int c = (unsigned char)*p, a, b;
        if (qp && c == '=' && (a = hexv(p[1])) >= 0 && (b = hexv(p[2])) >= 0) { c = a << 4 | b; p += 2; }
        if (c == '\r') continue;
        if (c == '\n') { o[n++] = '\\'; o[n++] = 'n'; }
        else if (c < 32) o[n++] = ' ';
        else if (l1 && c > 127) { o[n++] = 0xC0 | c >> 6; o[n++] = 0x80 | (c & 63); }
        else o[n++] = c;
    }
    while (n && o[n-1] == ' ') n--;
    o[n++] = '\n'; return n;
}
static const char *co_nl(const char *p) { while (*p && *p != '\n') p++; return *p ? p + 1 : p; }
static const char *co_val(const char *l) { while (*l && *l != ':' && *l != '\n') l++; return *l == ':' ? l + 1 : l; }
static const char *co_prop(int i, const char *key, int nth)     // l'inizio della riga, o 0
{
    const char *p;
    for (p = co_tx + CO[i].at; *p; p = co_nl(p)) if (co_is(p, key) && !nth--) return p;
    return 0;
}
static int co_get(int i, const char *key, int nth, char *o, int n)
{ const char *p = co_prop(i, key, nth); o[0] = 0; return p ? co_unesc(o, n, co_val(p), -1) : 0; }
static void co_addr(char *o, int n, const char *v)      // "Via Roma 1, 50122 Firenze (FI), Italia"
{
    char s[120], c[60], r[40], z[20], e[40]; int k = 0;
    co_unesc(s, sizeof s, v, 2); co_unesc(c, sizeof c, v, 3); co_unesc(r, sizeof r, v, 4); co_unesc(z, sizeof z, v, 5); co_unesc(e, sizeof e, v, 6);
    o[0] = 0; if (s[0]) k = snprintf(o, n, "%s", s);
    if ((z[0] || c[0]) && k < n) k += snprintf(o + k, n - k, "%s%s%s%s", k ? ", " : "", z, z[0] && c[0] ? " " : "", c);
    if (r[0] && k < n) k += snprintf(o + k, n - k, " (%s)", r);
    if (e[0] && k < n) snprintf(o + k, n - k, "%s%s", k ? ", " : "", e);
    for (; *o; o++) if (*o == '\n') *o = ' ';
}
static void co_info(int i)                      // nome da mostrare e compleanno
{
    char t[200], a[80]; const char *p; int k; struct card *c = CO + i;
    c->by = c->bm = c->bd = 0;
    if (!co_get(i, "FN", 0, t, sizeof t) && (p = co_prop(i, "N", 0))) { co_unesc(t, 90, co_val(p), 1); co_unesc(a, sizeof a, co_val(p), 0); k = strlen(t); snprintf(t + k, sizeof t - k, "%s%s", k && a[0] ? " " : "", a); }
    if (!t[0] && (p = co_prop(i, "ORG", 0))) co_unesc(t, sizeof t, co_val(p), 0);
    if (!t[0] && !co_get(i, "EMAIL", 0, t, sizeof t)) co_get(i, "TEL", 0, t, sizeof t);
    for (p = t; *p == ' '; p++) ;
    for (k = 0; *p && k < (int)sizeof c->name - 1; p++) c->name[k++] = *p == '\n' ? ' ' : *p;
    while (k && *p && (c->name[k-1] & 0xC0) == 0x80) k--;
    if (k && *p && (unsigned char)c->name[k-1] >= 0xC0) k--;
    c->name[k] = 0;
    if ((p = co_prop(i, "BDAY", 0))) { p = co_val(p); if (*p != '-') { c->by = atoi(p); p += 4; } else p++; c->bm = atoi(p + 1); c->bd = atoi(p + 4); if (c->bm < 1 || c->bm > 12 || c->bd < 1 || c->bd > 31) c->bm = 0; }
}
static int co_cmp(const char *a, const char *b)         // senza maiuscole ne' accenti
{
    for (;;) { int x = *a ? ix_fold(utf8(&a)) : 0, y = *b ? ix_fold(utf8(&b)) : 0; if (x != y || !x) return x - y; }
}
static void co_sort(int i)                      // la scheda i va al suo posto; quelle prima sono gia' in ordine
{
    struct card t = CO[i]; int a = 0, b = i;
    while (a < b) { int m = (a + b) / 2; if (co_cmp(CO[m].name, t.name) <= 0) a = m + 1; else b = m; }
    memmove(CO + a + 1, CO + a, (i - a) * sizeof t); CO[a] = t;
}
static int co_push(int len)                     // la scheda appena scritta in fondo a co_tx entra nell'elenco; 0 se e' vuota
{
    int i = co_n;
    if (co_n == CO_MAX) return 0;
    CO[i].at = co_tl; CO[i].gg = 0; co_tx[co_tl + len] = 0; co_info(i);
    if (!CO[i].name[0]) return 0;
    co_tl += len + 1; co_n++; return 1;
}
static char *big_read(const char *path, int *n, int max)        // un file intero in memoria presa apposta (munmap di n + 1)
{
    struct stat st; int fd, r, k = 0; long p;
    if (stat(path, &st) || st.st_size <= 0 || st.st_size > max || (fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return 0;
    p = my_syscall6(__NR_mmap2, 0, st.st_size + 1, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if ((unsigned long)p >= (unsigned long)-4095) { close(fd); return 0; }
    while (k < st.st_size && (r = read(fd, (char *)p + k, st.st_size - k)) > 0) k += r;
    close(fd); *n = st.st_size; return (char *)p;
}
static int co_parse(const char *path)           // aggiunge in fondo le schede di un file; quante
{
    int n, len = 0, in = 0, k = 0; char *b = big_read(path, &n, 24 << 20), *s, *h, *v;
    if (!b) return 0;
    for (s = b; (h = co_line(&s, &v));) {
        if (co_is(h, "BEGIN")) { in = 1; len = 0; }
        else if (co_is(h, "END")) { if (in && len) k += co_push(len); in = 0; }
        else if (in && co_tl + len < CO_TXT - 3300) len += co_emit(co_tx + co_tl + len, CO_TXT - co_tl - len, h, v);
    }
    my_syscall2(__NR_munmap, b, n + 1); return k;
}
static int co_dig(const char *a, const char *b)         // lo stesso numero di telefono? contano le ultime nove cifre
{
    const char *x = a + strlen(a), *y = b + strlen(b); int k = 0;
    for (;;) {
        while (x > a && (x[-1] < '0' || x[-1] > '9')) x--;
        while (y > b && (y[-1] < '0' || y[-1] > '9')) y--;
        if (x == a || y == b) return k >= 6 && x == a && y == b;
        if (*--x != *--y) return 0;
        if (++k == 9) return 1;
    }
}
int co_with(const char *mail)                   // chi ha quell'indirizzo: la scheda piu' uno, 0 = nessuno
{
    char t[120]; int i, k;
    for (i = 0; i < co_n; i++) for (k = 0; co_get(i, "EMAIL", k, t, sizeof t); k++) if (eqi(t, mail)) return i + 1;
    return 0;
}
static int co_save(void)
{
    static char b[CO_TXT + CO_MAX * 48]; int i, n = 0; const char *p;
    for (i = 0; i < co_n && n < (int)sizeof b - 4096; i++) {
        if (CO[i].gg) continue;
        n += snprintf(b + n, 40, "BEGIN:VCARD\r\nVERSION:3.0\r\n");
        for (p = co_tx + CO[i].at; *p && n < (int)sizeof b - 64; p++) { if (*p == '\n') b[n++] = '\r'; b[n++] = *p; }
        n += snprintf(b + n, 20, "END:VCARD\r\n");
    }
    if (!n) { unlink(CO_FILE); return 0; }
    if (put_file(CO_FILE, b, n)) { say("Salvataggio non riuscito"); return -1; }
    return 0;
}
static void co_nostri(void) { int i; co_tl = co_n = 0; co_parse(CO_FILE); for (i = 1; i < co_n; i++) co_sort(i); }
static int co_doppio(int i, int old)            // la scheda i, di Google, non dice niente che non ci sia gia' in una nostra con lo stesso nome (fra le prime old, in ordine)
{
    char t[200], u[200]; const char *p; int a = 0, b = old, m, k, ok;
    while (a < b) { m = (a + b) / 2; if (co_cmp(CO[m].name, CO[i].name) < 0) a = m + 1; else b = m; }
    for (; a < old && !co_cmp(CO[a].name, CO[i].name); a++) {
        for (ok = 1, p = co_tx + CO[i].at; *p && ok; p = co_nl(p)) {
            int tel = co_is(p, "TEL"); if (!tel && !co_is(p, "EMAIL")) continue;
            co_unesc(t, sizeof t, co_val(p), -1); for (ok = k = 0; !ok && co_get(a, tel ? "TEL" : "EMAIL", k, u, sizeof u); k++) ok = tel ? co_dig(t, u) : eqi(t, u);
        }
        if (ok) return 1;
    }
    return 0;
}
static void co_load(void)
{
    int i, n, old; co_nostri(); n = old = co_n; co_parse(GL_DIR "/contatti.vcf");
    for (i = old; i < co_n; i++) if (!co_doppio(i, old)) { CO[n] = CO[i]; CO[n++].gg = 1; }
    co_n = n; co_misti = old && n > old; for (i = old; i < co_n; i++) co_sort(i);
}
static int co_import(const char *path)          // le schede di un altro file: chi c'e' gia' si completa, gli altri si aggiungono. Quante cose nuove, -1 se il file non va
{
    int old, i, j, k, got = 0; char t[200], u[200];
    co_nostri(); old = co_n; if (!co_parse(path)) { co_load(); return -1; }          // si confrontano e si completano solo le nostre
    for (i = old; i < co_n; i++) {
        const char *p; int at = co_tl, len;
        for (j = 0; j < old && co_cmp(CO[j].name, CO[i].name); j++) ;
        if (j == old) { got++; continue; }
        len = strlen(co_tx + CO[j].at); if (co_tl + len + 4000 > CO_TXT) break;
        memcpy(co_tx + at, co_tx + CO[j].at, len);
        for (k = 0, p = co_tx + CO[i].at; *p; p = co_nl(p)) {          // le righe che mancano
            static const char *const key[] = {"TEL", "EMAIL", "ADR", "ORG", "BDAY", "NOTE"}; int q, m, same = 0; const char *e = co_nl(p);
            for (q = 0; q < 6 && !co_is(p, key[q]); q++) ;
            if (q == 6) continue;
            co_unesc(t, sizeof t, co_val(p), -1);
            for (m = 0; !same && co_get(j, key[q], m, u, sizeof u); m++) same = q > 2 || (q ? eqi(t, u) : co_dig(t, u));
            if (same || at + len + (e - p) > CO_TXT) continue;
            memcpy(co_tx + at + len, p, e - p); len += e - p; k = 1;
        }
        CO[i].name[0] = 0;
        if (k) { co_tx[at + len] = 0; CO[j].at = at; co_tl = at + len + 1; co_info(j); got++; }
    }
    for (i = j = old; i < co_n; i++) if (CO[i].name[0]) CO[j++] = CO[i];
    co_n = j; for (i = 1; i < co_n; i++) co_sort(i);
    if (got) co_save();
    co_load(); return got;
}

// ---------------------------------------------------------- compleanni (Agenda e Home)
int co_bday(int day, int nth, char *o, int n)   // il compleanno numero nth di quel giorno; o puo' mancare
{
    int y, m, d, i, a, l;
    d_civil(day, &y, &m, &d); l = d_from(y, 3, 1) - d_from(y, 2, 1);
    for (i = 0; i < co_n; i++) if (CO[i].bm == m && (CO[i].bd == d || (m == 2 && d == 28 && l == 28 && CO[i].bd == 29)) && !nth--) {
        a = CO[i].by ? y - CO[i].by : 0;
        if (o) { if (a > 0) snprintf(o, n, "%s compie %d ann%s", CO[i].name, a, a == 1 ? "o" : "i"); else snprintf(o, n, "compleanno di %s", CO[i].name); }
        return i + 1;
    }
    return 0;
}

// ---------------------------------------------------------- ricerca ed elenco
static int co_match(int i, const char *q)       // ogni parola cercata comincia una parola del nome, dell'azienda, di un indirizzo; o sta in un numero
{
    char w[48], t[200]; const char *p; int ok;
    while ((q = co_next(q, w))) {
        ok = co_word(CO[i].name, w);
        for (p = co_tx + CO[i].at; *p && !ok; p = co_nl(p)) {
            if (!co_is(p, "ORG") && !co_is(p, "EMAIL") && !co_is(p, "TEL")) continue;
            co_unesc(t, sizeof t, co_val(p), -1);
            if (!co_is(p, "TEL")) ok = co_word(t, w);
            else if (w[0] >= '0' && w[0] <= '9') { char *o = t; const char *a; for (a = t; *a; a++) if (*a >= '0' && *a <= '9') *o++ = *a; *o = 0; ok = strstr(t, w) != 0; }
        }
        if (!ok) return 0;
    }
    return 1;
}
static void co_filter(void) { int i; for (i = co_nf = 0; i < co_n; i++) if (co_match(i, co_q)) co_fi[co_nf++] = i; }
static void co_rows(void)                       // la scheda aperta, riga per riga
{
    const char *p, *t; int k;
    co_nr = 0; if (co_sel < 0 || co_sel >= co_n) { co_sel = -1; return; }
    for (k = 0; k < 7; k++) for (p = co_tx + CO[co_sel].at; *p && co_nr < 14; p = co_nl(p)) {
        static const char *const key[] = {"TEL", "EMAIL", "ADR", "BDAY", "URL", "TITLE", "NOTE"}, *const lab[] = {"Telefono", "Email", "Indirizzo", "Compleanno", "Sito", "Ruolo", "Note"};
        char *v = co_r[co_nr].v; int n = sizeof co_r[0].v;
        if (!co_is(p, key[k])) continue;
        t = strstr(p, "TYPE="); if (t && t > co_val(p)) t = 0;
        co_r[co_nr].k = "TEAdwtN"[k]; co_r[co_nr].l = !t || k == 2 ? lab[k] : t[5] == 'C' ? "Cellulare" : t[5] == 'F' ? "Fax" : t[5] == 'W' ? k ? "Email di lavoro" : "Lavoro" : k ? "Email" : "Casa";
        if (k == 2) co_addr(v, n, co_val(p));
        else if (k == 3) { struct card *c = CO + co_sel; if (!c->bm) continue; if (c->by) snprintf(v, n, "%d %s %d", c->bd, m_nm[c->bm - 1], c->by); else snprintf(v, n, "%d %s", c->bd, m_nm[c->bm - 1]); }
        else co_unesc(v, n, co_val(p), -1);
        if (v[0]) co_nr++;
    }
}
static void co_show(int i)                      // apre la scheda i, in vista nell'elenco
{
    int k, h = NAVY - 8 - CO_LY;
    co_sel = i; co_rows();
    for (k = 0; k < co_nf && co_fi[k] != i; k++) ;
    if (k < co_nf && (k * CO_ROW < sc_co.pos || (k + 1) * CO_ROW > sc_co.pos + h)) sc_co.pos = imax(0, k * CO_ROW - h / 2);
}
int co_look(int i) { go(S_CONT); co_show(i); inval_all(); return 1; }     // da Agenda, Cerca, Posta
int co_mail(const char *q, int nth, int whole, char *name, int n, char *mail, int m)       // l'indirizzo numero nth fra quelli di chi si trova con q (whole: di chi si chiama proprio cosi')
{
    int i, k;
    for (i = 0; i < co_n; i++) if (whole ? !co_cmp(CO[i].name, q) : co_match(i, q)) for (k = 0; co_get(i, "EMAIL", k, mail, m); k++) if (!nth--) { strlcpy(name, CO[i].name, n); return 1; }
    return 0;
}
static void co_file(const char *p)              // un .vcf aperto da File o da Posta
{
    static char m[60]; int r = strcmp(p, CO_FILE) ? co_import(p) : -2;
    go(S_CONT); if (r == -2) return;
    if (r < 0) say("Qui dentro non ci sono contatti"); else { snprintf(m, sizeof m, r ? r == 1 ? "Un contatto aggiunto o completato" : "%d contatti aggiunti o completati" : "C'erano già tutti", r); say(m); }
}
static void co_browse(void)                     // dall'elenco: un campo solo, la ricerca
{ co_ed = 0; fm_clear(); fm_add(co_q, sizeof co_q, SY_search, "Cerca un contatto", FM_ASC); co_filter(); co_rows(); }

// ---------------------------------------------------------- scrivere una scheda
static void co_form(int i)                      // riempie i campi con la scheda i, o vuoti (-1)
{
    static const char *const l[CO_F][2] = {{"Nome", ""}, {"Cognome", ""}, {"Azienda", ""}, {"Cellulare", ""}, {"Telefono", "di casa o fisso"}, {"Email", ""}, {"Altra email", ""}, {"Indirizzo", "via, CAP e città"}, {"Compleanno", "giorno/mese/anno"}, {"Note", ""}};
    const char *p; int k; char t[200];
    memset(co_v, 0, sizeof co_v); memset(co_src, 0, sizeof co_src);
    if (i >= 0) for (p = co_tx + CO[i].at; *p; p = co_nl(p)) {
        const char *v = co_val(p); int at = p - co_tx + 1, fax = strstr(p, "=FAX") && strstr(p, "=FAX") < v; k = -1;
        if (co_is(p, "N")) { co_unesc(co_v[0], sizeof t, v, 1); co_unesc(co_v[1], sizeof t, v, 0); co_src[0] = co_src[1] = at; continue; }
        if (co_is(p, "ORG") && !co_src[2]) { co_unesc(co_v[2], sizeof t, v, 0); co_src[2] = at; continue; }
        if (co_is(p, "TEL") && !fax) { const char *c = strstr(p, "=CELL"); int mob = (c && c < v) || (p[3] == ':' && (*v == '3' || !strncmp(v, "+393", 4) || !strncmp(v, "+39 3", 5))); k = mob && !co_src[3] ? 3 : !mob && !co_src[4] ? 4 : -1; }
        else if (co_is(p, "EMAIL")) k = !co_src[5] ? 5 : !co_src[6] ? 6 : -1;
        else if (co_is(p, "ADR") && !co_src[7]) { co_addr(co_v[7], sizeof t, v); co_src[7] = at; continue; }
        else if (co_is(p, "BDAY") && !co_src[8] && CO[i].bm) { if (CO[i].by) snprintf(co_v[8], sizeof t, "%d/%d/%d", CO[i].bd, CO[i].bm, CO[i].by); else snprintf(co_v[8], sizeof t, "%d/%d", CO[i].bd, CO[i].bm); co_src[8] = at; continue; }
        else if (co_is(p, "NOTE") && !co_src[9]) k = 9;
        if (k >= 0) { co_unesc(co_v[k], sizeof t, v, -1); co_src[k] = at; for (char *q = co_v[k]; *q; q++) if (*q == '\n') *q = ' '; }
    }
    if (i >= 0 && !co_v[0][0] && !co_v[1][0]) strlcpy(co_v[0], CO[i].name, sizeof t);
    memcpy(co_o, co_v, sizeof co_o); co_ed = i >= 0 ? 1 : 2; fm_clear(); fm_lw = 124;
    for (k = 0; k < CO_F; k++) fm_add(co_v[k], sizeof co_v[0], l[k][0], l[k][1], k < 3 || k == 7 || k == 9 ? FM_NAME : FM_ASC);
    fm_on = -1;
}
static int co_date(const char *s, int *y, int *m, int *d)       // "23/12/1980", "23-12-80", "23/12"; 0 = non si capisce
{
    int v[3] = {0, 0, 0}, k = 0, n = 0, yy, mm, dd;
    for (; *s; s++) { if (*s >= '0' && *s <= '9') { v[k] = v[k] * 10 + *s - '0'; if (++n > 4) return 0; } else if (n) { n = 0; if (++k == 3) break; } }
    *d = v[0]; *m = v[1]; *y = v[2]; d_civil(today(), &yy, &mm, &dd);
    if (*y && *y < 100) *y += *y > yy % 100 ? 1900 : 2000;
    return *m >= 1 && *m <= 12 && *d >= 1 && *d <= (int)(d_from(*m == 12 ? 2001 : 2000, *m % 12 + 1, 1) - d_from(2000, *m, 1)) && (!*y || (*y > 1800 && *y <= yy));
}
static int co_esc(char *o, int max, const char *s)
{ int n = 0; for (; *s && n < max - 2; s++) { if (*s == ';' || *s == ',' || *s == '\\') o[n++] = '\\'; o[n++] = *s == '\n' ? ' ' : *s; } return n; }
static int co_fput(char *o, int max, int k)     // la riga del campo k
{
    static const char *const key[CO_F] = {"", "", "ORG:", "TEL;TYPE=CELL:", "TEL;TYPE=HOME:", "EMAIL:", "EMAIL:", "ADR:;;", "BDAY:", "NOTE:"}; int n, y, m, d; char *e;
    if (k == 8) { if (!co_date(co_v[8], &y, &m, &d)) return 0; strcpy(o, "BDAY:"); e = o + 5; if (y) e = two(two(e, y / 100), y % 100); else *e++ = '-'; *e++ = '-'; e = two(e, m); *e++ = '-'; e = two(e, d); *e++ = '\n'; return e - o; }
    n = snprintf(o, max, "%s", key[k]); n += co_esc(o + n, max - n - 12, co_v[k]); if (k == 7) { strcpy(o + n, ";;;;"); n += 4; }
    o[n++] = '\n'; return n;
}
static int co_store(void)                       // la scheda scritta va nella rubrica; 0 = manca qualcosa
{
    char *o = co_tx + co_tl; int max = CO_TXT - co_tl, n = 0, k, y, m, d, nm, i; const char *p; char want[60];
    for (k = 0; k < CO_F; k++) { int l = strlen(co_v[k]); while (l && co_v[k][l-1] == ' ') co_v[k][--l] = 0; }
    if (!co_v[0][0] && !co_v[1][0] && !co_v[2][0] && !co_v[5][0]) { say("Scrivi almeno il nome"); return 0; }
    if (co_v[8][0] && !co_date(co_v[8], &y, &m, &d)) { say("Compleanno: scrivi giorno/mese/anno, per esempio 23/12/1980"); return 0; }
    if (max < 8000 || (co_ed == 2 && co_n == CO_MAX)) { say("La rubrica è piena"); return 0; }
    nm = co_ed == 2 || strcmp(co_v[0], co_o[0]) || strcmp(co_v[1], co_o[1]);
    if (nm && (co_v[0][0] || co_v[1][0])) {
        n += snprintf(o + n, 8, "FN:"); n += co_esc(o + n, 220, co_v[0]); if (co_v[0][0] && co_v[1][0]) o[n++] = ' '; n += co_esc(o + n, 220, co_v[1]); o[n++] = '\n';
        n += snprintf(o + n, 8, "N:"); n += co_esc(o + n, 220, co_v[1]); o[n++] = ';'; n += co_esc(o + n, 220, co_v[0]); n += snprintf(o + n, 8, ";;;\n");
    }
    if (co_ed == 1) for (p = co_tx + CO[co_sel].at; *p; p = co_nl(p)) {
        int l = co_nl(p) - p, at = p - co_tx + 1;
        if (nm && (co_is(p, "FN") || co_is(p, "N"))) continue;
        for (k = 2; k < CO_F && co_src[k] != at; k++) ;
        if (k < CO_F && strcmp(co_v[k], co_o[k])) { if (co_v[k][0]) n += co_fput(o + n, max - n, k); continue; }
        if (n + l < max - 4000) { memcpy(o + n, p, l); n += l; }
    }
    for (k = 2; k < CO_F; k++) if (!co_src[k] && co_v[k][0]) n += co_fput(o + n, max - n, k);
    if (co_ed == 1) { memmove(CO + co_sel, CO + co_sel + 1, (co_n - co_sel - 1) * sizeof CO[0]); co_n--; }
    if (!co_push(n)) return 0;
    strcpy(want, CO[co_n-1].name); co_save(); co_load();
    for (i = 0; i < co_n && (CO[i].gg || strcmp(CO[i].name, want)); i++) ;
    co_q[0] = 0; co_browse(); co_show(i < co_n ? i : -1); return 1;
}
int co_new(const char *name, const char *mail)          // una scheda nuova, magari gia' cominciata (da un messaggio)
{
    const char *e = strrchr(name, ' ');
    go(S_CONT); co_form(-1);
    if (e) { memcpy(co_v[0], name, imin(e - name, 199)); strlcpy(co_v[1], e + 1, sizeof co_v[0]); } else strlcpy(co_v[0], name, sizeof co_v[0]);
    strlcpy(co_v[5], mail, sizeof co_v[0]); if (!name[0]) fm_focus(0, -1);
    inval_all(); return 1;
}

// ---------------------------------------------------------- schermata
static void co_enter(void) { co_load(); co_q[0] = 0; co_browse(); co_show(co_sel < co_n ? co_sel : -1); }
static void co_layout(void)
{
    int i, y, h = (fm_on >= 0 ? KBY : NAVY) - 8 - CO_LY, mia = co_sel >= 0 && !CO[co_sel].gg;
    if (co_ed) {
        int w = PORT ? W - 24 : (W - 36) / 2;
        for (i = 0; i < CO_F; i++) fm_place(i, 12 + (PORT ? 0 : i / 5 * (w + 12)), TOPH + 14 + (PORT ? i : i % 5) * 52, w);
        nav(B_COSAVE, 292, 170, ST_ACC, SY_check " Salva"); nav(B_COEDIT, 470, 130, ST_TXT, SY_close " Annulla"); return;
    }
    fm_place(0, 12, TOPH + 10, co_n ? CO_LW : 0);
    nav(B_CONEW, 292, 120, ST_ACC, SY_person_add " Nuovo"); nav(B_COEDIT, 420, 120, mia ? ST_TXT : ST_DIS, SY_edit " Modifica"); nav(B_CODEL, 548, 120, mia ? ST_RED : ST_DIS, SY_delete " Elimina");
    sc_co.x = 12; sc_co.y = CO_LY; sc_co.w = CO_LW; sc_co.h = h; sc_co.max = imax(0, co_nf * CO_ROW - h); sc_co.pos = imin(sc_co.pos, sc_co.max);
    for (i = sc_co.pos / CO_ROW; i < co_nf && i * CO_ROW - sc_co.pos < h; i++) { int a = CO_LY + i * CO_ROW - sc_co.pos, b = imin(a + CO_ROW, CO_LY + h); a = imax(a, CO_LY); if (b > a) add(B_ROW + i, 16, a, CO_LW - 8, b - a, ST_ROW, 0); }
    if (fm_on < 0) for (i = 0, y = CO_RY; i < co_nr && y + CO_RH < NAVY - 8; i++, y += CO_RH) if (co_r[i].k != 't' && co_r[i].k != 'N') add(B_ROW + 2000 + i, CO_CX + 8, y, CO_CW - 16, CO_RH - 2, ST_ROW, 0);
}
static void co_draw(void)
{
    int i, y, h = (fm_on >= 0 ? KBY : NAVY) - 8 - CO_LY, sy0 = cy0, sy1 = cy1; char b[80];
    if (co_ed) { if (fm_on < 0) textc(&f_txt, 0, TOPH + (PORT ? 560 : 300), W, 30, "Tocca un campo per scrivere, poi Salva.", C(ON_SURFACE_VAR)); return; }
    if (!co_n) {
        empty(TOPH + PG_H / 2 - 200, SY_contacts, "Nessun contatto", 0);
        para(&f_txt, W / 2 - 290, TOPH + PG_H / 2 - 64, 580, gl_sa() ? "Tocca Nuovo per scriverne uno. Per averli tutti, collega l'account Google in AppStorEight, alla voce Account; oppure esporta la rubrica del telefono in un file .vcf e aprilo da Posta o da File." :
            "Tocca Nuovo per scriverne uno. Per averli tutti, esporta la rubrica del telefono in un file .vcf e spediscilo a te stesso: aprendolo da Posta (o da File) i contatti arrivano qui.", C(ON_SURFACE_VAR)); return;
    }
    card(12, CO_LY - 4, CO_LW, NAVY - CO_LY - 2); card(CO_CX, TOPH + 10, CO_CW, NAVY - TOPH - 16);
    if (!co_nf) textc(&f_txt, 12, CO_LY + 30, CO_LW, 30, "Nessuno con questo nome", C(ON_SURFACE_VAR));
    cy0 = imax(cy0, CO_LY); cy1 = imin(cy1, CO_LY + h);
    for (i = sc_co.pos / CO_ROW; i < co_nf; i++) {
        int k = co_fi[i], on = k == co_sel; y = CO_LY + i * CO_ROW - sc_co.pos;
        if (y >= cy1) break;
        if (on) rrect(18, y + 2, CO_LW - 22, CO_ROW - 4, 12, C(PRIMARY_BOX), 256); else { veil(B_ROW + i, 18, y + 2, CO_LW - 22, CO_ROW - 4, 12); if (i + 1 < co_nf) line(76, y + CO_ROW - 1, CO_LW - 86); }
        if (co_misti && CO[k].gg) sym_at(CO_LW - 32, y + 19, 18, SY_account_circle, on ? C(ON_PRIMARY_BOX) : C(OUTLINE));
        co_face(26, y + 9, 19, CO[k].name); text(&f_txt, 76, y + (CO_ROW - f_txt.h) / 2, clip(&f_txt, CO[k].name, CO_LW - (co_misti ? 116 : 92)), on ? C(ON_PRIMARY_BOX) : C(ON_SURFACE));
    }
    cy0 = sy0; cy1 = sy1; bar(&sc_co);
    if (co_sel < 0) { snprintf(b, sizeof b, co_n == 1 ? "1 contatto" : "%d contatti", co_n); empty_in(CO_CX, CO_CW, TOPH + PG_H / 2 - 110, SY_contacts, b, co_n == 1 ? "Toccalo per aprirlo" : "Toccane uno per aprirlo"); return; }
    {   char o[100]; const char *p = co_prop(co_sel, "ORG", 0); o[0] = 0; if (p) co_unesc(o, sizeof o, co_val(p), 0); if (!strcmp(o, CO[co_sel].name)) o[0] = 0;
        if (CO[co_sel].gg) { i = strlen(o); snprintf(o + i, sizeof o - i, "%sDall'account Google", i ? "  •  " : ""); }
        co_face(CO_CX + 24, TOPH + 30, 32, CO[co_sel].name);
        text(&f_big, CO_CX + 108, TOPH + (o[0] ? 28 : 44), clip(&f_big, CO[co_sel].name, CO_CW - 126), C(ON_SURFACE)); if (o[0]) text(&f_txt, CO_CX + 108, TOPH + 68, clip(&f_txt, o, CO_CW - 126), C(ON_SURFACE_VAR)); }
    for (i = 0, y = CO_RY; i < co_nr && y + CO_RH < NAVY - 8; i++, y += CO_RH) {
        static const char kk[] = "TEAdw"; static const char *const act[] = {"Copia", "Scrivi", "Mappa", "Agenda", "Apri"}; char c = co_r[i].k; const char *a = strchr(kk, c), *v = co_r[i].v;
        veil(B_ROW + 2000 + i, CO_CX + 8, y + 1, CO_CW - 16, CO_RH - 2, 12); if (i) line(CO_CX + 64, y - 1, CO_CW - 88);
        sym(CO_CX + 24, y + (CO_RH - 24) / 2, c == 'T' ? SY_call : c == 'E' ? SY_mail : c == 'A' ? SY_location_on : c == 'd' ? SY_cake : c == 'w' ? SY_language : c == 't' ? SY_work : SY_sticky_note_2, C(ON_SURFACE_VAR));
        text(&f_small, CO_CX + 64, y + 7, co_r[i].l, C(ACCENT));
        if (c == 'N') { para(&f_txt, CO_CX + 64, y + 28, CO_CW - 88, v, C(ON_SURFACE)); break; }
        text(&f_txt, CO_CX + 64, y + 27, clip(&f_txt, v, CO_CW - 160), C(ON_SURFACE));
        if (a) textr(&f_lab, CO_CX + CO_CW - 24, y + (CO_RH - f_lab.h) / 2, act[a - kk], C(ACCENT));
    }
    if (CO[co_sel].gg && i == co_nr && y < NAVY - 60 && fm_on < 0) textc(&f_small, CO_CX, NAVY - 44, CO_CW, 24, PORT ? "Si cambia dal telefono" : "Si cambia dal telefono, o da contacts.google.com", C(ON_SURFACE_VAR));
}
static void co_tap(int i)
{
    if (i >= 2000) {
        const char *v; if ((i -= 2000) >= co_nr) return;
        v = co_r[i].v;
        switch (co_r[i].k) {
        case 'T': cb_from8(v, strlen(v)); break;
        case 'E': { char t[300]; if (strchr(CO[co_sel].name, ',')) snprintf(t, sizeof t, "\"%s\" <%s>", CO[co_sel].name, v); else snprintf(t, sizeof t, "%s <%s>", CO[co_sel].name, v); cp_new(0, t); break; }
        case 'A': if (!mp_look(v)) ap_want("Mappe"); break;
        case 'd': { int y, m, d; d_civil(today(), &y, &m, &d); if (CO[co_sel].bm < m || (CO[co_sel].bm == m && CO[co_sel].bd < d)) y++; m = CO[co_sel].bm; d = CO[co_sel].bd; if (!ag_show(d_from(y, m, d))) ap_want("Agenda"); break; }
        case 'w': { static char u[260]; snprintf(u, sizeof u, "%s%s", strncmp(v, "http", 4) ? "https://" : "", v); w_visit(u); break; }
        }
        return;
    }
    if (i < 0 || i >= co_nf) return;
    if (fm_on >= 0) { fm_on = -1; shift = 0; }
    co_show(co_fi[i]); inval_all();
}
static int co_goback(void)                      // 1 = gestita
{
    if (co_ed) { co_browse(); inval_all(); return 1; }
    if (fm_on >= 0) { fm_on = -1; shift = 0; inval_all(); return 1; }
    if (co_q[0]) { co_q[0] = 0; co_filter(); inval_all(); return 1; }
    return 0;
}
static int co_action(int id)
{
    if (id >= B_ROW) { if (scr != S_CONT) return 0; co_tap(id - B_ROW); return 1; }
    switch (id) {
    case B_CONT: go(S_CONT); break;
    case B_CONEW: co_form(-1); fm_focus(0, -1); inval_all(); break;
    case B_COEDIT: if (co_ed) co_browse(); else if (co_sel >= 0 && !CO[co_sel].gg) co_form(co_sel); inval_all(); break;
    case B_COSAVE: if (co_store()) say("Contatto salvato"); inval_all(); break;
    case B_CODEL: if (co_sel >= 0 && !CO[co_sel].gg) { ask(id, "Eliminare il contatto?", "Non si può recuperare.", "Elimina", 1); strlcpy(dlg.l2, CO[co_sel].name, 60); } break;
    default: return 0;
    }
    return 1;
}
static int co_confirm(int act)
{
    if (act != B_CODEL) return 0;
    if (co_sel >= 0 && co_sel < co_n && !CO[co_sel].gg) { memmove(CO + co_sel, CO + co_sel + 1, (co_n - co_sel - 1) * sizeof CO[0]); co_n--; co_save(); }
    co_sel = -1; co_load(); co_browse(); say("Contatto eliminato"); return 1;
}

// ---------------------------------------------------------- quello che chiama il sistema
static void ct_draw(void) { co_draw(); fm_draw(); }
static const char *ct_title(char *b, int n) { return co_ed == 2 ? "Nuovo contatto" : co_ed ? "Modifica contatto" : "Contatti"; }
static void ct_start(void) { gl_nuovo("contatti.vcf", &co_gv); co_load(); }
static void ct_second(void)                     // il sistema ha scaricato quelli nuovi, o li ha tolti
{
    char n[60]; int g, i;
    if (co_ed || !gl_nuovo("contatti.vcf", &co_gv)) return;
    n[0] = g = 0; if (co_sel >= 0 && co_sel < co_n) { strcpy(n, CO[co_sel].name); g = CO[co_sel].gg; }
    co_load(); for (i = 0; i < co_n && (CO[i].gg != g || strcmp(CO[i].name, n)); i++) ;
    co_sel = i < co_n && n[0] ? i : -1; co_filter(); co_rows(); if (scr == S_CONT) inval_all();
}
static struct scroll *ct_scroller(void) { return co_ed ? 0 : &sc_co; }
static void ct_enter(int from) { co_enter(); }
static int ct_reopen(int s) { go(S_CONT); return 1; }
static void ct_field(int i)                     // un campo e' cambiato, o (-1) Invio nell'ultimo
{
    if (i >= 0) { if (!co_ed) { co_filter(); sc_co.pos = 0; inval(0, TOPH, CO_CX, KBY - TOPH); } return; }
    if (co_ed) { action(B_COSAVE); return; }
    fm_on = -1; shift = 0; if (co_nf && co_q[0]) co_show(co_fi[0]); inval_all();
}
static int ct_open(const char *path, int from) { if (!is_ext(path, ".vcf")) return 0; co_file(path); return 1; }
static void ct_find(int load)
{
    char b[120]; int i, k;
    for (i = k = 0; !load && i < co_n && k < 6; i++) if (co_match(i, fd_in)) { if (!co_get(i, "TEL", 0, b, sizeof b)) co_get(i, "EMAIL", 0, b, sizeof b); fd_add("Contatto", i, CO[i].name, b); k++; }
}
static int ct_found(int i) { if (i < 0) return 0; return co_look(i); }
static const struct ap_word ct_words[] = {{B_CONT, "Contatti", "rubrica persone numeri telefono indirizzi compleanni"}, {0}};
APP = {APP_HEAD("contatti", "Contatti"), .home = B_CONT, .ord = 100, .scr = {S_CONT}, .words = ct_words, .find_ord = 20, .sym = &ic_contacts, .hue = 23, .start = ct_start, .second = ct_second, .reopen = ct_reopen, .enter = ct_enter, .layout = co_layout, .draw = ct_draw, .title = ct_title,
    .action = co_action, .confirm = co_confirm, .back = co_goback, .scroller = ct_scroller, .field = ct_field, .open = ct_open, .find = ct_find, .found = ct_found};
