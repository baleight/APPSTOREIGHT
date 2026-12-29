// posta.c - l'app Posta: Geary, un programma di posta per il computer, che gira sul PC (../../navigatore/posta.py) in uno schermo privato e si usa da qui, col
// cavo USB. E' fatta come navigatore.c: "nv" (../../navigatore/nv.c, un altro, sulla porta PORTA) riceve le immagini in RUNDIR/posta.fb; qui si copiano sullo schermo,
// e si mandano tocchi, testo e tasti. Account, password e messaggi stanno sul PC: sull'iPad non resta niente.
// Alle altre app da' "scrivi a" e "manda questo file" (cp_new); fino alla 1.2 la Posta faceva tutto da sola: e' nella storia dei sorgenti.
#include "ipadui.h"
#include "icona.h"
#define PONV PROG("posta", "nv")
#define PORTA "3133"
#define PO_FB RUNDIR "/posta.fb"
#define VISTO 1300                              // ms: un campo che si apre entro tanto da un tocco vuole la tastiera; uno che si apre da solo no
#define PEZZO 3000                              // byte di un allegato per riga: in base64 fanno 4000, che in un tubo entrano tutti o niente
#define MASSIMO (25 << 20)                      // come in posta.py
enum { B_POKB = B_APP + 760, B_POMENO, B_POPIU, B_PORIAPRI };
static int nv_pid, nv_in = -1, nv_ev = -1, pc, got, chiuso, indietro, dito;            // pc: il programma sul PC e' collegato; got: c'e' una pagina da mostrare; indietro: in Geary c'e' da dove tornare
static int kbd, campo, cu_y = -1, cu_h, off, t_y, sx, sy; static long t_tocco, t_via;  // la tastiera; dove si scrive; di quanto la pagina e' spostata in su, perche' la tastiera non lo copra
static unsigned *px; static char tit[204], err[204];
static char al[256], scrivo[400]; static int al_fd = -1, al_n, al_da, al_via, sc_via;  // il file da allegare: quant'e' lungo, quanto se n'e' mandato, 1 = tutto partito e si aspetta "preso"; e a chi scrivere (sc_via: c'e' da dirlo al PC)
static long al_t;

static int cmd(const char *s) { int n = strlen(s); return nv_in >= 0 && write(nv_in, s, n) == n; }
static int bot(void) { return kbd ? KBY : NAVY; }
static void pagina(void) { if (scr == S_MAIL) inval(0, TOPH, W, bot() - TOPH); }
static void vista(void)
{
    int v = bot() - TOPH, o = kbd && campo ? imax(0, imin((cu_y >= 0 ? cu_y + cu_h : t_y) + 40 - v, PG_H - v)) : 0;
    if (o != off) { off = o; pagina(); }
}
static void tastiera(int on) { if (on == kbd) return; kbd = on; t_via = 0; if (scr == S_MAIL) inval_all(); vista(); }
static void saluto(void) { char c[64]; snprintf(c, sizeof c, "V 1 %d %d %d 0\n", W, PG_H, as_dk ? 1 : 0); cmd(c); }

