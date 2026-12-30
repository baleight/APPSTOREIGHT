/* yt.c - YouTube sull'iPad, senza PC: cerca, legge gli elenchi e fa vedere i filmati. Un programma solo, con piu' mestieri:
 *   yt guarda ID ALTEZZA DA         un filmato di YouTube: qualita' (480, 360...; 0 = automatica), istante da cui cominciare (ms)
 *   yt guarda FILE [FILE AUDIO]     un filmato dal disco (per le prove, e per i file MP4)
 *   yt servizio                     ricerche, canali, dettagli, novita' e miniature: elenco.h
 *   yt ascolta ID DA                solo l'audio di un filmato, senza schermo: gli stessi comandi ed eventi di guarda
 *   yt brani                        il lato musicale: scaffali, ricerca, album, radio, testi e copertine: musica.h
 *   yt flussi ID                    solo gli indirizzi, per capire che cosa non va
 * GPL-2.0 o successiva; FFmpeg (LGPL-2.1), curl e OpenSSL sono collegati dentro. */
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <sys/mman.h>
#include "testi.h"
#include "rete.h"

/* gli eventi per l'interfaccia, sul descrittore 3: una riga per volta. Se chi legge e' lento si aspetta, ma non per sempre */
static void ev_manda(const char *s, int n)
{
    int k = 0;
    while (k < n) { int r = write(3, s + k, n - k); if (r > 0) k += r; else if (r < 0 && (errno == EAGAIN || errno == EINTR)) { struct pollfd p = {3, POLLOUT, 0}; if (poll(&p, 1, 2000) == 0) return; } else exit(0); }
}
static void ev(const char *f, ...) __attribute__((format(printf, 1, 2)));
static void ev(const char *f, ...)
{
    char s[1600]; va_list a; int n;
    va_start(a, f); n = vsnprintf(s, sizeof s, f, a); va_end(a);
    if (n >= (int)sizeof s) { n = sizeof s - 1; s[n-1] = '\n'; }
    ev_manda(s, n);
}
static void evl(const char *prima, int n, const char *lungo)   /* una riga lunga: prima, il numero (se non e' negativo), il resto */
{
    static char s[8200]; int k = n < 0 ? snprintf(s, sizeof s, "%s%s\n", prima, lungo) : snprintf(s, sizeof s, "%s%d\t%s\n", prima, n, lungo);
    if (k >= (int)sizeof s) { k = sizeof s - 1; s[k-1] = '\n'; }
    ev_manda(s, k);
}
#include "tubo.h"
#include "elenco.h"
#include "scala.h"
#include "audio.h"
#include "guarda.h"

