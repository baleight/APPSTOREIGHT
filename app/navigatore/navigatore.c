// navigatore.c - la meta' di Internet che usa Chrome (l'altra, per quando il PC non c'e', e' NetSurf: web.h nel sistema). Dal sistema 1.5 non ha un'icona sua.
// Barra dei preferiti e impostazioni sono quelle di Internet (webconf.h). Chrome si vede sullo schermo dell'iPad. Chrome gira sul PC (../../navigatore/navigatore.py), in uno schermo privato: sull'iPad
// non ci starebbe. "nv" (../../navigatore/nv.c) riceve le immagini dal cavo e le decodifica in RUNDIR/navi.fb; qui si copiano sullo schermo, e si
// mandano tocchi, testo e tasti. Le barre e i menu della pagina sono quelli di Chrome.
// Da AppStorEight si puo' anche dare alle altre app il permesso di usare l'account Google (dal sistema 1.3): qui passa soltanto (pe_, piu' sotto).
#include "ipadui.h"
#include "icona.h"
#define NVBIN PROG("navigatore", "nv")
#define NVDAT DOCDIR "/.navigatore"             // si ricorda se in Chrome si e' entrati con Google
#define VISTO 1300                              // ms: un campo che si apre entro tanto da un tocco vuole la tastiera; uno che si apre da solo no
enum { B_NV = B_APP + 720, B_NVKB, B_NVMENO, B_NVPIU, B_NVPIENO, B_NVRIAPRI, B_NVTORNA, B_NVSTELLA, S_NV = S_APP + 96 };
static int nv_pid, nv_in = -1, nv_ev = -1, pc, got, chiuso, suona, indietro, pieno, dito, due;          // pc: il programma sul PC e' collegato; got: c'e' una pagina da mostrare; indietro: Chrome puo' tornare alla pagina di prima
static int kbd, campo, cu_y = -1, cu_h, off, t_y, sx, sy; static long t_tocco, t_via;           // la tastiera; dove si scrive; di quanto la pagina e' spostata in su, perche' la tastiera non lo copra
static unsigned *px; static char tit[204], err[204], pcn[40], attesa[2100]; static long t_attesa, t_ind; static int google, da_app;        // t_ind: l'ultimo Indietro mandato a Chrome; da_app: la pagina l'ha aperta un'altra app; attesa: un indirizzo da aprire appena si puo', e da quando (0: si aspetta e basta)

enum { PE_NO, PE_POI, PE_PC, PE_PAGINA, PE_MANCA };             // il permesso di Google per le altre app: niente; da chiedere appena c'e' il PC; chiesto al PC se e' pronto; aperta la pagina di Google; sul PC manca il client
static int alta, da_web; static long t_apri, t_no, t_url; static char prima[420];      // alta: l'altezza detta a Chrome; da_web: ci si e' arrivati da una pagina di NetSurf; t_apri: si aspetta il PC per aprire Internet, senno' si usa NetSurf; t_no: quando non ha risposto; t_url: chiesto l'indirizzo, per la stella; prima: la pagina di apertura
#define ATTESA 4000                             // ms che si danno al PC per rispondere
#define RIPOSO 60000                            // e per quanto poi non ci si prova piu'
static int pe_st; static long pe_t; static char pe_cose[48];     // quali app: posta,agenda,contatti,youtube

static void cmd(const char *s) { if (nv_in >= 0) write(nv_in, s, strlen(s)); }
static int bot(void) { return kbd ? KBY : NAVY; }
static void pagina(void) { if (scr == S_NV) inval(0, W_TOP, W, bot() - W_TOP); }
static void vista(void)
{
    int v = bot() - W_TOP, o = kbd && campo ? imax(0, imin((cu_y >= 0 ? cu_y + cu_h : t_y) + 40 - v, W_PH - v)) : 0;
    if (o != off) { off = o; pagina(); }
}
static void tastiera(int on) { if (on == kbd) return; kbd = on; t_via = 0; if (scr == S_NV) inval_all(); vista(); }
static void saluto(void)                        // le misure della pagina e i colori: Chrome prende quelli della barra dell'iPad
{
    char c[64], x[8]; unsigned t = C(BOX); int i;
    for (i = 0; i < 6; i++) x[i] = "0123456789abcdef"[t >> (20 - 4 * i) & 15]; x[6] = 0;
    snprintf(c, sizeof c, "V 1 %d %d %d %s\n", W, alta = W_PH, as_dk ? 1 : 0, x); cmd(c);
}

