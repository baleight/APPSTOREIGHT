// sendeight.c - l'app SendEight: manda e riceve file e testi con chi ha LocalSend, sul Wi-Fi di casa. Con la rete parla un programma a parte, in una gabbia sua
// (../../sendeight/se.c: li' ci sono i comandi e le risposte). Gira solo con l'app aperta, e la porta c'e' solo in Ricevi: uscendo si chiude tutto, tranne un invio a meta'.
#include "ipadui.h"
#include "icona.h"
#include "comune/gabbia.h"
#define SEBIN PROG("sendeight", "se")
#define SE_DIR RUNDIR "/sendeight"              // dove scrive il programma (nella gabbia)
#define SE_RIC RUNDIR "/ricevuti"               // i file arrivati, gia' nostri: in RAM, finche' non si salvano
#define SE_CONF DOCDIR "/.sendeight"            // la chiave (la scrive il programma) e il nome
#define SE_MAX 100000000                        // quanto si riceve al massimo in una volta, e quanta memoria deve restare
#define SE_RESTA 60000000
#define SE_POSTO 8000000                        // e quanto posto deve restare fra i file, oltre a quello che serve per salvare i Documenti
#define DV_N 24
#define RC_N 200
#define MN_N 40
enum { S_SE = S_APP + 130 };
enum { B_SE = B_APP + 1600, B_SEV, B_SEON = B_SEV + 3, B_SESI, B_SENO, B_SEFERMA, B_SECOPIA, B_SEVIA, B_SENOME, B_SEFILE, B_SETESTO, B_SESVUOTA, B_SECERCA, B_SEIP, B_SEAPRI, B_SESALVA, B_SETUTTI, B_SEDEL, B_SEDELSI, B_SEDV, B_SERC = B_SEDV + DV_N, B_SEFINE = B_SERC + RC_N };
static int vista, on = 1, sceglie;              // 0 ricevi, 1 invia, 2 ricevuti; on: l'interruttore di Ricevi; sceglie: si e' in File per scegliere
static int pid, in = -1, ev = -1, pronto, bye; static char mio_ip[20], nome[64];
static struct { char imp[68], ip[20], tipo[12], nome[64]; int porta, http; } DV[DV_N]; static int dv_n, cerca_t;
static struct { char nome[128]; long peso; } RV[RC_N]; static int rv_n, rv_sel = -1;
static struct { char p[300]; } MN[MN_N]; static int mn_n; static char testo[1000];      // quello da mandare: file, o un testo
static int chiede, q_n, q_mb; static char q_da[80], q_nomi[5][130]; static long long q_tot;     // chi vuole mandare qualcosa, e che cosa
static int va, va_ok, va_n; static long long va_f, va_t; static long va_t0; static char va_chi[80];                // un trasferimento: 1 arriva, 2 parte; va_ok: di la' hanno detto di si'
static char msg[4100], msg_da[80]; static int campo; static char scritto[1000];         // un testo arrivato; che cosa si scrive: 1 testo, 2 indirizzo, 3 nome
static struct scroll sc_dv, sc_rv;
static const char *mb(char *o, int n, long long b) { if (b < 1000000) snprintf(o, n, "%d KB", (int)((b + 999) / 1000)); else snprintf(o, n, "%d,%d MB", (int)(b / 1000000), (int)(b % 1000000 / 100000)); return o; }

static int solo(const char *s, const char *si) { for (; *s; s++) if (!strchr(si, *s)) return 0; return 1; }

