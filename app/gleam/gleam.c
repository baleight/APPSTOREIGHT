// gleam.c - app Tema Gleam: l'aspetto di GleamOS (colori, accenti, sfondi, vetro) su tutto il sistema. Il sistema lascia che un'app lo vesta: vedi as_tema
// in desktop/tema.h. Gli sfondi li prepara "sfondo" (../../gleam/sfondo.c). Le scelte stanno nei Documenti, in .gleam, insieme allo sfondo che c'era prima.
#include "ipadui.h"
#include "icona.h"
#include "gleam_dati.h"
#include "icone_dati.h"
enum { B_GLEAM = B_APP + 800, B_GLON, B_GLVETRO, B_GLICONE, B_GLMODO, B_GLCOL = B_GLMODO + 3, B_GLSF = B_GLCOL + 7 };
enum { S_GLEAM = S_APP + 76 };
#define GL_SET DOCDIR "/.gleam"
#define GL_DIR APPDIR "/gleam/"
#define GL_MINI RUNDIR "/gleam.mini"
#define GL_SFONDI 4                             // Gleam (chiaro o scuro, come il tema), Aurora, Patagonia, e quello dell'utente
#define GL_W (PORT ? 736 : 624)
#define MW 136                                  // le miniature
#define MH 84
static const char *const gl_sf[GL_SFONDI] = {"Gleam", "Aurora", "Patagonia", "Il mio"}, *const gl_file[4] = {"gleam-chiaro.jpg", "gleam-scuro.jpg", "gleam-aurora.jpg", "gleam-patagonia.jpg"};
static const char *const gl_modo[3] = {SY_light_mode "  Chiaro", SY_dark_mode "  Scuro", SY_routine "  Automatico"};
static int gl_on, gl_col, gl_quale, gl_vetro = 1, gl_vive = 1; static char gl_prima[300];        // gl_prima: lo sfondo da rimettere
static unsigned gl_mini[4][MW * MH]; static char gl_fatta[4]; static int gl_pid, gl_fa;
static const char *gl_path(char *b, int n, int i) { snprintf(b, n, GL_DIR "%s", gl_file[i]); return b; }
static int gl_nostro(const char *p) { return !strncmp(p, GL_DIR, sizeof GL_DIR - 1); }
static void gl_salva(void)
{ char b[360]; int n = snprintf(b, sizeof b, "%d %d %d %d %d\n%s", gl_on, gl_col, gl_quale, gl_vetro, gl_vive, gl_prima); put_file(GL_SET, b, n); }
static void gl_sfondo(void)                     // quello che ci vuole adesso
{
    char b[128];
    if (!gl_on || gl_quale == 3) { if (gl_nostro(sf_path)) { if (gl_prima[0]) sf_usa(gl_prima); else sf_clear(); } return; }
    gl_path(b, sizeof b, gl_quale ? gl_quale + 1 : as_dark);
    if (strcmp(b, sf_path) && exists(b)) { if (!gl_nostro(sf_path)) { strlcpy(gl_prima, sf_path, sizeof gl_prima); gl_salva(); } sf_usa(b); }
}
// Le icone di GleamOS: icone.raw (../../gleam/icone.sh) resta nella cartella dell'app e si legge da li'. La figura e' LATO x LATO e il quadrato ne occupa 91.
#define IG_TOT (IG_N * IG_L * IG_L * 4 + 7 * IG_GW * IG_GH + 10 * IG_CW * IG_CH)
static const unsigned *ig; static unsigned ig_ag[IG_L * IG_L]; static int ig_oggi = -1;
static void ig_apri(void)
{
    int fd = open(GL_DIR "icone.raw", O_RDONLY | O_CLOEXEC); void *p; if (fd < 0) return;
    if (lseek(fd, 0, SEEK_END) == IG_TOT && (p = mmap(0, IG_TOT, PROT_READ, MAP_PRIVATE, fd, 0)) != MAP_FAILED) ig = p;
    close(fd);
}
static void ig_scrivi(const unsigned char *m, int w, int h, int x, int y, unsigned c)      // una maschera sul foglio dell'Agenda
{ int i, j; for (j = 0; j < h; j++) for (i = 0; i < w; i++) if (m[j * w + i]) { unsigned *q = ig_ag + (y + j) * IG_L + x + i; *q = 0xff000000 | mix(*q & 0xffffff, c, m[j * w + i] + (m[j * w + i] >> 7)); } }
static const unsigned *ig_agenda(const unsigned *p)     // col giorno di oggi, dove lo mette GleamOS
{
    int t = today(), y, m, d; const unsigned char *g = (const unsigned char *)(ig + IG_N * IG_L * IG_L), *c = g + 7 * IG_GW * IG_GH;
    if (t == ig_oggi) return ig_ag;
    ig_oggi = t; memcpy(ig_ag, p, sizeof ig_ag); d_civil(t, &y, &m, &d); ig_scrivi(g + (t + 4) % 7 * IG_GW * IG_GH, IG_GW, IG_GH, (IG_L - IG_GW) / 2, 20, IG_ROSSO);
    if (d > 9) { ig_scrivi(c + d / 10 * IG_CW * IG_CH, IG_CW, IG_CH, IG_L / 2 - IG_CW, 47, IG_NERO); ig_scrivi(c + d % 10 * IG_CW * IG_CH, IG_CW, IG_CH, IG_L / 2, 47, IG_NERO); }
    else ig_scrivi(c + d * IG_CW * IG_CH, IG_CW, IG_CH, (IG_L - IG_CW) / 2, 47, IG_NERO);
    return ig_ag;
}
static inline void ig_punto(unsigned *q, unsigned e, int down)         // e: ARGB con l'alfa gia' moltiplicata
{
    unsigned a = 255 - (e >> 24), d; if (a == 255) return;
    if (down) e = (e & 0x00fcfcfc) / 4 * 3;
    if (a) { a += a >> 7; d = *q; e = (e & 0xffffff) + (((d & 0x00ff00ff) * a >> 8 & 0x00ff00ff) | ((d & 0xff00) * a >> 8 & 0xff00)); }
    *q = e & 0xffffff;
}
static int ig_disegna(const struct icon *ic, int hue, const char *name, int x, int y, int s, int down)
{
    int n = 0, l = (s * IG_L + 45) / 91, i, j, u, v, k = (s * ICON + 46) / 92; const unsigned *p; unsigned c; static unsigned inv[26]; if (!inv[1]) for (i = 1; i < 26; i++) inv[i] = 65536 / i + 1;
    while (n < IG_N - 1 && strcmp(name, ig_nomi[n])) n++;       // chi non c'e' ha la piastra, col suo simbolo
    p = ig + n * IG_L * IG_L; if (!strcmp(ig_nomi[n], "Agenda")) p = ig_agenda(p);
    if (l > IG_L - 3 && l < IG_L + 3) l = IG_L;
    x -= (l - s) / 2; y -= (l - s) / 2;
    for (j = imax(0, cy0 - y); j < l && y + j < cy1; j++) {     // questo processore non ha la divisione: qui se ne fanno poche
        unsigned *q = bb + (y + j) * W + x; const unsigned *f = p + j * IG_L; int i1 = imin(l, cx1 - x); i = imax(0, cx0 - x);
        if (l == IG_L) { for (; i < i1; i++) ig_punto(q + i, f[i], down); continue; }
        int v0 = j * IG_L / l, v1 = imax(v0 + 1, (j + 1) * IG_L / l), z = (IG_L << 16) / l;
        for (; i < i1; i++) {
            int u0 = i * z >> 16, u1 = imax(u0 + 1, (i + 1) * z >> 16); unsigned a = 0, r = 0, g = 0, b = 0, t = (u1 - u0) * (v1 - v0);
            if (t == 1) { ig_punto(q + i, p[v0 * IG_L + u0], down); continue; }
            for (v = v0; v < v1; v++) for (u = u0; u < u1; u++) { unsigned e = p[v * IG_L + u]; a += e >> 24; r += e >> 16 & 255; g += e >> 8 & 255; b += e & 255; }
            t = t < 26 ? inv[t] : 65536 / t; ig_punto(q + i, (a * t >> 16) << 24 | (r * t >> 16) << 16 | (g * t >> 16) << 8 | b * t >> 16, down);
        }
    }
    if (n < IG_N - 1) return 1;
    x += (l - s) / 2; y += (l - s) / 2; c = gl_icone[hue % AS_HUES][0][0];
    if (ic) mask_at(ic->px, ICON, x + (s - k) / 2, y + (s - k) / 2, k, c); else { char b[8]; const char *e = name; utf8(&e); strlcpy(b, name, e - name + 1); textc(&f_big, x, y, s, s, b, c); }
    return 1;
}
static void gl_metti(void)
{
    as_tema[0] = gl_on ? gl_ruoli[gl_col][0] : 0; as_tema[1] = gl_on ? gl_ruoli[gl_col][1] : 0; as_tile = gl_on && gl_vive ? gl_icone : 0; as_figura = gl_on && gl_vive && ig ? ig_disegna : 0;
    as_vetro = gl_on && gl_vetro; as_nome = gl_on ? "Gleam" : 0; as_pick(); inval_all();
}
static void gl_cambia(void) { gl_metti(); gl_sfondo(); gl_salva(); }
int te_via(void) { if (!gl_on) return 0; gl_on = 0; gl_cambia(); return 1; }

