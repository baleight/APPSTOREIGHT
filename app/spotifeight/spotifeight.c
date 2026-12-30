// spotifeight.c - SpotifEight, la musica di YouTube Music. Fa tutto l'iPad, senza PC e senza account: il programma yt (../../youtube) cerca e suona, qui
// ci sono le schermate. L'idea di come dividere le cose (chi cerca, chi suona, l'interfaccia) viene da ytui-music; di suo non c'e' nessuna riga.
#include "ipadui.h"
#include "icona.h"
#include "simboli.h"
#include "comune/gabbia.h"
enum { S_SP = S_APP + 100, S_SA };
enum { B_SPOT = B_APP + 1000, B_STAB, B_SSRC = B_STAB + 3, B_SSUG, B_SCHIP = B_SSUG + 12, B_SOPZ = B_SCHIP + 8, B_SO1, B_SO2, B_SO3, B_SRIP, B_SPLAY, B_SCASO, B_SSALVA, B_SRADIO, B_SNUOVA, B_SVUOTA, B_SELIM,
    B_SMINI, B_SPREV, B_STOC, B_SNEXT, B_SMESC, B_SRIPE, B_SCUORE, B_SCODA, B_STESTO, B_STIMER, B_SALTRO, B_SART, B_STM, B_SX = B_STM + 6, B_SALT = B_SX + 12, B_SSC = B_SALT + 24, B_SV = B_SSC + 24, B_SM = B_SV + 200, B_SQ = B_SM + 200, B_SQM = B_SQ + 200, B_SL = B_SQM + 200 };
enum { I_CUORE, I_CUOREV, I_RIPETI, I_RIPETI1, I_MANIGLIA, I_TESTO, I_CODA, I_PIU, I_ALBUM, I_ARTISTA, I_ALTRO };       // simboli.txt
#include "brani.h"
#include "ascolto.h"
static int ed; static char in_[120], SG_[12][80], rec[12][80]; static int in_l, su_k, rec_n; static long su_t;         // ed: 1 si cerca, 2 si da' il nome a una playlist nuova; i suggerimenti e le ultime ricerche
static struct voce mv; static struct pag *mp; static int mq;       // la voce del menu, la sua pagina, il suo posto nella coda (-1: non viene da li')
static struct voce da_mettere;                  // il brano da aggiungere a una playlist
static unsigned tinta; static char tinta_k[200]; // il colore medio della copertina: il fondo di In ascolto

// ---------------------------------------------------------- pezzi
static int dis, alto_, basso_;                  // dis: 1 si disegna, 0 si dispongono i pulsanti (ogni parte e' scritta una volta sola); fra dove e dove si vede quello che scorre
static void posa_t(int id, int x, int y, int w, int h, const char *t) { int a = imax(y, alto_), b = imin(y + h, basso_), c = imax(0, x), d = imin(W, x + w); if (b - a > 8 && d - c > 24) add(id, c, a, d - c, b - a, ST_ROW, t); }
static void posa(int id, int x, int y, int w, int h) { posa_t(id, x, y, w, h, ""); }
static void tasto(int id, int st, int x, int y, int w, int h, const char *t) { struct btn b = {x, y, w, h, id, st, t}; if (dis) draw_btn(&b); else posa_t(id, x, y, w, h, t); }
static void mio(int i, int x, int y, unsigned c) { glyph(&f_mio, f_mio.g + i, x, y + 24, c); }
static void icona(int id, int i, int x, int y, unsigned c) { if (dis) { veil(id, x, y, 48, 48, 24); mio(i, x + 12, y + 12, c); } else posa(id, x, y, 48, 48); }      // un pulsante tondo con un simbolo nostro
static int righe(const struct font *f, int x, int y, int w, int n, const char *s, unsigned c)    // a capo fra le parole, al massimo n righe: torna quante
{
    int k = 0;
    while (*s && k < n) {
        const char *p = s, *sp = 0, *q; char l[200]; int a = 0, m;
        while (*p && p - s < 190) { q = p; a += find(f, utf8(&q))->adv; if (a > w && p > s) break; if (*p == ' ') sp = p; p = q; }
        if (*p && sp) p = sp;
        if (k == n - 1 && *p) { if (dis) text(f, x, y, clip(f, s, w), c); return n; }
        m = p - s; memcpy(l, s, m); l[m] = 0; if (dis && y < cy1 && y + f->h > cy0) text(f, x, y, l, c);
        y += f->h + 2; k++; s = *p == ' ' ? p + 1 : p;
    }
    return k;
}
static void unisci(char *o, int n, const char *a, const char *b) { snprintf(o, n, "%s%s%s", a, a[0] && b[0] ? "  •  " : "", b); }
static char vg[NM][200]; static int vg_n, persi; // le copertine che chi disegna non ha trovato: si chiedono fra un giro e l'altro. persi: se ne sono saltate, scorrendo in fretta
static const unsigned *cerca_mi(const char *k)
{
    int i = mi_trova(k); if (!k[0]) return 0;
    if (i >= 0) { MI[i].t = t_ms; return MI[i].st == 2 && mi_px ? mi_px + i * MQ * MQ : 0; }
    if (scr == S_SP && rapida()) { persi = 1; return 0; }
    for (i = 0; i < vg_n && strcmp(vg[i], k); i++) ;
    if (i == vg_n && vg_n < NM) strlcpy(vg[vg_n++], k, sizeof vg[0]);
    return 0;
}
static void tondo(int x, int y, int d, unsigned c)             // di un quadrato resta il cerchio: fuori il colore c
{
    int i, j, r = d * 2, k = r * r;             // in quarti di pixel, dal centro
    for (j = imax(0, cy0 - y); j < imin(d, cy1 - y); j++) for (i = imax(0, cx0 - x); i < imin(d, cx1 - x); i++) {
        int a = i * 4 + 2 - r, b = j * 4 + 2 - r, q = a * a + b * b - k;
        if (q > -4 * r) { q = imin(256, 128 + q * 256 / (8 * r)); if (q > 0) { unsigned *p = bb + (y + j) * W + x + i; *p = mix(*p, c, q); } }
    }
}
static void copertina(const struct voce *v, int x, int y, int q, int r, int id, unsigned fuori)
{
    const unsigned *m; if (y >= cy1 || y + q <= cy0 || x >= cx1 || x + q <= cx0) return;
    if ((m = cerca_mi(mi_nome(v)))) mi_disegna(m, MQ, x, y, q);
    else { fill(x, y, q, q, C(BOX_HIGH)); if (v->tipo == 'B') sym(x + (q - 24) / 2, y + (q - 24) / 2, SY_music_note, C(OUTLINE)); else mio(v->tipo == 'R' ? I_ARTISTA : v->tipo == 'A' ? I_ALBUM : I_CODA, x + (q - 24) / 2, y + (q - 24) / 2, C(OUTLINE)); }
    if (id && down_on(id)) fill_a(x, y, q, q, C(ON_SURFACE), 40);
    if (v->tipo == 'R') tondo(x, y, q, fuori); else frame(x, y, q, q, r, fuori);
}
static void sotto_di(char *o, int n, const struct voce *v)
{
    if (v->tipo == 'B') { unisci(o, n, v->art, v->alb[0] ? v->alb : v->nota); return; }
    unisci(o, n, strcmp(v->art, v->tit) ? v->art : "", v->nota); if (!o[0]) strlcpy(o, v->tipo == 'R' ? "Artista" : v->tipo == 'A' ? "Album" : "Playlist", n);
}
static int suona_questo(const struct voce *v) { struct voce *o = ora(); return o && v->tipo == 'B' && !strcmp(o->id, v->id); }