// ---- il programma
static void cmd(const char *s) { if (in >= 0) { write(in, s, strlen(s)); write(in, "\n", 1); } }
static long long posto(void)                    // i file stanno in RAM, ma con un tetto loro (rootfs: meta' della RAM). Quanto ne resta, tolto l'archivio che memo ci fa per salvare i Documenti
{
    struct { unsigned tipo, blocco; unsigned long long n, liberi, nostri, x[7]; } __attribute__((packed, aligned(4))) f; char b[64]; long long v;
    memset(&f, 0, sizeof f); if (my_syscall3(__NR_statfs64, RUNDIR, 84, &f) < 0) return 0;
    v = (long long)f.nostri * f.blocco;
#ifdef UI_TEST
    if (rdfile(PROCDIR "/posto", b, sizeof b) > 0) v = atoi(b) * 1024LL;
#endif
    if (rdfile(RUNDIR "/memoria.stato", b, sizeof b) > 5) v -= num(skip(b, 1)); return v;
}
static long long libera(void)                   // quanto si puo' ricevere adesso
{
    long long q = posto() - SE_POSTO;
    static char b[2048]; char *p; long long v; if (rdfile(PROCDIR "/meminfo", b, sizeof b) < 1 || !(p = strstr(b, "MemAvailable:"))) return 0;
    p += 13; while (*p == ' ') p++; v = (long long)atoi(p) * 1024 - SE_RESTA; if (v > q) v = q; return v < 0 ? 0 : v > SE_MAX ? SE_MAX : v;
}
static void spegni(void) { if (pid) { bye = 1; kill(pid, SIGTERM); } if (in >= 0) close(in); if (ev >= 0) close(ev); in = ev = -1; pid = pronto = chiede = va = dv_n = 0; mio_ip[0] = 0; }
static int detto;                               // l'ultima misura detta al programma
static void misura(int per_forza) { char c[40]; int v = libera(); if (!per_forza && v / 1000000 == detto / 1000000) return; detto = v; snprintf(c, sizeof c, "m %d", v); cmd(c); }
static void ascolta(void) { int si = on && scr == S_SE && vista != 1; if (!pronto) return; misura(1); cmd(si || (va == 1 && scr == S_SE) ? "r1" : "r0"); }
static void accendi(void)
{
    static char *av[] = {(char *)SEBIN, nome, (char *)SE_DIR, (char *)SE_CONF, (char *)DOCDIR, (char *)ARCDIR, 0}, *evi[] = {(char *)"PATH=/bin", 0};
    if (pid) { ascolta(); return; }
    if (!nome[0]) { rdfile(SE_CONF "/nome", nome, sizeof nome); { char *e = strchr(nome, '\n'); if (e) *e = 0; } if (!nome[0]) strcpy(nome, "iPad"); }
    mkdir(DOCDIR, 0755); mkdir(SE_CONF, 0700); mkdir(SE_RIC, 0700); bye = 0;
    if (!exists(SEBIN) || !(pid = spawn(av, evi, RUNDIR "/sendeight.log", &in, &ev))) { spegni(); say("Il programma di SendEight non c'è"); return; }
    my_syscall3(__NR_fcntl, in, F_SETFL, 0);
}
static void ricevuti(void)                      // l'elenco si rifa' dalla cartella: vale anche dopo un riavvio dell'interfaccia
{
    struct dirent de, *r; struct stat st; DIR *d = opendir(SE_RIC); char p[300]; rv_n = 0; rv_sel = -1; if (!d) return;
    while (rv_n < RC_N && !readdir_r(d, &de, &r) && r) if (de.d_name[0] != '.') { snprintf(p, sizeof p, SE_RIC "/%s", de.d_name); if (!stat(p, &st) && S_ISREG(st.st_mode)) { strlcpy(RV[rv_n].nome, de.d_name, sizeof RV[0].nome); RV[rv_n++].peso = st.st_size; } }
    closedir(d);
}
static void libero(char *q, int n, const char *dir, const char *f)              // un nome che in dir non c'e' ancora: "foto (2).jpg"
{
    const char *d = strrchr(f, '.'); int i, l = d && d > f && strlen(d) < 12 ? d - f : (int)strlen(f);
    snprintf(q, n, "%s/%s", dir, f); for (i = 2; exists(q) && i < 1000; i++) { int k = snprintf(q, n, "%s/", dir); if (k + l + 24 > n) return; memcpy(q + k, f, l); snprintf(q + k + l, n - k - l, " (%d)%s", i, f + l); }
}
static void arrivato(const char *da, const char *f)     // un file finito: dalla gabbia passa a noi. I nomi li ha gia' ripuliti il programma, ma non ci si fida
{
    char a[200], q[400]; const char *b = base(da); int l = strlen(SE_DIR);
    if (strncmp(da, SE_DIR "/r", l + 2) || b != da + l + 1 || !solo(b, "r0123456789.") || !f[0] || f[0] == '.' || strchr(f, '/') || strlen(f) > 125) return;
    snprintf(a, sizeof a, "%s%s", gb_c_e() ? "/gabbia" : "", da); libero(q, sizeof q, SE_RIC, f);
    if (exists(q) || gb_prendi(a, q)) { say("Un file non si è potuto tenere"); return; }
    va_n++;
}
static char *pezzo(char **s) { char *a = *s, *e = strchr(a, '\t'); if (e) { *e = 0; *s = e + 1; } else *s = a + strlen(a); return a; }
static void fine(const char *s) { chiede = va = va_ok = 0; if (s) say(s); if (scr == S_SE) { ascolta(); inval_all(); } else if (!sceglie) spegni(); }
static void evento(char *l)
{
    char k = l[0], *s = l + 1, *a, *b; int i; if (*s == '\t') s++;
    if (k == 'P') { pronto = 1; ascolta(); }
    else if (k == 'W') { strlcpy(mio_ip, strcmp(s, "0") ? s : "", sizeof mio_ip); dv_n = 0; }
    else if (k == 'D') {
        char *im = pezzo(&s), *in_ = pezzo(&s), *po = pezzo(&s), *pr = pezzo(&s), *ti = pezzo(&s);
        for (i = 0; i < dv_n && strcmp(DV[i].imp, im); i++) {}
        if (i == DV_N) return;
        if (i < dv_n && !strcmp(DV[i].ip, in_) && !strcmp(DV[i].nome, s) && DV[i].porta == atoi(po)) return;
        if (i == dv_n) dv_n++;
        strlcpy(DV[i].imp, im, sizeof DV[0].imp); strlcpy(DV[i].ip, in_, sizeof DV[0].ip); strlcpy(DV[i].tipo, ti, sizeof DV[0].tipo); strlcpy(DV[i].nome, s, sizeof DV[0].nome); DV[i].porta = atoi(po); DV[i].http = !strcmp(pr, "http");
    }
    else if (k == 'C') cerca_t = 0;
    else if (k == 'Q') { q_n = atoi(pezzo(&s)); a = pezzo(&s); for (q_tot = 0; *a >= '0' && *a <= '9'; a++) q_tot = q_tot * 10 + *a - '0'; strlcpy(q_da, s, sizeof q_da); for (i = 0; i < 5; i++) q_nomi[i][0] = 0; chiede = 1; vista = 0; campo = 0; fm_clear(); }
    else if (k == 'q') { i = atoi(pezzo(&s)); pezzo(&s); if (i >= 0 && i < 5) strlcpy(q_nomi[i], s, sizeof q_nomi[0]); }
    else if (k == 'G') { pezzo(&s); a = pezzo(&s); for (va_f = 0; *a >= '0' && *a <= '9'; a++) va_f = va_f * 10 + *a - '0'; for (va_t = 0; *s >= '0' && *s <= '9'; s++) va_t = va_t * 10 + *s - '0'; if (scr == S_SE) inval(0, TOPH, W, PG_H); return; }
    else if (k == 'F') { pezzo(&s); a = pezzo(&s); arrivato(a, s); return; }
    else if (k == 'V') { va_ok = 1; va_t0 = t_ms; }
    else if (k == 'K') { i = va; if (*s == 'r') { ricevuti(); vista = 2; sc_rv.pos = 0; } else { mn_n = 0; testo[0] = 0; } fine(*s == 'r' ? (va_n == 1 ? "Arrivato" : "Arrivati tutti") : "Mandato"); return; }
    else if (k == 'X') { if (va == 1 && va_n) ricevuti(); fine(s); return; }
    else if (k == 'Y') { fine(s); return; }
    else if (k == 'E') { say(s); return; }
    else if (k == 'T') { strlcpy(msg_da, pezzo(&s), sizeof msg_da); for (a = msg, b = s; *b && a < msg + sizeof msg - 1; b++) if (*b == '\\' && b[1]) { b++; *a++ = *b == 'n' ? '\n' : *b; } else *a++ = *b; while (a > msg && ((unsigned char)a[-1] & 0x80) && *b) a--; *a = 0; vista = 0; campo = 0; fm_clear(); }
    if (scr == S_SE) inval_all();
}
static void tick_(void)
{
    static char b[40100]; static int n, di; static long t; int r; char *s, *e;
    if (ev < 0) { n = 0; return; } if (di != ev) { di = ev; n = 0; }
    if (pronto && !va && t_ms - t > 2000) { t = t_ms; misura(0); }        // le altre app e i salvataggi lo cambiano
    while (ev >= 0 && (r = read(ev, b + n, sizeof b - 1 - n)) > 0) {
        n += r; b[n] = 0; for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; evento(s); if (ev < 0) { n = 0; return; } }
        n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
    }
}
static void reaped_(int p) { if (!p || p != pid) return; pid = 0; if (!bye) say("SendEight si è interrotto: riapri l'app"); spegni(); if (scr == S_SE) inval_all(); }

