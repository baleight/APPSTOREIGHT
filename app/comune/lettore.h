// lettore.h - il lettore dei filmati, di Video e di YouTube. VIDEOBIN (../../video/video.c) decodifica i fotogrammi in RUNDIR/video.fb: da un
// file .ipv preparato da archivio.py, o come li manda il PC (servizi/tubo.py, nel sistema). Chi la include sceglie VIDEOBIN, V_SCR (la sua
// schermata) e V_LOCAL (1 = un file) e scrive v_name().
#define VY0 (PORT ? TOPH : TOPH + 50)           // striscia del video: 576 righe
#define VY1 (VY0 + 576)
#define VBY (PORT && v_h && v_h < 576 ? VY0 + v_h : VY1)       // barra del tempo: in verticale subito sotto l'immagine
#define VBX 92                                  // da dove comincia la barra: prima e dopo ci sono i tempi
#include "comune/gabbia.h"
static int v_pid, v_in = -1, v_ev = -1, v_wait, v_pause, v_fin, v_pos, v_dur, v_snd = 1, v_small, v_h, v_pw;
static unsigned *v_px; static char v_id[400], v_err[96]; static long v_t0;     // v_id: il file, o il nome che gli da' YouTube
static const char *v_name(char *b, int n);      // il titolo, intero
static void v_cmd(const char *s) { if (v_in >= 0) write(v_in, s, strlen(s)); }
static void v_close(void) { if (v_in >= 0) close(v_in); if (v_ev >= 0) close(v_ev); v_in = v_ev = -1; v_pid = 0; }
static void v_stop(void) { if (v_pid) { kill(v_pid, SIGTERM); v_close(); } v_wait = v_pause = 0; }
static void v_start(void)
{
    static char port[] = "3129", ip4[] = PROXY_IP, a1[2], a2[5], a3[5], a4[5]; int fd; long p;
    static char *av[] = {(char *)VIDEOBIN, ip4, port, v_id, a1, a2, a3, a4, 0}, *ev[] = {(char *)"NSIPAD_SHM=" RUNDIR "/video.fb", (char *)(V_LOCAL ? "GABBIA=ascolto" : "X="), 0};
    v_stop(); ap_hush();                        // la musica si ferma
    if (!v_px && (fd = gb_apri(RUNDIR "/video.fb", GB_ASC)) >= 0) {
        if (!my_syscall2(__NR_ftruncate, fd, PG_AREA * 4)) { p = my_syscall6(__NR_mmap2, 0, PG_AREA * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) v_px = (unsigned *)p; }
        close(fd);
    }
    if (v_px) memset(v_px, 0, W * PG_H * 4);
    a1[0] = '0' + v_snd; strcpy(a2, v_small ? "640" : "1024");
    snprintf(a3, sizeof a3, "%d", W); snprintf(a4, sizeof a4, "%d", PG_H); v_pw = W; v_h = 0; v_err[0] = 0; v_wait = 1; v_pause = v_fin = v_pos = v_dur = 0; v_t0 = t_ms;
    if (v_px && exists(VIDEOBIN)) v_pid = spawn(av, ev, RUNDIR "/video.log", &v_in, &v_ev);
    if (!v_pid) { v_fin = 1; v_wait = 0; say("Lettore video non disponibile"); }
    inval_all();
}
static void v_open(const char *id) { strlcpy(v_id, id, sizeof v_id); go(V_SCR); v_start(); }
static void v_tick(void);
static void v_reaped(int pid)
{
    if (!pid || pid != v_pid) return;
    if (v_in >= 0) { close(v_in); v_in = -1; }
    v_tick();                                   // le ultime parole del lettore ("fine", "errore"): senno' sembrerebbe interrotto
    v_close(); v_wait = v_pause = 0;
    if (!v_fin) { v_fin = 1; if (scr == V_SCR) say("Il video si è interrotto");  }
    if (scr == V_SCR) inval_all();
}
static void v_present(int x, int y, int w, int h)
{
    if (scr == V_SCR && v_px && v_pw == W && !rc_on) {
        if (PORT && h <= 576 && h != v_h) { v_h = h; inval_all(); }
        if (dlg_on || locked || cc_on || toast[0] || show_cur || v_wait || v_pause || v_fin || y < VY0 - TOPH || y + h > VY1 - TOPH) inval(x, TOPH + y, w, h);
        else blit(v_px - TOPH * W, x, TOPH + y, x + w, TOPH + y + h, orient);     // dritto sullo schermo, senza passare da bb
    }
    v_cmd("N\n");
}
static const unsigned *v_row(int y) { return scr == V_SCR && v_px && v_pw == W && y >= VY0 && y + 4 <= VBY ? v_px + (y - TOPH) * W : 0; }
static void v_bar(void) { inval(0, VBY, W, 50); }
static void v_event(char *l)
{
    int v[4] = {0, 0, 0, 0}, i; const char *s = l + 2;
    if (strchr("DPLSW", l[0])) for (i = 0; i < 4 && *s; i++) { v[i] = atoi(s); s = skip(s, 1); }
    switch (l[0]) {
    case 'D': if (v[0] >= 0 && v[1] >= 0 && v[2] > 0 && v[3] > 0 && v[0] + v[2] <= W && v[1] + v[3] <= PG_H) v_present(v[0], v[1], v[2], v[3]); break;
    case 'W': v_pw = v[0]; if (scr == V_SCR) inval_all(); break;
    case 'P': v_pos = v[0]; v_dur = v[1]; if (scr == V_SCR) v_bar(); break;
    case 'L': v_wait = v[0]; v_t0 = t_ms; if (scr == V_SCR) inval(0, VY0, W, VY1 - VY0); break;
    case 'S': v_pause = v[0]; if (scr == V_SCR) inval_all(); break;
    case 'E': strlcpy(v_err, l + 2, sizeof v_err); break;
    case 'F': v_fin = 1; v_wait = 0; if (scr == V_SCR) inval_all(); break;
    }
}
static void v_turned(void) { char c[24]; v_h = 0; if (!v_pid) return; snprintf(c, sizeof c, "O %d %d\n", W, PG_H); v_cmd(c); }
static void v_tick(void)
{
    static char b[2048]; static int n, own; int r; char *s, *e;
    if (v_ev < 0) { n = 0; return; }
    if (own != v_pid) { own = v_pid; n = 0; }
    if ((r = read(v_ev, b + n, sizeof b - 1 - n)) <= 0) return;
    n += r; b[n] = 0;
    for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; if (e > s) v_event(s); if (v_ev < 0) { n = 0; return; } }
    n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
}
static void v_setpause(int on)                  // comando esplicito, mai "inverti"; la schermata cambia subito
{ if (!v_pid || v_fin || v_pause == on) return; v_cmd(on ? "P 1\n" : "P 0\n"); v_pause = on; inval_all(); }
static void v_hush(void) { v_setpause(1); }
static void v_sleep(int on) { if (on == 1) v_setpause(1); }
static int v_busy(void) { return scr == V_SCR && v_pid && !v_pause; }
static void v_toggle(void)
{
    static long t; if (t_ms - t < 400) return;  // un dito puo' contare come due contatti ravvicinati
    t = t_ms; if (v_fin) v_start(); else v_setpause(!v_pause);
}
static void v_jump(int ms)
{
    char c[24]; if (v_fin || !v_dur) return;
    snprintf(c, sizeof c, "J %d\n", ms / 1000); v_cmd(c); v_wait = 1; v_t0 = t_ms; v_pos = imax(0, imin(v_dur, v_pos + ms)); v_bar(); inval(0, VY0, W, VY1 - VY0);
}
static int v_touch(int ev, int x, int y)
{
    if (ev != T_DOWN || scr != V_SCR) return 0;
    if (y >= VBY) { int f = imax(0, imin(1000, (x - VBX) * 1000 / (W - 2 * VBX))); if (y < (PORT ? VBY + 60 : NAVY) && v_dur) v_jump(v_dur / 1000 * f + v_dur % 1000 * f / 1000 - v_pos); }
    else v_toggle();
    return 0;
}
static void v_layout(void)
{
    int st = v_fin ? ST_DIS : ST_TXT;
    nav(B_VPAUSE, 292, 120, ST_ACC, v_fin ? v_err[0] ? SY_refresh " Riprova" : SY_replay " Rivedi" : v_pause ? SY_play_arrow_f " Riprendi" : SY_pause_f " Pausa");
    nav(B_VM10, 420, 90, st, "-10 s"); nav(B_VP10, 518, 90, st, "+30 s");
    nav(B_VSND, 616, 210, v_snd ? ST_TXT : ST_NORM, v_snd ? SY_volume_up " Audio: sì" : SY_volume_off " Audio: no");
    nav(B_VSIZE, 834, 182, st, v_small ? SY_fullscreen " Schermo grande" : SY_fullscreen_exit " Schermo piccolo");
}
static void v_draw(void)
{
    char a[16], b[16]; int y, m = PORT ? VY0 + (VBY - VY0) / 2 : 374;      // m: centro dell'immagine
    fill(0, TOPH, W, PG_H, 0);
    if (v_px && v_pw == W) for (y = imax(cy0, VY0); y < imin(cy1, VBY); y++) cpy32(bb + y * W + cx0, v_px + (y - TOPH) * W + cx0, cx1 - cx0);
    if (v_wait) { rrect(W / 2 - 230, m - 48, 460, 96, 28, C(BOX_HIGH), 256);
        if (V_LOCAL) textc(&f_big, 0, m - 22, W, 44, "Apro il video...", C(ON_SURFACE));
        else { textc(&f_big, 0, m - 40, W, 44, "Preparo il video...", C(ON_SURFACE)); textc(&f_txt, 0, m + 4, W, 28, "Può volerci mezzo minuto", C(ON_SURFACE_VAR)); } }
    else if (v_pause) { disk(W / 2, m, 44, C(PRIMARY_BOX)); rrect(W / 2 - 17, m - 20, 11, 40, 4, C(ON_PRIMARY_BOX), 256); rrect(W / 2 + 6, m - 20, 11, 40, 4, C(ON_PRIMARY_BOX), 256); }
    else if (v_fin) textc(&f_big, 0, m - 24, W, 44, v_err[0] ? v_err : "Fine del video", C(ON_SURFACE));
    if (v_dur >= 1000) {
        mmss(a, sizeof a, v_pos); mmss(b, sizeof b, v_dur); textc(&f_small, 4, VBY, VBX - 14, 50, a, C(ON_SURFACE)); textc(&f_small, W - VBX + 10, VBY, VBX - 14, 50, b, C(ON_SURFACE_VAR));
        slider(VBX - 6, VBY + 3, W - 2 * VBX + 12, imin(1000, v_pos * 10 / imax(1, v_dur / 100)));
    }
    if (PORT && VBY < VY1) {                    // sotto c'e' posto: titolo intero, a capo fra le parole
        char nm[130]; const char *p = v_name(nm, sizeof nm); int ln = 0; char o[128];
        while (*p && ln < 4) {
            int n = 0, sp = 0;
            while (p[n] && n < 127) { o[n] = p[n]; o[n+1] = 0; if (width(&f_big, o) > W - 48) break; n++; if (!p[n] || p[n] == ' ') sp = n; }
            if (sp) n = sp;
            if (!n) break;
            memcpy(o, p, n); o[n] = 0; text(&f_big, 24, VBY + 64 + ln++ * 40, o, C(ON_SURFACE)); p += n; while (*p == ' ') p++;
        }
    }
}
static int v_action(int id)
{
    if (scr != V_SCR) return 0;
    switch (id) {
    case B_VPAUSE: v_toggle(); break;
    case B_VM10: v_jump(-10000); break;
    case B_VP10: v_jump(30000); break;
    case B_VSND: v_snd = !v_snd; v_cmd(v_snd ? "A 1\n" : "A 0\n"); inval_all(); break;
    case B_VSIZE: v_small = !v_small; v_cmd(v_small ? "Z 640\n" : "Z 1024\n"); v_h = 0; if (v_px) inval_all(); break;
    default: return 0;
    }
    return 1;
}
