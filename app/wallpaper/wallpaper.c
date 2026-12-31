// wallpaper.c - l'app Wallpaper: le immagini dei film dal sito dello Studio Ghibli (elenco.h; le scarica motore.c, che gira dentro il browser) e le foto dei
// Documenti, da mettere dietro alla Home e al blocco. Nell'app non ce n'e' nessuna: quelle scaricate stanno in WP_DIR e uscendo si cancellano. Si trascina l'immagine per scegliere la parte da vedere, e la si puo' sfocare. Il lavoro lo fa un programma a parte (../../wallpaper/wall.c), vivo solo qui dentro: scrive
// una volta sola lo sfondo gia' pronto in WP_OUT, e da li' in poi per il sistema e' una foto come le altre (sf_set). Resta anche togliendo l'app.
#include "ipadui.h"
#include "icona.h"
#include "elenco.h"
#define FOTOBIN PROG("wallpaper", "wall")
#include "comune/foto.h"
#include "comune/scivola.h"
#define FM_TUTTI ((int)(sizeof fm_l / sizeof fm_l[0]))
#define WP_DIR RUNDIR "/sfondi"
#define WP_OUT DOCDIR "/.wallpaper.img"         // non .jpg: l'app Foto non deve metterlo fra le foto
#define WP_CONF DOCDIR "/.wallpaper"            // sfocatura x y, e sotto quale immagine: il nome sul sito, o il percorso di una foto
#define WP_TMP RUNDIR "/wall.pronto"
#define WP_VISTA RUNDIR "/foto.fb.w"            // l'anteprima: la scrive il programma
#define WP_VMAX (2400 * 683 * 4)                // LUNGO * PW, in wall.c
#define PW 683
#define PH 512
#define PX ((W - PW) / 2)
#define PY (TOPH + 14)
#define FMAX 400
#define CW 242                                  // una casella
#define CH 208
enum { S_WP = S_APP + 120 };
enum { B_WP = B_APP + 1400, B_WPTUTTE, B_WPMIE, B_WPSU, B_WPGIU, B_WPOK, B_WPVIA, B_WPSF, B_WPC = B_WPSF + 4 };
static char f_n[FMAX][100]; static int f_k;     // le foto dei Documenti
static int mie, film = -1, pag[3], qua = -1;    // si guardano le mie foto; il film aperto; la pagina di ognuno (0 un film, 1 le mie foto, 2 i film); l'immagine aperta
static int mo_pid, mo_in = -1, mo_ev = -1, mo_wifi, attesa, persa, volte; static long mo_t;       // motore.c; si aspetta l'immagine intera; qualcosa non e' riuscito, e quante volte di fila si e' riprovato
static int liv, vx, vy, vw, vh, pronta, rotta, nuova, posa;      // sfocatura; che parte si vede; misure dell'anteprima; nuova: la posizione e' ancora da decidere; posa: sta scrivendo lo sfondo
static long posa_t; static const unsigned *vista; static int dito, dx0, dy0;
static struct { int c_e, liv, x, y; char che[300]; } ora_;         // lo sfondo di adesso, se l'ha fatto quest'app