// ---- mandare
static void manda(int i)
{
    static char c[2100]; char *o; const char *p; int k; if (va || chiede) return;
    if (!mn_n && !testo[0]) { say("Scegli prima un file, o scrivi un testo"); return; }
    cmd("z"); for (k = 0; k < mn_n; k++) { snprintf(c, sizeof c, "f %s", MN[k].p); cmd(c); }
    if (testo[0]) { o = c; *o++ = 't'; *o++ = ' '; for (p = testo; *p; p++) if (*p == '\\' || *p == '\n') { *o++ = '\\'; *o++ = *p == '\n' ? 'n' : '\\'; } else *o++ = *p; *o = 0; cmd(c); }
    snprintf(c, sizeof c, "v %s %d %s %s", DV[i].ip, DV[i].porta, DV[i].http ? "http" : "https", DV[i].imp); cmd(c);
    strlcpy(va_chi, DV[i].nome, sizeof va_chi); va = 2; va_ok = 0; va_f = va_t = 0; inval_all();
}
static void scrivi(int c)                       // si apre il campo: 1 testo, 2 indirizzo, 3 nome
{
    static const char *const l[] = {"", "Testo", "Indirizzo", "Nome"}, *const h[] = {"", "Quello che vuoi mandare", "192.168.1.20", "Come gli altri vedono questo iPad"};
    campo = c; strlcpy(scritto, c == 1 ? testo : c == 3 ? nome : "", sizeof scritto); fm_clear(); fm_lw = 110; fm_add(scritto, c == 1 ? sizeof testo : c == 2 ? 16 : 40, l[c], h[c], c == 1 ? FM_TEXT : c == 3 ? FM_NAME : FM_ASC); inval_all();
}
static void chiudi_campo(void) { campo = 0; fm_clear(); inval_all(); }
static void field_(int i)
{
    char c[40]; int k = campo; if (i != -1) return;
    if (k == 1) strlcpy(testo, scritto, sizeof testo);
    else if (k == 2 && scritto[0]) { if (!solo(scritto, "0123456789.")) { say("Servono quattro numeri, come 192.168.1.20"); return; } snprintf(c, sizeof c, "i %s", scritto); cmd(c); say("Lo cerco..."); }
    else if (k == 3 && scritto[0] && strcmp(scritto, nome)) { strlcpy(nome, scritto, sizeof nome); mkdir(SE_CONF, 0700); put_file(SE_CONF "/nome", nome, strlen(nome)); if (!va && !chiede) { spegni(); accendi(); } }
    chiudi_campo();
}
static void file_(const char *p)                // da File
{
    int i; sceglie = 0; vista = 1; go(S_SE); if (!p) return;
    for (i = 0; i < mn_n && strcmp(MN[i].p, p); i++) {}
    if (i < mn_n) return;
    if (mn_n == MN_N || strlen(p) >= sizeof MN[0].p) { say("Troppi file: mandane qualcuno"); return; }
    strcpy(MN[mn_n++].p, p); inval_all();
}

