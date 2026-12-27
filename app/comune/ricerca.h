// ricerca.h - una casella dove scrivere e sotto l'elenco di quello che si e' trovato: la schermata di Wiki, della Biblioteca (Libri) e del
// catalogo dei podcast (Musica). I risultati li scarica nsfb (leggi.h del sistema). Chi la include scrive le sr_... dichiarate qui,
// e prima mette in SR_APP il suo nome (la parte per Internet e' nel suo motore.c).
#define SR_MAX 50
#define SR_ROW 66
#ifndef SR_Y
#define SR_Y (TOPH + 70)                        // dove comincia l'elenco
#endif
#ifndef SR_SYM
#define SR_SYM SY_search                        // il simbolo quando non c'e' niente da mostrare
#endif
#ifndef SR_LEN
#define SR_LEN 80                               // quanto si puo' scrivere
#endif
enum { SR_HINT, SR_WRITE, SR_BUSY, SR_NONE, SR_NAME, SR_NOTE };
static struct { char in[440], q[440], err[96], buf[24576]; struct { char *title, *desc, *key; } it[SR_MAX]; int n, edit, il, done; } SR;
static int sr_pid, sr_job, sr_sel = -1; static struct scroll sc_sr = {.dir = -1};    // sr_job: 1 la ricerca, da 2 in su quello che si apre; sr_sel: il risultato toccato
static const char *sr_say(int w);               // le scritte: casella vuota, vuota mentre si scrive, si aspetta, niente trovato, titolo, la riga sotto il titolo
static void sr_ask(const char *q);              // fa partire la ricerca, con sr_run(1, ...)
static int sr_hot(int i);                       // si sta aprendo: la riga resta accesa
static int sr_wait(void);                       // al posto dell'elenco si dice di aspettare
static const char *sr_tag(int i, unsigned *c);  // la scritta a destra (e il suo colore), o 0

