// cornice.c - l'app Cornice: le foto dell'iPad una dopo l'altra, a tutto schermo. Col cavo attaccato lo schermo resta sempre acceso; a batteria si
// spegne come al solito. Le foto le cerca e le disegna un programma a parte (../../cornice/cornice.c), in tre aree grandi quanto lo schermo: quella
// di adesso, la prossima e la precedente, cosi' il passaggio parte subito e il dito le trascina. Qui: le scelte, i passaggi e i comandi.
#include "ipadui.h"
#include "icona.h"
#include "comune/gabbia.h"
#define COBIN PROG("cornice", "cornice")
#define CO_FB RUNDIR "/cornice.fb"
#define CO_CONF DOCDIR "/.cornice"              // sei numeri (secondi passaggio caso intera affianca ora sola), poi gli album scelti, uno per riga
#define CO_AREA (1024 * 768)
#define CO_ALB 240
#ifdef UI_TEST
#define CO_SOLA 3000                            // prove: "due minuti" durano tre secondi
#else
#define CO_SOLA 120000
#endif
enum { S_CO = S_APP + 94, S_CQ };               // le scelte; le foto a tutto schermo
enum { B_CO = B_APP + 700, B_COVIA, B_COALB, B_COMENO, B_COPIU, B_COPAS, B_COLEV = B_COPAS + 3, B_COTUTTO = B_COLEV + 5, B_COPAUSA, B_COPRIMA, B_CODOPO, B_COSCELTE, B_COPGP, B_COPGN, B_COANT, B_COCELL };

// ---- le scelte
static const short co_s[] = {5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600}; static const char *const co_st[] = {"5 secondi", "10 secondi", "15 secondi", "30 secondi", "1 minuto", "2 minuti", "5 minuti", "10 minuti", "mezz'ora", "1 ora"};
#define CO_NS ((int)(sizeof co_s / sizeof co_s[0]))
static int ogni = 1, passa, opz[5] = {1, 1, 1, 1, 0};       // passa: 0 dissolvenza, 1 scorrimento, 2 niente. opz: a caso, riempi, affianca, ora, parte da sola
enum { O_CASO, O_PIENA, O_COPPIE, O_ORA, O_SOLA };
static struct { char nome[64], path[256]; int n, si; } al[CO_ALB]; static int al_n, al_letti, al_page, albi, tot;       // albi: si stanno scegliendo gli album
static char scelti[2048];                       // i percorsi scelti, uno per riga: valgono anche se adesso l'album non c'e'
static int c_letta;
static void conf_leggi(void)
{
    char b[2400], *p; int v[7], i; if (c_letta) return; c_letta = 1; b[0] = 0; if (rdfile(CO_CONF, b, sizeof b) < 13) return;
    for (p = b, i = 0; i < 7; i++) { v[i] = atoi(p); p = (char *)skip(p, 1); }
    for (i = 0; i < CO_NS; i++) if (co_s[i] == v[0]) ogni = i;
    passa = imax(0, imin(2, v[1])); for (i = 0; i < 5; i++) opz[i] = v[2 + i] != 0;
    if ((p = strchr(b, '\n'))) strlcpy(scelti, p + 1, sizeof scelti);
}
static void conf_scrivi(void) { char b[2400]; int n = snprintf(b, sizeof b, "%d %d %d %d %d %d %d\n%s", co_s[ogni], passa, opz[0], opz[1], opz[2], opz[3], opz[4], scelti); mkdir(DOCDIR, 0755); put_file(CO_CONF, b, imin(n, sizeof b - 1)); }
static int e_scelto(const char *p) { const char *s = scelti; int l = strlen(p); while (*s) { const char *e = strchr(s, '\n'); int k = e ? e - s : (int)strlen(s); if (k == l && !strncmp(s, p, l)) return 1; s += k + (e != 0); } return 0; }
static void scegli(int i)                       // l'album i, si' o no; -1 = tutti
{
    int k, n = 0; if (i < 0) for (k = 0; k < al_n; k++) al[k].si = 0; else al[i].si = !al[i].si;
    for (scelti[0] = k = 0; k < al_n; k++) if (al[k].si) n += snprintf(scelti + n, imax(0, (int)sizeof scelti - n), "%s\n", al[k].path);
    if (n >= (int)sizeof scelti) { scelti[sizeof scelti - 1] = 0; say("Troppi album: scegline di meno"); }
    conf_scrivi();
}
static int quante(int *album) { int k, n = 0, a = 0; for (k = 0; k < al_n; k++) if (al[k].si) { n += al[k].n; a++; } *album = a; return a ? n : tot; }

