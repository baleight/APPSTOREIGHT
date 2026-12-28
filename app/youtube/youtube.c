// youtube.c - l'app YouTube. Fa tutto l'iPad, senza PC: il programma yt (../../youtube) parla con YouTube e decodifica i filmati, qui ci sono le
// schermate. I canali seguiti, la cronologia e i video salvati stanno nei Documenti, nella cartella YouTube, un file per ognuno: un account non serve.
#include "ipadui.h"
#include "icona.h"
#include "simboli.h"
#include "comune/gabbia.h"
#define YT_CART RUNDIR "/yt"                     // la cartella del programma yt, l'unica che vede (comune/gabbia.h); quella dei documenti e' YT_DIR
#define YT_MINI YT_CART "/yt.mini"
#define YTBIN PROG("youtube", "yt")
enum { S_YT = S_APP + 90, S_YV };
enum { B_YTAB = B_APP + 500, B_YSRC = B_YTAB + 3, B_YSUG, B_YCHIP = B_YSUG + 12, B_YCARD = B_YCHIP + 16, B_YSEG = B_YCARD + 120, B_YSAL, B_YDES, B_YCAN, B_YAUD, B_YQ, B_YRIP, B_YMINI, B_YMINX, B_YSVU, B_YDOPO, B_YM1, B_YM2, B_YM3, B_YTUTTI };
#include "elenchi.h"
#include "visore.h"
static int ed, su_nr, des_on; static char in_[120], SG_[12][80], rec[12][80]; static int in_l, su_k, rec_n; static long su_t; static struct scroll s_des = {.dir = -1};   // si sta scrivendo; i suggerimenti e le ultime ricerche; des_on: la descrizione intera
static struct voce mv; static struct pag *mp;   // la voce tenuta premuta, e la sua pagina

// ---------------------------------------------------------- pezzi
static int dis;                                 // 1 = si disegna, 0 = si dispongono i pulsanti: ogni parte della pagina e' scritta una volta sola
static int alto_, basso_;                       // fra dove e dove si vede la pagina che scorre
static void posa_t(int id, int x, int y, int w, int h, const char *t) { int a = imax(y, alto_), b = imin(y + h, basso_); if (b - a > 8) add(id, x, a, w, b - a, ST_ROW, t); }        // il testo di queste righe non si disegna: serve alle prove, e deve restare valido
static void posa(int id, int x, int y, int w, int h) { posa_t(id, x, y, w, h, ""); }
static void tasto(int id, int st, int x, int y, int w, int h, const char *t) { struct btn b = {x, y, w, h, id, st, t}; if (dis) draw_btn(&b); else posa_t(id, x, y, w, h, t); }
static int righe(const struct font *f, int x, int y, int w, int n, const char *s, unsigned c)    // a capo fra le parole, al massimo n righe: torna quante
{
    int k = 0;
    while (*s && k < n) {
        const char *p = s, *sp = 0, *q; char l[200]; int a = 0, m;
        while (*p && *p != 31 && p - s < 190) { q = p; a += find(f, utf8(&q))->adv; if (a > w && p > s) break; if (*p == ' ') sp = p; p = q; }
        if (*p && *p != 31 && sp) p = sp;
        if (k == n - 1 && *p) { while (*s == 31 || *s == ' ') s++; strlcpy(l, s, sizeof l); for (m = 0; l[m]; m++) if (l[m] == 31) l[m] = ' '; if (dis) text(f, x, y, clip(f, l, w), c); return n; }
        m = p - s; memcpy(l, s, m); l[m] = 0; if (dis && y < cy1 && y + f->h > cy0) text(f, x, y, l, c);
        y += f->h + 2; k++; s = *p == ' ' || *p == 31 ? p + 1 : p;
    }
    return k;
}
static void unisci(char *o, int n, const char *a, const char *b) { snprintf(o, n, "%s%s%s", a, a[0] && b[0] ? "  •  " : "", b); }
static void cerchio(int x, int y, int d, const char *id, const char *nome, unsigned fuori)       // l'immagine di un canale, o la sua iniziale
{
    const unsigned *m = mi_di(id, 88); char t[8]; const char *e = nome; unsigned k = 0; const char *p;
    if (m && d == 88) { mi_copia(m, x, y, 88, 88); tondo(x, y, 88, fuori); return; }
    if (m) {                                    // piu' piccola: un pixel ogni tanti
        int i, j; for (j = imax(0, cy0 - y); j < imin(d, cy1 - y); j++) for (i = imax(0, cx0 - x); i < imin(d, cx1 - x); i++) { const unsigned *q = m + j * 87 / d * MW + i * 87 / d; bb[(y + j) * W + x + i] = mix(mix(q[0], q[1], 128), mix(q[MW], q[MW+1], 128), 128); }
        tondo(x, y, d, fuori); return;
    }
    for (p = nome; *p; p++) k = k * 31 + (unsigned char)*p;
    utf8(&e); strlcpy(t, nome, imin(sizeof t, e - nome + 1)); if (t[0] >= 'a' && t[0] <= 'z') t[0] -= 32;
    rrect(x, y, d, d, d / 2, as_icon[k % AS_HUES][as_dk][0], 256); textc(d > 60 ? &f_big : &f_lab, x, y, d, d, t, as_icon[k % AS_HUES][as_dk][1]);
}

