/* elenco.h - "yt servizio": quello che si vede nell'app fuori dal lettore. Cerca, canali, playlist, dettagli e video correlati, le novita' dei
 * canali seguiti, i suggerimenti e le miniature (gia' decodificate, in un file condiviso con l'interfaccia: YT_MINI, N_MINI caselle di MINI_W x MINI_H).
 * Comandi su stdin, eventi sul descrittore 3; n e' il numero della richiesta, scelto da chi chiede, e torna in ogni risposta.
 *   comandi: H n (la pagina iniziale) | C n filtro testo (una lettera di FILTRI) | I n CANALE | P n PLAYLIST | D n VIDEO | A n s|b|n SEGNO (il seguito)
 *            F n FILE (novita' dei canali in FILE) | U n testo (suggerimenti) | M casella g w h indirizzo | Z (via le miniature in attesa) | X n (via la richiesta)
 *   eventi:  v n <voce> | d n <dettagli> | D n descrizione | c n nome, id, iscritti, immagine (il canale) | k n s|b|n SEGNO | f n quante | e n testo | u n testo...
 *            m casella g | q casella g (non arrivata); g: un numero di chi chiede, per riconoscere le risposte vecchie
 *   voce, separata da tabulazioni: tipo (V video, S short, P playlist, C canale), id, titolo, canale, id canale, durata, viste, quando, miniatura */
#include <jpeglib.h>
#include <setjmp.h>
#define N_MINI 24
#define MINI_W 360
#define MINI_H 204
#define N_LAV 40                                /* trasferimenti insieme, fra in corso e in attesa */
#define N_FEED 6                                /* quante novita' per canale */
#define N_CAN 120                               /* di quanti canali: come NV nell'app */
static uint32_t *mini; static int brani;          /* brani: e' "yt brani" (musica.h) */