// ---- il programma
static int c_pid, c_in = -1, c_ev = -1, c_male; static unsigned *c_px;
static int cavo, cavo_t;                        // il cavo e' attaccato
static void c_cmd(const char *s) { if (c_in >= 0) write(c_in, s, strlen(s)); }
static void c_chiudi(void)
{
    if (c_pid) kill(c_pid, SIGTERM); c_pid = 0; if (c_in >= 0) close(c_in); if (c_ev >= 0) close(c_ev); c_in = c_ev = -1;
    if (c_px) { my_syscall2(__NR_munmap, c_px, CO_AREA * 12); c_px = 0; unlink(CO_FB); }
}
static void c_misura(void) { char c[60]; snprintf(c, sizeof c, "C %d %d %d %d\n", W, H, !opz[O_PIENA], opz[O_COPPIE]); c_cmd(c); }
static int c_avvia(void)
{
    static char *av[] = {(char *)COBIN, (char *)DOCDIR, (char *)ARCDIR, 0}, *ev[] = {(char *)"NSIPAD_SHM=" CO_FB, (char *)"GABBIA=lettura", 0}; int fd; long p;
    if (c_pid) return 1;
    c_chiudi();
    if ((fd = gb_apri(CO_FB, GB_LETT)) >= 0) {
        if (!my_syscall2(__NR_ftruncate, fd, CO_AREA * 12)) { p = my_syscall6(__NR_mmap2, 0, CO_AREA * 12, PROT_READ, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) c_px = (unsigned *)p; }
        close(fd);
    }
    if (!c_px || !exists(COBIN) || !(c_pid = spawn(av, ev, RUNDIR "/cornice.log", &c_in, &c_ev))) { c_chiudi(); return 0; }
    my_syscall3(__NR_fcntl, c_in, F_SETFL, 0); al_letti = al_n = tot = 0; c_misura(); c_cmd("R\n"); return 1;
}
static void c_sequenza(void)                    // che foto, e in che ordine: si comincia dalla prima
{
    char c[300]; int i; c_cmd("X\n"); for (i = 0; i < al_n; i++) if (al[i].si) { snprintf(c, sizeof c, "+ %s\n", al[i].path); c_cmd(c); }
    snprintf(c, sizeof c, "V %d %u\n", opz[O_CASO], (unsigned)wall() * 1000 + (unsigned)t_ms); c_cmd(c);
}