// ---------------------------------------------------------- le voci: una carta con la copertina grande, una riga, una piastrella
#define CAR 192                                 // passo delle carte e delle colonne di righe che scorrono di lato
#define QUAL (PORT ? 620 : 488)
#define GRH 244
static void carta(const struct voce *v, int i, int x, int y)
{
    char t[190]; int id = B_SV + i; if (!dis) { posa(id, x, y, MQ, GRH - 12); return; }
    if (y >= cy1 || y + GRH <= cy0 || x >= cx1 || x + MQ <= cx0) return;
    copertina(v, x, y, MQ, 12, id, C(SURFACE)); sotto_di(t, sizeof t, v);
    text(&f_lab, x + 2, y + MQ + 8, clip(&f_lab, v->tit, MQ - 4), suona_questo(v) ? C(ACCENT) : C(ON_SURFACE)); text(&f_small, x + 2, y + MQ + 32, clip(&f_small, t, MQ - 4), C(ON_SURFACE_VAR));
}
static void riga(const struct voce *v, int id, int im, int x, int y, int w)            // alta 64. im: il pulsante coi tre puntini, o la maniglia; 0 = niente
{
    char t[190]; int q = suona_questo(v), d; if (!dis) { if (im) posa(im, x + w - 52, y + 6, 52, 52); posa(id, x, y, w - (im ? 52 : 0), 64); return; }
    if (y >= cy1 || y + 64 <= cy0 || x >= cx1 || x + w <= cx0) return;
    veil(id, x, y, w - (im ? 52 : 0), 64, 12); copertina(v, x + 8, y + 8, 48, 8, 0, down_on(id) ? held(C(SURFACE), C(ON_SURFACE)) : C(SURFACE)); sotto_di(t, sizeof t, v);
    d = v->tipo == 'B' && v->dur[0] ? width(&f_small, v->dur) + 12 : 0; w -= im ? 52 : 8;
    if (q) sym(x + w - d - 28, y + 20, SY_graphic_eq, C(ACCENT));
    if (d) text(&f_small, x + w - d + 6, y + 23, v->dur, C(ON_SURFACE_VAR));
    text(&f_lab, x + 68, y + 10, clip(&f_lab, v->tit, w - 76 - d - (q ? 30 : 0)), q ? C(ACCENT) : C(ON_SURFACE)); text(&f_small, x + 68, y + 35, clip(&f_small, t, w - 76 - d - (q ? 30 : 0)), C(ON_SURFACE_VAR));
    if (im) { veil(im, x + w + 2, y + 8, 48, 48, 24); mio(I_ALTRO, x + w + 14, y + 20, C(ON_SURFACE_VAR)); }
}
static void piastrella(const struct voce *v, int i, int x, int y, int w)
{
    const char *p; unsigned k = 0, a; if (!dis) { posa(B_SV + i, x, y, w, 72); return; }
    if (y >= cy1 || y + 72 <= cy0) return;
    for (p = v->tit; *p; p++) k = k * 31 + (unsigned char)*p;
    a = as_icon[k % AS_HUES][as_dk][0]; rrect(x, y, w, 72, 14, down_on(B_SV + i) ? held(a, as_icon[k % AS_HUES][as_dk][1]) : a, 256); textc(&f_lab, x + 10, y, w - 20, 72, clip(&f_lab, v->tit, w - 20), as_icon[k % AS_HUES][as_dk][1]);
}

// ---------------------------------------------------------- gli scaffali
enum { M_GRIGLIA, M_LATO, M_COLONNE, M_RIGHE, M_PIASTRE };
static int modo(const struct pag *p, const struct scaf *s)
{
    char t = p->v[s->da].tipo;
    if (t == 'G') return M_PIASTRE;
    if (p->tipo == P_CERCA || p->tipo == P_SCEGLI) return M_RIGHE;
    if (t == 'B') return p->ns == 1 || p->tipo >= P_MIA || (p->tipo == P_PAG && (p->che == 'A' || p->che == 'P')) ? M_RIGHE : M_COLONNE;
    return p->ns == 1 || p->tipo >= P_MIA ? M_GRIGLIA : M_LATO;
}
static int largo(const struct pag *p, const struct scaf *s) { return modo(p, s) == M_LATO ? s->n * CAR + 16 : (s->n + 3) / 4 * QUAL + 16; }      // quanto e' lungo, di lato
static int scaffale(struct pag *p, int k, int y)          // torna quanto e' alto
{
    struct scaf *s = p->sc + k; int i, c, w, h, y0 = y, m; if (!s->n) return 0;
    m = modo(p, s);
    if (s->tit[0]) {
        if (dis && y < cy1 && y + 52 > cy0) text(&f_title, 18, y + 14, clip(&f_title, s->tit, W - (s->id[0] ? 170 : 40)), C(ON_SURFACE));
        if (s->id[0]) tasto(B_SALT + k, ST_TXT, W - 128, y + 2, 116, 48, "Altro " SY_chevron_right);
        y += 52;
    }
    if (m == M_LATO || m == M_COLONNE) {
        h = m == M_LATO ? GRH : imin(4, s->n) * 64; s->x = imax(0, imin(s->x, largo(p, s) - W));
        if (y < basso_ && y + h > alto_) {
            for (i = 0; i < s->n; i++) if (m == M_LATO) { c = 16 + i * CAR - s->x; if (c < W && c + MQ > 0) carta(p->v + s->da + i, s->da + i, c, y); }
                else { c = 12 + i / 4 * QUAL - s->x; if (c < W && c + QUAL > 0) riga(p->v + s->da + i, B_SV + s->da + i, B_SM + s->da + i, c, y + i % 4 * 64, QUAL - 16); }
            if (!dis) posa(B_SSC + k, 0, y, W, h);                // anche fra una carta e l'altra il dito la sposta
        }
        return y + h + 10 - y0;
    }
    if (m == M_RIGHE) { for (i = 0; i < s->n; i++) if (y + i * 64 < basso_ && y + i * 64 + 64 > alto_) { const struct voce *v = p->v + s->da + i; riga(v, B_SV + s->da + i, p->tipo == P_SCEGLI ? 0 : B_SM + s->da + i, 12, y + i * 64, W - 24); } return y + s->n * 64 + 10 - y0; }
    if (m == M_PIASTRE) { c = PORT ? 3 : 4; w = (W - 32 - (c - 1) * 12) / c; for (i = 0; i < s->n; i++) piastrella(p->v + s->da + i, s->da + i, 16 + i % c * (w + 12), y + i / c * 84, w); return y + (s->n + c - 1) / c * 84 + 10 - y0; }
    c = PORT ? 4 : 5; w = (W - 32 - c * MQ) / (c - 1); for (i = 0; i < s->n; i++) carta(p->v + s->da + i, s->da + i, 16 + i % c * (MQ + w), y + i / c * GRH);
    return y + (s->n + c - 1) / c * GRH + 10 - y0;
}