// ---- i ricevuti
static int salva(int i)                         // nei Documenti, se ci sta: oltre la misura della memoria interna non si salverebbe piu' niente
{
    char a[300], q[400]; snprintf(a, sizeof a, SE_RIC "/%s", RV[i].nome); if (!doc_room(RV[i].peso)) return 0;
    if (posto() < RV[i].peso + SE_POSTO / 2) { say("Manca la memoria per salvarlo: elimina prima qualche file ricevuto"); return 0; }
    libero(q, sizeof q, DOCDIR, RV[i].nome); if (exists(q) || my_syscall2(__NR_rename, a, q) < 0) { say("Non si può salvare"); return 0; }
    snprintf(a, sizeof a, "Nei Documenti: %s", base(q)); say(clip(&f_txt, a, 640)); return 1;
}
static int azione(int id)
{
    char p[300]; int i, n;
    if (id >= B_SEDV && id < B_SEDV + dv_n) { manda(id - B_SEDV); return 1; }
    if (id >= B_SERC && id < B_SERC + rv_n) { rv_sel = rv_sel == id - B_SERC ? -1 : id - B_SERC; inval_all(); return 1; }
    if (id >= B_SEV && id < B_SEV + 3) { if (chiede) return 1; vista = id - B_SEV; chiudi_campo(); if (vista == 2) ricevuti(); ascolta(); if (vista == 1) cmd("c"); return 1; }
    switch (id) {
    case B_SE: go(S_SE); break;
    case B_SEON: on = !on; ascolta(); inval_all(); break;
    case B_SESI: if (chiede) { chiede = 0; va = va_ok = 1; va_n = 0; va_f = 0; va_t = q_tot; va_t0 = t_ms; strlcpy(va_chi, q_da, sizeof va_chi); cmd("s"); inval_all(); } break;
    case B_SENO: if (chiede) { cmd("n"); chiede = 0; inval_all(); } break;
    case B_SEFERMA: cmd("a"); break;
    case B_SECOPIA: cb_from8(msg, strlen(msg)); break;
    case B_SEVIA: msg[0] = 0; inval_all(); break;
    case B_SENOME: scrivi(3); fm_focus(0, -1); break;
    case B_SETESTO: scrivi(1); fm_focus(0, -1); break;
    case B_SEIP: scrivi(2); fm_focus(0, -1); break;
    case B_SEFILE: sceglie = 1; f_choose(); break;
    case B_SESVUOTA: mn_n = 0; testo[0] = 0; inval_all(); break;
    case B_SECERCA: cmd("c"); cmd("g"); cerca_t = t_ms | 1; inval_all(); break;
    case B_SEAPRI: if (rv_sel >= 0) { snprintf(p, sizeof p, SE_RIC "/%s", RV[rv_sel].nome); if (!ap_open(p, S_SE)) say("Nessuna app apre questo file: salvalo nei Documenti"); } break;
    case B_SESALVA: if (rv_sel >= 0 && salva(rv_sel)) { ricevuti(); inval_all(); } break;
    case B_SETUTTI: for (i = n = 0; i < rv_n && salva(i); i++) n++; if (n > 1 && n == rv_n) say("Tutti nei Documenti"); ricevuti(); inval_all(); break;
    case B_SEDEL: if (rv_sel >= 0) { static char d[140]; strlcpy(d, clip(&f_txt, RV[rv_sel].nome, 460), sizeof d); ask(B_SEDELSI, "Eliminare il file?", d, "Elimina", 1); } break;       // ask tiene il puntatore
    default: return 0;
    }
    return 1;
}
static int conferma(int act) { char p[300]; if (act != B_SEDELSI) return 0; if (rv_sel >= 0 && rv_sel < rv_n) { snprintf(p, sizeof p, SE_RIC "/%s", RV[rv_sel].nome); unlink(p); ricevuti(); inval_all(); } return 1; }

