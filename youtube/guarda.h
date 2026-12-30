/* guarda.h - "yt guarda": un filmato H.264 con audio AAC, dalla rete o da un file, decodificato qui e disegnato nel file condiviso con
 * l'interfaccia (NSIPAD_SHM, W x H pixel XRGB). Comandi su stdin, eventi sul descrittore 3.
 *   comandi: N fotogramma mostrato | P 0|1 riprendi/pausa | J s salta di | G ms vai a | A 0|1 audio | O w h x y l a la pagina e il posto del filmato
 *            K altezza qualita', 0 = automatica | V 0|1 solo audio: il filmato non si scarica nemmeno | Q
 *   eventi:  D x y w h | P istante durata caricato (ms) | L 0|1 attesa | S 0|1 pausa | W w h | K adesso scelta altezze... | T fps persi | E testo | F fine
 * T: fotogrammi al secondo, per dieci, e quanti saltati negli ultimi cinque secondi. L'orologio e' quello del sistema: il suono parte con lui e, venendo dallo stesso quarzo, non se ne allontana.
 * La qualita' cambia senza fermarsi (struct cambio): un filo apre l'altro file un po' piu' avanti, e quando il filmato arriva li' si passa a quello. Quella automatica: 360p nel
 * riquadro, dove i pixel sono proprio quelli, 480p a tutto schermo se l'iPad ci sta dietro. */
#include <poll.h>
#include <signal.h>
#include <sys/mman.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#define AREA (768 * 932)                        /* come PG_AREA in ipadui */
#define ANTICIPO 128000                         /* us fra quando un campione arriva al servizio e quando si sente (LEAD in suono.c) */
#define SCORTA 200000                           /* us di audio mandati in piu': il servizio li suona comunque, anche dopo una pausa */
#define CODA_V 10                               /* fotogrammi gia' decodificati */
#define CODA_P 400                              /* pacchetti in attesa, per traccia */

static int W = 1024, H = 676, rx, ry = 50, rw = 1024, rh = 576;
static unsigned *px;
/* ---- comandi */
static struct { int esci, pausa, visto, salta, audio, pagina, scelta, solo; long long vai; } cm = {.vai = -1, .audio = -1};
static void comando(char *s)
{
    int v[6];
    switch (*s) {
    case 'N': cm.visto = 1; break;
    case 'Q': cm.esci = 1; break;
    case 'P': cm.pausa = atoi(s + 1) != 0; break;
    case 'J': cm.salta += atoi(s + 1); break;
    case 'G': cm.vai = atoll(s + 1); cm.salta = 0; break;
    case 'A': cm.audio = atoi(s + 1) != 0; break;
    case 'K': cm.scelta = atoi(s + 1); break;
    case 'V': cm.solo = solo_audio || atoi(s + 1) != 0; break;
    case 'O':
        if (sscanf(s + 1, "%d %d %d %d %d %d", v, v + 1, v + 2, v + 3, v + 4, v + 5) == 6 && v[0] > 0 && v[1] > 0 && v[0] <= 1024 && v[1] <= 1024 && v[0] * v[1] <= AREA &&
            v[2] >= 0 && v[3] >= 0 && v[4] >= 32 && v[5] >= 32 && v[2] + v[4] <= v[0] && v[3] + v[5] <= v[1]) { W = v[0]; H = v[1]; rx = v[2]; ry = v[3]; rw = v[4]; rh = v[5]; cm.pagina = 1; }
        break;
    }
}
static void comandi(int aspetta)                /* legge quello che c'e', aspettando al massimo tanti ms */
{
    static char b[512]; static int n; struct pollfd p = {0, POLLIN, 0}; char *s, *e; int r;
    if (aspetta < 0) aspetta = 0;
    if (poll(&p, 1, aspetta) <= 0) return;
    if ((r = read(0, b + n, sizeof b - 1 - n)) <= 0) { if (!r || (errno != EAGAIN && errno != EINTR)) cm.esci = 1; return; }
    n += r; b[n] = 0;
    for (s = b; (e = strchr(s, '\n')); s = e + 1) { *e = 0; comando(s); }
    n -= s - b; memmove(b, s, n); if (n == sizeof b - 1) n = 0;
}
static int urgente(void *d) { (void)d; comandi(0); return cm.esci || cm.salta || cm.vai >= 0; }         /* mentre si aspetta la rete */

/* ---- una traccia: un file, con dentro il filmato, l'audio o tutt'e due */
struct pacchi { AVPacket *p[CODA_P]; int da, n; };
struct traccia { struct fonte f; AVFormatContext *c; AVIOContext *io; long long pos, serve; int fine, (*basta)(void *); void *chi; };          /* serve: quanti byte pronti, per leggere senza aspettare; chi: il cambio
                                                   di qualita' che la sta preparando, se e' ancora in sottofondo */
static struct traccia *tv, *ta;                 /* il filmato e l'audio: la stessa, se sono nello stesso file */
static struct pacchi pv, pa;
static AVCodecContext *cv, *ca; static AVStream *sv, *sa;
static AVFrame *vf[CODA_V], *ultimo; static int vda, vn; static struct audio au = {.sk = -1};           /* vf: il loro pts e' gia' l'istante, in us */
static struct scala sc; static int sc_per[9];   /* per quali misure e' preparata */
static long long dur;                           /* us */
static int perso;                               /* un guasto della rete: va richiesto l'indirizzo */
static int cieco;                               /* solo audio, ma il filmato e' nello stesso file: lo si salta */