// ---------------------------------------------------------- le pagine: in cima la testata, che scorre con gli scaffali
static const char *const FILTRI[] = {"Tutto", "Brani", "Album", "Artisti", "Playlist", "Video"};
static int chip(int i, int x, int y, int on, const char *t) { int w = width(&f_lab, t) + 28; tasto(B_SCHIP + i, on ? ST_CHON : ST_CHIP, x, y, w, 48, t); return x + w + 8; }
static void casella(int y) { if (dis) find_box(B_SSRC, 12, y, W - 24, 48, ed ? in_ : cur()->tipo == P_CERCA ? cur()->q : "", ed == 2 ? "Il nome della playlist nuova" : "Cerca brani, album, artisti", ed); else posa(B_SSRC, 12, y, W - 24, 48); }
static struct pag *raccolta(const struct pag *p) { return p->che == 'R' ? &seguiti : &salvati; }
static int ha_brani(const struct pag *p) { int i, n = 0; for (i = 0; i < p->n; i++) n += p->v[i].tipo == 'B'; return n; }
static void suona_casuale(int x, int y) { tasto(B_SPLAY, ST_ACC, x, y, 140, 48, SY_play_arrow_f " Riproduci"); tasto(B_SCASO, ST_NORM, x + 148, y, 130, 48, SY_shuffle " Casuale"); }
static int testata(struct pag *p, int y)        // torna quanto e' alta
{
    int i, x = 16; static char t[120];
    switch (p->tipo) {
    case P_HOME: case P_CLASS: case P_USCITE:
        x = chip(0, x, y + 6, p->tipo == P_HOME, "Per te"); x = chip(1, x, y + 6, p->tipo == P_CLASS, "Classifiche"); chip(2, x, y + 6, p->tipo == P_USCITE, "Nuove uscite"); tasto(B_SOPZ, ST_ICO, W - 60, y + 6, 48, 48, SY_settings); return 60;
    case P_GENERI: casella(y + 8); return 64;
    case P_CERCA: casella(y + 8); for (i = 0; i < 6; i++) x = chip(i, x, y + 62, p->sotto == i, FILTRI[i]); return 116;
    case P_PREF: case P_LISTE: case P_ARTISTI: case P_ALBUM: case P_CRONO:
        x = chip(0, x, y + 6, p->tipo == P_PREF, "Preferiti"); x = chip(1, x, y + 6, p->tipo == P_LISTE, "Playlist"); x = chip(2, x, y + 6, p->tipo == P_ARTISTI, "Artisti"); x = chip(3, x, y + 6, p->tipo == P_ALBUM, "Salvati"); chip(4, x, y + 6, p->tipo == P_CRONO, "Ascoltati");
        if (p->tipo == P_LISTE) tasto(B_SNUOVA, ST_TXT, W - 16 - 120, y + 6, 120, 48, SY_add " Nuova");
        if (p->tipo == P_CRONO && p->n) tasto(B_SVUOTA, ST_TXT, W - 16 - 120, y + 6, 120, 48, SY_delete_sweep " Svuota");
        if (p->tipo == P_PREF && p->n) { suona_casuale(16, y + 62); return 118; }
        return 62;
    case P_SCEGLI: if (dis) text(&f_txt, 18, y + 18, clip(&f_txt, da_mettere.tit, W - 220), C(ON_SURFACE_VAR)); tasto(B_SNUOVA, ST_ACC, W - 16 - 180, y + 6, 180, 48, SY_add " Nuova playlist"); return 64;
    case P_MIA:
        if (dis) { text(&f_title, 18, y + 8, clip(&f_title, p->id, W - 470), C(ON_SURFACE)); snprintf(t, sizeof t, p->n == 1 ? "Un brano" : "%d brani", p->n); text(&f_small, 18, y + 38, t, C(ON_SURFACE_VAR)); }
        if (p->n) suona_casuale(W - 16 - 278 - 126, y + 8); tasto(B_SELIM, ST_TXT, W - 16 - 118, y + 8, 118, 48, SY_delete " Elimina"); return 68;
    }
    if (p->che == 'G' || !p->che) { if (dis) text(&f_big, 18, y + 12, clip(&f_big, p->tit, W - 40), C(ON_SURFACE)); return 60; }
    {   static struct voce c; int s = trova(raccolta(p), p->id) >= 0, b = ha_brani(p); c.tipo = p->che; strcpy(c.img, p->img);       // un album, un artista, una playlist
        if (dis) {
            copertina(&c, 16, y + 12, MQ, 14, 0, C(SURFACE)); i = righe(&f_big, 212, y + 14, W - 230, 2, p->tit, C(ON_SURFACE)); x = y + 14 + i * 37 + 2;
            text(&f_txt, 212, x, clip(&f_txt, p->sot[0] ? p->sot : p->nota, W - 230), C(ON_SURFACE_VAR)); if (i < 2 && p->sot[0]) text(&f_small, 212, x + 28, clip(&f_small, p->nota, W - 230), C(ON_SURFACE_VAR));
        }
        x = 212; if (b) { suona_casuale(x, y + 140); x += 286; }
        tasto(B_SSALVA, s ? ST_NORM : ST_OUT, x, y + 140, 118, 48, p->che == 'R' ? s ? SY_check " Segui già" : SY_add " Segui" : s ? SY_check " Salvato" : SY_bookmark " Salva"); x += 126;
        if (p->radio[0]) tasto(B_SRADIO, ST_TXT, x, y + 140, 100, 48, SY_radio " Radio");
    }
    return 204;
}
static void vuota(struct pag *p, int y)         // niente da mostrare: perche', e che cosa si puo' fare
{
    static const struct { const char *s, *t, *u; } q[] = {[P_HOME] = {SY_music_note, "Niente da mostrare", "Riprova fra poco."}, [P_CERCA] = {SY_search_off, "Nessun risultato", "Prova con altre parole."}, [P_MIA] = {SY_music_note, "Playlist vuota", "Tieni premuto un brano, poi Aggiungi a playlist."},
        [P_PREF] = {SY_star, "Nessun preferito", "Tocca il cuore mentre ascolti un brano."}, [P_LISTE] = {SY_library_books, "Nessuna playlist", "Con Nuova ne crei una: resta sull'iPad."}, [P_ARTISTI] = {SY_account_circle, "Non segui ancora nessuno", "Apri la pagina di un artista e tocca Segui."},
        [P_ALBUM] = {SY_bookmark, "Niente di salvato", "Apri un album o una playlist e tocca Salva."}, [P_CRONO] = {SY_history, "Non hai ancora ascoltato niente", "Quello che ascolti resta solo su questo iPad."}, [P_SCEGLI] = {SY_library_books, "Non hai ancora playlist", "Creane una con Nuova playlist."}};
    int m = y + imax(20, (basso_ - y) / 2 - 130), k = q[p->tipo].t ? p->tipo : P_HOME;
    if (dis) empty(m, p->err[0] ? SY_wifi_off : q[k].s, p->err[0] ? p->err : q[k].t, p->err[0] ? wifi_on() ? "Riprova fra poco." : "Serve il Wi-Fi: si accende in Rete." : q[k].u);
    if (p->err[0]) tasto(B_SRIP, ST_NORM, W / 2 - 80, m + 176, 160, 48, SY_refresh " Riprova");
}
static int pagina(struct pag *p)                // torna quanto e' alta
{
    int i, k, y0 = TOPH - p->s.pos, y = y0 + testata(p, y0);
    for (k = 0; k < p->ns; k++) y += scaffale(p, k, y);
    if (p->n == p->fissi) {
        if (p->st == 1) { for (k = 0; dis && k < 2; k++) for (rrect(18, y + k * 300 + 18, 220, 18, 9, C(BOX_HIGH), 256), i = 0; i < 6; i++) { int x = 16 + i * CAR, a = y + k * 300 + 52; rrect(x, a, MQ, MQ, 12, C(BOX_HIGH), 256); rrect(x + 2, a + MQ + 12, 130, 12, 6, C(BOX_HIGH), 256); } }      // in attesa: la forma di quello che arrivera'
        else { vuota(p, y); y += 320; }
    }
    if (p->st == 3) { if (dis) textc(&f_txt, 0, y - 6, W, 40, "Carico altro…", C(ON_SURFACE_VAR)); y += 40; }
    return y - y0;
}

// ---------------------------------------------------------- il lettore piccolo, sotto a tutte le pagine
#define MINH 72
#define mini_c_e() (ora() && scr == S_SP && !kb_on())
static void mini(void)
{
    struct voce *v = ora(); int y = NAVY - MINH, f = a_durata >= 1000 ? (int)((long long)a_pos() * W / a_durata) : 0;
    if (!dis) { alto_ = 0; basso_ = NAVY; posa(B_SPREV, W - 172, y + 12, 52, 52); posa(B_STOC, W - 116, y + 12, 52, 52); posa(B_SNEXT, W - 60, y + 12, 52, 52); posa(B_SMINI, 0, y, W - 176, MINH); return; }
    fill(0, y, W, MINH, C(BOX_HIGH)); fill(0, y, W, 3, C(TRACK)); fill(0, y, imax(0, imin(W, f)), 3, C(ACCENT)); copertina(v, 12, y + 12, 52, 8, 0, C(BOX_HIGH));
    text(&f_lab, 78, y + 15, clip(&f_lab, v->tit, W - 78 - 200), C(ON_SURFACE)); text(&f_small, 78, y + 40, clip(&f_small, a_attesa() ? "Carico…" : v->art, W - 78 - 200), C(ON_SURFACE_VAR));
    veil(B_SPREV, W - 172, y + 12, 52, 52, 26); sym(W - 158, y + 26, SY_skip_previous_f, C(ON_SURFACE)); veil(B_SNEXT, W - 60, y + 12, 52, 52, 26); sym(W - 46, y + 26, SY_skip_next_f, C(ON_SURFACE));
    rrect(W - 116, y + 12, 52, 52, 26, down_on(B_STOC) ? held(C(PRIMARY), C(ON_PRIMARY)) : C(PRIMARY), 256); sym(W - 102, y + 26, a_pausa ? SY_play_arrow_f : SY_pause_f, C(ON_PRIMARY));
}

