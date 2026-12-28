// posta.c - l'app Posta. Con i server parla motore.c, dentro il browser ("nsfb --app posta"): un programma a parte, acceso finche'
// si usa l'app e per tre minuti dopo; ogni quarto d'ora, col Wi-Fi, guarda se c'e' posta nuova (mai suoni). Qui: l'elenco, la lettura (nel
// lettore del sistema, leggi.h), la scrittura (nell'editor delle Note, n_emb) e l'account. La bozza e' una sola e resta nei Documenti, nascosta.
#include "ipadui.h"
#include "icona.h"
#include "comune/parole.h"
#include "comune/iniziali.h"
#include "comune/gabbia.h"
#include "comune/google.h"
#define PO_DIR RUNDIR "/posta"
#define PO_AT RUNDIR "/allegati"                // quelli aperti o da inoltrare, col loro nome: fuori dalla cartella del servizio, che cosi' non li tocca piu'
#define PO_CONF RUNDIR "/posta.conf"            // c'e' la password: non sta nei Documenti, che si possono condividere (lo salva /bin/memo)
#define PO_PROVA RUNDIR "/posta.prova"
#define CP_TXT DOCDIR "/.bozza.txt"
#define CP_DAT DOCDIR "/.bozza.dat"
#define PO_MAX 300
#define PO_ROW 84
#define PO_Y (TOPH + 64)
#define PO_FOLD 48
#define CP_ATT 10
#ifdef UI_TEST
#define PO_IDLE 6000
#define PO_CHECK 5000
#else
#define PO_IDLE 180000
#define PO_CHECK 900000
#endif
enum { PF_NEW = 1, PF_RE = 2, PF_STAR = 4, PF_ATT = 8 };
static struct { unsigned long uid; long at; const char *from, *addr, *subj, *prev; char fl, sel; } PO[PO_MAX]; static int po_n, po_tot; static char po_buf[180000];
static struct { char kind, name[60]; } po_fo[PO_FOLD]; static int po_fn;
static int po_pid, po_in = -1, po_ev = -1, po_wifi, po_acc = -1, po_k, po_want = 50, po_load, po_sf, po_srch, po_pick, po_sel, po_unread, po_prog;
static unsigned long po_lastu; static long po_used, po_chk; static char po_err[120], po_q[80]; static struct scroll sc_mail = {.dir = -1};
// Il messaggio aperto. ms_want: quello chiesto e non ancora arrivato; at_f: gli allegati gia' scaricati; at_i, at_do: quello in arrivo e che cosa farne (1 aprire, 2 salvare, 3 inoltrare)
static struct { unsigned long uid; int k, body, pos; long at; char from[260], reply[260], to[4200], cc[4200], subj[420], mid[420], refs[1000]; struct { int id; unsigned long size; char name[112]; } a[12]; } ms;
static int ms_na; static unsigned long ms_want, at_uid, at_u, at_fu; static int ms_ao, ms_an, ms_ai, at_i = -1, at_do, at_fw; static char at_f[12][112];       // at_fw: quelli ancora da prendere per l'inoltro di at_fu
// La bozza. cp_ms: si e' partiti da un messaggio aperto; cp_note: la nota che era aperta in Note
static char cp_to[2000], cp_cc[2000], cp_subj[300], cp_mid[420], cp_refs[1000], cp_att[CP_ATT][256], cp_note[256], cp_pt[300]; static unsigned long cp_ruid;
static int cp_na, cp_rk, cp_cco, cp_has = -1, cp_dirty, cp_busy, cp_ms, cp_nc, cp_nk, cp_kind, cp_nosub, cp_cur; static long cp_t;
static char ac_v[6][160]; static int ac_busy, ac_auto, ac_g;     // nome, indirizzo, password, utente, server in arrivo, server in uscita; ac_g: al posto della password c'e' l'account Google (comune/google.h)
enum { B_ACG = B_APP + 760 };
#define MS_ON (rd_from == S_MAIL)               // su S_READ: la pagina e' un messaggio
#define PO_SCR (scr == S_MAIL || scr == S_COMP || scr == S_MACC || (scr == S_READ && MS_ON))
static void ms_show(int pos); static void ms_back(void); static void cp_open(void); static void cp_start(int kind, const char *to); static void ac_ok(void); static void at_got(const char *n); static void ac_open(void); static void at_next(void); static void cp_drop(void);

int cp_uses(const char *p) { int i; for (i = 0; i < cp_na; i++) if (!strcmp(cp_att[i], p)) return 1; return 0; }

// L'account Google: il permesso ce l'ha il sistema, che quando glielo si chiede fa avere un gettone da un'ora, buono solo per la posta (desktop/google.h). Qui passa soltanto
#define GT_VUOLE RUNDIR "/google.vuole"
#define GT_ECCO RUNDIR "/google.gettone"
static int gt_on; static long gt_t;
static void gt_via(void) { if (gt_on) { unlink(GT_VUOLE); unlink(GT_ECCO); } gt_on = 0; }
static void gt_manda(const char *s) { gt_via(); if (po_in >= 0) write(po_in, s, strlen(s)); }
static int gt_altro(void)                       // in AppStorEight adesso c'e' un account che non e' quello di questa casella
{ static char b[1400]; char *p, *e; b[0] = 0; rdfile(PO_DIR "/conf", b, sizeof b); if (!(p = strstr(b, "\nindirizzo="))) return 0; p += 11; if ((e = strchr(p, '\n'))) *e = 0; return !eqi(p, gl_chi); }
static void gt_chiedi(int rifiutato)
{
    int f;
    if (!gl_c_e("posta")) { gt_manda("G - L'account Google non è più collegato, o non per la Posta: si fa in AppStorEight\n"); return; }
    if (gt_altro()) { gt_manda("G - In AppStorEight adesso è collegato un altro account Google\n"); return; }
    unlink(GT_ECCO); unlink(GT_VUOLE); f = open(GT_VUOLE, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600); if (f >= 0) { if (rifiutato) write(f, "1", 1); close(f); }
    gt_on = 1; gt_t = t_ms;
}
static void gt_tick(void)
{
    static char b[2300], c[2300]; char *e;
    if (!gt_on) return;
    if (exists(GT_VUOLE)) { if (t_ms - gt_t > 45000) gt_manda("G - AppStorEight non risponde\n"); return; }
    b[0] = 0; rdfile(GT_ECCO, b, sizeof b); if ((e = strchr(b, '\n'))) *e = 0;
    if (!strncmp(b, "OK ", 3)) snprintf(c, sizeof c, "G %ld %s\n", (long)imax(1, (num(b + 3) - t_ms) / 1000), skip(b + 3, 1)); else snprintf(c, sizeof c, "G - %s\n", !strncmp(b, "ERR ", 4) ? b + 4 : "Non riesco ad avere il permesso di Google");
    gt_manda(c); memset(b, 0, sizeof b); memset(c, 0, sizeof c);
}

// La casella dell'account Google si vede finche' quell'account resta collegato, e per la Posta: scollegandolo i messaggi spariscono anche da qui, e il servizio si ferma
static int gt_ko; static long gt_v; static char gt_ind[160];           // gt_ko: 1 = non e' collegato, 2 = ce n'e' un altro; gt_ind: l'indirizzo di questa casella, vuoto se non usa l'account
static void gt_casella(void)                    // la casella e' cambiata, o e' la prima volta che si guarda
{
    static char b[1400]; char *p, *e; gt_v = gt_ko = 0; gt_ind[0] = b[0] = 0; rdfile(PO_CONF, b, sizeof b);
    if (strstr(b, "\ngoogle=1\n") && (p = strstr(b, "\nindirizzo="))) { p += 11; if ((e = strchr(p, '\n'))) *e = 0; strlcpy(gt_ind, p, sizeof gt_ind); }
    memset(b, 0, sizeof b);
}
static void gt_guarda(void);

// ---------------------------------------------------------- il servizio
static void po_down(void) { gt_via(); if (po_in >= 0) close(po_in); if (po_ev >= 0) close(po_ev); po_in = po_ev = -1; po_load = ms_want = po_prog = 0; at_i = -1; at_fw = 0; }
static void po_stop(void) { if (po_pid) kill(po_pid, SIGTERM); po_pid = 0; po_down(); }
static int po_start(const char *conf)
{
    static char px[64]; static char *av[] = {(char *)NSDIR "/nsfb", (char *)"--app", (char *)"posta", px, (char *)PO_DIR, (char *)PO_DIR "/conf", 0}, *ev[] = {(char *)"PATH=/bin", (char *)"HOME=" RUNDIR, (char *)"GABBIA=posta", 0};
    po_used = t_ms; if (po_pid) return 1;
    if (!exists(av[0])) { say("La posta ha bisogno del browser, che non c'è"); return 0; }
    po_wifi = wifi_on(); strlcpy(px, po_wifi ? "-" : "http://" PROXY_IP ":3128", sizeof px); gb_cart(PO_DIR, GB_POSTA, 1); gb_copia(conf, PO_DIR "/conf", GB_POSTA);       // gira senza permessi: vede solo la sua cartella
    if (!(po_pid = spawn(av, ev, RUNDIR "/posta.log", &po_in, &po_ev))) say("La posta non parte");
    return po_pid != 0;
}
static void po_L(char *c, int n) { snprintf(c, n, "L %d %d %s\n", po_k, po_want, po_k && po_k < po_fn ? po_fo[po_k].name : ""); }     // col nome: se intanto le cartelle sono cambiate il servizio se ne accorge
static void po_cmd(const char *s)
{
    char c[120]; int was = po_pid;
    if (gt_ko || !po_start(PO_CONF)) return;
    if (!was && strchr("RVUDHAS", s[0])) { po_L(c, sizeof c); write(po_in, c, strlen(c)); }      // appena acceso: prima la cartella giusta
    write(po_in, s, strlen(s));
}
static void po_cmdu(char c, unsigned long uid) { char s[32]; snprintf(s, sizeof s, "%c %lu\n", c, uid); po_cmd(s); }
static void po_new(void) { char s[32]; snprintf(s, sizeof s, "N %lu\n", po_lastu); po_cmd(s); po_chk = t_ms; }
static void po_refresh(void)                    // l'elenco della cartella aperta, di nuovo dal server
{
    char c[120]; int was = po_pid;
    if (po_acc <= 0 || gt_ko) return;
    po_err[0] = 0; po_L(c, sizeof c); if (was) po_cmd(c); else if (po_start(PO_CONF)) write(po_in, c, strlen(c)); po_load = po_pid != 0; if (!po_k) po_new();
    if (scr == S_MAIL) inval_all();
}

