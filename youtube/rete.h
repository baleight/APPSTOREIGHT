/* rete.h - scaricare: una risposta intera in memoria (posta), o un filmato un pezzo alla volta mentre lo si guarda (struct fonte).
 * La fonte ha un filo suo che riempie un anello: chi legge non aspetta quasi mai, e quello che si e' gia' visto si butta. */
#include <curl/curl.h>
#include <pthread.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }

static void rete_comune(CURL *c)                /* quello che vale per ogni richiesta */
{
    const char *ca = getenv("METEO_CA"), *px = getenv("YT_PROXY");     /* il primo solo per le prove; il secondo col cavo e senza Wi-Fi: passa dal PC */
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L); curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 12L);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L); curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 200L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 15L);
    if (ca) curl_easy_setopt(c, CURLOPT_CAINFO, ca);
    if (px && *px) curl_easy_setopt(c, CURLOPT_PROXY, px);
}

/* ---- una risposta intera: r->b finisce sempre con uno zero */
struct risposta { char *b; size_t n, max; };
static size_t risp_scrivi(char *p, size_t s, size_t n, void *d)
{
    struct risposta *r = d; char *q; n *= s;
    if (n > r->max || r->n > r->max - n || !(q = realloc(r->b, r->n + n + 1))) return 0;
    r->b = q; memcpy(q + r->n, p, n); r->n += n; q[r->n] = 0; return n;
}
/* corpo 0 = GET; righe: intestazioni in piu', o 0 */
static void rete_prepara(CURL *c, const char *url, const char *corpo, const char *agente, struct curl_slist *righe, size_t max, struct risposta *r)
{
    memset(r, 0, sizeof *r); r->max = max;
    curl_easy_reset(c); rete_comune(c);
    curl_easy_setopt(c, CURLOPT_URL, url); curl_easy_setopt(c, CURLOPT_USERAGENT, agente); curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 40L); curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, risp_scrivi); curl_easy_setopt(c, CURLOPT_WRITEDATA, r);
    if (corpo) { curl_easy_setopt(c, CURLOPT_POST, 1L); curl_easy_setopt(c, CURLOPT_COPYPOSTFIELDS, corpo); }
    if (righe) curl_easy_setopt(c, CURLOPT_HTTPHEADER, righe);
}
/* ritorna il codice HTTP, o meno l'errore di curl */
static long rete_chiedi(CURL *c, const char *url, const char *corpo, const char *agente, struct curl_slist *righe, size_t max, struct risposta *r)
{
    long h = 0; CURLcode e;
    rete_prepara(c, url, corpo, agente, righe, max, r); e = curl_easy_perform(c); curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &h);
    if (!r->b && !(r->b = calloc(1, 1))) return -CURLE_OUT_OF_MEMORY;
    if (e) { fprintf(stderr, "rete: %s\n", curl_easy_strerror(e)); return -(long)e; }
    return h;
}