// ---------------------------------------------------------- nv, il programma che riceve
static void al_basta(void) { if (al_fd >= 0) close(al_fd); al_fd = -1; al[0] = 0; al_via = 0; }
static void chiudi_tubi(void) { if (nv_in >= 0) close(nv_in); if (nv_ev >= 0) close(nv_ev); nv_in = nv_ev = -1; nv_pid = pc = got = indietro = campo = dito = chiuso = 0; cu_y = -1; tit[0] = err[0] = 0; al_basta(); sc_via = 0; tastiera(0); }
static void parti(void)
{
    static char *av[] = {(char *)PONV, 0}, *ev[] = {(char *)"NSIPAD_SHM=" PO_FB,
#ifdef UI_TEST
        (char *)"NV_PORTA=" PORTA,
#else
        (char *)"NV_CAVO=" PORTA,
#endif
        0}; int fd; long p;
    if (nv_pid) return;
    if (!px && (fd = open(PO_FB, O_RDWR | O_CREAT | O_CLOEXEC, 0600)) >= 0) {
        if (!my_syscall2(__NR_ftruncate, fd, PG_AREA * 4)) { p = my_syscall6(__NR_mmap2, 0, PG_AREA * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) px = (unsigned *)p; }
        close(fd);
    }
    if (px && exists(PONV)) nv_pid = spawn(av, ev, RUNDIR "/posta.log", &nv_in, &nv_ev);
    if (!nv_pid) strcpy(err, "Il programma dell'app non parte"); else saluto();
}
static void ferma(void)                         // si chiude tutto: i messaggi non ancora partiti Geary li manda la prossima volta
{
    cmd("q\n"); chiudi_tubi();
    if (px) { my_syscall2(__NR_munmap, px, PG_AREA * 4); px = 0; unlink(PO_FB); }
}
static void morto(int p) { if (p && p == nv_pid) { chiudi_tubi(); if (scr == S_MAIL) { strcpy(err, "Il collegamento si è chiuso"); inval_all(); } } }

// ---------------------------------------------------------- scrivere a qualcuno, e mandare un file, da un'altra app
static int b64(char *o, const unsigned char *b, int n)
{
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; int i; char *s = o;
    for (i = 0; i < n; i += 3) {
        unsigned v = b[i] << 16 | (i + 1 < n ? b[i+1] << 8 : 0) | (i + 2 < n ? b[i+2] : 0);
        *s++ = t[v >> 18]; *s++ = t[v >> 12 & 63]; *s++ = i + 1 < n ? t[v >> 6 & 63] : '='; *s++ = i + 2 < n ? t[v & 63] : '=';
    }
    *s = 0; return s - o;
}
static void al_manda(void)                      // qualche pezzo per giro, finche' il tubo ne prende
{
    static unsigned char b[PEZZO]; static char r[PEZZO / 3 * 4 + 8]; int k, n;
    if (sc_via && pc) { snprintf(r, 420, "w %s\n", scrivo); if (cmd(r)) sc_via = 0; }
    if (!al[0] || !pc) return;
    if (al_via) { if (t_ms - al_t > 20000) { al_basta(); say("Il PC non ha preso il file"); } return; }
    if (al_fd < 0) {
        if ((al_fd = open(al, O_RDONLY | O_CLOEXEC)) < 0) { al_basta(); say("Il file non si apre"); return; }
        al_da = 0; snprintf(r, 420, "f %d %s\n", al_n, base(al)); if (!cmd(r)) { close(al_fd); al_fd = -1; return; }
    }
    for (k = 0; k < 24 && al_da < al_n; k++) {
        my_syscall3(__NR_lseek, al_fd, al_da, 0); if ((n = read(al_fd, b, imin(PEZZO, al_n - al_da))) <= 0) { al_basta(); say("Il file non si legge"); return; }
        strcpy(r, "f+ "); b64(r + 3, b, n); strcpy(r + strlen(r), "\n"); if (!cmd(r)) return;        // pieno: al prossimo giro lo stesso pezzo
        al_da += n;
    }
    if (al_da >= al_n) { close(al_fd); al_fd = -1; al_via = 1; al_t = t_ms; }
}
int po_ready(void) { return usb_up; }
int cp_uses(const char *p) { return al[0] && !strcmp(al, p); }
int cp_new(int kind, const char *to)            // 0 all'indirizzo to, 4 col file to allegato
{
    struct stat st;
    if (!usb_up) { say("Per la posta collega l'iPad al PC"); return 1; }
    if (kind == 4) {
        if (al[0]) { say("Un momento: sto mandando il file di prima"); return 1; }
        if (stat(to, &st) || !S_ISREG(st.st_mode) || st.st_size < 1) { say("Il file non si apre"); return 1; }
        if (st.st_size > MASSIMO) { say("È troppo grande per un'email: al massimo 25 MB"); return 1; }
        strlcpy(al, to, sizeof al); al_n = st.st_size; al_via = 0;
    } else { char *q; strlcpy(scrivo, to, sizeof scrivo); for (q = scrivo; *q; q++) if ((unsigned char)*q < 32) *q = ' '; sc_via = 1; }
    if (scr != S_MAIL) go(S_MAIL);
    inval_all(); return 1;
}