// ---------------------------------------------------------- elenco
static const char *po_fname(int k) { return k < po_fn ? po_fo[k].name : "In arrivo"; }
static int po_kind(int k) { return k < po_fn ? po_fo[k].kind : k ? '-' : 'I'; }
static int po_where(char kind) { int i; for (i = 0; i < po_fn; i++) if (po_fo[i].kind == kind) return i; return -1; }
static int po_find(unsigned long uid) { int i; for (i = 0; i < po_n; i++) if (PO[i].uid == uid) return i; return -1; }
static int po_nsel(void) { int i, n = 0; for (i = 0; i < po_n; i++) n += PO[i].sel; return n; }
static void po_read(void)                       // l'elenco appena arrivato; restano le scelte e il punto in cui si era
{
    static unsigned long su[PO_MAX]; char p[120], *l, *e, *f[7]; int i, j, ns = 0, top = sc_mail.pos / PO_ROW; unsigned long tu = sc_mail.pos > 20 && top < po_n ? PO[top].uid : 0;
    for (i = 0; i < po_n; i++) if (PO[i].sel) su[ns++] = PO[i].uid;
    if (po_srch) strlcpy(p, PO_DIR "/listas", sizeof p); else snprintf(p, sizeof p, PO_DIR "/lista%d", po_k);
    po_n = po_tot = 0; po_buf[0] = 0; rdfile(p, po_buf, sizeof po_buf);
    for (l = po_buf; *l && po_n < PO_MAX; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        nw_fields(l, f, 7);
        if (!strcmp(f[0], "OK")) { po_tot = atoi(f[1]); continue; }
        i = po_n++; PO[i].uid = num(f[0]); PO[i].fl = (strchr(f[1], 'N') ? PF_NEW : 0) | (strchr(f[1], 'R') ? PF_RE : 0) | (strchr(f[1], 'S') ? PF_STAR : 0) | (strchr(f[1], 'A') ? PF_ATT : 0);
        PO[i].at = num(f[2]); PO[i].from = f[3][0] ? f[3] : f[4]; PO[i].addr = f[4]; PO[i].subj = f[5]; PO[i].prev = f[6];
        for (j = 0; j < ns && su[j] != PO[i].uid; j++) ;
        PO[i].sel = j < ns;
    }
    if (tu && (i = po_find(tu)) >= 0) sc_mail.pos += (i - top) * PO_ROW;
}
static void po_folders(void)                    // "tipo TAB nome", una per riga
{
    static char b[4000]; char *l, *e, *f[2];
    po_fn = 0; rdfile(PO_DIR "/cartelle", b, sizeof b);
    for (l = b; *l && po_fn < PO_FOLD; l = e) { if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l); nw_fields(l, f, 2); po_fo[po_fn].kind = f[0][0]; strlcpy(po_fo[po_fn++].name, f[1], sizeof po_fo[0].name); }
}
static int ms_ix(void) { return ms.k == po_k ? po_find(ms.uid) : -1; }          // il messaggio aperto, nell'elenco
static void po_folder(int k)
{
    po_k = k; ms_want = 0; po_n = po_srch = po_sf = po_pick = po_sel = 0; po_want = 50; sc_mail.pos = sc_mail.v = 0; fm_clear(); po_read(); po_refresh(); inval_all();
}
static void po_unseen(int d) { int o = po_unread; if (po_k) return; po_unread = imax(0, po_unread + d); if (o != po_unread) inval(0, 0, W, TOPH); }
static void po_mark(int i, int seen)            // letto o da leggere: qui subito, sul server appena puo'
{
    if (i < 0 || (PO[i].fl & PF_NEW ? 0 : 1) == seen) return;
    PO[i].fl ^= PF_NEW; po_unseen(seen ? -1 : 1); po_cmdu(seen ? 'V' : 'U', PO[i].uid);
}
static void po_del(void)                        // i messaggi scelti: nel cestino
{
    int i, j = 0, k, n = 0; static char c[4000]; char t[60];
    k = snprintf(c, sizeof c, "D ");
    for (i = 0; i < po_n; i++) {
        if (PO[i].sel && k < (int)sizeof c - 16) { k += snprintf(c + k, 16, n++ ? ",%lu" : "%lu", PO[i].uid); if (PO[i].fl & PF_NEW) po_unseen(-1); }
        else { if (i != j) PO[j] = PO[i]; j++; }
    }
    if (!n) return;
    po_n = j; po_tot -= n; strcpy(c + k, "\n"); po_cmd(c); po_sel = 0;
    if (po_kind(po_k) == 'T' || po_where('T') < 0) strcpy(t, n == 1 ? "Messaggio eliminato" : "Messaggi eliminati"); else if (n == 1) strcpy(t, "Messaggio nel cestino"); else snprintf(t, sizeof t, "%d messaggi nel cestino", n);
    go(S_MAIL); say(t);
}
static void po_askdel(void)                     // dal cestino, o se il cestino non c'e', spariscono: meglio chiedere
{
    if (!po_nsel()) return;
    if (po_kind(po_k) != 'T' && po_where('T') >= 0) { po_del(); return; }
    ask(B_PODEL, "Eliminare per sempre?", "Non si può recuperare.", "Elimina", 1); if (po_nsel() == 1) { int i; for (i = 0; !PO[i].sel; i++) ; strlcpy(dlg.l2, clip(&f_txt, PO[i].subj, 500), sizeof dlg.l2); } else snprintf(dlg.l2, sizeof dlg.l2, "%d messaggi", po_nsel());
}
static void po_search(void)
{
    char c[100]; int l = strlen(po_q);
    while (l && po_q[l-1] == ' ') po_q[--l] = 0;
    fm_on = -1; shift = 0; if (!l) { inval_all(); return; }
    snprintf(c, sizeof c, "S %s\n", po_q); po_cmd(c); po_load = po_pid != 0; po_err[0] = 0; ms_want = 0; po_n = po_tot = 0; po_srch = 1; sc_mail.pos = 0; inval_all();
}
static void po_open(void)
{
    if (po_acc < 0) gt_casella();
    po_acc = exists(PO_CONF); if (!po_acc) { ac_open(); return; }
    gt_guarda();
    po_pick = po_sel = 0; if (po_sf) { po_sf = po_srch = 0; po_n = 0; }
    go(S_MAIL); if (!po_fn) po_folders(); if (!po_n) po_read(); po_refresh();
}

// ---------------------------------------------------------- le risposte del servizio
static void po_event(char *l)
{
    char *s = l[1] ? l + 2 : l + 1, *f[3]; int i;
    switch (l[0]) {
    case 'l':
        if (*s == 's' ? !po_srch : po_srch || atoi(s) != po_k) break;
        po_load = 0; po_err[0] = 0; po_read(); if (scr == S_MAIL) inval_all(); else if (scr == S_READ && MS_ON) inval(0, NAVY, W, NAVH); break;
    case 'c': {
        char o[60]; strlcpy(o, po_fname(po_k), sizeof o); po_folders();
        if (po_k && strcmp(o, po_fname(po_k))) { ms.k = -1; po_folder(0); }             // quella che si guardava non c'e' piu', o ha un altro numero
        if (scr == S_MAIL) inval_all();
        break; }
    case 'r': if (ms_want && num(s) == ms_want) { ms.uid = ms_want; ms.k = po_k; ms_want = 0; if (!dlg_on && !po_sel && (scr == S_MAIL || (scr == S_READ && MS_ON))) { if ((i = ms_ix()) >= 0 && PO[i].fl & PF_NEW) { PO[i].fl ^= PF_NEW; po_unseen(-1); } ms_show(0); } } break;
    case 'h': if (scr == S_READ && MS_ON && !dlg_on) w_visit("file://" PO_DIR "/pagina.html"); break;
    case 'p': po_prog = atoi(s); inval(0, 0, W, TOPH); break;
    case 'a': at_got(s); break;
    case 'i':
        cp_busy = 0; cp_drop(); say("Messaggio spedito"); inval(0, 0, W, TOPH); if (scr == S_MAIL) inval_all(); break;
    case 't': ac_ok(); break;
    case 'g': gt_chiedi(*s == '1'); break;
    case 'n': {
        int n; unsigned long nx = num(skip(s, 1)); static char t[96]; nw_fields(s, f, 3); n = atoi(skip(f[0], 2)); i = po_unread; po_unread = atoi(f[0]);
        if (nx) po_lastu = nx - 1;
        if (n > 0 && scr != S_MAIL) {
            if (n == 1) { snprintf(t, sizeof t, "Posta da %s", f[1]); if (f[2][0]) { int k = strlen(t); snprintf(t + k, sizeof t - k, ": %s", f[2]); } strlcpy(t, clip(&f_txt, t, 640), sizeof t); } else snprintf(t, sizeof t, "%d messaggi nuovi", n);
            if (scr != S_VID && scr != S_FILM && !locked && !nt_on) say(t);                              // un video non si disturba
        }
        else if (n > 0 && !po_k && !po_sf && !po_sel) po_refresh();
        if (scr == S_HOME && i != po_unread) inval_btn(B_POSTA);
        if (!PO_SCR && po_used < t_ms - PO_IDLE + 30000) po_used = t_ms - PO_IDLE;     // era acceso solo per guardare
        inval(0, 0, W, TOPH); break; }
    case 'e':
        l = s[1] ? s + 2 : s + 1;
        switch (*s) {
        case 'L': case 'S': po_load = 0; strlcpy(po_err, l, sizeof po_err); if (scr == S_MAIL) { if (po_n) say(l); inval_all(); } break;
        case 'R': ms_want = 0; say(l); if (scr == S_MAIL) inval_all(); break;
        case 'A': at_i = -1; po_prog = 0; if (strcmp(l, "Interrotto")) say(l); at_next(); inval(0, 0, W, TOPH); break;
        case 'H': say(l); break;
        case 'D': po_refresh(); say(l); break;
        case 'I': cp_busy = 0; two_lines("Messaggio non spedito", l); break;
        case 'T': ac_busy = 0; unlink(PO_PROVA); po_stop(); two_lines("Non riesco a collegarmi", l); break;
        }
    }
}
static void cp_save(void);
static void po_tick(void)
{
    static char b[2048]; static int n; static long wt; int r, w; char *s, *e;
    if (po_ev < 0) n = 0;
    while (po_ev >= 0 && (r = read(po_ev, b + n, sizeof b - 1 - n)) > 0) {
        n += r; b[n] = 0;
        for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; po_event(s); }
        n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
    }
    gt_tick(); if (cp_dirty && t_ms - cp_t > 1500) cp_save();
    if (t_ms - wt < 1000) return;
    wt = t_ms; w = wifi_on();
    if (PO_SCR || cp_busy || ac_busy || at_i >= 0) po_used = t_ms;
    if (po_acc < 0) { gt_casella(); po_acc = exists(PO_CONF); po_chk = t_ms - PO_CHECK + imin(60000, PO_CHECK); }                  // un minuto dopo l'accensione
    if (po_pid && w != po_wifi && !cp_busy && !ac_busy) { po_stop(); if (scr == S_MAIL) po_refresh(); }             // il Wi-Fi si e' acceso o spento
    else if (po_pid && t_ms - po_used > PO_IDLE) { po_stop(); if (!rt_by(B_POSTA)) dir_clean(PO_AT); }           // aperti in un'altra app, da cui si puo' tornare qui: restano
    gt_guarda(); if (po_acc > 0 && w && !ac_busy && !gt_ko && t_ms - po_chk > (scr == S_MAIL ? imin(120000, PO_CHECK) : PO_CHECK)) { r = po_pid; po_new(); if (!r) po_used = t_ms - PO_IDLE + 20000; }
}
static void po_reaped(int pid)
{
    if (!pid || pid != po_pid) return;
    po_pid = 0; if (po_load) strlcpy(po_err, "Il servizio della posta si è fermato", sizeof po_err);
    if (cp_busy) { cp_busy = 0; two_lines("Messaggio non spedito", "Il servizio della posta si è fermato: riprova."); }
    if (ac_busy) { ac_busy = 0; say("Prova non riuscita"); }
    po_down(); if (PO_SCR) inval_all();
}

