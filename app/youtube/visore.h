// visore.h - il filmato: "yt guarda" (../../youtube/guarda.h) lo scarica, lo decodifica e lo disegna in YT_CART/video.fb, una pagina intera di pixel, nel
// posto che gli si dice. Qui si copiano i fotogrammi sullo schermo e si danno i comandi. Quattro modi di guardare: nella sua pagina, coi video simili
// accanto; a tutto schermo; piccolo, in un angolo, mentre si cerca altro; e solo l'audio, che continua anche fuori dall'app e a schermo spento.
static int v_pid, v_in = -1, v_ev = -1, v_wait, v_pause, v_fin, v_pos, v_dur, v_pieno, v_solo, v_vuole, v_alt, v_alti[12], v_nalt, v_att, v_got;        // v_vuole: la qualita' scelta, 0 = automatica; v_alt: quella che si vede; v_att: posti detti al lettore e non ancora presi; v_got: c'e' un fotogramma al suo posto
static int vx, vy, vw, vh, v_drag = -1, v_mini; static unsigned *v_px; static char v_err[96]; static long v_t0, v_giu;       // vx, vy da TOPH in giu'; v_drag: dove si sta portando il cursore, in millesimi; v_mini: resta in un angolo
static struct voce vv;                          // il video
static struct { int c; char vis[60], dat[60], pia[30], isc[60], img[180], des[2700]; } vd;
static const char *v_name(char *b, int n) { strlcpy(b, vv.tit[0] ? vv.tit : "YouTube", n); return b; }
static void v_cmd(const char *s) { if (v_in >= 0) write(v_in, s, strlen(s)); }
static int v_c_e(void) { return vv.id[0] != 0; }
static int v_piccolo(void) { return scr == S_YT && v_mini && v_c_e() && !kb_on(); }
static void posto(void)
{
    if (scr != S_YV) { vw = 320; vh = 180; vx = W - vw - 12; vy = PG_H - vh - 12; }
    else if (v_pieno) { vx = vy = 0; vw = W; vh = PG_H - 50; }
    else if (PORT) { vx = vy = 0; vw = W; vh = W * 9 / 16; }
    else { vx = 16; vy = 8; vw = 640; vh = 360; }
}
static void v_posto(void)                       // il lettore ricomincia a disegnare nel posto di adesso
{ char c[64]; posto(); v_got = 0; if (!v_pid) return; v_att++; snprintf(c, sizeof c, "O %d %d %d %d %d %d\n", W, PG_H, vx, vy, vw, vh); v_cmd(c); }
static void v_inval(void) { if (scr == S_YV) inval(vx, TOPH + vy, vw, vh + 50); else if (v_piccolo()) inval(vx - 8, TOPH + vy - 48, vw + 16, vh + 56); }
static void v_close(void) { if (v_in >= 0) close(v_in); if (v_ev >= 0) close(v_ev); v_in = v_ev = -1; v_pid = 0; v_att = 0; }
static void v_segna(void)                       // nella cronologia: fin dove si e' arrivati
{
    int i = trova(&cro, vv.id), p = v_dur >= 1000 ? (int)((long long)v_pos * 1000 / v_dur) : 0;
    if (i < 0 || !v_c_e()) return;
    if (v_fin && !v_err[0]) p = 1000;
    if (p && iabs(p - cro.v[i].pos) > 2) { cro.v[i].pos = p; scrivi_file(&cro); }
}
static void v_ferma(void) { if (v_c_e()) v_segna(); if (v_pid) { kill(v_pid, SIGTERM); v_close(); } v_wait = 0; }       // l'ultimo fotogramma resta dov'e'
static int v_va(void) { return v_pid && !v_pause && !v_fin; }
static void v_parte(int da)                     // da: millisecondi
{
    static char a1[8], a2[16]; static char *av[] = {(char *)YTBIN, (char *)"guarda", vv.id, a1, a2, 0}, *ev[] = {(char *)"NSIPAD_SHM=" YT_CART "/video.fb", (char *)"GABBIA=radio", 0}; int fd; long p;
    if (v_pid) { kill(v_pid, SIGTERM); v_close(); }
    ap_hush();                                  // la musica si ferma
    gb_cart(YT_CART, GB_RADIO, 1);
    if (!v_px && (fd = gb_apri(YT_CART "/video.fb", GB_RADIO)) >= 0) {
        if (!my_syscall2(__NR_ftruncate, fd, PG_AREA * 4)) { p = my_syscall6(__NR_mmap2, 0, PG_AREA * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) v_px = (unsigned *)p; }
        close(fd);
    }
    snprintf(a1, sizeof a1, "%d", v_vuole); snprintf(a2, sizeof a2, "%d", da);
    v_err[0] = 0; v_wait = 1; v_pause = v_fin = v_nalt = 0; v_pos = da; v_t0 = t_ms; v_drag = -1;
    if (v_px && exists(YTBIN)) v_pid = spawn(av, ev, RUNDIR "/video.log", &v_in, &v_ev);
    if (!v_pid) { v_fin = 1; v_wait = 0; strcpy(v_err, "Il lettore non parte"); }
    v_posto(); if (v_solo) v_cmd("V 1\n");
    inval_all();
}
static void v_apri(const struct voce *v, int dietro)          // si guarda questo; dietro: senza portare l'app davanti
{
    static struct voce t; int i, da = 0; t = *v; v_ferma();
    vv = t; vv.pos = 0; v_dur = 0; memset(&vd, 0, sizeof vd);
    if ((i = trova(&cro, vv.id)) >= 0 && cro.v[i].pos > 30 && cro.v[i].pos < 950) da = cro.v[i].pos;           // si riprende da dove si era
    if (vv.tit[0]) { vv.pos = i >= 0 ? cro.v[i].pos : 0; in_cima(&cro, &vv); scrivi_file(&cro); }
    if (da) {                                   // la durata si sa solo come scritta: "1:02:03"
        const char *s = vv.dur; int d = 0, n = 0; for (; *s; s++) if (*s == ':') { d = (d + n) * 60; n = 0; } else if (*s >= '0' && *s <= '9') n = n * 10 + *s - '0'; else break;
        da = (d + n) * da;
    }
    strlcpy(corr.id, vv.id, sizeof corr.id); corr.n = corr.st = 0;
    if (!dietro) { v_mini = 0; if (scr != S_YV) go(S_YV); }
    v_parte(da); if (!dietro) pag_carica(&corr);              // senno' i dettagli si chiedono quando si torna a guardare
}
static void v_chiudi(void) { v_ferma(); v_mini = v_solo = v_pieno = 0; vv.id[0] = 0; if (v_px) { my_syscall2(__NR_munmap, v_px, PG_AREA * 4); v_px = 0; unlink(YT_CART "/video.fb"); } }
static struct voce *v_dopo(void)                // che cosa viene dopo: il prossimo della playlist, o il primo dei simili
{
    int i; if (liv && ST[liv-1].tipo == P_LISTA && (i = trova(&ST[liv-1], vv.id)) >= 0) return i + 1 < ST[liv-1].n ? &ST[liv-1].v[i+1] : 0;
    for (i = 0; i < corr.n; i++) if (corr.v[i].tipo == 'V') return &corr.v[i];
    return 0;
}
static int v_lista(void) { return liv && ST[liv-1].tipo == P_LISTA && trova(&ST[liv-1], vv.id) >= 0; }