// ---------------------------------------------------------- In ascolto: la copertina e i comandi; accanto, o sotto, la coda o il testo
#define AQ (PORT ? 340 : 448)
#define AX (PORT ? (W - 448) / 2 : 24)           // i comandi sono larghi 448
#define AY (TOPH + 12)
#define TY (AY + AQ + 10)                       // il titolo; poi il cursore e i pulsanti
#define LX (PORT ? 16 : 500)
#define LW (PORT ? W - 32 : W - 512)
#define LY (PORT ? TY + 198 : TOPH + 8)         // Coda e Testo; l'elenco comincia 56 piu' in basso
static int q_tr = -1, q_ty;                     // il brano della coda che si sta spostando, e dov'e' il dito
static unsigned fondo(void) { return tinta ? mix(C(SURFACE), tinta, as_dk ? 70 : 46) : C(SURFACE); }
static void testo_fine(void)                    // e' arrivato tutto, o l'iPad ha girato: le altezze delle righe
{
    int i, q = dis, y = 10; tx_st = 2; dis = 0;
    for (i = 0; i < tx_n; i++) { TX[i].y = y; y += imax(1, righe(&f_title, 0, 0, LW - 40, 5, tx_b + TX[i].off, 0)) * (f_title.h + 2) + 14; }
    tx_h = y; dis = q; if (scr == S_SA) inval_all();
}
static void testo(void)
{
    int i, y, a = tx_n && TX[0].ms >= 0, s = cy0, e = cy1; const char *m = 0;
    if (!op_testi) m = "I testi sono spenti: si accendono nelle Opzioni"; else if (tx_st == 1) m = "Cerco il testo…"; else if (!tx_n) m = "Per questo brano il testo non c'è";
    if (m) { if (dis) textc(&f_txt, LX, alto_ + 60, LW, 30, clip(&f_txt, m, LW), C(ON_SURFACE_VAR)); return; }
    if (dis) { cy0 = imax(cy0, alto_); cy1 = imin(cy1, basso_); if (cy0 >= cy1) { cy0 = s; cy1 = e; return; } }
    for (i = 0; i < tx_n; i++) {
        int h = (i + 1 < tx_n ? TX[i+1].y : tx_h) - TX[i].y; y = alto_ + TX[i].y - s_t.pos; if (y >= basso_ || y + h <= alto_) continue;
        if (!dis) { if (a) posa(B_SL + i, LX, y - 6, LW, h); continue; }
        righe(&f_title, LX + 20, y, LW - 40, 5, tx_b[TX[i].off] ? tx_b + TX[i].off : a ? "…" : "", !a || i == tx_ora || down_on(B_SL + i) ? C(ON_SURFACE) : mix(fondo(), C(ON_SURFACE_VAR), 150));
    }
    cy0 = s; cy1 = e;
}
static void coda_(void)
{
    int i, y, s = cy0, e = cy1; char t[40]; if (dis) { cy0 = imax(cy0, alto_); cy1 = imin(cy1, basso_); if (cy0 >= cy1) { cy0 = s; cy1 = e; return; } }
    for (i = 0; i < q_n; i++) {
        const struct voce *v = coda + i; unsigned c = i == q_i ? C(ACCENT) : i < q_i ? C(ON_SURFACE_VAR) : C(ON_SURFACE); y = alto_ + i * 60 - s_q.pos; if (y >= basso_ || y + 60 <= alto_) continue;
        if (!dis) { posa(B_SQM + i, LX + LW - 54, y + 4, 54, 52); posa(B_SQ + i, LX, y, LW - 54, 60); continue; }
        if (i == q_tr) rrect(LX, y + 1, LW, 58, 12, C(PRIMARY_BOX), 256); else if (i == q_i) rrect(LX, y + 1, LW, 58, 12, C(ACCENT), 30);
        veil(B_SQ + i, LX, y, LW - 54, 60, 12); copertina(v, LX + 8, y + 8, 44, 8, 0, i == q_tr ? C(PRIMARY_BOX) : i == q_i ? mix(fondo(), C(ACCENT), 30) : fondo());
        if (i == q_tr) c = C(ON_PRIMARY_BOX);
        text(&f_lab, LX + 62, y + 8, clip(&f_lab, v->tit, LW - 62 - 116), c); text(&f_small, LX + 62, y + 33, clip(&f_small, v->art, LW - 62 - 116), i == q_tr ? c : C(ON_SURFACE_VAR));
        textr(&f_small, LX + LW - 58, y + 21, v->dur, C(ON_SURFACE_VAR)); mio(I_MANIGLIA, LX + LW - 40, y + 18, c);
    }
    y = alto_ + q_n * 60 - s_q.pos; if (dis && y < basso_) { snprintf(t, sizeof t, op_radio && !ripeti ? "Poi continua la radio" : ripeti == 1 ? "Poi ricomincia" : ripeti ? "Ripete questo brano" : "Fine della coda"); textc(&f_small, LX, y + 6, LW, 30, t, C(ON_SURFACE_VAR)); }
    cy0 = s; cy1 = e;
}
static void ascolto(void)
{
    struct voce *v = ora(); int y = TY, f, k; char a[16]; const unsigned *m; unsigned c = C(ON_SURFACE), d = C(ON_SURFACE_VAR), bg = fondo();
    alto_ = TOPH; basso_ = NAVY;
    if (dis) fill(0, TOPH, W, NAVY - TOPH, bg);
    if (!v) { if (dis) empty(TOPH + 180, SY_music_note, "Niente in ascolto", "Scegli un brano: qui trovi la coda e il testo."); return; }
    if (dis) {
        k = (W - AQ) / 2; if (!PORT) k = AX;
        if ((m = mi_grande(mi_nome(v)))) { if (AY < cy1 && AY + AQ > cy0) { mi_disegna(m, MG, k, AY, AQ); frame(k, AY, AQ, AQ, 18, bg); } } else copertina(v, k, AY, AQ, 18, 0, bg);
        text(&f_title, AX, y, clip(&f_title, v->tit, 390), c); text(&f_txt, AX, y + 30, clip(&f_txt, v->art, 390), down_on(B_SART) ? C(ACCENT) : d);
        f = a_drag >= 0 ? a_drag : a_durata >= 1000 ? imax(0, imin(1000, (int)((long long)a_pos() * 1000 / a_durata))) : 0;
        slider(AX, y + 58, 448, f); mmss(a, sizeof a, a_drag >= 0 ? (int)((long long)a_durata * f / 1000) : a_pos()); text(&f_small, AX, y + 102, a, d); if (a_durata >= 1000) { mmss(a, sizeof a, a_durata); textr(&f_small, AX + 448, y + 102, a, d); }
        textc(&f_small, AX + 80, y + 100, 288, 22, a_err[0] ? clip(&f_small, a_err, 288) : a_attesa() ? "Carico…" : "", a_err[0] ? C(ERROR) : d);
    }
    k = trova(&pref, v->id) >= 0; icona(B_SCUORE, k ? I_CUORE : I_CUOREV, AX + 402, y + 4, k ? C(ACCENT) : c); if (!dis && v->aid[0]) posa(B_SART, AX, y, 396, 54);
    y += 122; icona(B_SMESC, 0, AX, y + 10, bg); if (dis) { sym(AX + 12, y + 22, SY_shuffle, casuale ? C(ACCENT) : d); if (casuale) disk(AX + 24, y + 54, 2, C(ACCENT)); }
    icona(B_SRIPE, ripeti == 2 ? I_RIPETI1 : I_RIPETI, AX + 400, y + 10, ripeti ? C(ACCENT) : d); if (dis && ripeti) disk(AX + 424, y + 54, 2, C(ACCENT));
    tasto(B_SPREV, ST_TXT, AX + 92, y + 6, 72, 56, SY_skip_previous_f); tasto(B_STOC, ST_ACC, AX + 184, y, 80, 68, a_pausa ? SY_play_arrow_f : SY_pause_f); tasto(B_SNEXT, ST_TXT, AX + 284, y + 6, 72, 56, SY_skip_next_f);
    tasto(B_SCODA, al_testo ? ST_CHIP : ST_CHON, LX, LY, 110, 48, "Coda"); tasto(B_STESTO, al_testo ? ST_CHON : ST_CHIP, LX + 118, LY, 110, 48, "Testo");
    if (dis && !al_testo) { static char t[40]; snprintf(t, sizeof t, "%d di %d", q_i + 1, q_n); textr(&f_small, LX + LW - 8, LY + 15, t, d); }
    alto_ = LY + 56; if (al_testo) testo(); else coda_();
}

// ---------------------------------------------------------- cercare, e dare un nome
static void sug_riga(char *l) { char *f[12]; int i, k; if (ed != 1) return; k = l[0] ? nw_fields(l, f, 12) : 0; for (su_k = i = 0; i < k; i++) if (f[i][0]) strlcpy(SG_[su_k++], f[i], sizeof SG_[0]); inval_all(); }
static void rec_leggi(void) { char b[1100], *l, *e; b[0] = 0; rdfile(SP_DIR "/ricerche.txt", b, sizeof b); for (rec_n = 0, l = b; *l && rec_n < 12; l = e) { if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l); if (*l) strlcpy(rec[rec_n++], l, sizeof rec[0]); } }
static void rec_scrivi(void) { char b[1100]; int i, n = 0; for (i = 0; i < rec_n; i++) n += snprintf(b + n, sizeof b - n, "%s\n", rec[i]); mkdir(DOCDIR, 0755); mkdir(SP_DIR, 0755); put_file(SP_DIR "/ricerche.txt", b, n); }
static int liv_c;                               // a che livello sta la ricerca chiesta da Cerca
static struct pag *apri_sopra(int tipo)         // una pagina nuova sopra quella di adesso
{
    if (liv == 4) { memmove(ST, ST + 1, 3 * sizeof ST[0]); liv--; if (liv_c) liv_c--; if (q_pag >= ST && q_pag < ST + 4) q_pag = 0; }
    if (q_pag == ST + liv) q_pag = 0;
    memset(&ST[liv], 0, sizeof ST[0]); ST[liv].tipo = tipo; ST[liv].s.dir = -1; return &ST[liv++];
}
static void scrivi_fine(void) { ed = 0; inval_all(); }
static void cerca(const char *q, int filtro)
{
    struct pag *p = cur(); char t[120]; int i;
    while (*q == ' ') q++;
    strlcpy(t, q, sizeof t); for (i = strlen(t); i && t[i-1] == ' ';) t[--i] = 0;
    ed = 0; if (!t[0]) { inval_all(); return; }
    if (p->tipo != P_CERCA) p = apri_sopra(P_CERCA);
    strcpy(p->q, t); p->sotto = filtro;
    for (i = 0; i < rec_n && strcmp(rec[i], t); i++) ;
    if (i == rec_n && rec_n < 12) rec_n++;
    for (i = imin(i, 11); i > 0; i--) strcpy(rec[i], rec[i-1]);
    strlcpy(rec[0], t, sizeof rec[0]); rec_scrivi(); pag_carica(p);
}
static void suggerisci(void) { char c[160]; if (!in_[0]) { su_k = 0; return; } rq_sug = ++sq; snprintf(c, sizeof c, "U %d %s\n", rq_sug, in_); s_cmd(c); }
static void scrivi_inizio(int che) { if (scr != S_SP) go(S_SP); strlcpy(in_, che == 1 && cur()->tipo == P_CERCA ? cur()->q : "", sizeof in_); in_l = strlen(in_); ed = che; su_k = 0; shift = che == 2; if (che == 1) { s_avvia(); if (in_l) suggerisci(); } inval_all(); }
static void ricerca(void)                       // mentre si scrive: la casella, e sotto i suggerimenti o le ultime ricerche
{
    int i, n = ed == 2 ? 0 : in_[0] ? su_k : rec_n, y = TOPH + 64;
    casella(TOPH + 8); if (!n && dis && (!in_[0] || ed == 2)) textc(&f_txt, 0, y + 40, W, 30, ed == 2 ? "Scrivi il nome, poi Invio" : "Scrivi che cosa cerchi, poi Invio", C(ON_SURFACE_VAR));
    for (i = 0; i < n && y + 48 <= KBY; i++, y += 48) {
        if (!dis) { posa(B_SSUG + i, 12, y, W - 24, 48); continue; }
        veil(B_SSUG + i, 12, y, W - 24, 48, 12); sym(30, y + 12, in_[0] ? SY_search : SY_history, C(ON_SURFACE_VAR)); text(&f_txt, 72, y + 13, clip(&f_txt, in_[0] ? SG_[i] : rec[i], W - 130), C(ON_SURFACE));
    }
}
static void lista_nuova(void);
static void key_(const struct keydef *k, int sp, int c)
{
    if (sp) { if (k->a == K_HIDE) { scrivi_fine(); return; } if (k->a == K_DEL) in_[in_l = 0] = 0; else return; }
    else if (c == '\r') { if (ed == 2) lista_nuova(); else cerca(in_, cur()->tipo == P_CERCA ? cur()->sotto : 0); return; }
    else if (c == 127) { while (in_l && (in_[in_l-1] & 0xC0) == 0x80) in_l--; if (in_l) in_l--; in_[in_l] = 0; }
    else if (c >= 32 && in_l < (ed == 2 ? 50 : 100)) in_l += u8put(in_ + in_l, c), in_[in_l] = 0;
    su_t = ed == 1 ? t_ms : 0; if (!in_[0]) su_k = 0;
    inval(0, TOPH, W, KBY - TOPH);
}