// ---------------------------------------------------------- date e nomi
static void po_date(char *o, int n, long at)    // "10:32", "ieri", "24 dic", "24/12/25"
{
    long d = at / 86400, t = today(); int y, m, g, yy, mm, gg;
    if (d == t) { hhmm(o, at % 86400); return; }
    if (d == t - 1) { strlcpy(o, "ieri", n); return; }
    d_civil(d, &y, &m, &g); d_civil(t, &yy, &mm, &gg);
    if (y == yy || (t > d && t - d < 180)) { snprintf(o, n, "%d ", g); gg = strlen(o); memcpy(o + gg, m_nm[m-1], 3); o[gg+3] = 0; } else snprintf(o, n, "%d/%d/%d%d", g, m, y / 10 % 10, y % 10);
}
static void ms_when(char *o, int n, const char *sep) { int y, m, g; char h[8]; d_civil(ms.at / 86400, &y, &m, &g); hhmm(h, ms.at % 86400); snprintf(o, n, "%d %s %d%s%s", g, m_nm[m-1], y, sep, h); }
// Il prossimo destinatario di un elenco con le virgole: com'e' scritto, e solo l'indirizzo. 0 = finito
static int cp_next(const char **s, char *full, char *addr, int n)
{
    const char *p = *s, *a, *b; int q = 0, k;
    while (*p == ' ' || *p == ',' || *p == ';') p++;
    if (!*p) return 0;
    for (a = p; *p && (q || (*p != ',' && *p != ';')); p++) if (*p == '"') q = !q;
    for (b = p; b[-1] == ' '; b--) ;
    *s = p; k = imin(b - a, n - 1); memcpy(full, a, k); full[k] = 0;
    a = strchr(full, '<'); b = a ? strchr(a, '>') : 0;
    if (b) { k = b - a - 1; memmove(addr, a + 1, k); addr[k] = 0; } else strlcpy(addr, full, n);
    return 1;
}
static void ms_person(const char *who, char *name, char *addr, int n)   // "Nome <indirizzo>" in due
{
    const char *s = who; char *a; addr[0] = name[0] = 0;
    if (!cp_next(&s, name, addr, n)) return;
    if ((a = strchr(name, '<'))) { while (a > name && a[-1] == ' ') a--; *a = 0; } else name[0] = 0;
}

// ---------------------------------------------------------- lettura
static int ms_load(void)                        // il messaggio ms.uid diventa il testo del lettore; 0 = non c'e'
{
    char p[160], d[60], *s = bk_txt + BK_TXT / 2, *l, *e, *b = 0, *f[4]; int fd, n = 0, r;
    snprintf(p, sizeof p, PO_DIR "/m%d-%lu", ms.k, ms.uid);
    if ((fd = open(p, O_RDONLY | O_CLOEXEC)) < 0) return 0;
    if (read(fd, d, 3) != 3 || memcmp(d, "OK\n", 3)) { close(fd); return 0; }
    bk_take(S_MAIL);
    while (n < BK_TXT / 2 - 8 && (r = read(fd, s + n, BK_TXT / 2 - 8 - n)) > 0) n += r;
    close(fd); s[n] = 0;
    ms.from[0] = ms.reply[0] = ms.to[0] = ms.cc[0] = ms.subj[0] = ms.mid[0] = ms.refs[0] = 0; ms_na = ms_ao = 0;
    for (l = s; *l && !b; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        r = l[0]; if (l[1]) l += 2;
        switch (r) {
        case 'D': strlcpy(ms.from, l, sizeof ms.from); break;
        case 'R': strlcpy(ms.reply, l, sizeof ms.reply); break;
        case 'A': strlcpy(ms.to, l, sizeof ms.to); break;
        case 'C': strlcpy(ms.cc, l, sizeof ms.cc); break;
        case 'O': strlcpy(ms.subj, l, sizeof ms.subj); break;
        case 'M': strlcpy(ms.mid, l, sizeof ms.mid); break;
        case 'F': strlcpy(ms.refs, l, sizeof ms.refs); break;
        case 'Q': ms.at = num(l); break;
        case 'L': if (ms_na < 12) { nw_fields(l, f, 4); ms.a[ms_na].id = atoi(f[0]); ms.a[ms_na].size = num(f[2]); strlcpy(ms.a[ms_na++].name, f[3][0] ? f[3] : "allegato", sizeof ms.a[0].name); } break;
        case 'T': b = e; break;
        }
    }
    n = snprintf(bk_txt, 600, "# %s\nDa: %s\n", ms.subj[0] ? ms.subj : "(senza oggetto)", ms.from[0] ? ms.from : "?");
    if (ms.to[0]) { char t[330]; strlcpy(t, ms.to, 300); if (strlen(ms.to) > 298) strcpy(t + 296 - ((t[296] & 0xC0) == 0x80), "…"); n += snprintf(bk_txt + n, 400, "A: %s\n", t); }
    if (ms.cc[0]) { char t[330]; strlcpy(t, ms.cc, 300); if (strlen(ms.cc) > 298) strcpy(t + 296 - ((t[296] & 0xC0) == 0x80), "…"); n += snprintf(bk_txt + n, 400, "Cc: %s\n", t); }
    if (ms.at) { ms_when(d, sizeof d, ", ore "); n += snprintf(bk_txt + n, 100, "%s\n", d); }
    bk_txt[n++] = '\n'; ms.body = n;
    while (b && *b == '\n') b++;
    if (!b || !*b) n += snprintf(bk_txt + n, 80, ms_na ? "(solo allegati)\n" : "(messaggio vuoto)\n");
    else for (r = 1; *b; b++) { if (r && *b == '#') bk_txt[n++] = ' '; r = *b == '\n'; bk_txt[n++] = *b; }          // un # in testa alla riga qui e' un titolo
    bk_len = n; memset(bk_txt + n, 0, 8); return 1;
}
static void ms_show(int pos)
{
    if (!ms_load()) { ms.uid = 0; go(S_MAIL); say("Il messaggio non c'è più"); return; }
    if (at_uid != ms.uid) { at_uid = ms.uid; memset(at_f, 0, sizeof at_f); }
    bk_show(S_MAIL, "Posta", ""); bk_pos = pos; bk_one = 1; bk_low = ms_na ? 56 : 0; inval_all();
}
static void ms_back(void) { if (ms.uid) ms_show(ms.pos); else go(S_MAIL); }
static void ms_open(int i)
{
    char p[160];
    if (i < 0 || i >= po_n) return;
    snprintf(p, sizeof p, PO_DIR "/m%d-%lu", po_k, PO[i].uid);
    if (exists(p)) { ms_want = 0; ms.uid = PO[i].uid; ms.k = po_k; po_mark(i, 1); ms_show(0); return; }      // preparato in anticipo, o gia' letto
    ms_want = PO[i].uid; po_cmdu('R', ms_want); if (!po_pid) ms_want = 0;
    if (scr == S_READ) say("Apro il messaggio..."); else inval(12, PO_Y, W - 24, NAVY - PO_Y);
}
static int ms_here(void) { if (ms.k < 0) { say("Il messaggio non c'è più"); return 0; } if (ms.k != po_k) po_folder(ms.k); return 1; }     // il servizio e' sulla cartella del messaggio
static void ms_cmd(char c) { if (ms_here()) po_cmdu(c, ms.uid); }
static int ms_link(int a)                       // la parola che comincia in a: 1 un indirizzo di Internet, 2 di posta
{
    const char *s = bk_txt + a, *p; int at = 0;
    while (*s && strchr("(<[\"'", *s)) s++;
    if (!strncmp(s, "http://", 7) || !strncmp(s, "https://", 8) || (!strncmp(s, "www.", 4) && (unsigned char)s[4] > ' ')) return 1;
    for (p = s; (unsigned char)*p > ' '; p++) if (*p == '@' && p > s) at = 1; else if (at && *p == '.' && (unsigned char)p[1] > ' ' && p[1] != '>') return 2;
    return 0;
}
static int ms_tap(int x, int y)                 // un indirizzo sotto il dito: 1 = aperto
{
    int a, b, k; static char u[1200];
    if (y < BK_TOP || y >= BK_BOT) return 0;
    bk_hx = x; bk_hyy = y; bk_hp = -1; bk_lay(bk_pg[bk_page], 1, 0); bk_hx = -1;
    if (bk_hp < 0) return 0;
    for (a = bk_hp; a > 0 && (unsigned char)bk_txt[a-1] > ' '; a--) ;
    for (b = bk_hp; (unsigned char)bk_txt[b] > ' '; b++) ;
    if (!(k = ms_link(a)) || b - a > 1100) return 0;
    while (strchr("(<[\"'", bk_txt[a])) a++;
    while (b > a && strchr(".,;:!?)>]\"'", bk_txt[b-1])) b--;
    strcpy(u, k == 1 && bk_txt[a] == 'w' ? "http://" : ""); x = strlen(u); memcpy(u + x, bk_txt + a, b - a); u[x + b - a] = 0;
    if (k == 1) { w_visit(u); return 1; }
    if (!strncmp(u, "mailto:", 7)) memmove(u, u + 7, strlen(u) - 6);
    cp_new(0, u); return 1;
}

// ---------------------------------------------------------- allegati
static void at_get(int i, int what)             // 1 aprire, 2 salvare, 3 allegare a cio' che si inoltra
{
    char p[256], c[48];
    if (i < 0 || i >= ms_na) return;
    if (at_i >= 0) { say("Un momento: sto scaricando un altro allegato"); return; }
    snprintf(p, sizeof p, PO_AT "/%s", at_f[i]);
    if (at_f[i][0] && exists(p)) { if (what == 1) any_open(p); else if (what == 2) at_save(p); else if (cp_na < CP_ATT) { strlcpy(cp_att[cp_na++], p, sizeof cp_att[0]); cp_dirty = 1; at_next(); inval_all(); } return; }
    if (!ms_here()) return;
    snprintf(c, sizeof c, "A %lu %d\n", ms.uid, ms.a[i].id); po_cmd(c); if (!po_pid) return;
    at_i = i; at_do = what; at_u = ms.uid; po_prog = 0; inval(0, 0, W, TOPH);
}
static void at_next(void) { if (at_fu != ms.uid) at_fw = 0; while (at_fw && at_i < 0) { int i = 0; while (!(at_fw >> i & 1)) i++; at_fw &= ~(1 << i); at_get(i, 3); } }       // inoltrando, uno dopo l'altro
static void at_got(const char *n)
{
    char a[300], b[300]; int i = at_i, k;
    at_i = -1; po_prog = 0; inval(0, 0, W, TOPH); if (i < 0) return;
    snprintf(a, sizeof a, PO_DIR "/%s", n); if (at_u != ms.uid) { unlink(a); return; }
    n += !strncmp(n, "all-", 4) ? 4 : 0; mkdir(PO_AT, 0700);
    for (k = 0; k < 12 && !at_f[k][0]; k++) ;
    if (k == 12) dir_clean(PO_AT);              // il primo di questo messaggio: via quelli di prima
    strlcpy(at_f[i], n, sizeof at_f[0]); snprintf(b, sizeof b, PO_AT "/%s", n);
    if (exists(b)) { snprintf(at_f[i], sizeof at_f[0], "%d-%s", i + 1, n); snprintf(b, sizeof b, PO_AT "/%s", at_f[i]); }         // due con lo stesso nome
    if (gb_prendi(a, b)) { at_f[i][0] = 0; say("Memoria insufficiente"); return; }
    if (at_do == 3) at_get(i, 3); else if (scr == S_READ && MS_ON && !dlg_on) at_get(i, at_do); else if (at_do == 2) at_save(b);
}