static int io_leggi(void *d, uint8_t *b, int n)
{
    struct traccia *t = d; int r = f_leggi(&t->f, t->pos, b, n, t->basta, t->chi);
    if (r > 0) { t->pos += r; return r; }
    if (r < 0 && t->f.guasto && !t->chi) perso = t->f.guasto;
    return r ? AVERROR_EXIT : AVERROR_EOF;
}
static int64_t io_vai(void *d, int64_t p, int come)
{
    struct traccia *t = d;
    if (come == AVSEEK_SIZE) return t->f.lungo;
    come &= ~AVSEEK_FORCE; if (come == SEEK_CUR) p += t->pos; else if (come == SEEK_END) p += t->f.lungo;
    if (p < 0) return AVERROR(EINVAL);
    return t->pos = p;
}
static long long istante(const AVStream *s, int64_t p) { return p == AV_NOPTS_VALUE ? -1 : av_rescale_q(p - (s->start_time == AV_NOPTS_VALUE ? 0 : FFMIN(s->start_time, 0)), s->time_base, AV_TIME_BASE_Q); }
static AVCodecContext *decodificatore(AVStream *s)
{
    const AVCodec *d = avcodec_find_decoder(s->codecpar->codec_id); AVCodecContext *c = d ? avcodec_alloc_context3(d) : 0;
    if (!c) return 0;
    avcodec_parameters_to_context(c, s->codecpar); c->pkt_timebase = s->time_base;
    if (s->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) c->flags2 |= AV_CODEC_FLAG2_FAST;
    if (avcodec_open2(c, d, 0) < 0) avcodec_free_context(&c);
    return c;
}
static void pacchi_vuota(struct pacchi *q) { while (q->n) { av_packet_free(&q->p[q->da]); q->da = (q->da + 1) % CODA_P; q->n--; } }
static void quadri_vuota(void) { while (vn) { av_frame_free(&vf[vda]); vda = (vda + 1) % CODA_V; vn--; } }
static void traccia_chiudi(struct traccia *t)
{
    if (!t) return;
    avformat_close_input(&t->c); if (t->io) { av_freep(&t->io->buffer); avio_context_free(&t->io); }
    f_chiudi(&t->f); free(t);
}
static void *spazza(void *d) { traccia_chiudi(d); return 0; }
static void traccia_via(struct traccia *t)      /* senza aspettare la rete, che puo' metterci un po' ad accorgersene */
{ pthread_t f; if (!t) return; t->basta = 0; if (pthread_create(&f, 0, spazza, t)) traccia_chiudi(t); else pthread_detach(f); }
static struct traccia *traccia_nuova(const char *url, long long lungo, const char *agente, long long cap, int poi_salta)       /* comincia subito a scaricare */
{
    struct traccia *t = calloc(1, sizeof *t); if (!t) return 0;
    t->basta = urgente; t->serve = 40000;
    if (f_apri(&t->f, url, lungo, agente, cap, poi_salta ? 48 << 10 : 0)) { f_chiudi(&t->f); free(t); return 0; }
    return t;
}
static int traccia_apri(struct traccia *t)      /* legge l'inizio, dove c'e' scritto com'e' fatta */
{
    unsigned char *b = av_malloc(32768); int k; long long d = 0;
    if (!b) return -1;
    if (!(t->io = avio_alloc_context(b, 32768, 0, t, io_leggi, 0, io_vai))) { av_free(b); return -1; }
    if (!(t->c = avformat_alloc_context())) return -1;
    t->c->pb = t->io; t->c->probesize = 400000; t->c->flags |= AVFMT_FLAG_CUSTOM_IO;
    if (avformat_open_input(&t->c, "", 0, 0) < 0) return -1;
    for (k = 0; k < (int)t->c->nb_streams; k++) { AVStream *s = t->c->streams[k]; if (s->duration > 0) d = FFMAX(d, av_rescale_q(s->duration, s->time_base, AV_TIME_BASE_Q)); }
    if (d > 0) t->f.passo = (long)(t->f.lungo * 1000 / (d / 1000 + 1));
    if (t->f.passo > 0) t->serve = av_clip64(t->f.passo * 5 / 4, 30000, 200000);
    if (!t->chi) dur = FFMAX(dur, d);
    return 0;
}
static struct cambio *cb;
static void cambio_butta(void);
static void chiudi(void)
{
    struct traccia *a = tv, *b = ta != tv ? ta : 0;
    cambio_butta(); tv = ta = 0; sv = sa = 0; traccia_via(a); traccia_via(b);
    pacchi_vuota(&pv); pacchi_vuota(&pa); quadri_vuota(); avcodec_free_context(&cv); avcodec_free_context(&ca);
}
/* apre fino a due indirizzi: filmato e audio, o tutto insieme. da: se poi si salta (us). Ritorna 0, o -1 */
static int apri(const char *const *url, const long long *lungo, int n, const char *agente, long long da)
{
    struct traccia *t[2] = {0, 0}; int i, k;
    for (i = 0; i < n; i++) if (!(t[i] = traccia_nuova(url[i], lungo[i], agente, cm.solo && !cieco ? 2 << 20 : n == 1 ? 10 << 20 : i ? 2 << 20 : 8 << 20, da > 0))) goto male;        /* insieme: la seconda connessione non aspetta la prima */
    for (i = 0; i < n; i++) {
        if (traccia_apri(t[i])) goto male;
        for (k = 0; k < (int)t[i]->c->nb_streams; k++) {
            AVStream *s = t[i]->c->streams[k]; int tipo = s->codecpar->codec_type;
            if (tipo == AVMEDIA_TYPE_VIDEO && !sv && !cieco && !(s->disposition & AV_DISPOSITION_ATTACHED_PIC)) { sv = s; tv = t[i]; }
            else if (tipo == AVMEDIA_TYPE_AUDIO && !sa) { sa = s; ta = t[i]; }
            else s->discard = AVDISCARD_ALL;
        }
    }
    if (sv && !(cv = decodificatore(sv))) goto male;
    if (sa && !(ca = decodificatore(sa))) { sa = 0; ta = 0; }
    for (i = 0; i < n; i++) if (t[i] != tv && t[i] != ta) { traccia_via(t[i]); t[i] = 0; }
    return sv || sa ? 0 : -1;
male:
    for (i = 0; i < n; i++) if (t[i] && t[i] != tv && t[i] != ta) traccia_via(t[i]);
    return -1;                                  /* quelle gia' prese le chiude chiudi() */
}
/* un pacchetto in piu' dalla traccia t: 1 = letto, 0 = finita, -1 = guasto o interrotto. qv, qa: dove metterli, a seconda di chi sono */
static int leggi(struct traccia *t, AVStream *v, struct pacchi *qv, AVStream *a, struct pacchi *qa)
{
    AVPacket *p = av_packet_alloc(); int r = p ? av_read_frame(t->c, p) : -1; struct pacchi *q;
    if (r < 0) { av_packet_free(&p); if (r == AVERROR_EOF) { t->fine = 1; return 0; } if (t->c->pb) t->c->pb->error = t->c->pb->eof_reached = 0; return -1; }
    q = v && p->stream_index == v->index ? qv : a && p->stream_index == a->index ? qa : 0;
    if (!q || q->n == CODA_P) av_packet_free(&p); else { q->p[(q->da + q->n) % CODA_P] = p; q->n++; }
    return 1;
}
static int pronta(struct traccia *t) { return t->fine || f_pronti(&t->f, t->pos) >= t->serve; }        /* c'e' da leggere senza aspettare */
static int riempi(struct pacchi *q, struct traccia *t, int quanti) { while (t && !t->fine && q->n < quanti && pronta(t)) { int r = leggi(t, t == tv ? sv : 0, &pv, t == ta ? sa : 0, &pa); if (r < 0) return -1; if (!r) break; } return 0; }