// ---------------------------------------------------------- quello che arriva
static void mostra(int x, int y, int w, int h)
{
    int a = imax(TOPH, TOPH + y - off), b = imin(bot(), TOPH + y - off + h);
    if (!got) { got = 1; chiuso = 0; err[0] = 0; inval_all(); }
    if (scr != S_MAIL || rc_on || a >= b) return;
    if (dlg_on || locked || cc_on || nt_on || toast[0] || show_cur) inval(x, a, w, b - a);
    else blit(px - (TOPH - off) * W, x, a, x + w, b, orient);       // dritto sullo schermo, senza passare da bb
}
static void manda_cb(void);
static void evento(char *l)
{
    int v[5] = {0, 0, 0, 0, 0}, i; char *s = l + (l[1] == ' ' ? 2 : 1), *q; const char *r = s;
    switch (l[0]) {
    case 'D':
        for (i = 0; i < 5 && *r; i++) { v[i] = atoi(r); r = skip(r, 1); }
        if (v[0] >= 0 && v[1] >= 0 && v[2] > 0 && v[3] > 0 && v[0] + v[2] <= W && v[1] + v[3] <= PG_H) mostra(v[0], v[1], v[2], v[3]);
        if (v[4]) cmd("N\n");
        break;
    case 'P':
        pc = s[0] == '1'; got = chiuso = campo = indietro = 0; err[0] = tit[0] = 0; tastiera(0); if (scr == S_MAIL) inval_all();
        if (pc) manda_cb(); else if (al[0]) { if (al_fd >= 0) close(al_fd); al_fd = -1; al_via = 0; }      // si ricomincia da capo quando torna
        break;
    case 'T': strlcpy(tit, s, sizeof tit); if (scr == S_MAIL) inval(0, 0, W, TOPH); break;
    case 'M': if (scr == S_MAIL && s[0]) say(s); break;
    case 'E': strlcpy(err, s, sizeof err); got = 0; al_basta(); if (scr == S_MAIL) inval_all(); break;
    case 'X': chiuso = 1; got = campo = indietro = 0; tit[0] = 0; tastiera(0); if (scr == S_MAIL) inval_all(); break;      // chiuso con la sua crocetta
    case 'B': indietro = s[0] == '1'; break;
    case 'O':
        if (!strcmp(s, "preso")) al_basta();
        else if (!strncmp(s, "link http", 9) && scr == S_MAIL && !locked) w_open(s + 5);     // un collegamento in un messaggio: in Internet
        break;
    case 'C': for (q = s; *q; q++) if (*q == 31) *q = '\n'; cb_from8(s, q - s); break;
    case 'K':
        if (s[0] != '1') { campo = 0; if (kbd) t_via = t_ms + 600; break; }          // forse si passa solo a un altro campo
        for (r = skip(skip(s, 1), 1), i = 0; i < 4 && *r; i++) { v[i] = atoi(r); r = skip(r, 1); }
        campo = 1; t_via = 0; cu_y = v[1]; cu_h = v[3]; if (!kbd && !dito && t_tocco && t_ms - t_tocco < VISTO) tastiera(1); vista();
        break;
    }
}
static void giro(void)
{
    static char b[42000]; static int n, chi; int r, k; char *s, *e;
    if (t_via && t_ms >= t_via) { t_via = 0; if (!campo) tastiera(0); }
    if (al[0] || sc_via) al_manda();
    if (nv_ev < 0) { n = 0; return; }
    if (chi != nv_pid) { chi = nv_pid; n = 0; }
    for (k = 0; k < 8 && nv_ev >= 0 && (r = read(nv_ev, b + n, sizeof b - 1 - n)) > 0; k++) {
        n += r; b[n] = 0;
        for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; if (e > s) evento(s); if (nv_ev < 0) { n = 0; return; } }
        n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
    }
}