// ---------------------------------------------------------- scrittura: la bozza
static int cp_top(void) { return TOPH + 8 + (cp_cco ? 3 : 2) * 50 + (cp_na ? 50 : 0); }     // dove comincia il testo
static int cp_via;                              // cp_head: per il servizio, che degli allegati ha una copia nella sua cartella, e a parte il nome
static int cp_head(char *o, int max)            // le righe che vuole il servizio: servono anche per ritrovare la bozza
{
    char *v[5] = {cp_to, cp_cc, cp_subj, cp_mid, cp_refs}, *p; int i, n;
    for (i = 0; i < 5; i++) for (p = v[i]; *p; p++) if ((unsigned char)*p < 32) *p = ' ';       // un a capo nascosto in un contatto o in una mail sarebbe un'altra riga, anche un allegato
    n = snprintf(o, max, "A %s\nC %s\nO %s\n", cp_to, cp_cc, cp_subj);
    if (cp_mid[0]) n += snprintf(o + n, max - n, "M %s\nF %s\n", cp_mid, cp_refs);
    if (cp_ruid) n += snprintf(o + n, max - n, "U %d %lu\n", cp_rk, cp_ruid);
    for (i = 0; i < cp_na; i++) if (cp_via) n += snprintf(o + n, max - n, "L " PO_DIR "/via%d\t%s\n", i, base(cp_att[i])); else n += snprintf(o + n, max - n, "L %s\n", cp_att[i]);
    return n;
}
static void cp_save(void) { int n = cp_head(io, sizeof io); n += snprintf(io + n, 16, "K %d\n", cp_cur); cp_dirty = 0; if (put_file(CP_DAT, io, n)) say("Salvataggio non riuscito"); cp_has = 1; }
static void cp_zero(void) { cp_to[0] = cp_cc[0] = cp_subj[0] = cp_mid[0] = cp_refs[0] = 0; cp_na = cp_cco = cp_dirty = cp_nosub = cp_cur = 0; cp_ruid = 0; }
static void cp_read(void)
{
    char *l, *e; int gone = 0; cp_zero(); io[0] = 0; rdfile(CP_DAT, io, sizeof io);
    for (l = io; *l; l = e) {
        if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        if (!l[1]) continue;
        switch (l[0]) {
        case 'A': strlcpy(cp_to, l + 2, sizeof cp_to); break;
        case 'C': strlcpy(cp_cc, l + 2, sizeof cp_cc); break;
        case 'O': strlcpy(cp_subj, l + 2, sizeof cp_subj); break;
        case 'M': strlcpy(cp_mid, l + 2, sizeof cp_mid); break;
        case 'F': strlcpy(cp_refs, l + 2, sizeof cp_refs); break;
        case 'K': cp_cur = atoi(l + 2); break;
        case 'U': cp_rk = atoi(l + 2); cp_ruid = num(skip(l + 2, 1)); break;
        case 'L': if (!exists(l + 2)) gone++; else if (cp_na < CP_ATT) strlcpy(cp_att[cp_na++], l + 2, sizeof cp_att[0]); break;
        }
    }
    cp_cco = cp_cc[0] != 0; if (gone) { cp_dirty = 1; cp_t = t_ms; }
}
static void cp_sync(void) { if (cp_dirty) cp_save(); }          // prima di sospendere, spegnere o riavviare
static void cp_drop(void) { cp_zero(); cp_has = 0; unlink(CP_TXT); unlink(CP_DAT); }
static void cp_leave(void)                      // da go(): la bozza resta, e in Note torna la nota di prima
{
    n_save(); if (!cp_to[0] && !cp_cc[0] && !cp_subj[0] && !cp_na && !nl) cp_drop(); else if (cp_has > 0 && (cp_dirty || cp_cur != nc)) { cp_cur = nc; cp_save(); }
    n_dirty = 0; if (!cp_note[0] || n_load(cp_note) < 0) { n_path[0] = 0; n_new(); } else { nc = imin(cp_nc, nl); n_kbd = cp_nk; }
}
static void cp_open(void)                       // la schermata, con la bozza che c'e'
{
    if (cp_busy) { go(S_MAIL); say("Un momento: sto spedendo il messaggio"); return; }
    if (scr != S_COMP) { cp_ms = scr == S_READ && MS_ON; n_save(); strlcpy(cp_note, n_path, sizeof cp_note); cp_nc = nc; cp_nk = n_kbd; }
    if (cp_dirty) cp_save(); else cp_read();
    if (!exists(CP_TXT)) put_file(CP_TXT, "", 0);
    if (n_load(CP_TXT) < 0) { n_new(); strlcpy(n_path, CP_TXT, sizeof n_path); }        // mai il testo della nota di prima
    n_ro = n_kbd = 0; nc = imax(0, imin(cp_cur, nl)); go(S_COMP); n_emb = cp_top(); n_hint = "Scrivi qui il messaggio..."; n_wrap(); fm_lw = 90; fm_add(cp_to, sizeof cp_to, "A", "nome o indirizzo", FM_WHO); fm_add(cp_cc, sizeof cp_cc, "Cc", "", FM_WHO); fm_add(cp_subj, sizeof cp_subj, "Oggetto", "", FM_TEXT);
    layout(); if (!cp_to[0]) fm_focus(0, -1); else if (!cp_subj[0]) fm_focus(2, -1); else { n_kbd = 1; shift = !nc; }
    layout(); n_show(0); inval_all();
}
static int cp_quote(int fw)                     // il messaggio aperto, citato, in io
{
    const char *s = bk_txt + ms.body, *e = bk_txt + bk_len; char d[60], name[260], addr[260]; int n, col = 0;
    if (fw) { ms_when(d, sizeof d, ", ore "); n = snprintf(io, 6000, "\n\n---------- Messaggio inoltrato ----------\nDa: %s\nData: %s\nOggetto: %s\nA: %s\n\n", ms.from, d, ms.subj, ms.to); }
    else { ms_person(ms.from, name, addr, 260); ms_when(d, sizeof d, " alle "); n = snprintf(io, 700, "\n\nIl %s %s ha scritto:\n", d, name[0] ? name : addr); }
    while (e > s && (unsigned char)e[-1] <= ' ') e--;
    for (; s < e && n < 60000; s++) {
        if ((unsigned char)*s >= 0xF0) { while ((s[1] & 0xC0) == 0x80) s++; continue; }         // faccine: qui non ci sono
        if (!col) { if (*s == ' ' && s[1] == '#') s++; if (!fw) { io[n++] = '>'; if (*s != '>' && *s != '\n') io[n++] = ' '; } }
        col = *s != '\n'; io[n++] = *s;
    }
    if (s < e) n += snprintf(io + n, 20, "\n[...]");
    io[n++] = '\n'; return n;
}
static void cp_pre(const char *pre, const char *const *w)       // "Re: " davanti all'oggetto, una volta sola
{
    char l[8]; int i; const char *s = ms.subj;
    for (i = 0; i < 7 && s[i]; i++) l[i] = s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i];
    l[i] = 0; for (i = 0; i < 3; i++) if (!strncmp(l, w[i], strlen(w[i]))) pre = "";
    snprintf(cp_subj, sizeof cp_subj, "%s%s", pre, s);
}
static void cp_add(char *o, int max, const char *list)          // aggiunge i destinatari di list, senza il proprio indirizzo e senza doppioni
{
    char full[300], addr[300], f2[300], a2[300]; const char *s = list, *t; int n, same;
    while (cp_next(&s, full, addr, 300)) {
        if (eqi(addr, ac_v[1])) continue;
        for (same = 0, t = cp_to; !same && cp_next(&t, f2, a2, 300);) same = eqi(addr, a2);
        for (t = o; !same && cp_next(&t, f2, a2, 300);) same = eqi(addr, a2);
        n = strlen(o); if (!same && n + (int)strlen(full) + 4 < max) snprintf(o + n, max - n, "%s%s", n ? ", " : "", full);
    }
}
static void ac_load(void);
static void cp_start(int kind, const char *to)  // 0 nuovo, 1 risposta, 2 a tutti, 3 inoltro, 4 con un file allegato
{
    static const char *const re[3] = {"re:", "r:", "rif:"}, *const fw[3] = {"fwd:", "fw:", "i:"}; char name[260], addr[260]; int n = 0;
    ac_load(); cp_zero();
    if (kind == 0) strlcpy(cp_to, to, sizeof cp_to);
    if (kind == 1 || kind == 2) {
        ms_person(ms.from, name, addr, 260); cp_pre("Re: ", re);
        if (eqi(addr, ac_v[1])) cp_add(cp_to, sizeof cp_to, ms.to); else strlcpy(cp_to, ms.reply[0] ? ms.reply : ms.from, sizeof cp_to);
        if (kind == 2) { cp_add(cp_cc, sizeof cp_cc, ms.to); cp_add(cp_cc, sizeof cp_cc, ms.cc); }
        strlcpy(cp_mid, ms.mid, sizeof cp_mid); strlcpy(cp_refs, ms.refs, sizeof cp_refs); cp_rk = ms.k; cp_ruid = ms.uid; n = cp_quote(0);
    }
    if (kind == 3) { cp_pre("Fwd: ", fw); n = cp_quote(1); }
    if (kind == 4) { strlcpy(cp_att[cp_na++], to, sizeof cp_att[0]); }
    put_file(CP_TXT, io, n); cp_cco = cp_cc[0] != 0; cp_save(); cp_open(); cp_kind = kind;
    if (kind == 3 && ms_na) { at_fu = ms.uid; at_fw = (1 << imin(ms_na, CP_ATT)) - 1; say("Preparo anche gli allegati..."); at_next(); }
}
int cp_new(int kind, const char *to)            // se c'e' gia' una bozza prima si chiede
{
    if (po_acc <= 0 && !(po_acc = exists(PO_CONF))) { ac_open(); say("Per scrivere serve prima l'account"); return 1; }
    if (cp_busy) { say("Un momento: sto spedendo il messaggio di prima"); return 1; }
    if (cp_has < 0) cp_has = exists(CP_DAT);
    if (!cp_has) { cp_start(kind, to); return 1; }
    cp_kind = kind; strlcpy(cp_pt, to, sizeof cp_pt); if (scr != S_COMP) cp_read();
    ask(B_CPNEW, "Buttare la bozza?", "C'è già un messaggio cominciato e non spedito.", "Butta", 1);
    { char t[96]; snprintf(t, sizeof t, "%s%s%s", cp_subj, cp_subj[0] && cp_to[0] ? ", a " : "", cp_to); strlcpy(dlg.l2, clip(&f_txt, t, 500), sizeof dlg.l2); }
    return 1;
}
int po_ready(void) { return po_acc > 0; }
static void cp_exit(void)                       // si torna da dove si era partiti
{
    if (rt_here()) go_ret(); else if (cp_ms && ms.uid) ms_back(); else { go(S_MAIL); if (!po_n) po_open(); }
}
static int cp_check(int i)                      // gli indirizzi del campo i vanno bene? Un nome che sta nei contatti diventa il suo indirizzo
{
    static char o[2000]; char full[300], addr[300], who[60], m[96]; const char *s = fm[i].s, *a; int n = 0;
    o[0] = 0;
    while (cp_next(&s, full, addr, 300)) {
        a = strchr(addr, '@');
        if (!a || a == addr || !strchr(a, '.') || strchr(addr, ' ')) {
            if (!co_mail(full, 0, 1, who, sizeof who, addr, sizeof addr)) { snprintf(m, sizeof m, "«%s» non è un indirizzo", full); say(clip(&f_txt, m, 640)); fm_focus(i, -1); return 0; }
            snprintf(full, sizeof full, "%s <%s>", who, addr);
        }
        if (n + (int)strlen(full) + 4 < (int)sizeof o) n += snprintf(o + n, sizeof o - n, "%s%s", n ? ", " : "", full);
    }
    if (strcmp(o, fm[i].s)) { fm_set(i, o); cp_dirty = 1; }
    return 1;
}
static void cp_send(void)
{
    int n, i, fd; char v[64];
    if (gt_ko) { say("Prima collega l'account Google: il messaggio resta qui"); return; }
    if (!cp_check(0) || !cp_check(1)) return;
    if (!cp_to[0] && !cp_cc[0]) { say("Scrivi a chi mandarlo"); fm_focus(0, -1); return; }
    if (at_fw || (at_i >= 0 && at_do == 3)) { say("Un momento: gli allegati stanno ancora arrivando"); return; }
    if (!cp_subj[0] && !cp_nosub) { ask(B_CPSEND, "Senza oggetto?", "Il messaggio non ha l'oggetto.", "Spedisci", 0); return; }
    n_save(); cp_save(); gb_cart(PO_DIR, GB_POSTA, 1);
    for (i = 0; i < CP_ATT; i++) { snprintf(v, sizeof v, PO_DIR "/via%d", i); unlink(v); if (i < cp_na && gb_copia(cp_att[i], v, GB_POSTA)) { say(exists(cp_att[i]) ? "Memoria insufficiente" : "Un allegato non c'è più"); return; } }
    cp_via = 1; n = cp_head(io, sizeof io); cp_via = 0; n += snprintf(io + n, 4, "T\n"); for (i = 0; i < nl && n < (int)sizeof io - 8; i++) n += u8put(io + n, nt[i]);
    if ((fd = gb_apri(PO_DIR "/invia", GB_POSTA)) >= 0) { i = write(fd, io, n) == n; close(fd); }
    if (fd < 0 || !i) { say("Memoria insufficiente"); return; }
    po_cmd("I\n"); if (!po_pid) return;
    cp_busy = 1; po_prog = 0; cp_exit(); say("Spedisco...");
}
static void cp_attach(const char *p)            // il file scelto in File
{
    struct stat st; unsigned long tot = 0; int i;
    for (i = 0; i <= cp_na && i <= CP_ATT; i++) if (!stat(i < cp_na ? cp_att[i] : p, &st)) tot += st.st_size;
    if (cp_na == CP_ATT || tot > 11u << 20) { say(cp_na == CP_ATT ? "Gli allegati possono essere al massimo 10" : "Troppo grande: in tutto al massimo 11 MB"); return; }
    if (!cp_uses(p)) { strlcpy(cp_att[cp_na++], p, sizeof cp_att[0]); cp_dirty = 1; cp_t = t_ms; }
    cp_open();
}
static void cp_unatt(int i)                     // toccato un allegato della bozza: si toglie
{
    if (i < 0 || i >= cp_na) return;
    memmove(cp_att[i], cp_att[i+1], (cp_na - i - 1) * sizeof cp_att[0]); cp_na--; cp_dirty = 1; cp_t = t_ms; n_size(); inval_all(); say("Allegato tolto");
}
// Destinatari suggeriti: i contatti, poi chi ha scritto
static char cp_ad[3][128], cp_nm[3][64];
static int cp_who(const char *t, char out[3][64])
{
    int i, j, n = 0;
    if (!*t) return 0;
    while (n < 3 && co_mail(t, n, 0, out[n], 60, cp_ad[n], sizeof cp_ad[0])) n++;
    for (i = 0; i < po_n && n < 3; i++) {
        if (!co_all(PO[i].from, PO[i].addr, t) || !PO[i].addr[0]) continue;
        for (j = 0; j < n && !eqi(cp_ad[j], PO[i].addr); j++) ;
        if (j == n) { strlcpy(out[n], PO[i].from, 60); strlcpy(cp_ad[n++], PO[i].addr, sizeof cp_ad[0]); }
    }
    memcpy(cp_nm, out, sizeof cp_nm); return n;
}
static int cp_chosen(int i, char *o, int n)     // il suggerimento toccato: "Nome <indirizzo>, "
{
    char *p; int l;
    strlcpy(o, cp_nm[i], 80); for (p = o; *p; p++) if (strchr(",;<>\"", *p)) *p = ' ';
    l = strlen(o); if (eqi(o, cp_ad[i])) snprintf(o, n, "%s, ", cp_ad[i]); else snprintf(o + l, n - l, " <%s>, ", cp_ad[i]);
    return 1;
}

