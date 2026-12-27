/* musica.c - lettore di musica per ipadui (app Musica): MP3 (minimp3, CC0) e WAV a 16 bit verso /bin/suono, 48000 Hz
 * stereo. E' un processo a parte: continua fuori dall'app e a schermo spento. Le voci "http://..." sono web radio: le
 * scarica "$RADIOBIN --app musica PROXY radio indirizzo" (../app/musica/motore.c), che scrive l'MP3 su una pipe. Le voci "=SECONDI http://..."
 * sono puntate di podcast (durata dichiarata, 0 = non si sa): stesso programma, ma con posizione, salti e fine.
 * Comandi su stdin, una riga: L (svuota la lista) | A percorso | G n | P 0|1 (riprendi/pausa) | N | B | S ms | C 0|1
 * (casuale) | X proxy (per le radio, "-" = diretti) | Q. Eventi sul descrittore 3: P n posizione durata pausa (ms; ogni
 * mezzo secondo e a ogni cambio) | E testo | F (lista finita) | B 0|1 (radio: in attesa di dati) | R titolo (lo scrive
 * il programma della radio). SUONO_SOCK cambia il socket di suono (prove sul PC). */
#define _GNU_SOURCE
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include "minimp3/minimp3.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAXT 1000
#define RATE 48000
#define LEAD (RATE / 5)                 /* 200 ms d'anticipo: pausa e salti restano pronti */
#define PREBUF (24 << 10)               /* radio: quanto si accumula prima di (ri)cominciare */

static char *list[MAXT]; static int order[MAXT], n, at = -1, paused, done, shuffle, quit, changed;
static struct { const uint8_t *m; size_t len, first, end, pos; int hz, ch, wav, toc_ok, live, known; unsigned char toc[100]; long dur, base, want; mp3dec_t dec; } t;   /* live: 1 radio, 2 podcast (pos, first, end: byte del file) */
static int snd = -1; static long seg_t0, sent, mark;      /* fotogrammi a 48 kHz mandati, e quelli mandati prima del punto `base` */
static int16_t in[(MINIMP3_MAX_SAMPLES_PER_FRAME + 16) * 2]; static int in_n; static unsigned long long phase;
static int16_t out[4096 * 2]; static int out_len, out_off;      /* in byte */

static int st_fd = -1, st_eof, buffering, st_tries, st_head; static pid_t st_pid; static long st_at;
#define PD_HEAD 16                      /* podcast: la riga con la lunghezza prima dell'MP3 */
static uint8_t sb[1 << 18]; static int sb_n, sb_off; static char proxy[96] = "-";