/* ---- il disegno */
static void mostra(AVFrame *f)
{
    static uint8_t *m2; static size_t m2n;      /* il fotogramma dimezzato, quando va in un posto piccolo */
    int w = f->width, h = f->height, dw = rw, dh, x, y, bt, py = f->linesize[0], pc = f->linesize[1]; long t = ms(); AVRational q = f->sample_aspect_ratio; double lar = (double)w * (q.num > 0 && q.den > 0 ? (double)q.num / q.den : 1);
    const uint8_t *a = f->data[0], *u = f->data[1], *v = f->data[2];
    dh = (int)(h * rw / lar + .5); if (dh > rh) { dh = rh; dw = (int)(lar * rh / h + .5); if (dw > rw) dw = rw; }
    if (dw < 16) dw = 16;
    if (dh < 16) dh = 16;
    x = rx + (rw - dw) / 2; y = ry + (rh - dh) / 2;
    bt = f->colorspace == AVCOL_SPC_BT709 || (f->colorspace == AVCOL_SPC_UNSPECIFIED && h >= 576);
    while (dw * 19 < w * 10) {
        int w2 = (w + 1) / 2, h2 = (h + 1) / 2, c = (w2 + 1) / 2, ch = (h2 + 1) / 2, p2 = FFALIGN(w2, 16), pc2 = FFALIGN(c, 16); size_t n = (size_t)p2 * h2 + 2 * (size_t)pc2 * ch; uint8_t *o;
        if (n > m2n) { if (!(o = av_malloc(n))) return; av_free(m2); m2 = o; m2n = n; }          /* la prima volta: dopo ci sta sempre, e si dimezza sul posto */
        o = m2; sc_meta(a, py, w, h, o, p2); a = o; o += (size_t)p2 * h2; sc_meta(u, pc, w2, h2, o, pc2); u = o; o += (size_t)pc2 * ch; sc_meta(v, pc, w2, h2, o, pc2); v = o;
        w = w2; h = h2; py = p2; pc = pc2;
    }
    {   int m[9] = {w, h, dw, dh, bt, f->color_range == AVCOL_RANGE_JPEG, W, x, y};
        if (memcmp(m, sc_per, sizeof m)) { memcpy(sc_per, m, sizeof m); sc_prepara(&sc, w, h, dw, dh, bt, m[5]); } }
    sc_disegna(&sc, a, py, u, v, pc, px + y * W + x, W, 0, dh);
    cm.visto = 0; ev("D %d %d %d %d\n", x, y, dw, dh);
    while (!cm.visto && !cm.esci && ms() - t < 400) comandi(50);        /* uno alla volta: finche' l'interfaccia lo copia non si tocca */
}
static void nuova_pagina(void)
{
    cm.pagina = 0; if (!px) return;             /* "yt ascolta": uno schermo non c'e' */
    memset(px, 0, AREA * 4); memset(sc_per, 0, sizeof sc_per); ev("W %d %d\n", W, H);
    if (ultimo) mostra(ultimo); else ev("D 0 0 %d %d\n", W, H);
}

