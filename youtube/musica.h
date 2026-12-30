/* musica.h - "yt brani": il lato musicale, per l'app SpotifEight. Lo stesso ciclo di "yt servizio" (elenco.h), ma chiede a YouTube Music: scaffali della
 * pagina iniziale, classifiche, generi, ricerca, album, artisti, playlist e radio. In piu' i testi delle canzoni (LRCLIB) e le parti senza musica dei video
 * (SponsorBlock, a cui va solo l'inizio dell'impronta dell'id). Le copertine sono quadrate: N_QUAD caselle da QUAD, e in fondo una grande, da GRANDE.
 *   comandi: H n (iniziale) | K n (classifiche) | G n (generi) | N n (uscite) | B n ID [PARAMETRI] (una pagina) | C n filtro testo | R n VIDEO o - [PLAYLIST] (radio)
 *            A n b|s|r SEGNO | T n SECONDI\tARTISTA\tTITOLO (testo) | S n VIDEO (parti senza musica) | U, M, Z, X come in elenco.h
 *   eventi:  h n titolo, id e parametri di "altro" (uno scaffale: le voci che seguono sono sue) | v n <voce> | c n titolo, sotto, nota, immagine, id della radio (la testata)
 *            t n istante (ms, -1 = senza tempi), riga | s n da a (ms) | k, f, e, u, m, q come in elenco.h
 *   voce, separata da tabulazioni: tipo (B brano, A album, R artista, P playlist, G genere), id, titolo, artista, id artista, album, id album, durata, nota, immagine, parametri */
#include <openssl/sha.h>
#define N_QUAD 48
#define QUAD 176
#define N_VOCI 200                              /* in una risposta: di piu' l'app non ne tiene */
static int mu_n, mu_voci; static char mu_segno[5000]; static const char *mu_di, *mu_did;          /* mu_di: di chi sono i brani che seguono, quando non lo dicono */