static int schermo(void)                        /* il file condiviso con l'interfaccia */
{
    const char *n = getenv("NSIPAD_SHM"); int f;
    if (!n || (f = open(n, O_RDWR | O_CREAT | O_CLOEXEC, 0600)) < 0 || ftruncate(f, AREA * 4)) return -1;
    px = mmap(0, AREA * 4, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0); close(f); return px == MAP_FAILED ? -1 : 0;
}
static int da_file(char **f, int n)
{
    const char *u[2] = {f[0], n > 1 ? f[1] : 0}; long long l[2] = {0, 0}; int r;
    if (apri(u, l, n > 1 ? 2 : 1, "", 0) || (!sv && !sa)) { ev("E Questo video non si può aprire\nF\n"); return 1; }
    r = guarda(0); if (r < 0) ev("E Il video si è interrotto\nF\n");
    return r < 0;
}
/* Un indirizzo vale sei ore, e solo per la rete da cui lo si e' chiesto: se smette di andare se ne chiede un altro e si riprende da dove si era */
static int da_youtube(const char *id, long long da)
{
    static struct flussi f; CURL *c = curl_easy_init(); int cl = getenv("YT_CLIENTE") ? atoi(getenv("YT_CLIENTE")) & 3 : C_PROD, male = 0, r, i; long t = 0, t_f = 0;
    adesso = da;
    for (;;) {
        const char *u[2] = {0, f.a}; long long l[2]; int solo;
        ev("L 1\n"); comandi(0); if (cm.esci) return 0;
        if (cm.vai >= 0 || cm.salta) { adesso = FFMAX(0, (cm.vai >= 0 ? cm.vai * 1000 : adesso) + cm.salta * 1000000LL); cm.vai = -1; cm.salta = 0; }
        if (!f.n || ms() - t_f > 4 * 3600 * 1000L) {
            for (r = -1, i = 0; r && i < C_N_; i++, cl = (cl + 1) % C_N_) if (!(r = flussi(c, id, cl, &f))) break;
            if (r) { if (++male < 4 && adesso > 0) { comandi(1500); if (cm.esci) return 0; continue; } ev("E %s\nF\n", f.err); return 1; }
            t_f = ms();
        }
        fl = &f; i = giusta(); alt_ora = f.q[i].alt; misurati = 0; fprintf(stderr, "%s: %s, %dp da %lld ms\n", id, CL[cl].nome, alt_ora, adesso / 1000);
        u[0] = f.q[i].u; l[0] = f.q[i].l; l[1] = f.la; perso = 0; solo = cm.solo && f.a[0]; cieco = cm.solo && !solo; dillo_k();
        t = ms(); r = apri(u + solo, l + solo, f.a[0] && !solo ? 2 : 1, f.agente, adesso) ? -1 : guarda(adesso);
        chiudi(); av_frame_free(&ultimo); memset(sc_per, 0, sizeof sc_per); au_zitto(&au); au_vuota(&au);
        if (cm.esci || r == 0) return 0;
        if (r == 1 || cm.vai >= 0 || cm.salta) continue;        /* e' cambiato qualcosa, o c'era un comando mentre si apriva */
        fprintf(stderr, "si riprova da %lld ms: rete %d\n", adesso / 1000, perso);
        if (ms() - t > 60000) male = 0;         /* andava da un pezzo: non e' lo stesso guasto */
        if (++male > 4) { ev("E %s\nF\n", perso ? "Internet non risponde" : "Il video si è interrotto"); return 1; }
        f.n = 0; if (perso == 403) cl = (cl + 1) % C_N_; else comandi(500 * male);
    }
}
int main(int argc, char **argv)
{
    int r = 2;
    signal(SIGPIPE, SIG_IGN); curl_global_init(CURL_GLOBAL_DEFAULT); av_log_set_level(AV_LOG_ERROR);
    if (argc >= 3 && !strcmp(argv[1], "flussi")) {
        static struct flussi f; CURL *c = curl_easy_init(); int i, k;
        for (i = 0; i < C_N_; i++) { long t = ms(); if (flussi(c, argv[2], i, &f)) printf("%-13s no: %s\n", CL[i].nome, f.err); else { printf("%-13s in %ld ms, audio %lld KB, filmato", CL[i].nome, ms() - t, f.la >> 10); for (k = 0; k < f.n; k++) printf(" %dp %lld KB", f.q[k].alt, f.q[k].l >> 10); printf("\n"); if (argc > 3) { for (k = 0; k < f.n; k++) printf("%s\n", f.q[k].u); printf("%s\n", f.a); } } }
        return 0;
    }
    fcntl(3, F_SETFL, fcntl(3, F_GETFL) | O_NONBLOCK);
    if (argc == 2 && !strcmp(argv[1], "servizio")) {
        const char *n = getenv("YT_MINI"); int f = n ? open(n, O_RDWR | O_CREAT | O_CLOEXEC, 0600) : -1; size_t q = N_MINI * MINI_W * MINI_H * 4;
        if (f < 0 || ftruncate(f, q) || (mini = mmap(0, q, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0)) == MAP_FAILED) return 1;
        close(f); servizio(); return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "brani")) {
        const char *n = getenv("YT_MINI"); int f = n ? open(n, O_RDWR | O_CREAT | O_CLOEXEC, 0600) : -1; size_t q = (N_QUAD * QUAD * QUAD + GRANDE * GRANDE) * 4;
        if (f < 0 || ftruncate(f, q) || (mini = mmap(0, q, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0)) == MAP_FAILED) return 1;
        close(f); brani = 1; passo = alta = QUAD; passo_q = QUAD * QUAD; caselle = N_QUAD; servizio(); return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "ascolta")) {
        if (!(au.fifo = malloc(AU_FIFO * 4)) || !id_buono(argv[2])) return 2;
        solo_audio = cm.solo = 1; comandi(0); cm.solo = 1; r = da_youtube(argv[2], argc > 3 ? atoll(argv[3]) * 1000 : 0);
        fflush(0); _exit(r);
    }
    if (argc >= 3 && !strcmp(argv[1], "guarda")) {
        if (schermo() || !(au.fifo = malloc(AU_FIFO * 4))) return 1;
        memset(px, 0, AREA * 4); comandi(0);
        cm.scelta = argc > 3 && argv[2][0] != '/' ? atoi(argv[3]) : 0;
        r = argv[2][0] == '/' ? da_file(argv + 2, argc - 2) : id_buono(argv[2]) ? da_youtube(argv[2], argc > 4 ? atoll(argv[4]) * 1000 : 0) : 2;
        fflush(0); _exit(r);                    /* i fili che stanno ancora chiudendo una connessione non servono piu' */
    }
    return r;
}