// ---------------------------------------------------------- dita e tastiera
static void dillo(char che, int x, int y) { char c[48]; snprintf(c, sizeof c, "t %c 0 %d %d\n", che, imax(0, imin(W - 1, x)), imax(0, imin(PG_H - 1, y - TOPH + off))); cmd(c); }
static int tocco(int ev, int x, int y)
{
    if (ev == T_DOWN) { if (!got || !pc || y >= bot()) return 0; dito = 1; sx = x; sy = y; dillo('g', x, y); return 1; }
    if (!dito) return 0;
    if (ev == T_MOVE) dillo('m', x, y);
    if (ev == T_CANCEL) { dito = 0; dillo('x', x, y); }
    if (ev == T_UP) {
        dito = 0; dillo('s', x, y); t_y = y - TOPH + off; if (iabs(x - sx) > 10 || iabs(y - sy) > 10) return 1;      // si scorreva
        t_tocco = t_ms; if (campo && !kbd && (cu_y < 0 || t_y > 87)) tastiera(1);          // toccato di nuovo dove si stava scrivendo
    }
    return 1;
}
static void tasto(const struct keydef *k, int sp, int c)
{
    char s[16] = "x "; int n;
    if (sp) {
        switch (k->a) {
        case K_HIDE: tastiera(0); break;
        case K_DEL: cmd("k canc\n"); break;
        case K_LEFT: cmd("k sinistra\n"); break;
        case K_RIGHT: cmd("k destra\n"); break;
        case K_UP: cmd("k su\n"); break;
        case K_DOWN: cmd("k giu\n"); break;
        }
        return;
    }
    if (c == '\r') { cmd("k invio\n"); return; }
    if (c == 127) { cmd("k cancella\n"); return; }
    if (c < 32) return;
    n = 2 + u8put(s + 2, c); s[n++] = '\n'; s[n] = 0; cmd(s);
}
static int kb_po(void) { return kbd; }
static void manda_cb(void)                      // quelli dell'iPad li ha anche Geary: si incolla col suo menu
{
    static char s[8200]; static int c1; static unsigned c2; unsigned h = 0; int i, n = 2;
    for (i = 0; i < cb_n && i < 2000; i++) h = h * 31 + cb[i];
    if (!cb_n || (c1 == cb_n && c2 == h)) return;
    c1 = cb_n; c2 = h; strcpy(s, "c ");
    for (i = 0; i < cb_n && i < 2000; i++) n += u8put(s + n, cb[i] == '\n' ? 31 : cb[i]);
    s[n++] = '\n'; s[n] = 0; cmd(s);
}

