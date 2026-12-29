/* nv.c - il Navigatore dalla parte dell'iPad: riceve dal PC quello che disegna Chrome, lo decodifica in una pagina di pixel condivisa con
 * l'interfaccia (NSIPAD_SHM), suona l'audio e rimanda al PC tocchi, testo e tasti. Il PC (navigatore.py) si collega dal cavo USB, mai il contrario.
 *
 * Dal PC, messaggi: 4 byte la lunghezza (little endian), 1 il tipo, poi il contenuto
 *   I versione nome       si presenta
 *   F x y w h ultimo W H JPEG     (numeri a 16 bit, ultimo a 8) un pezzo della pagina, che e' larga W e alta H; con l'ultimo il fotogramma e' intero e si risponde "a"
 *   A campioni            16 bit, stereo, 48000 Hz
 *   T titolo   M avviso   E errore   X Chrome si e' chiuso   C testo copiato   W 0|1 in Chrome si e' entrati con Google
 *   O pagina indirizzo | pronto | manca | no motivo | si cliente segreto gettone cose indirizzo      com'e' andata con g: il permesso di Google per le altre app (consenso.py)
 *   K 0  oppure  K 1 tipo x y w h     dove si scrive: che cosa ci va e dov'e' il cursore (y = -1: non si sa)    B 0|1 si puo' tornare indietro    G 0|1 la pagina e' a tutto schermo
 * Al PC, una riga per ogni cosa. Le manda l'interfaccia, qui passano e basta; V e v si ripetono a ogni collegamento
 *   V versione W H scuro tinta    a    t g|m|s|x dito x y (giu', muovi, su, lascia perdere)    x testo    c appunti dell'iPad    k tasto    s W H    v 0|1 si vede    o indirizzo    q chiudi    p indirizzo (solo se la scheda e' vuota)    u (che pagina e'?)    m motore di ricerca    g ? (il PC e' pronto?) oppure g posta,agenda,contatti,youtube
 *   dall'app Posta (posta.py, sulla porta 3133, che nv prende da NV_CAVO): w destinatario    f lunghezza nome, e poi f+ base64, a pezzi: un file da allegare
 * Solo per questo programma, dall'interfaccia:  N fotogramma mostrato    z 0|1 silenzio
 * All'interfaccia, sul descrittore 3:  P 0|1 nome del PC    D x y w h ultimo    S 0|1 si sente qualcosa    e, com'arrivano dal PC, T M E X C K B G W O (a capo = \037)
 * GPL-2.0 o successiva */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <jpeglib.h>
#define AREA (768 * 932)                        /* come PG_AREA in ipadui */
#define GROSSO (3 << 20)                        /* un messaggio piu' lungo non viene dal nostro programma */
#define PORTA 3132

static int W = 1024, H = 676, sl = -1, sc = -1, sa = -1, zitto, mostra; static unsigned *px;     /* chi ascolta, il PC, il servizio audio; mostra: l'interfaccia sta copiando un fotogramma */
static unsigned char *in; static size_t in_n, in_max; static char riga_V[80], riga_v[8]; static long long t_audio, t_mostra, t_ascolta;

static long long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }
static void dici(const char *s, size_t n) { while (n) { ssize_t r = write(3, s, n); if (r < 0 && errno == EAGAIN) { struct pollfd p = {3, POLLOUT, 0}; poll(&p, 1, 1000); continue; } if (r <= 0) return; s += r; n -= r; } }
static void evento(const char *s) { dici(s, strlen(s)); }

