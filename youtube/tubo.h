/* tubo.h - le richieste a YouTube: le stesse dei suoi programmi (youtubei/v1), senza account e senza chiavi. Qui ci sono quelli che danno gli
 * indirizzi dei filmati gia' pronti: niente cifre da risolvere. Se YouTube cambia qualcosa, quasi sempre basta aggiornare la tabella CL. */
#include "json.h"
struct cliente { int n; const char *nome, *ver, *agente, *altro; };
enum { C_PROD, C_PROD1, C_VISION, C_VR, C_N_, C_MUSICA = C_N_ };           /* nell'ordine in cui si provano per i filmati; l'ultimo e' YouTube Music, solo per gli elenchi (musica.h) */
static const struct cliente CL[C_N_ + 1] = {
    {92, "IOS_PRODUCER", "0.147.945", "com.google.ios.youtubeproducer/0.147.945 (iPhone16,2; U; CPU iOS 18_3_2 like Mac OS X;)",
     "\"deviceMake\":\"Apple\",\"deviceModel\":\"iPhone16,2\",\"osName\":\"iPhone\",\"osVersion\":\"18.3.2.22D82\""},
    {92, "IOS_PRODUCER", "0.100.0", "com.google.ios.youtubeproducer/0.100.0 (iPhone16,2; U; CPU iOS 18_3_2 like Mac OS X;)",       /* cosi' vecchio da' solo il 360p con l'audio dentro */
     "\"deviceMake\":\"Apple\",\"deviceModel\":\"iPhone16,2\",\"osName\":\"iPhone\",\"osVersion\":\"18.3.2.22D82\""},
    {101, "VISIONOS", "1.02", "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.0 Safari/605.1.15",
     "\"deviceMake\":\"Apple\",\"deviceModel\":\"RealityDevice17,1\",\"osName\":\"visionOS\",\"osVersion\":\"26.5.23O471\""},
    {28, "ANDROID_VR", "1.65.10", "com.google.android.apps.youtube.vr.oculus/1.65.10 (Linux; U; Android 12L; eureka-user Build/SQ3A.220605.009.A1) gzip",
     "\"deviceMake\":\"Oculus\",\"deviceModel\":\"Quest 3\",\"androidSdkVersion\":32,\"osName\":\"Android\",\"osVersion\":\"12L\""},
    {67, "WEB_REMIX", "1.20261201.01.00", "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36", "\"platform\":\"DESKTOP\""},
};
static char visitatore[600];                    /* lo da' YouTube con la prima risposta, e lo si ripete: resta in memoria e basta */

