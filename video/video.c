/* video.c - lettore video per ipadui: chiede fotogrammi JPEG a tubo.py (sul PC)
 * e li decodifica nel file condiviso NSIPAD_SHM (1024x676 XRGB, in verticale 768x932), con lo stesso
 * dialogo del browser: comandi su stdin, eventi sul descrittore 3.
 *   uso: video INDIRIZZO PORTA ID AUDIO(0|1) LARGHEZZA(640|1024) [PAGINA_W PAGINA_H]
 *   ID che comincia con "/": file .ipv preparato da archivio.py (nell'archivio o nei Documenti), senza PC.
 *   comandi: N fotogramma mostrato | P 0|1 riprendi/pausa | J sec (salta) | A 0|1 audio | Z larghezza | O w h (pagina: gira) | Q
 *   eventi:  D x y w h | P istante durata (ms) | L 0/1 (attesa) | S pausa | E testo | F fine | W w h (pagina girata) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <setjmp.h>
#include <signal.h>
#include <time.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <jpeglib.h>
#define AREA (768 * 932)                        /* come PG_AREA in ipadui */
static int W = 1024, H = 676, last_len;         /* last_len: ultimo fotogramma intero, per ridisegnarlo girando */
static int locale;                              /* 0 = dal PC; per i file 1 = piccolo (1:1), 2 = grande */
#define MAXJ (2 << 20)
static unsigned *px; static unsigned char *jb; static int sk = -1;
static struct { struct jpeg_error_mgr m; jmp_buf j; } er;
static void jerr(j_common_ptr c) { (void)c; longjmp(er.j, 1); }
static void jmsg(j_common_ptr c) { (void)c; }
static void ev(const char *f, int a, int b) { char s[96]; int n = snprintf(s, sizeof s, f, a, b); if (write(3, s, n) < 0 && errno != EAGAIN) exit(0); }
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }

static char cmd[256]; static int cn, paused, jump, want_a = -1, want_w, shown, quit;
static int show(int len);
static void page(int w, int h)
{
    if (w < 1 || h < 1 || w > 1024 || h > 1024 || w * h > AREA) return;
    W = w; H = h; memset(px, 0, AREA * 4); ev("W %d %d\n", W, H);
    if (last_len) show(last_len);
}
static int commands(int wait)                   /* 1 = qualcosa da fare subito */
{
    struct pollfd p = {0, POLLIN, 0}; char *e, *s; int n;
    if (poll(&p, 1, wait) > 0) {
        n = read(0, cmd + cn, sizeof cmd - 1 - cn);
        if (n == 0) quit = 1;
        if (n > 0) cn += n;
        cmd[cn] = 0;
        for (s = cmd; (e = strchr(s, '\n')); s = e + 1) {
            *e = 0;
            if (*s == 'P') paused = atoi(s + 1) != 0;
            if (*s == 'J') jump += atoi(s + 1);
            if (*s == 'A') want_a = atoi(s + 1) != 0;
            if (*s == 'Z') want_w = atoi(s + 1);
            if (*s == 'O') { int w, h; if (sscanf(s + 1, "%d %d", &w, &h) == 2) page(w, h); }
            if (*s == 'N') shown = 1;
            if (*s == 'Q') quit = 1;
        }
        cn -= s - cmd; memmove(cmd, s, cn); if (cn == sizeof cmd - 1) cn = 0;
    }
    return quit || jump || paused || want_a >= 0 || want_w;
}
static void nap300(void) { struct timespec t = {0, 300000000}; nanosleep(&t, 0); }
static int get(void *b, int n, int stop)        /* 0 = ok; -1 = chiuso; 1 = interrotto da un comando */
{
    char *p = b; int all = n;
    while (n > 0) {
        struct pollfd f[2] = {{sk, POLLIN, 0}, {0, POLLIN, 0}}; int r;
        if (poll(f, stop && n == all ? 2 : 1, 30000) <= 0) return -1;      /* un pezzo gia' iniziato si finisce */
        if (stop && n == all && f[1].revents && commands(0)) return 1;
        if (!f[0].revents) continue;
        r = read(sk, p, n);
        if (r <= 0) return -1;
        p += r; n -= r;
    }
    return 0;
}
static int open_stream(const char *ip, int port, const char *id, int t, int a, int w)
{
    struct sockaddr_in sa = {.sin_family = AF_INET, .sin_port = htons(port)}; char s[256]; int n = 0, one = 1, r;
    if (sk >= 0) close(sk);
    if ((sk = socket(AF_INET, SOCK_STREAM, 0)) < 0 || inet_pton(AF_INET, ip, &sa.sin_addr) != 1 || connect(sk, (void *)&sa, sizeof sa)) return -1;
    setsockopt(sk, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    r = snprintf(s, sizeof s, "GET /flusso?v=%s&t=%d&a=%d&w=%d HTTP/1.0\r\n\r\n", id, t, a, w);
    if (write(sk, s, r) != r) return -1;
    {   struct pollfd f = {sk, POLLIN, 0}; int k;                   /* yt-dlp puo' metterci parecchio */
        for (k = 0; k < 1500 && poll(&f, 1, 100) == 0; k++) { commands(0); if (quit) exit(0); } }
    while (n < (int)sizeof s - 1) {             /* intestazioni, un byte alla volta */
        if ((r = get(s + n, 1, 0))) return -1;
        s[++n] = 0;
        if (n >= 4 && !memcmp(s + n - 4, "\r\n\r\n", 4)) return strstr(s, " 200 ") ? 0 : -2;
    }
    return -2;
}
static int show(int len)
{
    struct jpeg_decompress_struct c; int w, h, x0, y0;
    c.err = jpeg_std_error(&er.m); er.m.error_exit = jerr; er.m.output_message = jmsg;
    if (setjmp(er.j)) { jpeg_destroy_decompress(&c); return -1; }
    jpeg_create_decompress(&c); jpeg_mem_src(&c, jb, len);
    jpeg_read_header(&c, TRUE);
    if (c.image_width > 1024 || c.image_height > 676) { jpeg_destroy_decompress(&c); return -1; }
    c.out_color_space = JCS_EXT_BGRX; c.dct_method = JDCT_IFAST; c.do_fancy_upsampling = FALSE;
    /* un file in orizzontale non esce dalla striscia del video (576 righe); "piccolo" = al massimo 640 */
    int maxw = locale == 1 && W > 640 ? 640 : W, maxh = !locale || W < H || H < 576 ? H : 576;
    for (c.scale_num = 8, c.scale_denom = 8; c.scale_num > 1 && ((int)c.image_width * c.scale_num > maxw * 8 || (int)c.image_height * c.scale_num > maxh * 8); c.scale_num--) ;     /* 1024 -> 768: 6/8 */
    if (locale == 2)                            /* i file sono piccoli: si ingrandiscono nella IDCT */
        while (c.scale_num < 16 && (int)c.image_width * (c.scale_num + 1) <= maxw * 8 && (int)c.image_height * (c.scale_num + 1) <= maxh * 8) c.scale_num++;
    jpeg_start_decompress(&c);
    w = c.output_width; h = c.output_height; x0 = (W - w) / 2; y0 = W < H ? 0 : (H - h) / 2;     /* in verticale il video sta in alto */
    while (c.output_scanline < c.output_height) {
        JSAMPROW r[8]; int i;
        for (i = 0; i < 8; i++) r[i] = (JSAMPROW)(px + (y0 + (c.output_scanline + i < c.output_height ? c.output_scanline + i : c.output_height - 1)) * W + x0);
        jpeg_read_scanlines(&c, r, 8);
    }
    jpeg_finish_decompress(&c); jpeg_destroy_decompress(&c);
    {   char s[64]; int n = snprintf(s, sizeof s, "D %d %d %d %d\n", x0, y0, w, h); if (write(3, s, n) < 0 && errno != EAGAIN) exit(0); }
    return 0;
}
/* ---- file .ipv: testata, fotogrammi JPEG, indice (fotogrammi+1 posizioni a 64 bit), audio IMA ADPCM stereo 48 kHz a blocchi ---- */
struct ipv { char magia[4]; uint16_t w, h; uint32_t fps, fotogrammi, blocchi, blocco; uint64_t indice, audio; };
static const int16_t passo[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499,
    2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
#define BLOCCO_MAX 4096
/* un blocco stereo -> campioni interlacciati; ritorna quanti per canale */
static int adpcm(const uint8_t *b, int n, int16_t *o)
{
    static const int8_t salto[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    int v[2], i[2], c, k, p, s;
    for (c = 0; c < 2; c++) { v[c] = (int16_t)(b[4*c] | b[4*c+1] << 8); i[c] = b[4*c+2] > 88 ? 88 : b[4*c+2]; o[c] = v[c]; }
    for (p = 8, s = 1; p + 8 <= n; p += 8, s += 8)
        for (c = 0; c < 2; c++) for (k = 0; k < 8; k++) {
            int x = b[p + 4*c + k/2] >> (k & 1 ? 4 : 0) & 15, d = (2 * (x & 7) + 1) * passo[i[c]] >> 3;
            v[c] += x & 8 ? -d : d; v[c] = v[c] > 32767 ? 32767 : v[c] < -32768 ? -32768 : v[c];
            i[c] += salto[x & 7]; i[c] = i[c] < 0 ? 0 : i[c] > 88 ? 88 : i[c];
            o[(s + k) * 2 + c] = v[c];
        }
    return s;
}
static int snd = -1; static uint32_t prossimo; static int16_t pcm[BLOCCO_MAX * 2 * 2]; static int pcm_n, pcm_da;
static void zitto(void) { if (snd >= 0) close(snd); snd = -1; pcm_n = pcm_da = 0; }
/* manda a /bin/suono i blocchi fino all'istante `fino` (ms): poco alla volta, cosi' pausa e salti sono subito */
static void suona(int fd, const struct ipv *t, long fino, long da)
{
    static uint8_t b[BLOCCO_MAX]; int per = t->blocco - 7;
    if (snd < 0) {
        struct sockaddr_un a = {.sun_family = AF_UNIX}; const char *p = getenv("SUONO_SOCK");
        strncpy(a.sun_path, p ? p : "/tmp/suono.sock", sizeof a.sun_path - 1);
        if ((snd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0)) < 0 || connect(snd, (void *)&a, sizeof a)) { zitto(); return; }
        fcntl(snd, F_SETFL, O_NONBLOCK); prossimo = (uint64_t)da * 48 / per;
    }
    for (;;) {
        if (pcm_da < pcm_n) {
            int r = write(snd, (char *)pcm + pcm_da, pcm_n - pcm_da);
            if (r < 0 && errno != EAGAIN) { zitto(); return; }
            if (r <= 0) return;
            pcm_da += r; continue;
        }
        if (prossimo >= t->blocchi || (uint64_t)prossimo * per >= (uint64_t)fino * 48) return;
        if (pread(fd, b, t->blocco, t->audio + (uint64_t)prossimo * t->blocco) != (ssize_t)t->blocco) return;
        pcm_n = adpcm(b, t->blocco, pcm) * 4; pcm_da = 0; prossimo++;
    }
}
static int fotogramma(int fd, const uint64_t *ind, uint32_t n)
{
    uint64_t da = ind[n], len = ind[n+1] - da;
    if (ind[n+1] < da || len > MAXJ || pread(fd, jb, len, da) != (ssize_t)len) return -1;
    last_len = len; shown = 0;
    if (show(len)) return -1;
    for (long t = ms(); !shown && !quit && ms() - t < 1000; ) commands(50);  /* uno alla volta */
    return 0;
}
static int da_file(const char *nome, int audio, int largo)
{
    struct ipv t; int fd; uint64_t *ind; long pos = 0, t0, dur, ultimo = -10000; uint32_t visto = ~0u; int att = 1, andava = 0;   /* att: 1 carico, -1 in pausa */
    int nf = 0, persi = 0; long inizio = ms();     /* per il log: quanti fotogrammi si vedono e quanti si saltano */
    int salto = 0;                                  /* dopo un salto l'interfaccia mostra l'attesa: va detto quando finisce */
    if ((fd = open(nome, O_RDONLY | O_CLOEXEC)) < 0 || read(fd, &t, sizeof t) != sizeof t || memcmp(t.magia, "IPV1", 4) || !t.fps || t.fps > 60 ||
        !t.fotogrammi || t.fotogrammi > 2000000 || (t.blocchi && (t.blocco < 16 || t.blocco > BLOCCO_MAX || (t.blocco & 7))) ||
        !(ind = malloc((t.fotogrammi + 1) * 8ul)) || pread(fd, ind, (t.fotogrammi + 1) * 8ul, t.indice) != (ssize_t)((t.fotogrammi + 1) * 8ul)) {
        ev("E Questo video non si può aprire\n", 0, 0); ev("F\n", 0, 0); return 1;
    }
    dur = (long)((uint64_t)t.fotogrammi * 1000 / t.fps); locale = largo == 640 ? 1 : 2;
    ev("L 1\n", 0, 0); t0 = ms();
    for (;;) {
        commands(paused && att < 0 ? 1000 : 0);     /* si aspetta solo a pausa gia' presa: senno' quel tempo conterebbe */
        if (quit) { fprintf(stderr, "chiuso: %d fotogrammi mostrati, %d saltati, in %ld ms\n", nf, persi, ms() - inizio); return 0; }
        if (want_a >= 0) { audio = want_a; want_a = -1; zitto(); }
        if (want_w) { locale = want_w == 640 ? 1 : 2; want_w = 0; last_len = 0; visto = ~0u; memset(px, 0, AREA * 4); ev("D 0 0 %d %d\n", W, H); }
        if (andava) pos += ms() - t0;           /* solo il tempo in cui il video andava */
        t0 = ms(); andava = !paused;
        if (jump) { pos += jump * 1000L; jump = 0; pos = pos < 0 ? 0 : pos > dur - 2000 ? (dur > 2000 ? dur - 2000 : 0) : pos; zitto(); visto = ~0u; ultimo = -10000; salto = 1; }
        if (paused != (att < 0)) {              /* entra o esce dalla pausa */
            zitto(); if (att == 1) ev("L 0\n", 0, 0); att = paused ? -1 : 0; ev("S %d\n", paused, 0); ultimo = -10000;
        }
        if (pos >= dur) { ev("P %d %d\n", dur, dur); ev("F\n", 0, 0); return 0; }
        uint32_t n = (uint64_t)pos * t.fps / 1000;
        if (n != visto && n < t.fotogrammi) {
            if (visto != ~0u && n > visto + 1) persi += n - visto - 1;
            if (fotogramma(fd, ind, n)) { ev("E Il file è rovinato\n", 0, 0); ev("F\n", 0, 0); return 1; }
            if (++nf % 100 == 0) fprintf(stderr, "%d fotogrammi mostrati, %d saltati, in %ld ms\n", nf, persi, ms() - inizio);
            visto = n;
            if (att == 1 || salto) { ev("L 0\n", 0, 0); salto = 0; if (att == 1) att = 0; }    /* anche in pausa */
        }
        if (ms() - ultimo >= 500) { ultimo = ms(); ev("P %d %d\n", pos, dur); }
        if (andava && !paused) {
            long ora = pos + (ms() - t0);
            if (audio && t.blocchi) suona(fd, &t, ora + 200, ora);
            long fra = (long)((uint64_t)(n + 1) * 1000 / t.fps) - ora;
            if (fra > 0) commands(fra > 20 ? 20 : fra);
        }
    }
}
int main(int argc, char **argv)
{
    unsigned hd[3]; int fd, audio, wid, pos = 0, dur = 0, r, bad = 0, nf = 0, att, asked = 0; long last = 0, t0 = ms(); const char *shm = getenv("NSIPAD_SHM");
    int anteprima = 0;                          /* salto o misura cambiata in pausa: un fotogramma nuovo, poi di nuovo pausa */
    if (argc < 5 || !shm) return 2;
    signal(SIGPIPE, SIG_IGN);
    fcntl(3, F_SETFL, fcntl(3, F_GETFL) | O_NONBLOCK);
    if ((fd = open(shm, O_RDWR | O_CREAT, 0600)) < 0 || ftruncate(fd, AREA * 4)) return 1;
    px = mmap(0, AREA * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); jb = malloc(MAXJ);
    if (px == MAP_FAILED || !jb) return 1;
    if (argc > 7) page(atoi(argv[6]), atoi(argv[7]));
    ev("D 0 0 %d %d\n", W, H);
    audio = atoi(argv[4]); wid = argc > 5 ? atoi(argv[5]) : 1024;
    if (argv[3][0] == '/') return da_file(argv[3], audio, wid);
restart:
    ev("L 1\n", 0, 0); att = 1; asked = 0;
    r = open_stream(argv[1], atoi(argv[2]), argv[3], pos / 1000, audio && !anteprima, wid);
    if (r) { ev(r == -1 ? "E Il PC non risponde: serve collegato, con YouTube acceso\n" : "E Questo video non si può aprire\n", 0, 0); ev("F\n", 0, 0); return 1; }
    for (;;) {
        if (paused && !anteprima) {             /* il PC tiene tutto pronto: si riprende dallo stesso punto */
            int redo = write(sk, "p", 1) != 1;
            ev("S 1\n", 0, 0); if (att) ev("L 0\n", 0, 0);
            while (paused && !quit && !anteprima) {
                if (want_a >= 0) { audio = want_a; want_a = -1; if (write(sk, audio ? "a" : "m", 1) != 1) redo = 1; }
                if (want_w) { wid = want_w; want_w = 0; anteprima = 1; last_len = 0; memset(px, 0, AREA * 4); ev("D 0 0 %d %d\n", W, H); }
                if (jump) { anteprima = 1; pos += jump * 1000; if (pos < 0) pos = 0; if (dur && pos > dur - 2000) pos = dur > 2000 ? dur - 2000 : 0; jump = 0; ev("P %d %d\n", pos, dur); }
                if (!anteprima) commands(1000);
            }
            if (quit) return 0;
            if (paused) goto restart;
            redo |= anteprima; anteprima = 0; ev("S 0\n", 0, 0); if (redo || write(sk, "r", 1) != 1) goto restart;
            if (att) ev("L 1\n", 0, 0);
        }
        if (want_a >= 0) { audio = want_a; want_a = -1; if (write(sk, audio ? "a" : "m", 1) != 1) goto restart; }
        if (quit) return 0;
        if (jump || want_w) {
            if (want_w) { wid = want_w; want_w = 0; last_len = 0; memset(px, 0, AREA * 4); ev("D 0 0 %d %d\n", W, H); }
            pos += jump * 1000; if (pos < 0) pos = 0;
            if (dur && pos > dur - 2000) pos = dur > 2000 ? dur - 2000 : 0;
            jump = 0; ev("P %d %d\n", pos, dur); goto restart;
        }
        if (!asked && write(sk, "n", 1) != 1) r = -1; else r = get(hd, 12, 1);
        asked = r == 1; if (asked) continue;    /* un comando ha interrotto l'attesa: la risposta deve ancora arrivare */
        if (r < 0 || hd[0] > MAXJ) { if (bad++ < 2) { nap300(); goto restart; } ev("E Collegamento interrotto\n", 0, 0); ev("F\n", 0, 0); return 1; }
        if (!hd[0]) { ev("F\n", 0, 0); return 0; }
        last_len = 0;
        if (get(jb, hd[0], 0)) { if (bad++ < 2) goto restart; ev("F\n", 0, 0); return 1; }
        last_len = hd[0]; pos = hd[1]; dur = hd[2]; shown = 0;
        if (!show(hd[0])) { long t = ms(); while (!shown && ms() - t < 1000 && !commands(50)) ; }      /* uno alla volta */
        nf++;
        if (att) { att = 0; ev("L 0\n", 0, 0); }
        if (anteprima) { anteprima = 0; if (paused) write(sk, "p", 1); if (audio) write(sk, "a", 1); }      /* prima la pausa: niente suono */
        if (ms() - last >= 500) { last = ms(); ev("P %d %d\n", pos, dur); bad = 0; }
        if (nf % 100 == 0) { fprintf(stderr, "%d fotogrammi in %ld ms\n", nf, ms() - t0); }
    }
}