// ---------------------------------------------------------- nv, il programma che riceve
static void chiudi_tubi(void) { if (nv_in >= 0) close(nv_in); if (nv_ev >= 0) close(nv_ev); nv_in = nv_ev = -1; nv_pid = pc = got = suona = indietro = pieno = campo = dito = due = chiuso = 0; cu_y = -1; tit[0] = err[0] = 0; tastiera(0); }
static void parti(void)
{
    static char *av[] = {(char *)NVBIN, 0}, *ev[] = {(char *)"NSIPAD_SHM=" RUNDIR "/navi.fb",
#ifdef UI_TEST
        (char *)"NV_PORTA=3132", (char *)"SUONO_SOCK=" RUNDIR "/suono.sock",
#endif
        0}; int fd; long p;
    if (nv_pid) return;
    if (!px && (fd = open(RUNDIR "/navi.fb", O_RDWR | O_CREAT | O_CLOEXEC, 0600)) >= 0) {
        if (!my_syscall2(__NR_ftruncate, fd, PG_AREA * 4)) { p = my_syscall6(__NR_mmap2, 0, PG_AREA * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) px = (unsigned *)p; }
        close(fd);
    }
    if (px && exists(NVBIN)) nv_pid = spawn(av, ev, RUNDIR "/navi.log", &nv_in, &nv_ev);
    if (!nv_pid) strcpy(err, "Il programma dell'app non parte"); else saluto();
}
static void ferma(void)                         // si chiude tutto: Chrome salva le schede e le ritrova la prossima volta
{
    cmd("q\n"); chiudi_tubi(); attesa[0] = 0;
    if (px) { my_syscall2(__NR_munmap, px, PG_AREA * 4); px = 0; unlink(RUNDIR "/navi.fb"); }
}
static void morto(int p) { if (p && p == nv_pid) { chiudi_tubi(); if (scr == S_NV) { strcpy(err, "Il collegamento si è chiuso"); inval_all(); } } }