// ---------------------------------------------------------- account
static const struct { const char *dom, *in, *out; char note; } ac_p[] = {
    {" gmail.com googlemail.com ", "imap.gmail.com", "smtp.gmail.com", 'g'}, {" libero.it inwind.it iol.it blu.it giallo.it ", "imapmail.libero.it", "smtp.libero.it", 'l'},
    {" virgilio.it ", "in.virgilio.it", "out.virgilio.it", 'l'}, {" tiscali.it ", "imap.tiscali.it", "smtp.tiscali.it", 0}, {" yahoo.it yahoo.com ymail.com ", "imap.mail.yahoo.com", "smtp.mail.yahoo.com", 'y'},
    {" icloud.com me.com mac.com ", "imap.mail.me.com", "smtp.mail.me.com:587", 'i'}, {" alice.it ", "in.alice.it:143", "out.alice.it:587", 0}, {" tim.it ", "imap.tim.it:143", "smtp.tim.it:587", 0},
    {" fastwebnet.it ", "imap.fastwebnet.it", "smtp.fastwebnet.it:587", 0}, {" email.it ", "in.email.it", "out.email.it", 0}, {" gmx.com gmx.net ", "imap.gmx.com", "mail.gmx.com", 0},
    {" aruba.it ", "imaps.aruba.it", "smtps.aruba.it", 0}, {" pec.it ", "imaps.pec.aruba.it", "smtps.pec.aruba.it", 0},
    {" outlook.com outlook.it hotmail.com hotmail.it live.com live.it msn.com ", "", "", 'o'}};
static int ac_dom(char *d, int n)               // la riga di ac_p per quell'indirizzo, o -1; il dominio in d
{
    const char *a = strchr(ac_v[1], '@'); char t[100]; unsigned i; int k;
    d[0] = 0; if (!a || !a[1]) return -1;
    strlcpy(d, a + 1, n); for (k = 0; d[k]; k++) if (d[k] >= 'A' && d[k] <= 'Z') d[k] += 32;
    snprintf(t, sizeof t, " %s ", d); for (i = 0; i < sizeof ac_p / sizeof ac_p[0]; i++) if (strstr(ac_p[i].dom, t)) return i;
    return -1;
}
static int ac_warn(void) { char d[80]; int i = ac_dom(d, sizeof d); return i >= 0 ? ac_p[i].note != 0 : strchr(d, '.') != 0; }       // c'e' qualcosa da fare prima
static const char *ac_note(void)
{
    char d[80]; int i = ac_dom(d, sizeof d), c = i >= 0 ? ac_p[i].note : strchr(d, '.') ? '?' : 0;
    switch (c) {
    case 'g': return gl_sa() ? "Gmail vuole una «password per le app», da myaccount.google.com/apppasswords. Oppure niente password: si collega l'account Google in AppStorEight, alla voce Account." :
        "Gmail vuole una «password per le app», non quella solita: si crea da myaccount.google.com/apppasswords, con la verifica in due passaggi attiva.";
    case 'y': return "Yahoo vuole una «password per le app», non quella solita: si crea nelle impostazioni di sicurezza dell'account.";
    case 'i': return "iCloud vuole una «password specifica per le app», non quella solita: si crea da account.apple.com, alla voce Accesso e sicurezza.";
    case 'l': return "Se hai attivato la Password Sicura serve una «password per le app»: si crea in Gestione Account, alla voce Sicurezza.";
    case 'o': return "Outlook, Hotmail e Live non accettano più nome e password dalle app: purtroppo questa casella qui non si può usare.";
    case '?': return "Questo gestore non lo conosco: controlla i nomi dei due server nelle sue istruzioni (IMAP in arrivo, SMTP in uscita).";
    }
    return "Il collegamento è sempre cifrato. La password resta scritta nella memoria di questo iPad.";
}
static void ac_edited(int i)
{
    char d[80], *a; int k;
    if (i == 4 || i == 5) { ac_auto = 0; return; }
    if (i != 1) return;
    k = ac_dom(d, sizeof d);
    if (ac_auto) {
        if (k >= 0) { strlcpy(ac_v[4], ac_p[k].in, 160); strlcpy(ac_v[5], ac_p[k].out, 160); }
        else if (strchr(d, '.')) { snprintf(ac_v[4], 160, "imap.%s", d); snprintf(ac_v[5], 160, "smtp.%s", d); } else ac_v[4][0] = ac_v[5][0] = 0;
        ac_v[3][0] = 0; if (k >= 0 && ac_p[k].note == 'i') { strlcpy(ac_v[3], ac_v[1], 160); if ((a = strchr(ac_v[3], '@'))) *a = 0; }      // iCloud: solo la parte prima della chiocciola
    }
    inval(0, TOPH, W, KBY - TOPH);
}
static const char *const ac_k[6] = {"nome", "indirizzo", "password", "utente", "imap", "smtp"};
static void ac_load(void)
{
    static char b[1400]; char *l, *e, *v; int i;
    b[0] = 0; for (i = 0; i < 6; i++) ac_v[i][0] = 0;
    rdfile(PO_CONF, b, sizeof b); ac_g = strstr(b, "\ngoogle=1\n") != 0;
    for (l = b; *l; l = e) { if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l); if ((v = strchr(l, '='))) { *v++ = 0; for (i = 0; i < 6; i++) if (!strcmp(l, ac_k[i])) strlcpy(ac_v[i], v, 160); } }
}
static void ac_campi(void)                      // con l'account Google resta da scrivere solo il nome
{
    static const char *const l[6][2] = {{"Nome", "come lo vede chi riceve"}, {"Indirizzo", "nome@esempio.it"}, {"Password", ""}, {"Utente", "come l'indirizzo"}, {"Posta in arrivo", "server IMAP"}, {"Posta in uscita", "server SMTP"}}; int i;
    fm_clear(); fm_lw = 170; for (i = 0; i < (ac_g ? 1 : 6); i++) fm_add(ac_v[i], 160, l[i][0], l[i][1], i == 2 ? FM_PW : i ? FM_ASC : FM_NAME);
    inval_all();
}
static void ac_open(void) { go(S_MACC); ac_load(); ac_auto = !ac_v[4][0]; ac_campi(); }
static int ac_manca(void)                       // 1 = manca qualcosa: si dice che cosa
{
    char d[80]; int k = ac_dom(d, sizeof d);
    if (!strchr(d, '.')) { say("Scrivi l'indirizzo di posta"); fm_focus(1, -1); return 1; }
    if (k >= 0 && ac_p[k].note == 'o' && !ac_v[4][0]) { say("Questa casella qui non si può usare"); return 1; }
    if (!ac_v[2][0]) { say("Scrivi la password"); fm_focus(2, -1); return 1; }
    if (!ac_v[4][0] || !ac_v[5][0]) { say("Mancano i nomi dei server"); fm_focus(ac_v[4][0] ? 5 : 4, -1); return 1; }
    return 0;
}
static void ac_try(void)
{
    char b[1200], *p; int i, n = 0, fd;
    for (i = 0; i < 6; i++) for (p = ac_v[i] + strlen(ac_v[i]); p > ac_v[i] && p[-1] == ' ';) *--p = 0;
    if (ac_busy) return;
    if (cp_busy) { say("Un momento: sto spedendo un messaggio"); return; }
    if (!ac_g && ac_manca()) return;
    for (i = 0; i < 6; i++) n += snprintf(b + n, sizeof b - n, "%s=%s\n", ac_k[i], ac_v[i]);
    if (ac_g) n += snprintf(b + n, sizeof b - n, "google=1\n");
    po_stop(); unlink(PO_PROVA); fd = open(PO_PROVA, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600); if (fd >= 0) { write(fd, b, n); close(fd); }
    if (!po_start(PO_PROVA)) return;
    write(po_in, "T\n", 2); ac_busy = 1; fm_on = -1; shift = 0; inval_all();
}
static void ac_google(void)                     // la casella dell'account collegato in AppStorEight: si prova subito
{
    if (ac_busy) return;
    if (ac_g || !gl_c_e("posta")) { gl_apri(); return; }
    if (!strchr(gl_chi, '@')) { say("Non so l'indirizzo: collega di nuovo l'account"); return; }
    strlcpy(ac_v[1], gl_chi, 160); ac_v[2][0] = ac_v[3][0] = 0; strcpy(ac_v[4], "imap.gmail.com"); strcpy(ac_v[5], "smtp.gmail.com"); ac_g = 1; ac_campi(); ac_try();
}
static void ac_forget(void)                     // l'elenco e i messaggi di un altro account
{ dir_clean(PO_DIR); dir_clean(PO_AT); po_n = po_tot = po_fn = po_unread = po_k = po_srch = po_sf = po_sel = 0; po_lastu = 0; po_want = 50; ms.uid = 0; sc_mail.pos = 0; }
static void ac_ok(void)
{
    char a[160]; int same;
    ac_busy = 0; ac_load(); strcpy(a, ac_v[1]); my_syscall2(__NR_rename, PO_PROVA, PO_CONF); ac_load(); same = a[0] && !strcmp(a, ac_v[1]); po_acc = 1; gt_casella();
    if (!same) ac_forget();
    if (scr == S_MACC) { go(S_MAIL); po_refresh(); }
    say("Account collegato");
}