/* ---- pezzi di testo. L'iPad ha le lettere dell'Europa occidentale: le altre diventano quelle che ci somigliano, faccine e segni si tolgono */
static int lettera(int c, char *o)
{
    static const char lat[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    static const char *const cir[] = {"A", "B", "V", "G", "D", "E", "Zh", "Z", "I", "J", "K", "L", "M", "N", "O", "P", "R", "S", "T", "U", "F", "H", "C", "Ch", "Sh", "Sch", "", "Y", "", "E", "Ju", "Ja"},
        *const gre[] = {"A", "V", "G", "D", "E", "Z", "I", "Th", "I", "K", "L", "M", "N", "X", "O", "P", "R", "S", "S", "T", "Y", "F", "Ch", "Ps", "O"};
    static const struct { unsigned short c; const char *s; } altri[] = {{0x2010, "-"}, {0x2011, "-"}, {0x2012, "-"}, {0x2013, "-"}, {0x2014, "-"}, {0x2015, "-"}, {0x2212, "-"}, {0x2018, "'"}, {0x2019, "'"}, {0x201A, ","}, {0x2032, "'"}, {0x02BC, "'"},
        {0x201C, "\""}, {0x201D, "\""}, {0x201E, "\""}, {0x2033, "\""}, {0x20AC, " euro"}, {0x2122, "TM"}, {0x2116, "N."}, {0x2022, "•"}, {0x2026, "…"}, {0x2192, "→"}, {0x2190, "←"}, {0x3000, " "}, {0x202F, " "}, {0x2009, " "}, {0x2044, "/"}, {0x30FB, " "},
        {0x3AC, "a"}, {0x3AD, "e"}, {0x3AE, "i"}, {0x3AF, "i"}, {0x3CC, "o"}, {0x3CD, "y"}, {0x3CE, "o"}, {0x386, "A"}, {0x388, "E"}, {0x389, "I"}, {0x38A, "I"}, {0x38C, "O"}, {0x38E, "Y"}, {0x38F, "O"}, {0x401, "E"}, {0x451, "e"}};
    const char *s = 0; int i, piccola = 0;
    if (c < 32 || c == 0xAD) return 0;
    if (c < 127) { o[0] = c; return 1; }
    if (c < 160) return 0;
    if (c == 160) { o[0] = ' '; return 1; }
    if (c < 256) { o[0] = 0xC0 | c >> 6; o[1] = 0x80 | (c & 63); return 2; }
    if (c < 0x180) { if (c == 0x152 || c == 0x153) { memcpy(o, c == 0x152 ? "OE" : "oe", 2); return 2; } o[0] = lat[c - 0x100]; return 1; }
    if (c >= 0x1D400 && c < 0x1D6A4) { i = (c - 0x1D400) % 52; o[0] = i < 26 ? 'A' + i : 'a' + i - 26; return 1; }        /* le lettere "matematiche", con cui si scrivono i titoli in grassetto */
    if (c >= 0x1D7CE && c < 0x1D800) { o[0] = '0' + (c - 0x1D7CE) % 10; return 1; }
    if (c >= 0xFF01 && c < 0xFF5F) { o[0] = c - 0xFF01 + 33; return 1; }
    if (c >= 0x410 && c < 0x450) { piccola = c >= 0x430; s = cir[(c - 0x410) & 31]; }
    else if ((c >= 0x391 && c < 0x3AA) || (c >= 0x3B1 && c < 0x3CA)) { piccola = c >= 0x3B1; s = gre[(c - 0x391) & 31]; }
    for (i = 0; !s && i < (int)(sizeof altri / sizeof *altri); i++) if (altri[i].c == c) s = altri[i].s;
    if (!s) return 0;
    for (i = 0; s[i]; i++) o[i] = piccola && s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i];
    return i;
}
static int leggi_u8(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p; int c = *s++, k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (k) c &= 63 >> k;
    while (k-- && (*s & 0xC0) == 0x80) c = c << 6 | (*s++ & 63);
    *p = (const char *)s; return c;
}
static int pulito_(char *o, int max, const char *s, int n, int righe)  /* aggiunge s in fondo a o, che e' lungo n; righe: gli a capo diventano \x1f, senno' spazi */
{
    while (*s && n < max - 8) {
        int c = leggi_u8(&s), k;
        if ((c == '\n' || c == ' ') && n && o[n-1] == '#' && (n == 1 || o[n-2] == ' ' || o[n-2] == 31)) n--;          /* un hashtag di cui non e' rimasto niente */
        if (c == '\n' && righe) { while (n && o[n-1] == ' ') n--; o[n++] = 31; continue; }
        if (c < 32) c = ' ';
        if (!(k = lettera(c, o + n))) continue;
        if (o[n] == ' ' && (!n || o[n-1] == ' ' || o[n-1] == 31)) { if (k == 1) continue; memmove(o + n, o + n + 1, --k); }        /* uno spazio basta */
        n += k;
    }
    o[n] = 0; return n;
}
static void pulito(char *o, int max, const char *s) { int n = pulito_(o, max, s, 0, 0); while (n && o[n-1] == ' ') o[--n] = 0; }
static int parole(const char *s) { int n = 0; for (; *s; s++) n += (*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || (*s & 0xC0) == 0xC0; return n; }
static void senza(char *s, const char *prima, const char *dopo)        /* un inizio piu' corto */
{ size_t a = strlen(prima), b = strlen(dopo); if (strncmp(s, prima, a) || b > a) return; memcpy(s, dopo, b); memmove(s + b, s + a, strlen(s + a) + 1); }
static void scritta(char *o, int max, const struct js *x)       /* "simpleText", "content", o "runs" uno dopo l'altro */
{
    char b[3000]; int n = 0; const struct js *r; const char *s = js_testo(js_in(x, "simpleText"), 0);
    if (!s) s = js_testo(js_in(x, "content"), 0);
    b[0] = 0;
    if (s) snprintf(b, sizeof b, "%s", s); else for (r = js_in(x, "runs.0"); r && n < (int)sizeof b - 1; r = r->dopo) n += snprintf(b + n, sizeof b - n, "%s", js_testo(js_in(r, "text"), ""));
    pulito(o, max, b);
}
static const struct js *uno_di(const struct js *x, const char *a, const char *b, const char *c) { const struct js *r = js_in(x, a); if (!r && b) r = js_in(x, b); if (!r && c) r = js_in(x, c); return r; }

/* ---- le voci */
struct giro { int n, quante; char segno[5000]; };
static void voce_ev(int n, char tipo, const char *id, const char *tit, const char *can, const char *cid, const char *dur, const char *viste, const char *quando, const char *img)
{ ev("v %d\t%c\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n", n, tipo, id, tit, can, cid, dur, viste, quando, img); }
static void miniatura(char *o, int max, const struct js *x, int vuole)          /* la piu' piccola larga almeno cosi' */
{
    const struct js *t = js_in(x, "thumbnail.thumbnails.0"); const char *u = 0;
    for (; t; t = t->dopo) { u = js_testo(js_in(t, "url"), u); if (js_num(js_in(t, "width"), 0) >= vuole) break; }
    snprintf(o, max, "%s%s", u && !strncmp(u, "//", 2) ? "https:" : "", u && strlen(u) < (size_t)max - 8 ? u : "");
    if (!strncmp(o, "https://i.ytimg.com/vi/", 23)) o[strcspn(o, "?")] = 0;            /* quelle dei filmati vanno bene anche senza firma, che e' lunga */
}
static void quando_(char *o, int max, const struct js *x)
{ scritta(o, max, uno_di(x, "publishedTimeText", 0, 0)); senza(o, "Trasmesso in streaming ", "Dal vivo "); senza(o, "Trasmesso in live streaming ", "Dal vivo "); }
static int voce_js(struct js *x, struct giro *g, const char *k)
{
    char tit[200], can[80], dur[24], vis[60], qua[60], img[300]; const char *id, *cid = js_testo(uno_di(x, "shortBylineText.runs.0.navigationEndpoint.browseEndpoint.browseId", "longBylineText.runs.0.navigationEndpoint.browseEndpoint.browseId", "ownerText.runs.0.navigationEndpoint.browseEndpoint.browseId"), "");
    scritta(tit, sizeof tit, uno_di(x, "title", "headline", 0)); scritta(can, sizeof can, uno_di(x, "shortBylineText", "longBylineText", "ownerText"));
    if (strstr(k, "ideo")) {
        if (!(id = js_testo(js_in(x, "videoId"), 0)) || !id_buono(id)) return 0;
        if (*tit == '[' && !*can && !js_in(x, "lengthText")) return 1;          /* "[Video eliminato]", "[Video privato]": in una playlist restano, ma non si possono guardare */
        if (parole(tit) < 2) snprintf(tit, sizeof tit, *can ? "Video di %s" : "Video senza un titolo leggibile qui", can);
        scritta(dur, sizeof dur, uno_di(x, "lengthText", "thumbnailOverlays.0.thumbnailOverlayTimeStatusRenderer.text", 0)); scritta(vis, sizeof vis, uno_di(x, "shortViewCountText", "viewCountText", 0)); quando_(qua, sizeof qua, x);
        if (!*dur && js_primo(x, "upcomingEventData")) strcpy(dur, "In arrivo"); else if (!*dur) strcpy(dur, "In diretta");
        voce_ev(g->n, js_in(x, "navigationEndpoint.reelWatchEndpoint") ? 'S' : 'V', id, tit, can, cid, dur, vis, qua, ""); g->quante++; return 1;
    }
    if (strstr(k, "hannelR")) {
        if (!(id = js_testo(js_in(x, "channelId"), 0)) || strlen(id) > 40 || !*tit) return 0;
        scritta(vis, sizeof vis, uno_di(x, "subscriberCountText", "videoCountText", 0)); miniatura(img, sizeof img, x, 88);
        voce_ev(g->n, 'C', id, tit, "", id, "", vis, "", img); g->quante++; return 1;
    }
    if (!(id = js_testo(js_in(x, "playlistId"), 0)) || strlen(id) > 60 || !*tit) return 0;
    if (!strncmp(id, "RD", 2)) return 1;        /* i "mix": infiniti, e fatti per chi ha un account */
    scritta(vis, sizeof vis, uno_di(x, "videoCountShortText", "videoCountText", 0)); miniatura(img, sizeof img, x, 320);
    if (*vis && !vis[strspn(vis, "0123456789.")]) strcat(vis, " video");
    voce_ev(g->n, 'P', id, tit, can, cid, vis, "", "", img); g->quante++; return 1;
}
static void cammina(struct js *x, struct giro *g)               /* tutte le voci, nell'ordine in cui compaiono, e il primo segno per continuare */
{
    static const char *const nomi[] = {"compactVideoRenderer", "videoRenderer", "gridVideoRenderer", "playlistVideoRenderer", "videoWithContextRenderer", "compactChannelRenderer", "channelRenderer", "compactPlaylistRenderer", "playlistRenderer", "gridPlaylistRenderer", 0};
    struct js *v; int i;
    for (v = x->figlio; v; v = v->dopo) {
        if (v->t != '{' && v->t != '[') continue;
        if (v->k) {
            for (i = 0; nomi[i] && strcmp(v->k, nomi[i]); i++) ;
            if (nomi[i]) { voce_js(v, g, nomi[i]); continue; }
            if (!strcmp(v->k, "nextContinuationData")) { const char *s = js_testo(js_in(v, "continuation"), ""); if (!*g->segno && strlen(s) < sizeof g->segno) strcpy(g->segno, s); continue; }
            if (!strcmp(v->k, "continuationCommand")) { const char *s = js_testo(js_in(v, "token"), ""); if (!*g->segno && strlen(s) < sizeof g->segno) strcpy(g->segno, s); continue; }
        }
        cammina(v, g);
    }
}
static void dettagli(struct js *j, int n)       /* di un filmato: sopra i correlati */
{
    static char des[2600], tit[200], vis[60], dat[60], pia[30], can[80], isc[60], img[300]; struct js *m = js_primo(j, "videoMetadataRenderer"), *o = js_primo(m, "videoOwnerRenderer"), *r; int k = 0;
    if (!m) return;
    scritta(tit, sizeof tit, js_in(m, "title")); scritta(vis, sizeof vis, js_in(m, "viewCountText")); scritta(dat, sizeof dat, js_in(m, "dateText"));
    senza(dat, "Pubblicato il giorno ", ""); senza(dat, "Pubblicato il ", ""); senza(dat, "Trasmesso in live streaming il giorno ", "Dal vivo, "); senza(dat, "Trasmesso in anteprima il giorno ", "");
    scritta(pia, sizeof pia, js_in(m, "likeButton.likeButtonRenderer.likeCountText")); scritta(can, sizeof can, js_in(o, "title")); scritta(isc, sizeof isc, js_in(o, "subscriberCountText"));
    miniatura(img, sizeof img, o, 88);
    for (r = js_in(m, "description.runs.0"); r && k < (int)sizeof des - 9; r = r->dopo) k = pulito_(des, sizeof des, js_testo(js_in(r, "text"), ""), k, 1);         /* gli a capo diventano \x1f: ogni evento e' una riga */
    while (k && ((unsigned char)des[k-1] == 31 || des[k-1] == ' ')) des[--k] = 0;
    {   const char *cid = js_testo(js_in(o, "navigationEndpoint.browseEndpoint.browseId"), ""); char q[200];
        snprintf(q, sizeof q, "d %d", n); ev("%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n", q, tit, vis, dat, pia, can, strlen(cid) < 40 ? cid : "", isc, img); evl("D ", n, des); }
}

static void canale(struct js *j, int n)         /* chi e', dalla testata della sua pagina */
{
    char nome[100], isc[60], img[300]; struct js *h = js_primo(j, "c4TabbedHeaderRenderer"), *x; const char *id = js_testo(js_in(h, "channelId"), "");
    if (!h) return;
    scritta(nome, sizeof nome, js_in(h, "title")); if (!*nome) pulito(nome, sizeof nome, js_testo(js_in(h, "title"), "")); scritta(isc, sizeof isc, js_in(h, "subscriberCountText")); img[0] = 0;
    for (x = js_in(h, "avatar.thumbnails.0"); x; x = x->dopo) { const char *u = js_testo(js_in(x, "url"), ""); if (strlen(u) < sizeof img - 8) snprintf(img, sizeof img, "%s%s", strncmp(u, "//", 2) ? "" : "https:", u); if (js_num(js_in(x, "width"), 0) >= 88) break; }
    ev("c %d\t%s\t%s\t%s\t%s\n", n, nome, strlen(id) < 40 ? id : "", isc, img);
}

/* ---- i trasferimenti */
enum { L_NO, L_API, L_FEED, L_SUGG, L_MINI, L_ALTRO };
struct lavoro { int che, parte, n, casella, w, h; char cosa, id[12], url[700]; CURL *c; struct curl_slist *righe; struct risposta r; };       /* parte: 1 = in corso */
static struct lavoro lav[N_LAV]; static CURLM *molti; static int in_corso[6];
static struct { int n, attesi, guai, k, da; char chi[N_CAN][25]; struct nov { char id[12], tit[160], can[80], cid[28], viste[32]; long quando; } v[N_CAN * N_FEED]; int q; } nov;   /* chi: i k canali, chiesti fino a da; guai: quanti di fila senza rete */
static struct lavoro *nuovo(int che, int n)
{
    int i;
    for (i = 0; i < N_LAV && lav[i].che; i++) ;
    if (i == N_LAV) return 0;
    {   CURL *c = lav[i].c; memset(&lav[i], 0, sizeof lav[i]); lav[i].c = c ? c : curl_easy_init(); }
    lav[i].che = che; lav[i].n = n; return &lav[i];
}
static void parti(struct lavoro *l) { curl_easy_setopt(l->c, CURLOPT_PRIVATE, l); curl_easy_setopt(l->c, CURLOPT_PIPEWAIT, 0L); curl_multi_add_handle(molti, l->c); l->parte = 1; in_corso[l->che]++; }
static void finito_l(struct lavoro *l) { if (l->parte) { curl_multi_remove_handle(molti, l->c); in_corso[l->che]--; } curl_slist_free_all(l->righe); free(l->r.b); l->righe = 0; l->r.b = 0; l->che = l->parte = 0; }
static void via(int che, int n) { int i; for (i = 0; i < N_LAV; i++) if (lav[i].che == che && (n < 0 || lav[i].n == n)) finito_l(&lav[i]); }
static struct lavoro *chiedi(int n, char cosa, const char *ep, const char *corpo)
{
    struct lavoro *l; via(L_API, n);
    if (!(l = nuovo(L_API, n))) { ev("e %d Troppe richieste insieme\n", n); return 0; }
    l->cosa = cosa; if (!(l->righe = tubo_prepara(l->c, brani ? C_MUSICA : C_VR, ep, corpo, &l->r))) { ev("e %d Testo troppo lungo\n", n); l->che = 0; return 0; }
    parti(l); return l;
}

/* ---- le miniature */
struct jerr { struct jpeg_error_mgr m; jmp_buf j; };
static void jpg_err(j_common_ptr c) { longjmp(((struct jerr *)c->err)->j, 1); }
static void jpg_zitto(j_common_ptr c) { (void)c; }
#define GRANDE 448                                 /* il lato della copertina di In ascolto (musica.h) */
static int passo = MINI_W, passo_q = MINI_W * MINI_H, caselle = N_MINI, alta = MINI_H;           /* fra una riga e l'altra, e fra una casella e l'altra */
static int immagine(const struct risposta *r, int casella, int w, int h)       /* riempie w x h, tagliando quello che avanza ai lati o sopra e sotto */
{
    struct jpeg_decompress_struct c; struct jerr e; uint32_t *volatile riga = 0; int larga = w > passo ? w : passo;            /* quella grande dei brani sta in fondo, e ha le righe sue */ uint32_t *o = mini + casella * passo_q; int y, x0, y0, alto;
    c.err = jpeg_std_error(&e.m); e.m.error_exit = jpg_err; e.m.output_message = jpg_zitto;
    if (setjmp(e.j)) { jpeg_destroy_decompress(&c); free(riga); return -1; }
    jpeg_create_decompress(&c); jpeg_mem_src(&c, (unsigned char *)r->b, r->n); jpeg_read_header(&c, TRUE);
    if (c.image_width > 2000 || c.image_height > 2000) longjmp(e.j, 1);
    alto = w == GRANDE && c.image_width * 3 == c.image_height * 4 ? c.image_height * 3 / 4 : c.image_height;        /* la copertina presa da un video ha due fasce nere, sopra e sotto: si ingrandisce finche' restano fuori */
    for (c.scale_num = 1, c.scale_denom = 8; c.scale_num < 16 && ((int)(c.image_width * c.scale_num / 8) < w || alto * (int)c.scale_num / 8 < h); c.scale_num++) ;
    c.out_color_space = JCS_EXT_BGRX; c.dct_method = JDCT_IFAST; c.do_fancy_upsampling = FALSE; jpeg_start_decompress(&c);
    if (!(riga = malloc((c.output_width + 16) * 4))) longjmp(e.j, 1);
    x0 = (int)c.output_width > w ? (c.output_width - w) / 2 : 0; y0 = (int)c.output_height > h ? (c.output_height - h) / 2 : 0;
    for (y = 0; y < (int)c.output_height && y < y0 + h; y++) {
        JSAMPROW q = (JSAMPROW)riga; int k = c.output_width < (unsigned)w ? (int)c.output_width : w;
        jpeg_read_scanlines(&c, &q, 1); if (y >= y0) { memcpy(o + (y - y0) * larga, riga + x0, k * 4); if (k < w) memset(o + (y - y0) * larga + k, 0, (w - k) * 4); }
    }
    jpeg_abort_decompress(&c); jpeg_destroy_decompress(&c); free(riga); return 0;
}

/* ---- le novita' dei canali seguiti: ogni canale ha un elenco pubblico (Atom) degli ultimi filmati */
static const char *fra(const char *s, const char *a, const char *b, char *o, int max)     /* quello fra a e b, senza le entita' piu' comuni. Ritorna dopo b, o 0 */
{
    const char *e; int n = 0;
    if (!(s = strstr(s, a))) return 0;
    s += strlen(a); if (!(e = strstr(s, b))) return 0;
    while (s < e && n < max - 1) {
        static const char *const t[][2] = {{"&amp;", "&"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&lt;", "<"}, {"&gt;", ">"}}; int i;
        for (i = 0; i < 5 && strncmp(s, t[i][0], strlen(t[i][0])); i++) ;
        if (i < 5) { o[n++] = t[i][1][0]; s += strlen(t[i][0]); } else o[n++] = *s++;
    }
    o[n] = 0; return e + strlen(b);
}
static long giorni_(int y, int m, int d) { y -= m <= 2; long e = (y >= 0 ? y : y - 399) / 400; unsigned yoe = y - e * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; return e * 146097 + (long)(yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468; }
static void novita(const char *b, const char *cid)
{
    char can[80], tmp[400], id[20], dat[40]; const char *e, *f; int k;
    if (!fra(b, "<title>", "</title>", tmp, sizeof tmp)) return;
    pulito(can, sizeof can, tmp);
    for (e = strstr(b, "<entry>"), k = 0; e && k < N_FEED && nov.q < N_CAN * N_FEED; e = strstr(e + 7, "<entry>"), k++) {
        struct nov *v = &nov.v[nov.q]; int y, m, d, hh, mi, ss; long long vis = -1;
        if (!fra(e, "<yt:videoId>", "</yt:videoId>", id, sizeof id) || !id_buono(id) || !(f = fra(e, "<title>", "</title>", tmp, sizeof tmp)) || !fra(f, "<published>", "</published>", dat, sizeof dat)) continue;
        if (sscanf(dat, "%d-%d-%dT%d:%d:%d", &y, &m, &d, &hh, &mi, &ss) != 6) continue;
        strcpy(v->id, id); pulito(v->tit, sizeof v->tit, tmp); strcpy(v->can, can); if (parole(v->tit) < 2) snprintf(v->tit, sizeof v->tit, "Video di %s", can); snprintf(v->cid, sizeof v->cid, "%s", cid); v->quando = giorni_(y, m, d) * 86400 + hh * 3600 + mi * 60 + ss;
        v->viste[0] = 0; if (fra(f, "<media:statistics views=\"", "\"", tmp, sizeof tmp)) vis = atoll(tmp);
        if (vis >= 1000000) snprintf(v->viste, sizeof v->viste, "%.1f Mln", vis / 1e6); else if (vis >= 1000) snprintf(v->viste, sizeof v->viste, "%lld mila", vis / 1000); else if (vis >= 0) snprintf(v->viste, sizeof v->viste, "%lld", vis);
        if (vis >= 0) strcat(v->viste, " viste");
        nov.q++;
    }
}
static int nov_cmp(const void *a, const void *b) { long x = ((const struct nov *)a)->quando, y = ((const struct nov *)b)->quando; return x < y ? 1 : x > y ? -1 : 0; }
static void novita_fine(void)
{
    int i; long ora = time(0) - 3600;           /* l'orologio dell'iPad segna l'ora italiana, i canali quella di Greenwich: d'inverno un'ora */
    qsort(nov.v, nov.q, sizeof *nov.v, nov_cmp);
    for (i = 0; i < nov.q && i < 100; i++) {
        struct nov *v = &nov.v[i]; long d = ora - v->quando; char q[40];
        if (d < 3600) strcpy(q, "Da poco"); else if (d < 7200) strcpy(q, "Un'ora fa"); else if (d < 86400) snprintf(q, sizeof q, "%ld ore fa", d / 3600); else if (d < 172800) strcpy(q, "Ieri"); else if (d < 86400 * 14) snprintf(q, sizeof q, "%ld giorni fa", d / 86400);
        else if (d < 86400 * 60) snprintf(q, sizeof q, "%ld settimane fa", d / 604800); else if (d < 86400L * 730) snprintf(q, sizeof q, "%ld mesi fa", d / 2592000); else snprintf(q, sizeof q, "%ld anni fa", d / 31536000);
        voce_ev(nov.n, 'V', v->id, v->tit, v->can, v->cid, "", v->viste, q, "");
    }
    ev("f %d %d\n", nov.n, i);
}
static void feed_avanti(void)                   /* pochi per volta: le caselle dei trasferimenti servono anche alle miniature */
{
    const char *base = getenv("YT_SERVER"); struct lavoro *l; int i, k = 0;
    for (i = 0; i < N_LAV; i++) k += lav[i].che == L_FEED;
    for (; k < 8 && nov.da < nov.k && (l = nuovo(L_FEED, nov.n)); k++) snprintf(l->url, sizeof l->url, "%s/feeds/videos.xml?channel_id=%s", base ? base : "https://www.youtube.com", nov.chi[nov.da++]);
}
static void canali(int n, const char *file)     /* un canale per riga, scritto come una voce: "C", l'id e quello che segue, separati da tabulazioni; basta anche l'id */
{
    FILE *f = fopen(file, "r"); char r[700];
    via(L_FEED, -1); nov.n = n; nov.q = nov.guai = nov.k = nov.da = 0;
    while (f && fgets(r, sizeof r, f) && nov.k < N_CAN) {
        char *id = strncmp(r, "C\t", 2) ? r : r + 2; int k = strcspn(id, "\t\r\n"); id[k] = 0;
        if (!strncmp(id, "UC", 2) && k == 24 && strspn(id, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == 24) strcpy(nov.chi[nov.k++], id);
    }
    if (f) fclose(f);
    if (!(nov.attesi = nov.k)) ev("f %d 0\n", n); else feed_avanti();
}

/* ---- il ciclo */
#include "musica.h"
static void ordine(char *s)
{
    static const char *const FILTRI[] = {"t", "v EgIQAQ%3D%3D", "c EgIQAg%3D%3D", "p EgIQAw%3D%3D",      /* tutto, solo video, canali, playlist */
        "m CAMSBAgEEAE%3D", "r EgQIBBAB", "g EgIIAg%3D%3D", "l EgQQARgC", 0};          /* video dell'ultimo mese, dai piu' visti; e basta; di oggi; lunghi */
    static char q[7000], t[5600]; int n = 0, w, h, i; char *a; struct lavoro *l;
    if (*s == 'Z') { int i; for (i = 0; i < N_LAV; i++) if (lav[i].che == L_MINI && !lav[i].parte) lav[i].che = 0; return; }
    if (!*s || s[1] != ' ') return;
    n = atoi(s + 2); a = strchr(s + 2, ' '); a = a ? a + 1 : s + strlen(s);
    if (brani && mu_ordine(s, n, a)) return;
    switch (*s) {
    case 'X': via(L_API, n); via(L_ALTRO, n); if (nov.n == n) { nov.da = nov.k; via(L_FEED, n); } break;
    case 'H': chiedi(n, 'b', "browse", "\"browseId\":\"FEwhat_to_watch\""); break;
    case 'C':
        if (!*a || a[1] != ' ') break;
        for (i = 0; FILTRI[i] && FILTRI[i][0] != *a; i++) ;
        js_scrivi(t, sizeof t, a + 2); snprintf(q, sizeof q, FILTRI[i] && FILTRI[i][1] ? "\"query\":%s,\"params\":\"%s\"" : "\"query\":%s", t, FILTRI[i] ? FILTRI[i] + 2 : ""); chiedi(n, 's', "search", q); break;
    case 'I': js_scrivi(t, sizeof t, a); snprintf(q, sizeof q, "\"browseId\":%s,\"params\":\"EgZ2aWRlb3PyBgQKAjoA\"", t); if ((l = chiedi(n, 'c', "browse", q))) snprintf(l->url, sizeof l->url, "%.60s", a); break;
    case 'P': memcpy(q, "VL", 2); snprintf(q + 2, 100, "%s", a); js_scrivi(t, sizeof t, q); snprintf(q, sizeof q, "\"browseId\":%s", t); chiedi(n, 'b', "browse", q); break;
    case 'D': js_scrivi(t, sizeof t, a); snprintf(q, sizeof q, "\"videoId\":%s", t); chiedi(n, 'd', "next", q); break;
    case 'A': if (*a && a[1] == ' ') { js_scrivi(t, sizeof t, a + 2); snprintf(q, sizeof q, "\"continuation\":%s", t); chiedi(n, *a, *a == 's' ? "search" : *a == 'b' ? "browse" : "next", q); } break;
    case 'F': canali(n, a); break;
    case 'U':
        via(L_SUGG, -1); if (!*a || !(l = nuovo(L_SUGG, n))) break;
        {   const char *base = getenv("YT_SERVER"); char *k = curl_easy_escape(l->c, a, 0); snprintf(l->url, sizeof l->url, "%s/complete/search?client=firefox&ds=yt&hl=it&gl=it&ie=utf8&oe=utf8&q=%.200s", base ? base : "https://suggestqueries.google.com", k ? k : ""); curl_free(k); }
        break;
    case 'M':
        w = h = 0; if (sscanf(a, "%d %d %d", &i, &w, &h) != 3 || n < 0 || n >= caselle + brani || w < 16 || h < 16 || w > (n == caselle ? GRANDE : passo) || h > (n == caselle ? GRANDE : alta) || (n == caselle && w != GRANDE) || !(a = strstr(a, "http")) || strlen(a) >= sizeof l->url) { ev("q %d %d\n", n, i); break; }
        {   int k; for (k = 0; k < N_LAV; k++) if (lav[k].che == L_MINI && lav[k].casella == n) finito_l(&lav[k]); }
        if (!(l = nuovo(L_MINI, i))) { ev("q %d %d\n", n, i); break; }
        l->casella = n; l->w = w; l->h = h; strcpy(l->url, a); break;
    }
}
static void arrivato(struct lavoro *l, CURLcode e)
{
    long s = 0; char err[160]; curl_easy_getinfo(l->c, CURLINFO_RESPONSE_CODE, &s);
    if (l->che == L_API) {
        struct js_mem m; static struct giro g; struct js *j; struct risposta r = l->r; int n = l->n; char cosa = l->cosa, chi[64]; snprintf(chi, sizeof chi, "%.60s", l->url);
        l->r.b = 0; if (e) fprintf(stderr, "YouTube: %s\n", curl_easy_strerror(e));
        j = tubo_letta(e ? -(long)e : s, &r, &m, err, sizeof err); finito_l(l);
        if (!j) { ev("e %d %s\n", n, err); return; }
        if (brani) { mu_arrivato(j, n, cosa); js_libera(&m); free(r.b); return; }
        g.n = n; g.quante = 0; g.segno[0] = 0; if (cosa == 'd') { dettagli(j, n); cosa = 'n'; } else if (cosa == 'c') canale(j, n);
        cammina(j, &g); js_libera(&m); free(r.b);
        if (cosa == 'c' && !g.quante && !strncmp(chi, "UC", 2)) { char q[120]; snprintf(q, sizeof q, "\"browseId\":\"VLUU%.40s\"", chi + 2); if (!strpbrk(chi, "\"\\")) { chiedi(n, 'b', "browse", q); return; } }    /* solo Short: nella sua pagina non ci sono, nell'elenco di tutto quello che ha caricato si' */
        if (cosa == 'c') cosa = 'b';
        if (*g.segno) { snprintf(err, sizeof err, "k %d %c ", n, cosa); evl(err, -1, g.segno); }
        ev("f %d %d\n", n, g.quante); return;
    }
    if (l->che == L_FEED) {
        if (!e && s == 200) novita(l->r.b, strrchr(l->url, '=') + 1); else fprintf(stderr, "canale: %s, HTTP %ld\n", curl_easy_strerror(e), s);
        finito_l(l); nov.guai = e ? nov.guai + 1 : 0;
        if (nov.guai >= 8) { nov.attesi -= nov.k - nov.da; nov.da = nov.k; }           /* la rete non c'e': inutile provarli tutti */
        if (!--nov.attesi) { if (!nov.q && (e || s != 200)) ev("e %d Internet non risponde\n", nov.n); else novita_fine(); }
        return;
    }
    if (l->che == L_SUGG) {
        struct js_mem m = {0}; struct js *j = !e && s == 200 && l->r.b ? js_leggi(&m, l->r.b) : 0, *x; char o[800], t[100]; int k = snprintf(o, sizeof o, "u %d", l->n);
        for (x = js_in(j, "1.0"); x && k < 640; x = x->dopo) { pulito(t, sizeof t, js_testo(x, "")); if (*t) k += snprintf(o + k, sizeof o - k, "\t%s", t); }
        ev("%s\n", o); js_libera(&m); finito_l(l); return;
    }
    if (l->che == L_ALTRO) { mu_altro(l, e, s); return; }
    ev("%c %d %d\n", !e && s == 200 && !immagine(&l->r, l->casella, l->w, l->h) ? 'm' : 'q', l->casella, l->n); finito_l(l);
}
static void servizio(void)
{
    static const int insieme[6] = {0, 3, 5, 1, 5, 2}; static char b[9000]; int n = 0, i, vivi;
    molti = curl_multi_init(); curl_multi_setopt(molti, CURLMOPT_MAXCONNECTS, 10L);
    for (;;) {
        struct curl_waitfd w = {0, CURL_WAIT_POLLIN, 0}; CURLMsg *g; char *s, *e; int r;
        for (i = 0; i < N_LAV; i++) if (lav[i].che > L_API && !lav[i].parte && in_corso[lav[i].che] < insieme[lav[i].che]) { rete_prepara(lav[i].c, lav[i].url, 0, "Mozilla/5.0", 0, 2 << 20, &lav[i].r); parti(&lav[i]); }
        curl_multi_perform(molti, &vivi);
        while ((g = curl_multi_info_read(molti, &i))) if (g->msg == CURLMSG_DONE) { struct lavoro *l = 0; curl_easy_getinfo(g->easy_handle, CURLINFO_PRIVATE, (char **)&l); if (l) arrivato(l, g->data.result); }
        feed_avanti();
        for (r = i = 0; i < N_LAV; i++) r |= lav[i].che > L_API && !lav[i].parte && in_corso[lav[i].che] < insieme[lav[i].che];
        curl_multi_poll(molti, &w, 1, r ? 0 : vivi ? 1000 : 20000, 0);
        if (!w.revents) continue;
        if ((r = read(0, b + n, sizeof b - 1 - n)) <= 0) return;
        n += r; b[n] = 0;
        for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; if (*s == 'Q') return; ordine(s); }
        n -= s - b; memmove(b, s, n); if (n == sizeof b - 1) n = 0;
    }
}