// ---------------------------------------------------------- disposizione e disegno
static void misure(void)                        // quanto scorre quello che si vede
{
    int q = dis, a = alto_, b = basso_, n = nb; struct pag *p = cur(); dis = 0;
    if (scr == S_SA) {
        s_q.x = s_t.x = LX; s_q.y = s_t.y = LY + 56; s_q.w = s_t.w = LW; s_q.h = s_t.h = NAVY - LY - 56; s_q.max = imax(0, q_n * 60 + 44 - s_q.h); s_t.max = tx_n ? imax(0, tx_h + s_t.h / 2 - s_t.h) : 0;
        s_q.pos = imin(s_q.pos, s_q.max); s_t.pos = imin(s_t.pos, s_t.max);
    } else {
        p->s.x = 0; p->s.y = TOPH; p->s.w = W; p->s.h = (mini_c_e() ? NAVY - MINH : NAVY) - TOPH; alto_ = basso_ = 0; p->s.max = imax(0, pagina(p) - p->s.h);
        if (p->st == 2 || p->st == 3) p->s.pos = imin(p->s.pos, p->s.max);
    }
    dis = q; alto_ = a; basso_ = b; nb = n;
}
static void lay(void)
{
    static const char *const t[] = {SY_music_note " Ascolta", SY_search " Cerca", SY_library_books " Libreria"}; static char q[24]; int i;
    dis = 0; if (!ed) misure();
    if (scr == S_SA) {
        ascolto(); if (!ora()) return;
        if (tm_a) snprintf(q, sizeof q, SY_timer " %d min", (int)((tm_a - now_ms() + 59999) / 60000)); else strcpy(q, tm_brano ? SY_timer " Fine brano" : SY_timer " Timer");
        nav(B_SRADIO, 292, 130, ST_TXT, SY_radio " Radio"); nav(B_STIMER, 428, 170, tm_a || tm_brano ? ST_NORM : ST_TXT, q); nav(B_SOPZ, 604, 160, ST_TXT, SY_settings " Opzioni"); nav(B_SALTRO, 770, 246, ST_TXT, SY_more_horiz " Altro sul brano"); return;
    }
    alto_ = TOPH; if (ed) { basso_ = KBY; ricerca(); return; }
    if (mini_c_e()) mini();                     // per primo: dove sta lui, le pagine non si toccano
    alto_ = TOPH; basso_ = mini_c_e() ? NAVY - MINH : NAVY; pagina(cur());
    for (i = 0; i < 3; i++) nav(B_STAB + i, 292 + i * 242, 236, i == tab ? ST_NORM : ST_TXT, t[i]);
}
static void draw_all(void)
{
    dis = 1; alto_ = TOPH;
    if (scr == S_SA) { ascolto(); if (ora()) bar(al_testo ? &s_t : &s_q); dis = 0; return; }
    basso_ = ed ? KBY : mini_c_e() ? NAVY - MINH : NAVY;
    if (ed) ricerca(); else { pagina(cur()); bar(&cur()->s); if (mini_c_e()) mini(); }
    dis = 0;
}
static struct scroll *scroller_(void) { return scr == S_SA ? !ora() ? 0 : al_testo ? &s_t : &s_q : ed ? 0 : &cur()->s; }
static void a_inval(void) { if (scr == S_SP || scr == S_SA) inval_all(); }
static void a_barra(void) { if (scr == S_SA) inval(AX - 8, TY + 54, 464, 70); else if (mini_c_e()) inval(0, NAVY - MINH, W, MINH); }

// ---------------------------------------------------------- le copertine che servono adesso
static int mi_rid; static long mi_quando;       // ne sono arrivate: si ridisegna, non piu' di dieci volte al secondo
static void colore(void)                        // il fondo di In ascolto, dalla copertina
{
    struct voce *v = ora(); const char *k = v ? mi_nome(v) : ""; const unsigned *m = mi_grande(k); int i, n = MG * MG, j = mi_trova(k); unsigned r = 0, g = 0, b = 0, c = 0;
    if (!k[0]) { if (tinta) { tinta = 0; tinta_k[0] = 0; } return; }
    if (!strcmp(tinta_k, k)) return;
    if (!m && j >= 0 && MI[j].st == 2 && mi_px) { m = mi_px + j * MQ * MQ; n = MQ * MQ; }
    if (!m) return;
    for (i = 0; i < n; i += 97, c++) { r += m[i] >> 16 & 255; g += m[i] >> 8 & 255; b += m[i] & 255; }
    tinta = (r / c << 16 | g / c << 8 | b / c) | 0x1000000; strlcpy(tinta_k, k, sizeof tinta_k); if (scr == S_SA) inval_all();
}
static void mi_arrivata(int i) { (void)i; mi_rid = 1; }
static void mi_chiedi(void)
{
    int i; if ((scr != S_SP && scr != S_SA) || asleep) { vg_n = 0; return; }
    if (scr == S_SA && ora()) mi_vuole_g(mi_nome(ora()));
    for (i = 0; i < vg_n; i++) mi_vuole(vg[i]);
    vg_n = 0; if (persi && !rapida()) { persi = 0; mi_rid = 1; }
    if (mi_rid && t_ms - mi_quando > 100) { mi_rid = 0; mi_quando = t_ms; colore(); if (scr == S_SA) inval(0, TOPH, W, NAVY - TOPH); else if (!ed) inval(0, TOPH, W, NAVY - TOPH); }
}