// ---- le foto a tutto schermo
static int kk, ak[3], pronta[3], cop[3];        // la schermata che si guarda; per ogni area: quale c'e' (o si prepara), se e' pronta, quante foto
static struct { char nome[80]; int data; } inf[3];
static int pausa, barre, nessuna, da_sola, guardia; static long t_barre, t_foto;      // t_foto: da quando si vede quella di adesso; guardia: partita da sola, e c'e' un codice: chi la chiude deve scriverlo
static int tr, tr_da, tr_a, tr_dir, tr_x0, tr_ms; static long tr_t;           // il passaggio: 0 no, 1 dissolvenza, 2 scorre; da un'area (-1 = dal nero) all'altra
static int dito, dito_x;                        // il dito trascina la foto, e di quanto
static int zero = -1, corre = -1;               // corre: un descrittore sempre pronto, perche' fra un fotogramma e l'altro non si aspetti
static int area_di(int k) { int i; for (i = 0; i < 3; i++) if (ak[i] == k && pronta[i]) return i; return -1; }
static void chiedi(int k)                       // la schermata k, nell'area che serve meno
{
    char c[40]; int i, m = -1; if (k < 0) return;
    for (i = 0; i < 3; i++) if (ak[i] == k) return;
    for (i = 0; i < 3; i++) if (!(tr && (i == tr_da || i == tr_a)) && ak[i] != kk && (m < 0 || iabs(ak[i] - kk) > iabs(ak[m] - kk) || ak[i] < 0)) m = i;
    if (m < 0) return;
    ak[m] = k; pronta[m] = 0; snprintf(c, sizeof c, "P %d %d\n", m, k); c_cmd(c);
}
static void vicine(void) { chiedi(kk); chiedi(kk + 1); chiedi(kk - 1); }
static int piena(void) { return scr == S_CQ && !barre && !dlg_on && !cc_on; }        // senza barre: tutto lo schermo e' della foto
static void fondi32(unsigned *d, const unsigned *a, const unsigned *b, int t, int n)     // fra a e b; t: 1..255
{
#ifdef __arm__
    if (n >= 8) {
        n -= 8;
        asm volatile(".fpu neon\n vdup.8 d30, %4\n vdup.8 d31, %5\n1: pld [%1, #320]\n pld [%2, #320]\n vld1.32 {d0-d3}, [%1]!\n vld1.32 {d4-d7}, [%2]!\n subs %3, %3, #8\n"
                     " vmull.u8 q8, d0, d30\n vmull.u8 q9, d1, d30\n vmull.u8 q10, d2, d30\n vmull.u8 q11, d3, d30\n"
                     " vmlal.u8 q8, d4, d31\n vmlal.u8 q9, d5, d31\n vmlal.u8 q10, d6, d31\n vmlal.u8 q11, d7, d31\n"
                     " vrshrn.i16 d0, q8, #8\n vrshrn.i16 d1, q9, #8\n vrshrn.i16 d2, q10, #8\n vrshrn.i16 d3, q11, #8\n"
                     " vst1.32 {d0-d3}, [%0]!\n bge 1b\n" : "+r"(d), "+r"(a), "+r"(b), "+r"(n) : "r"(256 - t), "r"(t) : "cc", "memory");
        n += 8;
    }
#endif
    for (; n > 0; n--) *d++ = mix(*a++, *b++, t);
}
static int tr_quanto(void)                      // a che punto e' il passaggio, da 0 a 1024: parte e arriva piano, o arriva piano dopo il dito
{
    int p = imin(1024, (t_ms - tr_t) * 1024 / tr_ms), q = 1024 - p;
    return tr == 1 || !tr_x0 ? (int)((long long)p * p * (3 * 1024 - 2 * p) >> 20) : 1024 - (int)((long long)q * q * q >> 20);
}
static void quadro(void)                        // nel disegno bb, dentro il ritaglio: la foto, o le due di un passaggio, e l'ora
{
    static unsigned nero[1024]; const unsigned *a = 0, *b = 0; int y, i, n = cx1 - cx0, x = 0, f = 0, ora = opz[O_ORA] && !barre, orlo = H - 190; char s[80];       // x: di quanto e' spostata; f: quanto si vede gia' la seconda
    if (n <= 0 || cy0 >= cy1 || !c_px) return;
    if (tr) { if (tr_da >= 0) a = c_px + tr_da * CO_AREA; b = c_px + tr_a * CO_AREA; i = tr_quanto(); if (tr == 1) f = imin(255, i / 4); else x = tr_x0 + (tr_dir * W - tr_x0) * i / 1024; }
    else { if ((i = area_di(kk)) >= 0) a = c_px + i * CO_AREA; if (dito && a && (x = dito_x) && (i = area_di(x < 0 ? kk + 1 : kk - 1)) >= 0) b = c_px + i * CO_AREA; }
    for (y = cy0; y < cy1; y++) {
        unsigned *d = bb + y * W; const unsigned *p = a ? a + y * W : nero, *q = b ? b + y * W : nero;
        if (f) fondi32(d + cx0, p + cx0, q + cx0, f, n);
        else if (!x) cpy32(d + cx0, p + cx0, n);
        else {                                  // x < 0: va a sinistra, e l'altra entra da destra
            int m = x < 0 ? W + x : x, u; const unsigned *l = x < 0 ? p - x : q + W - x, *r = x < 0 ? q - m : p - m;      // m: dove si toccano
            if ((u = imin(cx1, m) - cx0) > 0) cpy32(d + cx0, l + cx0, u);
            if ((u = cx1 - imax(cx0, m)) > 0) cpy32(d + imax(cx0, m), r + imax(cx0, m), u);
        }
        if (ora && y > orlo && (i = (y - orlo) * 130 / (H - orlo)) > 0) mix32(d + cx0, 0, i, n);        // un velo che scurisce il fondo, per leggerci sopra
    }
    if (ora && wall() > 1700000000) {
        hhmm(s, wall() % 86400); text(&f_mid, 32, H - 112, s, 0xffffff);
        date_it(s, sizeof s); { char *e = strrchr(s, ' '); if (e) *e = 0; } s[0] -= 'a' - 'A'; text(&f_big, 34, H - 54, s, 0xffffff);
    }
}
static void subito(void)                        // dritto sullo schermo, senza passare dal giro di tutti: conta per i passaggi
{
    int a = cx0, b = cy0, c = cx1, d = cy1;
    if (!piena() || toast[0] || rc_on || locked || nt_on || !c_px) { inval_all(); return; }
    cx0 = cy0 = 0; cx1 = W; cy1 = H; quadro(); blit(bb, 0, 0, W, H, orient); cx0 = a; cy0 = b; cx1 = c; cy1 = d;
}
static void foto_draw(void)
{
    quadro();
    if (nessuna) { fill(0, TOPH, W, NAVY - TOPH, C(SURFACE)); empty(TOPH + PG_H / 2 - 110, SY_photo_library, "Nessuna foto", "Tocca Scelte, qui sotto, per vedere come si aggiungono"); return; }
    if (!piena()) return;
    // le barre le disegna il sistema dopo di noi: si mostra adesso il nostro disegno, e a loro si toglie il posto
    if (cy0 < TOPH) { blit(bb, cx0, cy0, cx1, imin(cy1, TOPH), orient); cy0 = TOPH; }
    if (cy1 > NAVY) { blit(bb, cx0, imax(cy0, NAVY), cx1, cy1, orient); cy1 = NAVY; }
    if (cy1 < cy0) cy1 = cy0;
}
static void passaggio(int d, int tipo, int x0)  // verso la schermata dopo (1) o prima (-1)
{
    int a = area_di(kk), b = area_di(kk + d);
    if (tr || b < 0) return;
    kk += d; t_foto = t_ms; dito = 0;
    if (tipo > 1) { subito(); vicine(); return; }
    if (a < 0) tipo = 0;
    tr = 1 + tipo; tr_da = a; tr_a = b; tr_dir = -d; tr_x0 = x0; tr_t = t_ms; tr_ms = tipo ? x0 ? 320 : 800 : 1200;
    if (zero < 0) zero = open("/dev/zero", O_RDONLY | O_CLOEXEC); corre = zero;
}
static void foto_da_capo(void) { int i; for (i = 0; i < 3; i++) { ak[i] = -9; pronta[i] = 0; } kk = tr = dito = nessuna = 0; corre = -1; t_foto = t_ms; vicine(); }
static void foto_via(int sola)                  // si comincia
{
    conf_leggi(); da_sola = sola; guardia = sola && exists(RUNDIR "/codice"); pausa = barre = 0; go(S_CQ);
}
static void barre_su(int si) { barre = si; t_barre = t_ms; inval_all(); }
static void foto_tick(void)
{
    int i;
    if (scr != S_CQ) return;
    if (tr) {
        if (t_ms - tr_t >= tr_ms) { tr = 0; corre = -1; t_foto = t_ms; subito(); vicine(); } else subito();
#ifdef CO_TEMPI                                 // solo per misurare: quanti fotogrammi in un passaggio, e il piu' lento
        { static int n, m; static long u; long k = now_ms(); if (n && k - u > m) m = k - u; u = k; n++; if (!tr) { char b[80]; int fd = open("/tmp/cornice.tempi", O_WRONLY | O_CREAT | O_APPEND, 0644), l = snprintf(b, sizeof b, "tipo %d: %d fotogrammi in %d ms, il piu' lento %d ms, l'ultimo disegno %d ms\n", tr_x0 ? 3 : passa + 1, n, tr_ms, m, (int)(k - t_ms)); write(fd, b, l); close(fd); n = m = 0; } }
#endif
        return;
    }
    if (kk == 0 && t_foto < 0 && (i = area_di(0)) >= 0) { t_foto = t_ms; tr = 1; tr_da = -1; tr_a = i; tr_x0 = 0; tr_t = t_ms; tr_ms = 900; return; }        // la prima esce dal nero
    if (barre && !pausa && !tdown && t_ms - t_barre > 5000) barre_su(0);
    if (!pausa && !dito && !dlg_on && !cc_on && !rc_on && !locked && !asleep && t_foto >= 0 && t_ms - t_foto >= co_s[ogni] * (
#ifdef UI_TEST
        exists(RUNDIR "/svelta") ? 100 :
#endif
        1000L)) passaggio(1, passa, 0);
}