/* ---- decodificare */
static long long v_ist(const AVFrame *f) { return f->pts; }
static long long rincorsa = -1;                 /* rimasti troppo indietro: si riparte dal primo fotogramma intero dopo questo istante */
static int leggero;                             /* 1: i fotogrammi da cui non ne dipendono altri restano senza l'ultima rifinitura (il filtro dei blocchi) */
static double costo = 12, passo_v = 40;         /* ms: per decodificare un fotogramma, e fra un fotogramma e l'altro */
static int misurati;                            /* quanti fotogrammi ha visto costo, con questa qualita' */
static int raggiungi;                           /* il filmato comincia un po' prima di dove siamo: si decodifica senza mostrare finche' non ci arriva */
static void ricevi(void)                        /* i fotogrammi pronti, in coda */
{
    AVFrame *f;
    while (vn < CODA_V && (f = av_frame_alloc())) {
        if (avcodec_receive_frame(cv, f) < 0) { av_frame_free(&f); return; }
        if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) { av_frame_free(&f); continue; }
        f->pts = istante(sv, f->best_effort_timestamp);
        if (vn) {                               /* ogni quanto ce n'e' uno: la distanza piu' piccola fra gli ultimi trenta, che' qualcuno si salta */
            static double m = 1000; static int k; double d = (f->pts - vf[(vda + vn - 1) % CODA_V]->pts) / 1000.;
            if (d > 5 && d < m) m = d;
            if (++k >= 30) { if (m < 200) passo_v = m; m = 1000; k = 0; }
        }
        vf[(vda + vn) % CODA_V] = f; vn++;
    }
}
static void cambio_passa(void);
static int cambio_ora(void);
static long long ora_v = -1;                    /* mentre va: a che punto e' l'orologio */
static int persi;                               /* fotogrammi che non si sono visti */
static int superfluo(const AVPacket *p)         /* un fotogramma da cui non ne dipendono altri: lo dice il primo pezzo d'immagine (nal_ref_idc) */
{
    const uint8_t *d = p->data; long n = p->size;
    if (!cv->extradata || cv->extradata_size < 7 || cv->extradata[0] != 1 || (cv->extradata[4] & 3) != 3) return 0;
    while (n > 5) { long l = (long)d[0] << 24 | d[1] << 16 | d[2] << 8 | d[3]; int t = d[4] & 31; if (t == 1 || t == 5) return !(d[4] & 0x60); if (l <= 0 || l > n - 4) return 0; d += l + 4; n -= l + 4; }
    return 0;
}
static void pacco_via(void) { av_packet_free(&pv.p[pv.da]); pv.da = (pv.da + 1) % CODA_P; pv.n--; }
static int filmato(void)                        /* un pacchetto: 1 = lavorato, 0 = niente da fare */
{
    AVPacket *p = 0;
    if (cambio_ora()) { cambio_passa(); return 1; }
    if (rincorsa >= 0) {
        while (pv.n && (!((p = pv.p[pv.da])->flags & AV_PKT_FLAG_KEY) || istante(sv, p->pts) < rincorsa)) pacco_via();
        if (!pv.n) return 0;
        rincorsa = -1; p = 0; avcodec_flush_buffers(cv); cv->skip_frame = AVDISCARD_DEFAULT;
    }
    cv->skip_loop_filter = leggero ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
    /* non farebbe in tempo: meglio saltarne uno ogni tanto, da solo, che parecchi insieme piu' tardi */
    if (pv.n && ora_v >= 0 && !vn && istante(sv, pv.p[pv.da]->pts) + 15000 < ora_v + (long long)(costo * 1000) && superfluo(pv.p[pv.da])) { pacco_via(); persi++; return 1; }
    if (pv.n) { p = pv.p[pv.da]; if (avcodec_send_packet(cv, p) != AVERROR(EAGAIN)) pacco_via(); }
    else if (tv->fine) { int n = vn; avcodec_send_packet(cv, 0); ricevi(); return vn > n; }
    else return 0;
    ricevi(); return 1;
}
static int suono(long long da)                  /* un pacchetto di audio; quello prima di `da` si butta */
{
    static AVFrame *f; AVPacket *p; int fatto = 0;
    if (!f && !(f = av_frame_alloc())) return 0;
    if (!pa.n) return 0;
    p = pa.p[pa.da]; avcodec_send_packet(ca, p); av_packet_free(&pa.p[pa.da]); pa.da = (pa.da + 1) % CODA_P; pa.n--;
    while (avcodec_receive_frame(ca, f) >= 0) {
        long long t = istante(sa, f->best_effort_timestamp); fatto = 1;
        if (f->format == AV_SAMPLE_FMT_FLTP && !au_prepara(&au, f->sample_rate)) au_metti(&au, (float *)f->data[0], f->ch_layout.nb_channels > 1 ? (float *)f->data[1] : 0, f->nb_samples, t);
        if (au.n && au.pts < da) au_butta(&au, (int)((da - au.pts) * AU_HZ / 1000000));
        av_frame_unref(f);
    }
    return fatto || pa.n;
}
static int salta_uno(struct traccia *t, AVStream *s, long long us)              /* al fotogramma intero prima di us */
{
    t->fine = 0; if (t->c->pb) t->c->pb->error = t->c->pb->eof_reached = 0;
    return av_seek_frame(t->c, s->index, av_rescale_q(us, AV_TIME_BASE_Q, s->time_base), AVSEEK_FLAG_BACKWARD) < 0 ? -1 : 0;
}
static int salta_a(long long us)
{
    if ((tv && salta_uno(tv, sv, us)) || (ta && ta != tv && salta_uno(ta, sa, us))) return -1;
    rincorsa = -1; raggiungi = 0; if (cv) cv->skip_frame = AVDISCARD_DEFAULT;
    pacchi_vuota(&pv); pacchi_vuota(&pa); quadri_vuota(); if (cv) avcodec_flush_buffers(cv); if (ca) avcodec_flush_buffers(ca); au_vuota(&au); return 0;
}