// ---------------------------------------------------------- toccare
static void recenti(struct pag *p)              // in cima alla Home: gli ultimi ascoltati
{
    int n = imin(12, crono.n), d; if (p->st == 2 && p->fissi && p->sc[0].x) return;
    d = n - p->fissi; if (p->n + d > NV || (!p->fissi && n && p->ns == NS)) return;
    if (d) { int k = p->fissi; memmove(p->v + n, p->v + k, (p->n - k) * sizeof p->v[0]); if (!k) { memmove(p->sc + 1, p->sc, p->ns * sizeof p->sc[0]); p->ns++; memset(p->sc, 0, sizeof p->sc[0]); strcpy(p->sc[0].tit, "Ascoltati di recente"); } p->n += d; for (k = 1; k < p->ns; k++) p->sc[k].da += d; }
    if (!n) return;
    memcpy(p->v, crono.v, n * sizeof p->v[0]); p->sc[0].n = p->fissi = n;
}
static void mostra(void)
{
    struct pag *p = cur(); if (scr != S_SP) go(S_SP);
    if (!p->st || (p == pg && !p->s.pos && t_ms - p->quando > 3600000)) pag_carica(p); else if (p == pg && p->st == 2) recenti(p); else if (p->tipo >= P_MIA && p == &liste) leggi_liste();
    pag_inval();
}
static void apri(const struct voce *v)          // la pagina di un album, di un artista, di una playlist, di un genere
{
    static struct voce t; struct pag *p = cur(); t = *v; if (!t.id[0]) return;
    if (t.tipo == 'M') { p = apri_sopra(P_MIA); strcpy(p->id, t.id); mostra(); return; }
    if (p->tipo == P_PAG && !strcmp(p->id, t.id) && !strcmp(p->par, t.par)) { mostra(); return; }
    p = apri_sopra(P_PAG); p->che = t.tipo; strcpy(p->id, t.id); strcpy(p->par, t.par); strlcpy(p->tit, t.tit, sizeof p->tit); strcpy(p->img, t.img); if (t.tipo != 'G') sotto_di(p->sot, sizeof p->sot, &t); mostra();
}
static void apri_id(char tipo, const char *id, const char *nome) { static struct voce t; memset(&t, 0, sizeof t); t.tipo = tipo; strlcpy(t.id, id, sizeof t.id); strlcpy(t.tit, nome, sizeof t.tit); strlcpy(t.nota, " ", sizeof t.nota); apri(&t); }
static void apri_con(const struct scaf *s)      // "Altro", accanto al titolo di uno scaffale
{ struct pag *p; static struct scaf t; char c = cur()->v[s->da].tipo; t = *s; p = apri_sopra(P_PAG); p->che = c == 'B' ? 'P' : 0; strcpy(p->id, t.id); strcpy(p->par, t.par); strcpy(p->tit, t.tit); mostra(); }
static void suona_pagina(struct pag *p, int i, int caso)  // tutti i brani della pagina, da quello toccato (-1: dal primo)
{
    int k; q_n = 0; q_i = -1; rd_parti = 0; q_pag = 0;
    for (k = 0; k < p->n; k++) if (p->v[k].tipo == 'B' && q_n < NV) { if (k == i) q_i = q_n; coda[q_n] = p->v[k]; coda[q_n].ord = q_n; q_n++; }
    if (!q_n) { q_i = -1; return; }
    if (q_i < 0) q_i = caso ? a_caso() % q_n : 0;
    if (caso) casuale = 1;
    if (casuale) mescola(1);
    if (p->tipo == P_PAG && p->cont) { q_pag = p; pag_altre(p, 1); } else if (p->st == 3) q_pag = p;
    s_q.pos = 0; a_suona(q_i);
}
static void suona_uno(const struct voce *v)     // un brano da solo: dopo, la sua radio
{
    static struct voce t; t = *v; q_n = 1; q_i = 0; q_pag = 0; coda[0] = t; coda[0].ord = 0; s_q.pos = 0; rd_da[0] = 0; a_suona(0); if (op_radio) radio_chiedi(t.id, "", 0);
}
static void nella_lista(const char *nome, const struct voce *v)
{
    static struct pag m; static char t[120]; m.tipo = P_MIA; strlcpy(m.id, nome, sizeof m.id); leggi_file(&m);
    if (v->id[0] && trova(&m, v->id) >= 0) { say("C'è già"); return; }
    if (m.n >= NV) { say("La playlist è piena: ne stanno 200"); return; }
    if (v->id[0]) m.v[m.n++] = *v;
    mkdir(DOCDIR, 0755); mkdir(SP_DIR, 0755); mkdir(SP_DIR "/playlist", 0755); scrivi_file(&m); snprintf(t, sizeof t, v->id[0] ? "Aggiunto a %s" : "Creata %s", nome); say(t); leggi_liste();
}
static void torna_su(void) { if (liv) liv--; mostra(); }
static void lista_nuova(void)
{
    char n[60], p[200]; int i, k = 0; static const struct voce niente; for (i = 0; in_[i] && k < (int)sizeof n - 1; i++) if (!(k == 0 && (in_[i] == ' ' || in_[i] == '.'))) n[k++] = in_[i] == '/' ? '-' : in_[i];
    while (k && n[k-1] == ' ') k--; n[k] = 0; ed = 0; inval_all(); if (!k) return;
    snprintf(p, sizeof p, SP_DIR "/playlist/%s.txt", n); if (exists(p) && cur()->tipo != P_SCEGLI) { say("C'è già una playlist con questo nome"); return; }
    if (cur()->tipo == P_SCEGLI) { nella_lista(n, &da_mettere); torna_su(); } else { nella_lista(n, &niente); mostra(); }
}
static void tocca_voce(struct pag *p, int i)
{
    struct voce *v = p->v + i;
    if (p->tipo == P_SCEGLI) { nella_lista(v->id, &da_mettere); torna_su(); return; }
    if (v->tipo != 'B') { apri(v); return; }
    if (suona_questo(v) && a_va()) { go(S_SA); return; }
    if (p->tipo == P_PREF || p->tipo == P_MIA || p->tipo == P_CRONO || (p->tipo == P_PAG && (p->che == 'A' || p->che == 'P'))) suona_pagina(p, i, 0); else suona_uno(v);
}
static void cuore(const struct voce *v) { static struct voce t; int i = trova(&pref, v->id); if (i >= 0) { togli(&pref, i); say("Tolto dai preferiti"); } else { t = *v; in_cima(&pref, &t, NV); say("Nei preferiti"); } scrivi_file(&pref); inval_all(); }
static void salva(struct pag *dove, const struct voce *v)
{
    static struct voce t; int i = trova(dove, v->id); if (i >= 0) { togli(dove, i); say(dove == &seguiti ? "Non lo segui più" : "Tolto dalla libreria"); } else { t = *v; in_cima(dove, &t, NV); say(dove == &seguiti ? "Lo trovi in Libreria, Artisti" : "Lo trovi in Libreria, Salvati"); }
    scrivi_file(dove); inval_all();
}
enum { X_DOPO, X_FONDO, X_PREF, X_LISTA, X_RADIO, X_ART, X_ALB, X_TOGLI, X_SALVA };
static int si_toglie(void) { return mq >= 0 ? mq != q_i : mp && (mp->tipo == P_MIA || mp == &crono); }
static int menu_voci(int fai, int due)          // quello che si puo' fare con la voce mv: quante righe; due colonne se sono tante
{
    int n = 0;
#define VOCE(k, t) { if (fai) add(B_SX + k, due && n & 1 ? 516 : due ? 256 : 262, 392 + (due ? n / 2 : n) * 62, due ? 252 : 500, 52, ST_NORM, t); n++; }
    if (mv.tipo == 'B') {
        if (mq < 0) { VOCE(X_DOPO, "Riproduci dopo questo"); VOCE(X_FONDO, "In fondo alla coda"); }
        VOCE(X_PREF, trova(&pref, mv.id) >= 0 ? "Togli dai preferiti" : "Nei preferiti"); VOCE(X_LISTA, "Aggiungi a playlist"); VOCE(X_RADIO, "Radio da questo brano");
        if (mv.aid[0]) VOCE(X_ART, "Vai all'artista"); if (mv.bid[0]) VOCE(X_ALB, "Vai all'album");
        if (si_toglie()) VOCE(X_TOGLI, mq >= 0 ? "Togli dalla coda" : "Togli da qui");
    } else if (mv.tipo == 'M') VOCE(X_TOGLI, SY_delete " Elimina la playlist")
    else if (mv.tipo != 'G') {
        VOCE(X_SALVA, mv.tipo == 'R' ? trova(&seguiti, mv.id) >= 0 ? "Non seguire più" : "Segui" : trova(&salvati, mv.id) >= 0 ? "Togli dalla libreria" : "Salva in Libreria");
        if (mv.tipo != 'R' && mv.aid[0]) VOCE(X_ART, "Vai all'artista");
    }
    return n;
}
static void menu_(void) { int n = menu_voci(0, 0), d = n > 3; n = menu_voci(1, d); add(B_NO, 262, 392 + (d ? (n + 1) / 2 : n) * 62, 500, 52, ST_TXT, "Annulla"); }
static void menu_apri(const struct voce *v, struct pag *p, int q)
{ int n; mv = *v; mp = p; mq = q; if (!(n = menu_voci(0, 0))) return; if (n > 3) n = (n + 1) / 2; ask_more(v->tipo == 'B' ? "Brano" : v->tipo == 'A' ? "Album" : v->tipo == 'R' ? "Artista" : "Playlist", 0, menu_, n * 62 - 66); strlcpy(dlg.l2, clip(&f_txt, v->tit, 500), sizeof dlg.l2); }
static void timer_(void)
{
    static const char *const t[] = {"15 minuti", "30 minuti", "45 minuti", "Un'ora", "Alla fine del brano", "Niente timer"}; int i;
    for (i = 0; i < 6; i++) add(B_STM + i, i & 1 ? 516 : 256, 392 + i / 2 * 62, 252, 52, ST_NORM, t[i]); add(B_NO, 262, 392 + 186, 500, 52, ST_TXT, "Annulla");
}
static void opzioni_(void)
{
    add(B_SO1, 262, 392, 500, 52, op_testi ? ST_ACC : ST_NORM, op_testi ? SY_check " Testi dei brani (LRCLIB)" : "Testi dei brani (LRCLIB): no"); add(B_SO2, 262, 454, 500, 52, op_salta ? ST_ACC : ST_NORM, op_salta ? SY_check " Salta le parti senza musica" : "Salta le parti senza musica: no");
    add(B_SO3, 262, 516, 500, 52, op_radio ? ST_ACC : ST_NORM, op_radio ? SY_check " Finita la coda, la radio" : "Finita la coda, la radio: no"); add(B_NO, 262, 578, 500, 52, ST_TXT, "Chiudi");
}
static void opzioni(void) { ask_more("Opzioni", "Servizi liberi: ricevono solo il titolo, o un codice.", opzioni_, 120); }
static void scegli(const struct voce *v)        // in quale playlist
{
    struct pag *p; int i; da_mettere = *v; leggi_liste(); p = apri_sopra(P_SCEGLI); strcpy(p->tit, "Aggiungi a playlist"); p->st = 2; p->n = liste.n; for (i = 0; i < p->n; i++) p->v[i] = liste.v[i]; uno_scaf(p); mostra(); if (!p->n) scrivi_inizio(2);
}
static void a_radio(const struct voce *v)       // si continua a sentire quello che c'e', se e' lui; poi quelli che gli somigliano
{
    static struct voce t; t = *v; if (!suona_questo(&t) || !a_va()) { suona_uno(&t); if (!op_radio) radio_chiedi(t.id, "", 0); } else { coda[0] = coda[q_i]; coda[0].ord = 0; q_n = 1; q_i = 0; q_pag = 0; segna(); radio_chiedi(t.id, "", 0); }
    say("La radio di questo brano è in coda"); inval_all();
}
static int act(int id)
{
    struct pag *p = cur(); int i;
    if (id == B_SPOT) { if (scr == S_SA) return 1; liv_c = 0; mostra(); return 1; }
    if (scr != S_SP && scr != S_SA) return 0;
    if (id >= B_STAB && id < B_STAB + 3) { i = id - B_STAB; if (i == tab && !liv) { p->s.v = 0; if (p->s.pos) scroll_to(&p->s, 0); else if (tab < 2) pag_carica(p); } tab = i; liv = liv_c = 0; mostra(); return 1; }
    if (id >= B_SSUG && id < B_SSUG + 12) { i = id - B_SSUG; cerca(in_[0] ? SG_[i] : rec[i], 0); return 1; }
    if (id >= B_SCHIP && id < B_SCHIP + 8) { i = id - B_SCHIP; if (p->tipo == P_CERCA) { p->sotto = i; pag_carica(p); } else if (!liv) { sub[tab] = i; mostra(); } return 1; }
    if (id >= B_SALT && id < B_SALT + NS) { i = id - B_SALT; if (i < p->ns) apri_con(p->sc + i); return 1; }
    if (id >= B_SSC && id < B_SSC + NS) return 1;
    if (id >= B_SV && id < B_SV + NV) { if (id - B_SV < p->n) tocca_voce(p, id - B_SV); return 1; }
    if (id >= B_SM && id < B_SM + NV) { if (id - B_SM < p->n) menu_apri(p->v + id - B_SM, p, -1); return 1; }
    if (id >= B_SQ && id < B_SQ + NV) { i = id - B_SQ; if (i == q_i) a_metti(!a_pausa); else if (i < q_n) a_suona(i); return 1; }
    if (id >= B_SQM && id < B_SQM + NV) { if (id - B_SQM < q_n) menu_apri(coda + id - B_SQM, 0, id - B_SQM); return 1; }
    if (id >= B_SL && id < B_SL + NT) { i = id - B_SL; if (i < tx_n && TX[i].ms >= 0) { a_vai(TX[i].ms); if (a_pausa) a_metti(0); tx_t = 0; } return 1; }
    if (id >= B_STM && id < B_STM + 6) { static const short m[] = {15, 30, 45, 60, 0, 0}; i = id - B_STM; tm_a = m[i] ? now_ms() + m[i] * 60000L : 0; tm_brano = i == 4; say(i == 5 ? "Timer spento" : i == 4 ? "Si ferma alla fine del brano" : "Il timer è partito"); inval_all(); return 1; }
    switch (id) {
    case B_SSRC: if (!ed) scrivi_inizio(1); break;
    case B_SOPZ: opzioni(); break;
    case B_SO1: op_testi ^= 1; op_scrivi(); tx_id[0] = 0; tx_n = 0; opzioni(); testo_chiedi(); break;
    case B_SO2: op_salta ^= 1; op_scrivi(); opzioni(); break;
    case B_SO3: op_radio ^= 1; op_scrivi(); opzioni(); break;
    case B_SRIP: pag_carica(p); break;
    case B_SPLAY: suona_pagina(p, -1, 0); break;
    case B_SCASO: suona_pagina(p, -1, 1); break;
    case B_SSALVA: { static struct voce t; memset(&t, 0, sizeof t); t.tipo = p->che; strcpy(t.id, p->id); strcpy(t.par, p->par); strlcpy(t.tit, p->tit, sizeof t.tit); strlcpy(t.nota, p->sot, sizeof t.nota); strcpy(t.img, p->img); salva(raccolta(p), &t); } break;
    case B_SRADIO: if (scr == S_SA) { if (ora()) a_radio(ora()); } else { q_n = 0; q_i = -1; q_pag = 0; a_fermo(); a_da = 0; radio_chiedi("", p->radio, 1); say("Cerco i brani della radio…"); inval_all(); } break;
    case B_SNUOVA: scrivi_inizio(2); break;
    case B_SVUOTA: ask(B_SVUOTA, "Svuotare l'elenco?", "I brani ascoltati finora vengono dimenticati.", "Svuota", 1); break;
    case B_SELIM: ask(B_SELIM, "Eliminare la playlist?", "I brani restano su YouTube Music.", "Elimina", 1); break;
    case B_SMINI: go(S_SA); testo_chiedi(); break;
    case B_SPREV: a_salta(-1); break;
    case B_STOC: a_metti(!a_pausa); break;
    case B_SNEXT: a_salta(1); break;
    case B_SMESC: mescola(!casuale); s_q.pos = 0; inval_all(); break;
    case B_SRIPE: ripeti = (ripeti + 1) % 3; segna(); say(ripeti == 1 ? "Ripete la coda" : ripeti ? "Ripete questo brano" : "Non ripete"); inval_all(); break;
    case B_SCUORE: if (ora()) cuore(ora()); break;
    case B_SCODA: al_testo = 0; inval_all(); break;
    case B_STESTO: al_testo = 1; tx_t = 0; testo_chiedi(); inval_all(); break;
    case B_STIMER: ask_more("Timer", "Fra quanto si ferma la musica", timer_, 120); break;
    case B_SALTRO: if (ora()) menu_apri(ora(), 0, q_i); break;
    case B_SART: if (ora() && ora()->aid[0]) apri_id('R', ora()->aid, ora()->art); break;
    case B_SX + X_DOPO: case B_SX + X_FONDO: if (accoda(&mv, id == B_SX + X_DOPO)) { say(id == B_SX + X_DOPO ? "Viene subito dopo" : "In fondo alla coda"); if (q_n == 1) a_suona(0); } else say("La coda è piena"); inval_all(); break;
    case B_SX + X_PREF: cuore(&mv); break;
    case B_SX + X_LISTA: scegli(&mv); break;
    case B_SX + X_RADIO: a_radio(&mv); break;
    case B_SX + X_ART: apri_id('R', mv.aid, mv.art); break;
    case B_SX + X_ALB: apri_id('A', mv.bid, mv.alb); break;
    case B_SX + X_SALVA: salva(mv.tipo == 'R' ? &seguiti : &salvati, &mv); break;
    case B_SX + X_TOGLI:
        if (mv.tipo == 'M') { ask(B_SX + X_TOGLI, "Eliminare la playlist?", "I brani restano su YouTube Music.", "Elimina", 1); break; }
        if (mq >= 0) { if (mq < q_n && !strcmp(coda[mq].id, mv.id)) coda_togli(mq); } else if (mp) { togli(mp, trova(mp, mv.id)); scrivi_file(mp); }
        inval_all(); break;
    default: return 0;
    }
    return 1;
}
static int conf_(int a)
{
    char f[200]; struct pag *p = cur(); const char *n = a == B_SELIM ? p->id : mv.id;
    if (a == B_SVUOTA) { crono.n = crono.s.pos = 0; scrivi_file(&crono); inval_all(); return 1; }
    if (a != B_SELIM && a != B_SX + X_TOGLI) return 0;
    if (a == B_SELIM && p->tipo != P_MIA) return 1;
    snprintf(f, sizeof f, SP_DIR "/playlist/%s.txt", n); unlink(f); leggi_liste(); if (a == B_SELIM) torna_su(); else mostra(); return 1;
}
static int back_(void)
{
    if (scr == S_SA) { mostra(); return 1; }
    if (ed) { scrivi_fine(); return 1; }
    if (liv) { if (--liv < liv_c) return liv_c = 0; mostra(); return 1; }
    if (sub[0] && !tab) { sub[0] = 0; mostra(); return 1; }
    if (tab) { tab = 0; mostra(); return 1; }
    return 0;
}

