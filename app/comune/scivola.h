// scivola.h - dentro la stessa schermata, quello che cambia scorre di lato, come fanno da sole le schermate diverse (moto.h del sistema). Prima di cambiare si
// chiama sv_scatta(), che tiene una foto di com'era; in fondo a draw sv_componi(); a ogni giro sv_giro(); sv_md va sommato in busy (2). Uscendo, sv_via().
#pragma once
static unsigned *sv_px; static int sv_md, sv_w, sv_y, sv_x0, sv_dito; static long sv_t;      // la foto; 1 avanti, -1 indietro; per che larghezza; da dove si parte; ce l'ha portata il dito; sv_y: sopra non si muove niente
static void sv_via(void) { if (sv_px) { px_lascia(sv_px); inval(0, TOPH, W, NAVY - TOPH); } sv_px = 0; sv_md = 0; }
static void sv_scatta(int d, int dito, int y0)  // dito: di quanti pixel la pagina e' gia' spostata (la foto la prende cosi')
{
    int y; sv_via(); if (!mt_si() || !d || !(sv_px = px_prendi())) return;
    for (y = TOPH; y < NAVY; y++) cpy32(sv_px + y * W, bb + y * W, W);
    sv_md = d; sv_w = W; sv_y = y0; sv_t = 0; sv_dito = dito != 0; sv_x0 = d > 0 ? W + imin(dito, 0) : imax(dito, 0); inval(0, TOPH, W, NAVY - TOPH);
}
static void sv_giro(void) { if (!sv_md) return; if (sv_w != W || !mt_si() || (sv_t && now_ms() - sv_t >= 240 * mt_giri)) { sv_via(); return; } inval(0, TOPH, W, NAVY - TOPH); }
static void sv_componi(void)                    // in bb c'e' la pagina nuova: ci si mette davanti quella di prima, spostata
{
    static unsigned r[1024]; int y, i, t, x, o; if (!sv_md || sv_w != W || cx0 > 0 || cx1 < W) return;
    if (!sv_t) sv_t = now_ms();
    t = 256 - imin(256, (now_ms() - sv_t) * 256 / (240 * mt_giri)); t = t * t / 256 * t / 256;      // svelto all'inizio, poi rallenta
    x = sv_md > 0 ? sv_x0 * t / 256 : W - (W - sv_x0) * t / 256;       // il confine: a sinistra la pagina che viene prima, a destra quella che viene dopo
    for (y = imax(cy0, sv_y); y < imin(cy1, NAVY); y++) {
        unsigned *d = bb + y * W; const unsigned *v = sv_px + y * W;
        if (sv_md > 0) { o = sv_dito ? sv_x0 - x : (W - x) / 3; cpy32(r, v + o, x); cpy32(r + x, d, W - x); }
        else { o = sv_dito ? W - x : (W - x) / 3; cpy32(r, d + o, x); cpy32(r + x, v + (sv_dito ? sv_x0 : 0), W - x); }
        if (!sv_dito) for (i = imax(0, x - 8); i < x; i++) r[i] = mix(r[i], 0, (8 - (x - i)) * 7);      // un filo d'ombra
        cpy32(d, r, W);
    }
}