static void gt_guarda(void)
{
    int k = gt_ko; if (!gt_ind[0] || cp_busy || ac_busy || !gl_nuovo("chi", &gt_v)) return;
    gt_ko = !gl_c_e("posta") ? 1 : eqi(gt_ind, gl_chi) ? 0 : 2; if (k == gt_ko) return;
    if (gt_ko && !k) { po_stop(); ac_forget(); if (scr == S_READ && MS_ON) go(S_MAIL); }
    if (!gt_ko) { po_chk = t_ms - PO_CHECK; if (scr == S_MAIL) po_refresh(); }
    if (scr == S_MAIL) inval_all(); else if (scr == S_HOME) inval_btn(B_POSTA);
}

// ---------------------------------------------------------- schermate
static int po_rows(void) { return po_pick ? po_fn : po_n + (po_n && !po_srch && po_tot > po_n && po_n < PO_MAX); }
#define PO_RH (po_pick ? 56 : PO_ROW)
#define GT_Y (TOPH + (NAVY - TOPH) / 2 - 160)
static void po_layout(void)
{
    static char lab[40]; int i, x, w, h = (fm_on >= 0 ? KBY : NAVY) - 8 - PO_Y, n = po_rows(), ns = po_nsel(), un = 0;
    if (gt_ko) { nav(B_POACC, 864, 152, ST_TXT, SY_account_circle " Account"); add(gt_ko == 1 ? B_ACG : B_POACC, W / 2 - 110, GT_Y + 230, 220, 48, ST_ACC, gt_ko == 1 ? "Collega" : "Vai all'account"); sc_mail.max = sc_mail.pos = 0; return; }
    if (po_sf) { if (!fm_k) fm_add(po_q, sizeof po_q, SY_search, "Cerca nei messaggi di questa cartella", FM_TEXT); fm_place(0, 12, TOPH + 8, W - 24); }
    else {
        for (i = 0, x = 12; i < imax(1, po_fn); i++) {
            const char *l = po_fname(i); w = width(&f_lab, l) + 32;
            if (x + w > W - 12 - (i + 1 < po_fn ? 110 : 0)) break;
            add(B_ROW + 1000 + i, x, TOPH + 6, w, 48, i == po_k && !po_pick ? ST_CHON : ST_CHIP, l); x += w + 8;
        }
        if (i < po_fn) { const char *l = po_k >= i && !po_pick ? clip(&f_lab, po_fname(po_k), W - 60 - x) : "Altre " SY_expand_more; strlcpy(lab, l, sizeof lab); add(B_POMORE, x, TOPH + 6, imin(W - 12 - x, width(&f_lab, lab) + 32), 48, (po_k >= i && !po_pick) || po_pick ? ST_CHON : ST_CHIP, lab); }
    }
    if (po_sel) {
        static char l2[40]; for (i = 0; i < po_n; i++) un |= PO[i].sel && PO[i].fl & PF_NEW;
        snprintf(l2, sizeof l2, ns ? SY_delete " Elimina (%d)" : SY_delete " Elimina", ns); nav(B_PODEL, 292, 170, ns ? ST_RED : ST_DIS, l2);
        nav(B_POSEEN, 470, 200, ns ? ST_TXT : ST_DIS, un ? SY_drafts " Segna letti" : SY_mark_email_unread " Da leggere"); nav(B_POALL, 678, 110, ns < po_n ? ST_TXT : ST_DIS, "Tutti"); nav(B_POSEL, 906, 110, ST_NORM, SY_check " Fine");
    } else {
        nav(B_POREF, 292, 130, po_load ? ST_NORM : ST_TXT, SY_refresh " Aggiorna"); nav(B_POFIND, 430, 110, po_sf ? ST_NORM : ST_TXT, SY_search " Cerca"); nav(B_PONEW, 548, 150, cp_busy ? ST_DIS : ST_ACC, cp_has > 0 ? SY_edit " Bozza..." : SY_edit " Scrivi");
        nav(B_POSEL, 706, 150, po_n && !po_pick ? ST_TXT : ST_DIS, SY_checklist " Seleziona"); nav(B_POACC, 864, 152, ST_TXT, SY_account_circle " Account");
    }
    sc_mail.x = 12; sc_mail.y = PO_Y; sc_mail.w = W - 24; sc_mail.h = h; sc_mail.max = imax(0, n * PO_RH - h); sc_mail.pos = imax(0, imin(sc_mail.pos, sc_mail.max));
    for (i = sc_mail.pos / PO_RH; i < n && i * PO_RH - sc_mail.pos < h; i++) { int a = PO_Y + i * PO_RH - sc_mail.pos, b = imin(a + PO_RH, PO_Y + h); a = imax(a, PO_Y); if (b > a) add(B_ROW + i, 18, a, W - 40, b - a, ST_ROW, 0); }
}
static void po_draw(void)
{
    int i, y, h = (fm_on >= 0 ? KBY : NAVY) - 8 - PO_Y, n = po_rows(), sy0 = cy0, sy1 = cy1, sent = po_kind(po_k) == 'S' && !po_srch; char d[24];
    if (gt_ko) {
        static char s[460]; empty(GT_Y, SY_account_circle, gt_ko == 1 ? "Account Google non collegato" : "C'è un altro account Google", 0);
        snprintf(s, sizeof s, gt_ko == 1 ? "Questa casella (%s) si legge con l'account: collegalo di nuovo e la posta torna. Per usarne un'altra, togli questa da Account." : "Questa casella è di %s, ma adesso è collegato un altro account. Togli questa casella, e poi scegli quella nuova.", gt_ind);
        para(&f_txt, W / 2 - 240, GT_Y + 134, 480, s, C(ON_SURFACE_VAR)); return;
    }
    if (po_sf) fm_draw();
    if (!n) {
        empty(PO_Y + h / 2 - (fm_on >= 0 ? 80 : 110), po_load ? SY_sync : po_err[0] ? SY_error : po_srch ? SY_search_off : po_sf ? SY_search : SY_inbox, po_load ? po_srch ? "Cerco..." : "Carico la posta..." : po_err[0] ? "La posta non arriva" : po_srch ? "Nessun messaggio trovato" : po_sf ? "Che cosa cerchi?" : "Nessun messaggio",
            po_load ? 0 : po_err[0] ? po_err : po_sf && !po_srch ? "Una parola, un nome o un indirizzo, poi Invio." : 0);
        return;
    }
    card(12, PO_Y - 4, W - 24, h + 8);
    cy0 = imax(cy0, PO_Y); cy1 = imin(cy1, PO_Y + h);
    for (i = sc_mail.pos / PO_RH; i < n; i++) {
        int x = 88, r = W - 40, on, nw; unsigned c, e; const struct font *f;
        y = PO_Y + i * PO_RH - sc_mail.pos; if (y >= cy1) break;
        on = po_pick ? i == po_k : i < po_n && (PO[i].sel || (ms_want && PO[i].uid == ms_want));
        if (on) rrect(18, y + 2, W - 40, PO_RH - 4, 12, C(PRIMARY_BOX), 256); else veil(B_ROW + i, 18, y + 2, W - 40, PO_RH - 4, 12);
        if (i + 1 < n) line(po_pick ? 76 : 88, y + PO_RH - 1, W - (po_pick ? 116 : 128));
        c = on ? C(ON_PRIMARY_BOX) : C(ON_SURFACE); e = on ? c : C(ON_SURFACE_VAR);
        if (po_pick) { char k = po_fo[i].kind; sym(36, y + 16, k == 'I' ? SY_inbox : k == 'S' ? SY_send : k == 'D' ? SY_edit : k == 'T' ? SY_delete : k == 'J' ? SY_error : SY_folder_f, e); text(&f_txt, 76, y + (PO_RH - f_txt.h) / 2, clip(&f_txt, po_fo[i].name, W - 140), c); continue; }
        if (i == po_n) { textc(&f_lab, 18, y, W - 40, PO_RH, po_load ? "Carico..." : "Carica i messaggi più vecchi", C(ACCENT)); continue; }
        nw = PO[i].fl & PF_NEW; f = nw ? &f_lab : &f_txt;
        if (PO[i].sel) { disk(52, y + 42, 22, C(PRIMARY)); sym(40, y + 30, SY_check, C(ON_PRIMARY)); }
        else if (po_sel) edge(30, y + 20, 44, 44, 22, 2, C(OUTLINE)); else co_face(30, y + 20, 22, PO[i].from[0] ? PO[i].from : "?");
        po_date(d, sizeof d, PO[i].at); textr(nw ? &f_lab : &f_small, r, y + 10, d, nw && !on ? C(ACCENT) : e); r -= width(nw ? &f_lab : &f_small, d) + 12;
        if (PO[i].fl & PF_ATT) { r -= 20; sym_at(r, y + 11, 20, SY_attach_file, e); r -= 8; }
        if (PO[i].fl & PF_RE) { r -= 20; sym_at(r, y + 11, 20, SY_reply, on ? c : C(GOOD)); r -= 8; }
        if (sent) x = text(&f_txt, x, y + 8, "A: ", e);
        text(f, x, y + 8 + (f_txt.h - f->h) / 2, clip(f, PO[i].from[0] ? PO[i].from : "(sconosciuto)", r - x), c); x = 88;
        text(f, x, y + 32 + (f_txt.h - f->h) / 2, clip(f, PO[i].subj[0] ? PO[i].subj : "(senza oggetto)", W - (nw ? 64 : 44) - x), nw || on ? c : e); if (nw) disk(W - 46, y + 44, 5, on ? c : C(ACCENT));
        text(&f_small, x, y + 57, clip(&f_small, PO[i].prev, W - 44 - x), e);
    }
    cy0 = sy0; cy1 = sy1;
    bar(&sc_mail);
}
static void po_row(int i)
{
    if (i >= 1000) { if (i - 1000 != po_k || po_pick) po_folder(i - 1000); else po_refresh(); return; }
    if (po_pick) { if (i < po_fn) po_folder(i); return; }
    if (i == po_n) { if (!po_load) { po_want = imin(PO_MAX, po_want + 50); po_refresh(); } return; }
    if (i > po_n) return;
    if (po_sel) { PO[i].sel ^= 1; inval_all(); return; }
    ms_open(i);
}
static void po_hold(int i) { if (i < 0 || i >= po_n || po_pick || po_sel) return; po_sel = 1; PO[i].sel = 1; if (fm_on >= 0) fm_on = -1; inval_all(); }       // dito fermo su un messaggio
static const char *po_title(char *b, int n)
{
    char p[24]; int k; p[0] = 0;
    if (scr == S_MACC) return "Account di posta";
    if (scr == S_MAIL && gt_ko) return "Posta";
    if (scr == S_COMP) { snprintf(b, n, "%s%s", cp_kind == 3 ? "Inoltro" : cp_ruid ? "Risposta" : "Nuovo messaggio", cp_dirty || n_dirty ? "  •" : ""); return b; }
    if (po_prog > 0) snprintf(p, sizeof p, " %d%%", po_prog);
    if (at_i >= 0) snprintf(b, n, "Scarico l'allegato%s", p[0] ? p : "...");
    else if (cp_busy) snprintf(b, n, "Spedisco%s", p[0] ? p : "...");
    else if (scr == S_READ) { char a[260], nm[260]; if ((k = ms_ix()) >= 0) snprintf(b, n, "Messaggio %d di %d", k + 1, imax(po_n, po_srch ? 0 : po_tot)); else { ms_person(ms.from, nm, a, 260); strlcpy(b, nm[0] ? nm : a, imin(n, 40)); } }
    else if (po_sel) { k = po_nsel(); snprintf(b, n, k == 1 ? "1 scelto" : k ? "%d scelti" : "Tocca quelli da scegliere", k); }
    else if (po_load) snprintf(b, n, "%s: carico...", po_srch ? "Cerca" : clip(&f_txt, po_fname(po_k), 200));
    else if (po_err[0] && po_n) snprintf(b, n, "%s: non aggiornata", clip(&f_txt, po_fname(po_k), 200));
    else if (!po_k && po_unread && !po_srch) snprintf(b, n, "In arrivo (%d da leggere)", po_unread);
    else strlcpy(b, po_srch ? "Messaggi trovati" : clip(&f_txt, po_fname(po_k), 260), n);
    return b;
}
static void ms_layout(void)                     // i bottoni del messaggio aperto
{
    static char l[12][64]; int i = ms_ix(), x, w; char s[24];
    nav(B_BPREV, 292, 58, bk_page > 0 ? ST_TXT : ST_DIS, SY_chevron_left); nav(B_BNEXT, 356, 58, bk_page + 1 < bk_np ? ST_TXT : ST_DIS, SY_chevron_right);
    nav(B_MSUP, 424, 58, i > 0 ? ST_TXT : ST_DIS, SY_arrow_upward); nav(B_MSDN, 488, 58, i >= 0 && i + 1 < po_n ? ST_TXT : ST_DIS, SY_arrow_downward);
    nav(B_BFP, 556, 98, ST_TXT, SY_text_fields " Testo"); nav(B_MSRE, 660, 138, ST_ACC, SY_reply " Rispondi"); nav(B_MSDEL, 804, 114, ST_TXT, SY_delete " Elimina"); nav(B_MSMORE, 924, 92, ST_TXT, SY_more_horiz " Altro");
    for (i = ms_ao, x = 12, ms_an = 0; i < ms_na; i++, ms_an++) {
        hsize(s, sizeof s, ms.a[i].size); strcpy(l[i], SY_attach_file " "); strlcpy(l[i] + 4, clip(&f_lab, ms.a[i].name, 200), 46); w = strlen(l[i]); snprintf(l[i] + w, 64 - w, "  %s", s); w = width(&f_lab, l[i]) + 24;
        if (x + w > W - (ms_ao || i + 1 < ms_na ? 90 : 12) && ms_an) break;
        add(B_ROW + 3000 + i, x, NAVY - 52, w, 48, at_i == i ? ST_CHON : ST_CHIP, l[i]); x += w + 8;
    }
    if (ms_ao || i < ms_na) add(B_MSANX, W - 80, NAVY - 52, 68, 48, ST_CHIP, SY_chevron_right);
}
static void ms_what(void)                       // che cosa fare di un allegato
{ add(B_MSOPEN, 262, 404, 245, 54, ST_ACC, SY_open_in_new "  Apri"); add(B_MSSAVE, 517, 404, 245, 54, ST_NORM, SY_download "  Salva nei Documenti"); add(B_NO, 262, 466, 500, 54, ST_TXT, "Annulla"); }
static void ms_more(void)                       // "Altro"
{
    static const struct { short id; const char *l; } m[6] = {{B_MSALL, SY_reply_all "  Rispondi a tutti"}, {B_MSFW, SY_forward "  Inoltra"}, {B_MSUNR, SY_mark_email_unread "  Segna da leggere"}, {B_MSADD, SY_person_add "  Mittente in Contatti"}, {B_MSORIG, SY_language "  Vedi l'originale"}, {B_BKEEP, SY_bookmark "  Salva in Libri"}}; int i;
    for (i = 0; i < 6; i++) add(m[i].id, 262 + i % 2 * 255, 318 + i / 2 * 64, 245, 54, ST_NORM, m[i].l);
    add(B_NO, 262, 510, 500, 54, ST_TXT, "Annulla");
}
static void ms_atap(int i)                      // toccato l'allegato i
{
    static char s[60]; char z[24];
    if (i < 0 || i >= ms_na) return;
    ms_ai = i; hsize(z, sizeof z, ms.a[i].size); snprintf(s, sizeof s, "%s%s", z, at_f[i][0] ? ", già scaricato" : ""); ask_more("Allegato", s, ms_what, 0); strlcpy(dlg.l2, clip(&f_txt, ms.a[i].name, 500), sizeof dlg.l2);
}
static void cp_layout(void)
{
    static char l[CP_ATT][74]; int i, x, y = TOPH + 6, w; struct stat st; char s[24];
    fm_place(0, 12, y, W - 24); y += 50; fm_place(1, 12, y, cp_cco ? W - 24 : 0); if (cp_cco) y += 50; fm_place(2, 12, y, W - 24); y += 48;
    for (i = 0, x = 12; i < cp_na; i++) {
        s[0] = 0; if (!stat(cp_att[i], &st)) hsize(s, sizeof s, st.st_size);
        strlcpy(l[i], clip(&f_lab, base(cp_att[i]), imin(210, (W - 30) / cp_na - 116)), 48); w = strlen(l[i]); snprintf(l[i] + w, 74 - w, " %s " SY_close, s); w = width(&f_lab, l[i]) + 22;
        if (x + w > W - 12) break;
        add(B_ROW + i, x, y, w, 48, ST_CHIP, l[i]); x += w + 8;
    }
    nav(B_CPSEND, 292, 130, ST_ACC, SY_send " Spedisci"); nav(B_CPATT, 430, 110, ST_TXT, SY_attach_file " Allega"); nav(B_CPCC, 548, 80, cp_cco ? ST_NORM : ST_TXT, "Cc"); nav(B_CPDEL, 648, 128, ST_TXT, SY_delete " Butta");
    nav(B_NUNDO, 784, 114, nu_k ? ST_TXT : ST_DIS, SY_undo " Annulla"); nav(B_NKBD, 906, 110, kb_on() ? ST_NORM : ST_TXT, SY_keyboard " Tasti");
    n_emb = cp_top(); n_size();
}
// Senza un account, in cima si propone quello di Google; quando si scrive i campi salgono, che ci stiano tutti sopra la tastiera
static int ac_gcard(void) { return !ac_g && po_acc <= 0 && fm_on < 0 && gl_sa(); }
static int ac_y0(void) { return TOPH + (ac_gcard() ? 108 : 14); }
static void ac_layout(void)
{
    int i, h = PORT ? 58 : 52, c;
    if (ac_g) add(B_ACG, W - 24 - 172, TOPH + 14 + h + 20, 160, 48, ac_busy ? ST_OFF : ST_NORM, "AppStorEight");
    if (ac_gcard()) { c = gl_c_e("posta"); add(B_ACG, W - 24 - 172, TOPH + 24, 160, 48, ac_busy ? ST_OFF : ST_ACC, c ? "Usa questo" : "Collega"); }
    for (i = 0; i < fm_k; i++) fm_place(i, 12, ac_y0() + i * h, W - 24);
    nav(B_ACSAVE, 292, 190, ac_busy ? ST_NORM : ST_ACC, ac_busy ? SY_sync " Provo..." : SY_check " Prova e salva"); if (po_acc > 0) nav(B_ACDEL, 816, 200, ac_busy ? ST_DIS : ST_TXT, SY_delete " Togli l'account");
}
static void ac_draw(void)
{
    int y = ac_y0() + 6 * (PORT ? 58 : 52) + 14; const char *s;
    if (ac_g) {
        s = !gl_c_e("posta") ? "In AppStorEight questo account non è più collegato: collegalo di nuovo e la posta torna, oppure togli la casella da qui." : !eqi(gl_chi, ac_v[1]) ? "In AppStorEight adesso è collegato un altro account. Per leggere la sua posta togli questa casella, e poi scegli quello." : "Il permesso l'hai dato a Google in AppStorEight, e qui non c'è nessuna password. Per toglierlo, o per cambiare account, vai lì.";
        y = TOPH + 14 + (PORT ? 58 : 52); fm_draw(); card(12, y, W - 24, 100 + para_h(&f_txt, W - 64, s)); item(-1, 20, y + 12, W - 224, 64, SY_account_circle, TN_MAIN, "Account Google", ac_v[1], 0, 0); para(&f_txt, 32, y + 84, W - 64, s, C(ON_SURFACE_VAR)); return;
    }
    if (ac_gcard()) { card(12, TOPH + 8, W - 24, 80); item(-1, 20, TOPH + 16, W - 224, 64, SY_account_circle, TN_MAIN, "Con l'account Google", gl_c_e("posta") ? gl_chi : PORT ? "Gmail, senza una password a parte" : "Per leggere Gmail senza una password a parte: si collega in AppStorEight", 0, 0); }
    fm_draw(); if (fm_on >= 0 && KBY < y + 60) return;
    y = notice(12, y, W - 24, ac_warn() ? SY_warning : SY_info, ac_warn() ? TN_WARN : TN_PLAIN, ac_note());
    if (fm_on < 0) para(&f_txt, 28, y + 16, W - 56, "Funziona con tutte le caselle che si leggono in IMAP. I server si riempiono da soli scrivendo l'indirizzo: di solito non vanno toccati.", C(ON_SURFACE_VAR));
}
static void ml_draw(void)
{
    if (scr == S_MAIL) po_draw(); else if (scr == S_COMP) { fm_draw(); n_draw(); } else if (scr == S_MACC) ac_draw();
    else { fill(0, NAVY - 56, W, 56, C(SURFACE)); fill(0, NAVY - 56, W, 1, C(OUTLINE_VAR)); }       // S_READ: la fascia degli allegati
}
static void ml_layout(void) { if (scr == S_MAIL) po_layout(); else if (scr == S_COMP) cp_layout(); else if (scr == S_MACC) ac_layout(); else ms_layout(); }

