// video.c - l'app Video: i file .ipv dell'archivio e dei Documenti (li prepara archivio.py), ognuno con un'immagine e la durata. Le immagini
// le fa il programma delle foto; toccandone uno si guarda (comune/lettore.h).
#include "ipadui.h"
#include "icona.h"
#define FOTOBIN PROG("video", "foto")
#define VIDEOBIN PROG("video", "video")
#define V_SCR S_FILM
#define V_LOCAL 1
#include "comune/foto.h"
#include "comune/lettore.h"
#define VD_MAX 120
static char vd_path[VD_MAX][200]; static int vd_sec[VD_MAX], vd_n, vd_page, vd_in;       // vd_in: quello aperto viene dall'elenco
static void vd_name(char *o, int n, const char *p) { char *e; strlcpy(o, base(p), n); if ((e = strrchr(o, '.')) && e > o) *e = 0; }
static const char *v_name(char *b, int n) { vd_name(b, n, v_id); return b; }
static void vd_walk(const char *dir, int depth)
{
    struct dirent de, *r; DIR *d = opendir(dir); char p[200]; struct stat st; int i, fd;
    if (!d) return;
    while (vd_n < VD_MAX && !readdir_r(d, &de, &r) && r) {
        struct { char m[4]; unsigned short w, h; unsigned fps, n; } t;
        if (de.d_name[0] == '.' || !strcmp(de.d_name, "lost+found") || snprintf(p, sizeof p, "%s/%s", dir, de.d_name) >= (int)sizeof p || stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 4) vd_walk(p, depth + 1); continue; }
        if (!ends(de.d_name, ".ipv") || (fd = open(p, O_RDONLY | O_CLOEXEC)) < 0) continue;
        i = read(fd, &t, sizeof t); close(fd);
        if (i != sizeof t || memcmp(t.m, "IPV1", 4) || !t.fps) continue;
        for (i = vd_n++; i > 0 && strcmp(base(vd_path[i-1]), de.d_name) > 0; i--) { memcpy(vd_path[i], vd_path[i-1], sizeof vd_path[0]); vd_sec[i] = vd_sec[i-1]; }
        strcpy(vd_path[i], p); vd_sec[i] = t.n / t.fps;
    }
    closedir(d);
}
static void vd_scan(void) { vd_n = 0; vd_walk(ARCDIR, 0); vd_walk(DOCDIR, 0); }
static void vd_grid(void)                       // chiede le immagini della pagina
{
    static char c[5000]; int i, n, x, y;
    vd_page = imax(0, imin(vd_page, (vd_n - 1) / 12)); n = snprintf(c, sizeof c, "C %d %d\n", W, PG_H);
    for (i = 0; i < 12 && vd_page * 12 + i < vd_n; i++) { ph_cell(i, &x, &y); n += snprintf(c + n, 400, "M %d %d 242 150 %s\n", x, y, vd_path[vd_page * 12 + i]); }
    ph_cmd(c); inval_all();
}
static void ph_got(int c, const int *v) { if (c == 'D' && !v[0]) inval(v[1], TOPH + v[2], v[3], v[4]); }
static void vd_enter(int from)
{
    if (scr != S_VIDEOS) return;
    vd_scan(); if (ph_start()) vd_grid(); else say("Senza anteprime: il lettore delle immagini non parte");
}
static void vd_leave(int to) { if (scr == S_FILM && to != S_FILM) v_stop(); if (scr == S_VIDEOS && to != S_VIDEOS) ph_close(); }
static void vd_layout(void)
{
    int i, x, y, np_ = (vd_n + 11) / 12;
    if (scr == S_FILM) { v_layout(); return; }
    for (i = 0; i < 12 && vd_page * 12 + i < vd_n; i++) { ph_cell(i, &x, &y); add(B_ROW + i, x, TOPH + y, 242, 208, ST_ROW, 0); }
    if (np_ > 1) { nav(B_PHP, 640, 184, vd_page > 0 ? ST_TXT : ST_DIS, SY_chevron_left " Pagina"); nav(B_PHN, 832, 184, vd_page + 1 < np_ ? ST_TXT : ST_DIS, "Pagina " SY_chevron_right); }
}
static int vd_dark(void) { return scr == S_FILM; }
static void vd_draw(void)
{
    int x, cy, i, k, s; char b[32], t[200];
    if (scr == S_FILM) { v_draw(); return; }
    if (!vd_n) { empty(TOPH + PG_H / 2 - 110, SY_movie, "Nessun video", "Dal PC: python3 -I archivio.py CARTELLA"); return; }
    for (i = 0; i < 12 && vd_page * 12 + i < vd_n; i++) {
        ph_cell(i, &x, &cy); card(x, TOPH + cy, 242, 208); rrect(x, TOPH + cy, 242, 150, 16, C(BOX_HIGH), 256); fill(x, TOPH + cy + 130, 242, 20, C(BOX_HIGH)); sym(x + 109, TOPH + cy + 63, SY_movie, C(ON_SURFACE_VAR));     // se manca l'immagine
    }
    ph_put(0);
    for (i = 0; i < 12 && vd_page * 12 + i < vd_n; i++) {
        k = vd_page * 12 + i; ph_cell(i, &x, &cy); vd_name(t, sizeof t, vd_path[k]);
        s = cy1; cy1 = imin(cy1, TOPH + cy + 75); frame(x, TOPH + cy, 242, 150, 16, C(SURFACE)); cy1 = s;       // tonda solo sopra
        textc(&f_lab, x, TOPH + cy + 153, 242, 28, clip(&f_lab, t, 222), C(ON_SURFACE));
        if (vd_sec[k] >= 3600) snprintf(b, sizeof b, "%d h %d min", vd_sec[k] / 3600, vd_sec[k] / 60 % 60); else mmss(b, sizeof b, vd_sec[k] * 1000);
        textc(&f_small, x, TOPH + cy + 179, 242, 22, b, C(ON_SURFACE_VAR)); veil(B_ROW + i, x, TOPH + cy, 242, 208, 16);
    }
}
static const char *vd_title(char *b, int n) { return scr == S_FILM ? v_name(b, n) : "Video"; }
static int vd_action(int id)
{
    int i = vd_page * 12 + id - B_ROW;
    if (scr == S_VIDEOS && id >= B_ROW) { if (i < vd_n) { v_open(vd_path[i]); vd_in = 1; } return 1; }
    if (v_action(id)) return 1;
    switch (id) {
    case B_VIDEOS: vd_page = 0; go(S_VIDEOS); break;
    case B_PHP: if (scr != S_VIDEOS) return 0; if (vd_page > 0) { vd_page--; vd_grid(); } break;
    case B_PHN: if (scr != S_VIDEOS) return 0; if ((vd_page + 1) * 12 < vd_n) { vd_page++; vd_grid(); } break;
    default: return 0;
    }
    return 1;
}
static int vd_back(void) { if (scr != S_FILM || !vd_in) return 0; go(S_VIDEOS); return 1; }
static int vd_open(const char *path, int from) { if (!is_ext(path, ".ipv")) return 0; v_open(path); vd_in = 0; return 1; }
static void vd_turned(void) { v_turned(); if (ph_pid) vd_grid(); }
static void vd_tick(void) { v_tick(); ph_tick(); }
static void vd_reaped(int pid) { v_reaped(pid); if (ph_died(pid) && scr == S_VIDEOS) { say("Il lettore delle immagini si è interrotto"); inval_all(); } }
static void vd_stop(void) { v_stop(); ph_close(); }
static void vd_find(int load)
{
    char t[200], b[24]; int i, k;
    if (load) { vd_scan(); return; }
    for (i = k = 0; i < vd_n && k < 5; i++) { vd_name(t, sizeof t, vd_path[i]); if (fd_all(t)) { mmss(b, sizeof b, vd_sec[i] * 1000); fd_add("Video", i, t, b); k++; } }
}
static int vd_found(int i) { if (i < 0 || i >= vd_n) return 0; v_open(vd_path[i]); vd_in = 0; return 1; }
static const struct ap_word vd_words[] = {{B_VIDEOS, "Video", "film filmati"}, {0}};
APP = {APP_HEAD("video", "Video"), .dark = vd_dark, .home = B_VIDEOS, .ord = 40, .scr = {S_VIDEOS, S_FILM}, .words = vd_words, .find_ord = 70, .ev = {&v_ev, &ph_ev}, .sym = &ic_movie, .hue = 4, .stop = vd_stop, .leave = vd_leave, .enter = vd_enter,
    .layout = vd_layout, .draw = vd_draw, .title = vd_title, .action = vd_action, .back = vd_back, .touch = v_touch, .turned = vd_turned, .tick = vd_tick, .reaped = vd_reaped, .busy = v_busy, .open = vd_open, .hush = v_hush, .sleep = v_sleep,
    .find = vd_find, .found = vd_found, .row = v_row};