static void mu_img(char *o, int max, const struct js *x)        /* l'indirizzo senza la misura, che la mette chi la chiede; dei filmati niente: si ricava dall'id */
{
    const struct js *t = js_in(js_primo((struct js *)x, "thumbnails"), "0"); const char *u = 0, *e;
    o[0] = 0; for (; t; t = t->dopo) { u = js_testo(js_in(t, "url"), u); if (js_num(js_in(t, "width"), 0) >= 200) break; }
    if (!u || strstr(u, "i.ytimg.com/vi/") || strpbrk(u, "\t\n ")) return;
    if (strstr(u, "googleusercontent.com/") || strstr(u, "ggpht.com/")) { if ((int)strlen(u) >= max + 40) return; snprintf(o, max, "%.*s", (int)((e = strrchr(u, '=')) ? (size_t)(e - u) : strlen(u)), u); return; }
    if ((int)strlen(u) < max) strcpy(o, u);
}
static int mu_durata(const char *s) { int n = 0, p = 0; for (; *s; s++) { if (*s == ':') p++; else if (*s < '0' || *s > '9') return 0; n++; } return p && p < 3 && n > 3 && n < 9; }
struct mu_voce { char tipo, id[64], tit[160], art[110], aid[40], alb[110], bid[40], dur[12], nota[90], img[210], par[200]; };
static const char *mu_pagina(const struct js *b) { return js_testo(js_in(b, "browseEndpointContextSupportedConfigs.browseEndpointContextMusicConfig.pageType"), ""); }
static void mu_id(char *o, int max, const char *s) { if (s && (int)strlen(s) < max && !s[strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_%=.")]) strcpy(o, s); else o[0] = 0; }
/* un pezzo di sottotitolo, fra un punto e l'altro: si capisce che cos'e' da dove porta */
static void mu_pezzo(struct mu_voce *v, char *s, const struct js *porta)
{
    static const char *const tipi[] = {"Brano", "Video", "Album", "Singolo", "EP", "Playlist", "Artista", "Classifica", 0}; char t[200]; const char *p = porta ? mu_pagina(porta) : ""; int i, n;
    pulito(t, sizeof t, s); s[0] = 0; if (!t[0]) return;
    if (strstr(p, "ARTIST") || strstr(p, "USER_CHANNEL")) { if (!v->art[0]) { pulito(v->art, sizeof v->art, t); mu_id(v->aid, sizeof v->aid, js_testo(js_in(porta, "browseId"), "")); if (strncmp(v->aid, "FE", 2) == 0) v->aid[0] = 0; return; } }
    else if (strstr(p, "ALBUM")) { if (!v->alb[0]) { pulito(v->alb, sizeof v->alb, t); mu_id(v->bid, sizeof v->bid, js_testo(js_in(porta, "browseId"), "")); } return; }
    if (mu_durata(t)) { pulito(v->dur, sizeof v->dur, t); return; }
    for (i = 0; tipi[i] && strcmp(t, tipi[i]); i++) ;
    if (v->tipo == 'B' && i < 2) return;
    if (!tipi[i] && !v->art[0] && !strstr(t, "riproduzion") && !strstr(t, "visualizzazion") && (v->tipo == 'B' || (v->tipo == 'A' && (t[0] < '0' || t[0] > '9')))) { pulito(v->art, sizeof v->art, t); return; }
    if ((n = strlen(v->nota)) > 60) return;
    if (n) { strcpy(v->nota + n, "  •  "); n += strlen(v->nota + n); }
    pulito(v->nota + n, sizeof v->nota - n, t);
}
static void mu_sotto(struct mu_voce *v, const struct js *testo)          /* i pezzi di un sottotitolo ("runs"), divisi dai punti */
{
    const struct js *r = js_in(testo, "runs.0"), *porta = 0; char b[600]; int n = 0;
    for (b[0] = 0; r; r = r->dopo) {
        const char *s = js_testo(js_in(r, "text"), ""); const struct js *e = js_in(r, "navigationEndpoint.browseEndpoint");
        if (strstr(s, "•") && strlen(s) < 8) { mu_pezzo(v, b, porta); n = 0; porta = 0; continue; }
        if (n < (int)sizeof b - 1) n += snprintf(b + n, sizeof b - n, "%s", s);
        if (e && !porta) porta = e;
    }
    mu_pezzo(v, b, porta);
}
static int mu_porta(struct mu_voce *v, const struct js *e)       /* e: dove porta la voce. 0 = non e' roba nostra */
{
    const struct js *b = js_in(e, "browseEndpoint"); const char *p = mu_pagina(b), *w = js_testo(uno_di(e, "watchEndpoint.videoId", "watchPlaylistEndpoint.videoId", 0), "");
    if (id_buono(w)) { v->tipo = 'B'; strcpy(v->id, w); return 1; }
    v->tipo = strstr(p, "ALBUM") || strstr(p, "AUDIOBOOK") ? 'A' : strstr(p, "PLAYLIST") ? 'P' : strstr(p, "ARTIST") || strstr(p, "USER_CHANNEL") ? 'R' : 0;
    if (!v->tipo || !b) return 0;
    mu_id(v->id, sizeof v->id, js_testo(js_in(b, "browseId"), "")); return v->id[0] != 0;
}
static void mu_manda(const struct mu_voce *v)
{
    if (!v->tit[0] || mu_voci >= N_VOCI) return;
    mu_voci++; ev("v %d\t%c\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n", mu_n, v->tipo, v->id, v->tit, v->art, v->aid, v->alb, v->bid, v->dur, v->nota, v->img, v->par);
}
static void mu_titolo(struct mu_voce *v, const struct js *t) { scritta(v->tit, sizeof v->tit, t); if (parole(v->tit) < 1) snprintf(v->tit, sizeof v->tit, "Senza un titolo leggibile qui"); }
static void mu_riga(struct js *x)               /* una riga di un elenco */
{
    static struct mu_voce v; const struct js *c0 = js_in(x, "flexColumns.0.musicResponsiveListItemFlexColumnRenderer.text"), *c; const char *id = js_testo(js_in(x, "playlistItemData.videoId"), ""); char d[40];
    memset(&v, 0, sizeof v);
    if (id_buono(id)) { v.tipo = 'B'; strcpy(v.id, id); } else if (!mu_porta(&v, js_in(x, "navigationEndpoint")) && !mu_porta(&v, js_in(c0, "runs.0.navigationEndpoint"))) return;
    if (!js_in(c0, "runs.0")) return;
    mu_titolo(&v, c0); for (c = js_in(x, "flexColumns.1"); c; c = c->dopo) mu_sotto(&v, js_in(c, "musicResponsiveListItemFlexColumnRenderer.text"));
    scritta(d, sizeof d, js_in(x, "fixedColumns.0.musicResponsiveListItemFixedColumnRenderer.text")); if (mu_durata(d)) snprintf(v.dur, sizeof v.dur, "%s", d);
    if (v.tipo == 'B' && !v.art[0] && mu_di) { strcpy(v.art, mu_di); strcpy(v.aid, mu_did); }
    mu_img(v.img, sizeof v.img, js_in(x, "thumbnail")); mu_manda(&v);
}
static void mu_carta(struct js *x)              /* un quadrato di uno scaffale */
{
    static struct mu_voce v; memset(&v, 0, sizeof v);
    if (!mu_porta(&v, js_in(x, "navigationEndpoint"))) return;
    mu_titolo(&v, js_in(x, "title")); mu_sotto(&v, js_in(x, "subtitle")); mu_img(v.img, sizeof v.img, js_in(x, "thumbnailRenderer")); mu_manda(&v);
}
static void mu_coda(struct js *x)               /* un brano della radio */
{
    static struct mu_voce v; const char *id = js_testo(js_in(x, "videoId"), ""); char d[40]; if (!id_buono(id)) return;
    memset(&v, 0, sizeof v); v.tipo = 'B'; strcpy(v.id, id); mu_titolo(&v, js_in(x, "title")); mu_sotto(&v, js_in(x, "longBylineText")); v.nota[0] = 0;
    scritta(d, sizeof d, js_in(x, "lengthText")); if (mu_durata(d)) snprintf(v.dur, sizeof v.dur, "%s", d);
    mu_img(v.img, sizeof v.img, js_in(x, "thumbnail")); mu_manda(&v);
}
static void mu_scaffale(struct js *x)
{
    char t[120], id[64], p[200]; const struct js *h = js_in(x, "header"), *k = js_primo((struct js *)h, "title"), *e; if (!k) k = js_in(x, "title");
    scritta(t, sizeof t, k); e = js_in(k, "runs.0.navigationEndpoint.browseEndpoint"); if (!e) e = js_in(x, "bottomEndpoint.browseEndpoint");
    mu_id(id, sizeof id, js_testo(js_in(e, "browseId"), "")); mu_id(p, sizeof p, js_testo(js_in(e, "params"), "")); ev("h %d\t%s\t%s\t%s\n", mu_n, t, id, p);
}
static void mu_testata(struct js *x)            /* di un album, un artista o una playlist */
{
    char t[160], s[340], n[200], a[120], u[210], r[64]; const char *q = js_testo(js_in(x, "startRadioButton.buttonRenderer.navigationEndpoint.watchEndpoint.playlistId"), 0);
    scritta(t, sizeof t, js_in(x, "title")); if (!t[0]) return;
    if (!q) {                                   /* un album o una playlist: la loro radio e' RDAMPL e il numero della playlist */
        const struct js *g = js_primo(js_primo(x, "playNavigationEndpoint"), "playlistId"); const char *z = js_testo(g, ""); static char d[80];
        if (!strncmp(z, "PL", 2) || !strncmp(z, "OLAK", 4) || !strncmp(z, "RDCLAK", 6)) { snprintf(d, sizeof d, "RDAMPL%.60s", z); q = d; }
    }
    scritta(a, sizeof a, js_in(x, "straplineTextOne")); scritta(n, sizeof n, js_in(x, "subtitle")); snprintf(s, sizeof s, "%s%s%s", a, a[0] && n[0] ? "  •  " : "", n);
    scritta(n, sizeof n, uno_di(x, "secondSubtitle", "monthlyListenerCount", "subscriptionButton.subscribeButtonRenderer.longSubscriberCountText"));
    mu_img(u, sizeof u, js_in(x, "thumbnail")); mu_id(r, sizeof r, q); ev("c %d\t%s\t%s\t%s\t%s\t%s\n", mu_n, t, s, n, u, r);
}
static void mu_cammina(struct js *x)
{
    static const char *const salta[] = {"menu", "overlay", "counterpart", "playerOverlays", "microformat", 0}; struct js *v; int i;
    for (v = x->figlio; v; v = v->dopo) {
        if (v->t != '{' && v->t != '[') continue;
        if (v->k) {
            for (i = 0; salta[i] && strcmp(v->k, salta[i]); i++) ;
            if (salta[i]) continue;
            if (!strcmp(v->k, "musicResponsiveListItemRenderer")) { mu_riga(v); continue; }
            if (!strcmp(v->k, "musicTwoRowItemRenderer")) { mu_carta(v); continue; }
            if (!strcmp(v->k, "playlistPanelVideoRenderer")) { mu_coda(v); continue; }
            if (!strcmp(v->k, "musicNavigationButtonRenderer")) {
                static struct mu_voce g; const struct js *e = js_in(v, "clickCommand.browseEndpoint"); memset(&g, 0, sizeof g); g.tipo = 'G';
                mu_id(g.id, sizeof g.id, js_testo(js_in(e, "browseId"), "")); mu_id(g.par, sizeof g.par, js_testo(js_in(e, "params"), "")); scritta(g.tit, sizeof g.tit, js_in(v, "buttonText")); if (g.id[0]) mu_manda(&g);
                continue; }
            if (!strcmp(v->k, "musicCardShelfRenderer")) {             /* il risultato migliore, e i suoi brani */
                static struct mu_voce c; memset(&c, 0, sizeof c); ev("h %d\tIl migliore\t\t\n", mu_n);
                if (mu_porta(&c, js_in(v, "title.runs.0.navigationEndpoint"))) { mu_titolo(&c, js_in(v, "title")); mu_sotto(&c, js_in(v, "subtitle")); mu_img(c.img, sizeof c.img, js_in(v, "thumbnail")); mu_manda(&c); }
                if (c.tipo == 'R') { static char di[110]; pulito(di, sizeof di, c.tit); mu_di = di; mu_did = c.id; if (strlen(c.id) >= sizeof c.aid) mu_di = 0; }
                if (js_in(v, "contents")) mu_cammina(js_in(v, "contents"));
                mu_di = 0;
                ev("h %d\t\t\t\n", mu_n); continue; }
            if (!strcmp(v->k, "musicCarouselShelfRenderer") || !strcmp(v->k, "musicShelfRenderer") || !strcmp(v->k, "gridRenderer")) {
                struct js *c; mu_scaffale(v); if ((c = js_in(v, "contents")) || (c = js_in(v, "items"))) mu_cammina(c);
                if ((c = js_in(v, "continuations"))) mu_cammina(c);
                continue; }
            if (!strcmp(v->k, "musicResponsiveHeaderRenderer") || !strcmp(v->k, "musicImmersiveHeaderRenderer") || !strcmp(v->k, "musicVisualHeaderRenderer") || !strcmp(v->k, "musicDetailHeaderRenderer")) { mu_testata(v); continue; }
            if (!strcmp(v->k, "nextContinuationData") || !strcmp(v->k, "nextRadioContinuationData")) { const char *s = js_testo(js_in(v, "continuation"), ""); if (!*mu_segno && strlen(s) < sizeof mu_segno) strcpy(mu_segno, s); continue; }
            if (!strcmp(v->k, "continuationCommand")) { const char *s = js_testo(js_in(v, "token"), ""); if (!*mu_segno && strlen(s) < sizeof mu_segno) strcpy(mu_segno, s); continue; }
        }
        mu_cammina(v);
    }
}

/* ---- i testi: fra le versioni che LRCLIB conosce, quella coi tempi e la durata piu' vicina; senno' una senza tempi */
static void mu_testo_riga(int n, long t, const char *s, int l) { char b[400], o[300]; snprintf(b, sizeof b, "%.*s", l > 390 ? 390 : l, s); pulito(o, sizeof o, b); ev("t %d\t%ld\t%s\n", n, t, o); }
static void mu_testo(struct js *j, int n, int dura)
{
    struct js *x; const char *meglio = 0, *piatto = 0, *s, *e; int d, scarto = 1 << 30, k = 0, sp = 1 << 30;
    for (x = js_in(j, "0"); x; x = x->dopo) {
        d = abs((int)js_num(js_in(x, "duration"), 0) - dura); s = js_testo(js_in(x, "syncedLyrics"), "");
        if (*s && d < scarto && (d <= 6 || !dura)) { scarto = d; meglio = s; }
        s = js_testo(js_in(x, "plainLyrics"), ""); if (*s && d < sp) { sp = d; piatto = s; }
    }
    for (s = meglio ? meglio : piatto; s && *s && k < 300; s = *e ? e + 1 : e, k++) {
        int m; float q; const char *p = s; long t = -1; if (!(e = strchr(s, '\n'))) e = s + strlen(s);
        if (meglio) { if (sscanf(s, "[%d:%f]", &m, &q) != 2 || m < 0 || m > 600 || !(p = memchr(s, ']', e - s))) continue; p++; t = m * 60000L + (long)(q * 1000); }
        mu_testo_riga(n, t, p, e - p);
    }
    ev("f %d %d\n", n, k);
}
static void mu_salti(struct js *j, int n, const char *id)
{
    struct js *x, *s; int k = 0;
    for (x = js_in(j, "0"); x; x = x->dopo) if (!strcmp(js_testo(js_in(x, "videoID"), ""), id)) for (s = js_in(x, "segments.0"); s && k < 16; s = s->dopo) {
        const struct js *a = js_in(s, "segment.0"), *b = js_in(s, "segment.1"); long da = a && a->t == '0' ? (long)(atof(a->s) * 1000) : -1, fino = b && b->t == '0' ? (long)(atof(b->s) * 1000) : -1;
        if (da >= 0 && fino > da + 1000 && !strcmp(js_testo(js_in(s, "actionType"), "skip"), "skip")) { ev("s %d %ld %ld\n", n, da, fino); k++; }
    }
    ev("f %d %d\n", n, k);
}
/* senza "(Official Video)", "[Remastered 2011]" e simili: LRCLIB non li conosce */
static void mu_nudo(char *t)
{
    char *p, *q; int i; static const char *const via[] = {" - Remaster", " - Live", " - Radio Edit", " feat.", " ft.", 0};
    for (p = t + 1; *t && *p; p++) if ((*p == '(' || *p == '[') && (q = strchr(p, *p == '(' ? ')' : ']'))) { while (p > t && p[-1] == ' ') p--; memmove(p, q + 1, strlen(q + 1) + 1); p--; if (p < t) break; }
    for (i = 0; via[i]; i++) if ((p = strstr(t, via[i])) && p > t) *p = 0;
}

/* ---- i comandi. Ritorna 0 = non e' dei nostri */
static int mu_ordine(char *s, int n, char *a)
{
    static const char *const FILTRI[] = {"t", "b EgWKAQIIAWoKEAMQBBAJEAoQBQ%3D%3D", "v EgWKAQIQAWoKEAMQBBAJEAoQBQ%3D%3D", "a EgWKAQIYAWoKEAMQBBAJEAoQBQ%3D%3D", "r EgWKAQIgAWoKEAMQBBAJEAoQBQ%3D%3D", "p EgWKAQIoAWoKEAMQBBAJEAoQBQ%3D%3D", 0};
    static char q[7000], t[5600]; struct lavoro *l; const char *base = getenv("YT_SERVER"); char *b; int i;
    switch (*s) {
    case 'H': chiedi(n, 'b', "browse", "\"browseId\":\"FEmusic_home\""); return 1;
    case 'K': chiedi(n, 'b', "browse", "\"browseId\":\"FEmusic_charts\""); return 1;
    case 'G': chiedi(n, 'b', "browse", "\"browseId\":\"FEmusic_moods_and_genres\""); return 1;
    case 'N': chiedi(n, 'b', "browse", "\"browseId\":\"FEmusic_new_releases_albums\""); return 1;
    case 'B': if ((b = strchr(a, ' '))) *b++ = 0; js_scrivi(t, sizeof t, a); i = snprintf(q, sizeof q, "\"browseId\":%s", t); if (b && *b) { js_scrivi(t, sizeof t, b); snprintf(q + i, sizeof q - i, ",\"params\":%s", t); } chiedi(n, 'b', "browse", q); return 1;
    case 'C':
        if (!*a || a[1] != ' ') return 1;
        for (i = 0; FILTRI[i] && FILTRI[i][0] != *a; i++) ;
        js_scrivi(t, sizeof t, a + 2); snprintf(q, sizeof q, FILTRI[i] && FILTRI[i][1] ? "\"query\":%s,\"params\":\"%s\"" : "\"query\":%s", t, FILTRI[i] ? FILTRI[i] + 2 : ""); chiedi(n, 's', "search", q); return 1;
    case 'R':
        if ((b = strchr(a, ' '))) *b++ = 0;
        if (b && *b) { js_scrivi(t, sizeof t, b); i = snprintf(q, sizeof q, "\"playlistId\":%s,\"isAudioOnly\":true", t); if (id_buono(a)) snprintf(q + i, sizeof q - i, ",\"videoId\":\"%s\"", a); } else { if (!id_buono(a)) { ev("f %d 0\n", n); return 1; } snprintf(q, sizeof q, "\"videoId\":\"%s\",\"playlistId\":\"RDAMVM%s\",\"isAudioOnly\":true", a, a); }
        chiedi(n, 'r', "next", q); return 1;
    case 'A': if (*a && a[1] == ' ') { js_scrivi(t, sizeof t, a + 2); snprintf(q, sizeof q, "\"continuation\":%s", t); chiedi(n, *a, *a == 's' ? "search" : *a == 'b' ? "browse" : "next", q); } return 1;
    case 'T': case 'S':
        if (!(l = nuovo(L_ALTRO, n))) { ev("e %d Troppe richieste insieme\n", n); return 1; }
        l->cosa = *s;
        if (*s == 'T') {
            char *ar = strchr(a, '\t'), *ti = ar ? strchr(ar + 1, '\t') : 0, *e1, *e2; l->w = atoi(a); if (!ti) { l->che = 0; ev("f %d 0\n", n); return 1; }
            *ti++ = 0; ar++; mu_nudo(ti); e1 = curl_easy_escape(l->c, ar, 0); e2 = curl_easy_escape(l->c, ti, 0);
            snprintf(l->url, sizeof l->url, "%s/api/search?artist_name=%.200s&track_name=%.300s", base ? base : "https://lrclib.net", e1 ? e1 : "", e2 ? e2 : ""); curl_free(e1); curl_free(e2);
        } else {
            unsigned char h[SHA256_DIGEST_LENGTH]; if (!id_buono(a)) { l->che = 0; ev("f %d 0\n", n); return 1; }
            SHA256((const unsigned char *)a, strlen(a), h); strcpy(l->id, a); snprintf(l->url, sizeof l->url, "%s/api/skipSegments/%02x%02x?category=music_offtopic", base ? base : "https://sponsor.ajay.app", h[0], h[1]);
        }
        return 1;
    case 'I': case 'P': case 'D': case 'F': return 1;           /* quelli del lato dei filmati: qui non ci sono */
    }
    return 0;
}
static void mu_arrivato(struct js *j, int n, char cosa)         /* una risposta di YouTube Music */
{
    char k[40]; mu_n = n; mu_voci = 0; mu_segno[0] = 0; mu_cammina(j);
    if (*mu_segno) { snprintf(k, sizeof k, "k %d %c ", n, cosa); evl(k, -1, mu_segno); }
    ev("f %d %d\n", n, mu_voci);
}
static void mu_altro(struct lavoro *l, CURLcode e, long s)      /* un testo, o le parti da saltare */
{
    struct js_mem m = {0}; struct js *j = !e && s == 200 && l->r.b ? js_leggi(&m, l->r.b) : 0; int n = l->n;
    if (!j && (e || (s != 200 && s != 404))) { fprintf(stderr, "%c: %s, HTTP %ld\n", l->cosa, curl_easy_strerror(e), s); ev("e %d %s\n", n, e ? "Internet non risponde" : "Non risponde"); }
    else if (l->cosa == 'T') mu_testo(j, n, l->w); else mu_salti(j, n, l->id);
    js_libera(&m); finito_l(l);
}