/* ---- il PC */
static void audio_via(void) { if (sa < 0) return; close(sa); sa = -1; evento("S 0\n"); }
static void perso(void) { if (sc < 0) return; close(sc); sc = -1; in_n = 0; mostra = 0; audio_via(); evento("P 0\n"); }
static void al_pc(const char *s, size_t n)      /* righe corte: ci stanno sempre, se il PC c'e' */
{
	while (sc >= 0 && n) {
		ssize_t r = send(sc, s, n, MSG_NOSIGNAL);
		if (r < 0 && (errno == EAGAIN || errno == EINTR)) { struct pollfd p = {sc, POLLOUT, 0}; if (poll(&p, 1, 1000) <= 0) { perso(); return; } continue; }
		if (r <= 0) { perso(); return; }
		s += r; n -= r;
	}
}
static void ascolta(void)
{
	struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(PORTA)}; int on = 1; const char *d = getenv("NV_PORTA"), *c = getenv("NV_CAVO"); t_ascolta = ms();
	if ((sl = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) < 0) return;
	setsockopt(sl, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
	if (d) { a.sin_port = htons(atoi(d)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); }              /* per le prove, sul PC */
	else { if (c) a.sin_port = htons(atoi(c)); inet_pton(AF_INET, "192.168.7.2", &a.sin_addr); if (setsockopt(sl, SOL_SOCKET, SO_BINDTODEVICE, "usb0", 5)) goto no; }     /* solo dal cavo: dal Wi-Fi non si arriva */
	if (!bind(sl, (void *)&a, sizeof a) && !listen(sl, 2)) return;
no:	close(sl); sl = -1;
}
static void risponde(void)
{
	struct sockaddr_in a; socklen_t n = sizeof a; int on = 1, buf = 1 << 20, s = accept4(sl, (void *)&a, &n, SOCK_NONBLOCK | SOCK_CLOEXEC); uint32_t ip;
	if (s < 0) return;
	ip = ntohl(a.sin_addr.s_addr);
	if (!getenv("NV_PORTA") && ip >> 8 != (192u << 16 | 168 << 8 | 7)) { close(s); return; }
	perso(); sc = s; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on); setsockopt(s, SOL_SOCKET, SO_RCVBUF, &buf, sizeof buf);
	setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof on); on = 5; setsockopt(s, IPPROTO_TCP, TCP_KEEPIDLE, &on, sizeof on); on = 3; setsockopt(s, IPPROTO_TCP, TCP_KEEPINTVL, &on, sizeof on); setsockopt(s, IPPROTO_TCP, TCP_KEEPCNT, &on, sizeof on);
	al_pc(riga_V, strlen(riga_V)); al_pc(riga_v, strlen(riga_v));
}

/* ---- le immagini */
struct guaio { struct jpeg_error_mgr m; jmp_buf j; };
static void je_fine(j_common_ptr c) { longjmp(((struct guaio *)c->err)->j, 1); }
static void je_zitto(j_common_ptr c, int l) { (void)c; (void)l; }
static int jpeg(const unsigned char *b, size_t n, int x, int y, int w, int h)
{
	static struct jpeg_decompress_struct d; static struct guaio e; static int c_e; JSAMPROW r[8]; int j;
	if (setjmp(e.j)) { jpeg_abort_decompress(&d); return -1; }
	if (!c_e) { d.err = jpeg_std_error(&e.m); e.m.error_exit = je_fine; e.m.emit_message = je_zitto; jpeg_create_decompress(&d); c_e = 1; }
	jpeg_mem_src(&d, b, n); jpeg_read_header(&d, TRUE);
	if ((int)d.image_width != w || (int)d.image_height != h) { jpeg_abort_decompress(&d); return -1; }
	d.out_color_space = JCS_EXT_BGRX; d.do_fancy_upsampling = FALSE; d.dct_method = d.max_h_samp_factor > 1 ? JDCT_IFAST : JDCT_ISLOW;      /* i pezzi nitidi con la trasformata precisa */
	jpeg_start_decompress(&d);
	while (d.output_scanline < d.output_height) { for (j = 0; j < 8; j++) { int q = y + d.output_scanline + j; r[j] = (JSAMPROW)(px + (size_t)(q < H ? q : H - 1) * W + x); } jpeg_read_scanlines(&d, r, d.output_height - d.output_scanline < 8 ? d.output_height - d.output_scanline : 8); }
	jpeg_finish_decompress(&d); return 0;
}
static int pezzo(const unsigned char *b, size_t n)      /* un messaggio F */
{
	int v[7], i, ult; char s[64];
	if (n < 13) return -1;
	for (i = 0; i < 4; i++) v[i] = b[i * 2] | b[i * 2 + 1] << 8;
	ult = b[8]; v[5] = b[9] | b[10] << 8; v[6] = b[11] | b[12] << 8;
	if (v[5] == W && v[6] == H && v[2] > 0 && v[3] > 0 && v[0] + v[2] <= W && v[1] + v[3] <= H && !jpeg(b + 13, n - 13, v[0], v[1], v[2], v[3])) {         /* di quand'era girato nell'altro verso: si salta */
		snprintf(s, sizeof s, "D %d %d %d %d %d\n", v[0], v[1], v[2], v[3], ult); evento(s); if (ult) { mostra = 1; t_mostra = ms(); }
	}
	if (ult) al_pc("a\n", 2);
	return 0;
}