// ---------------------------------------------------------- quello che dice il lettore
static void v_present(int x, int y, int w, int h)
{
    if (!v_att && v_px && !rc_on && !v_solo && (scr == S_YV || v_piccolo())) {
        if (!v_got) { v_got = 1; v_inval(); }
        if (dlg_on || locked || cc_on || nt_on || toast[0] || show_cur || v_wait || v_pause || v_fin || x < vx || y < vy || x + w > vx + vw || y + h > vy + vh) inval(x, TOPH + y, w, h);
        else blit(v_px - TOPH * W, x, TOPH + y, x + w, TOPH + y + h, orient);  // dritto sullo schermo, senza passare da bb
    }
    v_cmd("N\n");
}
static void v_barra(void) { if (scr == S_YV) inval(vx, TOPH + vy + vh, vw, 50); }
static void v_riga(char *l)
{
    int v[4] = {0, 0, 0, 0}, i; const char *s = l + 2;
    if (strchr("DPLSW", l[0])) for (i = 0; i < 4 && *s; i++) { v[i] = atoi(s); s = skip(s, 1); }
    switch (l[0]) {
    case 'D': if (v[0] >= 0 && v[1] >= 0 && v[2] > 0 && v[3] > 0 && v[0] + v[2] <= W && v[1] + v[3] <= PG_H) v_present(v[0], v[1], v[2], v[3]); else v_cmd("N\n"); break;
    case 'W': if (v_att) v_att--; break;
    case 'P': v_pos = v[0]; v_dur = v[1]; if (v_drag < 0) v_barra(); break;
    case 'L': if (v_wait == v[0]) break; v_wait = v[0]; v_t0 = t_ms; v_inval(); break;
    case 'S': v_pause = v[0]; if (scr == S_YV || v_piccolo()) inval_all(); break;
    case 'K': v_alt = atoi(s); s = skip(s, 2); for (v_nalt = 0; *s && v_nalt < 12; v_nalt++) { v_alti[v_nalt] = atoi(s); s = skip(s, 1); } if (scr == S_YV) inval(0, NAVY, W, NAVH); break;
    case 'E': strlcpy(v_err, l + 2, sizeof v_err); break;
    case 'F': v_fin = 1; v_wait = 0; v_segna(); if (scr == S_YV || v_piccolo()) inval_all(); break;
    }
}
static void v_basta(void)                       // il programma si e' chiuso
{
    v_close(); v_wait = 0;
    if (!v_fin) { v_fin = 1; strcpy(v_err, "Il lettore si è fermato"); }
    if (scr == S_YV || v_piccolo()) inval_all();
    if (!v_err[0] && v_lista() && v_dopo() && (scr == S_YV || v_solo)) v_apri(v_dopo(), scr != S_YV || asleep);          // le playlist vanno avanti da sole
}
static void v_tick(void)                        // anche a schermo spento, quando nessuno avvisa che un programma e' finito: lo dice la fine degli eventi
{
    static char b[2048]; static int n, own; int r; char *s, *e;
    if (v_ev < 0) { n = 0; return; }
    if (own != v_pid) { own = v_pid; n = 0; }
    if ((r = read(v_ev, b + n, sizeof b - 1 - n)) <= 0) { if (!r) { n = 0; v_basta(); } return; }
    n += r; b[n] = 0;
    for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; if (e > s) v_riga(s); if (v_ev < 0) { n = 0; return; } }
    n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
}
static void v_morto(int pid) { if (pid && pid == v_pid) { v_tick(); if (pid == v_pid) v_basta(); } }          // prima le sue ultime parole
static void vd_riga(int n, char tipo, char *l)
{
    char *f[8]; int i;
    if (tipo == 'D') { strlcpy(vd.des, l, sizeof vd.des); if (scr == S_YV) inval_all(); return; }
    nw_fields(l, f, 8); vd.c = 1; if (f[0][0] && (!vv.tit[0] || !vv.can[0])) { strlcpy(vv.tit, f[0], sizeof vv.tit); vv.pos = 0; }
    if (f[4][0]) strlcpy(vv.can, f[4], sizeof vv.can); if (f[5][0]) strlcpy(vv.cid, f[5], sizeof vv.cid);
    strlcpy(vd.vis, f[1], sizeof vd.vis); strlcpy(vd.dat, f[2], sizeof vd.dat); strlcpy(vd.pia, f[3], sizeof vd.pia); strlcpy(vd.isc, f[6], sizeof vd.isc); if (strlen(f[7]) < sizeof vd.img) strcpy(vd.img, f[7]);
    if ((i = trova(&cro, vv.id)) < 0) { in_cima(&cro, &vv); scrivi_file(&cro); } else if (!cro.v[i].cid[0]) { strcpy(cro.v[i].can, vv.can); strcpy(cro.v[i].cid, vv.cid); }
    mi_due = 1; if (scr == S_YV) inval_all();
}