static int e_film(void) { return !mie && film < 0; }
static int dove(void) { return mie ? 1 : film < 0 ? 2 : 0; }
static int quante(void) { return mie ? f_k : film < 0 ? FM_TUTTI : fm_l[film].n; }
static void nome_(char *o, int n, int f, int k) { int v = fm_num(f, k); snprintf(o, n, "%s%d%d%d", fm_l[f].file, v / 100, v / 10 % 10, v % 10); }     // "totoro007"
static void che(char *o, int n, int i) { if (mie) snprintf(o, n, "%s/%s", DOCDIR, f_n[i]); else if (film < 0) nome_(o, n, i, 0); else nome_(o, n, film, i); }
static void percorso(char *o, int n, int i, int mini) { char b[300]; che(b, sizeof b, i); if (mie) strlcpy(o, b, n); else snprintf(o, n, WP_DIR "/%s.%s", b, mini ? "png" : "jpg"); }
static int e_quella(int i) { char b[300]; int n; if (!ora_.c_e) return 0; if (e_film()) { n = strlen(fm_l[i].file); return !strncmp(ora_.che, fm_l[i].file, n) && ora_.che[n] >= '0' && ora_.che[n] <= '9'; } che(b, sizeof b, i); return !strcmp(b, ora_.che); }
static void leggi_conf(void)
{
    char b[400], *p; ora_.c_e = 0;
    if (strcmp(sf_path, WP_OUT) || rdfile(WP_CONF, b, sizeof b) < 1 || !(p = strchr(b, '\n'))) return;
    *p++ = 0; strlcpy(ora_.che, p, sizeof ora_.che); if ((p = strchr(ora_.che, '\n'))) *p = 0;
    ora_.liv = imax(0, imin(3, atoi(b))); ora_.x = atoi(skip(b, 1)); ora_.y = atoi(skip(b, 2)); ora_.c_e = 1;
}
static void leggi_foto(void)
{
    struct dirent de, *r; DIR *d = opendir(DOCDIR); int i;
    f_k = 0; if (!d) return;
    while (f_k < FMAX && !readdir_r(d, &de, &r) && r) {
        if (de.d_name[0] == '.' || !is_img(de.d_name) || strlen(de.d_name) >= sizeof f_n[0]) continue;
        for (i = f_k++; i > 0 && strcmp(f_n[i-1], de.d_name) > 0; i--) memcpy(f_n[i], f_n[i-1], sizeof f_n[0]);
        strcpy(f_n[i], de.d_name);
    }
    closedir(d);
}
// ---- quello che scarica
static void mo_cmd(char c, const char *s) { char b[330]; if (mo_in >= 0) write(mo_in, b, snprintf(b, sizeof b, "%c %s\n", c, s)); }
static void mo_ferma(void) { if (mo_pid) KILL(mo_pid, SIGTERM); mo_pid = 0; if (mo_in >= 0) close(mo_in); if (mo_ev >= 0) close(mo_ev); mo_in = mo_ev = -1; }
static void mo_pulisci(const char *tieni)       // via le immagini scaricate, tranne la prima di ogni film (la figura del film) se tieni non e' 0, e il file che si chiama cosi'
{
    struct dirent de, *r; DIR *d = opendir(WP_DIR); char p[300]; int n;
    if (!d) return;
    while (!readdir_r(d, &de, &r) && r) { n = strlen(de.d_name); if (de.d_name[0] == '.' || (tieni && (!strcmp(de.d_name, tieni) || (n > 7 && !strcmp(de.d_name + n - 7, "001.png"))))) continue; snprintf(p, sizeof p, WP_DIR "/%s", de.d_name); unlink(p); }
    closedir(d);
}
static void mo_avvia(void)
{
    static char px[64]; static char *av[] = {(char *)NSDIR "/nsfb", (char *)"--app", (char *)"wallpaper", px, (char *)WP_DIR, 0};
    static char *ev[] = {(char *)"PATH=/bin", (char *)"HOME=" RUNDIR, (char *)"GABBIA=browser", 0};
    mo_t = t_ms; mo_wifi = wifi_on(); if (mo_pid) return;
    if (!exists(av[0])) { persa = 1; return; }
    strlcpy(px, mo_wifi ? "-" : "http://" PROXY_IP ":3128", sizeof px); mo_pid = spawn(av, ev, RUNDIR "/sfondi.log", &mo_in, &mo_ev);
}
// ---- il programma
static void cel_svuota(void);
static void ferma(void)
{
    ph_close(); cel_svuota(); posa = pronta = dito = 0;
    if (vista) { my_syscall2(__NR_munmap, vista, WP_VMAX); vista = 0; } unlink(WP_VISTA); unlink(WP_TMP);
}
static int avvia(void)
{
    int fd; long p;
    if (ph_pid && vista) return 1;
    ferma();
    if ((fd = gb_apri(WP_VISTA, GB_LETT)) >= 0) {       // grande quanto serve al massimo, ma occupa solo quello che si usa
        if (!my_syscall2(__NR_ftruncate, fd, WP_VMAX)) { p = my_syscall6(__NR_mmap2, 0, WP_VMAX, PROT_READ, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) vista = (const unsigned *)p; }
        close(fd);
    }
    if (vista && ph_start()) return 1;
    ferma(); return 0;
}
static void misura(void) { char c[32]; snprintf(c, sizeof c, "C %d %d\n", W, PG_H); ph_cmd(c); }      // e lascia perdere le miniature ancora da fare
// ---- le pagine della griglia, che seguono il dito. Il programma disegna una casella alla volta in RUNDIR/foto.fb; da li' si copiano in cel, che tiene la pagina
// che si guarda e le due vicine: cosi' sono gia' pronte quando si gira.
#define CELN (3 * 12 * CW * CH * 4)
static unsigned *cel; static short cel_k[36], vo[12]; static signed char fila[12]; static int fila_n; static char cel_st[36];      // l'immagine (+1) di ogni posto; vo: quella (+1) che il programma sta facendo nella casella; fila: quali caselle, in ordine; st: 1 chiesta, 2 pronta, 3 non si apre
static int gx, g_da, g_md, g_x0; static long g_t;           // di quanti pixel si e' spostati, contando tutte le pagine; 1 = segue il dito, 2 = va al suo posto
static int posto(int k) { return k / 12 % 3 * 12 + k % 12; }
static int pagine(void) { return imax(1, (quante() + 11) / 12); }
static void g_inval(void) { inval(0, TOPH, W, NAVY - TOPH); }
static void g_posa(void) { gx = pag[dove()] * W; g_md = 0; }
static void cel_svuota(void) { memset(cel_k, 0, sizeof cel_k); memset(cel_st, 0, sizeof cel_st); memset(vo, 0, sizeof vo); fila_n = 0; }
static void cel_via(void) { if (cel) my_syscall2(__NR_munmap, cel, CELN); cel = 0; cel_svuota(); }
static void cel_chiedi(void)                    // la prossima di ogni casella: prima la pagina che si guarda, poi le vicine
{
    static const signed char giro_[3] = {0, 1, -1}; char p[300], c[340]; int i, j, k, q, x, y;
    if (!cel || !ph_pid || !ph_pw) return;      // ph_pw: ha risposto all'ultimo C, e di prima non arriva piu' niente
    for (i = 0; i < 12; i++) for (j = 0; j < 3 && !vo[i]; j++) {
        k = (pag[dove()] + giro_[j]) * 12 + i; if (k < 0 || k >= quante()) continue;
        q = posto(k); if (cel_k[q] == k + 1 && cel_st[q]) continue;
        percorso(p, sizeof p, k, 1); if (!mie && !exists(p)) continue;
        ph_cell(i, &x, &y); vo[i] = cel_k[q] = k + 1; cel_st[q] = 1; fila[fila_n++] = i; snprintf(c, sizeof c, "M %d %d %d %d %s\n", x, y, CW, CH, p); ph_cmd(c);
    }
}
static void cel_arriva(int ok, int x, int y, int w, int h)     // la prima della fila: il programma risponde nell'ordine in cui si chiede, e dice solo che parte ha disegnato
{
    int i, a, b, k, q, r; unsigned *d; if (!fila_n || !cel || !ph_px || !ph_pw) return;
    i = fila[0]; memmove(fila, fila + 1, --fila_n); ph_cell(i, &a, &b); k = vo[i] - 1; vo[i] = 0; q = posto(k);
    if (cel_k[q] == k + 1) {
        if (x < a || y < b || w < 1 || h < 1 || x + w > a + CW || y + h > b + CH) ok = 0;
        cel_st[q] = ok ? 2 : 3; d = cel + q * CH * CW;
        if (ok) { if (w < CW || h < CH) set32(d, C(BOX_HIGH), CW * CH); for (r = 0; r < h; r++) cpy32(d + (y - b + r) * CW + x - a, ph_px + (y + r) * W + x, w); }
        if (g_md) g_inval(); else if (k / 12 == pag[dove()]) inval(a, TOPH + b, CW, CH);
    }
    cel_chiedi();
}
static void griglia(void)                       // quello che c'e' da vedere e' cambiato: un altro elenco (nuovo), un'altra pagina, o si riprova a scaricare
{
    static const signed char giro_[3] = {0, 1, -1}; char p[300]; int i, j, k; long m;
    int *pg = pag + dove(); *pg = imax(0, imin(*pg, pagine() - 1)); if (g_md != 1) { if (g_md != 2) g_posa(); }
    if (!mie) { mo_avvia(); if (mo_in >= 0) { write(mo_in, "X\n", 2); persa = 0; } }
    if (!mie) for (j = 0; j < 3; j++) for (i = 0; i < 12; i++) { k = (*pg + giro_[j]) * 12 + i; if (k < 0 || k >= quante()) continue; percorso(p, sizeof p, k, 1); if (!exists(p)) { che(p, sizeof p, k); mo_cmd('M', p); } }
    if (!cel) { m = my_syscall6(__NR_mmap2, 0, CELN, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if ((unsigned long)m < (unsigned long)-4095) cel = (unsigned *)m; }
    if (avvia()) cel_chiedi(); inval_all();
}
static void elenco_(void) { cel_svuota(); g_md = 0; if (avvia()) { ph_pw = 0; misura(); } griglia(); }       // un altro elenco: si ricomincia da capo
static void g_vai(int p)                        // alla pagina p, scorrendo
{
    int *pg = pag + dove(), era = *pg; *pg = imax(0, imin(p, pagine() - 1)); g_da = gx; g_t = now_ms(); g_md = gx == *pg * W || !mt_si() ? 0 : 2;
    if (*pg != era) griglia(); else if (!g_md) g_posa(); g_inval();
}
static void g_giro(void)
{
    int t, d = 260 * mt_giri, a = pag[dove()] * W; if (g_md == 1 && !tdown) { g_vai(pag[dove()]); return; } if (g_md != 2) return;
    t = now_ms() - g_t; if (t >= d) { g_posa(); inval_all(); return; }
    t = 256 - t * 256 / d; gx = a + (g_da - a) * (t * t / 256 * t / 256) / 256; g_inval();
}
static void carica(void)
{
    char c[340], p[300]; pronta = rotta = dito = attesa = 0; if (!avvia()) { rotta = 1; inval_all(); return; }
    percorso(p, sizeof p, qua, 0);
    if (!mie && !exists(p)) { mo_avvia(); if (mo_in < 0) rotta = 1; else { attesa = 1; write(mo_in, "X\n", 2); che(c, sizeof c, qua); mo_cmd('J', c); } inval_all(); return; }
    snprintf(c, sizeof c, "A %d %s\n", liv, p); ph_cmd(c); inval_all();
}
static void mo_got(int t, const char *nome)     // e' arrivata un'immagine, o non e' riuscita
{
    char b[300]; int i, k;
    if (mie) return;
    if (qua >= 0) { che(b, sizeof b, qua); if (attesa && t != 'm' && !strcmp(b, nome)) { attesa = 0; if (t == 'j') carica(); else { rotta = 1; inval_all(); } } return; }
    if (t == 'e') { for (i = 0; i < 12 && (k = pag[dove()] * 12 + i) < quante(); i++) { che(b, sizeof b, k); if (!strcmp(b, nome) && !persa) { persa = 1; inval_all(); } } return; }      // di una pagina vicina si riparla quando la si guarda
    if (t == 'm') { volte = 0; cel_chiedi(); }
}
static void mo_giro(void)
{
    static char b[1024]; static int n; int r; char *s, *e;
    if (mo_ev < 0) { n = 0; return; }
    if ((r = read(mo_ev, b + n, sizeof b - 1 - n)) <= 0) return;
    n += r; b[n] = 0; for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; if (s[0] && s[1] == ' ') mo_got(s[0], s + 2); }
    n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
}
static void apri(int i)
{
    char b[100]; if (!mie) { che(b, sizeof b - 4, i); strlcat(b, ".jpg", sizeof b); mo_pulisci(b); }      // delle intere ne resta una
    qua = i; nuova = 1; if (e_quella(i)) { nuova = 0; liv = ora_.liv; vx = ora_.x; vy = ora_.y; }
    carica();
}
static void chiudi(void) { sv_scatta(-1, 0, TOPH); qua = -1; pronta = attesa = 0; g_posa(); griglia(); }
static void dentro(void) { vx = imax(0, imin(vx, vw - PW)); vy = imax(0, imin(vy, vh - PH)); }
static void imposta(void)
{
    char c[80]; int fd;
    if (!pronta || posa) return;
    if (!exists(PROG("foto", "foto"))) { say("Serve l'app Foto: installala da AppStorEight"); return; }      // e' il suo programma che mette lo sfondo a misura (sfondo.h)
    if ((fd = gb_apri(WP_TMP, GB_LETT)) < 0) { say("Memoria piena"); return; }
    close(fd); posa = 1; posa_t = t_ms; snprintf(c, sizeof c, "Q %d %d %s\n", vx, vy, WP_TMP); ph_cmd(c); inval_all();
}
static void impostato(int ok)                   // la risposta a Q
{
    char b[400]; int n;
    if (!posa) return;
    posa = 0; inval_all();
    if (!ok || (gb_prendi(WP_TMP, WP_OUT) && gb_copia(WP_TMP, WP_OUT, 0))) { unlink(WP_TMP); say("Lo sfondo non è riuscito: forse la memoria è piena"); }
    else {
        n = snprintf(b, sizeof b, "%d %d %d\n", liv, vx, vy); che(b + n, sizeof b - n, qua); put_file(WP_CONF, b, strlen(b));
        sf_set(WP_OUT); leggi_conf();
    }
    if (scr != S_WP) { ferma(); mo_pulisci(0); }
}
static void ph_got(int c, const int *v)
{
    if (c == 'D' && !v[0] && v[3] <= CW) cel_arriva(1, v[1], v[2], v[3], v[4]);
    if (c == 'E' && !v[0]) cel_arriva(0, 0, 0, 0, 0);
    if (c == 'Q') impostato(v[0]);
    if (c != 'A' || qua < 0) return;
    if (v[0] < 0) { rotta = 1; pronta = 0; inval_all(); return; }
    if (v[0] != liv) return;                    // nel frattempo ne e' stata chiesta un'altra
    vw = v[1]; vh = v[2]; if (nuova) { vx = (vw - PW) / 2; vy = (vh - PH) / 2; nuova = 0; }
    dentro(); pronta = 1; inval_all();
}
static const char *t_ok(void) { return posa ? PORT ? "Preparo lo sfondo..." : "Preparo..." : PORT ? SY_wallpaper "  Imposta sfondo" : SY_wallpaper "  Imposta"; }
static void lay(void)
{
    int i, x, y, n = quante();
    if (qua < 0) {
        if (!g_md) for (i = 0; i < 12 && pag[dove()] * 12 + i < n; i++) { ph_cell(i, &x, &y); add(B_WPC + i, x, TOPH + y, CW, CH, ST_ROW, 0); }
        nav(B_WPTUTTE, 292, 140, mie || film >= 0 ? ST_TXT : ST_NORM, "I film"); nav(B_WPMIE, 440, 170, mie ? ST_NORM : ST_TXT, SY_photo_library " Le mie foto");
        nav(B_WPSU, 640, 184, pag[dove()] > 0 ? ST_TXT : ST_DIS, SY_chevron_left " Pagina"); nav(B_WPGIU, 832, 184, (pag[dove()] + 1) * 12 < n ? ST_TXT : ST_DIS, "Pagina " SY_chevron_right);
        return;
    }
    x = PX; y = PY + PH + 16; seg_add(B_WPSF, 4, x, y, PORT ? PW : 440, 48);
    if (!sv_md) add(B_WPOK, PORT ? x : x + 456, PORT ? y + 64 : y, PORT ? PW : PW - 456, 48, pronta && !posa ? ST_ACC : ST_OFF, t_ok());
    nav(B_WPVIA, 292, 180, ora_.c_e ? ST_TXT : ST_DIS, SY_close " Togli sfondo");
    nav(B_WPSU, 640, 184, qua > 0 && !posa ? ST_TXT : ST_DIS, SY_chevron_left " Precedente"); nav(B_WPGIU, 832, 184, qua + 1 < n && !posa ? ST_TXT : ST_DIS, "Successiva " SY_chevron_right);
}
static void riquadro(void)                      // la parte che si vede, copiata dall'anteprima: qui non si calcola niente, e il dito la muove senza ritardo
{
    int y, a = imax(cx0, PX), b = imin(cx1, PX + PW);
    if (a < b) for (y = imax(cy0, PY); y < imin(cy1, PY + PH); y++) cpy32(bb + y * W + a, vista + (vy + y - PY) * vw + vx + a - PX, b - a);
    fill_a(PX + (PW - 384) / 2, PY, 2, PH, RGB(255,255,255), 110); fill_a(PX + (PW + 384) / 2 - 2, PY, 2, PH, RGB(255,255,255), 110);
}
static void casella(int k, int x, int y, int i)  // l'immagine k; i: il suo bottone, o -1 mentre si gira pagina
{
    int q = posto(k), r, a = imax(cx0, x), b = imin(cx1, x + CW); if (a >= b) return;
    if (cel && cel_k[q] == k + 1 && cel_st[q] == 2) for (r = imax(0, cy0 - y); r < imin(CH, cy1 - y); r++) cpy32(bb + (y + r) * W + a, cel + (q * CH + r) * CW + a - x, b - a);
    else { rrect(x, y, CW, CH, 16, C(BOX_HIGH), 256); if (cel_k[q] == k + 1 && cel_st[q] == 3) sym(x + CW / 2 - 12, y + CH / 2 - 12, SY_broken_image, C(ON_SURFACE_VAR)); }
    if (e_film()) { fill_a(x, y + 172, CW, 36, 0, 150); textc(&f_small, x, y + 172, CW, 36, clip(&f_small, fm_l[k].nome, 226), RGB(255,255,255)); }
    frame(x, y, CW, CH, 16, C(SURFACE));
    if (e_quella(k)) { edge(x, y, CW, CH, 16, 3, C(ACCENT)); rrect(x + 200, y + 10, 32, 32, 16, C(PRIMARY), 256); sym(x + 204, y + 14, SY_check, C(ON_PRIMARY)); }
    if (i >= 0) veil(B_WPC + i, x, y, CW, CH, 16);
}
static void disegna_(void)
{
    static const char *const sn[4] = {"Nitida", "Leggera", "Media", "Forte"}; int i, x, y, p, n = quante();
    if (qua >= 0) {
        if (pronta && vista) riquadro(); else { rrect(PX, PY, PW, PH, 24, C(BOX_HIGH), 256); if (rotta) empty_in(PX, PW, PY + PH / 2 - 80, mie ? SY_broken_image : SY_wifi_off, mie ? "Questa immagine non si può aprire" : "L'immagine non arriva", mie ? 0 : "Controlla il Wi-Fi e toccala di nuovo"); else textc(&f_txt, PX, PY, PW, PH, attesa ? "Scarico l'immagine..." : "Preparo l'immagine...", C(ON_SURFACE_VAR)); }
        if (sv_md) { x = PORT ? PX : PX + 456; y = PY + PH + (PORT ? 80 : 16); p = PX + PW - x; rrect(x, y, p, 48, 24, C(PRIMARY), 256); textc(&f_txt, x, y, p, 48, t_ok(), C(ON_PRIMARY)); }      // in viaggio lo disegna l'app: i bottoni del sistema stanno fermi
        frame(PX, PY, PW, PH, 24, C(SURFACE)); for (i = 0; i < 4; i++) seg(B_WPSF + i, i, 4, liv == i, sn[i]);
        y = PY + PH + 16 + (PORT ? 128 : 58); textc(&f_small, 0, y, W, 24, vw > PW || vh > PH ? "Trascina l'immagine per scegliere la parte da vedere. Fra le due righe: quello che resta con l'iPad in verticale." : "Fra le due righe: quello che resta con l'iPad in verticale.", C(ON_SURFACE_VAR));
        return;
    }
    if (!n) { empty(TOPH + PG_H / 2 - 110, SY_photo_library, "Nessuna foto nei Documenti", "Da Internet: dito fermo su un'immagine, poi Salva"); return; }
    for (p = imax(0, gx / W); p <= imax(0, gx) / W + 1 && p < pagine(); p++) for (i = 0; i < 12 && p * 12 + i < n; i++) { ph_cell(i, &x, &y); casella(p * 12 + i, x + p * W - gx, TOPH + y, g_md ? -1 : i); }
}
static void disegna(void)
{
    disegna_(); sv_componi();
    if (qua < 0 && !mie && persa) { rrect(W / 2 - 230, NAVY - 64, 460, 48, 8, C(INV_SURFACE), 256); textc(&f_txt, 0, NAVY - 64, W, 48, "Alcune immagini non arrivano: controlla il Wi-Fi", C(ON_INV_SURFACE)); }
}
static const char *titolo(char *b, int n)
{
    if (qua < 0 || qua >= quante()) return mie || film < 0 ? "Wallpaper" : fm_l[film].nome;
    if (mie) { char t[44]; strlcpy(t, f_n[qua], 30); snprintf(b, n, "%s (%d di %d)", t, qua + 1, f_k); } else snprintf(b, n, "%s (%d di %d)", fm_l[film].nome, qua + 1, quante());
    return b;
}
static void passo(int d)
{
    if (posa) return;
    if (qua >= 0) { if (qua + d >= 0 && qua + d < quante()) { sv_scatta(d, 0, TOPH); apri(qua + d); } } else g_vai(pag[dove()] + d);
}
static int tocco(int ev, int x, int y)
{
    if (qua < 0) {                              // la griglia segue il dito; oltre la prima e l'ultima pagina resiste
        if (ev == T_DOWN) { if (y < TOPH || y >= NAVY) return 0; g_x0 = -1; return 1; }
        if (ev == T_GRAB) { if (iabs(tx - x) <= iabs(ty - y)) return 0; g_x0 = -1; return 1; }
        if (ev == T_MOVE) {
            int m = (pagine() - 1) * W, v; if (g_x0 < 0) { if (iabs(x - d_x) <= 12) return 1; g_x0 = d_x + (x > d_x ? 12 : -12); sv_via(); g_md = 1; }
            v = pag[dove()] * W + g_x0 - x; if (v < 0) v /= 3; else if (v > m) v = m + (v - m) / 3; if (v != gx) { gx = v; g_inval(); } return 1;
        }
        if (ev == T_UP || ev == T_CANCEL) { int d = d_x - x, t = t_ms - d_t; if (g_md != 1) return 1; g_vai(pag[dove()] + (ev == T_CANCEL ? 0 : iabs(d) > W / 3 || (iabs(d) > 40 && t < 400) ? (d > 0 ? 1 : -1) : 0)); return 1; }
        return 0;
    }
    if (ev == T_DOWN && rotta && !mie && x >= PX && x < PX + PW && y >= PY && y < PY + PH) { carica(); return 0; }
    if (ev == T_DOWN) { if (!pronta || posa || x < PX || x >= PX + PW || y < PY || y >= PY + PH) return 0; dito = 1; dx0 = vx + x; dy0 = vy + y; return 1; }
    if (!dito) return 0;
    if (ev == T_MOVE) { int a = vx, b = vy; vx = dx0 - x; vy = dy0 - y; dentro(); if (a != vx || b != vy) inval(PX, PY, PW, PH); }
    if (ev == T_UP || ev == T_CANCEL) dito = 0;
    return 1;
}
static int azione(int id)
{
    char c[16];
    if (id == B_WP) { qua = film = -1; if (scr != S_WP) go(S_WP); else elenco_(); return 1; }
    if (scr != S_WP) return 0;
    if (id >= B_WPC && id < B_WPC + 12) { int k = pag[dove()] * 12 + id - B_WPC; if (k >= quante()) return 1; sv_scatta(1, 0, TOPH); if (e_film()) { film = k; pag[0] = 0; mo_pulisci(""); elenco_(); } else apri(k); return 1; }
    if (id >= B_WPSF && id < B_WPSF + 4) { if (!posa && liv != id - B_WPSF) { liv = id - B_WPSF; if (!rotta && !attesa) { snprintf(c, sizeof c, "B %d\n", liv); if (pronta) ph_cmd(c); else carica(); } inval_all(); } return 1; }
    switch (id) {
    case B_WPTUTTE: case B_WPMIE: if (mie == (id == B_WPMIE) && film < 0) break; sv_scatta(id == B_WPMIE ? 1 : -1, 0, TOPH); mie = id == B_WPMIE; film = -1; if (mie) leggi_foto(); elenco_(); break;
    case B_WPSU: passo(-1); break;
    case B_WPGIU: passo(1); break;
    case B_WPOK: imposta(); break;
    case B_WPVIA: if (!posa && ora_.c_e) { sf_clear(); unlink(WP_OUT); unlink(WP_CONF); leggi_conf(); say("Sfondo tolto"); inval_all(); } break;
    default: return 0;
    }
    return 1;
}
static void entra(int from)
{
    (void)from; leggi_conf(); if (mie) leggi_foto(); if (qua >= quante()) qua = -1;
    if (!avvia()) { say("Il programma delle immagini non parte"); return; }
    if (posa) return;
    gb_cart(WP_DIR, GB_RETE, 1); mo_pulisci(0); if (!mie) mo_avvia();
    elenco_(); if (qua >= 0) { nuova = 0; carica(); }
}
static void esci(int to) { if (to == S_WP) return; sv_via(); g_md = 0; cel_via(); mo_ferma(); if (!posa) { ferma(); mo_pulisci(0); } }                 // se sta scrivendo lo sfondo lo si lascia finire: chiude impostato()
static int indietro(void) { if (qua < 0) { if (mie || film < 0) return 0; sv_scatta(-1, 0, TOPH); film = -1; mo_pulisci(""); elenco_(); return 1; } if (!posa) { pag[dove()] = qua / 12; chiudi(); } return 1; }
static void girato(void) { if (!ph_pid) return; sv_via(); g_md = 0; elenco_(); if (qua >= 0 && !pronta) carica(); }
static void finito(int pid)
{
    if (pid && pid == mo_pid) { mo_pid = 0; mo_ferma(); persa = 1; if (attesa) { attesa = 0; rotta = 1; } if (scr == S_WP) inval_all(); return; }
    if (!ph_died(pid)) return;
    ferma(); if (scr != S_WP) return;
    say("Il programma delle immagini si è interrotto"); rotta = qua >= 0; inval_all();
}
static void giro(void)
{
    static long u; int w;
    if (scr == S_WP) { sv_giro(); g_giro(); }
    { int w0 = ph_pw; ph_tick(); if (!w0 && ph_pw) cel_chiedi(); } mo_giro(); if (posa && t_ms - posa_t > 20000) impostato(0);
    if (scr != S_WP || mie || posa || t_ms - u < 3000) return;
    u = t_ms; w = wifi_on();                    // il Wi-Fi e' arrivato o se n'e' andato: si ricomincia; se qualcosa non e' riuscito, ogni tanto si riprova
    if (w != mo_wifi) { mo_ferma(); volte = 0; mo_t = t_ms - 20000; persa |= qua < 0; } else if (!w || t_ms - mo_t < 15000 << volte) return;      // 15 s, 30, 60, 120
    if (qua < 0 ? persa : rotta || attesa) { volte = imin(volte + 1, 3); if (qua < 0) griglia(); else carica(); }
}
static void via_(void) { sv_via(); cel_via(); mo_ferma(); ferma(); mo_pulisci(0); }
static int impegno(void) { return scr == S_WP && (sv_md || g_md) ? 2 : 0; }
static int riapri(int s) { (void)s; go(S_WP); return 1; }
static const struct ap_word parole[] = {{B_WP, "Wallpaper", "sfondo sfondi sfocatura sfocato immagini ghibli totoro ponyo"}, {0}};
APP = {APP_HEAD("wallpaper", "Wallpaper"), .home = B_WP, .ord = 52, .scr = {S_WP}, .words = parole, .ev = {&ph_ev, &mo_ev}, .sym = &ic_wallpaper, .hue = 14, .stop = via_, .reopen = riapri, .leave = esci, .enter = entra,
    .layout = lay, .draw = disegna, .title = titolo, .action = azione, .back = indietro, .touch = tocco, .turned = girato, .tick = giro, .busy = impegno, .reaped = finito};
