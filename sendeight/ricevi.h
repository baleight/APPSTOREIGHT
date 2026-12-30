/* ricevi.h - la parte che risponde agli altri: presentarsi, chiedere il permesso sull'iPad, prendere i file. Una sessione per volta */
#define FILE_MAX 200
#define COLL_MAX 8
enum { R_NIENTE, R_CHIEDE, R_VA, R_NO };
static struct {
    int st, ser, n, attivi, fd[COLL_MAX]; char id[33]; struct in_addr ip; long long tot, fatto, max; long ultimo;     /* max: quanto si puo' ricevere, lo dice l'interfaccia */
    struct ricf { char *id, tok[33], nome[121], sha[65]; long long peso; int st; } f[FILE_MAX];      /* st: 0 da prendere, 1 arriva, 2 preso */
} R;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int manda_ferma(const char *id, struct in_addr ip);              /* manda.h */
static void ric_via(int i) { char p[300]; snprintf(p, sizeof p, "%s/r%d.%d", cartella, R.ser, i); unlink(p); }
static void ric_chiudi(const char *perche)      /* con mx preso. perche 0 = finita bene */
{
    int i; if (!R.st) return;
    for (i = 0; i < COLL_MAX; i++) if (R.fd[i]) shutdown(R.fd[i] - 1, SHUT_RDWR);
    if (perche) dice("X\t%s", perche); else dice("K\tr");
    for (i = 0; i < R.n; i++) { if (R.f[i].st == 1) ric_via(i); free(R.f[i].id); }
    R.st = R_NIENTE; R.n = R.attivi = 0; memset(R.fd, 0, sizeof R.fd); memset(R.f, 0, sizeof R.f); R.ser++; pthread_cond_broadcast(&cv);
}
static void ric_prepara(struct con *c, struct richiesta *q, struct in_addr ip)
{
    char *t = corpo_testo(c, &q->c, 1 << 20), n[200], *o; struct js_mem m; struct js *r, *fs, *f; int i = 0, ser, st; long fine; long long tot = 0;
    if (!t || !(r = js_leggi(&m, t))) { free(t); rispondi(c, 400, 0); return; }
    fs = js_in(r, "files"); pulisci(n, sizeof n, js_testo(js_in(r, "info.alias"), ""), 0); if (!*n) snprintf(n, sizeof n, "%s", inet_ntoa(ip));
    if (r->t != '{' || !fs || fs->t != '{' || fs->n < 1 || fs->n > FILE_MAX) { st = 400; goto via; }
    f = fs->figlio;
    if (fs->n == 1 && !strncmp(js_testo(js_in(f, "fileType"), ""), "text", 4) && *js_testo(js_in(f, "preview"), "")) {          /* un messaggio: e' gia' tutto qui, e non si scrive niente */
        if (!(o = malloc(33000))) { st = 500; goto via; }
        pulisci(o, 33000, js_testo(js_in(f, "preview"), ""), 1); dice("T\t%s\t%s", n, o); free(o); st = 204; goto via;
    }
    pthread_mutex_lock(&mx);
    if (R.st || !ricevo) { st = ricevo ? 409 : 403; goto molla; }
    for (; f; f = f->dopo, i++) {
        long long p = js_num(js_in(f, "size"), -1); const char *s = js_testo(js_in(f, "sha256"), "");
        if (f->t != '{' || p < 0 || p > 1LL << 40 || strlen(f->k) > 200) break;
        R.f[i].peso = p; tot += p; nome_file(R.f[i].nome, sizeof R.f[i].nome, js_testo(js_in(f, "fileName"), "")); caso(R.f[i].tok);
        if (strlen(s) == 64) strcpy(R.f[i].sha, s);
        if (!(R.f[i].id = strdup(f->k))) break;
    }
    R.n = i;
    if (f || tot > R.max) {
        if (!f) dice("E\t%s vuole mandare %lld MB: adesso ce ne stanno %lld", n, (tot + 999999) / 1000000, R.max / 1000000);
        for (i = 0; i < FILE_MAX; i++) free(R.f[i].id);
        memset(R.f, 0, sizeof R.f); R.n = 0; st = f ? 400 : 403; goto molla;
    }
    R.st = R_CHIEDE; R.ip = ip; R.tot = tot; R.fatto = 0; ser = R.ser; caso(R.id);
    dice("Q\t%d\t%lld\t%s", R.n, tot, n); for (i = 0; i < R.n; i++) dice("q\t%d\t%lld\t%s", i, R.f[i].peso, R.f[i].nome);
    for (fine = ms() + 120000; R.ser == ser && R.st == R_CHIEDE; ) {
        struct timespec a; struct pollfd p = {c->fd, POLLIN}; clock_gettime(CLOCK_REALTIME, &a); a.tv_nsec += 300000000; if (a.tv_nsec >= 1000000000) { a.tv_sec++; a.tv_nsec -= 1000000000; }
        pthread_cond_timedwait(&cv, &mx, &a);
        if (R.ser == ser && R.st == R_CHIEDE && (ms() > fine || poll(&p, 1, 0) > 0)) ric_chiudi(ms() > fine ? "Nessuna risposta in tempo" : "La richiesta è stata ritirata");
    }
    st = 403;
    if (R.ser == ser && R.st == R_NO) ric_chiudi("Rifiutato");
    else if (R.ser == ser && R.st == R_VA) {
        size_t cap = 200, l; char *b; for (i = 0; i < R.n; i++) cap += 6 * strlen(R.f[i].id) + 60;
        if ((b = malloc(cap))) {
            l = sprintf(b, "{\"sessionId\":\"%s\",\"files\":{", R.id);
            for (i = 0; i < R.n; i++) { b[l++] = '"'; l = js_scrivi(b + l, R.f[i].id) - b; l += sprintf(b + l, "\":\"%s\"%s", R.f[i].tok, i + 1 < R.n ? "," : ""); }
            strcpy(b + l, "}}"); R.ultimo = ms(); pthread_mutex_unlock(&mx); rispondi(c, 200, b); free(b); st = 0; goto via;
        }
        ric_chiudi("Memoria finita"); st = 500;
    }
molla: pthread_mutex_unlock(&mx);
via: js_libera(&m); free(t); if (st) rispondi(c, st, 0);
}
static void ric_file(struct con *c, struct richiesta *q, struct in_addr ip)
{
    char id[210], ses[40], tok[40], p[300], h[65], *b = 0; int i, k, ser, r = 0, fd = -1, st = 500; long long peso, n = 0; EVP_MD_CTX *md = 0; struct ricf *f;
    if (!parametro(q->via, "sessionId", ses, sizeof ses) || !parametro(q->via, "fileId", id, sizeof id) || !parametro(q->via, "token", tok, sizeof tok)) { rispondi(c, 400, 0); return; }
    pthread_mutex_lock(&mx);
    for (i = 0; i < R.n && strcmp(R.f[i].id, id); i++) ;
    if (R.st != R_VA || R.ip.s_addr != ip.s_addr || strcmp(ses, R.id) || i == R.n || strlen(tok) != 32 || CRYPTO_memcmp(tok, R.f[i].tok, 32)) { pthread_mutex_unlock(&mx); rispondi(c, 403, 0); return; }
    for (k = 0; k < COLL_MAX && R.fd[k]; k++) ;
    f = R.f + i; peso = f->peso;
    if (f->st || k == COLL_MAX || (!q->c.pezzi && q->c.resto != peso)) { st = f->st || k == COLL_MAX ? 409 : 400; pthread_mutex_unlock(&mx); rispondi(c, st, 0); return; }
    f->st = 1; R.fd[k] = c->fd + 1; R.attivi++; ser = R.ser; if (*f->sha) md = EVP_MD_CTX_new(); snprintf(p, sizeof p, "%s/r%d.%d", cartella, ser, i);
    pthread_mutex_unlock(&mx);
    if (md) EVP_DigestInit_ex(md, EVP_sha256(), 0);
    unlink(p); c->scade = 0; b = malloc(PEZZO);
    if (b && (fd = open(p, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600)) >= 0)
        while ((r = corpo_leggi(c, &q->c, b, PEZZO)) > 0) {
            if ((n += r) > peso) { r = -1; st = 400; break; }
            if (write(fd, b, r) != r) { r = -1; st = 507; break; }
            if (md) EVP_DigestUpdate(md, b, r);
            pthread_mutex_lock(&mx); if (R.ser != ser) r = -1; else { R.fatto += r; R.ultimo = ms(); } pthread_mutex_unlock(&mx);
            if (r < 0) break;
        }
    if (fd >= 0) { close(fd); if (r < 0 && st == 500) st = 400; } else r = -1;        /* 400: si e' interrotto, o i pezzi non tornano */
    free(b);
    if (!r) { st = n == peso ? 200 : 400; if (st == 200 && md) { unsigned char d[32]; unsigned l = 32; EVP_DigestFinal_ex(md, d, &l); esadecimale(h, d, 32); } }
    pthread_mutex_lock(&mx);
    if (R.ser != ser) { st = 403; unlink(p); }
    else {
        if (st == 200 && md && strcasecmp(h, f->sha)) st = 422;
        R.fd[k] = 0; R.attivi--; R.ultimo = ms();
        if (st == 200) { f->st = 2; dice("F\t%d\t%s\t%s", i, p, f->nome); for (k = 0; k < R.n && R.f[k].st == 2; k++) {} if (k == R.n) { R.attivi = 0; ric_chiudi(0); } }
        else { f->st = 0; R.fatto -= n; unlink(p); if (st == 507) ric_chiudi("Memoria finita"); else dice("E\tUn file è arrivato male: %s", f->nome); }
    }
    pthread_mutex_unlock(&mx); EVP_MD_CTX_free(md); rispondi(c, st, 0);
}
static int collegati;
struct ospite { int s; struct in_addr ip; };
static void *f_servi(void *x)
{
    struct ospite o = *(struct ospite *)x; struct con *c = calloc(1, sizeof *c); struct richiesta q; char b[800], *t; struct js_mem m; struct js *r; struct dove d; const char *v; int post;
    free(x); if (!c) { close(o.s); goto fine; }
    c->fd = o.s; con_tempo(o.s, 5); c->scade = ms() + 15000;
    if (!(c->l = SSL_new(cx_srv)) || !SSL_set_fd(c->l, o.s) || SSL_accept(c->l) != 1) goto via;
    con_tempo(o.s, 20); if (richiesta(c, &q)) { rispondi(c, 400, 0); scola(c, &q.c); goto via; }
    v = q.via; post = !strcmp(q.metodo, "POST"); if (strncmp(v, API, strlen(API))) { rispondi(c, 404, 0); if (!q.c.fine) scola(c, &q.c); goto via; }
    v += strlen(API); snprintf(b, sizeof b, "{%s}", info(-1));
    #define VIA(n) (!strncmp(v, n, sizeof n - 1) && (!v[sizeof n - 1] || v[sizeof n - 1] == '?'))
    if (!post) rispondi(c, VIA("info") ? 200 : 404, VIA("info") ? b : 0);
    else if (VIA("register")) {
        t = corpo_testo(c, &q.c, 16384);
        if (t && (r = js_leggi(&m, t))) { if (r->t == '{' && !dove_da(r, o.ip, &d)) presenta(r, o.ip, d.porta, d.tls, 0); js_libera(&m); rispondi(c, 200, b); } else rispondi(c, 400, 0);
        free(t);
    } else if (VIA("prepare-upload")) ric_prepara(c, &q, o.ip);
    else if (VIA("upload")) ric_file(c, &q, o.ip);
    else if (VIA("cancel")) {
        char s[40] = ""; int c_e; parametro(v, "sessionId", s, sizeof s);
        pthread_mutex_lock(&mx); c_e = R.st && R.ip.s_addr == o.ip.s_addr && (R.st == R_CHIEDE || !strcmp(s, R.id)); if (c_e) ric_chiudi("Annullato da chi mandava");
        else c_e = manda_ferma(s, o.ip);
        pthread_mutex_unlock(&mx); rispondi(c, c_e ? 200 : 403, 0);
    } else rispondi(c, 404, 0);
    if (!q.c.fine) scola(c, &q.c);
via: con_chiudi(c);
fine: __sync_fetch_and_sub(&collegati, 1); return 0;
}