// ---------------------------------------------------------- una carta: miniatura, titolo, canale. Tre per riga, due in verticale
#define COLS (PORT ? 2 : 3)
#define CW (PORT ? 360 : 320)
#define CTH (PORT ? 202 : 180)
#define CH_ (CTH + 112)
static int seguito(const char *cid) { return can_dove(cid) >= 0; }
static void targhetta(int x1, int y1, const char *s, unsigned bg, int a) { int w = width(&f_small, s) + 12; if (s[0]) { rrect(x1 - w, y1 - 22, w, 22, 6, bg, a); text(&f_small, x1 - w + 6, y1 - 20, s, 0xffffff); } }
static void immagine(const struct voce *v, int x, int y, int w, int h, int r, int id)            // la miniatura, coi suoi segni
{
    const unsigned *m = mi_di(v->id, w); int k = mostra_di(v), viva = !strcmp(v->dur, "In diretta") || !strcmp(v->dur, "In arrivo");
    if (m) mi_copia(m, x, y, w, h); else { fill(x, y, w, h, C(BOX_HIGH)); sym(x + (w - 24) / 2, y + (h - 24) / 2, v->tipo == 'P' ? SY_library_books : SY_movie, C(OUTLINE)); }
    if (down_on(id)) fill_a(x, y, w, h, C(ON_SURFACE), 40);
    if (k) { fill(x, y + h - 5, w, 5, mix(0, 0xffffff, 90)); fill(x, y + h - 5, imax(8, w * k / 1000), 5, C(ERROR_BAR)); }
    if (v->tipo == 'P') targhetta(x + w - 8, y + h - 8, v->dur[0] ? v->dur : "Playlist", 0, 190);
    else targhetta(x + w - 8, y + h - (k ? 12 : 8), v->dur, viva ? RGB(186, 26, 26) : 0, viva ? 256 : 190);
    frame(x, y, w, h, r, C(SURFACE));
}
static void carta(const struct voce *v, int id, int x, int y)
{
    char t[110]; int w = CW, n;
    if (!dis) { posa(id, x, y, w, CH_ - 12); return; }
    if (y >= cy1 || y + CH_ <= cy0 || x >= cx1 || x + w <= cx0) return;
    if (v->tipo == 'C') {
        rrect(x, y, w, CH_ - 14, 16, down_on(id) ? held(C(CARD), C(ON_SURFACE)) : C(CARD), 256); cerchio(x + w / 2 - 44, y + 26, 88, v->id, v->tit, down_on(id) ? held(C(CARD), C(ON_SURFACE)) : C(CARD));
        textc(&f_lab, x + 12, y + 128, w - 24, 26, clip(&f_lab, v->tit, w - 24), C(ON_SURFACE)); textc(&f_small, x + 12, y + 156, w - 24, 22, clip(&f_small, v->vis, w - 24), C(ON_SURFACE_VAR));
        if (seguito(v->id)) textc(&f_small, x + 12, y + 184, w - 24, 22, di_google(v->id) ? SY_check " Dal tuo account Google" : SY_check " Iscritto", C(ACCENT));
        return;
    }
    immagine(v, x, y, w, CTH, 12, id); y += CTH + 8;
    n = righe(&f_lab, x + 2, y, w - 8, 2, v->tit, C(ON_SURFACE)); y += n * 23 + 2;
    text(&f_small, x + 2, y, clip(&f_small, v->can, w - 8), C(ON_SURFACE_VAR)); unisci(t, sizeof t, v->vis, v->qua); text(&f_small, x + 2, y + 19, clip(&f_small, t, w - 8), C(ON_SURFACE_VAR));
}
static void riga(const struct voce *v, int id, int x, int y, int w)            // piu' piccola, accanto al filmato
{
    int n; char t[110]; if (!dis) { posa(id, x, y, w, 98); return; }
    if (y >= cy1 || y + 100 <= cy0) return;
    immagine(v, x, y, 160, 90, 8, id); x += 170; w -= 172;
    n = righe(&f_small, x, y, w, 3, v->tit, C(ON_SURFACE)); y += n * 20 + 1; text(&f_small, x, y, clip(&f_small, v->can, w), C(ON_SURFACE_VAR));
    if (n < 3) { unisci(t, sizeof t, v->vis, v->qua); text(&f_small, x, y + 19, clip(&f_small, t, w), C(ON_SURFACE_VAR)); }
}