// ---------------------------------------------------------- quello che arriva
static void mostra(int x, int y, int w, int h)
{
    int a = imax(W_TOP, W_TOP + y - off), b = imin(bot(), W_TOP + y - off + h);
    if (!got) { got = 1; chiuso = 0; err[0] = 0; inval_all(); }
    if (scr != S_NV || rc_on || a >= b || pe_st == PE_MANCA) return;
    if (dlg_on || locked || cc_on || nt_on || toast[0] || show_cur) inval(x, a, w, b - a);
    else blit(px - (W_TOP - off) * W, x, a, x + w, b, orient);      // dritto sullo schermo, senza passare da bb
}
// Il consenso si da' nella pagina di Google, in Chrome; il PC (consenso.py) manda quello che ne esce, e da qui va al sistema (google.h): lo mette al sicuro lui
static void pe_no(const char *perche) { pe_st = PE_NO; if (scr == S_NV) go(S_STORE); two_lines("Non collegato", perche); }
static void pe_chiedi(void) { if (pc) { cmd("g ?\n"); pe_st = PE_PC; pe_t = t_ms; } else pe_st = PE_POI; }
static void pe_arriva(char *s)
{
    char c[60]; int f, n;
    if (!strncmp(s, "pagina ", 7)) {            // l'indirizzo della pagina, chiesto con la stella
        if (!t_url) return;
        t_url = 0; if (strncmp(s + 7, "http", 4)) say("Questa pagina non si può aggiungere"); else fav_tog(s + 7, tit); return;
    }
    if (!strcmp(s, "pronto")) { if (pe_st != PE_PC) return; pe_st = PE_PAGINA; snprintf(c, sizeof c, "g %s\n", pe_cose); cmd(c); }
    else if (!strcmp(s, "manca")) { if (pe_st == PE_NO) return; pe_st = PE_MANCA; tastiera(0); if (scr == S_NV) inval_all(); }
    else if (!strncmp(s, "no ", 3)) { if (pe_st != PE_NO) pe_no(s + 3); }
    else if (!strncmp(s, "si ", 3)) {           // anche se intanto si e' usciti: il permesso ormai c'e'
        pe_st = PE_NO; s += 3; n = strlen(s); s[n++] = '\n'; unlink(RUNDIR "/google.nuovo~"); f = open(RUNDIR "/google.nuovo~", O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (f >= 0) { if (write(f, s, n) == n) my_syscall2(__NR_rename, RUNDIR "/google.nuovo~", RUNDIR "/google.nuovo"); close(f); }
        memset(s, 0, n);
    }
}
static void manda_cb(void);
static void apertura(void) { char c[430]; if (!prima[0]) return; snprintf(c, sizeof c, "p %s\n", prima); cmd(c); prima[0] = 0; }      // il PC la apre solo se Chrome e' su una scheda vuota
static void evento(char *l)
{
    int v[5] = {0, 0, 0, 0, 0}, i; char c0[16], *s = l + (l[1] == ' ' ? 2 : 1), *q; const char *r = s;
    switch (l[0]) {
    case 'D':
        for (i = 0; i < 5 && *r; i++) { v[i] = atoi(r); r = skip(r, 1); }
        if (v[0] >= 0 && v[1] >= 0 && v[2] > 0 && v[3] > 0 && v[0] + v[2] <= W && v[1] + v[3] <= W_PH) mostra(v[0], v[1], v[2], v[3]);
        if (v[4]) cmd("N\n");
        break;
    case 'P':
        pc = s[0] == '1'; got = chiuso = campo = indietro = pieno = 0; err[0] = tit[0] = 0; if (pc) strlcpy(pcn, skip(skip(s, 1), 1), sizeof pcn); tastiera(0); if (scr == S_NV) inval_all();
        if (pc) manda_cb();
        if (pc && pe_st == PE_POI) pe_chiedi(); else if (!pc && (pe_st == PE_PC || pe_st == PE_PAGINA)) pe_st = PE_POI;
        if (pc) { t_no = 0; snprintf(c0, sizeof c0, "m %d\n", ws_eg); cmd(c0); if (t_apri) { t_apri = 0; apertura(); } }
        if (pc && attesa[0]) { static char c[2110]; snprintf(c, sizeof c, "o %s\n", attesa); cmd(c); attesa[0] = 0; }
        break;
    case 'T':
        strlcpy(tit, s, sizeof tit); if (scr == S_NV) inval(0, 0, W, TOPH);
        // un sito aperto da un'altra app, a volte in una scheda che era vuota: tornando indietro fino a li' si torna all'app
        if (scr == S_NV && da_app && t_ms - t_ind < 2500 && (!strcmp(tit, "Nuova scheda") || !strcmp(tit, "New Tab"))) { indietro = 0; action(B_BACK); }
        break;
    case 'M': if (scr == S_NV && s[0]) say(s); break;
    case 'E': strlcpy(err, s, sizeof err); got = 0; if (scr == S_NV) inval_all(); break;
    case 'X': chiuso = 1; got = campo = indietro = pieno = 0; tit[0] = 0; tastiera(0); if (scr == S_NV) inval_all(); break;
    case 'B': indietro = s[0] == '1'; break;
    case 'O': pe_arriva(s); break;
    case 'G': pieno = s[0] == '1'; if (scr == S_NV) inval(0, NAVY, W, NAVH); break;
    case 'S': suona = s[0] == '1'; break;
    case 'W': i = s[0] == '1'; if (i != google) { google = i; put_file(NVDAT, i ? "google 1\n" : "google 0\n", 9); } break;
    case 'C': for (q = s; *q; q++) if (*q == 31) *q = '\n'; cb_from8(s, q - s); break;
    case 'K':
        if (s[0] != '1') { campo = 0; if (kbd) t_via = t_ms + 250; break; }          // forse si passa solo a un altro campo
        for (r = skip(skip(s, 1), 1), i = 0; i < 4 && *r; i++) { v[i] = atoi(r); r = skip(r, 1); }
        campo = 1; t_via = 0; cu_y = v[1]; cu_h = v[3]; if (!kbd && !dito && t_tocco && t_ms - t_tocco < VISTO) tastiera(1); vista();
        break;
    }
}
static void rinuncia(void);
static void giro(void)
{
    static char b[42000]; static int n, chi; int r, k; char *s, *e;
    if (t_via && t_ms >= t_via) { t_via = 0; if (!campo) tastiera(0); }
    if (attesa[0] && t_attesa && !pc && t_ms - t_attesa > ATTESA) { rinuncia(); return; }
    if (t_apri && !pc && t_ms - t_apri > ATTESA) { rinuncia(); return; }
    if (t_url && t_ms - t_url > 4000) { t_url = 0; say("Il PC non dice l'indirizzo: aggiorna navigatore.py"); }
    if (pe_st == PE_PC && t_ms - pe_t > 3000) pe_no("Il programma del Navigatore sul PC è di una versione vecchia: aggiornalo, e riprova.");
    if (nv_ev < 0) { n = 0; return; }
    if (chi != nv_pid) { chi = nv_pid; n = 0; }
    for (k = 0; k < 8 && nv_ev >= 0 && (r = read(nv_ev, b + n, sizeof b - 1 - n)) > 0; k++) {
        n += r; b[n] = 0;
        for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; if (e > s) evento(s); if (nv_ev < 0) { n = 0; return; } }
        n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
    }
}