static void sr_stop(void) { if (sr_pid) { KILL(sr_pid, SIGTERM); sr_pid = 0; } sr_job = 0; }
static void sr_run(int job, const char *mode, const char *arg, const char *out) { sr_stop(); if (job == 1) SR.err[0] = 0; if ((sr_pid = nw_start(SR_APP, mode, arg, out))) sr_job = job; }
static void sr_set(const char *s) { strlcpy(SR.in, s, sizeof SR.in); SR.il = strlen(SR.in); }
static void sr_fail(void) { strlcpy(SR.err, nw_err, sizeof SR.err); SR.done = 1; }
static void sr_search(void)
{
    while (SR.il && SR.in[SR.il-1] == ' ') SR.in[--SR.il] = 0;
    SR.in[SR.il] = 0; strlcpy(SR.q, SR.in, sizeof SR.q); SR.n = SR.done = 0; sr_sel = -1; sc_sr.pos = sc_sr.v = 0;
    sr_ask(SR.q); if (!sr_pid) sr_fail();
}
static void sr_got(const char *file)            // e' arrivato l'elenco: titolo, descrizione, chiave
{
    char *l, *e, *fl[3];
    SR.n = 0; SR.done = 1;
    if (!nw_read(file, SR.buf, sizeof SR.buf)) sr_fail();
    else for (l = SR.buf + 3; *l && SR.n < SR_MAX; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        nw_fields(l, fl, 3);
        SR.it[SR.n].title = fl[0]; SR.it[SR.n].desc = fl[1]; SR.it[SR.n++].key = fl[2][0] ? fl[2] : fl[0];
    }
    inval_all();
}
static void sr_layout(void)
{
    int i, h = (SR.edit ? KBY : NAVY) - 8 - SR_Y;
    add(B_WKFIELD, 12, TOPH + 8, W - 24, 48, ST_ROW, 0);
    nav(B_WKSEARCH, 292, 150, SR.edit ? ST_NORM : ST_TXT, SY_search " Cerca");
    sc_sr.x = 12; sc_sr.y = SR_Y; sc_sr.w = W - 24; sc_sr.h = h; sc_sr.max = imax(0, SR.n * SR_ROW - h); sc_sr.pos = imin(sc_sr.pos, sc_sr.max);
    for (i = 0; i < SR.n; i++) { int a = SR_Y + i * SR_ROW - sc_sr.pos, b = imin(a + SR_ROW, SR_Y + h); a = imax(a, SR_Y); if (b > a) add(B_ROW + i, 18, a, W - 40, b - a, ST_ROW, 0); }
}
static void sr_draw(void)
{
    int i, y, h = (SR.edit ? KBY : NAVY) - 8 - SR_Y, sy0 = cy0, sy1 = cy1; const char *s;
    find_box(B_WKFIELD, 12, TOPH + 8, W - 24, 48, SR.edit ? SR.in : SR.q, sr_say(SR.edit ? SR_WRITE : SR_HINT), SR.edit);
    if (!SR.n) {
        int busy = sr_wait(), bad = !busy && SR.err[0];
        empty(SR_Y + h / 2 - (SR.edit ? 74 : 100), bad ? SY_wifi_off : !busy && SR.done ? SY_search_off : SR_SYM, busy ? sr_say(SR_BUSY) : bad ? SR.err : sr_say(SR.done ? SR_NONE : SR_NAME),
            SR.edit || busy ? 0 : bad ? "Serve Internet: Wi-Fi acceso, oppure il PC collegato." : sr_say(SR_NOTE));
        return;
    }
    card(12, SR_Y - 4, W - 24, h + 8);
    cy0 = imax(cy0, SR_Y); cy1 = imin(cy1, SR_Y + h);
    for (i = 0; i < SR.n; i++) {
        int r = 0, on = sr_hot(i); unsigned c = C(GOOD), t = on ? C(ON_PRIMARY_BOX) : C(ON_SURFACE); y = SR_Y + i * SR_ROW - sc_sr.pos;
        if (y >= cy1 || y + SR_ROW <= cy0) continue;
        if (on) rrect(18, y + 2, W - 40, SR_ROW - 4, 12, C(PRIMARY_BOX), 256); else { veil(B_ROW + i, 18, y + 2, W - 40, SR_ROW - 4, 12); if (i + 1 < SR.n) line(34, y + SR_ROW - 1, W - 72); }
        if ((s = sr_tag(i, &c))) { textr(&f_small, W - 40, y + (SR_ROW - f_small.h) / 2, s, on ? t : c); r = width(&f_small, s) + 20; }
        text(&f_txt, 34, y + 9, clip(&f_txt, SR.it[i].title, W - 74 - r), t);
        text(&f_small, 34, y + 36, clip(&f_small, SR.it[i].desc, W - 74 - r), on ? t : C(ON_SURFACE_VAR));
    }
    cy0 = sy0; cy1 = sy1; bar(&sc_sr);
}
static void sr_key(const struct keydef *k, int sp, int c)
{
    if (sp) { if (k->a == K_HIDE) SR.edit = 0; else if (k->a == K_DEL) SR.in[SR.il = 0] = 0; else return; inval_all(); return; }
    if (c == '\r') { SR.edit = 0; sr_search(); inval_all(); return; }
    if (c == 127) { while (SR.il && (SR.in[SR.il-1] & 0xC0) == 0x80) SR.il--; if (SR.il) SR.il--; SR.in[SR.il] = 0; }
    else if (c >= 32 && SR.il < SR_LEN) {
        if (c < 128) SR.in[SR.il++] = c; else if (c < 2048) { SR.in[SR.il++] = 0xC0 | c >> 6; SR.in[SR.il++] = 0x80 | (c & 63); }
        SR.in[SR.il] = 0;
    }
    inval(0, TOPH, W, 60);
}
static int sr_action(int id)                    // la casella e il pulsante Cerca
{
    if (id != B_WKFIELD && id != B_WKSEARCH) return 0;
    SR.edit = id == B_WKSEARCH ? !SR.edit : 1; if (SR.edit) { sr_set(SR.q); shift = !SR.il; }
    inval_all(); return 1;
}
static int sr_back(void) { if (!SR.edit) return 0; SR.edit = 0; inval_all(); return 1; }
static void sr_quit(void) { sr_stop(); SR.edit = SR.n = SR.done = 0; SR.q[0] = SR.in[SR.il = 0] = 0; }