// ---- le scelte
#define PVX 16
#define PVY (TOPH + 12)
#define PVW (PORT ? 300 : 480)
#define PVH (PORT ? 400 : 360)
#define COX (PORT ? 16 : 512)
#define COW (PORT ? 736 : 496)
#define COY (PORT ? 464 : 48)
#define LEVH (PORT ? 51 : 78)
static int pv_ok;                               // l'anteprima c'e'
static const struct { const char *s, *t, *u; } lev[5] = {{SY_shuffle, "Ordine casuale", "Se no, in ordine di nome"}, {SY_fullscreen, "Riempi lo schermo", "Taglia un po' i bordi delle foto"},
    {SY_menu_book, "Due foto alla volta", "Quando ce ne stanno due affiancate"}, {SY_schedule, "Ora e data", "In basso, sopra la foto"}, {SY_bolt, "Parte da sola in carica", "Dopo 2 minuti che nessuno tocca l'iPad"}};
static void cella_al(int i, int *x, int *y) { if (PORT) { *x = 10 + i % 3 * 253; *y = TOPH + 14 + i / 3 * 228; } else { *x = 16 + i % 4 * 250; *y = TOPH + 14 + i / 4 * 220; } }
static void anteprima(void) { char c[80]; if (scr != S_CO || albi || !al_letti || !tot) return; pv_ok = 0; snprintf(c, sizeof c, "Z 2\nI 2 %d %d %d %d 0\n", PVX, PVY, PVW, PVH); c_cmd(c); }
static void copertine(void)                     // gli album della pagina; il primo posto e' "Tutte le foto", con la copertina del primo
{
    char c[1400]; int i, x, y, n; al_page = imax(0, imin(al_page, al_n / 12)); n = snprintf(c, sizeof c, "Z 1\n");
    for (i = 0; i < 12 && al_page * 12 + i <= al_n; i++) { cella_al(i, &x, &y); n += snprintf(c + n, sizeof c - n, "M 1 %d %d 242 150 %d\n", x, y, imax(0, al_page * 12 + i - 1)); }
    c_cmd(c); inval_all();
}
static void incolla(int area)                   // quello che il programma ha disegnato in quell'area; 0 = niente
{
    int x, y; if (!c_px) return;
    for (y = imax(cy0, TOPH); y < imin(cy1, NAVY); y++) { const unsigned *s = c_px + area * CO_AREA + y * W; unsigned *d = bb + y * W; for (x = cx0; x < cx1; x++) if (s[x]) d[x] = s[x] & 0xffffff; }
}
static void scelte_lay(void)
{
    int i, x, y, n = (al_n + 12) / 12;
    if (albi) {
        for (i = 0; i < 12 && al_page * 12 + i <= al_n; i++) { cella_al(i, &x, &y); add(B_COCELL + i, x, y, 242, 208, ST_ROW, 0); }
        if (n > 1) { nav(B_COPGP, 640, 184, al_page > 0 ? ST_TXT : ST_DIS, SY_chevron_left " Pagina"); nav(B_COPGN, 832, 184, al_page + 1 < n ? ST_TXT : ST_DIS, "Pagina " SY_chevron_right); }
        return;
    }
    if (al_letti && !tot) return;
    x = PORT ? 332 : PVX; y = PORT ? PVY : 424; n = PORT ? 420 : PVW;
    add(B_COANT, PVX, PVY, PVW, PVH, ST_ROW, 0); add(B_COALB, x, y, n, 80, ST_ROW, 0); add(B_COVIA, x, PORT ? PVY + PVH - 64 : NAVY - 76, n, 64, al_letti ? ST_ACC : ST_OFF, SY_play_arrow_f "  Avvia la cornice");
    add(B_COMENO, COX + COW - 256, COY + 16, 48, 48, ogni ? ST_ICO : ST_OFF, SY_remove); add(B_COPIU, COX + COW - 64, COY + 16, 48, 48, ogni < CO_NS - 1 ? ST_ICO : ST_OFF, SY_add);
    seg_add(B_COPAS, 3, COX + 16, COY + 144, COW - 32, 48);
    for (i = 0; i < 5; i++) add(B_COLEV + i, COX, COY + 216 + i * LEVH, COW, LEVH, ST_ROW, 0);
}
static void scelte_draw(void)
{
    static const char *const pn[3] = {"Dissolvenza", "Scorrimento", "Nessuno"}; char b[80]; int i, x, y, n, a;
    if (albi) {
        for (i = 0; i < 12 && al_page * 12 + i <= al_n; i++) { cella_al(i, &x, &y); card(x, y, 242, 208); rrect(x, y, 242, 150, 16, C(BOX_HIGH), 256); fill(x, y + 130, 242, 20, C(BOX_HIGH)); }
        incolla(1);
        for (i = 0; i < 12 && al_page * 12 + i <= al_n; i++) {
            int k = al_page * 12 + i - 1, si = k < 0 ? !quante(&a) || !a : al[k].si, s = cy1; if (k < 0) { quante(&a); si = !a; }
            cella_al(i, &x, &y); cy1 = imin(cy1, y + 75); frame(x, y, 242, 150, 16, C(SURFACE)); cy1 = s;
            if (si) { edge(x, y, 242, 208, 16, 3, C(ACCENT)); rrect(x + 200, y + 10, 32, 32, 16, C(PRIMARY), 256); sym(x + 204, y + 14, SY_check, C(ON_PRIMARY)); }
            textc(&f_lab, x, y + 153, 242, 28, clip(&f_lab, k < 0 ? "Tutte le foto" : strcmp(al[k].path, DOCDIR) ? al[k].nome : "Documenti", 222), C(ON_SURFACE));
            n = k < 0 ? tot : al[k].n; snprintf(b, sizeof b, "%d foto", n); textc(&f_small, x, y + 179, 242, 22, b, C(ON_SURFACE_VAR)); veil(B_COCELL + i, x, y, 242, 208, 16);
        }
        return;
    }
    if (al_letti && !tot) { empty(TOPH + PG_H / 2 - 110, SY_photo_library, "Nessuna foto", "Dal PC: archivio.py o invia.py. Da Internet: dito fermo su un'immagine, Salva."); return; }
    rrect(PVX, PVY, PVW, PVH, 28, C(BOX_HIGH), 256); incolla(2); frame(PVX, PVY, PVW, PVH, 28, C(SURFACE));
    if (pv_ok) { x = PVX + PVW / 2 - 36; y = PVY + PVH / 2 - 36; rrect(x, y, 72, 72, 36, 0, down_on(B_COANT) ? 190 : 130); sym(x + 24, y + 24, SY_play_arrow_f, 0xffffff); } else textc(&f_txt, PVX, PVY, PVW, PVH, "Preparo le foto...", C(ON_SURFACE_VAR));
    x = PORT ? 332 : PVX; y = PORT ? PVY : 424; n = PORT ? 420 : PVW; i = quante(&a);
    card(x, y, n, 80); if (a == 1) { for (a = 0; !al[a].si; a++) ; strlcpy(b, strcmp(al[a].path, DOCDIR) ? al[a].nome : "Documenti", sizeof b); } else if (a) snprintf(b, sizeof b, "%d album", a); else strcpy(b, "Tutte le foto");
    { char u[40]; snprintf(u, sizeof u, al_letti ? "%d foto" : "Cerco le foto...", i); item(B_COALB, x, y, n - 32, 80, SY_photo_library, TN_MAIN, b, u, 0, 0); sym(x + n - 40, y + 28, SY_chevron_right, C(ON_SURFACE_VAR)); }
    y += 96; sym(x + 16, y + 2, cavo ? SY_battery_charging_full : SY_battery_full, cavo ? C(GOOD) : C(ON_SURFACE_VAR));
    para(&f_txt, x + 52, y, n - 60, cavo ? "In carica: lo schermo resta sempre acceso." : "A batteria lo schermo si spegne come al solito. Col cavo attaccato resta sempre acceso.", C(ON_SURFACE_VAR));
    x = COX; y = COY; n = COW; card(x, y, n, 80); item(-1, x, y, n - 260, 80, SY_timer, TN_PLAIN, "Cambia ogni", 0, 0, 0); textc(&f_lab, x + n - 208, y + 16, 144, 48, co_st[ogni], C(ON_SURFACE));
    card(x, y + 92, n, 112); text(&f_txt, x + 16, y + 104, "Passaggio da una foto all'altra", C(ON_SURFACE)); for (i = 0; i < 3; i++) seg(B_COPAS + i, i, 3, passa == i, pn[i]);
    y += 216; card(x, y, n, 5 * LEVH);
    for (i = 0; i < 5; i++) { item(B_COLEV + i, x, y + i * LEVH, n - 76, LEVH, lev[i].s, TN_PLAIN, lev[i].t, PORT ? 0 : lev[i].u, 0, 0); lever(x + n - 68, y + i * LEVH + (LEVH - 32) / 2, opz[i], 0); if (i < 4) item_line(x, y + i * LEVH, n, LEVH); }
}