/* ---- l'audio: al servizio quello che accetta. Se non ne vuole piu' vuol dire che ne ha di scorta: il resto si butta, senno' il suono resterebbe indietro */
static void audio(const unsigned char *b, size_t n)
{
	struct sockaddr_un u = {.sun_family = AF_UNIX}; const char *p = getenv("SUONO_SOCK"); int buf = 24576; ssize_t r; static int resto;
	if (zitto) return;
	if (sa < 0) {
		strncpy(u.sun_path, p ? p : "/tmp/suono.sock", sizeof u.sun_path - 1); resto = 0;
		if ((sa = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) < 0) return;
		setsockopt(sa, SOL_SOCKET, SO_SNDBUF, &buf, sizeof buf); if (connect(sa, (void *)&u, sizeof u)) { close(sa); sa = -1; return; }
		evento("S 1\n");
	}
	t_audio = ms();
	if (resto) { if (n <= (size_t)resto) return; b += resto; n -= resto; }                          /* il campione lasciato a meta' */
	n &= ~3u; r = send(sa, b, n, MSG_NOSIGNAL); resto = 0;
	if (r < 0) { if (errno != EAGAIN && errno != EINTR) audio_via(); return; }
	if (r & 3) { size_t k = 4 - (r & 3); struct pollfd q = {sa, POLLOUT, 0}; while (k && poll(&q, 1, 100) > 0) { ssize_t z = send(sa, b + r, k, MSG_NOSIGNAL); if (z <= 0) { audio_via(); return; } r += z; k -= z; } }
}

/* ---- i messaggi del PC */
static void messaggio(int t, unsigned char *b, size_t n)
{
	static char s[40100]; size_t i;
	switch (t) {
	case 'F': if (pezzo(b, n)) perso(); break;
	case 'A': audio(b, n); break;
	case 'I': case 'T': case 'M': case 'E': case 'X': case 'C': case 'K': case 'B': case 'G': case 'W': case 'O':
		if (n > sizeof s - 8) n = sizeof s - 8;
		s[0] = t == 'I' ? 'P' : t; s[1] = ' '; i = 2; if (t == 'I') { s[2] = '1'; s[3] = ' '; i = 4; }
		for (size_t k = 0; k < n; k++) if (b[k] == '\n') s[i++] = 31; else if (b[k] >= 32) s[i++] = b[k];
		s[i++] = '\n'; dici(s, i); break;
	}
}
static void dal_pc(void)                        /* legge quello che c'e', e serve i messaggi interi. Un fotogramma aspetta che il precedente sia sullo schermo */
{
	size_t da = 0;
	if (sc >= 0) for (;;) {
		ssize_t r;
		if (in_max - in_n < 65536) { unsigned char *q; if (in_max >= GROSSO + 131072 || !(q = realloc(in, in_max * 2))) break; in = q; in_max *= 2; }
		r = recv(sc, in + in_n, in_max - in_n, 0);
		if (r < 0 && errno == EINTR) continue;
		if (r < 0 && errno == EAGAIN) break;
		if (r <= 0) { perso(); return; }
		in_n += r; if (in_n > (1 << 19)) break;
	}
	while (sc >= 0 && in_n - da >= 5) {
		unsigned char *b = in + da; size_t n = b[0] | b[1] << 8 | b[2] << 16 | (size_t)b[3] << 24;
		if (n > GROSSO) { perso(); return; }
		if (in_n - da < n + 5 || (b[4] == 'F' && mostra)) break;
		messaggio(b[4], b + 5, n); da += n + 5;
	}
	if (sc >= 0 && da) { in_n -= da; memmove(in, in + da, in_n); }
}