// ---- le schermate
#define X0 24
#define WW (W - 48)
#define Y0 (TOPH + 80)                          // sotto le tre parti
#define DV_Y (Y0 + 196)
#define RH 64
static void elenco(struct scroll *s, int id, int y, int n)
{
    int i, h = NAVY - 12 - y; s->x = X0; s->y = y; s->w = WW; s->h = h; s->max = imax(0, n * RH - h); s->pos = imin(s->pos, s->max);
    for (i = 0; i < n; i++) { int a = y + i * RH - s->pos, b = imin(a + RH, y + h); a = imax(a, y); if (b - a > 8) add(id + i, X0 + 6, a, WW - 20, b - a, ST_ROW, 0); }
}
static void lay(void)
{
    int i = rv_sel >= 0; if (!campo) seg_add(B_SEV, 3, X0, TOPH + 16, WW, 48);
    if (campo) { fm_place(0, X0, Y0, WW); return; }
    if (vista == 0) {
        if (chiede) { nav(B_SESI, 292, 160, ST_ACC, SY_check " Accetta"); nav(B_SENO, 460, 140, ST_TXT, SY_close " Rifiuta"); return; }
        if (va) { nav(B_SEFERMA, 292, 150, ST_TXT, SY_close " Annulla"); return; }
        if (msg[0]) { nav(B_SECOPIA, 292, 150, ST_ACC, SY_content_copy " Copia"); nav(B_SEVIA, 450, 130, ST_TXT, SY_close " Chiudi"); return; }
        add(B_SEON, X0, Y0, WW, 88, ST_ROW, 0); nav(B_SENOME, 292, 190, ST_TXT, SY_edit " Cambia nome");
    } else if (vista == 1) {
        if (va) { nav(B_SEFERMA, 292, 150, ST_TXT, SY_close " Annulla"); return; }
        add(B_SEFILE, X0 + 16, Y0 + 92, 170, 48, mn_n || testo[0] ? ST_NORM : ST_ACC, SY_add " File"); add(B_SETESTO, X0 + 198, Y0 + 92, 170, 48, ST_NORM, SY_edit " Testo");
        if (mn_n || testo[0]) add(B_SESVUOTA, X0 + 380, Y0 + 92, 150, 48, ST_TXT, SY_delete " Togli");
        nav(B_SECERCA, 292, 180, ST_TXT, SY_search " Cerca ancora"); nav(B_SEIP, 480, 170, ST_TXT, SY_lan " Indirizzo"); elenco(&sc_dv, B_SEDV, DV_Y, dv_n);
    } else {
        nav(B_SEAPRI, 292, 120, i ? ST_ACC : ST_DIS, "Apri"); nav(B_SESALVA, 420, 230, i ? ST_TXT : ST_DIS, SY_download " Salva nei Documenti"); if (!PORT) nav(B_SETUTTI, 658, 170, rv_n > 1 ? ST_TXT : ST_DIS, "Salva tutti"); nav(B_SEDEL, PORT ? 658 : 836, PORT ? 100 : 130, i ? ST_RED : ST_DIS, PORT ? SY_delete : SY_delete " Elimina");
        elenco(&sc_rv, B_SERC, Y0 + 40, rv_n);
    }
}
static void corsa(int y)                        // il trasferimento: a chi, quanto, quanto manca
{
    char a[60], b[60], t[200]; int f = va_t > 0 ? (int)(va_f * 1000 / va_t) : 0; long d = t_ms - va_t0; card(X0, y, WW, 190);
    badge_t(X0 + 20, y + 20, va == 1 ? SY_download : SY_send, TN_MAIN); snprintf(t, sizeof t, va == 1 ? "Da %s" : "A %s", va_chi); text(&f_title, X0 + 76, y + 26, clip(&f_title, t, WW - 100), C(ON_SURFACE));
    if (!va_ok) { text(&f_txt, X0 + 20, y + 90, "Aspetto che accetti...", C(ON_SURFACE_VAR)); return; }
    gauge(X0 + 20, y + 96, WW - 40, imin(1000, f), C(PRIMARY)); snprintf(t, sizeof t, "%s di %s", mb(a, sizeof a, va_f), mb(b, sizeof b, va_t)); text(&f_txt, X0 + 20, y + 124, t, C(ON_SURFACE_VAR));
    if (d > 1500 && va_f > 0) { snprintf(t, sizeof t, "%d%%  •  %s al secondo", f / 10, mb(a, sizeof a, va_f / (d / 100) * 10)); textr(&f_txt, X0 + WW - 20, y + 124, t, C(ON_SURFACE_VAR)); }
}
static void ricevi(void)
{
    char t[200], a[60]; int i, y = Y0;
    if (chiede) {
        card(X0, y, WW, 340); badge_t(X0 + 20, y + 20, SY_download, TN_MAIN); snprintf(t, sizeof t, "%s vuole mandarti", q_da); text(&f_title, X0 + 76, y + 26, clip(&f_title, t, WW - 100), C(ON_SURFACE));
        snprintf(t, sizeof t, "%d file, %s", q_n, mb(a, sizeof a, q_tot)); text(&f_txt, X0 + 76, y + 64, t, C(ON_SURFACE_VAR));
        for (i = 0; i < 5 && q_nomi[i][0]; i++) text(&f_txt, X0 + 76, y + 110 + i * 34, clip(&f_txt, q_nomi[i], WW - 100), C(ON_SURFACE)); if (q_n > 5) { snprintf(t, sizeof t, "e altri %d", q_n - 5); text(&f_txt, X0 + 76, y + 284, t, C(ON_SURFACE_VAR)); }
        return;
    }
    if (va) { corsa(y); return; }
    if (msg[0]) {
        int s1 = cy1; card(X0, y, WW, NAVY - 12 - y); badge_t(X0 + 20, y + 20, SY_mail, TN_MAIN); snprintf(t, sizeof t, "Da %s", msg_da); text(&f_title, X0 + 76, y + 26, clip(&f_title, t, WW - 100), C(ON_SURFACE));
        cy1 = imin(cy1, NAVY - 24); if (cy0 < cy1) para(&f_txt, X0 + 20, y + 84, WW - 40, msg, C(ON_SURFACE)); cy1 = s1; return;
    }
    card(X0, y, WW, 88); veil(B_SEON, X0, y, WW, 88, 16); badge_t(X0 + 20, y + 24, SY_wifi, on && mio_ip[0] ? TN_MAIN : TN_PLAIN); text(&f_title, X0 + 76, y + 16, clip(&f_title, nome, WW - 170), C(ON_SURFACE));
    text(&f_small, X0 + 76, y + 52, !mio_ip[0] ? "Serve il Wi-Fi: si attiva da Rete" : on ? "Gli altri vedono questo iPad" : "Ricezione spenta", C(ON_SURFACE_VAR)); lever(X0 + WW - 72, y + 28, on, 0);
    if (mio_ip[0] && on) { empty(y + 150, SY_download, "Pronto a ricevere", "Sull'altro dispositivo apri LocalSend, tocca Invia e scegli questo iPad"); snprintf(t, sizeof t, "Indirizzo: %s", mio_ip); textc(&f_small, 0, y + 330, W, 24, t, C(ON_SURFACE_VAR)); }
}
static void invia(void)
{
    char t[340]; int i, y = Y0, s0 = cy0, s1 = cy1; if (va) { corsa(y); return; }
    card(X0, y, WW, 156); if (testo[0] && !mn_n) { snprintf(t, sizeof t, "Un testo: %s", testo); for (i = 0; t[i]; i++) if (t[i] == '\n') t[i] = ' '; }
    else if (mn_n == 1) snprintf(t, sizeof t, "%s%s", base(MN[0].p), testo[0] ? ", e un testo" : ""); else if (mn_n) snprintf(t, sizeof t, "%d file: %s e altri%s", mn_n, base(MN[0].p), testo[0] ? ", e un testo" : ""); else strcpy(t, "Che cosa vuoi mandare?");
    text(&f_title, X0 + 20, y + 18, clip(&f_title, t, WW - 40), C(ON_SURFACE)); text(&f_small, X0 + 20, y + 54, mn_n || testo[0] ? "Adesso tocca a chi" : "Scegli uno o più file, o scrivi un testo", C(ON_SURFACE_VAR));
    if (!dv_n) { empty(DV_Y + 20, SY_search, mio_ip[0] ? cerca_t ? "Cerco..." : "Non vedo nessuno, per ora" : "Serve il Wi-Fi", mio_ip[0] ? "Sull'altro dispositivo deve essere aperto LocalSend, sulla stessa rete" : "Si attiva da Rete"); return; }
    text(&f_small, X0 + 8, DV_Y - 28, "Vicino a te", C(ON_SURFACE_VAR)); card(X0, DV_Y - 2, WW, imin(dv_n * RH, sc_dv.h) + 4); cy0 = imax(cy0, DV_Y); cy1 = imin(cy1, DV_Y + sc_dv.h);
    for (i = 0; i < dv_n; i++) { int a = DV_Y + i * RH - sc_dv.pos, m = !strcmp(DV[i].tipo, "mobile"); item(B_SEDV + i, X0 + 6, a, WW - 20, RH, m ? SY_tablet_mac : SY_desktop_windows, TN_MAIN, DV[i].nome, DV[i].http ? "Senza cifratura" : DV[i].ip, 0, 0); if (i + 1 < dv_n) item_line(X0 + 6, a, WW - 20, RH); }
    cy0 = s0; cy1 = s1; bar(&sc_dv);
}
static void arrivi(void)
{
    char a[60]; int i, y = Y0 + 40, s0 = cy0, s1 = cy1; if (!rv_n) { empty(Y0 + 130, SY_inbox, "Nessun file ricevuto", "Quelli che arrivano li trovi qui"); return; }
    text(&f_small, X0 + 8, Y0 + 6, "Restano qui finché l'iPad è acceso: quelli che ti servono salvali nei Documenti", C(ON_SURFACE_VAR)); card(X0, y - 2, WW, imin(rv_n * RH, sc_rv.h) + 4); cy0 = imax(cy0, y); cy1 = imin(cy1, y + sc_rv.h);
    for (i = 0; i < rv_n; i++) { int b = y + i * RH - sc_rv.pos; item(B_SERC + i, X0 + 6, b, WW - 20, RH, SY_draft, TN_PLAIN, RV[i].nome, 0, mb(a, sizeof a, RV[i].peso), i == rv_sel); if (i + 1 < rv_n && i != rv_sel) item_line(X0 + 6, b, WW - 20, RH); }
    cy0 = s0; cy1 = s1; bar(&sc_rv);
}
static void draw_(void)
{
    static const char *const v[] = {"Ricevi", "Invia", "Ricevuti"}; int i;
    if (campo) { text(&f_title, X0, TOPH + 28, campo == 1 ? "Scrivi il testo, poi Invio" : campo == 2 ? "L'indirizzo dell'altro dispositivo, poi Invio" : "Il nome di questo iPad, poi Invio", C(ON_SURFACE)); fm_draw(); return; }
    for (i = 0; i < 3; i++) seg(B_SEV + i, i, 3, vista == i, v[i]);
    if (vista == 0) ricevi(); else if (vista == 1) invia(); else arrivi();
}
// ---- quello che chiama il sistema
static void enter(int da) { sceglie = 0; if (vista == 2 || da != S_SE) ricevuti(); accendi(); }
static void leave(int a) { if (a == S_SE) return; if (campo) { campo = 0; fm_clear(); } if (chiede) { cmd("n"); chiede = 0; } if (va == 1) say("Uscendo, la ricezione si è interrotta"); if (sceglie || va == 2) cmd("r0"); else spegni(); }
static int back(void) { if (campo) { chiudi_campo(); return 1; } return 0; }
static void stop(void) { spegni(); }
static void close_(void) { spegni(); mn_n = 0; testo[0] = msg[0] = 0; vista = 0; }
static void sleep_(int s) { if (s == 1) { if (chiede) cmd("n"); spegni(); } else if (!s && scr == S_SE) accendi(); }
static int busy(void) { return va || (chiede && scr == S_SE); }
static int reopen(int s) { go(s); return 1; }
static struct scroll *scroller_(void) { return campo ? 0 : vista == 1 && !va ? &sc_dv : vista == 2 ? &sc_rv : 0; }
static const char *typing(void) { return campo == 1 ? scritto : 0; }
static const struct ap_word words[] = {{0, "SendEight", "localsend airdrop condividi invia manda ricevi file telefono wifi", 0}, {0}};
APP = {APP_HEAD("sendeight", "SendEight"), .home = B_SE, .ord = 58, .scr = {S_SE}, .words = words, .ev = {&ev}, .sym = &ic_swap_horiz, .hue = 14, .stop = stop, .close = close_, .reopen = reopen, .leave = leave, .enter = enter, .layout = lay, .draw = draw_,
    .action = azione, .confirm = conferma, .back = back, .typing = typing, .field = field_, .scroller = scroller_, .tick = tick_, .reaped = reaped_, .busy = busy, .sleep = sleep_, .file = file_};
