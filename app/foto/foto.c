// foto.c - l'app Foto: la griglia e la visione delle immagini in ph_dir, cioe' i Documenti o la cartella di quella aperta da un'altra app.
#include "ipadui.h"
#include "icona.h"
#define FOTOBIN PROG("foto", "foto")
#include "comune/foto.h"
#define PH_MAX 500
static char ph_dir[256] = DOCDIR, ph_n[PH_MAX][100]; static int ph_cnt, ph_page, ph_view = -1, ph_bad, ph_one;      // ph_one: una sola, aperta da un'altra app
static int ph_fr[4];                            // dove sta nella pagina l'immagine aperta (x y w h)
static int ph_slide, ph_seen; static long ph_slide_t;       // presentazione: una foto ogni 4 secondi, un tocco la ferma

static void ph_scan(void)
{
    struct dirent de, *r; DIR *d = opendir(ph_dir); int i;
    ph_cnt = 0; if (!d) return;
    while (ph_cnt < PH_MAX && !readdir_r(d, &de, &r) && r) {
        if (!is_img(de.d_name) || strlen(de.d_name) >= sizeof ph_n[0]) continue;
        for (i = ph_cnt++; i > 0 && strcmp(ph_n[i-1], de.d_name) > 0; i--) memcpy(ph_n[i], ph_n[i-1], sizeof ph_n[0]);
        strcpy(ph_n[i], de.d_name);
    }
    closedir(d);
}
static void ph_path(char *o, int n) { snprintf(o, n, "%s/%s", ph_dir, ph_n[ph_view]); }
static void ph_grid(void)                       // chiede le miniature della pagina
{
    static char c[5000]; int i, n, x, y;
    ph_page = imax(0, imin(ph_page, (ph_cnt - 1) / 12)); n = snprintf(c, sizeof c, "C %d %d\n", W, PG_H);
    for (i = 0; i < 12 && ph_page * 12 + i < ph_cnt; i++) { ph_cell(i, &x, &y); n += snprintf(c + n, 400, "M %d %d 242 208 %s/%s\n", x, y, ph_dir, ph_n[ph_page * 12 + i]); }
    ph_cmd(c); inval_all();
}
static void ph_show(int i) { char c[400]; ph_view = i; ph_bad = 0; ph_fr[2] = 0; zm_reset(); snprintf(c, sizeof c, "V %s/%s\n", ph_dir, ph_n[i]); ph_cmd(c); inval_all(); }
static void ph_off(void) { ph_close(); zm_free(); ph_slide = 0; }
static void ph_open(const char *name, int one)  // name = 0: griglia
{
    int i;
    ph_scan(); ph_view = -1; ph_one = one; if (scr == S_PHOTO) ph_off(); go(S_PHOTO);
    if (!ph_start()) { say("Il lettore delle foto non è disponibile"); return; }
    { char c[32]; snprintf(c, sizeof c, "C %d %d\n", W, PG_H); ph_cmd(c); }     // misura della pagina
    if (name) for (i = 0; i < ph_cnt; i++) if (!strcmp(ph_n[i], name)) { ph_page = i / 12; ph_show(i); return; }
    ph_grid();
}
static int ph_file(const char *path, int from)  // da File, Posta o Internet
{
    const char *n = base(path); char t[100];
    if (!is_img(n) || strlen(n) >= sizeof t) return 0;
    if (from == S_FILE) {
        if (in_docs(path)) { if (is_ext(n, ".png") && d_open(path)) return 1; }          // un disegno: si continua li'
        else if (!in_dir(path, ARCDIR)) { say("Copiala nei Documenti per vederla in Foto"); return 1; }
    }
    strlcpy(ph_dir, path, imin(sizeof ph_dir, n - path)); strcpy(t, n); ph_open(t, 1); return 1;
}
static int ph_reopen(int s) { char t[100]; if (ph_view < 0 || ph_view >= ph_cnt) return 0; strcpy(t, ph_n[ph_view]); ph_open(t, ph_one); return 1; }
static int ph_zoom(int x)                       // prima di un gesto che ingrandisce
{
    char p[400];
    if (ph_view < 0 || ph_view >= ph_cnt || ph_bad || !ph_px || ph_pw != W || ph_fr[2] < 1) return 0;
    ph_path(p, sizeof p); zm_begin(ph_px + PG_AREA, W, ph_fr[0], ph_fr[1], ph_fr[2], ph_fr[3], p, RUNDIR "/foto.fb.z", ph_in); return 1;
}
static void ph_turned(void) { if (!ph_pid) return; ph_grid(); if (ph_view >= 0) ph_show(ph_view); }
static void ph_reaped(int pid) { if (!ph_died(pid)) return; ph_slide = 0; if (scr == S_PHOTO) { zm_free(); say("Il lettore delle foto si è interrotto"); inval_all(); } }
static void ph_got(int c, const int *v)
{
    if (c == 'H') { zm_big(v[0], v[1], v[2]); return; }
    if (v[0] != (ph_view >= 0)) return;
    if (c == 'F' && v[0]) memcpy(ph_fr, v + 1, sizeof ph_fr);
    if (c == 'D') inval(v[1], TOPH + v[2], v[3], v[4]);
    if (c == 'E' && v[0]) { ph_bad = 1; inval_all(); }
}
static void ph_run(void)
{
    ph_tick(); if (ph_slide && seen != ph_seen) ph_slide = 0;
    if (ph_slide && ph_view >= 0 && ph_cnt > 1 && t_ms - ph_slide_t >= 4000) { ph_slide_t = t_ms; ph_show((ph_view + 1) % ph_cnt); }
}
static void ph_layout(void)
{
    int i, x, y, np_ = (ph_cnt + 11) / 12;
    if (ph_view < 0) {
        for (i = 0; i < 12 && ph_page * 12 + i < ph_cnt; i++) { ph_cell(i, &x, &y); add(B_ROW + i, x, TOPH + y, 242, 208, ST_ROW, 0); }
        nav(B_PHSHOW, 420, 170, ph_cnt > 1 ? ST_TXT : ST_DIS, SY_slideshow " Presentazione");
        nav(B_PHP, 640, 184, ph_page > 0 ? ST_TXT : ST_DIS, SY_chevron_left " Pagina"); nav(B_PHN, 832, 184, ph_page + 1 < np_ ? ST_TXT : ST_DIS, "Pagina " SY_chevron_right);
    } else {
        nav(B_PHWALL, 296, 112, ph_bad ? ST_DIS : ST_TXT, SY_wallpaper " Sfondo");
        nav(B_PHDEL, 420, po_ready() ? 100 : 150, strcmp(ph_dir, DOCDIR) ? ST_DIS : ST_RED, SY_delete " Elimina");
        if (po_ready()) nav(B_PHSEND, 528, 104, ph_bad ? ST_DIS : ST_TXT, SY_send " Invia");
        nav(B_PHP, 640, 184, ph_view > 0 ? ST_TXT : ST_DIS, SY_chevron_left " Precedente"); nav(B_PHN, 832, 184, ph_view + 1 < ph_cnt ? ST_TXT : ST_DIS, "Successiva " SY_chevron_right);
    }
}
static int ph_dark(void) { return scr == S_PHOTO && ph_view >= 0; }      // una foto intera sta sempre sul nero
static void ph_draw(void)
{
    int x, i, y;
    if (ph_view >= 0 && zm.z > 256 && ph_px && ph_pw == W) { zm_draw(0, 0); return; }
    if (ph_view >= 0) { fill(0, TOPH, W, PG_H, 0); ph_put(1); if (ph_bad) empty(TOPH + PG_H / 2 - 90, SY_broken_image, "Questa immagine non si può aprire", 0); return; }
    if (!ph_cnt) { empty(TOPH + PG_H / 2 - 110, SY_photo_library, "Nessuna foto", "Dal PC: python3 sorgenti/foto/invia.py immagini..."); return; }
    for (i = 0; i < 12 && ph_page * 12 + i < ph_cnt; i++) { ph_cell(i, &x, &y); rrect(x, TOPH + y, 242, 208, 16, C(BOX_HIGH), 256); }
    ph_put(0);
    for (i = 0; i < 12 && ph_page * 12 + i < ph_cnt; i++) { ph_cell(i, &x, &y); frame(x, TOPH + y, 242, 208, 16, C(SURFACE)); veil(B_ROW + i, x, TOPH + y, 242, 208, 16); }
}
static const char *ph_title(char *b, int n)
{
    if (ph_view >= 0 && ph_view < ph_cnt) { char t[44]; strlcpy(t, ph_n[ph_view], 28); snprintf(b, n, "%s (%d di %d)", t, ph_view + 1, ph_cnt); } else snprintf(b, n, "Foto (%d)", ph_cnt);
    return b;
}
static void ph_step(int d)
{
    if (ph_view >= 0) { if (ph_view + d >= 0 && ph_view + d < ph_cnt) ph_show(ph_view + d); }
    else if (ph_page + d >= 0 && (ph_page + d) * 12 < ph_cnt) { ph_page += d; ph_grid(); }
}
static int ph_touch(int ev, int x, int y) { if (ev != T_SWIPE || iabs(x) <= 90) return 0; ph_step(x < 0 ? 1 : -1); return 1; }
static int ph_back(void)
{
    int p = ph_view / 12;
    if (ph_view < 0 || ph_one) return 0;
    ph_view = -1; zm_reset(); if (p != ph_page) { ph_page = p; ph_grid(); } inval_all(); return 1;
}
static int ph_action(int id)
{
    char p[400]; int on = ph_view >= 0 && ph_view < ph_cnt;
    if (scr == S_PHOTO && id >= B_ROW) { if (ph_page * 12 + id - B_ROW < ph_cnt) ph_show(ph_page * 12 + id - B_ROW); return 1; }
    switch (id) {
    case B_PHSHOW: if (ph_cnt > 1) { ph_show(ph_page * 12 < ph_cnt ? ph_page * 12 : 0); ph_slide = 1; ph_seen = seen; ph_slide_t = t_ms; say("Presentazione: tocca per fermarla"); } break;
    case B_PHWALL: if (on) { ph_path(p, sizeof p); sf_set(p); } break;
    case B_PHOTO: ph_page = 0; strlcpy(ph_dir, DOCDIR, sizeof ph_dir); ph_open(0, 0); break;
    case B_PHSEND: if (on) { ph_path(p, sizeof p); cp_new(4, p); } break;
    case B_PHP: case B_PHN: if (scr != S_PHOTO) return 0; ph_step(id == B_PHN ? 1 : -1); break;
    case B_PHDEL: if (on) { ask(id, "Eliminare questa foto?", "Non si può recuperare.", "Elimina", 1); strlcpy(dlg.l2, ph_n[ph_view], 60); } break;
    default: return 0;
    }
    return 1;
}
static int ph_confirm(int act)
{
    char p[400]; int bad, v = ph_view;
    if (act != B_PHDEL) return 0;
    if (v < 0 || v >= ph_cnt || strcmp(ph_dir, DOCDIR)) return 1;
    ph_path(p, sizeof p); bad = unlink(p); d_gone(p);
    ph_scan(); ph_view = -1; ph_page = v / 12; ph_grid(); if (ph_cnt) ph_show(imin(v, ph_cnt - 1)); else ph_one = 0;
    say(bad ? "Eliminazione non riuscita" : "Foto eliminata"); return 1;
}
static void ph_leave(int to) { if (to != S_PHOTO) ph_off(); }
static void ph_sleep(int on) { if (on == 1) ph_slide = 0; }
static int ph_busy(void) { return ph_slide != 0; }
static const struct ap_word ph_words[] = {{B_PHOTO, "Foto", "immagini galleria sfondo presentazione"}, {0}};
APP = {APP_HEAD("foto", "Foto"), .flags = APP_TAP2, .dark = ph_dark, .home = B_PHOTO, .ord = 50, .scr = {S_PHOTO}, .words = ph_words, .ev = {&ph_ev}, .sym = &ic_imagesmode, .hue = 21, .stop = ph_close, .reopen = ph_reopen, .leave = ph_leave,
    .layout = ph_layout, .draw = ph_draw, .title = ph_title, .action = ph_action, .confirm = ph_confirm, .back = ph_back, .touch = ph_touch, .zoom = ph_zoom, .turned = ph_turned, .tick = ph_run, .reaped = ph_reaped,
    .busy = ph_busy, .open = ph_file, .sleep = ph_sleep};