/* ---- cambiare qualita' senza fermarsi */
static long long adesso;                        /* dove si e' arrivati, us: anche per ricominciare con un altro indirizzo */
static const struct flussi *fl;                 /* le qualita' fra cui scegliere; 0 = un file solo */
static int alt_ora, tetto = 480;                /* quella che si vede; e fin dove arriva quella automatica: scende se l'iPad o la rete non ce la fanno */
struct cambio { struct traccia *t; AVStream *s; AVCodecContext *c; struct pacchi p; long long mira, da; int alt, subito, fatto, basta; };          /* da: istante del primo fotogramma; subito: serve quello di
                                                   adesso, non uno piu' avanti (2: o uno che arriva fra poco); fatto: 1 = pronto, -1 = non e' andata, CB_LASCIATO = non lo vuole piu' nessuno */
#define CB_LASCIATO 9
static long cb_quando; static int cb_largo;     /* prima di allora non si riprova; quanto in piu' prendersi (us): cresce se non si fa in tempo */

static int cb_basta(void *d) { return __atomic_load_n(&((struct cambio *)d)->basta, __ATOMIC_ACQUIRE); }
static void cb_libera(struct cambio *k) { pacchi_vuota(&k->p); avcodec_free_context(&k->c); traccia_via(k->t); free(k); }
/* dall'indice in cima al file (sidx): l'inizio del primo pezzo che comincia da us in poi. Ogni pezzo parte con un fotogramma intero. -1 = non si sa */
static long long pezzo_dopo(struct traccia *t, long long us)
{
    unsigned char b[48 << 10]; int n = 0, i, k; unsigned scala; long long q;
#define B4(p) ((unsigned)b[p] << 24 | b[(p)+1] << 16 | b[(p)+2] << 8 | b[(p)+3])
    if (t->f.fd >= 0) return -1;
    pthread_mutex_lock(&t->f.m); if (!t->f.da) { n = (int)FFMIN(t->f.a, (long long)sizeof b); memcpy(b, t->f.b, n); } pthread_mutex_unlock(&t->f.m);
    for (i = 0; i + 40 < n && memcmp(b + i + 4, "sidx", 4); i += k) if ((k = B4(i)) < 8 || k > n) return -1;
    if (i + 40 >= n || !(scala = B4(i + 16))) return -1;
    if (b[i+8]) { q = (long long)B4(i + 20) << 32 | B4(i + 24); i += 36; } else { q = B4(i + 20); i += 28; }
    k = b[i+2] << 8 | b[i+3]; i += 4;
    for (; k > 0 && i + 12 <= n; k--, i += 12) { if (q * 1000000 / scala >= us) return q * 1000000 / scala; q += B4(i + 4); }
    return -1;
#undef B4
}
static int cb_prepara(struct cambio *k)
{
    long long mira = k->mira, q; int i, r = 1;
    if (traccia_apri(k->t)) return -1;
    if (!k->subito) mira = (q = pezzo_dopo(k->t, mira)) >= 0 ? q + 1000 : mira + 5000000;
    else if (k->subito == 2 && (q = pezzo_dopo(k->t, mira + 500000)) >= 0 && q < mira + 2000000) mira = q + 1000;
    for (i = 0; i < (int)k->t->c->nb_streams; i++) { AVStream *s = k->t->c->streams[i]; if (!k->s && s->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) k->s = s; else s->discard = AVDISCARD_ALL; }
    if (!k->s || !(k->c = decodificatore(k->s))) return -1;
    for (i = 0;; i++, mira += 3000000) {        /* di solito ce n'e' uno intero ogni cinque secondi */
        if (i == 4 || (i && mira > dur + 2000000)) return -1;
        pacchi_vuota(&k->p); if (salta_uno(k->t, k->s, FFMIN(mira, dur))) return -1;
        while (!k->p.n) if (leggi(k->t, k->s, &k->p, 0, 0) <= 0) return -1;
        k->da = istante(k->s, k->p.p[k->p.da]->pts); if (k->subito || k->da >= k->mira) break;
    }
    while (k->p.n < 45 && r > 0) r = leggi(k->t, k->s, &k->p, 0, 0);
    return r < 0 ? -1 : 1;
}
static void *cb_filo(void *d)
{
    struct cambio *k = d; int r; setpriority(PRIO_PROCESS, syscall(SYS_gettid), k->subito ? 5 : 10);
    r = cb_prepara(k); if (__atomic_exchange_n(&k->fatto, r, __ATOMIC_ACQ_REL) == CB_LASCIATO) cb_libera(k);
    return 0;
}
static void cambio_butta(void)
{
    struct cambio *k = cb; if (!k) return;
    cb = 0; __atomic_store_n(&k->basta, 1, __ATOMIC_RELEASE);
    if (__atomic_exchange_n(&k->fatto, CB_LASCIATO, __ATOMIC_ACQ_REL)) cb_libera(k);            /* se il filo ha finito tocca a noi, senno' a lui */
}
static void cambio_avvia(int i, int subito)     /* i: quale delle qualita' */
{
    struct cambio *k = calloc(1, sizeof *k); pthread_t f; if (!k) return;
    k->mira = adesso + (subito ? 0 : 1300000 + cb_largo); k->subito = subito; k->alt = fl->q[i].alt;
    if (!(k->t = traccia_nuova(fl->q[i].u, fl->q[i].l, fl->agente, 8 << 20, 1))) { free(k); return; }
    k->t->basta = cb_basta; k->t->chi = k;
    if (pthread_create(&f, 0, cb_filo, k)) { cb_libera(k); return; }
    pthread_detach(f); cb = k; fprintf(stderr, "si prepara %dp da %lld ms (un fotogramma ogni %.0f ms, ne costa %.1f a %dp)\n", k->alt, k->mira / 1000, passo_v, costo, alt_ora);
}
static int cambio_pronto(void) { return cb && __atomic_load_n(&cb->fatto, __ATOMIC_ACQUIRE) == 1; }
static int cambio_ora(void) { return cambio_pronto() && (cb->subito || (pv.n && istante(sv, pv.p[pv.da]->pts) >= cb->da - 5000)); }
static void dillo_k(void) { char s[100] = ""; int i, k = 0; for (i = 0; fl && i < fl->n; i++) k += sprintf(s + k, " %d", fl->q[i].alt); if (fl) ev("K %d %d%s\n", alt_ora, cm.scelta, s); }
static void cambio_passa(void)
{
    struct cambio *k = cb; struct traccia *t = tv; cb = 0;
    if (cv) { avcodec_send_packet(cv, 0); ricevi(); }           /* gli ultimi fotogrammi di quello di prima */
    pacchi_vuota(&pv); avcodec_free_context(&cv); tv = k->t; tv->basta = urgente; tv->chi = 0; sv = k->s; cv = k->c; pv = k->p; rincorsa = -1; leggero = 0; raggiungi = k->subito;
    costo *= (double)k->alt * k->alt / (alt_ora * alt_ora); misurati = 0;
    traccia_via(t); alt_ora = k->alt; fprintf(stderr, "si passa a %dp a %lld ms\n", alt_ora, k->da / 1000); free(k); dillo_k();
}
/* quale qualita' ci vuole adesso. Quella automatica comincia da 360p; in un posto grande sale a 480p se l'iPad ci sta dietro: lo dice il costo di adesso, piu' una decina di ms per disegnare */
static int giusta(void)
{
    int a = 360;
    if (cm.scelta > 0) return scegli(fl, cm.scelta);
    if ((rh > 380 || rw > 680) && alt_ora && (alt_ora > 360 || (cb && cb->alt > 360) || (misurati > 60 && costo * 480 * 480 / (alt_ora * alt_ora) + 10 < passo_v * .85))) a = 480;
    return scegli(fl, FFMIN(a, tetto));
}
static void cambio_vedi(void)                   /* a ogni giro: se la qualita' giusta e' un'altra la si prepara */
{
    static long da; static int vecchia; int g, f = cb ? __atomic_load_n(&cb->fatto, __ATOMIC_ACQUIRE) : 0;
    if (f == 1 && !cb->subito && pv.n && istante(sv, pv.p[pv.da]->pts) > cb->da + 60000) { cambio_butta(); cb_largo = FFMIN(cb_largo + 3000000, 9000000); f = 0; }       /* arrivato tardi */
    if (f == -1) { int s = cb->subito; cambio_butta(); cb_quando = ms() + (s ? 1500 : 20000); }
    if (!fl || !sv || fl->n < 2) { da = 0; return; }
    g = giusta(); if (g != vecchia) { vecchia = g; da = ms(); }
    if (cb && cb->alt != fl->q[g].alt) cambio_butta();
    if (cb || fl->q[g].alt == alt_ora || ms() < cb_quando || dur - adesso < 8000000) return;
    if (ms() - da > (cm.scelta > 0 || fl->q[g].alt < tetto ? 100 : fl->q[g].alt > alt_ora ? 500 : 4000)) cambio_avvia(g, 0);       /* scendere, quando non serve per forza, puo' aspettare: magari si torna a tutto schermo */
}