/* ---- un filmato: byte da..a gia' arrivati, in un anello di cap byte */
#define F_PEZZO (512 << 10)                     /* quanto si chiede per volta */
#define F_DIETRO (256 << 10)                    /* quello gia' letto che si tiene: il lettore torna un po' indietro */
struct fonte {
    char *url; const char *agente; int fd;      /* fd: un file, senza rete (-1: rete) */
    unsigned char *b; long long cap, lungo, da, a, vuole;
    int giro, ferma, guasto;                    /* giro: cresce a ogni salto; guasto: il codice HTTP, o 1 = la rete */
    pthread_t t; pthread_mutex_t m; pthread_cond_t c; int filo;
    long long fino;                             /* piu' in la' di cosi' non si scarica ancora: di un file dove poi si salta basta l'inizio, e la connessione resta buona */
    long passo;                                 /* byte al secondo del filmato: con dieci secondi gia' pronti si scarica solo il triplo, o i fotogrammi ne risentono */
    int g_;                                     /* il giro del pezzo che sta arrivando */
};
static long long f_posto(struct fonte *f)       /* quanto ci sta ancora, senza buttare quello che serve */
{ long long d = f->vuole - F_DIETRO; if (d < f->da) d = f->da; return f->cap - (f->a - d); }
static void f_aspetta(struct fonte *f, int t)   /* col lucchetto preso */
{ struct timespec q; clock_gettime(CLOCK_REALTIME, &q); q.tv_nsec += t * 1000000L; q.tv_sec += q.tv_nsec / 1000000000L; q.tv_nsec %= 1000000000L; pthread_cond_timedwait(&f->c, &f->m, &q); }
static size_t f_arriva(char *p, size_t s, size_t n, void *d)
{
    struct fonte *f = d; size_t fatti = 0; n *= s;
    pthread_mutex_lock(&f->m);
    while (fatti < n) {
        long long k, i;
        if (f->ferma || f->giro != f->g_) { pthread_mutex_unlock(&f->m); return 0; }
        if ((k = f_posto(f)) <= 0) { f_aspetta(f, 500); continue; }
        if (k > (long long)(n - fatti)) k = n - fatti;
        i = f->a % f->cap; if (k > f->cap - i) k = f->cap - i;
        memcpy(f->b + i, p + fatti, k); f->a += k; fatti += k;
        if (f->a - f->da > f->cap) f->da = f->a - f->cap;
        pthread_cond_broadcast(&f->c);
    }
    pthread_mutex_unlock(&f->m); return n;
}
static void *f_filo(void *d)
{
    struct fonte *f = d; CURL *c = curl_easy_init(); int male = 0;
    setpriority(PRIO_PROCESS, syscall(SYS_gettid), 15);         /* in Linux vale per questo filo solo */
    pthread_mutex_lock(&f->m);
    while (!f->ferma) {
        char r[64]; long h = 0; long long da = f->a, a, prima; CURLcode e;
        if (f->guasto || f->a >= f->lungo || f->a >= f->fino || f_posto(f) < f->cap / 8) { f_aspetta(f, 1000); continue; }
        long limite = f->passo > 0 && f->a - f->vuole > f->passo * 10 ? f->passo * 3 : 0;
        f->g_ = f->giro; a = da + F_PEZZO; if (a > f->fino) a = f->fino; if (a > f->lungo) a = f->lungo; a--;
        pthread_mutex_unlock(&f->m);
        curl_easy_reset(c); rete_comune(c); snprintf(r, sizeof r, "%lld-%lld", da, a);
        curl_easy_setopt(c, CURLOPT_URL, f->url); curl_easy_setopt(c, CURLOPT_RANGE, r); curl_easy_setopt(c, CURLOPT_USERAGENT, f->agente); curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 0L);        /* quando l'anello e' pieno il filo sta fermo: non e' la rete a essere lenta */
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, f_arriva); curl_easy_setopt(c, CURLOPT_WRITEDATA, f); curl_easy_setopt(c, CURLOPT_MAX_RECV_SPEED_LARGE, (curl_off_t)limite);
        e = curl_easy_perform(c); curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &h);
        pthread_mutex_lock(&f->m);
        prima = da;
        if (f->giro != f->g_ || f->ferma) { male = 0; continue; }
        if (h == 200 && prima > 0) { f->guasto = 1; }           /* non sa mandare un pezzo solo: quello arrivato e' l'inizio del file */
        else if (e || (h != 206 && h != 200)) {
            fprintf(stderr, "filmato: %s, HTTP %ld, da %lld\n", curl_easy_strerror(e), h, da);
            male = f->a > prima ? 1 : male + 1;
            if (h >= 400 && h < 500) f->guasto = h; else if (male > 5) f->guasto = 1; else f_aspetta(f, 300 * male);
        } else male = 0;
        pthread_cond_broadcast(&f->c);
    }
    pthread_mutex_unlock(&f->m); curl_easy_cleanup(c); return 0;
}
/* url: indirizzo (serve lungo) o /file. fino: quanto scaricarne prima che qualcuno legga oltre, o salti (0 = tutto) */
static int f_apri(struct fonte *f, const char *url, long long lungo, const char *agente, long long cap, long long fino)
{
    memset(f, 0, sizeof *f); f->fd = -1; f->agente = agente;
    pthread_mutex_init(&f->m, 0); pthread_cond_init(&f->c, 0);
    if (*url == '/') { struct stat s; if ((f->fd = open(url, O_RDONLY | O_CLOEXEC)) < 0 || fstat(f->fd, &s)) return -1; f->lungo = f->a = s.st_size; return 0; }
    if (lungo <= 0) return -1;
    if (cap > lungo) cap = lungo;
    f->lungo = lungo; f->cap = cap; f->fino = fino ? fino : lungo; f->url = strdup(url);
    if (!f->url || !(f->b = malloc(cap)) || pthread_create(&f->t, 0, f_filo, f)) return -1;
    f->filo = 1; return 0;
}
static void f_chiudi(struct fonte *f)
{
    if (f->filo) { pthread_mutex_lock(&f->m); f->ferma = 1; pthread_cond_broadcast(&f->c); pthread_mutex_unlock(&f->m); pthread_join(f->t, 0); }
    if (f->fd >= 0) close(f->fd);
    free(f->b); free(f->url); memset(f, 0, sizeof *f); f->fd = -1;
}
/* legge da pos: quanti byte, 0 = fine, -1 = guasto o interrotto. basta(chi) si chiama ogni tanto mentre si aspetta: 1 = lascia perdere */
static int f_leggi(struct fonte *f, long long pos, unsigned char *o, int n, int (*basta)(void *), void *chi)
{
    long long k, i;
    if (f->fd >= 0) return pread(f->fd, o, n, pos);
    if (pos >= f->lungo) return 0;
    pthread_mutex_lock(&f->m); f->vuole = pos;
    if (pos >= f->a) f->fino = f->lungo;
    if (pos < f->da || pos > f->a + F_PEZZO / 2) { f->giro++; f->da = f->a = pos; }     /* lontano: si riparte da li' */
    pthread_cond_broadcast(&f->c);
    while (f->a <= pos && !f->guasto) { f_aspetta(f, 50); pthread_mutex_unlock(&f->m); if (basta && basta(chi)) return -1; pthread_mutex_lock(&f->m); }
    if (f->a <= pos) { pthread_mutex_unlock(&f->m); return -1; }
    k = f->a - pos; if (k > n) k = n;
    i = pos % f->cap; if (k > f->cap - i) k = f->cap - i;
    memcpy(o, f->b + i, k); f->vuole = pos + k; pthread_cond_broadcast(&f->c); pthread_mutex_unlock(&f->m); return (int)k;
}
static long long f_pronti(struct fonte *f, long long pos)       /* quanti byte ci sono gia', da pos in poi; se da li' non ce n'e' piu': un numero enorme */
{
    long long r;
    if (f->fd >= 0) return 1LL << 40;
    pthread_mutex_lock(&f->m); r = f->a >= f->lungo && pos >= f->da ? 1LL << 40 : pos >= f->da && pos <= f->a ? f->a - pos : 0; pthread_mutex_unlock(&f->m); return r;
}