/* ---- l'interfaccia */
static void misure(const char *s) { int w, h; if (sscanf(s, "%d %d", &w, &h) == 2 && w >= 320 && h >= 320 && w <= 1024 && h <= 1024 && w * h <= AREA) { W = w; H = h; } }
static void riga(char *s, size_t n)             /* s finisce con l'a capo */
{
	switch (*s) {
	case 'N': mostra = 0; return;
	case 'z': zitto = s[1] && s[2] == '1'; if (zitto) audio_via(); return;
	case 'V': if (n < sizeof riga_V) { const char *p = strchr(s + 2, ' '); memcpy(riga_V, s, n); riga_V[n] = 0; if (p) misure(p + 1); } return;
	case 's': misure(s + 2); mostra = 0; { char t[40]; int v = 0, a, b; if (sscanf(riga_V, "V %d %d %d %39[^\n]", &v, &a, &b, t) == 4) snprintf(riga_V, sizeof riga_V, "V %d %d %d %s\n", v, W, H, t); } break;
	case 'v': if (n < sizeof riga_v) { memcpy(riga_v, s, n); riga_v[n] = 0; } mostra = 0; break;
	}
	al_pc(s, n);
}
static void comandi(void)
{
	static char b[16384]; static size_t n; ssize_t r; char *s, *e;
	if ((r = read(0, b + n, sizeof b - n)) <= 0) { if (!r || (errno != EAGAIN && errno != EINTR)) exit(0); return; }
	n += r;
	for (s = b; (e = memchr(s, '\n', b + n - s)); s = e + 1) riga(s, e + 1 - s);
	n -= s - b; memmove(b, s, n); if (n == sizeof b) n = 0;
}

int main(void)
{
	const char *f = getenv("NSIPAD_SHM"); int fd;
	signal(SIGPIPE, SIG_IGN);
	if (!f || (fd = open(f, O_RDWR | O_CREAT | O_CLOEXEC, 0600)) < 0 || ftruncate(fd, AREA * 4) || (px = mmap(NULL, AREA * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)) == MAP_FAILED || !(in = malloc(in_max = 1 << 18))) { evento("E Manca la memoria\n"); return 1; }
	close(fd); ascolta();
	for (;;) {
		struct pollfd p[3] = {{0, POLLIN, 0}, {sl, POLLIN, 0}, {sc, POLLIN, 0}}; long long o; int pieno = mostra && in_n > (1 << 19);
		if (pieno) p[2].fd = -1;                /* due fotogrammi gia' qui: gli altri aspettino nella rete */
		poll(p, 3, mostra ? 50 : sa >= 0 ? 300 : 1000); o = ms();
		if (p[0].revents) comandi();
		if (p[1].revents & POLLIN) risponde();
		if (mostra && o - t_mostra > 400) mostra = 0;                                          /* l'interfaccia ha altro da fare */
		if (sc >= 0 && (p[2].revents || in_n)) dal_pc();
		if (sa >= 0 && o - t_audio > 1000) audio_via();                                         /* il codec si spegne solo se nessuno e' collegato */
		if (sl < 0 && o - t_ascolta > 2000) ascolta();                                         /* la rete del cavo puo' nascere dopo */
	}
}