// ---------------------------------------------------------- i comandi
static void v_pausa(int on) { if (!v_pid || v_fin || v_pause == on) return; v_cmd(on ? "P 1\n" : "P 0\n"); v_pause = on; if (scr == S_YV || v_piccolo()) inval_all(); if (on) v_segna(); }
static void v_tocca(void) { if ((v_fin || !v_pid) && corr.err[0]) pag_carica(&corr); if (v_fin || !v_pid) v_parte(v_fin && !v_err[0] ? 0 : v_pos); else v_pausa(!v_pause); }
static void v_vai(int ms) { char c[24]; if (v_fin || !v_dur || !v_pid) return; ms = imax(0, imin(v_dur - 1000, ms)); snprintf(c, sizeof c, "G %d\n", ms); v_cmd(c); v_pos = ms; v_wait = 1; v_t0 = t_ms; v_inval(); }
static void v_salta(int s) { char c[24]; if (v_fin || !v_dur || !v_pid) return; snprintf(c, sizeof c, "J %d\n", s); v_cmd(c); v_pos = imax(0, imin(v_dur, v_pos + s * 1000)); v_wait = 1; v_t0 = t_ms; v_inval(); }
static void v_sotto(int on) { v_solo = on; v_cmd(on ? "V 1\n" : "V 0\n"); v_got = 0; v_wait = v_pid && !v_fin; if (on) v_pieno = 0; mi_due = 1; v_posto(); inval_all(); }        // solo l'audio
static void v_qualita(void)                     // a giro: automatica, poi quelle che l'iPad regge, dalla piu' alta. Cambia senza fermarsi, dopo qualche secondo
{
    static char t[60]; char c[16]; int i, k = 0;
    if (!v_pid || v_fin) return;
    for (i = 0; i < v_nalt; i++) if (v_alti[i] <= 480 && v_alti[i] >= 200 && v_alti[i] > k && (!v_vuole || v_alti[i] < v_vuole)) k = v_alti[i];
    v_vuole = k; snprintf(c, sizeof c, "K %d\n", k); v_cmd(c); if (k) snprintf(t, sizeof t, "Qualità %dp", k); else strcpy(t, "Qualità automatica"); say(t);
    inval(0, NAVY, W, NAVH);
}