// ---------------------------------------------------------- campi, azioni, Indietro
static void ml_field(int i)                     // il campo i e' cambiato; -1 = Invio nell'ultimo
{
    if (scr == S_COMP) { if (i < 0) n_body(); else { cp_dirty = 1; cp_t = t_ms; } }
    else if (scr == S_MACC) { if (i < 0) action(B_ACSAVE); else ac_edited(i); }
    else if (i < 0) po_search();
}
static int ml_action(int id)
{
    char n[260], a[260]; int i;
    if (id == B_ACG) { if (scr == S_MAIL) gl_apri(); else ac_google(); return 1; }
    if (id >= B_ROW) { i = id - B_ROW; if (scr == S_MAIL) po_row(i); else if (scr == S_COMP) cp_unatt(i); else if (scr == S_READ && MS_ON && i >= 3000) ms_atap(i - 3000); else return 0; return 1; }
    switch (id) {
    case B_POSTA: po_open(); break;
    case B_POREF: po_refresh(); break;
    case B_POFIND: if (po_sf) { po_folder(po_k); break; } po_sf = 1; po_pick = 0; po_q[0] = 0; fm_clear(); layout(); fm_focus(0, -1); break;
    case B_POMORE: po_pick = !po_pick; po_sel = 0; sc_mail.pos = 0; inval_all(); break;
    case B_PONEW: if (cp_has < 0) cp_has = exists(CP_DAT); if (cp_has) { cp_kind = 0; cp_open(); say("È la bozza lasciata a metà"); } else cp_new(0, ""); break;
    case B_POSEL: po_sel = !po_sel; for (i = 0; i < po_n; i++) PO[i].sel = 0; inval_all(); break;
    case B_POALL: for (i = 0; i < po_n; i++) PO[i].sel = 1; inval_all(); break;
    case B_POSEEN: { int un = 0; for (i = 0; i < po_n; i++) un |= PO[i].sel && PO[i].fl & PF_NEW; for (i = 0; i < po_n; i++) if (PO[i].sel) { po_mark(i, un); PO[i].sel = 0; } po_sel = 0; inval_all(); break; }
    case B_PODEL: po_askdel(); break;
    case B_POACC: ac_open(); break;
    case B_MSUP: case B_MSDN: i = ms_ix(); if (i >= 0) ms_open(id == B_MSUP ? i - 1 : i + 1); break;
    case B_MSRE: cp_new(1, ""); break;
    case B_MSALL: cp_new(2, ""); break;
    case B_MSFW: cp_new(3, ""); break;
    case B_MSMORE: ask_more("Altro", 0, ms_more, 50); break;
    case B_MSDEL: if ((i = ms_ix()) < 0) { say("Il messaggio non è nell'elenco"); break; } for (int j = 0; j < po_n; j++) PO[j].sel = j == i; po_askdel(); break;
    case B_MSUNR: if ((i = ms_ix()) >= 0) po_mark(i, 0); else ms_cmd('U'); go(S_MAIL); say("Segnato da leggere"); break;
    case B_MSADD: ms_person(ms.from, n, a, 260); if ((i = co_with(a))) { co_look(i - 1); say("C'è già nei contatti"); } else if (co_new(n, a)) say("Controlla e tocca Salva"); else ap_want("Contatti"); break;
    case B_MSORIG: ms_cmd('H'); say("Preparo la pagina..."); break;
    case B_MSANX: ms_ao = ms_ao + ms_an < ms_na ? ms_ao + ms_an : 0; inval_all(); break;
    case B_MSOPEN: case B_MSSAVE: at_get(ms_ai, id == B_MSOPEN ? 1 : 2); break;
    case B_CPSEND: cp_nosub = 0; cp_send(); break;
    case B_CPATT: f_choose(); break;
    case B_NKBD: if (scr != S_COMP) return 0; if (kb_on()) { fm_on = -1; n_kbd = shift = 0; } else n_kbd = 1; n_show(0); inval_all(); break;
    case B_CPCC: cp_cco = !cp_cco || cp_cc[0]; layout(); if (cp_cco) fm_focus(1, -1); else if (fm_on == 1) fm_focus(0, -1); inval_all(); break;
    case B_CPDEL: ask(id, "Buttare questo messaggio?", "Non si può recuperare.", "Butta", 1); break;
    case B_ACSAVE: ac_try(); break;
    case B_ACDEL: ask(id, "Togliere l'account?", "I messaggi restano sul server.", "Togli", 1); strlcpy(dlg.l2, clip(&f_txt, ac_v[1], 500), sizeof dlg.l2); break;
    default: return 0;
    }
    return 1;
}
static int ml_confirm(int act)
{
    if (act == B_PODEL) po_del();
    else if (act == B_CPNEW) { cp_drop(); if (scr == S_COMP) { nl = nc = n_dirty = 0; } cp_start(cp_kind, cp_pt); }
    else if (act == B_CPSEND) { cp_nosub = 1; cp_send(); }
    else if (act == B_CPDEL) { nl = nc = n_dirty = 0; n_wrap(); cp_drop(); cp_exit(); say("Messaggio buttato"); }
    else if (act == B_ACDEL) { po_stop(); unlink(PO_CONF); gt_casella(); ac_forget(); po_acc = 0; ac_open(); say("Account tolto"); }
    else return 0;
    return 1;
}
static int ml_back(void)
{
    int i;
    if (scr == S_READ) return 0;                // all'elenco, o a chi l'ha aperto
    if (scr == S_COMP) {
        if (kb_on()) { fm_on = -1; n_kbd = 0; shift = 0; n_size(); inval_all(); return 1; }
        i = cp_to[0] || cp_cc[0] || cp_subj[0] || cp_na || nl; cp_exit(); if (i) say("Bozza conservata: la riapre il pulsante «Bozza...»"); return 1;
    }
    if (fm_on >= 0) { fm_on = -1; shift = 0; inval_all(); return 1; }
    if (scr == S_MACC) { if (ac_busy) { ac_busy = 0; po_stop(); unlink(PO_PROVA); } if (po_acc <= 0 || rt_here()) return 0; go(S_MAIL); return 1; }
    if (po_sel || po_pick) { po_sel = po_pick = 0; sc_mail.pos = 0; inval_all(); return 1; }
    if (po_sf) { po_folder(po_k); return 1; }
    if (po_k) { po_folder(0); return 1; }
    return 0;
}