// ---- le risposte del programma
static void c_risposta(char *l)
{
    int v[5], i; const char *q = l + 2; char *t;
    for (i = 0; i < 5; i++) { v[i] = atoi(q); q = skip(q, 1); }
    switch (l[0]) {
    case 'A':
        if (al_n >= CO_ALB || !(t = strchr(l, '\t'))) break;
        *t = 0; strlcpy(al[al_n].path, t + 1, sizeof al[0].path); strlcpy(al[al_n].nome, skip(l + 2, 2), sizeof al[0].nome); al[al_n].n = v[1]; al[al_n].si = e_scelto(t + 1); al_n++; break;
    case 'T': tot = v[1]; al_letti = 1; c_sequenza(); if (scr == S_CQ) foto_da_capo(), t_foto = -1; else if (albi) copertine(); else anteprima(); inval_all(); break;
    case 'N': if (scr == S_CQ && !v[0]) { nessuna = 1; barre = 1; inval_all(); } break;
    case 'D': if (v[0] == 2) pv_ok = 1; inval(v[1], v[2], v[3], v[4]); break;
    case 'P':
        if (v[0] < 0 || v[0] > 2 || ak[v[0]] != v[1] || scr != S_CQ) break;
        pronta[v[0]] = 1; cop[v[0]] = v[2]; inf[v[0]].data = v[3]; strlcpy(inf[v[0]].nome, skip(l + 2, 4), sizeof inf[0].nome); c_male = 0;
        if (v[1] == kk && t_foto >= 0 && !tr) { t_foto = t_ms; subito(); } if (barre) inval(0, NAVY, W, NAVH); break;
    case 'E': if (scr == S_CQ && v[1] == kk) { nessuna = 1; barre = 1; inval_all(); } break;
    }
}
static void c_leggi(void)
{
    static char b[8192]; static int n; int r; char *s, *e;
    if (c_ev < 0) { n = 0; return; }
    while ((r = read(c_ev, b + n, sizeof b - 1 - n)) > 0) {
        n += r; b[n] = 0; for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; c_risposta(s); if (c_ev < 0) { n = 0; return; } }
        n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
    }
}