static void gl_miniature(void)                  // una alla volta, la prima volta che si apre
{
    static char cmd[] = "sfondo", w[8], h[8], f[128]; static char *av[] = {(char *)GL_DIR "sfondo", cmd, w, h, (char *)GL_MINI, f, 0};
    if (gl_pid || scr != S_GLEAM) return;
    for (gl_fa = 0; gl_fa < 4 && gl_fatta[gl_fa]; gl_fa++) ;
    if (gl_fa == 4 || !exists(av[0])) return;
    snprintf(w, sizeof w, "%d", MW); snprintf(h, sizeof h, "%d", MH); gl_path(f, sizeof f, gl_fa); unlink(GL_MINI);
    gb_file(GB_LETTURA, GL_MINI, 0); sp_gabbia = GB_LETTURA; gl_pid = run_bg(av, 0); sp_gabbia = 0; if (gl_pid <= 0) { gl_pid = 0; gl_fatta[gl_fa] = 2; }
}
static void gl_finito(int pid)
{
    int fd; if (!pid || pid != gl_pid) return;
    gl_pid = 0; gl_fatta[gl_fa] = 2;            // se non va non si riprova: resta il riquadro vuoto
    if ((fd = open(GL_MINI, O_RDONLY | O_CLOEXEC)) >= 0) { if (read(fd, gl_mini[gl_fa], sizeof gl_mini[0]) == (int)sizeof gl_mini[0]) gl_fatta[gl_fa] = 1; close(fd); }
    unlink(GL_MINI); if (scr == S_GLEAM) inval_all(); gl_miniature();
}
static int gl_cx(int i) { return 32 + i * (GL_W - 32) / GL_SFONDI + ((GL_W - 32) / GL_SFONDI - MW) / 2; }
static void gl_foto(int x, int y, const unsigned *p, int on)            // gli angoli li fa la cornice
{
    int i, j; for (j = imax(0, cy0 - y); j < MH && y + j < cy1; j++) for (i = imax(0, cx0 - x); i < MW && x + i < cx1; i++) {
        int u = imin(i, MW - 1 - i), v = imin(j, MH - 1 - j), a = 12 - u, b = 12 - v, d = a > 0 && b > 0 ? a * a + b * b : 0;
        if (d < 145) { unsigned *q = bb + (y + j) * W + x + i; *q = d > 120 ? mix(*q, p[j * MW + i] & 0xffffff, (145 - d) * 10) : p[j * MW + i] & 0xffffff; } }
    if (on) edge(x - 4, y - 4, MW + 8, MH + 8, 16, 3, C(ACCENT));
}
static void gl_bottoni(void)
{
    int i, w = GL_W - 32;
    add(B_GLON, 16, 48, GL_W, 88, ST_ROW, 0);
    for (i = 0; i < 3; i++) add(B_GLMODO + i, 32 + i * w / 3, 188, (i + 1) * w / 3 - i * w / 3, 48, ST_ROW, 0);
    for (i = 0; i < 7; i++) add(B_GLCOL + i, 32 + i * (w / 7), 284, w / 7, 80, ST_ROW, 0);
    for (i = 0; i < GL_SFONDI; i++) add(B_GLSF + i, gl_cx(i) - 6, 410, MW + 12, MH + 36, ST_ROW, 0);
    add(B_GLVETRO, 16, 552, GL_W, 72, ST_ROW, 0); add(B_GLICONE, 16, 624, GL_W, 72, ST_ROW, 0);
}
static void gl_riga(int id, int y, int h, const char *s, const char *t, const char *u, int on)
{
    if (down_on(id)) rrect(16, y, GL_W, h, 16, C(ON_SURFACE), 24);
    badge(32, y + (h - 40) / 2, s, C(PRIMARY_BOX), C(ON_PRIMARY_BOX)); text(&f_title, 88, y + h / 2 - 25, t, C(ON_SURFACE)); text(&f_small, 88, y + h / 2 + 3, u, C(ON_SURFACE_VAR)); lever(GL_W - 52, y + (h - 32) / 2, on, 0);
}
static void gl_disegna(void)
{
    int i, x, w = GL_W, c = (w - 32) / 7, s = sf_path[0] != 0; const unsigned *o = as_c, (*t)[2][2] = as_tile; int (*f)(const struct icon *, int, const char *, int, int, int, int) = as_figura;
    card(16, 48, w, 88); gl_riga(B_GLON, 48, 88, SY_palette, "Tema Gleam", "I colori, gli sfondi e il vetro di GleamOS, dappertutto", gl_on);
    card(16, 148, w, 100); text(&f_title, 32, 158, "Chiaro o scuro", C(ON_SURFACE)); for (i = 0; i < 3; i++) seg(B_GLMODO + i, i, 3, as_mode == i, gl_modo[i]);
    card(16, 260, w, 112); text(&f_small, 32, 266, "Accento", C(ON_SURFACE_VAR));
    for (i = 0; i < 7; i++) {
        const unsigned *r = gl_ruoli[i][as_dark]; x = 32 + i * c + (c - 44) / 2;
        if (gl_col == i || down_on(B_GLCOL + i)) edge(x - 4, 288, 52, 52, 26, 3, gl_col == i ? C(ON_SURFACE) : C(OUTLINE_VAR));
        rrect(x, 292, 44, 44, 22, r[C_PRIMARY], 256); if (gl_col == i) sym(x + 10, 302, SY_check, r[C_ON_PRIMARY]);
        textc(&f_small, 32 + i * c, 344, c, 22, gl_nomi[i], C(ON_SURFACE_VAR));
    }
    card(16, 384, w, 156); text(&f_small, 32, 390, "Sfondo", C(ON_SURFACE_VAR));
    for (i = 0; i < GL_SFONDI; i++) {
        int m = i ? i + 1 : as_dark, on = gl_quale == i; x = gl_cx(i);
        if (i < 3 && gl_fatta[m] == 1) gl_foto(x, 416, gl_mini[m], on);
        else { rrect(x, 416, MW, MH, 12, C(BOX_HIGH), 256); sym(x + MW / 2 - 12, 416 + MH / 2 - 12, i == 3 && !gl_prima[0] && (!s || gl_nostro(sf_path)) ? SY_close : SY_image, C(ON_SURFACE_VAR)); if (on) edge(x - 4, 412, MW + 8, MH + 8, 16, 3, C(ACCENT)); }
        if (down_on(B_GLSF + i)) rrect(x, 416, MW, MH, 12, C(ON_SURFACE), 40);
        textc(&f_small, x, 506, MW, 22, i == 3 && !gl_prima[0] && (!s || gl_nostro(sf_path)) ? "Nessuno" : gl_sf[i], on ? C(ACCENT) : C(ON_SURFACE_VAR));
    }
    card(16, 552, w, 144); gl_riga(B_GLVETRO, 552, 72, SY_adjust, "Pannelli di vetro", "Sulla Home, sul blocco e nel centro di controllo", gl_vetro); line(88, 624, w - 88);
    gl_riga(B_GLICONE, 624, 72, SY_apps, "Icone di GleamOS", "Le sue, al posto di quelle dell'iPad", gl_vive);
    // l'anteprima ha i colori di Gleam anche quando e' spento
    if (!PORT) { card(656, 48, 352, 648); text(&f_title, 672, 60, "Anteprima", C(ON_SURFACE)); }
    as_c = gl_ruoli[gl_col][as_dk]; as_tile = gl_vive ? gl_icone : 0; as_figura = gl_vive && ig ? ig_disegna : 0; if (PORT) ax_sample(16, 712, w, 244); else ax_sample(672, 96, 320, 584);
    as_c = o; as_tile = t; as_figura = f;
}
static int gl_azione(int id)
{
    if (id == B_GLEAM) { go(S_GLEAM); return 1; }
    if (id == B_GLON) { gl_on = !gl_on; say(gl_on ? "Tema Gleam acceso" : "Aspetto di prima"); }
    else if (id == B_GLVETRO) gl_vetro = !gl_vetro;
    else if (id == B_GLICONE) gl_vive = !gl_vive;
    else if (id >= B_GLMODO && id < B_GLMODO + 3) { as_mode = id - B_GLMODO; as_pick(); save_conf(); }
    else if (id >= B_GLCOL && id < B_GLCOL + 7) gl_col = id - B_GLCOL;
    else if (id >= B_GLSF && id < B_GLSF + GL_SFONDI) { gl_quale = id - B_GLSF; if (!gl_on) say("Si vede accendendo il tema"); }
    else return 0;
    gl_cambia(); return 1;
}
static void gl_entra(int from) { (void)from; gl_miniature(); }
static void gl_avvio(void)
{
    char b[400], *p; const char *q; int v[5] = {0, 0, 0, 1, 1}, i; ig_apri();
    if (rdfile(GL_SET, b, sizeof b)) {
        if ((p = strchr(b, '\n'))) *p++ = 0;
        for (i = 0, q = b; i < 5 && *q; i++) { v[i] = atoi(q); q = skip(q, 1); }
        gl_on = v[0] == 1; gl_col = v[1] >= 0 && v[1] < 7 ? v[1] : 0; gl_quale = v[2] >= 0 && v[2] < GL_SFONDI ? v[2] : 0; gl_vetro = v[3] != 0; gl_vive = v[4] != 0;
        if (p) { strlcpy(gl_prima, p, sizeof gl_prima); if ((p = strchr(gl_prima, '\n'))) *p = 0; if (gl_nostro(gl_prima)) gl_prima[0] = 0; }
    }
    if (gl_on) { gl_metti(); gl_sfondo(); }
}
static void gl_secondo(void)
{
    if (!gl_on || gl_quale == 3) return;
    if (!gl_nostro(sf_path)) { gl_quale = 3; strlcpy(gl_prima, sf_path, sizeof gl_prima); gl_salva(); if (scr == S_GLEAM) inval_all(); return; }        // l'utente ha scelto una foto, o tolto lo sfondo: resta quello che vuole lui
    gl_sfondo();                                // con "automatico" lo sfondo segue l'ora
}
static void gl_ferma(void)                      // tolta dall'iPad: torna tutto com'era. Aggiornata: ci pensa quella nuova
{
    int on = gl_on; if (gl_pid) kill(gl_pid, SIGKILL);
    gl_on = 0; gl_metti(); if (ig) munmap((void *)ig, IG_TOT); ig = 0; if (on && !exists(GL_DIR "gleam.mod")) { gl_sfondo(); gl_salva(); }
}
static const struct ap_word gl_parole[] = {{B_GLEAM, "Tema Gleam", "tema sfondo colori vetro gleamos aspetto wallpaper", 0}, {0}};
APP = {APP_HEAD("gleam", "Tema Gleam"), .tile = "Gleam", .home = B_GLEAM, .ord = 245, .scr = {S_GLEAM}, .hue = 3, .sym = &ic_auto_awesome, .words = gl_parole, .start = gl_avvio, .stop = gl_ferma, .enter = gl_entra,
       .layout = gl_bottoni, .draw = gl_disegna, .action = gl_azione, .second = gl_secondo, .reaped = gl_finito};