/* ---- guardare. da: istante da cui cominciare (us). Ritorna 0 = finito o chiuso, 1 = si ricomincia da qui con un altro file, -1 = guasto della rete, -2 = file che non va */
static void tieni(AVFrame *f) { AVFrame *n = av_frame_clone(f); if (!n) return; av_frame_free(&ultimo); ultimo = n; }
static void avanti(void) { av_frame_free(&vf[vda]); vda = (vda + 1) % CODA_V; vn--; }
static void dove(void)                          /* istante, durata e fin dove e' gia' arrivato, in ms */
{
    long long c = adesso, b; struct traccia *t = tv ? tv : ta;
    if (sv && pv.n) c = istante(sv, pv.p[(pv.da + pv.n - 1) % CODA_P]->pts);
    if (t->f.fd < 0 && t->f.lungo > 0 && dur > 0) { b = f_pronti(&t->f, t->pos); c += b >= 1LL << 40 ? dur : (long long)((double)b * dur / t->f.lungo); }
    if (c > dur || t->f.fd >= 0) c = dur;
    ev("P %lld %lld %lld\n", adesso / 1000, dur / 1000, (c < adesso ? adesso : c) / 1000);
}
static int finito(void) { adesso = dur; dove(); ev("F\n"); return 0; }
static void stacca(void)                        /* solo audio: il filmato si lascia, il suono non se ne accorge */
{
    struct traccia *t = tv; cambio_butta(); tv = 0; sv = 0; traccia_via(t); pacchi_vuota(&pv); quadri_vuota(); avcodec_free_context(&cv); av_frame_free(&ultimo); raggiungi = 0; rincorsa = -1;
}
static int guasta(struct traccia *t, int n) { if (!t || !t->f.guasto || pronta(t) || n) return 0; perso = t->f.guasto; return 1; }
static int guarda(long long mira)
{
    static int audio = 1;
    enum { ATTESA, VA, FERMO } st = ATTESA; long long base = 0; long ult_p = 0, ult_m = 0, t_att = ms(), t_q = 0, t_ferma = 0; int fatti = 0, visti = 0, detto = 1, guasti; double fatica = 0;
#define ORA() ((long long)ms() * 1000 - base)
#define DA_CAPO(m) (mira = (m), st = ATTESA, t_att = ms())
#define ALTRO() (cm.esci || cm.salta || cm.vai >= 0)            /* non e' un guasto: si e' smesso di leggere perche' c'e' un comando */
    if (mira > dur - 1000000) mira = dur > 1000000 ? dur - 1000000 : 0;
    if (mira > 0 && salta_a(mira) && !ALTRO()) return perso ? -1 : -2;
    leggero = 0; adesso = mira; ev("L 1\n"); dove();
    for (;;) {
        ora_v = -1; if (cm.esci) return 0;
        if (cm.solo && !cieco && sv) {
            if (!ta || ta == tv) return 1;
            stacca(); ev("L 0\n"); detto = 0;
        } else if (!cm.solo && !sv) {
            if (cieco || !fl) return 1;
            if (!cb && ms() >= cb_quando) { cambio_avvia(giusta(), st == VA ? 2 : 1); if (!detto) { ev("L 1\n"); detto = 1; } }
            if (cambio_pronto()) { cambio_passa(); if (st != VA) DA_CAPO(adesso); }
        }
        if (cm.pagina) nuova_pagina();
        if (cm.audio >= 0) { audio = cm.audio; cm.audio = -1; if (!audio) au_zitto(&au); }          /* muto: si decodifica lo stesso, cosi' torna subito */
        if (cm.salta || cm.vai >= 0) {
            mira = (cm.vai >= 0 ? cm.vai * 1000 : adesso) + cm.salta * 1000000LL; cm.salta = 0; cm.vai = -1;
            if (mira > dur - 1000000) mira = dur - 1000000;
            if (mira < 0) mira = 0;
            cambio_butta(); au_zitto(&au); if (salta_a(mira)) { if (ALTRO()) { adesso = mira; continue; } return perso ? -1 : -2; }
            adesso = mira; DA_CAPO(mira); av_frame_free(&ultimo); dove(); if (!detto) { ev("L 1\n"); detto = 1; }
        }
        /* quello che si puo' leggere senza aspettare */
        guasti = (tv && riempi(&pv, tv, 60) < 0) || (ta && ta != tv && riempi(&pa, ta, 60) < 0);
        if (guasti) { if (ALTRO()) continue; return perso ? -1 : -2; }
        if (guasta(tv, pv.n) || (ta != tv && guasta(ta, pa.n))) return -1;
        cambio_vedi();

        if (st == ATTESA) {
            int ok_v = !sv, ok_a = !sa, lav = 0;
            if (sv) {
                /* si parte dal fotogramma intero prima di quello chiesto (anche cinque secondi): quelli in mezzo si decodificano senza mostrarli, e senza quelli
                 * da cui non dipende nessun altro. Intanto si vede il primo */
                cv->skip_frame = pv.n && istante(sv, pv.p[pv.da]->pts) < mira - 100000 ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
                if (vn < 3) lav = filmato();
                while (vn > 1 && v_ist(vf[(vda + 1) % CODA_V]) <= mira) avanti();
                ok_v = vn >= 3 || (tv->fine && !pv.n && !lav);
                if (vn && !ultimo) { tieni(vf[vda]); mostra(ultimo); }          /* si vede subito dove si e' arrivati */
            }
            if (sa) { long long d = vn ? v_ist(vf[vda]) : mira; if (au.n && au.pts < d) au_butta(&au, (int)((d - au.pts) * AU_HZ / 1000000)); while (au.n < AU_HZ * 6 / 10 && suono(d)) lav = 1; ok_a = au.n >= AU_HZ / 2 || (ta->fine && !pa.n); }
            if (ok_v && ok_a) {
                if (!vn && !au.n) return finito();
                if (detto) { ev("L 0\n"); detto = 0; }
                adesso = vn ? v_ist(vf[vda]) : au.pts; raggiungi = 0; dove(); st = FERMO;
                if (cm.pausa) { ev("S 1\n"); if (vn) { tieni(vf[vda]); mostra(ultimo); } } else goto parte;
                continue;
            }
            if (!detto && ms() - t_att > 250) { ev("L 1\n"); detto = 1; }
            comandi(lav ? 0 : 20); if (ms() - ult_p > 500) { ult_p = ms(); dove(); }
            continue;
        }
        if (st == FERMO) {
            if (cm.pausa) { comandi(cb ? 50 : 1000); if (ms() - ult_p > 2000) { ult_p = ms(); dove(); } continue; }
            ev("S 0\n");
parte:      au_allinea(&au, adesso); base = (long long)ms() * 1000 - adesso + ANTICIPO; st = VA; t_q = ms(); fatti = persi = visti = 0; fatica = 0;
        }
        /* va */
        if (cm.pausa) { st = FERMO; au_zitto(&au); ev("S 1\n"); dove(); continue; }
        long long ora = ORA();
        if (sa) {
            while (au.n < AU_HZ * 6 / 10 && suono(ora)) ;
            if (au.n && au.pts < ora + ANTICIPO - 20000) au_allinea(&au, ora + ANTICIPO);       /* si e' rimasti indietro: si riprende al passo col filmato */
            if (!audio) au_allinea(&au, ora + ANTICIPO); else if (!au_apri(&au)) au_manda(&au, ora + ANTICIPO + SCORTA);
        }
        if (sv && raggiungi) {
            while (vn && v_ist(vf[vda]) < ora - 40000) avanti();
            if (vn) { raggiungi = 0; cv->skip_frame = AVDISCARD_DEFAULT; if (detto) { ev("L 0\n"); detto = 0; } }
            else { cv->skip_frame = AVDISCARD_NONREF; adesso = ora < 0 ? 0 : ora; if (!filmato()) comandi(4); }
        } else if (sv) {
            long long t, m;
            /* in ritardo: si decodifica senza mostrare, ma almeno quattro immagini al secondo si vedono */
            ora_v = ora;
            while (vn && v_ist(vf[vda]) < ora - 45000 && ms() - ult_m < 250) { if (vn > 1) { avanti(); persi++; } else if (!filmato()) break; comandi(0); ora_v = ora = ORA(); }
            while (vn > 1 && v_ist(vf[(vda + 1) % CODA_V]) <= ora) { avanti(); persi++; }
            t = vn ? v_ist(vf[vda]) : 0; m = (t - ora) / 1000;          /* fra quanti ms tocca al prossimo */
            if (vn && t <= ora + 2000) {
                tieni(vf[vda]); avanti(); adesso = t; mostra(ultimo); ult_m = ms(); fatti++; cv->skip_frame = ora - t > 150000 ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
                if (ora - t > 1200000) { quadri_vuota(); rincorsa = ora + 300000; }
                /* se ne perdono parecchi uno vicino all'altro, l'iPad non ce la fa: prima si alleggerisce, poi si scende di qualita' */
                fatica = alt_ora < 480 ? 0 : fatica * .98 + persi - visti; visti = persi;
                if (fatica > (leggero ? 8 : 3) && (!leggero || (tetto > 360 && cm.scelta <= 0))) { fatica = 0; if (!leggero) leggero = 1; else tetto = 360; fprintf(stderr, "a %dp non ce la fa: %s\n", alt_ora, tetto > 360 ? "si alleggerisce" : "si scende"); }
            }
            else if (vn < CODA_V - 2 && (vn < 2 || m > costo)) {
                long q = ms();
                if (filmato()) { costo += (ms() - q - costo) / 16; misurati++; }
                else if (tv->fine && !vn) { if (!sa || (ta->fine && !pa.n && !au.n)) return finito(); comandi(20); }
                else if (rincorsa >= 0 && pronta(tv)) { adesso = ora; comandi(2); }
                else if (!vn && ora - adesso > 200000) {        /* la rete non ce la fa: si aspetta che arrivi altro. Se succede spesso, ci vuole un file piu' piccolo */
                    int i; au_zitto(&au); if (cm.scelta <= 0 && fl && t_ferma && ms() - t_ferma < 60000 && (i = scegli(fl, alt_ora - 1)) >= 0 && fl->q[i].alt < alt_ora) { tetto = fl->q[i].alt; return 1; }
                    t_ferma = ms(); DA_CAPO(adesso); continue;
                }
                else comandi(4);
            } else comandi(!vn ? 5 : m > 15 ? 15 : (int)m);
        } else { adesso = ora < 0 ? 0 : ora; if (ta->fine && !pa.n && !au.n) return finito(); comandi(cb ? 10 : 40); }
        comandi(0);
        if (ms() - ult_p >= 500) { ult_p = ms(); dove(); }
        if (ms() - t_q >= 5000) { ev("T %d %d\n", (int)(fatti * 10000 / (ms() - t_q)), persi); t_q = ms(); fatti = persi = visti = 0; }
    }
}