// ---- quello che il sistema chiede a un'app
static void cavo_guarda(void)                   // lo scrive usb-guardia: "batteria", "pc", "alimentatore"...
{
    char b[32]; int si; b[0] = 0; si = rdfile(RUNDIR "/carica.stato", b, sizeof b) > 0 ? strncmp(b, "batteria", 8) != 0 : bat_st == 'C' || bat_st == 'F';
    if (cavo_t && si != cavo) { if (scr == S_CQ && !asleep && !locked) say(si ? "In carica: lo schermo resta acceso" : "A batteria: fra un po' lo schermo si spegne"); if (scr == S_CO) inval_all(); }
    cavo = si; cavo_t = 1;
}
static int altri(void) { int i, r = 0; for (i = 0; i < ap_n; i++) if (strcmp(AP[i]->id, "cornice")) r |= AP[i]->busy(); return r & 1; }        // un filmato, uno scaricamento: non si disturba
static void second_(void)
{
    static int visto, era; static long da; static int minuto; int m = wall() / 60;
    conf_leggi(); cavo_guarda();
    if (seen != visto || scr != era || tdown || locked || !cavo || dlg_on || rc_on || cc_on || nt_on || altri()) { visto = seen; era = scr; da = t_ms; }
    if (opz[O_SOLA] && scr != S_CQ && scr != S_CO && scr != S_CAL && !asleep && t_ms - da > CO_SOLA) foto_via(1);
    if (scr == S_CQ && opz[O_ORA] && m != minuto && !tr) { minuto = m; if (piena()) subito(); else inval_all(); }
}
static int busy_(void) { return (cavo && !locked && (scr == S_CQ || opz[O_SOLA])) | (tr || dito ? 2 : 0); }
static void enter_(int from)
{
    conf_leggi(); cavo_guarda();
    if (scr == S_CO) { albi = 0; if (!c_avvia()) say("Il programma delle foto non parte"); else if (al_letti) { c_misura(); anteprima(); } }
    if (scr == S_CQ) { int i; for (i = 0; i < 3; i++) { ak[i] = -9; pronta[i] = 0; } kk = tr = dito = nessuna = 0; t_foto = -1; if (!c_avvia()) { nessuna = barre = 1; } else if (al_letti) { if (from != S_CO) c_sequenza(); if (!tot) nessuna = barre = 1; else vicine(); } }
}
static void leave_(int to) { tr = dito = 0; corre = -1; if (to != S_CO && to != S_CQ) c_chiudi(); if (guardia && to != S_CQ) { guardia = 0; lock_set(); } }
static void lay(void)
{
    if (scr == S_CO) { scelte_lay(); return; }
    if (piena()) { nb = 0; add(B_COTUTTO, 0, 0, W, H, ST_ROW, 0); return; }     // via anche Home e Indietro, che non si vedono
    if (!nessuna) add(B_COTUTTO, 0, TOPH, W, NAVY - TOPH, ST_ROW, 0);
    nav(B_COPAUSA, 300, 150, nessuna ? ST_DIS : pausa ? ST_NORM : ST_TXT, pausa ? SY_play_arrow_f " Riprendi" : SY_pause_f " Pausa");
    nav(B_COPRIMA, 458, 176, area_di(kk - 1) >= 0 ? ST_TXT : ST_DIS, SY_chevron_left " Precedente"); nav(B_CODOPO, 642, 176, area_di(kk + 1) >= 0 ? ST_TXT : ST_DIS, "Successiva " SY_chevron_right); nav(B_COSCELTE, 866, 150, ST_TXT, SY_tune " Scelte");
}
static void draw_(void) { if (scr == S_CO) scelte_draw(); else foto_draw(); }
static const char *title_(char *b, int n)
{
    int i = scr == S_CQ && !nessuna ? area_di(kk) : -1, d; if (scr == S_CO) return albi ? "Scegli uno o più album" : "Cornice"; if (i < 0) return "Cornice";
    d = inf[i].data; if (cop[i] > 1) snprintf(b, n, "Due foto"); else strlcpy(b, inf[i].nome, n);
    if (d) { int k = strlen(b); snprintf(b + k, n - k, " • %d %s %d", d % 100, m_nm[imax(0, imin(11, d / 100 % 100 - 1))], d / 10000); } return b;
}
static int action_(int id)
{
    int i;
    if (id == B_CO) { if (scr != S_CO) go(S_CO); else if (albi) { albi = 0; anteprima(); inval_all(); } return 1; }
    if (scr == S_CQ) {
        t_barre = t_ms;
        switch (id) {
        case B_COTUTTO: if (da_sola) { da_sola = 0; go_ret(); } else barre_su(!barre); break;
        case B_COPAUSA: pausa = !pausa; t_foto = t_ms; inval_all(); break;
        case B_COPRIMA: passaggio(-1, passa == 2 ? 2 : 1, 0); break;
        case B_CODOPO: passaggio(1, passa == 2 ? 2 : 1, 0); break;
        case B_COSCELTE: go(S_CO); break;
        default: return 0;
        }
        return 1;
    }
    if (scr != S_CO) return 0;
    if (id >= B_COCELL && id < B_COCELL + 12) { i = al_page * 12 + id - B_COCELL - 1; if (i < al_n) { scegli(i); inval_all(); } return 1; }
    if (id >= B_COPAS && id < B_COPAS + 3) { passa = id - B_COPAS; conf_scrivi(); inval_all(); return 1; }
    if (id >= B_COLEV && id < B_COLEV + 5) {
        i = id - B_COLEV; opz[i] = !opz[i]; conf_scrivi(); inval_all();
        if (i == O_CASO) c_sequenza(); if (i == O_PIENA || i == O_COPPIE) { c_misura(); c_cmd("Q 0\n"); } if (i < O_ORA) anteprima(); return 1;
    }
    switch (id) {
    case B_COVIA: case B_COANT: if (al_letti && tot) foto_via(0); break;
    case B_COALB: albi = 1; al_page = 0; copertine(); break;
    case B_COMENO: case B_COPIU: ogni = imax(0, imin(CO_NS - 1, ogni + (id == B_COPIU ? 1 : -1))); conf_scrivi(); inval_all(); break;
    case B_COPGP: al_page--; copertine(); break;
    case B_COPGN: al_page++; copertine(); break;
    default: return 0;
    }
    return 1;
}
static int back_(void)
{
    if (scr == S_CO && albi) { albi = 0; c_sequenza(); anteprima(); inval_all(); return 1; }
    if (scr == S_CQ && !da_sola) { go(S_CO); return 1; }
    return 0;
}
static int touch_(int ev, int x, int y)         // il dito trascina la foto: oltre un quinto dello schermo, o di scatto, si passa all'altra
{
    static long t0; int dx = x - d_x;
    if (scr != S_CQ) return 0;
    if (ev == T_GRAB) { if (d_y >= NAVY || nessuna || tr || iabs(tx - d_x) <= iabs(ty - d_y) || area_di(kk) < 0) return 0; dito = 1; dito_x = 0; t0 = d_t; return 1; }
    if (!dito) return 0;
    if (area_di(dx < 0 ? kk + 1 : kk - 1) < 0) dx /= 4;     // da quella parte non c'e' niente, o non e' ancora pronta
    if (ev == T_MOVE) { if (dx != dito_x) { dito_x = dx; subito(); } return 1; }
    dito = 0; t_barre = t_ms;
    if (ev == T_UP && (iabs(dx) > W / 5 || (iabs(dx) > 40 && t_ms - t0 < 300)) && area_di(dx < 0 ? kk + 1 : kk - 1) >= 0) { da_sola = 0; dito = 1; passaggio(dx < 0 ? 1 : -1, 1, dx); }
    else subito();
    return 1;
}
static void turned_(void)
{
    char c[40]; int i;
    if (!c_pid) return;
    c_misura();
    if (scr == S_CO) { if (albi) copertine(); else { c_cmd("Q 0\n"); anteprima(); } return; }
    snprintf(c, sizeof c, "Q %d\n", kk); c_cmd(c); tr = dito = 0; corre = -1; for (i = 0; i < 3; i++) { ak[i] = -9; pronta[i] = 0; } t_foto = t_ms; if (!nessuna) vicine();
}
static void reaped_(int pid)
{
    if (!pid || pid != c_pid) return;
    c_pid = 0; c_chiudi(); if (scr != S_CO && scr != S_CQ) return;
    if (++c_male > 3) { nessuna = barre = 1; say("Il programma delle foto si è interrotto"); inval_all(); return; }
    t_foto = -1; if (c_avvia() && scr == S_CQ) foto_da_capo(), t_foto = -1;       // si riparte: le foto arrivano quando ha riletto le cartelle
}
static int reopen_(int s) { if (s == S_CQ) foto_via(0); else go(S_CO); return 1; }
static int dark_(void) { return scr == S_CQ && !nessuna; }
static void sleep_(int on) { if (!on) { t_foto = t_ms; if (scr == S_CQ) inval_all(); } }
static void stop_(void) { c_chiudi(); if (zero >= 0) close(zero); zero = corre = -1; }
static void tick_(void) { c_leggi(); foto_tick(); }
static const struct ap_word words[] = {{B_CO, "Cornice", "cornice foto carosello presentazione salvaschermo immagini"}, {0}};
APP = {APP_HEAD("cornice", "Cornice"), .home = B_CO, .ord = 55, .scr = {S_CO, S_CQ}, .words = words, .ev = {&c_ev, &corre}, .sym = &ic_wall_art, .hue = 11, .stop = stop_, .reopen = reopen_, .leave = leave_, .enter = enter_, .layout = lay, .draw = draw_,
    .dark = dark_, .title = title_, .action = action_, .back = back_, .touch = touch_, .turned = turned_, .tick = tick_, .second = second_, .reaped = reaped_, .busy = busy_, .sleep = sleep_};