// ---------------------------------------------------------- aggancio al sistema
static void ml_file(const char *p) { int k = cp_ms; if (p) cp_attach(p); else cp_open(); cp_ms = k; }          // l'allegato scelto in File
static int ml_reopen(int s) { if (s == S_COMP) cp_open(); else if (s == S_READ && ms.uid) ms_back(); else return 0; return 1; }
static void ml_leave(int to)
{
    if (scr == S_COMP && to != S_COMP) cp_leave();
    if (bk_live()) ms.pos = bk_pos;
    if (to != S_MAIL) po_sel = po_pick = 0;
}
static void ml_sleep(int on) { if (on == 1 && !cp_busy && !ac_busy && at_i < 0) po_stop(); }
static void ml_close(void) { if (!cp_busy) po_stop(); }
static void ml_stop(void) { cp_sync(); po_stop(); }
static struct scroll *ml_scroller(void) { return scr == S_MAIL ? &sc_mail : 0; }
static int ml_touch(int ev, int x, int y)
{
    if (ev == T_TAP) return ms_tap(x, y);
    if (ev != T_HOLD || scr != S_MAIL || press < B_ROW || press >= B_ROW + 1000) return 0;
    po_hold(press - B_ROW); return 1;           // comincia una scelta
}
static void ml_find(int load)
{
    char t[260]; int i, k;
    if (!load && po_acc > 0) for (i = k = 0; i < po_n && k < 5; i++) { snprintf(t, sizeof t, "%s %s", PO[i].subj, PO[i].from); if (fd_all(t)) { fd_add("Posta", i, PO[i].subj[0] ? PO[i].subj : "(senza oggetto)", PO[i].from); k++; } }
}
static int ml_found(int i) { if (i < 0) return 0; go(S_MAIL); rt_thru = 1; ms_open(i); return 1; }      // dal messaggio si torna ai risultati, non all'elenco
static void ml_icon(int x, int y, int s, unsigned c, unsigned bg)       // quanti messaggi da leggere
{
    char u[8]; int w, h = s > 80 ? 28 : 22; (void)c; (void)bg;
    if (!po_unread) return;
    if (po_unread > 99) strcpy(u, "99+"); else snprintf(u, sizeof u, "%d", po_unread);
    w = imax(h, width(&f_small, u) + 12); rrect(x + s + 6 - w, y - 6, w, h, h / 2, C(ERROR), 256); textc(&f_small, x + s + 6 - w, y - 6, w, h, u, C(ON_ERROR));
}
static const struct ap_word ml_words[] = {{B_POSTA, "Posta", "mail email messaggi lettere gmail libero"}, {0}};
APP = {APP_HEAD("posta", "Posta"), .home = B_POSTA, .ord = 20, .scr = {S_MAIL, S_COMP, S_MACC}, .words = ml_words, .find_ord = 40, .ev = {&po_ev}, .sym = &ic_mail, .hue = 15, .icon = ml_icon, .stop = ml_stop, .close = ml_close, .reopen = ml_reopen, .save = cp_sync, .leave = ml_leave,
    .layout = ml_layout, .draw = ml_draw, .title = po_title, .action = ml_action, .confirm = ml_confirm, .back = ml_back, .field = ml_field, .scroller = ml_scroller, .touch = ml_touch, .tick = po_tick, .reaped = po_reaped, .sleep = ml_sleep,
    .find = ml_find, .found = ml_found, .link = ms_link, .suggest = cp_who, .chosen = cp_chosen, .file = ml_file};