// ---------------------------------------------------------- disegnare
static void v_durata(char *o, int n, int ms) { mmss(o, n, imax(0, ms)); }
static void v_disegna(void)                     // il riquadro del filmato, dovunque sia
{
    int x = vx, y = TOPH + vy, j, m = y + vh / 2, c = x + vw / 2, a = imax(cx0, x), b = imin(cx1, x + vw), gr = vw > 500; const unsigned *p; struct voce *d;
    if (a >= b || y >= cy1 || y + vh <= cy0) return;
    fill(x, y, vw, vh, 0);
    if (v_got && !v_att && v_px) { for (j = imax(cy0, y); j < imin(cy1, y + vh); j++) cpy32(bb + j * W + a, v_px + (j - TOPH) * W + a, b - a); }
    else {                                      // la miniatura, finche' non arriva il primo fotogramma; e quando c'e' solo l'audio
        int w = imin(vw, vh * 16 / 9), h = w * 9 / 16, k = 0; static const short t[][2] = {{360, 202}, {320, 180}, {160, 90}};
        for (; k < 3 && !(p = mi_di(vv.id, t[k][0])); k++) ;
        if (k < 3) mi_grande(p, t[k][0], t[k][1], x + (vw - w) / 2, y + (vh - h) / 2, w, h);
        if (k < 3) fill_a(x, y, vw, vh, 0, v_solo ? 150 : 70);
    }
    if (v_fin) {
        fill_a(x, y, vw, vh, 0, 150); d = v_err[0] ? 0 : v_dopo();
        if (gr) { textc(&f_title, x + 16, m - 76, vw - 32, 32, clip(&f_title, v_err[0] ? v_err : d ? "Dopo questo" : "Fine del video", vw - 32), 0xffffff); if (d) textc(&f_txt, x + 40, m - 42, vw - 80, 28, clip(&f_txt, d->tit, vw - 80), 0xffffff); }
        else textc(&f_lab, x + 8, m - 12, vw - 16, 24, clip(&f_lab, v_err[0] ? v_err : "Fine del video", vw - 16), 0xffffff);
        return;
    }
    if (v_solo && gr) { rrect(c - 36, m - 56, 72, 72, 28, C(PRIMARY_BOX), 256); glyph(&f_mio, f_mio.g + 6, c - 12, m - 56 + 24 + 24, C(ON_PRIMARY_BOX)); textc(&f_lab, x, m + 26, vw, 26, "Solo audio: continua anche fuori da qui", 0xffffff); }
    if (v_pause) { disk(c, m, gr ? 40 : 26, C(PRIMARY_BOX)); j = gr ? 16 : 10; glyph(&f_mio, f_mio.g + 7, c - 12, m + 12, C(ON_PRIMARY_BOX)); }
    else if (v_wait && t_ms - v_t0 > 250) { j = gr ? 200 : 120; rrect(c - j / 2, m - 22, j, 44, 22, 0, 170); textc(&f_lab, c - j / 2, m - 22, j, 44, "Carico…", 0xffffff); }
}
static void v_cursore(void)                     // sotto il filmato: dove si e', il cursore, quanto dura
{
    char a[16], b[16]; int y = TOPH + vy + vh, f = v_dur >= 1000 ? (int)((long long)v_pos * 1000 / v_dur) : 0;
    if (v_pieno) fill(vx, y, vw, 50, 0);
    if (v_drag >= 0) f = v_drag;
    if (v_dur >= 1000) v_durata(a, sizeof a, v_drag >= 0 ? (int)((long long)v_dur * f / 1000) : v_pos); else strcpy(a, "0:00");
    if (v_dur >= 1000) v_durata(b, sizeof b, v_dur); else strlcpy(b, vv.dur, sizeof b);
    textc(&f_small, vx, y, 72, 50, a, C(ON_SURFACE)); textc(&f_small, vx + vw - 72, y, 72, 50, b, C(ON_SURFACE_VAR)); slider(vx + 74, y + 3, vw - 148, imax(0, imin(1000, f)));
}
static const unsigned *v_righe(int y)           // le righe da y a y + 3, per l'immagine delle app recenti: quelle del filmato non passano da bb
{
    int j; if ((scr != S_YV && !v_piccolo()) || !v_px || !v_got || v_att || y + 4 <= TOPH + vy || y >= TOPH + vy + vh) return 0;
    for (j = imax(y, TOPH + vy); j < imin(y + 4, TOPH + vy + vh); j++) cpy32(bb + j * W + vx, v_px + (j - TOPH) * W + vx, vw);
    return 0;
}
// Il dito sul filmato e sul cursore. Un tocco: pausa. Due tocchi a sinistra o a destra: dieci secondi indietro o avanti.
static int v_dito(int ev, int x, int y)
{
    static long t; static int tx_; int f = imax(0, imin(1000, (x - vx - 80) * 1000 / imax(1, vw - 160)));
    if (ev == T_DOWN) {
        if (x < vx || x >= vx + vw || y < TOPH + vy || y >= TOPH + vy + vh + 50) return 0;
        if (y >= TOPH + vy + vh) { if (!v_dur || !v_pid || v_fin) return 0; v_drag = f; v_barra(); return 1; }
        v_giu = t_ms; return 1;
    }
    if (v_drag >= 0) {
        if (ev == T_MOVE) { v_drag = f; v_barra(); }
        if (ev == T_UP || ev == T_CANCEL) { int d = v_drag; v_drag = -1; if (ev == T_UP) v_vai((int)((long long)v_dur * d / 1000)); v_barra(); }
        return 1;
    }
    if (ev == T_UP && v_giu && !v_fin && iabs(x - d_x) < 24 && iabs(y - d_y) < 24) {
        int p = (x - vx) * 3 / vw;
        if (t && t_ms - t < 380 && iabs(x - tx_) < 90 && p != 1) { t = 0; v_pausa(0); v_salta(p ? 10 : -10); say(p ? "Avanti di 10 secondi" : "Indietro di 10 secondi"); }
        else { t = t_ms; tx_ = x; v_tocca(); }
    }
    if (ev == T_UP || ev == T_CANCEL) v_giu = 0;
    return 1;
}