// ---------------------------------------------------------- dita e tastiera: tutto a Chrome, che scorre, ingrandisce e apre i suoi menu
static void dillo(char che, int n, int x, int y) { char c[48]; snprintf(c, sizeof c, "t %c %d %d %d\n", che, n, imax(0, imin(W - 1, x)), imax(0, imin(W_PH - 1, y - W_TOP + off))); cmd(c); }
static int tocco(int ev, int x, int y)
{
    if (ev == T_DOWN) {
        if (!got || !pc || y >= bot() || pe_st == PE_MANCA) return 0;
        dito = 1; sx = x; sy = y; dillo('g', 0, x, y); return 1;
    }
    if (!dito) return 0;
    if (ev == T_MOVE) dillo('m', 0, x, y);
    if (ev == T_CANCEL) { dito = 0; dillo('x', 0, x, y); }
    if (ev == T_UP) {
        dito = 0; dillo('s', 0, x, y); t_tocco = t_ms; t_y = y - W_TOP + off;
        if (campo && !kbd && iabs(x - sx) < 14 && iabs(y - sy) < 14 && (cu_y < 0 || (t_y > cu_y - 28 && t_y < cu_y + cu_h + 28))) tastiera(1);        // toccato di nuovo il campo in cui si stava scrivendo
    }
    return 1;
}
static int pizzico(int ev, int x1, int y1, int x2, int y2)
{
    static int a, b, c, d;
    if (ev == T_DOWN) { if (!got || !pc || y1 >= bot() || y2 >= bot() || pe_st == PE_MANCA) return 0; if (!dito) dillo('g', 0, x1, y1); dito = 0; due = 1; dillo('g', 1, x2, y2); }
    else if (!due) return 0;
    else if (ev == T_UP) { dillo('s', 1, c, d); dillo('s', 0, a, b); due = 0; t_tocco = 0; return 1; }
    else { if (x1 != a || y1 != b) dillo('m', 0, x1, y1); if (x2 != c || y2 != d) dillo('m', 1, x2, y2); }
    a = x1; b = y1; c = x2; d = y2; return 1;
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
static int kb_nv(void) { return kbd; }
static void manda_cb(void)                       // quelli dell'iPad li ha anche Chrome: si incolla col suo menu
{
    static char s[8200]; static int c1; static unsigned c2; unsigned h = 0; int i, n = 2;
    for (i = 0; i < cb_n && i < 2700; i++) h = h * 31 + cb[i];
    if (!cb_n || (c1 == cb_n && c2 == h)) return;
    c1 = cb_n; c2 = h; strcpy(s, "c ");
    for (i = 0; i < cb_n && i < 2700; i++) n += u8put(s + n, cb[i] == '\n' ? 31 : cb[i]);
    s[n++] = '\n'; s[n] = 0; cmd(s);
}

// ---------------------------------------------------------- disegnare
static void aspetta(void)                       // non c'e' ancora niente da mostrare: che cosa fare
{
    int w = imin(W - 48, 720), x = (W - w) / 2, y = PORT ? 200 : 96, h; const char *t;
    if (err[0]) { empty(y, SY_warning, "Qualcosa non va", err); return; }
    if (chiuso) { empty(y, SY_language, "Chrome è chiuso", "Le schede che avevi aperte tornano da sole."); return; }
    if (pc) { empty(y, SY_language, "Apro Chrome sul PC", "Ci vuole qualche secondo."); return; }
    if (t_apri || (attesa[0] && t_attesa)) { empty(y, SY_language, "Cerco il PC", "Se non risponde, uso il browser dell'iPad."); return; }
    if (!usb_up) empty(y, SY_cable, "Collega l'iPad al PC", "Chrome gira sul PC: qui arriva solo col cavo USB.");
    else empty(y, SY_desktop_windows, "Il PC non risponde ancora", "Appena si collega, Chrome compare da solo.");
    y += 180; t = "Se non l'hai già fatto, avvia sul PC il programma che porta qui Chrome: è nel repository di AppStorEight. Da quella cartella:"; h = para_h(&f_txt, w - 48, t);
    card(x, y, w, h + 92); y = para(&f_txt, x + 24, y + 20, w - 48, t, C(ON_SURFACE_VAR)); rrect(x + 24, y + 8, w - 48, 44, 8, C(BOX_HIGHEST), 256);
    text(&f_m10, x + 40, y + 8 + (44 - f_m10.h) / 2, "python3 navigatore/navigatore.py", C(ON_SURFACE));
}
static void manca(void)                          // il permesso per le altre app: serve un progetto Google di chi usa l'iPad
{
    int w = imin(W - 48, 720), x = (W - w) / 2, y = PORT ? 160 : 72, h; const char *t = "Per dare il permesso alle app serve un progetto Google tutto tuo: è gratuito, si crea una volta sola, e il permesso resta fra te e Google. I passi sono nel file GOOGLE.md, accanto al programma del Navigatore sul PC. L'ultimo è questo comando:";
    empty(y, SY_account_circle, "Manca un passo sul PC", "Poi torna qui e riprova."); y += 180; h = para_h(&f_txt, w - 48, t); card(x, y, w, h + 92); y = para(&f_txt, x + 24, y + 20, w - 48, t, C(ON_SURFACE_VAR)); rrect(x + 24, y + 8, w - 48, 44, 8, C(BOX_HIGHEST), 256);
    text(&f_m10, x + 40, y + 8 + (44 - f_m10.h) / 2, "python3 navigatore/navigatore.py google FILE.json", C(ON_SURFACE));
}
static void disegna(void)
{
    int y, b = bot();
    wb_draw();
    if (pe_st == PE_MANCA) { manca(); return; }
    if (!got || !px) { aspetta(); return; }
    for (y = imax(cy0, W_TOP); y < imin(cy1, b); y++) cpy32(bb + y * W + cx0, px + (y - W_TOP + off) * W + cx0, cx1 - cx0);
}
static const unsigned *righe(int y)             // per l'immagine delle app recenti: la pagina non passa da bb
{
    int j; if (scr != S_NV || !px || !got) return 0;
    for (j = imax(y, W_TOP); j < imin(y + 4, bot()); j++) cpy32(bb + j * W, px + (j - W_TOP + off) * W, W);
    return 0;
}
static void bottoni(void)
{
    int st = got && pe_st != PE_MANCA ? ST_TXT : ST_DIS, y = PORT ? 200 : 96;
    if (pe_st == PE_MANCA) add(B_NVTORNA, W / 2 - 110, y + 420, 220, 48, ST_ACC, "Ho capito"); else {
    if (!got && !pc) add(B_NAVI, W / 2 - 110, y + 380, 220, 48, ST_NORM, "Continua senza PC");
    if (!got && pc && (chiuso || err[0])) add(B_NVRIAPRI, W / 2 - 90, y + 180, 180, 48, ST_ACC, "Riapri"); }
    nav(B_NVKB, 292, 160, kbd ? ST_NORM : st, SY_keyboard "  Tastiera");
    nav(B_NVMENO, 460, 56, st, SY_text_decrease); nav(B_NVPIU, 520, 56, st, SY_text_increase);
    nav(B_NVPIENO, 584, 200, st, pieno ? SY_fullscreen_exit "  Mostra le barre" : SY_fullscreen "  Pagina intera");
    nav(B_NVSTELLA, 899, 56, st, SY_star); nav(WB_GEAR, 960, 56, ST_TXT, SY_settings); wb_layout();
}
static int azione(int id)
{
    switch (id) {
    case B_NV: go(S_NV); break;
    case B_NVKB: tastiera(!kbd); break;
    case B_NVMENO: cmd("k meno\n"); break;
    case B_NVPIU: cmd("k piu\n"); break;
    case B_NVPIENO: cmd("k intero\n"); break;         // com'e' andata lo dice il PC (G)
    case B_NVSTELLA: if (got && pc && !t_url) { t_url = t_ms ? t_ms : 1; cmd("u\n"); } break;
    case WB_GEAR: case WB_MORE: go(S_WSET); break;
    case B_NVTORNA: pe_st = PE_NO; go(S_STORE); break;
    case B_NVRIAPRI: chiuso = 0; err[0] = 0; cmd("v 1\n"); inval_all(); break;
    default:
        if (scr != S_NV || id < WB_ROW || id >= WB_ROW + fv_n) return 0;
        { static char u[2100]; strlcpy(u, fv[id - WB_ROW].u, sizeof u); if (!pc || !nv_open(u, 1)) w_open(u); }       // un preferito della barra
    }
    return 1;
}
static int torna(void)
{
    if (kbd) { tastiera(0); return 1; }
    if (pe_st == PE_MANCA) { azione(B_NVTORNA); return 1; }
    if (!got || !pc) { if (!da_web) return 0; go(S_WEB); return 1; }
    if (pieno) { cmd("k intero\n"); return 1; }
    if (indietro) { t_ind = t_ms; cmd("k indietro\n"); return 1; }
    if (da_web) { go(S_WEB); return 1; }
    return 0;                                   // la prima pagina: si esce
}
static void entra(int da) { (void)da; char c[32]; if (!nv_pid) parti(); else if (alta != W_PH) { got = 0; off = 0; snprintf(c, sizeof c, "s %d %d\n", W, alta = W_PH); cmd(c); }      // la barra dei preferiti e' stata tolta o messa
    snprintf(c, sizeof c, "m %d\n", ws_eg); cmd(c); cmd("z 0\nv 1\n"); if (pc) manda_cb(); }
static void esce(int a) { if (a == S_NV) return; attesa[0] = 0; da_app = da_web = 0; t_apri = t_url = 0; pe_st = PE_NO; if (dito) { dito = 0; cmd("t x 0 0 0\n"); } tastiera(0); cmd("v 0\n"); }
static void dorme(int on) { if (on == 1) cmd("v 0\n"); else if (!on && scr == S_NV) cmd("v 1\n"); }
static void zitto(void) { if (scr != S_NV) cmd("z 1\n"); }
static void girato(void) { char c[32]; if (!nv_pid) return; got = 0; off = 0; tastiera(0); snprintf(c, sizeof c, "s %d %d\n", W, alta = W_PH); cmd(c); if (scr == S_NV) inval_all(); }
static void ogni_secondo(void) { static int u; if (u != usb_up) { u = usb_up; if (scr == S_NV && !got) inval_all(); } }
static int sveglio(void) { return suona && scr == S_NV; }      // un video: lo schermo non si spegne
static const char *titolo(char *b, int n) { strlcpy(b, tit[0] ? tit : "Internet", n); return b; }
int nv_open(const char *url, int solo)          // da un'altra app: vedi servizi.h
{
    static char c[2110], v[2100]; const char *u; int w = scr == S_WEB;
    if (!strncmp(url, "google:", 7)) { strlcpy(pe_cose, url + 7, sizeof pe_cose); attesa[0] = 0; if (scr != S_NV) go(S_NV); da_app = 1; t_ind = -9999; pe_chiedi(); return 1; }          // non e' un indirizzo: il permesso per altre app
    if (!strncmp(url, "apri:", 5)) {            // si tocca Internet: Chrome com'era; se non c'era niente, questa pagina
        if (scr == S_NV || !usb_up || (!pc && t_no && t_ms - t_no < RIPOSO)) return 0;
        strlcpy(prima, url + 5, sizeof prima); attesa[0] = 0; go(S_NV); if (pc) apertura(); else t_apri = t_ms ? t_ms : 1;
        return 1;
    }
    if (!strncmp(url, "https://html.duckduckgo.com/html/?", 34)) { snprintf(v, sizeof v, "https://duckduckgo.com/?%s", url + 34); url = v; }        // la ricerca: qui ci vuole la pagina intera, non quella per i browser semplici
    if (strlen(url) >= sizeof attesa || strncmp(url, "http", 4) || (!solo && (!usb_up || (!pc && t_no && t_ms - t_no < RIPOSO)))) return 0;
    for (u = url; *u; u++) if (*u <= ' ' || strchr("\"<>\\", *u)) return 0;
    if (!pc) { strlcpy(attesa, url, sizeof attesa); t_attesa = solo ? 0 : t_ms; }
    if (scr != S_NV) go(S_NV);
    da_app = 1; da_web |= w; t_ind = -9999; if (pc) { snprintf(c, sizeof c, "o %s\n", url); cmd(c); }
    return 1;
}
int nv_stato(void)
{
    static int letto; char b[16];
    if (!letto) { letto = 1; if (rdfile(NVDAT, b, sizeof b) > 7 && !strncmp(b, "google ", 7)) google = b[7] == '1'; }
    return 1 | (pc && usb_up ? 2 : 0) | (google ? 4 : 0);
}
static void rinuncia(void)                      // il PC non si e' fatto vivo: si va avanti con NetSurf
{
    static char u[2100], v[2100]; static const char g[] = "https://www.google.com/search?q=";
    strlcpy(u, attesa, sizeof u); attesa[0] = prima[0] = 0; t_apri = 0; t_no = t_ms ? t_ms : 1; if (scr != S_NV) return;
    if (!u[0]) { action(B_NAVI); return; }
    if (!strncmp(u, g, sizeof g - 1)) { snprintf(v, sizeof v, "https://html.duckduckgo.com/html/?kl=it-it&q=%s", u + sizeof g - 1); w_visit(v); return; }      // li' i risultati di Google non si vedono
    w_visit(u);
}
static const struct ap_word words[] = {{0}};
APP = {APP_HEAD("navigatore", "Navigatore"), .home = B_NV, .ord = 12, .scr = {S_NV}, .words = words, .ev = {&nv_ev}, .sym = &ic_explore, .hue = 13, .stop = ferma, .close = ferma, .leave = esce, .enter = entra, .layout = bottoni,
    .draw = disegna, .title = titolo, .action = azione, .back = torna, .kb = kb_nv, .key = tasto, .touch = tocco, .pinch = pizzico, .turned = girato, .tick = giro, .second = ogni_secondo, .reaped = morto, .busy = sveglio, .hush = zitto,
    .sleep = dorme, .row = righe};