static long ms(void) { struct timespec s; clock_gettime(CLOCK_MONOTONIC, &s); return s.tv_sec * 1000 + s.tv_nsec / 1000000; }
static void ev(const char *s) { if (write(3, s, strlen(s)) < 0 && errno != EAGAIN) exit(0); }
static long pos_now(void)
{
    long p = t.base;
    if (t.live == 2 && !t.known && t.want > 0) return t.want;          /* ci si sta ancora andando */
    if (snd >= 0) { long e = (ms() - seg_t0) * (RATE / 1000), h = e < sent ? e : sent; if (h > mark) p += (h - mark) / (RATE / 1000); }
    return t.dur && p > t.dur ? t.dur : p;
}
static void status(void) { char s[96]; if (at < 0) return; snprintf(s, sizeof s, "P %d %ld %ld %d\n", at, pos_now(), t.dur, paused || done); ev(s); }
static void hush(void)                  /* chiude il collegamento: quel che e' gia' partito (200 ms) si sente lo stesso */
{
    if (snd < 0) return;
    if (sent > mark) t.base += (sent - mark) / (RATE / 1000);
    close(snd); snd = -1; sent = mark = 0;
}
static void flush_decoder(void) { out_len = out_off = 0; in_n = 1; in[0] = in[1] = 0; phase = 0; mp3dec_init(&t.dec); mark = sent; }
static void st_close(void)             /* radio: si chiude il collegamento */
{
    if (st_fd >= 0) close(st_fd);
    st_fd = -1;
    if (st_pid) { kill(st_pid, SIGKILL); waitpid(st_pid, 0, 0); st_pid = 0; }
    sb_n = sb_off = 0;
}
static int st_open(const char *url)
{
    int p[2]; const char *h = getenv("RADIOBIN"); static char from[24];
    st_close(); st_eof = st_head = 0; buffering = 1; st_at = ms();
    if (t.live == 2) { snprintf(from, sizeof from, "%lu", (unsigned long)t.pos); if ((url = strchr(url, ' '))) url++; else return -1; }   /* si continua dal byte giusto */
    else flush_decoder();
    if (!h) h = "/browser/nsfb";
    if (pipe(p)) return -1;
    fcntl(p[0], F_SETFD, FD_CLOEXEC);
    if (!(st_pid = fork())) {           /* eredita il descrittore 3: i titoli arrivano dritti all'interfaccia */
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        dup2(p[1], 1); if (p[1] != 1) close(p[1]);
        execl(h, h, "--app", "musica", proxy, "radio", url, t.live == 2 ? from : (char *)0, (char *)0);
        _exit(127);
    }
    close(p[1]);
    if (st_pid < 0) { close(p[0]); st_pid = 0; return -1; }
    fcntl(p[0], F_SETFL, O_NONBLOCK); st_fd = p[0];
    return 0;
}
static void st_read(void)
{
    if (st_fd < 0) return;
    if (sb_off > (int)sizeof sb / 2) { memmove(sb, sb + sb_off, sb_n - sb_off); sb_n -= sb_off; sb_off = 0; }
    while (sb_n < (int)sizeof sb) {
        int r = read(st_fd, sb + sb_n, sizeof sb - sb_n);
        if (r > 0) { sb_n += r; continue; }
        if (!r || errno != EAGAIN) { st_eof = 1; close(st_fd); st_fd = -1; }   /* il collegamento e' caduto */
        break;
    }
}
static void unload(void) { if (t.live) st_close(); if (t.m) munmap((void *)t.m, t.len); t.m = 0; t.live = 0; }
static unsigned be32(const uint8_t *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static unsigned le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static int open_wav(void)
{
    size_t o = 12; int fmt = 0;
    while (o + 8 <= t.len) {
        unsigned sz = le32(t.m + o + 4); const uint8_t *d = t.m + o + 8;
        if (!memcmp(t.m + o, "fmt ", 4) && sz >= 16 && o + 24 <= t.len) {
            if ((d[0] != 1 && d[0] != 0xfe) || d[14] != 16) return -1;
            t.ch = d[2]; t.hz = le32(d + 4); fmt = 1;
        }
        if (!memcmp(t.m + o, "data", 4) && fmt) {
            if (t.ch < 1 || t.ch > 2 || t.hz < 8000 || t.hz > 96000) return -1;
            t.first = o + 8; t.end = t.first + (sz > t.len - t.first ? t.len - t.first : sz);
            t.dur = (long long)(t.end - t.first) * 1000 / (t.hz * t.ch * 2); t.wav = 1; t.pos = t.first; return 0;
        }
        o += 8 + (size_t)sz + (sz & 1);
    }
    return -1;
}
static size_t id3(const uint8_t *p) { return memcmp(p, "ID3", 3) ? 0 : 10 + ((p[6] & 127) << 21 | (p[7] & 127) << 14 | (p[8] & 127) << 7 | (p[9] & 127)) + (p[5] & 16 ? 10 : 0); }  /* l'etichetta in testa, con le copertine */
static int length(const uint8_t *fr, size_t have, const mp3dec_frame_info_t *f)        /* t.dur dal primo fotogramma in fr; 1 = dichiarata dal file, coi punti per saltare */
{
    size_t side = f->hz >= 32000 ? (f->channels == 1 ? 17 : 32) : (f->channels == 1 ? 9 : 17), x = 4 + side + (fr[1] & 1 ? 0 : 2);
    if (t.end > t.first) t.dur = (long long)(t.end - t.first) * 8 / (f->bitrate_kbps ? f->bitrate_kbps : 128);
    if (x + 120 < have && (!memcmp(fr + x, "Xing", 4) || !memcmp(fr + x, "Info", 4))) {
        unsigned flags = be32(fr + x + 4); size_t q = x + 8;
        if (flags & 1) { t.dur = (long long)be32(fr + q) * (f->hz >= 32000 ? 1152 : 576) * 1000 / f->hz; q += 4; }
        if (flags & 2) q += 4;
        if (flags & 4 && (flags & 1)) { memcpy(t.toc, fr + q, 100); t.toc_ok = 1; }
        return flags & 1;
    }
    return 0;
}
static int open_mp3(void)
{
    size_t o = 0; mp3dec_frame_info_t f; int r = 0, k = 0;
    if (t.len > 10) o = id3(t.m);
    t.end = t.len >= 128 && !memcmp(t.m + t.len - 128, "TAG", 3) ? t.len - 128 : t.len;
    mp3dec_init(&t.dec);
    while (o + 4 < t.end && k++ < 4000) {
        size_t left = t.end - o;
        r = mp3dec_decode_frame(&t.dec, t.m + o, left > 16384 ? 16384 : left, 0, &f);
        if (!f.frame_bytes) return -1;
        if (r > 0) break;
        o += f.frame_bytes;
    }
    if (r <= 0 || f.layer != 3 || !f.hz) return -1;
    t.first = t.pos = o + f.frame_offset; t.hz = f.hz; t.ch = f.channels; t.wav = 0;
    length(t.m + t.first, t.end - t.first, &f);
    return 0;
}
static int load(int i)
{
    int fd; struct stat s; void *m;
    unload(); memset(&t, 0, sizeof t);
    if (i >= 0 && i < n && (!strncmp(list[i], "http://", 7) || !strncmp(list[i], "https://", 8))) {
        t.live = 1; t.hz = 44100; st_tries = 0; return st_open(list[i]);
    }
    if (i >= 0 && i < n && list[i][0] == '=') { t.live = 2; t.hz = 44100; t.dur = atol(list[i] + 1) * 1000; st_tries = 0; flush_decoder(); return st_open(list[i]); }
    if (i < 0 || i >= n || (fd = open(list[i], O_RDONLY | O_CLOEXEC)) < 0) return -1;
    if (fstat(fd, &s) || s.st_size < 64 || (m = mmap(0, s.st_size, PROT_READ, MAP_PRIVATE, fd, 0)) == MAP_FAILED) { close(fd); return -1; }
    close(fd); t.m = m; t.len = s.st_size;
    madvise(m, t.len, MADV_SEQUENTIAL);
    if (!memcmp(t.m, "RIFF", 4) && !memcmp(t.m + 8, "WAVE", 4)) return open_wav();
    return open_mp3();
}
static void seek_to(long p)
{
    if (t.live == 2 && !t.known) { t.want = p; changed = 1; return; }      /* podcast appena aperto: si salta quando si sa quant'e' lungo */
    if ((!t.m && t.live != 2) || t.live == 1 || (t.live && (!t.dur || t.end <= t.first))) return;
    p = p < 0 ? 0 : t.dur && p > t.dur - 1000 ? (t.dur > 1000 ? t.dur - 1000 : 0) : p;
    flush_decoder();
    if (t.wav) t.pos = t.first + (size_t)((long long)p * t.hz / 1000) * t.ch * 2;
    else {
        double r = t.dur ? (double)p / t.dur : 0;
        if (t.toc_ok) { double pc = r * 99.999; int a = pc; double fa = t.toc[a], fb = a < 99 ? t.toc[a + 1] : 256; r = (fa + (fb - fa) * (pc - a)) / 256; }
        t.pos = t.first + (size_t)(r * (t.end - t.first));
    }
    t.base = p; changed = 1;
    if (t.live == 2 && !paused && !done) { st_tries = 0; st_open(list[at]); }
}
static int pd_begin(void)              /* podcast: la lunghezza del file e l'etichetta in testa; 0 = non e' ancora ora di decodificare */
{
    size_t k;
    if (!st_head) {
        if (sb_n - sb_off < PD_HEAD + 10) return 0;
        t.end = strtoull((char *)sb + sb_off, 0, 10); sb_off += PD_HEAD; st_head = 1;
        if (!t.pos) t.first = id3(sb + sb_off);
    }
    if (t.pos < t.first) { k = t.first - t.pos; if (k > (size_t)(sb_n - sb_off)) k = sb_n - sb_off; sb_off += k; t.pos += k; }
    return t.pos >= t.first;
}
static int pd_end(void) { return st_eof && (t.end ? t.pos + 4096 >= t.end : t.pos > 0); }      /* arrivata tutta (senza lunghezza ci si fida) */
static int decode(void)                 /* accoda campioni in `in`; 0 = fine del brano (radio: niente dati per ora) */
{
    static mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME]; int r, i;
    if (t.live) for (;;) {
        mp3dec_frame_info_t f; int have;
        if (t.live == 2 && !pd_begin()) return 0;
        have = sb_n - sb_off;
        if (have < (st_eof ? 4 : buffering ? PREBUF : 4096)) {
            if (!st_eof && !buffering) { buffering = 1; ev("B 1\n"); }
            return 0;
        }
        r = mp3dec_decode_frame(&t.dec, sb + sb_off, have > 16384 ? 16384 : have, pcm, &f);
        if (!f.frame_bytes) return 0;
        if (t.live == 2 && r > 0 && !t.known) {         /* il primo fotogramma dice quanto dura */
            long said = t.dur, w = t.want;
            t.known = 1; t.first = t.pos + f.frame_offset;
            if (!length(sb + sb_off + f.frame_offset, have - f.frame_offset, &f) && said && (t.dur > said * 2 || t.dur < said / 2)) t.dur = said;
            changed = 1;
            if (w > 0) { seek_to(w); return 0; }
        }
        sb_off += f.frame_bytes; t.pos += f.frame_bytes;
        if (r > 0) {
            if (buffering) { buffering = 0; ev("B 0\n"); }
            if (f.hz) t.hz = f.hz;
            for (i = 0; i < r; i++, in_n++) { in[in_n * 2] = pcm[i * f.channels]; in[in_n * 2 + 1] = pcm[i * f.channels + f.channels - 1]; }
            return 1;
        }
    }
    if (t.wav) {
        size_t left = (t.end - t.pos) / (2 * t.ch); int k = left > 1024 ? 1024 : left;
        if (!k) return 0;
        for (i = 0; i < k; i++, in_n++) { const uint8_t *p = t.m + t.pos + (size_t)i * 2 * t.ch; in[in_n * 2] = p[0] | p[1] << 8; in[in_n * 2 + 1] = t.ch > 1 ? p[2] | p[3] << 8 : in[in_n * 2]; }
        t.pos += (size_t)k * 2 * t.ch; return 1;
    }
    for (;;) {
        mp3dec_frame_info_t f; size_t left = t.pos < t.end ? t.end - t.pos : 0;
        if (left < 4) return 0;
        r = mp3dec_decode_frame(&t.dec, t.m + t.pos, left > 16384 ? 16384 : left, pcm, &f);
        if (!f.frame_bytes) return 0;
        t.pos += f.frame_bytes;
        if (r > 0) {
            if (f.hz) t.hz = f.hz;
            for (i = 0; i < r; i++, in_n++) { in[in_n * 2] = pcm[i * f.channels]; in[in_n * 2 + 1] = pcm[i * f.channels + f.channels - 1]; }
            return 1;
        }
    }
}
static int cubic(int p0, int p1, int p2, int p3, int f)     /* Catmull-Rom fra p1 e p2, f in Q15 */
{
    long long v = 3 * (p1 - p2) + p3 - p0;
    v = (v * f >> 15) + 2 * p0 - 5 * p1 + 4 * p2 - p3; v = (v * f >> 15) + p2 - p0; v = (v * f >> 16) + p1;
    return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
}
static int produce(void)                /* fino a 4096 fotogrammi a 48 kHz in `out`; 0 = fine */
{
    unsigned long long step = ((unsigned long long)t.hz << 32) / RATE; int m = 0;
    while (m < 4096) {
        int ip = phase >> 32, c;
        if (ip + 3 >= in_n) {
            int k = ip < in_n ? ip : in_n;
            memmove(in, in + k * 2, (in_n - k) * 4); in_n -= k; phase -= (unsigned long long)k << 32;
            if (!decode()) break;
            step = ((unsigned long long)t.hz << 32) / RATE;
            continue;
        }
        if (step == 1ULL << 32) { out[m * 2] = in[(ip + 1) * 2]; out[m * 2 + 1] = in[(ip + 1) * 2 + 1]; }
        else for (c = 0; c < 2; c++) out[m * 2 + c] = cubic(in[ip * 2 + c], in[(ip + 1) * 2 + c], in[(ip + 2) * 2 + c], in[(ip + 3) * 2 + c], (phase & 0xffffffffu) >> 17);
        m++; phase += step;
    }
    return m;
}
static int where(int i) { int k; for (k = 0; k < n; k++) if (order[k] == i) return k; return 0; }
static void mixup(void)                 /* ordine di ascolto; quello che suona resta il primo */
{
    int i, k, x;
    for (i = 0; i < n; i++) order[i] = i;
    if (!shuffle) return;
    for (i = n - 1; i > 0; i--) { k = rand() % (i + 1); x = order[i]; order[i] = order[k]; order[k] = x; }
    if (at >= 0) { k = where(at); order[k] = order[0]; order[0] = at; }
}
static void play(int i, int d)          /* dal brano i; se non si apre si prova il successivo (o precedente) */
{
    int k, tries; char s[300];
    if (!n) return;
    for (tries = 0, k = where(i < 0 || i >= n ? 0 : i); tries < n; tries++, k = (k + d + n) % n) {
        at = order[k];
        if (!load(at)) { flush_decoder(); paused = done = 0; changed = 1; return; }
        snprintf(s, sizeof s, "E Non si può riprodurre %.200s\n", strrchr(list[at], '/') ? strrchr(list[at], '/') + 1 : list[at]); ev(s);
    }
    unload(); hush(); at = -1; done = 1; ev("F\n");
}
static void next(int d)
{
    int k;
    if (at < 0) return;
    k = where(at) + d;
    if (t.live) k = (k + n) % n;                /* le radio girano in tondo */
    if (k >= n) { hush(); done = 1; t.base = 0; t.pos = t.first; flush_decoder(); ev("F\n"); changed = 1; return; }
    play(order[k < 0 ? 0 : k], d < 0 ? -1 : 1);
}
static void feed(void)
{
    if (t.live == 2 && buffering && !st_eof && sb_n - sb_off < PREBUF) return;
    if (snd < 0) {
        struct sockaddr_un a = {.sun_family = AF_UNIX}; const char *p = getenv("SUONO_SOCK");
        strncpy(a.sun_path, p ? p : "/tmp/suono.sock", sizeof a.sun_path - 1);
        if ((snd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0)) < 0 || connect(snd, (void *)&a, sizeof a)) { if (snd >= 0) close(snd); snd = -1; return; }
        fcntl(snd, F_SETFL, O_NONBLOCK); seg_t0 = ms(); sent = mark = 0;
    }
    for (;;) {
        long ahead = sent - (ms() - seg_t0) * (RATE / 1000); int r;
        if (ahead < 0) seg_t0 = ms() - sent / (RATE / 1000);      /* a secco (NAND lenta): l'orologio aspetta */
        if (ahead >= LEAD) return;
        if (out_off == out_len) {
            int f = produce();
            if (!f && t.live == 2 && pd_end()) { hush(); st_close(); done = 1; t.base = 0; t.pos = 0; t.want = 0; flush_decoder(); ev("F\n"); changed = 1; return; }
            if (!f) { if (t.live) return; next(1); if (done || at < 0 || !(f = produce())) return; }
            out_len = f * 4; out_off = 0;
        }
        r = write(snd, (char *)out + out_off, out_len - out_off);
        if (r <= 0) { if (r < 0 && errno != EAGAIN) { close(snd); snd = -1; } return; }
        sent += (out_off + r) / 4 - out_off / 4; out_off += r;
    }
}
static void command(char *c)
{
    int v = c[0] && c[1] ? atoi(c + 2) : 0;
    switch (c[0]) {
    case 'L': hush(); unload(); while (n) free(list[--n]); at = -1; done = 1; break;
    case 'A': if (n < MAXT && c[1] && (list[n] = strdup(c + 2))) { order[n] = n; n++; } break;
    case 'G': mixup(); play(v, 1); if (shuffle) mixup(); break;
    case 'P':
        if (v) { if (!paused) { hush(); paused = 1; if (t.live) st_close(); } }
        else if (done || at < 0) play(at < 0 ? order[0] : at, 1);
        else { if (paused && t.live) { st_tries = 0; st_open(list[at]); } paused = 0; }
        changed = 1; break;
    case 'N': next(1); if (!done) paused = 0; break;
    case 'B': if (!t.live && (pos_now() > 3000 || (at >= 0 && !where(at)))) seek_to(0); else next(-1); paused = done = 0; changed = 1; break;
    case 'S': seek_to(v); break;
    case 'C': shuffle = v; mixup(); break;
    case 'X': if (c[1] && c[2]) snprintf(proxy, sizeof proxy, "%s", c + 2); break;
    case 'Q': quit = 1; break;
    }
}
int main(void)
{
    static char b[8192]; int have = 0; long last = 0;
    signal(SIGPIPE, SIG_IGN);
    fcntl(3, F_SETFL, fcntl(3, F_GETFL) | O_NONBLOCK);
    srand(time(0) ^ getpid()); done = 1;
    while (!quit) {
        struct pollfd p = {0, POLLIN, 0}; int playing = at >= 0 && !paused && !done;
        if (poll(&p, 1, playing ? 20 : 1000) > 0) {
            int r = read(0, b + have, sizeof b - 1 - have); char *s, *e;
            if (r <= 0) break;
            have += r; b[have] = 0;
            for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; command(s); }
            have -= s - b; memmove(b, s, have); if (have == (int)sizeof b - 1) have = 0;
        }
        playing = at >= 0 && !paused && !done;
        if (playing && t.live) {
            st_read();
            if (!buffering && ms() - st_at > 15000) st_tries = 0;
            if (st_eof && sb_n - sb_off < 4096 && !(t.live == 2 && pd_end())) {      /* caduta: si riprova qualche volta */
                if (st_tries >= 3) { ev(t.live == 2 ? "E La puntata non si riesce a scaricare\n" : "E Questa radio non risponde\n"); hush(); st_close(); paused = 1; changed = 1; playing = 0; }
                else if (ms() - st_at > 2000) { st_tries++; st_open(list[at]); }
            }
        }
        if (playing) feed();
        if (changed || (playing && ms() - last >= 500)) { status(); last = ms(); changed = 0; }
    }
    return 0;
}