static void js_scrivi(char *o, int max, const char *s)          /* un testo fra virgolette, per una richiesta */
{
    int n = 0;
    o[n++] = '"';
    for (; *s && n < max - 9; s++) { if (*s == '"' || *s == '\\') { o[n++] = '\\'; o[n++] = *s; } else if ((unsigned char)*s < 32) n += snprintf(o + n, 8, "\\u%04x", *s); else o[n++] = *s; }
    o[n++] = '"'; o[n] = 0;
}
/* prepara la richiesta. cosa: "player", "search", "next", "browse"; corpo: gli altri campi, senza graffe. Ritorna le intestazioni, da liberare dopo; 0 = troppo lunga */
static struct curl_slist *tubo_prepara(CURL *c, int cl, const char *cosa, const char *corpo, struct risposta *r)
{
    static char b[8000], u[300], t[80]; const struct cliente *k = &CL[cl]; const char *base = getenv("YT_SERVER"); struct curl_slist *h = 0;
    snprintf(u, sizeof u, "%s/youtubei/v1/%s?prettyPrint=false", base ? base : cl == C_MUSICA ? "https://music.youtube.com" : "https://www.youtube.com", cosa);
    if (snprintf(b, sizeof b, "{\"context\":{\"client\":{\"clientName\":\"%s\",\"clientVersion\":\"%s\",%s,\"hl\":\"it\",\"gl\":\"IT\",\"userAgent\":\"%s\"%s%s%s}},%s}", k->nome, k->ver, k->altro, k->agente,
        *visitatore ? ",\"visitorData\":\"" : "", visitatore, *visitatore ? "\"" : "", corpo) >= (int)sizeof b) return 0;
    h = curl_slist_append(h, "Content-Type: application/json"); snprintf(t, sizeof t, "X-YouTube-Client-Name: %d", k->n); h = curl_slist_append(h, t);
    snprintf(t, sizeof t, "X-YouTube-Client-Version: %s", k->ver); h = curl_slist_append(h, t);
    if (cl == C_MUSICA) h = curl_slist_append(h, "Origin: https://music.youtube.com");
    rete_prepara(c, u, b, k->agente, h, 6 << 20, r); return h;
}
/* e' arrivata: s e' il codice HTTP, o meno l'errore di curl. Ritorna l'albero (r va liberata dopo m), o 0 col motivo in err */
static struct js *tubo_letta(long s, struct risposta *r, struct js_mem *m, char *err, int nerr)
{
    const char *v; struct js *j; m->p = 0;
    if (s < 0) snprintf(err, nerr, s == -CURLE_COULDNT_RESOLVE_HOST || s == -CURLE_COULDNT_CONNECT ? "Internet non risponde" : s == -CURLE_PEER_FAILED_VERIFICATION ? "L'ora dell'iPad non è giusta" : "Collegamento interrotto");
    else if (s != 200) { fprintf(stderr, "YouTube: HTTP %ld %.200s\n", s, r->b ? r->b : ""); snprintf(err, nerr, "YouTube ha risposto con l'errore %ld", s); }
    else if (!r->b || !(j = js_leggi(m, r->b))) snprintf(err, nerr, "La risposta di YouTube non si legge");
    else {
        if ((v = js_testo(js_in(j, "responseContext.visitorData"), 0)) && !*visitatore && strlen(v) < sizeof visitatore && v[strspn(v, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789%-_=")] == 0) strcpy(visitatore, v);
        return j;
    }
    free(r->b); r->b = 0; return 0;
}
static struct js *tubo(CURL *c, int cl, const char *cosa, const char *corpo, struct risposta *r, struct js_mem *m, char *err, int nerr)       /* tutto insieme, aspettando */
{
    struct curl_slist *h = tubo_prepara(c, cl, cosa, corpo, r); CURLcode e; long s = 0;
    if (!h) { snprintf(err, nerr, "Richiesta troppo lunga"); return 0; }
    e = curl_easy_perform(c); curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &s); curl_slist_free_all(h);
    if (e) fprintf(stderr, "YouTube: %s\n", curl_easy_strerror(e));
    return tubo_letta(e ? -(long)e : s, r, m, err, nerr);
}
static int id_buono(const char *s) { return strlen(s) == 11 && strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == 11; }

/* ---- gli indirizzi di un filmato */
struct flussi { struct { int alt; long long l; char u[4000]; } q[6]; int n; char a[4000]; long long la; const char *agente; char err[160]; };       /* q: dalla qualita' piu' alta; alt e' il nome che le da' YouTube (480p): un film
                                                   largo e' meno alto, ma largo uguale. a: l'audio; vuoto = sta nello stesso file */
static int solo_audio;                          /* "yt ascolta" */
static int scegli(const struct flussi *f, int alt)              /* la piu' alta che non supera alt, o la piu' bassa che c'e' */
{ int i; for (i = 0; i < f->n - 1 && f->q[i].alt > alt; i++) ; return i; }
/* la traccia audio: fra quelle dello stesso tipo, quella in italiano se si vuole il doppiaggio, senno' l'originale */
static int voce(const struct js *f, int italiano)
{
    const char *id = js_testo(js_in(f, "audioTrack.id"), ""); const struct js *d = js_in(f, "audioTrack.audioIsDefault");
    if (!*id) return 2;
    if (italiano && !strncmp(id, "it", 2)) return 4;
    return strstr(id, ".4") ? 3 : d && d->t == 't' ? 2 : 0;     /* 4: la voce originale; 3 e 10: doppiata */
}
static size_t niente_(char *p, size_t s, size_t n, void *d) { (void)p; (void)d; return s * n; }
static long long quanto(CURL *c, const char *url, const char *agente)          /* quanto e' lungo un file, quando la risposta non lo dice */
{
    curl_off_t l = -1; long h = 0;
    curl_easy_reset(c); rete_comune(c); curl_easy_setopt(c, CURLOPT_URL, url); curl_easy_setopt(c, CURLOPT_USERAGENT, agente); curl_easy_setopt(c, CURLOPT_NOBODY, 1L); curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L); curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, niente_);
    if (curl_easy_perform(c)) return -1;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &h); curl_easy_getinfo(c, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &l); return h == 200 ? (long long)l : -1;
}
static int flussi(CURL *c, const char *id, int cl, struct flussi *f)            /* ritorna 0, o -1 col motivo */
{
    char q[120]; struct risposta r; struct js_mem m; struct js *j, *x; const char *s; int meglio_a = -1, i, k;
    f->err[0] = f->a[0] = 0; f->n = 0; f->agente = CL[cl].agente;
    snprintf(q, sizeof q, "\"videoId\":\"%s\",\"contentCheckOk\":true,\"racyCheckOk\":true", id);
    if (!(j = tubo(c, cl, "player", q, &r, &m, f->err, sizeof f->err))) return -1;
    s = js_testo(js_in(j, "playabilityStatus.status"), "");
    if (strcmp(s, "OK")) { snprintf(f->err, sizeof f->err, "%s", js_testo(js_in(j, "playabilityStatus.reason"), "Questo video non si può vedere")); goto male; }
    for (x = js_in(j, "streamingData.adaptiveFormats.0"); x; x = x->dopo) {
        const char *t = js_testo(js_in(x, "mimeType"), ""), *u = js_testo(js_in(x, "url"), ""); long long l = js_num(js_in(x, "contentLength"), 0); int h = js_num(js_in(x, "height"), 0), w = js_num(js_in(x, "width"), 0), fps = js_num(js_in(x, "fps"), 0);
        if (!*u || l <= 0 || strlen(u) >= sizeof f->a) continue;
        if (strstr(t, "avc1") && !strncmp(t, "video/", 6)) {
            k = atoi(js_testo(js_in(x, "qualityLabel"), "")); if (k < 100) k = h > w && w > 0 ? w : h;                 /* girato: conta il lato corto, come nei nomi */
            if (fps > 32) continue;             /* a 60 al secondo l'iPad non ce la fa: di ogni misura ce n'e' sempre una a 30 */
            if (f->n && f->q[0].alt > 480 && k < f->q[0].alt) f->n = 0;             /* di quelle troppo grandi per l'iPad si tiene la meno grande, e solo se non c'e' altro */
            if (f->n && k > 480) continue;
            for (i = 0; i < f->n && f->q[i].alt > k; i++) ;
            if (i < f->n && f->q[i].alt == k) continue;
            if (f->n == 6) { if (i == 6) continue; f->n--; }
            memmove(&f->q[i+1], &f->q[i], (f->n - i) * sizeof f->q[0]); f->n++; f->q[i].alt = k; f->q[i].l = l; strcpy(f->q[i].u, u);
        } else if (strstr(t, "mp4a") && js_num(js_in(x, "itag"), 0) != 139) { i = voce(x, 0); if (i > meglio_a) { meglio_a = i; strcpy(f->a, u); f->la = l; } }
    }
    for (x = js_in(j, "streamingData.formats.0"); x && !f->n; x = x->dopo) {            /* filmato e audio nello stesso file */
        const char *t = js_testo(js_in(x, "mimeType"), ""), *u = js_testo(js_in(x, "url"), ""); int h = js_num(js_in(x, "height"), 0), w = js_num(js_in(x, "width"), 0);
        if (!*u || !strstr(t, "avc1") || !strstr(t, "mp4a") || strlen(u) >= sizeof f->a || h > 480) continue;
        f->q[0].l = js_num(js_in(x, "contentLength"), 0); if (f->q[0].l <= 0 && (f->q[0].l = quanto(c, u, f->agente)) <= 0) continue;
        strcpy(f->q[0].u, u); f->a[0] = 0; f->la = 0; f->q[0].alt = h > w && w > 0 ? w : h; f->n = 1;
    }
    if (!f->n && f->a[0] && solo_audio) { f->n = 1; f->q[0].alt = 0; f->q[0].l = f->la; strcpy(f->q[0].u, f->a); }          /* un brano senza immagini va bene lo stesso, se si ascolta e basta */
    if (!f->n) { snprintf(f->err, sizeof f->err, js_in(j, "streamingData.hlsManifestUrl") ? "Le dirette non si possono ancora vedere" : "YouTube non ha dato un formato adatto"); goto male; }
    js_libera(&m); free(r.b); return 0;
male:
    js_libera(&m); free(r.b); return -1;
}
