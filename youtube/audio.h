/* audio.h - i campioni del filmato fino a /bin/suono, che li vuole a 16 bit, stereo, 48000 Hz (sorgenti/audio nel sistema).
 * Il cambio di frequenza (quasi sempre da 44100) e' un filtro a 160 fasi di 16 coefficienti. */
#include <math.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/un.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#define AU_HZ 48000
#define AU_N 16                                 /* coefficienti */
#define AU_FIFO (AU_HZ * 2)                     /* due secondi, per canale */
struct audio {
    int sk, hz, su, giu, fase; int16_t *coef;   /* hz: di chi manda; su/giu: il rapporto, ridotto */
    int16_t in[2][8192 + AU_N]; int in_n;       /* campioni non ancora usati */
    int16_t *fifo; int da, n;                   /* pronti da scrivere: coppie */
    long long pts;                              /* istante (us) del primo campione in fifo */
    int resto;                                  /* byte di una coppia scritta a meta' */
    int prima;                                  /* coppie gia' mandate che nell'anello ci sono ancora: per tornare un po' indietro */
};

static int au_mcd(int a, int b) { while (b) { int t = a % b; a = b; b = t; } return a; }
static int au_prepara(struct audio *a, int hz)
{
    int g, f, k;
    if (a->hz == hz) return 0;
    if (hz < 8000 || hz > 96000) return -1;
    g = au_mcd(AU_HZ, hz); a->su = AU_HZ / g; a->giu = hz / g; a->hz = hz; a->fase = 0; a->in_n = 0;
    if (a->su > 1000) return -1;
    free(a->coef); if (!(a->coef = malloc(a->su * AU_N * 2))) return -1;
    double taglio = hz > AU_HZ ? .92 * AU_HZ / hz : .92;
    for (f = 0; f < a->su; f++) {
        double c[AU_N], s = 0; int resto = 16384;
        for (k = 0; k < AU_N; k++) {
            double x = k - (AU_N / 2 - 1) - (double)f / a->su, w = (x + AU_N / 2) / AU_N; double y = x * taglio * M_PI;
            c[k] = (fabs(y) < 1e-9 ? 1 : sin(y) / y) * (.42 - .5 * cos(2 * M_PI * w) + .08 * cos(4 * M_PI * w)); s += c[k];
        }
        for (k = 0; k < AU_N; k++) { a->coef[f * AU_N + k] = (int16_t)lrint(c[k] / s * 16384); resto -= a->coef[f * AU_N + k]; }
        a->coef[f * AU_N + AU_N / 2 - 1] += resto;              /* la somma e' sempre 1: un suono costante resta uguale */
    }
    return 0;
}
static inline int16_t au_filtro(const int16_t *x, const int16_t *c)
{
#ifdef __ARM_NEON
    int32x4_t s = vmull_s16(vld1_s16(x), vld1_s16(c)); int32x2_t d;
    s = vmlal_s16(s, vld1_s16(x + 4), vld1_s16(c + 4)); s = vmlal_s16(s, vld1_s16(x + 8), vld1_s16(c + 8)); s = vmlal_s16(s, vld1_s16(x + 12), vld1_s16(c + 12));
    d = vadd_s32(vget_low_s32(s), vget_high_s32(s)); d = vpadd_s32(d, d); d = vrshr_n_s32(d, 14);
    return vget_lane_s16(vqmovn_s32(vcombine_s32(d, d)), 0);
#else
    int s = 1 << 13, k; for (k = 0; k < AU_N; k++) s += x[k] * c[k];
    s >>= 14; return s > 32767 ? 32767 : s < -32768 ? -32768 : s;
#endif
}
static int16_t au_16(float v) { v *= 32767; return v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)lrintf(v); }
/* n campioni per canale, in virgola mobile e separati (d0 per un canale solo), che cominciano all'istante pts (us). Ritorna quanti ne ha presi */
static int au_metti(struct audio *a, const float *s, const float *d, int n, long long pts)
{
    int i, k = 0, libero = 8192 - a->in_n;
    if (n > libero) n = libero;
    if (!a->n) a->pts = pts - (long long)(a->in_n) * 1000000 / a->hz;
    for (i = 0; i < n; i++) { a->in[0][a->in_n + i] = au_16(s[i]); a->in[1][a->in_n + i] = d ? au_16(d[i]) : a->in[0][a->in_n + i]; }
    a->in_n += n;
    while (k + AU_N <= a->in_n && a->n < AU_FIFO) {
        int p = (a->da + a->n) % AU_FIFO; const int16_t *c = a->coef + a->fase * AU_N;
        if (a->su == 1 && a->giu == 1) { a->fifo[p * 2] = a->in[0][k + AU_N / 2 - 1]; a->fifo[p * 2 + 1] = a->in[1][k + AU_N / 2 - 1]; }
        else { a->fifo[p * 2] = au_filtro(a->in[0] + k, c); a->fifo[p * 2 + 1] = au_filtro(a->in[1] + k, c); }
        a->n++; a->fase += a->giu; while (a->fase >= a->su) { a->fase -= a->su; k++; }
    }
    a->in_n -= k; if (a->in_n < 0) a->in_n = 0;
    for (i = 0; i < 2; i++) memmove(a->in[i], a->in[i] + k, a->in_n * 2);
    return n;
}
static void au_butta(struct audio *a, int n) { if (n > a->n) n = a->n; a->da = (a->da + n) % AU_FIFO; a->n -= n; a->prima += n; a->pts += (long long)n * 1000000 / AU_HZ; }
static void au_vuota(struct audio *a) { a->da = a->n = a->in_n = a->fase = a->resto = a->prima = 0; }
/* fa cominciare quello che c'e' da mandare esattamente a pts: quello prima si butta; se comincia dopo si riprende il gia' mandato, o si mette silenzio */
static void au_allinea(struct audio *a, long long pts)
{
    int d = (int)((a->pts - pts) * (AU_HZ / 1000) / 1000), k, i;
    a->resto = 0;
    if (!a->n || !d) return;
    if (d < 0) { au_butta(a, -d); return; }
    if (d > AU_FIFO - a->n) return;
    if (a->prima > AU_FIFO - a->n) a->prima = AU_FIFO - a->n;
    k = d < a->prima ? d : a->prima; a->da = (a->da + AU_FIFO - k) % AU_FIFO; a->prima -= k; a->n += k;
    for (i = k; i < d; i++) { a->da = (a->da + AU_FIFO - 1) % AU_FIFO; a->fifo[a->da * 2] = a->fifo[a->da * 2 + 1] = 0; a->n++; }
    a->pts = pts;
}
static void au_zitto(struct audio *a) { if (a->sk >= 0) close(a->sk); a->sk = -1; a->resto = 0; }
static int au_apri(struct audio *a)
{
    struct sockaddr_un u = {.sun_family = AF_UNIX}; const char *p = getenv("SUONO_SOCK");
    if (a->sk >= 0) return 0;
    strncpy(u.sun_path, p ? p : "/tmp/suono.sock", sizeof u.sun_path - 1);
    if ((a->sk = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0)) < 0 || connect(a->sk, (void *)&u, sizeof u)) { au_zitto(a); return -1; }
    fcntl(a->sk, F_SETFL, O_NONBLOCK); return 0;
}
/* scrive fino all'istante `fino` (us), quello che il servizio accetta: poco alla volta, cosi' pausa e salti si sentono subito */
static void au_manda(struct audio *a, long long fino)
{
    while (a->n > 0 && a->pts < fino) {
        int k = (int)((fino - a->pts) * AU_HZ / 1000000) + 1, r;
        if (k > a->n) k = a->n;
        if (k > AU_FIFO - a->da) k = AU_FIFO - a->da;
        r = write(a->sk, (char *)(a->fifo + a->da * 2) + a->resto, k * 4 - a->resto);
        if (r < 0 && errno != EAGAIN && errno != EINTR) { au_zitto(a); return; }
        if (r <= 0) return;
        r += a->resto; a->resto = r % 4; au_butta(a, r / 4);
    }
}