// ---------------------------------------------------------- le pagine: in cima la testata, che scorre con le carte
static int chip(int i, int x, int y, int on, const char *t) { int w = width(&f_lab, t) + 28; tasto(B_YCHIP + i, on ? ST_CHON : ST_CHIP, x, y, w, 48, t); return x + w + 8; }
static void casella(int y) { if (dis) find_box(B_YSRC, 12, y, W - 24, 48, ed ? in_ : cur()->tipo == P_CERCA ? cur()->q : "", "Cerca su YouTube", ed); else posa(B_YSRC, 12, y, W - 24, 48); }
static int testata(struct pag *p, int y)        // torna quanto e' alta
{
    int i, x = 16, h = 112; static char t[80];
    switch (p->tipo) {
    case P_ESPLORA: case P_CERCA:
        casella(y + 8);
        if (p->tipo == P_CERCA) for (i = 0; i < 6; i++) x = chip(i, x, y + 60, p->sotto == i, FILTRI[i].nome);
        else for (i = 0; i < NTEMI; i++) if (i != 1 || cro.n) { if (x + width(&f_lab, TEMI[i].nome) + 28 > W - 12) break; x = chip(i, x, y + 60, p->sotto == i, TEMI[i].nome); }
        return h;
    case P_NOVITA: case P_CANALI: x = chip(0, x, y + 6, p->tipo == P_NOVITA, "Novità"); snprintf(t, sizeof t, can.n ? "Canali: %d" : "Canali", can.n); chip(1, x, y + 6, p->tipo == P_CANALI, t); return 62;
    case P_CRONO: case P_SALVATI:
        x = chip(0, x, y + 6, p->tipo == P_CRONO, "Cronologia"); chip(1, x, y + 6, p->tipo == P_SALVATI, "Guarda più tardi");
        if (p->n) tasto(B_YSVU, ST_TXT, W - 16 - 130, y + 6, 130, 48, SY_delete_sweep " Svuota"); return 62;
    case P_CANALE:
        if (dis) { cerchio(20, y + 10, 72, p->id, p->tit, C(SURFACE)); text(&f_title, 108, y + 20, clip(&f_title, p->tit, W - 320), C(ON_SURFACE)); text(&f_txt, 108, y + 50, clip(&f_txt, p->isc, W - 320), C(ON_SURFACE_VAR)); }
        tasto(B_YSEG, seguito(p->id) ? ST_NORM : ST_ACC, W - 16 - 160, y + 22, 160, 48, seguito(p->id) ? SY_check " Iscritto" : "Iscriviti"); return 96;
    default:
        if (dis) { text(&f_title, 20, y + 10, clip(&f_title, p->tit, W - 270), C(ON_SURFACE)); text(&f_txt, 20, y + 38, clip(&f_txt, p->isc, W - 270), C(ON_SURFACE_VAR)); }
        if (p->n) tasto(B_YTUTTI, ST_ACC, W - 16 - 200, y + 12, 200, 48, SY_play_arrow_f " Guarda tutti"); return 74;
    }
}
static int testa_h(struct pag *p) { return p->tipo == P_ESPLORA || p->tipo == P_CERCA ? 112 : p->tipo == P_CANALE ? 96 : p->tipo == P_LISTA ? 74 : 62; }
static void vuota(struct pag *p, int y)         // niente da mostrare: perche', e che cosa si puo' fare
{
    static const struct { const char *s, *t, *u; } q[] = {[P_ESPLORA] = {SY_movie, "Niente da mostrare", "Prova con un altro argomento."}, [P_NOVITA] = {SY_podcasts, "Nessuna novità", "Apri un canale e tocca Iscriviti: i suoi nuovi video compaiono qui."},
        [P_CANALI] = {SY_podcasts, "Non segui ancora nessun canale", "Apri un canale e tocca Iscriviti: resta tutto sull'iPad."}, [P_CRONO] = {SY_history, "Non hai ancora guardato niente", "I video che guardi restano solo su questo iPad."},
        [P_SALVATI] = {SY_schedule, "Nessun video da parte", "Tieni premuto un video, poi Guarda più tardi."}, [P_CERCA] = {SY_search_off, "Nessun risultato", "Prova con altre parole."}, [P_CANALE] = {SY_movie, "Nessun video", 0}, [P_LISTA] = {SY_movie, "Playlist vuota", 0}};
    int m = y + imax(20, (NAVY - y) / 2 - 130);
    if (dis) empty(m, p->err[0] ? SY_wifi_off : q[p->tipo].s, p->err[0] ? p->err : q[p->tipo].t, p->err[0] ? wifi_on() ? "Riprova fra poco." : "Serve il Wi-Fi: si accende in Rete." : q[p->tipo].u);
    if (dis && p->tipo == P_CANALI) para(&f_txt, W / 2 - 300, m + 180, 600, "Quelle che hai già su YouTube si portano qui senza collegare niente: da takeout.google.com si scarica il file iscrizioni.csv, poi lo si mette nei Documenti e si riapre l'app.", C(ON_SURFACE_VAR));
    if (p->err[0]) tasto(B_YRIP, ST_NORM, W / 2 - 80, m + 176, 160, 48, SY_refresh " Riprova");
}
static void pagina(void)
{
    struct pag *p = cur(); int i, y = TOPH - p->s.pos, h = testata(p, y), x, sy0 = cy0; y += h + 4;
    if (!p->n && p->st == 1) {                  // in attesa: la forma di quello che arrivera'
        for (i = 0; dis && i < COLS * 3; i++) { x = 16 + i % COLS * (CW + 16); h = y + i / COLS * CH_; rrect(x, h, CW, CTH, 12, C(BOX_HIGH), 256); rrect(x + 2, h + CTH + 12, CW - 60, 14, 7, C(BOX_HIGH), 256); rrect(x + 2, h + CTH + 36, CW / 2, 14, 7, C(BOX_HIGH), 256); }
        return;
    }
    if (!p->n) { vuota(p, y); return; }
    for (i = 0; i < p->n; i++) { h = y + i / COLS * CH_; if (h < basso_ && h + CH_ > alto_) carta(p->v + i, B_YCARD + i, 16 + i % COLS * (CW + 16), h); }
    h = y + (p->n + COLS - 1) / COLS * CH_; if (dis && p->st == 3) textc(&f_txt, 0, h - 6, W, 40, "Carico altri video…", C(ON_SURFACE_VAR));
    (void)sy0;
}
static int pagina_h(struct pag *p) { return testa_h(p) + 4 + (p->n + COLS - 1) / COLS * CH_ + (p->st == 3 ? 40 : 0); }