// ---------------------------------------------------------- il dito: gli scaffali di lato, il cursore, i brani della coda da spostare
static int ca_k = -1, ca_x0, ca_x, ca_v; static long ca_t; static struct pag *ca_p; static int ca_g;      // lo scaffale preso; ca_g: quello che va avanti da solo dopo aver alzato il dito
static void ca_inval(void) { inval(0, TOPH, W, (mini_c_e() ? NAVY - MINH : NAVY) - TOPH); }
static int ca_va(struct pag *p, int k, int x) { struct scaf *s; int m; if (p != cur() || k >= p->ns) return 0; s = p->sc + k; m = imax(0, largo(p, s) - W); x = imax(0, imin(m, x)); if (x == s->x) return 0; s->x = x; ca_inval(); return 1; }
static void ca_tick(void)
{
    static long t; long d = t_ms - t; t = t_ms; if (ca_k >= 0 || !ca_v) return;
    d = imax(1, imin(60, d)); if (scr != S_SP || !ca_va(ca_p, ca_g, ca_p->sc[ca_g].x + (int)(ca_v * d / 1000)) || iabs(ca_v) < 40) { ca_v = 0; return; }
    ca_v -= ca_v * (int)d / 340;
}
static int cursore(int x) { return imax(0, imin(1000, (x - AX - 6) * 1000 / 436)); }
static void q_segue(void)                       // il brano tenuto va dove sta il dito
{
    int k; if (q_tr < 0) return;
    if (q_ty < s_q.y + 30) scroll_to(&s_q, s_q.pos - 6); else if (q_ty > s_q.y + s_q.h - 30) scroll_to(&s_q, s_q.pos + 6);
    k = imax(0, imin(q_n - 1, (q_ty - s_q.y + s_q.pos) / 60)); if (k != q_tr) { coda_sposta(q_tr, k); q_tr = k; inval(s_q.x, s_q.y, s_q.w, s_q.h); }
}
static int touch_(int ev, int x, int y)
{
    struct pag *p = cur(); int i, k;
    if (ev == T_HOLD) {
        if (scr == S_SP && !ed && press >= B_SV && press < B_SV + p->n && p->tipo != P_SCEGLI) { menu_apri(p->v + press - B_SV, p, -1); return 1; }
        if (scr == S_SA && press >= B_SQ && press < B_SQ + q_n) { menu_apri(coda + press - B_SQ, 0, press - B_SQ); return 1; }
        return 0;
    }
    if (ev == T_GRAB) {
        if (scr == S_SA) { if (press < B_SQM || press >= B_SQM + q_n || al_testo) return 0; q_tr = press - B_SQM; q_ty = ty; inval(s_q.x, s_q.y, s_q.w, s_q.h); return 1; }
        if (ed || iabs(tx - d_x) <= iabs(ty - d_y)) return 0;
        if (press >= B_SSC && press < B_SSC + p->ns) k = press - B_SSC;
        else { i = press >= B_SM ? press - B_SM : press - B_SV; if (press < B_SV || i >= p->n) return 0; for (k = 0; k < p->ns && !(i >= p->sc[k].da && i < p->sc[k].da + p->sc[k].n); k++) ; if (k == p->ns) return 0; }
        i = modo(p, p->sc + k); if (i != M_LATO && i != M_COLONNE) return 0;
        ca_p = p; ca_k = k; ca_x0 = p->sc[k].x + x; ca_x = x; ca_t = t_ms; ca_v = 0; return 1;
    }
    if (ev == T_DOWN) {
        ca_v = 0; if (scr != S_SA || !ora() || a_durata < 1000 || x < AX - 10 || x >= AX + 458 || y < TY + 56 || y >= TY + 106) return 0;
        a_drag = cursore(x); a_barra(); return 1;
    }
    if (a_drag >= 0) { if (ev == T_MOVE) a_drag = cursore(x); else { i = a_drag; a_drag = -1; if (ev == T_UP) a_vai((int)((long long)a_durata * i / 1000)); } a_barra(); return 1; }
    if (q_tr >= 0) { q_ty = y; if (ev == T_MOVE) q_segue(); else { q_tr = -1; inval(s_q.x, s_q.y, s_q.w, s_q.h); } return 1; }
    if (ca_k >= 0) {
        if (ev == T_MOVE) { long d = t_ms - ca_t; if (d > 0) { ca_v = (ca_v + (ca_x - x) * 1000 / (int)imax(8, d)) / 2; ca_x = x; ca_t = t_ms; } ca_va(ca_p, ca_k, ca_x0 - x); }
        else { ca_g = ca_k; ca_k = -1; if (ev == T_CANCEL || t_ms - ca_t > 90 || iabs(ca_v) < 60) ca_v = 0; ca_v = imax(-4000, imin(4000, ca_v)); }
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------- il testo segue la musica
static int tx_meta = -1, tx_nostro;             // dove sta andando lo scorrimento; dove l'abbiamo lasciato noi: se e' altrove, l'ha mosso il dito
static void testo_tick(void)
{
    int i, p; if (scr != S_SA || !al_testo || !tx_n || TX[0].ms < 0 || !ora()) { tx_meta = -1; return; }
    if (s_t.pos != tx_nostro) { tx_nostro = s_t.pos; tx_t = t_ms; tx_meta = -1; }
    p = a_esatto() + 150; for (i = -1; i + 1 < tx_n && TX[i+1].ms <= p; i++) ;
    if (i != tx_ora) { tx_ora = i; inval(s_t.x, s_t.y, s_t.w, s_t.h); }
    if (tx_t && t_ms - tx_t < 4000) return;
    tx_t = 0; p = i < 0 ? 0 : imax(0, imin(s_t.max, TX[i].y - s_t.h / 3)); tx_meta = p == s_t.pos ? -1 : p;
    if (tx_meta >= 0) { static long u; if (t_ms - u >= 15) { u = t_ms; i = tx_meta - s_t.pos; scroll_to(&s_t, s_t.pos + (iabs(i) < 6 ? i : i / 6)); tx_nostro = s_t.pos; } }
}
static void leave_(int to) { ed = 0; q_tr = a_drag = -1; if (to == S_SP || to == S_SA) return; s_via = t_ms; if (q_sporca) coda_scrivi(); }
static void enter_(int from) { (void)from; s_via = 0; mi_due = 1; s_avvia(); if (scr == S_SP && !cur()->st) pag_carica(cur()); if (scr == S_SA) testo_chiedi(); }
static int riapri(int s) { if (s == S_SA && ora()) go(S_SA); else mostra(); return 1; }
static void turned_(void) { mi_due = 1; if (tx_n) testo_fine(); }
static void tick_(void)
{
    s_tick(); a_tick(); ca_tick(); testo_tick(); if (q_tr >= 0) q_segue(); mi_chiedi(); if (scr == S_SP && !ed) pag_altre(cur(), 0);
    if (ed && su_t && t_ms - su_t > 280) { su_t = 0; suggerisci(); }
}
static void second_(void)
{
    static int n; int via = scr != S_SP && scr != S_SA;
    if (q_sporca && ++n % 5 == 0) coda_scrivi();
    if (tm_a && scr == S_SA) nav_inval(428, 170);
    if (via && s_pid && !rq_radio && !rq_salti && s_via && t_ms - s_via > 45000) s_ferma();      // fuori dall'app: la memoria serve ad altri
    if (a_pausa && LE[cu].pid && a_ferma && now_ms() - a_ferma > 300000) { a_fermo(); segna(); }
}
static void morto(int pid) { int i; s_morto(pid); for (i = 0; i < 2; i++) if (pid && LE[i].pid == pid) l_leggi(i); }
static int busy_(void) { return (a_va() || rd_parti ? 4 : 0) | (ca_v || tx_meta >= 0 || q_tr >= 0 ? 2 : 0) | (scr == S_SA && al_testo && a_va()); }
static void hush_(void) { if (!a_io) { rd_parti = 0; a_metti(1); } }
static void sleep_(int on)
{
    if (on == 1) { if (!a_va() && !rd_parti) a_fermo(); if (q_sporca) coda_scrivi(); s_ferma(); s_via = t_ms; }         // al buio resta solo quello che suona
    else if (on == 2) { s_tick(); a_tick(); }
    else { mi_due = 1; if (scr == S_SP || scr == S_SA) { s_avvia(); if (scr == S_SP && !cur()->st) pag_carica(cur()); } }
}
static int line_(int where, char *o, int n) { if (where == L_LOCK || !a_va()) return 0; snprintf(o, n, "In ascolto: %s", ora()->tit); clip(&f_txt, o, 300); return strlen(o); }
static const char *title_(char *b, int n) { struct pag *p = cur(); if (scr == S_SA) return "In ascolto"; if (!liv || p->tipo == P_MIA) return "SpotifEight"; strlcpy(b, p->tipo == P_CERCA ? p->q : p->tit, n); return b; }
static void start_(void) { int i; for (i = 0; i < 9; i++) { pg[i].tipo = fisse[i]; pg[i].s.dir = -1; } op_leggi(); leggi_file(&pref); leggi_file(&seguiti); leggi_file(&salvati); leggi_file(&crono); leggi_liste(); rec_leggi(); coda_leggi(); }
static void save_(void) { if (ora() && a_usato) coda_scrivi(); }
static void stop_(void) { save_(); a_fermo(); rd_parti = 0; s_ferma(); }
static void close_(void) { stop_(); a_usato = 0; tm_a = tm_brano = 0; liv = liv_c = tab = ed = 0; pg[0].st = 0; }
static int kb_(void) { return scr == S_SP && ed; }
int sp_playing(void) { return a_va() || rd_parti; }
int sp_now(char *t, int n, const char **sub) { struct voce *v = ora(); if (!v || !a_usato) return 0; strlcpy(t, v->tit, n); *sub = v->art; return 1; }
void sp_toggle(void) { a_metti(!a_pausa); }
void sp_skip(int d) { a_salta(d); }
void sp_show(void) { go(S_SA); }
static const struct ap_word words[] = {{B_SPOT, "SpotifEight", "musica canzoni brani album artisti playlist radio testi"}, {0}};
APP = {APP_HEAD("spotifeight", "SpotifEight"), .home = B_SPOT, .ord = 61, .flags = APP_SALE, .scr = {S_SP, S_SA}, .words = words, .ev = {&a_ev, &s_ev}, .sym = &ic_graphic_eq, .hue = 4, .start = start_, .stop = stop_, .close = close_, .reopen = riapri,
    .save = save_, .leave = leave_, .enter = enter_, .layout = lay, .draw = draw_all, .title = title_, .action = act, .confirm = conf_, .back = back_, .kb = kb_, .key = key_, .scroller = scroller_, .touch = touch_, .turned = turned_, .tick = tick_, .second = second_, .reaped = morto,
    .busy = busy_, .line = line_, .hush = hush_, .sleep = sleep_};