// ---------------------------------------------------------- disegnare
static void aspetta(void)                       // non c'e' ancora niente da mostrare: che cosa fare
{
    int w = imin(W - 48, 720), x = (W - w) / 2, y = PORT ? 240 : 150, h; const char *t;
    if (!usb_up) { empty(y, SY_cable, "Collega l'iPad al PC", "La posta sta sul PC: qui arriva col cavo USB."); return; }
    if (err[0]) { empty(y, SY_warning, "Qualcosa non va", err); return; }
    if (chiuso) { empty(y, SY_mail, "Posta è chiusa", "I messaggi sono al loro posto."); return; }
    if (pc) { empty(y, SY_mail, "Apro la posta", "Ci vuole qualche secondo."); return; }
    empty(y, SY_desktop_windows, "Il PC non risponde ancora", "Appena si collega, la posta compare da sola.");
    y += 180; t = "Se non l'hai già fatto, avvia sul PC il programma della posta: è nel repository di AppStorEight. Da quella cartella:"; h = para_h(&f_txt, w - 48, t);
    card(x, y, w, h + 92); y = para(&f_txt, x + 24, y + 20, w - 48, t, C(ON_SURFACE_VAR)); rrect(x + 24, y + 8, w - 48, 44, 8, C(BOX_HIGHEST), 256);
    text(&f_m10, x + 40, y + 8 + (44 - f_m10.h) / 2, "python3 navigatore/posta.py", C(ON_SURFACE));
}
static void disegna(void)
{
    int y, b = bot();
    if (!got || !px) { aspetta(); return; }
    for (y = imax(cy0, TOPH); y < imin(cy1, b); y++) cpy32(bb + y * W + cx0, px + (y - TOPH + off) * W + cx0, cx1 - cx0);
}
static const unsigned *righe(int y)             // per l'immagine delle app recenti: la pagina non passa da bb
{
    int j; if (scr != S_MAIL || !px || !got) return 0;
    for (j = imax(y, TOPH); j < imin(y + 4, bot()); j++) cpy32(bb + j * W, px + (j - TOPH + off) * W, W);
    return 0;
}
static void bottoni(void)
{
    int st = got ? ST_TXT : ST_DIS;
    if (!got && pc && (chiuso || err[0])) add(B_PORIAPRI, W / 2 - 90, (PORT ? 240 : 150) + 180, 180, 48, ST_ACC, "Riapri");
    nav(B_POKB, 292, 160, kbd ? ST_NORM : st, SY_keyboard "  Tastiera");
    nav(B_POMENO, 460, 56, st, SY_text_decrease); nav(B_POPIU, 520, 56, st, SY_text_increase);
}
static int azione(int id)
{
    switch (id) {
    case B_POSTA: go(S_MAIL); break;
    case B_POKB: if (got) tastiera(!kbd); break;
    case B_POMENO: cmd("k meno\n"); break;
    case B_POPIU: cmd("k piu\n"); break;
    case B_PORIAPRI: chiuso = 0; err[0] = 0; cmd("v 1\n"); inval_all(); break;
    default: return 0;
    }
    return 1;
}
static int torna(void)
{
    if (kbd) { tastiera(0); return 1; }
    if (got && pc && indietro) { cmd("k indietro\n"); return 1; }
    return 0;                                   // la prima pagina: si esce
}
static void entra(int da) { (void)da; if (!nv_pid) parti(); if (chiuso) chiuso = 0; cmd("v 1\n"); if (pc) manda_cb(); }
static void esce(int a) { if (a == S_MAIL) return; if (dito) { dito = 0; cmd("t x 0 0 0\n"); } tastiera(0); cmd("v 0\n"); }
static void dorme(int on) { if (on == 1) cmd("v 0\n"); else if (!on && scr == S_MAIL) cmd("v 1\n"); }
static void girato(void) { char c[32]; if (!nv_pid) return; got = 0; off = 0; tastiera(0); snprintf(c, sizeof c, "s %d %d\n", W, PG_H); cmd(c); if (scr == S_MAIL) inval_all(); }
static void ogni_secondo(void) { static int u; if (u != usb_up) { u = usb_up; if (!u) { al_basta(); sc_via = 0; } if (scr == S_MAIL && !got) inval_all(); } }
static const char *titolo(char *b, int n) { strlcpy(b, tit[0] ? tit : "Posta", n); return b; }
static const struct ap_word words[] = {{B_POSTA, "Posta", "mail email messaggi lettere gmail libero geary"}, {0}};
APP = {APP_HEAD("posta", "Posta"), .home = B_POSTA, .ord = 20, .scr = {S_MAIL}, .words = words, .ev = {&nv_ev}, .sym = &ic_mail, .hue = 15, .stop = ferma, .close = ferma, .leave = esce, .enter = entra, .layout = bottoni,
    .draw = disegna, .title = titolo, .action = azione, .back = torna, .kb = kb_po, .key = tasto, .touch = tocco, .turned = girato, .tick = giro, .second = ogni_secondo, .reaped = morto, .sleep = dorme, .row = righe};