// ---------------------------------------------------------- cercare
static void sug_riga(int n, char *l)
{
    char *f[12]; int i, k; if (n != su_nr || !ed) return;
    k = l[0] ? nw_fields(l, f, 12) : 0; for (su_k = i = 0; i < k; i++) if (f[i][0]) strlcpy(SG_[su_k++], f[i], sizeof SG_[0]);
    inval_all();
}
static void rec_leggi(void) { char b[1100], *l, *e; b[0] = 0; rdfile(YT_DIR "/ricerche.txt", b, sizeof b); for (rec_n = 0, l = b; *l && rec_n < 12; l = e) { if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l); if (*l) strlcpy(rec[rec_n++], l, sizeof rec[0]); } }
static void rec_scrivi(void) { char b[1100]; int i, n = 0; for (i = 0; i < rec_n; i++) n += snprintf(b + n, sizeof b - n, "%s\n", rec[i]); mkdir(DOCDIR, 0755); mkdir(YT_DIR, 0755); put_file(YT_DIR "/ricerche.txt", b, n); }
static int liv_c, v_da;                         // a che livello sta la ricerca chiesta da Cerca, e se il filmato l'ha aperto un'altra app: da li' Indietro torna da lei
static struct pag *apri_sopra(int tipo)         // una pagina nuova sopra quella di adesso
{
    if (liv == 3) { memmove(ST, ST + 1, 2 * sizeof ST[0]); liv--; if (liv_c) liv_c--; }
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
static void suggerisci(void) { char c[160]; if (!in_[0]) { su_k = 0; return; } su_nr = ++sq; snprintf(c, sizeof c, "U %d %s\n", su_nr, in_); s_cmd(c); }
static void scrivi_inizio(void) { strlcpy(in_, cur()->tipo == P_CERCA ? cur()->q : "", sizeof in_); in_l = strlen(in_); ed = 1; su_k = 0; shift = 0; if (scr != S_YT) go(S_YT); s_avvia(); if (in_l) suggerisci(); inval_all(); }
static void ricerca(void)                       // mentre si scrive: la casella, e sotto i suggerimenti o le ultime ricerche
{
    int i, n = in_[0] && su_k ? su_k : in_[0] ? 0 : rec_n, y = TOPH + 64;
    casella(TOPH + 8); if (!n && dis && !in_[0]) textc(&f_txt, 0, y + 40, W, 30, "Scrivi che cosa cerchi, poi Invio", C(ON_SURFACE_VAR));
    for (i = 0; i < n && y + 48 <= KBY; i++, y += 48) {
        if (!dis) { posa(B_YSUG + i, 12, y, W - 24, 48); continue; }
        veil(B_YSUG + i, 12, y, W - 24, 48, 12); sym(30, y + 12, in_[0] ? SY_search : SY_history, C(ON_SURFACE_VAR)); text(&f_txt, 72, y + 13, clip(&f_txt, in_[0] ? SG_[i] : rec[i], W - 130), C(ON_SURFACE));
    }
}
static void key_(const struct keydef *k, int sp, int c)
{
    if (sp) { if (k->a == K_HIDE) { scrivi_fine(); return; } if (k->a == K_DEL) in_[in_l = 0] = 0; else return; }
    else if (c == '\r') { cerca(in_, cur()->tipo == P_CERCA ? cur()->sotto : 0); return; }
    else if (c == 127) { while (in_l && (in_[in_l-1] & 0xC0) == 0x80) in_l--; if (in_l) in_l--; in_[in_l] = 0; }
    else if (c >= 32 && in_l < 100) in_l += u8put(in_ + in_l, c), in_[in_l] = 0;
    su_t = t_ms; if (!in_[0]) su_k = 0;
    inval(0, TOPH, W, KBY - TOPH);
}

// ---------------------------------------------------------- la pagina del filmato: titolo, canale, descrizione; accanto, o sotto, i video simili
static int info(int x, int y, int w, int lungo)       // torna quanto e' alta; lungo: quante righe di descrizione
{
    int y0 = y, n; char t[160], u[80]; unsigned c = C(ON_SURFACE), d = C(ON_SURFACE_VAR); int s = seguito(vv.cid), g = trova(&sal, vv.id) >= 0;
    n = righe(&f_title, x, y, w, 2, vv.tit[0] ? vv.tit : "Carico…", c); y += imax(1, n) * 28 + 2;
    unisci(u, sizeof u, vd.vis[0] ? vd.vis : vv.vis, vd.dat[0] ? vd.dat : vv.qua); if (vd.pia[0]) snprintf(t, sizeof t, "%s  •  %s mi piace", u, vd.pia); else strcpy(t, u);
    if (dis) text(&f_small, x, y, clip(&f_small, t, w), d); y += 26;
    if (dis && vv.can[0]) { cerchio(x, y + 2, 44, vv.cid, vv.can, C(SURFACE)); text(&f_lab, x + 54, y + (vd.isc[0] ? 2 : 13), clip(&f_lab, vv.can, w - 54 - 290), down_on(B_YCAN) ? C(ACCENT) : c); if (vd.isc[0]) text(&f_small, x + 54, y + 25, clip(&f_small, vd.isc, w - 54 - 290), d); }
    if (!dis && vv.cid[0]) posa(B_YCAN, x, y, w - 290, 48);
    if (vv.cid[0]) tasto(B_YSEG, s ? ST_NORM : ST_ACC, x + w - 280, y, 136, 48, s ? SY_check " Iscritto" : "Iscriviti");
    tasto(B_YSAL, g ? ST_NORM : ST_OUT, x + w - 136, y, 136, 48, g ? SY_check " Salvato" : SY_bookmark " Salva"); y += 56;
    if (vd.des[0] && lungo > 0) {
        n = dis ? 0 : 1; if (dis) { int q = dis; dis = 0; n = righe(&f_small, 0, 0, w - 28, lungo, vd.des, 0); dis = q; rrect(x, y, w, n * 20 + 18, 12, down_on(B_YDES) ? held(C(BOX_HIGH), c) : C(BOX_HIGH), 256); righe(&f_small, x + 14, y + 9, w - 28, lungo, vd.des, c); }
        else { n = righe(&f_small, 0, 0, w - 28, lungo, vd.des, 0); posa(B_YDES, x, y, w, n * 20 + 18); }
        y += n * 20 + 26;
    }
    return y - y0;
}
static int info_h(int w, int lungo) { int q = dis, h, a = alto_, b = basso_, k = nb; dis = 0; alto_ = basso_ = 0; h = info(0, 0, w, lungo); alto_ = a; basso_ = b; nb = k; dis = q; return h; }
static void simili(int x, int y, int w, int cols)
{
    int i, l = (w - (cols - 1) * 16) / cols;
    if (!corr.n) { if (dis && corr.st == 1) for (i = 0; i < 6; i++) { int a = x + i % cols * (l + 16), b = y + i / cols * 102; rrect(a, b, 160, 90, 8, C(BOX_HIGH), 256); rrect(a + 170, b + 6, l - 190, 12, 6, C(BOX_HIGH), 256); rrect(a + 170, b + 28, l - 230, 12, 6, C(BOX_HIGH), 256); }
        else if (dis && corr.err[0]) textc(&f_txt, x, y + 40, w, 30, clip(&f_txt, corr.err, w), C(ON_SURFACE_VAR)); return; }
    for (i = 0; i < corr.n; i++) { int b = y + i / cols * 102; if (b < basso_ && b + 102 > alto_) riga(corr.v + i, B_YCARD + i, x + i % cols * (l + 16), b, l); }
}
static int testo_h(int w) { int q = dis, n; dis = 0; n = righe(&f_txt, 0, 0, w, 400, vd.des, 0); dis = q; return n * (f_txt.h + 2); }
static void guardando(void)
{
    int y = TOPH + vy + vh + 50, sy0 = cy0, sy1 = cy1, h;
    if (dis) { v_disegna(); v_cursore(); }
    if (v_fin) {                                // sopra il filmato finito
        int m = TOPH + vy + vh / 2, c = vx + vw / 2; const struct voce *d = v_err[0] ? 0 : v_dopo();
        alto_ = TOPH; basso_ = NAVY; tasto(B_VPAUSE + 1000, ST_NORM, c - (d ? 176 : 84), m + 2, 168, 48, v_err[0] ? SY_refresh " Riprova" : SY_replay " Rivedi"); if (d) tasto(B_YDOPO, ST_ACC, c + 8, m + 2, 168, 48, SY_play_arrow_f " Guarda");
    }
    if (v_pieno) return;
    if (!PORT) {
        alto_ = y; basso_ = NAVY; info(vx, y + 2, vw, imax(0, (NAVY - y - info_h(vw, 0) - 34) / 20));
        alto_ = TOPH; if (dis) { cx0 = imax(cx0, 668); if (cx0 >= cx1) return; }
        if (des_on) { if (dis) righe(&f_txt, 680, TOPH + 64 - s_des.pos, 324, 400, vd.des, C(ON_SURFACE)); if (dis) fill(668, TOPH, W - 668, 56, C(SURFACE)); if (dis) text(&f_title, 680, TOPH + 16, "Descrizione", C(ON_SURFACE)); tasto(B_YDES, ST_ICO, W - 64, TOPH + 6, 48, 48, SY_close); }
        else simili(672, TOPH + 8 - corr.s.pos, 340, 1);
        return;
    }
    alto_ = y; basso_ = NAVY; if (dis) { cy0 = imax(cy0, y); if (cy0 >= cy1) { cy0 = sy0; return; } }
    y -= corr.s.pos; h = info(16, y + 2, 736, des_on ? 400 : 3); simili(16, y + h + 10, 736, 2);
    cy0 = sy0; cy1 = sy1;
}

// ---------------------------------------------------------- disposizione e disegno
static void misure(void)                        // quanto scorre quello che si vede
{
    struct pag *p = scr == S_YV ? &corr : cur();
    p->s.dir = -1;
    if (scr == S_YV) {
        posto();
        if (PORT) { int y = TOPH + vy + vh + 50; p->s.x = 0; p->s.y = y; p->s.w = W; p->s.h = NAVY - y; p->s.max = imax(0, info_h(736, des_on ? 400 : 3) + 14 + (p->n + 1) / 2 * 102 - p->s.h); }
        else { p->s.x = 668; p->s.y = TOPH; p->s.w = W - 668; p->s.h = NAVY - TOPH; p->s.max = imax(0, p->n * 102 + 16 - p->s.h); s_des.x = 668; s_des.y = TOPH; s_des.w = W - 668; s_des.h = p->s.h; s_des.max = imax(0, testo_h(324) + 90 - s_des.h); }
    } else { posto(); p->s.x = 0; p->s.y = TOPH; p->s.w = W; p->s.h = NAVY - TOPH; p->s.max = imax(0, pagina_h(p) - p->s.h); }
    if (p->st == 2 || p->st == 3) p->s.pos = imin(p->s.pos, p->s.max);
}
static void lay(void)
{
    static char q[24]; int i;
    dis = 0; misure(); alto_ = TOPH; basso_ = kb_on() ? KBY : NAVY;
    if (scr == S_YV) {
        int st = v_fin || !v_pid ? ST_DIS : ST_TXT, w = v_solo;
        guardando();
        nav(B_VPAUSE, 292, 126, ST_ACC, v_fin ? v_err[0] ? SY_refresh " Riprova" : SY_replay " Rivedi" : v_pause || !v_pid ? SY_play_arrow_f " Riprendi" : SY_pause_f " Pausa");
        nav(B_VM10, 422, 78, st, "-10 s"); nav(B_VP10, 504, 78, st, "+10 s"); nav(B_YAUD, 586, 142, w ? ST_NORM : ST_TXT, SY_headphones " Solo audio");
        if (v_vuole) snprintf(q, sizeof q, "%dp", v_vuole); else strcpy(q, "Auto"); nav(B_YQ, 732, 72, w || !v_alt ? ST_DIS : st, q); nav(B_VSIZE, 808, 208, w ? ST_DIS : ST_TXT, v_pieno ? SY_fullscreen_exit " Schermo piccolo" : SY_fullscreen " Schermo grande");
        return;
    }
    if (ed) { ricerca(); return; }
    if (v_piccolo()) { alto_ = TOPH; add(B_YMINX, vx + vw - 48, TOPH + vy - 48, 56, 48, ST_ROW, ""); add(B_YMINI, vx - 8, TOPH + vy - 48, vw + 16, vh + 56, ST_ROW, ""); }
    pagina();
    for (i = 0; i < 3; i++) nav(B_YTAB + i, 292 + i * 184, 176, i == tab && !liv ? ST_NORM : ST_TXT, i == 0 ? SY_movie " Esplora" : i == 1 ? SY_podcasts " Iscrizioni" : SY_library_books " Raccolta");
    nav(B_YSRC, 844, 172, ST_TXT, SY_search " Cerca");
}
static void draw_all(void)
{
    int sy0 = cy0, sy1 = cy1, sx0 = cx0, sx1 = cx1;
    dis = 1; alto_ = TOPH; basso_ = kb_on() ? KBY : NAVY;
    if (scr == S_YV) { if (v_pieno) fill(0, TOPH, W, NAVY - TOPH, 0); guardando(); cx0 = sx0; cx1 = sx1; cy0 = sy0; cy1 = sy1; if (!v_pieno && !PORT) bar(des_on ? &s_des : &corr.s); else if (!v_pieno) bar(&corr.s); dis = 0; return; }
    if (ed) ricerca(); else { pagina(); bar(&cur()->s); }
    if (v_piccolo()) {
        int x = vx - 8, y = TOPH + vy - 48; rrect(x, y, vw + 16, vh + 56, 16, C(BOX_HIGHEST), 256); text(&f_lab, vx + 6, y + 14, clip(&f_lab, vv.tit, vw - 66), C(ON_SURFACE)); sym(vx + vw - 34, y + 12, SY_close, C(ON_SURFACE)); v_disegna();
    }
    dis = 0;
}
static struct scroll *scroller_(void) { return scr == S_YV ? v_pieno ? 0 : des_on && !PORT ? &s_des : &corr.s : ed ? 0 : &cur()->s; }

// ---------------------------------------------------------- le miniature che servono adesso
static void mi_arrivata(int i)
{
    int k, w = MI[i].w; struct pag *p = scr == S_YV ? &corr : cur();
    if (!strcmp(MI[i].k, vv.id) && !v_got) v_inval();
    if (scr == S_YT && !ed && w != 160) { if (p->tipo == P_CANALE && w == 88) { inval(0, TOPH, 100, 100); return; } k = trova(p, MI[i].k); if (k >= 0) { int y = TOPH - p->s.pos + testa_h(p) + 4 + k / COLS * CH_; if (y < NAVY && y + CTH > TOPH) inval(16 + k % COLS * (CW + 16), imax(TOPH, y), CW, imin(NAVY, y + CTH) - imax(TOPH, y)); } }
    else if (scr == S_YV && !v_pieno) inval_all();
}
static void mi_chiedi(void)                     // quelle che si vedono e la riga dopo
{
    static int o_pos, o_n, o_w, o_scr, o_ed; static struct pag *o_p; struct pag *p = scr == S_YV ? &corr : cur(); int i, y, ch;
    if ((scr != S_YT && scr != S_YV) || asleep) return;
    if (!mi_due && o_p == p && o_pos == p->s.pos && o_n == p->n && o_w == W && o_scr == scr && o_ed == ed) return;
    if (iabs(p->s.v) > 2600) return;            // scorre veloce: quelle che passano non servono
    mi_due = 0; o_p = p; o_pos = p->s.pos; o_n = p->n; o_w = W; o_scr = scr; o_ed = ed;
    if (v_c_e() && !v_got && mi_trova(vv.id, 320) < 0 && mi_trova(vv.id, 360) < 0) mi_vuole(&vv, 320, 180); else if (v_c_e()) { if ((i = mi_trova(vv.id, 320)) >= 0 || (i = mi_trova(vv.id, 360)) >= 0) MI[i].t = t_ms; }
    if (scr == S_YV) {
        int cols = PORT ? 2 : 1, y0 = PORT ? info_h(736, des_on ? 400 : 3) + 12 : 8; static struct voce c;
        if (vd.img[0]) { memset(&c, 0, sizeof c); c.tipo = 'C'; strcpy(c.id, vv.cid); strcpy(c.img, vd.img); mi_vuole(&c, 88, 88); }
        if (!v_pieno) for (i = 0; i < p->n; i++) { y = y0 + i / cols * 102 - p->s.pos; if (y > -102 && y < p->s.h + 150) mi_vuole(p->v + i, 160, 90); }
        return;
    }
    if (ed) return;
    if (p->tipo == P_CANALE && p->img[0]) { static struct voce c; memset(&c, 0, sizeof c); c.tipo = 'C'; strcpy(c.id, p->id); strcpy(c.img, p->img); mi_vuole(&c, 88, 88); }
    for (ch = CH_, i = 0; i < p->n; i++) { y = testa_h(p) + 4 + i / COLS * ch - p->s.pos; if (y > -ch && y < p->s.h + ch / 2) { if (p->v[i].tipo == 'C') mi_vuole(p->v + i, 88, 88); else mi_vuole(p->v + i, CW, CTH); } }
}

// ---------------------------------------------------------- toccare
static void segui(const char *cid, const char *nome, const char *isc, const char *img)
{
    static struct voce c; int i = can_dove(cid); if (!cid[0]) return;
    if (di_google(cid)) { say("È nel tuo account Google: si toglie da YouTube, sul telefono"); return; }
    if (i >= 0) { togli(&can, i); say("Iscrizione tolta"); }
    else { memset(&c, 0, sizeof c); c.tipo = 'C'; strlcpy(c.id, cid, sizeof c.id); strlcpy(c.tit, nome, sizeof c.tit); strlcpy(c.cid, cid, sizeof c.cid); strlcpy(c.vis, isc, sizeof c.vis); strlcpy(c.img, img, sizeof c.img); in_cima(&can, &c); say("Iscritto: i nuovi video sono in Iscrizioni"); }
    scrivi_file(&can); nov.st = 0; inval_all();
}
static void salva(const struct voce *v) { int i = trova(&sal, v->id); if (i >= 0) { togli(&sal, i); say("Tolto da Guarda più tardi"); } else { static struct voce t; t = *v; t.pos = 0; in_cima(&sal, &t); say("Salvato in Raccolta, Guarda più tardi"); } scrivi_file(&sal); inval_all(); }
static void mostra(void) { struct pag *p = cur(); if (scr != S_YT) go(S_YT); if (!p->st || (p == &nov && t_ms - p->quando > 900000) || (p == &esp && t_ms - p->quando > 3600000 && !p->s.pos)) pag_carica(p); pag_inval(); }
static void apri_canale(const char *cid, const char *nome, const char *isc, const char *img)
{
    struct pag *p; if (!cid[0]) return;
    if (cur()->tipo == P_CANALE && !strcmp(cur()->id, cid)) { mostra(); return; }
    p = apri_sopra(P_CANALE); strlcpy(p->id, cid, sizeof p->id); strlcpy(p->tit, nome, sizeof p->tit); strlcpy(p->isc, isc[0] == '@' ? "" : isc, sizeof p->isc); strlcpy(p->img, img, sizeof p->img); mostra();
}
static void rimpicciolisci(void) { if (v_c_e() && !v_fin) { v_mini = 1; v_pieno = 0; } else v_chiudi(); des_on = 0; go(S_YT); v_posto(); }       // si cerca altro, e il filmato resta in un angolo
static void tocca_voce(const struct voce *v)
{
    struct pag *p; static struct voce t; t = *v; des_on = 0;
    if (t.tipo == 'C') { if (scr == S_YV) rimpicciolisci(); apri_canale(t.id, t.tit, t.vis, t.img); }
    else if (t.tipo == 'P') { if (scr == S_YV) rimpicciolisci(); p = apri_sopra(P_LISTA); strlcpy(p->id, t.id, sizeof p->id); strlcpy(p->tit, t.tit, sizeof p->tit); unisci(p->isc, sizeof p->isc, t.can, t.dur); mostra(); }
    else v_apri(&t, 0);
}
static void menu_(void)                         // quello che si puo' fare con una voce tenuta premuta: fino a quattro righe, da 62
{
    int v = mv.tipo == 'V' || mv.tipo == 'S', y = 392;
    if (v) { add(B_YM1, 262, y, 500, 52, ST_NORM, trova(&sal, mv.id) >= 0 ? SY_close " Togli da Guarda più tardi" : SY_schedule " Guarda più tardi"); y += 62; }
    if (mv.cid[0]) { add(B_YM2, 262, y, 500, 52, ST_NORM, SY_podcasts " Vai al canale"); y += 62; }
    if (mp == &cro) { add(B_YM3, 262, y, 500, 52, ST_NORM, SY_delete " Togli dalla cronologia"); y += 62; }
    add(B_NO, 262, y, 500, 52, ST_TXT, "Annulla");
}
static int v_era, v_andava;                     // uscendo si stava guardando un filmato, e andava
static int riapri(int s);
static int act(int id)
{
    struct pag *p = cur(); int i;
    if (id == B_TUBE) { if (scr == S_YV) return 1; liv_c = 0; if (v_era && v_c_e()) riapri(S_YV); else mostra(); return 1; }          // si torna al filmato che si guardava
    if (scr != S_YT && scr != S_YV) return 0;
    if (id >= B_YTAB && id < B_YTAB + 3) { i = id - B_YTAB; if (i == tab && !liv) { p->s.v = 0; if (p->s.pos) scroll_to(&p->s, 0); else if (p == &esp || p == &nov) pag_carica(p); } tab = i; liv = liv_c = 0; mostra(); return 1; }
    if (id >= B_YSUG && id < B_YSUG + 12) { i = id - B_YSUG; cerca(in_[0] ? SG_[i] : rec[i], 0); return 1; }
    if (id >= B_YCHIP && id < B_YCHIP + 16) {
        i = id - B_YCHIP; p->s.pos = 0;
        if (p->tipo == P_ESPLORA) { p->sotto = i; pag_carica(p); } else if (p->tipo == P_CERCA) { p->sotto = i; pag_carica(p); } else if (tab == 1) { sub1 = i; mostra(); } else { sub2 = i; mostra(); }
        return 1;
    }
    if (id >= B_YCARD && id < B_YCARD + NV) { p = scr == S_YV ? &corr : p; if (id - B_YCARD < p->n) tocca_voce(p->v + id - B_YCARD); return 1; }
    switch (id) {
    case B_YSRC: if (ed) return 1; scrivi_inizio(); break;
    case B_YSEG: if (scr == S_YV) segui(vv.cid, vv.can, vd.isc, vd.img); else segui(p->id, p->tit, p->isc, p->img); break;
    case B_YSAL: salva(&vv); break;
    case B_YDES: des_on = !des_on; s_des.pos = s_des.v = 0; if (PORT && !des_on) corr.s.pos = 0; inval_all(); break;
    case B_YCAN: { static char a[28], b[64], c[60], d[180]; strcpy(a, vv.cid); strcpy(b, vv.can); strcpy(c, vd.isc); strcpy(d, vd.img); rimpicciolisci(); apri_canale(a, b, c, d); } break;
    case B_YAUD: v_sotto(!v_solo); if (!v_pid) v_parte(v_pos); break;
    case B_YQ: v_qualita(); break;
    case B_YRIP: p->st = 0; pag_carica(p); break;
    case B_YMINI: go(S_YV); v_mini = 0; v_posto(); break;
    case B_YMINX: v_chiudi(); inval_all(); break;
    case B_YSVU: ask(B_YSVU, p == &cro ? "Svuotare la cronologia?" : "Svuotare l'elenco?", p == &cro ? "I video guardati finora vengono dimenticati." : "Toglie tutti i video da Guarda più tardi.", "Svuota", 1); break;
    case B_YDOPO: if (v_dopo()) v_apri(v_dopo(), 0); break;
    case B_YTUTTI: if (p->n) tocca_voce(p->v); break;
    case B_YM1: salva(&mv); break;
    case B_YM2: if (scr == S_YV) rimpicciolisci(); apri_canale(mv.cid, mv.tipo == 'C' ? mv.tit : mv.can, "", ""); break;
    case B_YM3: togli(&cro, trova(&cro, mv.id)); scrivi_file(&cro); inval_all(); break;
    case B_VPAUSE: case B_VPAUSE + 1000: v_tocca(); break;
    case B_VM10: v_salta(-10); break;
    case B_VP10: v_salta(10); break;
    case B_VSIZE: v_pieno = !v_pieno; des_on = 0; v_posto(); inval_all(); break;
    default: return 0;
    }
    return 1;
}
static int conf_(int a) { struct pag *p = cur(); if (a != B_YSVU) return 0; if (p == &cro || p == &sal) { p->n = p->s.pos = 0; scrivi_file(p); inval_all(); } return 1; }
static int back_(void)
{
    if (scr == S_YV) { if (des_on) { des_on = 0; inval_all(); } else if (v_pieno) { v_pieno = 0; v_posto(); inval_all(); } else if (v_da) { v_chiudi(); return v_da = 0; } else rimpicciolisci(); return 1; }
    if (ed) { scrivi_fine(); return 1; }
    if (liv) { if (--liv < liv_c) return liv_c = 0; pag_inval(); return 1; }
    if (tab) { tab = 0; mostra(); return 1; }
    return 0;
}
static int touch_(int ev, int x, int y)
{
    if (ev == T_HOLD) {
        struct pag *p = scr == S_YV ? &corr : cur(); int i = press - B_YCARD; if (i < 0 || i >= p->n || (scr != S_YV && scr != S_YT) || ed) return 0;
        mv = p->v[i]; mp = p; if (mv.tipo == 'C') { strcpy(mv.cid, mv.id); } i = (mv.tipo == 'V' || mv.tipo == 'S') + (mv.cid[0] != 0) + (mp == &cro); ask_more(mv.tipo == 'C' ? "Canale" : mv.tipo == 'P' ? "Playlist" : "Video", 0, menu_, i * 62 - 66); strlcpy(dlg.l2, clip(&f_txt, mv.tit, 500), sizeof dlg.l2); return 1;
    }
    return scr == S_YV ? v_dito(ev, x, y) : 0;
}
static void leave_(int to)
{
    ed = 0; if (to != S_YV) v_da = 0;
    if (to == S_YV || to == S_YT) return;
    s_via = t_ms; v_era = scr == S_YV && v_c_e(); v_andava = v_va();
    if (v_c_e() && !(v_solo && v_andava)) { if (scr == S_YV) v_ferma(); else v_chiudi(); }
}
static void enter_(int from) { (void)from; s_via = 0; mi_due = 1; if (can_csv()) { can_leggi(); nov.st = nov.st == 1; } if (!s_pid) s_avvia(); posto(); if (scr == S_YT && !cur()->st) pag_carica(cur()); }
static int riapri(int s)
{
    int subito = v_andava && s_via && t_ms - s_via < 600000;  // dopo dieci minuti il filmato non riparte da solo
    if (s != S_YV || !v_c_e()) { mostra(); return 1; }
    go(S_YV); if (v_pid) v_posto(); else if (!v_fin) { if (subito) v_parte(v_pos); else v_pause = 1; }
    if (!corr.st) pag_carica(&corr);
    return 1;
}
static void turned_(void) { if (v_c_e()) v_posto(); mi_due = 1; }
static void tick_(void)
{
    static int wk; static long wt;
    s_tick(); v_tick(); mi_chiedi(); if (scr == S_YT && !ed) { misure(); pag_altre(cur()); }
    if (ed && su_t && t_ms - su_t > 280) { su_t = 0; suggerisci(); }
    if (v_wait && !wk) wk = 1; if (!v_wait) wk = 0; else if (wk == 1 && t_ms - v_t0 > 250) { wk = 2; v_inval(); }          // la scritta "Carico" compare solo se serve
    (void)wt;
}
static void can_nuove(void)                     // il sistema ha scaricato le iscrizioni dell'account Google, o le ha tolte
{
    unsigned a = can_somma(); can_leggi(); if (can_somma() == a) return;
    if (nov.st == 2) { nov.quando = t_ms - 900001; if (!nov.n) nov.st = 0; }           // chi sta guardando Novita' non perde il segno: cambia la prossima volta
    if (scr == S_YT && !ed && !nov.st && cur() == &nov) pag_carica(&nov); else pag_inval();
}
static void second_(void)
{
    static int n; if (gl_nuovo("iscrizioni.txt", &can_v)) can_nuove();
    if (scr == S_YT || scr == S_YV) { if (++n % 20 == 0 && v_pid && !v_pause) v_segna(); return; }
    if (s_via && t_ms - s_via > 45000 && s_pid) s_ferma();       // fuori dall'app: la memoria serve ad altri
}
static void morto(int pid) { s_morto(pid); v_morto(pid); }
static int busy_(void) { return !v_va() ? 0 : v_solo ? 4 : scr == S_YV; }
static void hush_(void) { v_pausa(1); }
static void sleep_(int on)
{
    if (on == 1) { if (v_c_e() && !(v_solo && v_va())) { v_ferma(); v_pause = !v_fin; } s_ferma(); }        // al buio continua solo l'audio, se e' quello che si voleva
    else if (on == 2) v_tick();
    else { mi_due = 1; if (scr == S_YT || scr == S_YV) s_avvia(); if (scr == S_YV && !corr.st) pag_carica(&corr); if (scr == S_YT && !cur()->st) pag_carica(cur()); }
}
static int line_(int where, char *o, int n) { (void)where; if (!v_solo || !v_va()) return 0; snprintf(o, n, "In ascolto: %s", vv.tit); clip(&f_txt, o, 300); return strlen(o); }
static const char *title_(char *b, int n)
{
    struct pag *p = cur(); if (scr == S_YV) return v_pieno ? v_name(b, n) : "YouTube";
    if (!liv) return "YouTube"; strlcpy(b, p->tipo == P_CERCA ? p->q : p->tit, n); return b;
}
static void start_(void) { struct pag *t[] = {&esp, &nov, &can, &cro, &sal, &corr}; static const char k[] = {P_ESPLORA, P_NOVITA, P_CANALI, P_CRONO, P_SALVATI, P_CORR}; int i; for (i = 0; i < 6; i++) { t[i]->tipo = k[i]; t[i]->s.dir = -1; } gl_nuovo("iscrizioni.txt", &can_v); can_leggi(); leggi_file(&cro); leggi_file(&sal); rec_leggi(); esp.sotto = 0; }
static void stop_(void) { v_ferma(); v_chiudi(); s_ferma(); }
static void close_(void) { stop_(); liv = liv_c = tab = ed = 0; esp.st = nov.st = 0; }
static int kb_(void) { return scr == S_YT && ed; }
static int dark_(void) { return scr == S_YV && v_pieno; }
static void lookup_(int k, const char *q) { (void)k; go(S_YT); cerca(q, 0); liv_c = liv; }
int yt_open(const char *id) { static struct voce v; if (strlen(id) != 11) return 0; memset(&v, 0, sizeof v); v.tipo = 'V'; strcpy(v.id, id); v_apri(&v, 0); return v_da = 1; }
static const struct ap_word words[] = {{B_TUBE, "YouTube", "video filmati musica canali"}, {0}};
APP = {APP_HEAD("youtube", "YouTube"), .home = B_TUBE, .ord = 30, .scr = {S_YT, S_YV}, .words = words, .seek = {"YouTube"}, .seek_w = {126}, .ev = {&v_ev, &s_ev}, .sym = &ic_play_circle, .hue = 9, .start = start_, .stop = stop_, .close = close_, .reopen = riapri,
    .leave = leave_, .enter = enter_, .layout = lay, .draw = draw_all, .dark = dark_, .title = title_, .action = act, .confirm = conf_, .back = back_, .kb = kb_, .key = key_, .scroller = scroller_, .touch = touch_, .turned = turned_, .tick = tick_, .second = second_, .reaped = morto,
    .busy = busy_, .line = line_, .hush = hush_, .sleep = sleep_, .lookup = lookup_, .row = v_righe};
