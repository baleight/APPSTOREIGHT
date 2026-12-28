// mappe.c - app Mappe (OpenStreetMap): si sposta con un dito, si ingrandisce con due o col doppio tocco, cerca i luoghi.
// I riquadri li scarica e li decodifica motore.c, che gira dentro il browser ("nsfb --app mappe"), acceso finche' l'app e'
// aperta; qui stanno quelli a schermo. La posizione e' in pixel del mondo al livello 19: bastano interi, niente seni.
#include "ipadui.h"
#include "icona.h"
#include "comune/gabbia.h"
#define MP_SLOTS 48                             // 12 MB; uno schermo ne usa al massimo 30
#define MP_DIR RUNDIR "/mappa"
#define MP_SAVE DOCDIR "/mappe.txt"
#define MP_WORLD (1 << 27)
#define MP_ZMIN 3
#define MP_ZMAX 19
#define MP_SEA 0xaad3df
static struct { int z, x, y, st; long t; } mp_s[MP_SLOTS];     // st: 0 libero, 1 chiesto, 2 arrivato, 3 non riuscito
static unsigned *mp_px;
static int mp_x = 71769201, mp_y = 49723411, mp_z = 6;          // il centro; la prima volta l'Italia
static int mp_pid, mp_in = -1, mp_ev = -1, mp_edit, mp_il, mp_dirty, mp_mark, mp_mx, mp_my, mp_wifi;
static int mp_drag, mp_moved, mp_sx, mp_sy, mp_x0, mp_y0, mp_vx, mp_vy, mp_lx, mp_ly, mp_tx, mp_ty; static long mp_lt, mp_it, mp_try, mp_tap;
static int mp_pinching, mp_step, mp_d0, mp_pmx, mp_pmy; static long long mp_ax, mp_ay;   // pizzico: passo e punto sotto le dita
static char mp_q[64], mp_place[80];
static void mp_cmd(const char *s) { if (mp_in >= 0) write(mp_in, s, strlen(s)); }
static void mp_redraw(void) { inval(0, TOPH, W, PG_H); }
static void mp_wrap(void) { mp_x &= MP_WORLD - 1; mp_y = imax(0, imin(mp_y, MP_WORLD - 1)); }
static int mp_find(int z, int x, int y)
{ int i; for (i = 0; i < MP_SLOTS; i++) if (mp_s[i].st && mp_s[i].x == x && mp_s[i].y == y && mp_s[i].z == z) return i; return -1; }
static void mp_want(int z, int x, int y)        // chiede il riquadro, se non c'e' gia'
{
    int i = mp_find(z, x, y), j, v = -1; char c[48];
    if (i >= 0) {
        if (mp_s[i].st == 3 && t_ms - mp_s[i].t > 8000) mp_s[i].st = 1; else { if (mp_s[i].st != 3) mp_s[i].t = t_ms; return; }
    } else {                                    // un posto libero, o quello che non serve da piu' tempo
        for (j = 0; j < MP_SLOTS; j++) {
            if (!mp_s[j].st) { v = j; break; }
            if (v < 0 || (mp_s[j].st != 1) > (mp_s[v].st != 1) || ((mp_s[j].st != 1) == (mp_s[v].st != 1) && mp_s[j].t < mp_s[v].t)) v = j;
        }
        mp_s[v].z = z; mp_s[v].x = x; mp_s[v].y = y; mp_s[v].st = 1; mp_s[v].t = t_ms;
    }
    mp_cmd((snprintf(c, sizeof c, "T %d %d %d\n", z, x, y), c));
}
static const unsigned *mp_tile(int z, int x, int y)
{ int i = mp_find(z, x, y); return i >= 0 && mp_s[i].st == 2 && mp_px ? mp_px + i * 65536L : 0; }
// Dove cade l'angolo in alto a sinistra della pagina: pixel del mondo al livello mp_z, con 16 bit di frazione.
static void mp_geom(long long *left, long long *top, int *step)
{
    if (mp_pinching) { *step = mp_step; *left = mp_ax - (long long)mp_pmx * mp_step; *top = mp_ay - (long long)mp_pmy * mp_step; return; }
    *step = 65536; *left = (long long)((mp_x >> (19 - mp_z)) - W / 2) * 65536; *top = (long long)((mp_y >> (19 - mp_z)) - PG_H / 2) * 65536;
}
static void mp_request(void)                    // i riquadri che si vedono, prima quelli al centro
{
    long long l, t; int st, z = mp_z, n = 1 << mp_z, tx, ty, x0, y0, x1, y1, k = 0, i, d, cx, cy, lx[64], ly[64], ld[64];
    mp_geom(&l, &t, &st); x0 = (int)(l >> 16); y0 = (int)(t >> 16);
    x1 = (x0 + W - 1) >> 8; y1 = imin(n - 1, (y0 + PG_H - 1) >> 8); cx = x0 + W / 2; cy = y0 + PG_H / 2; x0 >>= 8; y0 = imax(0, y0 >> 8);
    for (ty = y0; ty <= y1; ty++) for (tx = x0; tx <= x1 && k < 64; tx++) {
        d = iabs(tx * 256 + 128 - cx) + iabs(ty * 256 + 128 - cy);
        for (i = k++; i > 0 && ld[i-1] > d; i--) { lx[i] = lx[i-1]; ly[i] = ly[i-1]; ld[i] = ld[i-1]; }
        lx[i] = tx; ly[i] = ty; ld[i] = d;
    }
    for (i = 0; i < k; i++) mp_want(z, lx[i] & (n - 1), ly[i]);
}
static void mp_forget(void)                     // la vista e' cambiata: quelli ancora in coda non servono
{ int i; mp_cmd("X\n"); for (i = 0; i < MP_SLOTS; i++) if (mp_s[i].st == 1) mp_s[i].st = 0; }
static void mp_changed(void) { mp_forget(); mp_dirty = 1; inval_all(); }
static void mp_zoom(int z, int sx, int sy)      // nuovo livello, tenendo fermo il punto (sx, sy) della pagina
{
    int a, b; z = imax(MP_ZMIN, imin(z, MP_ZMAX));
    if (z == mp_z) return;
    a = mp_x + (sx - W / 2) * (1 << (19 - mp_z)); b = mp_y + (sy - PG_H / 2) * (1 << (19 - mp_z));
    mp_z = z; mp_x = a - (sx - W / 2) * (1 << (19 - z)); mp_y = b - (sy - PG_H / 2) * (1 << (19 - z)); mp_wrap(); mp_changed();
}
static void mp_start(void)
{
    static char px[64]; static char *av[] = {(char *)NSDIR "/nsfb", (char *)"--app", (char *)"mappe", px, (char *)MP_DIR, 0};
    static char *ev[] = {(char *)"PATH=/bin", (char *)"HOME=" RUNDIR, (char *)"GABBIA=browser", 0};
    mp_try = t_ms; mp_wifi = wifi_on();
    if (mp_pid || !exists(av[0])) return;
    strlcpy(px, mp_wifi ? "-" : "http://" PROXY_IP ":3128", sizeof px);
    if (!(mp_pid = spawn(av, ev, RUNDIR "/mappa.log", &mp_in, &mp_ev))) say("Le mappe non partono");
}
static void mp_stop(void)
{
    int i;
    if (mp_pid) KILL(mp_pid, SIGTERM); mp_pid = 0;
    if (mp_in >= 0) close(mp_in); if (mp_ev >= 0) close(mp_ev); mp_in = mp_ev = -1;
    for (i = 0; i < MP_SLOTS; i++) if (mp_s[i].st == 1) mp_s[i].st = 0;
}
static void mp_clean(void)                      // i file non ancora letti
{
    struct dirent de, *r; DIR *d = opendir(MP_DIR); char p[300];
    if (!d) return;
    while (!readdir_r(d, &de, &r) && r) if (de.d_name[0] != '.') { snprintf(p, sizeof p, MP_DIR "/%s", de.d_name); unlink(p); }
    closedir(d);
}
static void mp_close(void)                      // uscendo dall'app: si libera tutto e si ricorda dove si era
{
    char b[48]; int i;
    mp_stop(); mp_clean(); mp_drag = mp_vx = mp_vy = mp_pinching = mp_edit = 0;
    if (mp_px) { my_syscall2(__NR_munmap, mp_px, MP_SLOTS * 65536L * 4); mp_px = 0; }
    for (i = 0; i < MP_SLOTS; i++) mp_s[i].st = 0;
    if (mp_dirty) { mp_dirty = 0; put_file(MP_SAVE, b, snprintf(b, sizeof b, "%d %d %d\n", mp_x, mp_y, mp_z)); }
}
static void mp_open(void)
{
    char b[64]; const char *s = b; long p;
    go(S_MAPS);
    if (rdfile(MP_SAVE, b, sizeof b) > 0) {
        int x = atoi(s), y = atoi(skip(s, 1)), z = atoi(skip(s, 2));
        if (z >= MP_ZMIN && z <= MP_ZMAX && x >= 0 && x < MP_WORLD && y >= 0 && y < MP_WORLD) { mp_x = x; mp_y = y; mp_z = z; }
    }
    if (!exists(NSDIR "/nsfb")) { say("Le mappe hanno bisogno del browser, che non c'è"); return; }
    gb_cart(MP_DIR, GB_RETE, 1); mp_clean();
    p = my_syscall6(__NR_mmap2, 0, MP_SLOTS * 65536L * 4, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if ((unsigned long)p >= (unsigned long)-4095) { say("Memoria insufficiente per le mappe"); return; }
    mp_px = (unsigned *)p; mp_start();
}
static void mp_got(char t, int z, int x, int y)
{
    char p[80]; int i = mp_find(z, x, y), fd, n = 0, r;
    snprintf(p, sizeof p, MP_DIR "/%d_%d_%d", z, x, y);
    if (i >= 0 && mp_s[i].st == 1) {
        mp_s[i].st = 3; mp_s[i].t = t_ms;
        if (t == 't' && mp_px && (fd = open(p, O_RDONLY | O_CLOEXEC)) >= 0) {
            while (n < 262144 && (r = read(fd, (char *)(mp_px + i * 65536L) + n, 262144 - n)) > 0) n += r;
            close(fd); if (n == 262144) mp_s[i].st = 2;
        }
        if (z == mp_z) mp_redraw();
    }
    if (t == 't') unlink(p);
}
static void mp_tick(void)
{
    static char b[1024]; static int n; static long wt; int r; char *s, *e;
    if (mp_ev < 0) n = 0;
    else while ((r = read(mp_ev, b + n, sizeof b - 1 - n)) > 0) {
        n += r; b[n] = 0;
        for (s = b; (e = strchr(s, '\n')); s = e + 1) {
            const char *q = s + 2; *e = 0;
            if (s[0] == 't' || s[0] == 'e') mp_got(s[0], atoi(q), atoi(skip(q, 1)), atoi(skip(q, 2)));
            else if (s[0] == 'g' && scr == S_MAPS) {
                mp_mx = mp_x = atoi(q); mp_my = mp_y = atoi(skip(q, 1)); mp_z = imax(MP_ZMIN, imin(atoi(skip(q, 2)), MP_ZMAX));
                strlcpy(mp_place, skip(q, 3), sizeof mp_place); mp_mark = 1; mp_vx = mp_vy = 0; mp_wrap(); toast_t = t_ms - 100000; mp_changed();
            } else if (s[0] == 'n' && scr == S_MAPS) say(q);
        }
        n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
    }
    if (scr != S_MAPS) return;
    if ((mp_vx || mp_vy) && !mp_drag && t_ms - mp_it >= 16) {             // l'inerzia
        int dt = imin(t_ms - mp_it, 50);
        mp_x -= mp_vx * dt / 1000 * (1 << (19 - mp_z)); mp_y -= mp_vy * dt / 1000 * (1 << (19 - mp_z)); mp_wrap(); mp_it = t_ms;
        mp_vx -= mp_vx * dt / 320; mp_vy -= mp_vy * dt / 320;
        if (iabs(mp_vx) < 70 && iabs(mp_vy) < 70) mp_vx = mp_vy = 0;
        mp_redraw();
    }
    if (mp_px && t_ms - wt > 1000) {            // il Wi-Fi si e' collegato o staccato, o il servizio si e' fermato
        int i; wt = t_ms;
        if (mp_pid && wifi_on() != mp_wifi) { mp_stop(); mp_start(); mp_redraw(); }
        else if (!mp_pid && t_ms - mp_try > 5000) { mp_start(); mp_redraw(); }
        for (i = 0; i < MP_SLOTS; i++) if (mp_s[i].st == 3 && t_ms - mp_s[i].t > 8000) { mp_redraw(); break; }
    }
}
static void mp_reaped(int pid)
{
    int i;
    if (!pid || pid != mp_pid) return;
    mp_pid = 0; mp_try = t_ms; for (i = 0; i < MP_SLOTS; i++) if (mp_s[i].st == 1) mp_s[i].st = 3, mp_s[i].t = t_ms;
    mp_stop(); if (scr == S_MAPS) mp_redraw();
}
// ---------------------------------------------------------- gesti
static void mp_down(int x, int y)
{
    mp_drag = 1; mp_moved = mp_vx || mp_vy; mp_vx = mp_vy = 0;    // un tocco mentre scorre la ferma soltanto
    mp_sx = mp_lx = x; mp_sy = mp_ly = y; mp_x0 = mp_x; mp_y0 = mp_y; mp_lt = t_ms;
}
static void mp_move(int x, int y)
{
    int dt = t_ms - mp_lt;
    if (!mp_moved && iabs(x - mp_sx) < 10 && iabs(y - mp_sy) < 10) return;
    mp_moved = 1; mp_x = mp_x0 - (x - mp_sx) * (1 << (19 - mp_z)); mp_y = mp_y0 - (y - mp_sy) * (1 << (19 - mp_z)); mp_wrap(); mp_dirty = 1;
    if (dt > 0) { mp_vx = (mp_vx + (x - mp_lx) * 1000 / dt) / 2; mp_vy = (mp_vy + (y - mp_ly) * 1000 / dt) / 2; mp_lx = x; mp_ly = y; mp_lt = t_ms; }
    mp_redraw();
}
static void mp_up(int cancel)
{
    mp_drag = 0;
    if (cancel || (mp_moved && t_ms - mp_lt > 90)) mp_vx = mp_vy = 0;
    mp_it = t_ms;
    if (cancel || mp_moved) return;
    if (mp_tap && t_ms - mp_tap < 450 && iabs(mp_sx - mp_tx) < 60 && iabs(mp_sy - mp_ty) < 60) { mp_tap = 0; mp_zoom(mp_z + 1, mp_sx, mp_sy - TOPH); }     // doppio tocco
    else { mp_tap = t_ms; mp_tx = mp_sx; mp_ty = mp_sy; }
}
static int mp_dist(int x1, int y1, int x2, int y2) { return imax(24, isqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1))); }
static int mp_pinch_start(int x1, int y1, int x2, int y2)
{
    long long l, t; int st;
    if (!mp_px) return 0;
    mp_vx = mp_vy = mp_drag = 0; mp_geom(&l, &t, &st);
    mp_pmx = (x1 + x2) / 2; mp_pmy = (y1 + y2) / 2 - TOPH; mp_d0 = mp_dist(x1, y1, x2, y2);
    mp_ax = l + (long long)mp_pmx * st; mp_ay = t + (long long)mp_pmy * st; mp_step = 65536; mp_pinching = 1; return 1;
}
static void mp_pinch(int x1, int y1, int x2, int y2)
{
    int s = imax(16384, imin(65536 * mp_d0 / mp_dist(x1, y1, x2, y2), 262144)), mx = (x1 + x2) / 2, my = (y1 + y2) / 2 - TOPH;
    if (s == mp_step && mx == mp_pmx && my == mp_pmy) return;
    mp_step = s; mp_pmx = mx; mp_pmy = my; mp_redraw();
}
static void mp_pinch_end(void)                 // il livello piu' vicino a quello scelto con le dita
{
    int z = mp_z, s = mp_step, a, b;
    if (!mp_pinching) return;
    while (s < 46341 && z < MP_ZMAX) { s *= 2; z++; }
    while (s > 92682 && z > MP_ZMIN) { s /= 2; z--; }
    a = (int)(mp_ax >> 16) * (1 << (19 - mp_z)); b = (int)(mp_ay >> 16) * (1 << (19 - mp_z));
    mp_x = a - (mp_pmx - W / 2) * (1 << (19 - z)); mp_y = b - (mp_pmy - PG_H / 2) * (1 << (19 - z)); mp_z = z; mp_wrap();
    mp_pinching = 0; mp_changed();
}
// ---------------------------------------------------------- disegno. La cartina e' chiara con qualunque tema: quello che ci sta sopra usa la tavolozza chiara
#define ML(ruolo) as_roles[as_hue][0][C_##ruolo]
static unsigned mp_blank(int x, int y) { return !(x & 255) || !(y & 255) ? C(OUTLINE_VAR) : C(BOX_HIGH); }        // dove manca il riquadro
static void mp_map(void)
{
    long long l, t; int st, z = mp_z, size = 256 << mp_z, m = (1 << mp_z) - 1, y, x;
    mp_geom(&l, &t, &st);
    for (y = cy0; y < cy1; y++) {
        unsigned *d = bb + y * W; long long f = l + (long long)cx0 * st; const unsigned *tp = 0;
        int wy = (int)((t + (long long)(y - TOPH) * st) >> 16), ty = wy >> 8, r = wy & 255, last = 0x7fffffff;
        if (wy < 0 || wy >= size) { for (x = cx0; x < cx1; x++) d[x] = MP_SEA; continue; }
        if (st == 65536) {                      // il caso normale: pezzi di riga copiati interi
            int wx = (int)(f >> 16), n, k;
            for (x = cx0; x < cx1; x += n, wx += n) {
                n = imin(256 - (wx & 255), cx1 - x); tp = mp_tile(z, (wx >> 8) & m, ty);
                if (tp) cpy32(d + x, tp + r * 256 + (wx & 255), n); else for (k = 0; k < n; k++) d[x + k] = mp_blank(wx + k, wy);
            }
        } else for (x = cx0; x < cx1; x++, f += st) {
            int wx = (int)(f >> 16);
            if ((wx >> 8) != last) { last = wx >> 8; tp = mp_tile(z, last & m, ty); }
            d[x] = tp ? tp[r * 256 + (wx & 255)] : mp_blank(wx, wy);
        }
    }
}
static void mp_pin(void)
{
    long long l, t; int st, x, y, i, size = 256 << mp_z;
    mp_geom(&l, &t, &st);
    x = (mp_mx >> (19 - mp_z)) - (int)(l >> 16); y = (mp_my >> (19 - mp_z)) - (int)(t >> 16);       // in pixel della mappa
    if (x < -40 && st == 65536) x += size;
    if (iabs(x) > 8192 || iabs(y) > 8192) return;
    x = x * 4096 / (st >> 4); y = TOPH + y * 4096 / (st >> 4);                                       // in pixel dello schermo
    if (x < -20 || x > W + 20 || y < TOPH || y > NAVY + 36) return;
    fill_a(x - 7, y - 2, 14, 4, 0, 80);
    for (i = 0; i < 18; i++) fill(x - i * 10 / 17, y - i, 2 * (i * 10 / 17) + 1, 1, ML(ERROR));
    disk(x, y - 24, 13, ML(ERROR)); disk(x, y - 24, 5, ML(ON_ERROR));
}
static void mp_draw(void)
{
    int i, ok = 0, bad = 0, wait_ = 0, sy0 = cy0, sy1 = cy1, w;
    if (mp_px && !mp_pinching) mp_request();
    cy0 = imax(cy0, TOPH); cy1 = imin(cy1, NAVY);
    mp_map();
    if (mp_mark) mp_pin();
    for (i = 0; i < MP_SLOTS; i++) if (mp_s[i].st && mp_s[i].z == mp_z) { if (mp_s[i].st == 2) ok++; else if (mp_s[i].st == 3) bad++; else wait_++; }
    w = width(&f_small, "© OpenStreetMap"); rrect(W - w - 24, NAVY - 32, w + 16, 24, 8, ML(BOX_LOWEST), 215); text(&f_small, W - w - 16, NAVY - 32 + (24 - f_small.h) / 2, "© OpenStreetMap", ML(ON_SURFACE_VAR));
    if (!ok && !mp_pinching) {
        rrect(W / 2 - 260, TOPH + PG_H / 2 - 54, 520, 108, 28, C(BOX_LOW), 256);
        textc(&f_big, 0, TOPH + PG_H / 2 - 42, W, 40, bad && !wait_ ? "Non riesco a scaricare la mappa" : "Carico la mappa...", C(ON_SURFACE));
        textc(&f_txt, 0, TOPH + PG_H / 2 + 6, W, 30, bad && !wait_ ? "Serve Internet: Wi-Fi acceso, oppure il PC." : "Dai server di OpenStreetMap", C(ON_SURFACE_VAR));
    }
    cy0 = sy0; cy1 = sy1;
    if (mp_edit) {
        type_bar(SY_search, mp_q, "Città, via o luogo, poi Invio");
    }
}
static const char *mp_title(char *b, int n) { if (mp_mark && mp_place[0]) strlcpy(b, mp_place, imin(n, 34)); else strlcpy(b, "Mappe", n); return b; }
static void mp_layout(void)
{
    nav(B_MCERCA, 292, 210, mp_edit ? ST_NORM : ST_TXT, SY_search " Cerca un luogo");
    nav(B_MMENO, 788, 108, mp_z > MP_ZMIN ? ST_NORM : ST_DIS, SY_remove); nav(B_MPIU, 908, 108, mp_z < MP_ZMAX ? ST_NORM : ST_DIS, SY_add);
}
static void mp_key(const struct keydef *k, int sp, int c)
{
    char line[80];
    if (sp) { if (k->a == K_HIDE) mp_edit = 0; else if (k->a == K_DEL) mp_q[mp_il = 0] = 0; else return; inval_all(); return; }
    if (c == '\r') {
        while (mp_il && mp_q[mp_il-1] == ' ') mp_q[--mp_il] = 0;
        if (mp_il) { if (!mp_pid) mp_start(); snprintf(line, sizeof line, "G %s\n", mp_q); mp_cmd(line); say("Cerco..."); }
        mp_edit = 0; inval_all(); return;
    }
    if (c == 127) { while (mp_il && (mp_q[mp_il-1] & 0xC0) == 0x80) mp_il--; if (mp_il) mp_il--; mp_q[mp_il] = 0; }
    else if (c >= 32 && mp_il < 60) {
        if (c < 128) mp_q[mp_il++] = c; else if (c < 2048) { mp_q[mp_il++] = 0xC0 | c >> 6; mp_q[mp_il++] = 0x80 | (c & 63); }
        mp_q[mp_il] = 0;
    }
    inval(0, KBY - ADDR_H, W, ADDR_H);
}
static int mp_action(int id)
{
    switch (id) {
    case B_MAPS: mp_open(); break;
    case B_MCERCA: mp_edit = !mp_edit; mp_q[mp_il = 0] = 0; shift = mp_edit; inval_all(); break;
    case B_MPIU: mp_vx = mp_vy = 0; mp_zoom(mp_z + 1, W / 2, PG_H / 2); break;
    case B_MMENO: mp_vx = mp_vy = 0; mp_zoom(mp_z - 1, W / 2, PG_H / 2); break;
    default: return 0;
    }
    return 1;
}
static void mp_leave(int to) { if (to != S_MAPS) mp_close(); }
static int mp_back(void) { if (!mp_edit) return 0; mp_edit = 0; inval_all(); return 1; }
static int mp_kb(void) { return mp_edit; }
static const char *mp_typing(void) { return mp_q; }
static int mp_busy(void) { return mp_vx || mp_vy ? 2 : 0; }
static int mp_touch(int ev, int x, int y)
{
    if (ev == T_DOWN) { if (mp_edit && y >= KBY - ADDR_H) return 0; mp_down(x, y); return 1; }
    if (ev == T_MOVE) { if (mp_drag) mp_move(x, y); } else if ((ev == T_UP || ev == T_CANCEL) && mp_drag) mp_up(ev == T_CANCEL);
    return 0;
}
static int mp_two(int ev, int x1, int y1, int x2, int y2)
{
    if (ev == T_DOWN) return mp_pinch_start(x1, y1, x2, y2);
    if (ev == T_MOVE) mp_pinch(x1, y1, x2, y2); else mp_pinch_end();
    return 0;
}
int mp_look(const char *q) { mp_open(); strlcpy(mp_q, q, sizeof mp_q); mp_il = strlen(mp_q); mp_key(0, 0, '\r'); return 1; }
static void mp_lookup(int k, const char *q) { mp_look(q); }
static const struct ap_word mp_words[] = {{B_MAPS, "Mappe", "strade cartina città posti luoghi"}, {0}};
APP = {APP_HEAD("mappe", "Mappe"), .home = B_MAPS, .ord = 130, .scr = {S_MAPS}, .words = mp_words, .seek = {"Mappe"}, .seek_w = {106}, .ev = {&mp_ev}, .sym = &ic_map, .hue = 18, .stop = mp_close, .leave = mp_leave,
    .layout = mp_layout, .draw = mp_draw, .title = mp_title, .action = mp_action, .back = mp_back, .kb = mp_kb, .key = mp_key, .typing = mp_typing, .touch = mp_touch, .pinch = mp_two, .tick = mp_tick,
    .reaped = mp_reaped, .busy = mp_busy, .lookup = mp_lookup};
