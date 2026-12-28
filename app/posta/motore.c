/* motore.c - Posta: IMAP e SMTP, sempre cifrati. Gira dentro il browser ("nsfb --app posta ...", vedi ../../browser/app.h),
 * per usare la sua curl e i suoi certificati.
 *   PROXY CARTELLA CONF
 * Resta acceso finche' l'app e' aperta, con un collegamento solo. CONF: righe "chiave=valore" (nome, indirizzo, utente,
 * password, imap, smtp; google=1: al posto della password c'e' il permesso dell'account Google, dato in AppStorEight).
 * Comandi, uno per riga, dallo standard input; risposte sul descrittore 3; i testi in CARTELLA:
 *   L k n     i messaggi piu' recenti della cartella k (0 = in arrivo), fino a n -> "l k" quando CARTELLA/lista<k> e' pronta
 *             (di nuovo quando ci sono anche le anteprime) e "c" per l'elenco delle cartelle (CARTELLA/cartelle)
 *   S testo   cerca nella cartella aperta -> "l s" (CARTELLA/listas)
 *   R uid     il messaggio, gia' in testo semplice -> "r uid" (CARTELLA/m<k>-<uid>); lo segna come letto
 *   V uid     segna come letto;   U uid  come da leggere
 *   D uid,... nel cestino (dal cestino: via per sempre) -> "d uid,..."
 *   H uid     il messaggio com'e', per il browser -> "h" (CARTELLA/pagina.html)
 *   A uid n   salva l'allegato n -> "p percento" e poi "a file"
 *   I         spedisce CARTELLA/invia -> "p percento" e poi "i"
 *   T         prova l'accesso, in entrata e in uscita -> "t"
 *   N ultimo  quanti da leggere, e il piu' recente arrivato dopo l'uid "ultimo" -> "n da_leggere prossimo_uid nuovi\tda\toggetto"
 *   X         lascia perdere (un allegato in corso);   Q  fine
 * Se qualcosa non va: "e COMANDO motivo".
 * Con google=1, quando serve un gettone: "g 0", o "g 1" se quello di prima e' stato rifiutato. Risponde l'app, anche in mezzo ad altri comandi:
 *   G SECONDI GETTONE   per quanto vale, e il gettone;   G - motivo   se non c'e'
 * GPL v2, come NetSurf. */
#include "testo.h"
#include <poll.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <dirent.h>

#define PO_BUF (6 << 20)	/* la risposta piu' lunga */
#define PO_TXT 400000		/* di un testo lungo si legge l'inizio */
#define PO_LIST 300
#define PO_FILE (12 << 20)	/* allegati */
#define PO_FOLD 48
#define PO_PRE 15		/* messaggi recenti preparati in anticipo */
#ifndef PO_GETT
#define PO_GETT 60		/* secondi: quanto si aspetta un gettone di Google */
#endif

static struct {
	char nome[80], addr[120], user[120], pass[160], imap[120], smtp[120], google[4];
	int iport, sport;
} po_a;
static const char *po_proxy, *po_dir;
static char po_err[200], po_last[400];
static int po_plain_ok;

static void po_say(const char *fmt, ...)
{
	static char b[1200];
	size_t n;
	char *s = b;
	va_list a;
	va_start(a, fmt);
	vsnprintf(b, sizeof b - 1, fmt, a);
	va_end(a);
	n = strlen(b);
	b[n++] = '\n';
	while (n) {
		ssize_t w = write(3, s, n);
		if (w <= 0)
			exit(0);
		s += w;
		n -= w;
	}
}

static void po_why(const char *fmt, ...)
{
	va_list a;
	va_start(a, fmt);
	vsnprintf(po_err, sizeof po_err, fmt, a);
	va_end(a);
}

static void po_path(char *o, size_t n, const char *fmt, ...)
{
	size_t l = snprintf(o, n, "%s/", po_dir);
	va_list a;
	va_start(a, fmt);
	vsnprintf(o + l, n - l, fmt, a);
	va_end(a);
}

/* si scrive in un file provvisorio: chi legge non ne trova mai uno a meta' */
static FILE *po_open(const char *path)
{
	char t[400];
	snprintf(t, sizeof t, "%s~", path);
	return fopen(t, "w");
}
static int po_close(FILE *f, const char *path)
{
	char t[400];
	int bad = ferror(f);
	snprintf(t, sizeof t, "%s~", path);
	if (fclose(f) || bad) {
		unlink(t);
		po_why("Memoria insufficiente");
		return -1;
	}
	return rename(t, path);
}

static void po_port(char *h, int *port, int def)
{
	char *c = strrchr(h, ':');
	*port = def;
	if (c) {
		*c = 0;
		if (atoi(c + 1) > 0)
			*port = atoi(c + 1);
	}
}

static int po_conf(const char *path)
{
	static const struct { const char *k; char *v; size_t n; } key[] = {
		{"nome", po_a.nome, sizeof po_a.nome}, {"indirizzo", po_a.addr, sizeof po_a.addr}, {"utente", po_a.user, sizeof po_a.user},
		{"password", po_a.pass, sizeof po_a.pass}, {"imap", po_a.imap, sizeof po_a.imap}, {"smtp", po_a.smtp, sizeof po_a.smtp},
		{"google", po_a.google, sizeof po_a.google}};
	char l[400], *q;
	FILE *f = fopen(path, "r");
	size_t i;

	if (f == NULL)
		return -1;
	while (fgets(l, sizeof l, f)) {
		l[strcspn(l, "\r\n")] = 0;
		q = strchr(l, '=');
		if (!q)
			continue;
		*q++ = 0;
		for (i = 0; i < sizeof key / sizeof key[0]; i++)
			if (!strcmp(l, key[i].k))
				snprintf(key[i].v, key[i].n, "%s", q);
	}
	fclose(f);
	if (!po_a.user[0] || po_a.google[0])
		snprintf(po_a.user, sizeof po_a.user, "%s", po_a.addr);
	if (po_a.google[0] && !getenv("METEO_CA")) { /* un gettone di Google va solo a Google */
		strcpy(po_a.imap, "imap.gmail.com");
		strcpy(po_a.smtp, "smtp.gmail.com");
	}
	po_port(po_a.imap, &po_a.iport, 993);
	po_port(po_a.smtp, &po_a.sport, 465);
	return po_a.imap[0] && po_a.addr[0] ? 0 : -1;
}

/* ------------------------------------------------------------ comandi in arrivo */
static char po_in[8192];
static int po_ni, po_eof;
static void po_feed(int ms)
{
	struct pollfd p = {0, POLLIN, 0};
	if (po_eof || po_ni >= (int)sizeof po_in - 1 || poll(&p, 1, ms) <= 0)
		return;
	{
		ssize_t r = read(0, po_in + po_ni, sizeof po_in - 1 - po_ni);
		if (r <= 0)
			po_eof = 1;
		else
			po_ni += r;
		po_in[po_ni] = 0;
	}
}
static int po_stop(void) /* l'utente ha cambiato idea? */
{
	po_feed(0);
	return po_eof || !strncmp(po_in, "X\n", 2) || strstr(po_in, "\nX\n") != NULL;
}

/* ------------------------------------------------------------ l'account Google: un gettone al posto della password */
static char po_tok[2100];
static long po_tokf;	/* fino a quando vale, coi secondi di po_mono */
static int po_rif;	/* quello di prima e' stato rifiutato */
static long po_mono(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec;
}
static int po_gettone(void) /* ce n'e' uno buono in po_tok, o -1 col motivo */
{
	long fine = po_mono() + PO_GETT;

	if (po_tok[0] && po_mono() < po_tokf)
		return 0;
	po_tok[0] = 0;
	po_say("g %d", po_rif);
	po_rif = 0;
	while (!po_eof && po_mono() < fine) {
		char *r = !strncmp(po_in, "G ", 2) ? po_in : strstr(po_in, "\nG "), *e;
		if (r && *r == '\n')
			r++;
		if (!r || !(e = strchr(r, '\n'))) {
			if (po_ni >= (int)sizeof po_in - 1)
				break;
			po_feed(200);
			continue;
		}
		*e++ = 0;
		if (r[2] == '-')
			po_why("%s", r[3] == ' ' ? r + 4 : "Manca il permesso di Google");
		else {
			char *t = strchr(r + 2, ' ');
			long n = strtol(r + 2, NULL, 10);
			if (t && n > 0 && n < 90000 && strlen(t + 1) < sizeof po_tok) {
				strcpy(po_tok, t + 1);
				po_tokf = po_mono() + n;
			} else
				po_why("Non capisco il permesso di Google");
		}
		po_ni -= e - r;
		memmove(r, e, po_in + sizeof po_in - e); /* via la riga: il resto sono comandi che aspettano */
		return po_tok[0] ? 0 : -1;
	}
	po_why("AppStorEight non risponde: riprova");
	return -1;
}
static int po_nega(CURLcode r) /* 1 = non l'ha accettato: se ne prende un altro */
{
	if (r != CURLE_LOGIN_DENIED || !po_a.google[0])
		return 0;
	po_tok[0] = 0;
	po_rif = 1;
	return 1;
}
static void po_chi(CURL *c, const char *user)
{
	curl_easy_setopt(c, CURLOPT_USERNAME, user);
	if (po_a.google[0]) {
		curl_easy_setopt(c, CURLOPT_XOAUTH2_BEARER, po_tok);
		curl_easy_setopt(c, CURLOPT_LOGIN_OPTIONS, "AUTH=XOAUTH2");
	} else
		curl_easy_setopt(c, CURLOPT_PASSWORD, po_a.pass);
}

/* ------------------------------------------------------------ collegamento IMAP */
static CURL *im_c;
static curl_socket_t im_s;
static char *im_b; /* byte arrivati: im_p gia' usati, im_n in tutto */
static size_t im_n, im_p, im_cap;
static unsigned im_tag;
static int im_sel = -1, im_caps;	/* cartella aperta; 1 = capacita' gia' chieste, 2 = MOVE, 4 = UIDPLUS */
static long im_used;

static int po_dbg(CURL *c, curl_infotype t, char *d, size_t n, void *u)
{
	(void)c;
	(void)u;
	if (t == CURLINFO_HEADER_IN && n > 2) { /* le risposte del server durante l'accesso */
		size_t l = n < sizeof po_last - 1 ? n : sizeof po_last - 1;
		memcpy(po_last, d, l);
		while (l && (unsigned char)po_last[l - 1] <= ' ')
			l--;
		po_last[l] = 0;
		if (strcasestr(po_last, "AUTH=PLAIN"))
			po_plain_ok = 1;
	}
	return 0;
}

static CURL *po_curl(void)
{
	CURL *c = curl_easy_init();
	if (c == NULL)
		return NULL;
	curl_easy_setopt(c, CURLOPT_PROXY, strcmp(po_proxy, "-") ? po_proxy : "");
	curl_easy_setopt(c, CURLOPT_HTTPPROXYTUNNEL, 1L);
	curl_easy_setopt(c, CURLOPT_USE_SSL, (long)CURLUSESSL_ALL); /* mai in chiaro */
	curl_easy_setopt(c, CURLOPT_SSL_ENABLE_ALPN, 0L);
	curl_easy_setopt(c, CURLOPT_SSL_CIPHER_LIST, "DEFAULT:!DHE"); /* smtp.tiscali.it offre un DH troppo corto: si usa altro */
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 12L);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(c, CURLOPT_TCP_KEEPALIVE, 1L);
	curl_easy_setopt(c, CURLOPT_VERBOSE, 1L);
	curl_easy_setopt(c, CURLOPT_DEBUGFUNCTION, po_dbg);
	if (getenv("METEO_CA")) /* solo per le prove dal PC */
		curl_easy_setopt(c, CURLOPT_CAINFO, getenv("METEO_CA"));
	return c;
}

static void po_curlerr(CURLcode r, const char *host)
{
	switch (r) {
	case CURLE_COULDNT_RESOLVE_HOST:
		po_why("Non trovo il server %s", host);
		break;
	case CURLE_LOGIN_DENIED:
		if (po_a.google[0])
			po_why("Google non accetta il permesso per la posta: collega di nuovo l'account, in AppStorEight");
		else if (strcasestr(po_last, "app password") || strcasestr(po_last, "application-specific") || strcasestr(po_last, "app-specific") || strcasestr(po_last, "185833"))
			po_why("Serve una «password per le app», non quella solita");
		else
			po_why("Indirizzo o password non accettati");
		break;
	case CURLE_PEER_FAILED_VERIFICATION:
		po_why("Il certificato di %s non è valido", host);
		break;
	case CURLE_USE_SSL_FAILED:
		po_why("%s non offre un collegamento cifrato", host);
		break;
	default:
		po_why("Non riesco a collegarmi a %s", host);
	}
}

static void im_close(void)
{
	if (im_c)
		curl_easy_cleanup(im_c);
	im_c = NULL;
	im_n = im_p = 0;
	im_sel = -1;
}

static int im_open(void)
{
	char url[200];
	CURLcode r = CURLE_OK;
	int k;

	po_plain_ok = 0;
	for (k = 0; k < 2; k++) {
		im_close();
		if (po_a.google[0] && po_gettone())
			return -1;
		im_c = po_curl();
		if (im_c == NULL)
			return -1;
		snprintf(url, sizeof url, "%s://%s:%d/", po_a.iport % 1000 == 993 ? "imaps" : "imap", po_a.imap, po_a.iport);
		curl_easy_setopt(im_c, CURLOPT_URL, url);
		po_chi(im_c, po_a.user);
		curl_easy_setopt(im_c, CURLOPT_TIMEOUT, 30L);
		curl_easy_setopt(im_c, CURLOPT_CONNECT_ONLY, 1L); /* fino all'accesso compreso; poi si parla a mano */
		if (!k && !po_a.google[0])
			curl_easy_setopt(im_c, CURLOPT_LOGIN_OPTIONS, "AUTH=PLAIN");
		po_last[0] = 0;
		r = curl_easy_perform(im_c);
		if (po_nega(r))
			continue;
		if (r != CURLE_LOGIN_DENIED || po_plain_ok)
			break; /* se AUTH=PLAIN non c'era, si riprova con quel che c'e' */
	}
	if (r) {
		po_curlerr(r, po_a.imap);
		im_close();
		return -1;
	}
	curl_easy_getinfo(im_c, CURLINFO_ACTIVESOCKET, &im_s);
	im_used = time(NULL);
	return 0;
}

static int im_wait(int ev)
{
	struct pollfd p = {im_s, ev, 0};
	return poll(&p, 1, 20000) > 0 ? 0 : -1;
}

static int im_send(const char *s, size_t n)
{
	while (n) {
		size_t k = 0;
		CURLcode r = curl_easy_send(im_c, s, n, &k);
		if (r == CURLE_AGAIN) {
			if (im_wait(POLLOUT))
				return -1;
			continue;
		}
		if (r)
			return -1;
		s += k;
		n -= k;
	}
	im_used = time(NULL);
	return 0;
}

static int im_more(void) /* altri byte dal server */
{
	if (im_p) {
		memmove(im_b, im_b + im_p, im_n - im_p);
		im_n -= im_p;
		im_p = 0;
	}
	if (im_n + 32768 > im_cap) {
		size_t c = im_cap ? im_cap * 2 : 262144;
		char *b;
		if (c > PO_BUF * 2 || (b = realloc(im_b, c)) == NULL)
			return -1;
		im_b = b;
		im_cap = c;
	}
	for (;;) {
		size_t k = 0;
		CURLcode r = curl_easy_recv(im_c, im_b + im_n, im_cap - im_n - 1, &k);
		if (r == CURLE_AGAIN) {
			if (im_wait(POLLIN))
				return -1;
			continue;
		}
		if (r || !k)
			return -1;
		im_n += k;
		im_b[im_n] = 0;
		return 0;
	}
}

/* Una risposta intera, coi blocchi "{n}" che contiene. Resta valida fino alla prossima lettura. */
static char *im_end;
static char *im_resp(size_t *len)
{
	size_t at = 0, e, k, j;

	for (;;) {
		char *b = im_b + im_p, *nl = im_n > im_p + at ? memchr(b + at, '\n', im_n - im_p - at) : NULL;
		if (nl == NULL) {
			if (im_n - im_p > PO_BUF || im_more())
				return NULL;
			continue;
		}
		k = e = nl - b;
		if (k && b[k - 1] == '\r')
			k--;
		if (k > 2 && b[k - 1] == '}') {
			for (j = k - 1; j && isdigit((unsigned char)b[j - 1]); j--)
				;
			if (j && b[j - 1] == '{' && j < k - 1) {
				size_t n = strtoul(b + j, NULL, 10);
				if (n > PO_BUF)
					return NULL;
				while (im_n - im_p < e + 1 + n)
					if (im_more())
						return NULL;
				at = e + 1 + n;
				continue;
			}
		}
		im_end = b + k;
		*im_end = 0;
		*len = k;
		im_p += e + 1;
		return b;
	}
}

typedef void (*im_fn)(char *r, size_t n); /* riceve "FETCH (...", "SEARCH ..." e simili, senza "* " */

/* aspetta la risposta finale: 0 = OK, 1 = rifiutato (il motivo in po_err), -1 = collegamento caduto */
static int im_final(im_fn fn)
{
	char tag[16], *r;
	size_t n, l = snprintf(tag, sizeof tag, "a%u ", im_tag);

	while ((r = im_resp(&n)) != NULL) {
		if (r[0] == '*' && r[1] == ' ') {
			if (fn)
				fn(r + 2, n - 2);
			continue;
		}
		if (n < l || memcmp(r, tag, l))
			continue;
		r += l;
		if (!strncasecmp(r, "OK", 2))
			return 0;
		snprintf(po_last, sizeof po_last, "%s", r);
		po_why("Il server non accetta la richiesta");
		return 1;
	}
	return -1;
}

static int im_cmd(im_fn fn, const char *fmt, ...)
{
	static char b[8192];
	va_list a;
	size_t l = snprintf(b, sizeof b, "a%u ", ++im_tag);

	va_start(a, fmt);
	l += vsnprintf(b + l, sizeof b - l - 2, fmt, a);
	va_end(a);
	if (l > sizeof b - 3)
		return 1;
	memcpy(b + l, "\r\n", 2);
	return im_send(b, l + 2) ? -1 : im_final(fn);
}

/* un comando che finisce con un blocco di dati: "prima {n}", via libera del server, dati, "dopo" */
static int im_data(im_fn fn, const char *pre, const char *d, size_t n, const char *post)
{
	char b[600], tag[16], *r;
	size_t l, k;

	snprintf(tag, sizeof tag, "a%u ", ++im_tag);
	l = snprintf(b, sizeof b, "%s%s {%lu}\r\n", tag, pre, (unsigned long)n);
	if (im_send(b, l))
		return -1;
	while ((r = im_resp(&k)) != NULL && r[0] != '+')
		if (k >= strlen(tag) && !memcmp(r, tag, strlen(tag)))
			return 1; /* rifiutato subito */
	if (!r || im_send(d, n) || im_send(post, strlen(post)) || im_send("\r\n", 2))
		return -1;
	return im_final(fn);
}

/* nome di cartella fra virgolette */
static void im_quote(char *o, size_t n, const char *s)
{
	size_t l = 0;
	o[l++] = '"';
	for (; *s && l < n - 3; s++) {
		if (*s == '"' || *s == '\\')
			o[l++] = '\\';
		o[l++] = *s;
	}
	o[l++] = '"';
	o[l] = 0;
}

/* ------------------------------------------------------------ leggere le risposte */
/* Un valore: fra virgolette, blocco, NIL o parola. Quelli fra virgolette si ripuliscono sul posto: si leggono una volta sola. */
static char *im_val(char *p, char **s, size_t *l)
{
	char *w;

	while (*p == ' ')
		p++;
	if (*p == '"') {
		for (w = *s = ++p; p < im_end && *p != '"'; p++) {
			if (*p == '\\' && p + 1 < im_end)
				p++;
			*w++ = *p;
		}
		*l = w - *s;
		return p < im_end ? p + 1 : p;
	}
	if (*p == '{') {
		size_t n = strtoul(p + 1, &w, 10);
		if (*w == '}') {
			w++;
			if (*w == '\r')
				w++;
			if (*w == '\n')
				w++;
			if (n > (size_t)(im_end - w))
				n = im_end - w;
			*s = w;
			*l = n;
			return w + n;
		}
	}
	for (*s = p; p < im_end && *p != ' ' && *p != ')' && *p != '('; p++)
		;
	*l = p - *s;
	if (*l == 3 && !strncasecmp(*s, "NIL", 3))
		*l = 0;
	return p;
}

/* salta un valore qualsiasi, anche fra parentesi, senza toccarlo */
static char *im_skip(char *p)
{
	int d = 0;
	char *w;

	while (*p == ' ')
		p++;
	do {
		if (p >= im_end)
			return im_end;
		if (*p == '(') {
			d++;
			p++;
		} else if (*p == ')') {
			if (!d)
				return p;
			d--;
			p++;
		} else if (*p == '"') {
			for (p++; p < im_end && *p != '"'; p++)
				if (*p == '\\')
					p++;
			p++;
		} else if (*p == '{') {
			size_t n = strtoul(p + 1, &w, 10);
			if (*w == '}')
				w++;
			if (*w == '\r')
				w++;
			if (*w == '\n')
				w++;
			p = n > (size_t)(im_end - w) ? im_end : w + n;
		} else if (*p == ' ')
			p++;
		else
			while (p < im_end && !strchr(" ()\"", *p))
				p++;
	} while (d);
	return p < im_end ? p : im_end;
}

/* ------------------------------------------------------------ com'e' fatto un messaggio (BODYSTRUCTURE) */
#define PO_PARTS 40
static struct po_part {
	char sec[24], type[60], cs[24], enc[20], name[160], cid[120];
	unsigned long size;
	int att, alt, flowed;	/* allegato; gruppo di versioni alternative (0 = nessuno); righe da ricucire */
} pp[PO_PARTS];
static int pp_n, pp_alt;
static unsigned long pp_uid;	/* di chi sono */

static size_t po_hex(char *s, size_t n) /* "%C3%A0" -> i suoi byte */
{
	size_t i, o = 0;
	for (i = 0; i < n; i++) {
		if (s[i] == '%' && i + 2 < n && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
			char h[3] = {s[i + 1], s[i + 2], 0};
			s[o++] = strtoul(h, NULL, 16);
			i += 2;
		} else
			s[o++] = s[i];
	}
	return o;
}

static int po_latin(const char *cs) /* le altre codifiche si leggono come UTF-8 */
{
	return !strncasecmp(cs, "iso-8859", 8) || !strncasecmp(cs, "windows-12", 10) || !strncasecmp(cs, "cp12", 4) || !strncasecmp(cs, "latin", 5) || !strncasecmp(cs, "macintosh", 9);
}

static void po_dec(const char *s, size_t n, char *o, size_t om);

/* i parametri "(chiave valore ...)" di una parte: codifica, nome del file (anche a pezzi, RFC 2231) */
static char *pp_params(char *p, struct po_part *q)
{
	static char nm[600];
	size_t nl = 0, vl, kl;
	int star = 0;
	char *k, *v;

	while (*p == ' ')
		p++;
	if (*p != '(')
		return im_skip(p);
	for (p++; p < im_end && *p != ')';) {
		p = im_val(p, &k, &kl);
		p = im_val(p, &v, &vl);
		while (*p == ' ')
			p++;
		if (kl == 7 && !strncasecmp(k, "charset", 7))
			snprintf(q->cs, sizeof q->cs, "%.*s", (int)vl, v);
		else if (kl == 6 && !strncasecmp(k, "format", 6))
			q->flowed = vl == 6 && !strncasecmp(v, "flowed", 6);
		else if ((kl >= 8 && !strncasecmp(k, "filename", 8)) || (kl >= 4 && !strncasecmp(k, "name", 4))) {
			int part = memchr(k, '*', kl) != NULL;
			if (!part) {
				if (!star)
					po_dec(v, vl, q->name, sizeof q->name);
				continue;
			}
			if (k[kl - 1] == '*') { /* codificato: il primo pezzo comincia con codifica'lingua' */
				if (!nl) {
					char *a = memchr(v, '\'', vl), *b = a ? memchr(a + 1, '\'', v + vl - a - 1) : NULL;
					if (b) {
						star = 1 + po_latin(v);
						vl -= b + 1 - v;
						v = b + 1;
					}
				}
				vl = po_hex(v, vl);
			}
			if (!star)
				star = 1;
			if (nl + vl < sizeof nm - 1) {
				memcpy(nm + nl, v, vl);
				nl += vl;
			}
		}
	}
	if (nl) {
		const unsigned char *a = (const unsigned char *)nm, *e = a + nl;
		tx_o = q->name;
		tx_om = sizeof q->name;
		tx_ol = 0;
		tx_sp = 0;
		q->name[0] = 0;
		while (a < e)
			tx_cp(tx_utf8(&a, e, star == 2));
	}
	return p < im_end ? p + 1 : p;
}

static char *pp_body(char *p, const char *sec, int alt, int depth)
{
	char *s, t[60], u[24];
	size_t l;
	int i;

	while (*p == ' ')
		p++;
	if (*p != '(' || depth > 8)
		return im_skip(p);
	p++;
	if (*p == '(') { /* piu' parti: "(parte)(parte) sottotipo parametri..." */
		char *q = p;
		for (i = 0; i < 60 && *q == '('; i++) {
			q = im_skip(q);
			while (*q == ' ')
				q++;
		}
		if (!strncasecmp(q, "\"alternative\"", 13))
			alt = ++pp_alt;
		for (i = 1; *p == '(' && i < 60; i++) {
			snprintf(u, sizeof u, "%s%s%d", sec, sec[0] ? "." : "", i);
			p = pp_body(p, u, alt, depth + 1);
			while (*p == ' ')
				p++;
		}
	} else {
		struct po_part none, *q = pp_n < PO_PARTS ? &pp[pp_n++] : &none;
		int msg;
		memset(q, 0, sizeof *q);
		snprintf(q->sec, sizeof q->sec, "%s", sec[0] ? sec : "1");
		q->alt = alt;
		p = im_val(p, &s, &l);
		snprintf(t, sizeof t, "%.*s", (int)(l < 28 ? l : 28), s);
		p = im_val(p, &s, &l);
		snprintf(q->type, sizeof q->type, "%s/%.*s", t, (int)(l < 28 ? l : 28), s);
		for (s = q->type; *s; s++)
			*s = tolower((unsigned char)*s);
		p = pp_params(p, q);
		p = im_val(p, &s, &l);	/* identificativo */
		if (l > 2 && s[0] == '<')
			snprintf(q->cid, sizeof q->cid, "%.*s", (int)(l - 2), s + 1);
		p = im_skip(p);		/* descrizione */
		p = im_val(p, &s, &l);
		snprintf(q->enc, sizeof q->enc, "%.*s", (int)l, s);
		p = im_val(p, &s, &l);
		q->size = l ? strtoul(s, NULL, 10) : 0;
		msg = !strcmp(q->type, "message/rfc822");
		if (msg) { /* un messaggio dentro l'altro: busta, struttura, righe */
			p = im_skip(p);
			p = im_skip(p);
			p = im_skip(p);
			if (!q->name[0])
				strcpy(q->name, "messaggio.eml");
			q->att = 1;
		} else if (!strncmp(q->type, "text/", 5))
			p = im_skip(p);
		p = im_skip(p);		/* MD5 */
		while (*p == ' ')
			p++;
		if (*p == '(') {	/* disposizione: ("attachment" ("filename" "x")) */
			p = im_val(p + 1, &s, &l);
			if (l == 10 && !strncasecmp(s, "attachment", 10))
				q->att = 1;
			p = pp_params(p, q);
			if (*p == ')')
				p++;
		}
		if (strncmp(q->type, "text/", 5) && !(q->cid[0] && !strncmp(q->type, "image/", 6)))
			q->att = 1;
		if (q->cid[0] && q->name[0] && q->size > 40000 && !strncmp(q->type, "image/", 6))
			q->att = 1; /* una foto spedita dal telefono; i loghi delle firme sono piu' piccoli */
		if (q->name[0] && strcmp(q->type, "text/plain") && strcmp(q->type, "text/html") && !q->cid[0])
			q->att = 1;
		if (strcmp(q->type, "text/plain") && strcmp(q->type, "text/html") && !strncmp(q->type, "text/", 5))
			q->att = 1;
		if (q->att && !q->name[0]) {
			const char *x = strchr(q->type, '/') + 1;
			snprintf(q->name, sizeof q->name, "allegato.%s", !strcmp(x, "jpeg") ? "jpg" : !strcmp(x, "calendar") ? "ics" : !strcmp(x, "plain") ? "txt" : strlen(x) < 6 ? x : "dat");
		}
	}
	while (p < im_end && *p != ')')	/* il resto non interessa */
		p = *p == ' ' ? p + 1 : im_skip(p);
	return p < im_end ? p + 1 : p;
}

/* la parte di testo da leggere per prima (per l'anteprima), o -1 */
static int pp_text(int html)
{
	int i;
	for (i = 0; i < pp_n; i++)
		if (!pp[i].att && !strcmp(pp[i].type, html ? "text/html" : "text/plain"))
			return i;
	return html ? -1 : pp_text(1);
}
static int pp_natt(void)
{
	int i, n = 0;
	for (i = 0; i < pp_n; i++)
		n += pp[i].att != 0;
	return n;
}

/* ------------------------------------------------------------ decodifiche */
static int po_b64v(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
}
static size_t po_b64(const char *s, size_t n, char *o, unsigned *st) /* st[0]: bit in sospeso, st[1]: quanti gruppi di 6 */
{
	size_t i, l = 0;
	for (i = 0; i < n; i++) {
		int c = po_b64v((unsigned char)s[i]);
		if (c < 0)
			continue;
		st[0] = st[0] << 6 | c;
		if (++st[1] == 4) {
			o[l++] = st[0] >> 16;
			o[l++] = st[0] >> 8;
			o[l++] = st[0];
			st[0] = st[1] = 0;
		}
	}
	return l;
}
static size_t po_b64end(char *o, const unsigned *st)
{
	if (st[1] == 2) {
		o[0] = st[0] >> 4;
		return 1;
	}
	if (st[1] == 3) {
		o[0] = st[0] >> 10;
		o[1] = st[0] >> 2;
		return 2;
	}
	return 0;
}
static size_t po_qp(char *s, size_t n, int head) /* sul posto; head: nelle intestazioni "_" e' uno spazio */
{
	size_t i, o = 0;
	for (i = 0; i < n; i++) {
		if (head && s[i] == '_')
			s[o++] = ' ';
		else if (s[i] != '=')
			s[o++] = s[i];
		else if (i + 2 < n && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
			char h[3] = {s[i + 1], s[i + 2], 0};
			s[o++] = strtoul(h, NULL, 16);
			i += 2;
		} else { /* a capo finto, forse con spazi prima */
			size_t j = i + 1;
			while (j < n && (s[j] == ' ' || s[j] == '\t'))
				j++;
			if (j < n && s[j] == '\r')
				j++;
			if (j < n && s[j] == '\n')
				i = j;
			else if (j >= n)
				i = n;
			else
				s[o++] = '=';
		}
	}
	return o;
}
/* il contenuto di una parte, decodificato sul posto */
static size_t po_plainof(char *s, size_t n, const char *enc)
{
	if (!strcasecmp(enc, "base64")) {
		unsigned st[2] = {0, 0};
		size_t l = po_b64(s, n, s, st); /* qui l'uscita sta sempre dietro all'entrata */
		return l + po_b64end(s + l, st);
	}
	return !strcasecmp(enc, "quoted-printable") ? po_qp(s, n, 0) : n;
}

static void po_flush(char *b, size_t *n, int latin)
{
	const unsigned char *p = (const unsigned char *)b, *e = p + *n;
	while (p < e)
		tx_cp(tx_utf8(&p, e, latin));
	*n = 0;
}

/* Un'intestazione in chiaro: "=?utf-8?B?...?=" (RFC 2047), su una riga e coi soli caratteri che l'iPad sa scrivere. */
static void po_dec(const char *s, size_t n, char *o, size_t om)
{
	static char b[3000];
	size_t bn = 0, i = 0;
	int lat = 0, was = 0;	/* was: subito prima c'era una parola codificata */

	tx_o = o;
	tx_om = om;
	tx_ol = 0;
	tx_sp = 0;
	o[0] = 0;
	while (i < n) {
		if (s[i] == '=' && i + 1 < n && s[i + 1] == '?') {
			const char *cs = s + i + 2, *e = s + n, *q = memchr(cs, '?', e - cs), *t, *z;
			if (q && q + 2 < e && q[2] == '?') {
				t = q + 3;
				for (z = t; z + 1 < e && !(z[0] == '?' && z[1] == '='); z++)
					;
				if (z + 1 < e) {
					char c[24];
					int l, enc = toupper((unsigned char)q[1]);
					size_t k = z - t;
					snprintf(c, sizeof c, "%.*s", (int)(q - cs), cs);
					l = po_latin(c);
					if (l != lat || bn + k > sizeof b - 8)
						po_flush(b, &bn, lat);
					lat = l;
					if (k < sizeof b - bn) {
						if (enc == 'B') {
							unsigned st[2] = {0, 0};
							bn += po_b64(t, k, b + bn, st);
							bn += po_b64end(b + bn, st);
						} else {
							memcpy(b + bn, t, k);
							bn += po_qp(b + bn, k, 1);
						}
					}
					i = z + 2 - s;
					was = 1;
					continue;
				}
			}
		}
		if (was) { /* lo spazio fra due parole codificate non conta */
			size_t j = i;
			while (j < n && isspace((unsigned char)s[j]))
				j++;
			if (j > i && j + 1 < n && s[j] == '=' && s[j + 1] == '?') {
				i = j;
				was = 0;
				continue;
			}
			po_flush(b, &bn, lat);
			was = 0;
		}
		if (lat || bn > sizeof b - 8) {
			po_flush(b, &bn, lat);
			lat = 0;
		}
		b[bn++] = s[i++];
	}
	po_flush(b, &bn, lat);
}

/* il valore di un'intestazione dentro un blocco (con le righe che continuano), o NULL */
static const char *po_head(const char *h, size_t n, const char *name, size_t *len)
{
	const char *p = h, *e = h + n, *q;
	size_t l = strlen(name);

	while (p < e) {
		q = p;
		do {
			q = memchr(q, '\n', e - q);
			q = q ? q + 1 : e;
		} while (q < e && (*q == ' ' || *q == '\t'));
		if ((size_t)(q - p) > l && p[l] == ':' && !strncasecmp(p, name, l)) {
			for (p += l + 1; p < q && isspace((unsigned char)*p); p++)
				;
			while (q > p && isspace((unsigned char)q[-1]))
				q--;
			*len = q - p;
			return p;
		}
		p = q;
	}
	return NULL;
}

/* Il prossimo indirizzo di un elenco: nome (in chiaro, puo' mancare) e indirizzo. Torna dove continuare, NULL alla fine. */
static const char *po_addr(const char *p, const char *e, char *name, size_t nn, char *addr, size_t an)
{
	const char *a, *lt = NULL, *gt = NULL, *c0 = NULL, *c1 = NULL;
	int q = 0, d = 0;

	name[0] = addr[0] = 0;
	while (p < e && (isspace((unsigned char)*p) || *p == ',' || *p == ';'))
		p++;
	if (p >= e)
		return NULL;
	for (a = p; p < e; p++) {
		if (*p == '\\' && q)
			p++;
		else if (*p == '"')
			q = !q;
		else if (q)
			continue;
		else if (*p == '(') {
			if (!d++)
				c0 = p + 1;
		} else if (*p == ')') {
			if (d && !--d)
				c1 = p;
		} else if (d)
			continue;
		else if (*p == '<')
			lt = p;
		else if (*p == '>')
			gt = p;
		else if ((*p == ',' || *p == ';') && !(lt && !gt))
			break;
	}
	if (lt && (!gt || gt < lt))
		gt = p;
	if (lt) {
		const char *s = a, *z = lt;
		char t[400];
		size_t l = 0;
		while (s < z && isspace((unsigned char)*s))
			s++;
		while (z > s && isspace((unsigned char)z[-1]))
			z--;
		for (; s < z && l < sizeof t - 1; s++) /* senza virgolette */
			if (*s == '\\' && s + 1 < z)
				t[l++] = *++s;
			else if (*s != '"')
				t[l++] = *s;
		po_dec(t, l, name, nn);
		a = lt + 1;
	} else {
		gt = c0 && c0 > a ? c0 - 1 : p;
		if (c0 && c1)
			po_dec(c0, c1 - c0, name, nn);
	}
	while (a < gt && isspace((unsigned char)*a))
		a++;
	while (gt > a && isspace((unsigned char)gt[-1]))
		gt--;
	snprintf(addr, an, "%.*s", (int)(gt - a), a);
	for (p = p < e ? p + 1 : e, d = 0; addr[d]; d++)
		if ((unsigned char)addr[d] <= ' ')
			addr[d] = '_';
	return p;
}

/* "26-Dec-2026 10:11:12 +0100" -> i secondi dell'ora italiana, come li conta l'interfaccia */
static long po_when(const char *s, size_t n)
{
	static const char mm[] = "janfebmaraprmayjunjulaugsepoctnovdec";
	char b[48], m[4], z[8] = "+0000";
	int d, y, h = 0, i = 0, c = 0, k, tz;
	struct tm t = {0};
	time_t u;

	snprintf(b, sizeof b, "%.*s", (int)n, s);
	if (sscanf(b, " %d-%3s-%d %d:%d:%d %7s", &d, m, &y, &h, &i, &c, z) < 6)
		return 0;
	for (k = 0; k < 3; k++)
		m[k] = tolower((unsigned char)m[k]);
	for (k = 0; k < 12 && strncmp(mm + 3 * k, m, 3); k++)
		;
	t.tm_year = y - 1900;
	t.tm_mon = k % 12;
	t.tm_mday = d;
	t.tm_hour = h;
	t.tm_min = i;
	t.tm_sec = c;
	tz = ((z[1] - '0') * 10 + z[2] - '0') * 3600 + ((z[3] - '0') * 10 + z[4] - '0') * 60;
	u = timegm(&t) - (z[0] == '-' ? -tz : tz);
	return u + (tx_dst(u) ? 7200 : 3600);
}

/* ------------------------------------------------------------ dal messaggio al testo da leggere */
static int po_q;	/* quante citazioni una dentro l'altra */

static void po_brk(int k) /* almeno k a capo in fondo (al massimo una riga vuota) */
{
	int h = 0;
	tx_sp = 0;
	while (tx_ol && tx_o[tx_ol - 1] == ' ')
		tx_ol--;
	if (!tx_ol)
		return;
	while (h < 2 && (size_t)h < tx_ol && tx_o[tx_ol - 1 - h] == '\n')
		h++;
	for (; h < k && tx_ol < tx_om - 1; h++)
		tx_o[tx_ol++] = '\n';
	tx_o[tx_ol] = 0;
}
static int po_bol(void)
{
	return !tx_ol || tx_o[tx_ol - 1] == '\n';
}
static void po_mark(int q)
{
	for (; q > 0; q--)
		tx_raw(q > 1 ? ">" : "> ");
	tx_sp = 0;
}

static void po_run(const char *s, const char *e, int latin) /* il testo fra due marcatori */
{
	const char *p = s;
	while (p < e && isspace((unsigned char)*p))
		p++;
	if (p == e) {
		if (e > s && !po_bol())
			tx_sp = 1;
		return;
	}
	if (po_bol() && po_q)
		po_mark(po_q < 3 ? po_q : 3);
	else if (p > s)
		tx_sp = 1;
	tx_text(p, e, latin);
}

/* salta l'elemento "name" aperto subito prima di s, coi suoi annidati */
static const char *po_past(const char *s, const char *e, const char *name)
{
	size_t l = strlen(name);
	int d = 1;
	while (s < e && (s = memchr(s, '<', e - s)) != NULL) {
		const char *t = s + 1;
		int c = t < e && *t == '/';
		t += c;
		if ((size_t)(e - t) > l && !strncasecmp(t, name, l) && !isalnum((unsigned char)t[l])) {
			d += c ? -1 : 1;
			if (!d) {
				s = memchr(t, '>', e - t);
				return s ? s + 1 : e;
			}
		}
		s++;
	}
	return e;
}

static int po_hidden(const char *a, const char *e) /* nel marcatore c'e' "display:none" */
{
	const char *p = memmem(a, e - a, "display", 7);
	if (!p)
		return 0;
	for (p += 7; p < e && (*p == ' ' || *p == ':'); p++)
		;
	return e - p >= 4 && !strncasecmp(p, "none", 4);
}

static void po_html(const char *s, const char *e, int latin)
{
	static const char *const drop[] = {"style", "script", "title", "head", "noscript", "select", "textarea", "svg"};
	static const char *const two[] = {"p", "h1", "h2", "h3", "h4", "h5", "h6", "blockquote", "ul", "ol", "hr", "pre", "dl"};
	static const char *const one[] = {"div", "tr", "table", "tbody", "center", "section", "article", "header", "footer", "address", "li", "dt", "dd", "body", "form"};
	int num[8] = {0}, lev = 0;
	size_t i;

	po_q = 0;
	while (s < e) {
		const char *t = memchr(s, '<', e - s), *a, *gt;
		char name[14];
		int n = 0, close;
		if (!t)
			t = e;
		if (t > s)
			po_run(s, t, latin);
		if (t >= e)
			break;
		if (e - t > 4 && !memcmp(t, "<!--", 4)) {
			const char *z = memmem(t + 4, e - t - 4, "-->", 3);
			s = z ? z + 3 : e;
			continue;
		}
		a = t + 1;
		close = a < e && *a == '/';
		a += close;
		if (a >= e || (!isalpha((unsigned char)*a) && *a != '!' && *a != '?')) { /* un "<" qualsiasi */
			tx_raw("<");
			s = t + 1;
			continue;
		}
		while (a < e && n < 12 && isalnum((unsigned char)*a))
			name[n++] = tolower((unsigned char)*a++);
		name[n] = 0;
		for (gt = a; gt < e && *gt != '>'; gt++) /* le virgolette possono contenere ">" */
			if (*gt == '"' || *gt == '\'') {
				const char *z = memchr(gt + 1, *gt, e - gt - 1);
				if (z && z - gt < 4000)
					gt = z;
			}
		s = gt < e ? gt + 1 : e;
		if (!close) {
			for (i = 0; i < sizeof drop / sizeof drop[0] && strcmp(name, drop[i]); i++)
				;
			if (i < sizeof drop / sizeof drop[0] && gt[-1] != '/') {
				s = po_past(s, e, name);
				continue;
			}
			if ((!strcmp(name, "div") || !strcmp(name, "span") || !strcmp(name, "p") || !strcmp(name, "td") || !strcmp(name, "tr") || !strcmp(name, "table") || !strcmp(name, "font")) && po_hidden(a, gt)) {
				s = po_past(s, e, name);
				continue;
			}
		}
		if (!strcmp(name, "br")) {
			if (tx_ol && !(tx_ol > 1 && tx_o[tx_ol - 1] == '\n' && tx_o[tx_ol - 2] == '\n'))
				tx_nl();
			continue;
		}
		if (!strcmp(name, "td") || !strcmp(name, "th")) {
			if (!po_bol())
				tx_sp = 1;
			continue;
		}
		if (!strcmp(name, "blockquote")) {
			po_brk(2);
			po_q += close ? (po_q ? -1 : 0) : 1;
			continue;
		}
		if (!strcmp(name, "ul") || !strcmp(name, "ol")) {
			po_brk(lev ? 1 : 2);
			if (close)
				lev -= lev > 0;
			else if (lev < 7)
				num[++lev] = name[0] == 'o' ? 1 : 0;
			continue;
		}
		for (i = 0; i < sizeof two / sizeof two[0] && strcmp(name, two[i]); i++)
			;
		if (i < sizeof two / sizeof two[0]) {
			po_brk(2);
			continue;
		}
		for (i = 0; i < sizeof one / sizeof one[0] && strcmp(name, one[i]); i++)
			;
		if (i < sizeof one / sizeof one[0]) {
			po_brk(1);
			if (!strcmp(name, "li") && !close) {
				char b[16];
				if (po_q)
					po_mark(po_q < 3 ? po_q : 3);
				if (num[lev])
					snprintf(b, sizeof b, "%d. ", num[lev]++);
				else
					strcpy(b, "\xe2\x80\xa2 ");
				tx_raw(b);
				tx_sp = 0;
			}
		}
	}
	po_q = 0;
}

static int po_len(const char *s, const char *e, int latin) /* caratteri */
{
	int n = 0;
	for (; s < e; s++)
		n += latin || (*s & 0xc0) != 0x80;
	return n;
}
static const char *po_unq(const char *s, const char *e, int *q) /* toglie i ">" in testa e li conta */
{
	*q = 0;
	while (s < e && (*s == '>' || (*s == ' ' && s + 1 < e && s[1] == '>'))) {
		*q += *s == '>';
		s++;
	}
	while (*q && s < e && *s == ' ')
		s++;
	return s;
}

/* Testo semplice: le righe spezzate a 70-78 caratteri tornano capoversi. */
static void po_plain(const char *s, const char *e, int latin, int flowed)
{
	const char *p, *q, *z;
	int max = 0, wide = 0, join = 0, pq = -1;

	for (p = s; p < e; p = q + 1) { /* la riga piu' lunga: a che larghezza sono state spezzate */
		int n;
		q = memchr(p, '\n', e - p);
		if (!q)
			q = e;
		z = q > p && q[-1] == '\r' ? q - 1 : q;
		n = po_len(p, z, latin);
		if (n > 100)
			wide += memchr(p, ' ', z - p) != NULL; /* un indirizzo lungo non conta */
		else if (n > max)
			max = n;
	}
	if (wide || max < 56)
		max = 9999;
	for (p = s; p < e; p = q + 1) {
		const char *t, *nx, *ne;
		int d, nd, len, soft;
		q = memchr(p, '\n', e - p);
		if (!q)
			q = e;
		z = q > p && q[-1] == '\r' ? q - 1 : q;
		soft = flowed && z > p && z[-1] == ' ' && !(z - p == 3 && !memcmp(p, "-- ", 3));
		len = po_len(p, z, latin);
		t = po_unq(p, z, &d);
		while (z > t && (z[-1] == ' ' || z[-1] == '\t'))
			z--;
		if (z == t) {
			po_brk(2);
			join = 0;
			pq = -1;
			continue;
		}
		if (join && d == pq)
			tx_sp = 1;
		else {
			po_brk(1);
			if (d)
				po_mark(d < 3 ? d : 3);
		}
		{
			const unsigned char *u = (const unsigned char *)t, *v = (const unsigned char *)z;
			while (u < v)
				tx_cp(tx_utf8(&u, v, latin));
		}
		pq = d;
		join = 0;
		if (q >= e)
			break;
		nx = q + 1;
		ne = memchr(nx, '\n', e - nx);
		if (!ne)
			ne = e;
		if (ne > nx && ne[-1] == '\r')
			ne--;
		nx = po_unq(nx, ne, &nd);
		if (nd != d || nx == ne || isspace((unsigned char)*nx) || strchr("-*#_=+", *nx) || (isdigit((unsigned char)*nx) && ne - nx > 1 && (nx[1] == '.' || nx[1] == ')')))
			continue; /* capoverso nuovo, elenco, firma */
		if (soft)
			join = 1;
		else if (max < 9999) {
			const char *w = nx;
			while (w < ne && *w != ' ')
				w++;
			join = len + 1 + po_len(nx, w, latin) > max; /* la parola dopo non ci stava */
		}
	}
	po_brk(1);
}

/* quanta parte del testo e' fatta di indirizzi (i messaggi pubblicitari): su 100 */
static int po_urls(const char *s, const char *e)
{
	const char *p = s;
	size_t n = 0;
	while (p < e && (p = memmem(p, e - p, "http", 4)) != NULL) {
		const char *a = p;
		while (p < e && (unsigned char)*p > ' ')
			p++;
		n += p - a;
	}
	return e > s ? n * 100 / (e - s) : 0;
}

/* ------------------------------------------------------------ cartelle */
static struct { char raw[160], kind; } po_f[PO_FOLD]; /* kind: I arrivo, S inviata, D bozze, T cestino, J indesiderata, A archivio, '-' altro */
static int po_fn;

static void po_utf7(const char *s, char *o, size_t om) /* il nome in chiaro: "Posta &- c&API-" */
{
	tx_o = o;
	tx_om = om;
	tx_ol = 0;
	tx_sp = 0;
	o[0] = 0;
	while (*s) {
		const char *z;
		if (*s != '&' || !(z = strchr(s, '-'))) {
			tx_cp((unsigned char)*s++);
			continue;
		}
		if (z == s + 1)
			tx_cp('&');
		else {
			unsigned v = 0, k = 0, hi = 0;
			for (s++; s < z; s++) {
				int c = *s == ',' ? 63 : po_b64v((unsigned char)*s);
				if (c < 0)
					continue;
				v = v << 6 | c;
				k += 6;
				if (k >= 16) {
					unsigned u = v >> (k - 16) & 0xffff;
					k -= 16;
					if (u >= 0xd800 && u < 0xdc00)
						hi = u;
					else if (u >= 0xdc00 && u < 0xe000)
						tx_cp(0x10000 + ((hi - 0xd800) << 10) + (u - 0xdc00));
					else
						tx_cp(u);
				}
			}
		}
		s = z + 1;
	}
}

static int po_kindof(const char *name) /* dal nome, se il server non lo dice */
{
	static const struct { char k; const char *n; } t[] = {
		{'S', "sent"}, {'S', "sent items"}, {'S', "sent messages"}, {'S', "sent mail"}, {'S', "posta inviata"}, {'S', "inviata"}, {'S', "inviati"}, {'S', "outbox"},
		{'D', "drafts"}, {'D', "draft"}, {'D', "bozze"}, {'T', "trash"}, {'T', "cestino"}, {'T', "deleted items"}, {'T', "deleted messages"}, {'T', "deleted"}, {'T', "posta eliminata"},
		{'J', "spam"}, {'J', "junk"}, {'J', "junk e-mail"}, {'J', "junk email"}, {'J', "bulk"}, {'J', "bulk mail"}, {'J', "indesiderata"}, {'J', "posta indesiderata"}, {'A', "archive"}, {'A', "archivio"}};
	const char *b = strrchr(name, '/'), *d = strrchr(name, '.');
	size_t i;
	if (!b || (d && d > b))
		b = d;
	b = b ? b + 1 : name;
	for (i = 0; i < sizeof t / sizeof t[0]; i++)
		if (!strcasecmp(b, t[i].n))
			return t[i].k;
	return '-';
}

static void po_onlist(char *r, size_t n)
{
	static const struct { char k; const char *f; } t[] = {{'S', "\\Sent"}, {'D', "\\Drafts"}, {'T', "\\Trash"}, {'J', "\\Junk"}, {'A', "\\Archive"}, {'*', "\\All"}, {'*', "\\Flagged"}, {'*', "\\Important"}};
	char *fl, *p, *s, c;
	size_t l, i;
	int k = 0;

	if (strncasecmp(r, "LIST ", 5) || po_fn >= PO_FOLD)
		return;
	fl = r + 5;
	p = im_skip(fl);
	c = *p;
	*p = 0;
	if (strcasestr(fl, "\\Noselect") || strcasestr(fl, "\\NonExistent"))
		return;
	for (i = 0; i < sizeof t / sizeof t[0]; i++)
		if (strcasestr(fl, t[i].f))
			k = t[i].k;
	*p = c;
	p = im_skip(p); /* il separatore */
	p = im_val(p, &s, &l);
	if (!l || l >= sizeof po_f[0].raw || k == '*')
		return; /* "Tutti i messaggi" e simili: doppioni */
	(void)n;
	if (l == 5 && !strncasecmp(s, "INBOX", 5))
		return; /* c'e' gia', per prima */
	memcpy(po_f[po_fn].raw, s, l);
	po_f[po_fn].raw[l] = 0;
	po_f[po_fn].kind = k ? k : '-';
	po_fn++;
}

static char po_lab[PO_FOLD][60]; /* i nomi come li conosce l'interfaccia */
static int po_folders(void) /* l'elenco, con le cartelle di tutti prima delle altre */
{
	static const char ord[] = "ISDTJA-";
	static const char *const lab[] = {"In arrivo", "Inviata", "Bozze", "Cestino", "Indesiderata", "Archivio"};
	static struct { char raw[160], kind; } o[PO_FOLD];
	char path[300], b[200], seen[8] = "";
	FILE *f;
	int i, j, n = 0, any = 0, r;

	strcpy(po_f[0].raw, "INBOX");
	po_f[0].kind = 'I';
	po_fn = 1;
	r = im_cmd(po_onlist, "LIST \"\" \"*\"");
	if (r)
		return r;
	for (i = 1; i < po_fn; i++)
		any |= po_f[i].kind != '-';
	for (i = 1; !any && i < po_fn; i++) { /* il server non dice a che servono: si guarda il nome, una per tipo */
		int k = po_kindof(po_f[i].raw);
		if (k != '-' && !strchr(seen, k)) {
			po_f[i].kind = k;
			seen[strlen(seen) + 1] = 0;
			seen[strlen(seen)] = k;
		}
	}
	for (j = 0; ord[j]; j++)
		for (i = 0; i < po_fn; i++)
			if (po_f[i].kind == ord[j])
				memcpy(&o[n++], &po_f[i], sizeof o[0]);
	memcpy(po_f, o, n * sizeof o[0]);
	po_fn = n;
	po_path(path, sizeof path, "cartelle");
	f = po_open(path);
	if (f == NULL)
		return 1;
	for (i = 0; i < po_fn; i++) {
		const char *q = strchr(ord, po_f[i].kind), *s;
		po_utf7(po_f[i].raw, b, sizeof b);
		s = b;
		if (!strncasecmp(s, "INBOX.", 6) || !strncasecmp(s, "INBOX/", 6))
			s += 6;
		if (!strncmp(s, "[Gmail]/", 8))
			s += 8;
		s = q - ord < 6 ? lab[q - ord] : s;
		snprintf(po_lab[i], sizeof po_lab[0], "%s", s);
		fprintf(f, "%c\t%s\n", po_f[i].kind, s);
	}
	return po_close(f, path) ? 1 : 0;
}

static int po_kind(int k) /* la cartella di quel tipo, o -1 */
{
	int i;
	for (i = 0; i < po_fn; i++)
		if (po_f[i].kind == k)
			return i;
	return -1;
}

static unsigned long po_exists, po_next;
static void po_onselect(char *r, size_t n)
{
	char *p;
	unsigned long v = strtoul(r, &p, 10);
	(void)n;
	if (p > r && !strncasecmp(p, " EXISTS", 7))
		po_exists = v;
	if ((p = strcasestr(r, "[UIDNEXT ")) != NULL)
		po_next = strtoul(p + 9, NULL, 10);
}
static int po_select(int k)
{
	char q[340];
	int r;
	if (k < 0 || (k && k >= po_fn)) {
		po_why("Questa cartella non c'è più");
		return 1;
	}
	im_quote(q, sizeof q, k ? po_f[k].raw : "INBOX");
	po_exists = 0;
	im_sel = -1;
	r = im_cmd(po_onselect, "SELECT %s", q);
	if (!r)
		im_sel = k;
	else if (r > 0)
		po_why("Questa cartella non si apre");
	return r;
}

/* ------------------------------------------------------------ l'elenco dei messaggi */
static struct po_msg {
	unsigned long uid, size;
	long at;
	char from[80], addr[100], subj[160], prev[170];
	char sec[24], enc[20], fl, att, got, pv, html, latin;	/* fl: 1 letto, 2 risposto, 4 segnato, 8 eliminato; got: intestazioni; pv: anteprima (1 chiesta) */
} po_m[PO_LIST], po_o[PO_LIST];
static int po_mn, po_on, po_cur, po_srch, po_want = 50;	/* po_cur: la cartella elencata */

static int po_flags(char *p) /* "(\Seen \Answered)" */
{
	char *e = im_skip(p), c = *e;
	int f;
	*e = 0;
	f = (strcasestr(p, "\\Seen") ? 1 : 0) | (strcasestr(p, "\\Answered") ? 2 : 0) | (strcasestr(p, "\\Flagged") ? 4 : 0) | (strcasestr(p, "\\Deleted") ? 8 : 0);
	*e = c;
	return f;
}

static struct po_msg *po_find(unsigned long uid)
{
	int i;
	for (i = 0; i < po_mn; i++)
		if (po_m[i].uid == uid)
			return po_m + i;
	return NULL;
}

/* "12 FETCH (UID 5 FLAGS (...) BODY[...] {n}...)": chiama fn per ogni voce, col valore non ancora toccato */
static void po_items(char *r, void (*fn)(const char *k, char *v))
{
	char *p = strcasestr(r, "FETCH ("), key[80];
	size_t l;

	if (!p || p - r > 14)
		return;
	for (p += 7; p < im_end && *p != ')';) {
		char *a = p;
		while (p < im_end && *p != ' ' && *p != '[')
			p++;
		if (*p == '[') {
			while (p < im_end && *p != ']')
				p++;
			while (p < im_end && *p != ' ')
				p++;
		}
		l = p - a < (long)sizeof key - 1 ? p - a : (long)sizeof key - 1;
		memcpy(key, a, l);
		key[l] = 0;
		while (*p == ' ')
			p++;
		a = p;
		p = im_skip(p);
		fn(key, a);
		while (p < im_end && *p == ' ')
			p++;
	}
}

static unsigned long po_iuid;
static void po_iduid(const char *k, char *v)
{
	if (!strcasecmp(k, "UID"))
		po_iuid = strtoul(v, NULL, 10);
}
static struct po_msg *po_who; /* il messaggio di cui si stanno leggendo le voci */

static int po_if;
static void po_it1(const char *k, char *v)
{
	if (!strcasecmp(k, "FLAGS"))
		po_if = po_flags(v);
}
static void po_onuids(char *r, size_t n) /* primo giro: quali sono e se sono letti */
{
	int i;
	(void)n;
	po_iuid = 0;
	po_if = 0;
	po_items(r, po_iduid);
	po_items(r, po_it1);
	if (!po_iuid || (po_if & 8) || po_mn >= PO_LIST || po_find(po_iuid))
		return;
	for (i = 0; i < po_on && po_o[i].uid != po_iuid; i++)
		;
	if (i < po_on)
		po_m[po_mn] = po_o[i];
	else
		memset(&po_m[po_mn], 0, sizeof po_m[0]);
	po_m[po_mn].uid = po_iuid;
	po_m[po_mn++].fl = po_if;
}

static void po_it2(const char *k, char *v)
{
	struct po_msg *m = po_who;
	char *s;
	size_t l;

	if (!strcasecmp(k, "RFC822.SIZE"))
		m->size = strtoul(v, NULL, 10);
	else if (!strcasecmp(k, "INTERNALDATE")) {
		im_val(v, &s, &l);
		m->at = po_when(s, l);
	} else if (!strcasecmp(k, "BODYSTRUCTURE")) {
		int t;
		pp_n = pp_alt = 0;
		pp_uid = m->uid;
		pp_body(v, "", 0, 0);
		m->att = pp_natt() > 0;
		t = pp_text(0);
		if (t >= 0) {
			strcpy(m->sec, pp[t].sec);
			strcpy(m->enc, pp[t].enc);
			m->html = !strcmp(pp[t].type, "text/html");
			m->latin = po_latin(pp[t].cs);
		} else
			m->pv = 2; /* niente testo, niente anteprima */
	} else if (!strncasecmp(k, "BODY[HEADER", 11)) {
		const char *h, *w = po_srch || po_cur < 0 || po_cur >= po_fn || po_f[po_cur].kind != 'S' ? "From" : "To"; /* nella posta inviata conta a chi */
		im_val(v, &s, &l);
		m->from[0] = m->addr[0] = m->subj[0] = 0;
		if ((h = po_head(s, l, w, &l)) != NULL)
			po_addr(h, h + l, m->from, sizeof m->from, m->addr, sizeof m->addr);
		if (!m->from[0])
			snprintf(m->from, sizeof m->from, "%s", m->addr);
		im_val(v, &s, &l);
		if ((h = po_head(s, l, "Subject", &l)) != NULL)
			po_dec(h, l, m->subj, sizeof m->subj);
		m->got = 1;
	} else if (!strncasecmp(k, "BODY[", 5)) { /* l'inizio del testo */
		static char t[8192];
		size_t n, i;
		im_val(v, &s, &l);
		n = po_plainof(s, l, m->enc);
		tx_o = t;
		tx_om = sizeof t;
		tx_ol = 0;
		tx_sp = 0;
		t[0] = 0;
		if (m->html)
			po_html(s, s + n, m->latin);
		else
			po_plain(s, s + n, m->latin, 0);
		for (i = n = 0; t[i] && n < sizeof m->prev - 4; i++) { /* su una riga, senza citazioni */
			if (t[i] == '>' && (!i || t[i - 1] == '\n')) {
				while (t[i] && t[i] != '\n')
					i++;
				if (!t[i])
					break;
			}
			if (t[i] != '\n')
				m->prev[n++] = t[i];
			else if (n && m->prev[n - 1] != ' ')
				m->prev[n++] = ' ';
		}
		while (n && (m->prev[n - 1] & 0xc0) == 0x80)
			n--; /* mai un carattere a meta' */
		if (n && (m->prev[n - 1] & 0xc0) == 0xc0)
			n--;
		m->prev[n] = 0;
		m->pv = 2;
	}
}
static void po_oninfo(char *r, size_t n)
{
	(void)n;
	po_iuid = 0;
	po_items(r, po_iduid);
	po_who = po_find(po_iuid);
	if (po_who)
		po_items(r, po_it2);
}

/* gli uid dei messaggi scelti, "12:15,18": sono in ordine e fra due vicini non ce ne sono altri */
static int po_set(char *o, size_t n, int (*want)(struct po_msg *m, const char *sec), const char *sec)
{
	size_t l = 0;
	int i, j;
	o[0] = 0;
	for (i = 0; i < po_mn; i = j) {
		j = i + 1;
		if (!want(po_m + i, sec))
			continue;
		while (!po_srch && j < po_mn && want(po_m + j, sec))
			j++;
		if (l + 24 > n)
			break;
		l += snprintf(o + l, n - l, "%s%lu", l ? "," : "", po_m[i].uid);
		if (j > i + 1)
			l += snprintf(o + l, n - l, ":%lu", po_m[j - 1].uid);
	}
	return l > 0;
}
static int po_wantinfo(struct po_msg *m, const char *sec)
{
	(void)sec;
	return !m->got;
}
static int po_wantprev(struct po_msg *m, const char *sec)
{
	return !m->pv && !strcmp(m->sec, sec + 1) && m->html == *sec - '0';
}

static int po_write(void) /* l'elenco per l'interfaccia, dal piu' recente */
{
	char path[300];
	FILE *f;
	int i;

	if (po_srch)
		po_path(path, sizeof path, "listas");
	else
		po_path(path, sizeof path, "lista%d", po_cur);
	f = po_open(path);
	if (f == NULL)
		return 1;
	fprintf(f, "OK\t%lu\n", po_exists);
	for (i = po_mn - 1; i >= 0; i--) {
		struct po_msg *m = po_m + i;
		fprintf(f, "%lu\t%s%s%s%s\t%ld\t%s\t%s\t%s\t%s\n", m->uid, m->fl & 1 ? "" : "N", m->fl & 2 ? "R" : "", m->fl & 4 ? "S" : "", m->att ? "A" : "", m->at, m->from, m->addr, m->subj, m->prev);
	}
	if (po_close(f, path))
		return 1;
	if (po_srch)
		po_say("l s");
	else
		po_say("l %d", po_cur);
	return 0;
}

static void po_sweep(void) /* i testi dei messaggi che non sono piu' nell'elenco */
{
	DIR *d = opendir(po_dir);
	struct dirent *e;
	char p[400];
	int k;
	unsigned long u;
	if (!d)
		return;
	while ((e = readdir(d)) != NULL)
		if (sscanf(e->d_name, "m%d-%lu", &k, &u) == 2 && k == po_cur && !po_find(u)) {
			po_path(p, sizeof p, "%s", e->d_name);
			unlink(p);
		}
	closedir(d);
}

static int po_fill(void) /* intestazioni e anteprime che mancano */
{
	static char set[5000];
	int i, r, k;

	if (po_set(set, sizeof set, po_wantinfo, NULL) && (r = im_cmd(po_oninfo, "UID FETCH %s (UID INTERNALDATE RFC822.SIZE BODYSTRUCTURE BODY.PEEK[HEADER.FIELDS (FROM TO SUBJECT)])", set)) != 0)
		return r;
	if (po_write())
		return 1;
	for (i = po_mn - 1, k = 0; i >= 0 && k < 12; i--) { /* le parti di testo hanno pochi numeri diversi: "1", "1.1", "2"... */
		char sec[28];
		if (po_m[i].pv || !po_m[i].sec[0])
			continue;
		snprintf(sec, sizeof sec, "%d%s", po_m[i].html, po_m[i].sec);
		po_set(set, sizeof set, po_wantprev, sec);
		r = im_cmd(po_oninfo, "UID FETCH %s (UID BODY.PEEK[%s]<0.%d>)", set, sec + 1, sec[0] == '1' ? 6000 : 1200);
		if (r)
			return r;
		for (r = 0; r < po_mn; r++)
			if (po_wantprev(po_m + r, sec))
				po_m[r].pv = 2; /* non e' arrivata: non si richiede */
		k++;
	}
	return k ? po_write() : 0;
}

static int po_list(int k, int count)
{
	int r = po_select(k);
	if (r)
		return r;
	if (po_srch || k != po_cur)
		po_mn = 0;
	po_srch = 0;
	po_cur = k;
	po_want = count;
	memcpy(po_o, po_m, po_mn * sizeof po_m[0]);
	po_on = po_mn;
	po_mn = 0;
	if (po_exists && (r = im_cmd(po_onuids, "FETCH %lu:%lu (UID FLAGS)", po_exists > (unsigned long)count ? po_exists - count + 1 : 1, po_exists)) != 0)
		return r;
	r = po_fill();
	if (!r)
		po_sweep();
	return r;
}

static unsigned long po_hit[PO_LIST];
static int po_hn;
static void po_onsearch(char *r, size_t n)
{
	(void)n;
	if (strncasecmp(r, "SEARCH", 6))
		return;
	for (r += 6; *r;) {
		unsigned long u = strtoul(r, &r, 10);
		if (!u)
			break;
		if (po_hn == PO_LIST) {
			memmove(po_hit, po_hit + 1, (PO_LIST - 1) * sizeof po_hit[0]);
			po_hn--;
		}
		po_hit[po_hn++] = u;
	}
}
static int po_search(const char *what)
{
	static char set[4000];
	size_t l = 0;
	int r, i;

	if (im_sel != po_cur && (r = po_select(po_cur)) != 0)
		return r;
	po_hn = 0;
	r = im_data(po_onsearch, "UID SEARCH CHARSET UTF-8 TEXT", what, strlen(what), "");
	if (r > 0) /* chi non conosce CHARSET */
		r = im_data(po_onsearch, "UID SEARCH TEXT", what, strlen(what), "");
	if (r)
		return r;
	memcpy(po_o, po_m, po_mn * sizeof po_m[0]);
	po_on = po_mn;
	po_mn = 0;
	po_srch = 1;
	for (i = po_hn > 60 ? po_hn - 60 : 0; i < po_hn; i++)
		l += snprintf(set + l, sizeof set - l, "%s%lu", l ? "," : "", po_hit[i]);
	if (l && (r = im_cmd(po_onuids, "UID FETCH %s (UID FLAGS)", set)) != 0)
		return r;
	return po_fill();
}

/* ------------------------------------------------------------ un messaggio */
static char *po_got[4]; /* le parti chieste, decodificate */
static size_t po_gl[4];
static int po_gi[4], po_gn;
static char po_h[16384];
static size_t po_hl;

static void po_it3(const char *k, char *v)
{
	char *s;
	size_t l;
	int i;

	if (!strcasecmp(k, "BODYSTRUCTURE")) {
		pp_n = pp_alt = 0;
		pp_uid = po_iuid;
		pp_body(v, "", 0, 0);
	} else if (!strncasecmp(k, "BODY[HEADER", 11)) {
		im_val(v, &s, &l);
		po_hl = l < sizeof po_h - 1 ? l : sizeof po_h - 1;
		memcpy(po_h, s, po_hl);
		po_h[po_hl] = 0;
	} else if (!strncasecmp(k, "BODY[", 5))
		for (i = 0; i < po_gn; i++) {
			const char *sec = pp[po_gi[i]].sec;
			if (strncmp(k + 5, sec, strlen(sec)) || k[5 + strlen(sec)] != ']' || po_got[i])
				continue;
			im_val(v, &s, &l);
			po_got[i] = malloc(l + 4);
			if (po_got[i]) {
				memcpy(po_got[i], s, l);
				po_gl[i] = po_plainof(po_got[i], l, pp[po_gi[i]].enc);
				po_got[i][po_gl[i]] = 0;
			}
			break;
		}
}
static void po_onmsg(char *r, size_t n)
{
	(void)n;
	po_iuid = 0;
	po_items(r, po_iduid);
	if (po_iuid)
		po_items(r, po_it3);
}
static void po_free(void)
{
	while (po_gn) {
		free(po_got[--po_gn]);
		po_got[po_gn] = NULL;
	}
}

static int po_struct(unsigned long uid) /* intestazioni e struttura del messaggio uid */
{
	int r;
	if (im_sel != po_cur && (r = po_select(po_cur)) != 0)
		return r;
	pp_uid = 0;
	po_hl = 0;
	r = im_cmd(po_onmsg, "UID FETCH %lu (UID INTERNALDATE BODYSTRUCTURE BODY.PEEK[HEADER.FIELDS (FROM TO CC REPLY-TO SUBJECT MESSAGE-ID REFERENCES)])", uid);
	if (!r && pp_uid != uid) {
		po_why("Il messaggio non c'è più");
		return 1;
	}
	return r;
}
static int po_get(unsigned long uid, unsigned long max) /* le parti in po_gi */
{
	char q[400];
	size_t l = 0;
	int i;
	for (i = 0; i < po_gn; i++)
		l += snprintf(q + l, sizeof q - l, " BODY.PEEK[%s]<0.%lu>", pp[po_gi[i]].sec, max);
	return im_cmd(po_onmsg, "UID FETCH %lu (UID%s)", uid, q);
}

static void po_people(FILE *f, char tag, const char *h) /* "A Nome <indirizzo>, ..." */
{
	char name[120], addr[160];
	const char *p, *e;
	size_t l;
	int n = 0;
	p = po_head(po_h, po_hl, h, &l);
	if (!p)
		return;
	for (e = p + l; n < 60 && (p = po_addr(p, e, name, sizeof name, addr, sizeof addr)) != NULL; n++) {
		char *q, *o;
		for (q = o = name; *q; q++) { /* servono a separare: diventano spazi, mai due di fila */
			char c = *q == ',' || *q == ';' || *q == '<' || *q == '>' ? ' ' : *q;
			if (c != ' ' || (o > name && o[-1] != ' '))
				*o++ = c;
		}
		while (o > name && o[-1] == ' ')
			o--;
		*o = 0;
		if (n)
			fputs(", ", f);
		else
			fprintf(f, "%c ", tag);
		fprintf(f, name[0] ? "%s <%s>" : "%s%s", name[0] ? name : "", addr);
	}
	if (n)
		fputc('\n', f);
}

static long po_at;
static void po_it4(const char *k, char *v)
{
	char *s;
	size_t l;
	if (strcasecmp(k, "INTERNALDATE"))
		return;
	im_val(v, &s, &l);
	po_at = po_when(s, l);
}
static void po_ondate(char *r, size_t n)
{
	po_items(r, po_it4); /* prima: le altre voci ritoccano il testo */
	po_onmsg(r, n);
}

static int po_read(unsigned long uid)
{
	static char *txt;
	char path[300], v[1200];
	const char *h;
	size_t l;
	FILE *f;
	int i, j, r, plain = -1, html = -1;

	if (!txt && !(txt = malloc(PO_TXT * 2)))
		return 1;
	if (im_sel != po_cur && (r = po_select(po_cur)) != 0)
		return r;
	pp_uid = 0;
	po_hl = 0;
	po_at = 0;
	r = im_cmd(po_ondate, "UID FETCH %lu (UID INTERNALDATE BODYSTRUCTURE BODY.PEEK[HEADER.FIELDS (FROM TO CC REPLY-TO SUBJECT MESSAGE-ID REFERENCES)])", uid);
	if (r)
		return r;
	if (pp_uid != uid) {
		po_why("Il messaggio non c'è più");
		return 1;
	}
	/* da leggere: il testo semplice e, se c'e', la versione HTML della stessa cosa; piu' gli altri testi in chiaro */
	po_free();
	for (i = 0; i < pp_n && po_gn < 4; i++) {
		if (pp[i].att || (strcmp(pp[i].type, "text/plain") && strcmp(pp[i].type, "text/html")))
			continue;
		for (j = 0; pp[i].alt && j < po_gn; j++) /* due versioni alternative dello stesso tipo: basta la prima */
			if (pp[po_gi[j]].alt == pp[i].alt && !strcmp(pp[po_gi[j]].type, pp[i].type))
				break;
		if (j < po_gn)
			continue;
		po_gi[po_gn++] = i;
	}
	if (po_gn && (r = po_get(uid, PO_TXT)) != 0) {
		po_free();
		return r;
	}
	tx_o = txt;
	tx_om = PO_TXT * 2;
	tx_ol = 0;
	tx_sp = 0;
	txt[0] = 0;
	tx_lib = 1;
	for (i = 0; i < po_gn; i++) {
		struct po_part *p = pp + po_gi[i];
		int ishtml = !strcmp(p->type, "text/html"), other = -1;
		if (!po_got[i])
			continue;
		for (j = 0; p->alt && j < po_gn; j++)
			if (j != i && pp[po_gi[j]].alt == p->alt && po_got[j])
				other = j;
		if (other >= 0) { /* due versioni: si sceglie il testo semplice, se non e' vuoto o pieno di indirizzi */
			int a = ishtml ? other : i, b = ishtml ? i : other, bad;
			const char *s = po_got[a];
			while (*s && isspace((unsigned char)*s))
				s++;
			bad = strlen(s) < 40 || po_urls(s, s + strlen(s)) > 25;
			if (i != (bad ? b : a))
				continue;
		}
		if (tx_ol)
			po_brk(2);
		if (ishtml) {
			html = i;
			po_html(po_got[i], po_got[i] + po_gl[i], po_latin(p->cs));
		} else {
			plain = i;
			po_plain(po_got[i], po_got[i] + po_gl[i], po_latin(p->cs), p->flowed);
		}
	}
	tx_lib = 0;
	(void)plain;
	(void)html;
	while (tx_ol && isspace((unsigned char)txt[tx_ol - 1]))
		txt[--tx_ol] = 0;
	po_path(path, sizeof path, "m%d-%lu", po_cur, uid);
	f = po_open(path);
	if (f == NULL)
		return 1;
	{
		char *t = txt;
		size_t tl = tx_ol;
		fputs("OK\n", f);
		po_people(f, 'D', "From");
		po_people(f, 'R', "Reply-To");
		po_people(f, 'A', "To");
		po_people(f, 'C', "Cc");
		if ((h = po_head(po_h, po_hl, "Subject", &l)) != NULL) {
			po_dec(h, l, v, 400);
			fprintf(f, "O %s\n", v);
		}
		fprintf(f, "Q %ld\n", po_at);
		if ((h = po_head(po_h, po_hl, "Message-ID", &l)) != NULL && l < 400)
			fprintf(f, "M %.*s\n", (int)l, h);
		if ((h = po_head(po_h, po_hl, "References", &l)) != NULL) { /* solo gli ultimi, se sono tanti */
			size_t k = 0;
			if (l > 900) {
				h += l - 900;
				l = 900;
				while (l && *h != '<') {
					h++;
					l--;
				}
			}
			for (; l; h++, l--)
				if (!isspace((unsigned char)*h))
					v[k++] = *h;
				else if (k && v[k - 1] != ' ')
					v[k++] = ' ';
			v[k] = 0;
			fprintf(f, "F %s\n", v);
		}
		for (i = 0; i < pp_n; i++)
			if (pp[i].att)
				fprintf(f, "L %d\t%s\t%lu\t%s\n", i, pp[i].type, !strcasecmp(pp[i].enc, "base64") ? pp[i].size / 78 * 57 + pp[i].size % 78 * 3 / 4 : pp[i].size, pp[i].name);
		fputs("T\n", f);
		fwrite(t, 1, tl, f);
		fputc('\n', f);
	}
	po_free();
	return po_close(f, path) ? 1 : 0;
}

static int po_flag(unsigned long uid, int seen)
{
	struct po_msg *m = po_find(uid);
	int r;
	if (im_sel != po_cur && (r = po_select(po_cur)) != 0)
		return r;
	r = im_cmd(NULL, "UID STORE %lu %cFLAGS.SILENT (\\Seen)", uid, seen ? '+' : '-');
	if (!r && m)
		m->fl = seen ? m->fl | 1 : m->fl & ~1;
	return r;
}

/* ------------------------------------------------------------ com'e' davvero, per il browser */
static void po_esc(FILE *f, const char *s, size_t n, int latin) /* testo semplice in HTML, con gli indirizzi da toccare */
{
	const char *e = s + n;
	while (s < e) {
		if ((s == po_got[0] || strchr(" \n\r\t(<\"'", s[-1])) && e - s > 10 && (!strncasecmp(s, "http://", 7) || !strncasecmp(s, "https://", 8) || !strncasecmp(s, "www.", 4))) {
			const char *z = s;
			while (z < e && (unsigned char)*z > ' ' && !strchr("<>\"'", *z))
				z++;
			while (z > s && strchr(".,;:!?)", z[-1]))
				z--;
			fprintf(f, "<a href=\"%s%.*s\">%.*s</a>", tolower((unsigned char)*s) == 'w' ? "http://" : "", (int)(z - s), s, (int)(z - s), s);
			s = z;
			continue;
		}
		if (*s == '<' || *s == '>' || *s == '&')
			fprintf(f, "&#%d;", *s);
		else
			fputc(*s, f);
		s++;
	}
	(void)latin;
}

static int po_page(unsigned long uid)
{
	static char set[2000];
	char path[300], v[400], *s, *e;
	const char *h, *cs;
	FILE *f;
	size_t l;
	int r = po_struct(uid), t, i, k;

	if (r)
		return r;
	po_free();
	t = pp_text(1);
	if (t < 0)
		t = pp_text(0);
	if (t < 0) {
		po_why("Il messaggio non ha testo");
		return 1;
	}
	po_gi[po_gn++] = t;
	if ((r = po_get(uid, 3 << 20)) != 0 || !po_got[0]) {
		po_free();
		return r ? r : 1;
	}
	cs = pp[t].cs[0] && strcasecmp(pp[t].cs, "us-ascii") ? pp[t].cs : "utf-8";
	po_path(path, sizeof path, "pagina.html");
	f = po_open(path);
	if (f == NULL) {
		po_free();
		return 1;
	}
	v[0] = 0;
	if ((h = po_head(po_h, po_hl, "Subject", &l)) != NULL)
		po_dec(h, l, v, sizeof v);
	fprintf(f, "<!DOCTYPE html><html><head><meta charset=\"%s\"><title>", cs);
	for (h = v; *h; h++) { /* il titolo in ASCII con le entita': la pagina puo' avere un'altra codifica */
		const unsigned char *u = (const unsigned char *)h;
		unsigned c = tx_utf8(&u, u + 4, 0);
		fprintf(f, c < 128 && !strchr("<>&", c) ? "%c" : "&#%u;", c);
		h = (const char *)u - 1;
	}
	fputs("</title></head>\n", f);
	if (!strcmp(pp[t].type, "text/plain")) {
		fputs("<body style=\"font-family:sans-serif\"><div style=\"white-space:pre-wrap\">", f);
		po_esc(f, po_got[0], po_gl[0], 0);
		fputs("</div></body></html>\n", f);
	} else {
		static const char *const off[] = {"http-equiv", "<base", "<script", "<iframe", "<object", "<embed", "<form"};
		for (s = po_got[0], e = s + po_gl[0]; s < e; s++) /* niente rinvii automatici, cornici e moduli */
			if (*s == '<' || *s == 'h' || *s == 'H')
				for (i = 0; i < (int)(sizeof off / sizeof off[0]); i++)
					if (!strncasecmp(s, off[i], strlen(off[i])))
						s[1] = 'x';
		for (s = po_got[0], set[0] = 0; s < e;) { /* le immagini allegate al testo: "cid:..." diventa un file */
			char *q = memmem(s, e - s, "cid:", 4);
			fwrite(s, 1, (q ? q : e) - s, f);
			if (!q)
				break;
			s = q + 4;
			for (i = 0; i < pp_n; i++) {
				l = strlen(pp[i].cid);
				if (l && (size_t)(e - s) > l && !strncmp(s, pp[i].cid, l))
					break;
			}
			if (i < pp_n) {
				fprintf(f, "cid%d", i);
				s += l;
				if (strlen(set) < sizeof set - 8 && pp[i].size < (4 << 20))
					sprintf(set + strlen(set), "%d ", i);
			} else
				fputs("cid:", f);
		}
	}
	po_free();
	if (po_close(f, path))
		return 1;
	for (s = set, k = 0; *s && k < 12; k++) { /* ora le immagini */
		i = strtol(s, &s, 10);
		while (*s == ' ')
			s++;
		po_path(path, sizeof path, "cid%d", i);
		po_gi[po_gn++] = i;
		r = po_get(uid, 5 << 20);
		if (r) {
			po_free();
			return r;
		}
		if (po_got[0] && (f = po_open(path)) != NULL) {
			fwrite(po_got[0], 1, po_gl[0], f);
			po_close(f, path);
		}
		po_free();
	}
	return 0;
}

/* ------------------------------------------------------------ allegati */
static char *po_part_p; /* il pezzo appena arrivato */
static size_t po_part_n;
static void po_it5(const char *k, char *v)
{
	char *s;
	if (strncasecmp(k, "BODY[", 5) || po_part_p)
		return;
	im_val(v, &s, &po_part_n);
	po_part_p = s;
}
static FILE *po_af;
static unsigned po_ast[2];
static int po_aqp;
static void po_onpart(char *r, size_t n)
{
	static char o[400000];
	(void)n;
	po_part_p = NULL;
	po_items(r, po_it5);
	if (!po_part_p)
		return;
	if (po_aqp) {
		po_part_n = po_qp(po_part_p, po_part_n, 0);
		fwrite(po_part_p, 1, po_part_n, po_af);
	} else if (po_ast[1] < 9) {
		size_t l = po_b64(po_part_p, po_part_n, o, po_ast);
		fwrite(o, 1, l, po_af);
	} else
		fwrite(po_part_p, 1, po_part_n, po_af);
}

static void po_name(char *o, size_t n, const char *s) /* un nome di file senza sorprese */
{
	size_t l = 0;
	while (*s == '.' || *s == ' ')
		s++;
	for (; *s && l < n - 1; s++)
		o[l++] = (unsigned char)*s < 32 || strchr("/\\:*?\"<>|~", *s) ? '-' : *s;
	while (l && (o[l - 1] & 0xc0) == 0x80 && *s)
		l--;
	o[l] = 0;
	if (!l)
		snprintf(o, n, "allegato");
}

static int po_attach(unsigned long uid, int i)
{
	char path[400], nm[110], end[3];
	unsigned long at, got, step = 262144;
	int r = po_struct(uid), b64, last = -1;
	const char *dot;

	if (r)
		return r;
	if (i < 0 || i >= pp_n) {
		po_why("L'allegato non c'è");
		return 1;
	}
	if (pp[i].size > PO_FILE / 3 * 4) {
		po_why("È troppo grande: al massimo %d MB", PO_FILE >> 20);
		return 1;
	}
	po_name(nm, 100, pp[i].name);
	dot = strrchr(pp[i].name, '.'); /* nome lungo: l'estensione resta */
	if (strlen(pp[i].name) > 98 && dot && strlen(dot) < 8)
		snprintf(nm + 90, 12, "%s", dot);
	po_path(path, sizeof path, "all-%s", nm);
	po_af = po_open(path);
	if (po_af == NULL)
		return 1;
	b64 = !strcasecmp(pp[i].enc, "base64");
	po_aqp = !strcasecmp(pp[i].enc, "quoted-printable");
	po_ast[0] = 0;
	po_ast[1] = b64 ? 0 : 9; /* 9: cosi' com'e' */
	if (po_aqp)
		step = PO_BUF / 2;
	for (at = 0;; at += step) {
		po_part_n = 0;
		po_part_p = NULL;
		r = im_cmd(po_onpart, "UID FETCH %lu (UID BODY.PEEK[%s]<%lu.%lu>)", uid, pp[i].sec, at, step);
		got = po_part_n;
		if (r || po_stop())
			break;
		if (pp[i].size && (int)(at * 100 / pp[i].size) / 5 != last) {
			last = (int)(at * 100 / pp[i].size) / 5;
			po_say("p %lu", at * 100 / pp[i].size);
		}
		if (!got || po_aqp || got < step)
			break;
	}
	if (b64)
		fwrite(end, 1, po_b64end(end, po_ast), po_af);
	if (r || po_stop()) {
		fclose(po_af);
		strcat(path, "~");
		unlink(path);
		if (!r)
			po_why("Interrotto");
		return r ? r : 1;
	}
	if (po_close(po_af, path))
		return 1;
	po_say("a all-%s", nm);
	return 0;
}

/* ------------------------------------------------------------ eliminare */
static void po_oncap(char *r, size_t n)
{
	(void)n;
	if (strncasecmp(r, "CAPABILITY", 10))
		return;
	if (strstr(r, " MOVE"))
		im_caps |= 2;
	if (strstr(r, " UIDPLUS"))
		im_caps |= 4;
}
static int po_delete(const char *set)
{
	char q[340];
	int t = po_kind('T'), r;
	const char *p;

	for (p = set; *p; p++)
		if (!isdigit((unsigned char)*p) && *p != ',')
			return 1;
	if (im_sel != po_cur && (r = po_select(po_cur)) != 0)
		return r;
	if (!im_caps) {
		im_caps = 1;
		if ((r = im_cmd(po_oncap, "CAPABILITY")) < 0)
			return r;
	}
	if (t >= 0 && t != po_cur) {
		im_quote(q, sizeof q, po_f[t].raw);
		if (im_caps & 2) {
			r = im_cmd(NULL, "UID MOVE %s %s", set, q);
			if (r <= 0)
				goto done;
		}
		if ((r = im_cmd(NULL, "UID COPY %s %s", set, q)) != 0)
			return r;
	}
	if ((r = im_cmd(NULL, "UID STORE %s +FLAGS.SILENT (\\Deleted)", set)) != 0)
		return r;
	/* EXPUNGE da solo toglierebbe anche i messaggi segnati da un altro programma */
	if (im_caps & 4)
		r = im_cmd(NULL, "UID EXPUNGE %s", set);
	else {
		int k = 1;
		for (p = set; *p; p++)
			k += *p == ',';
		po_hn = 0;
		r = im_cmd(po_onsearch, "UID SEARCH DELETED");
		if (!r && po_hn == k) /* ci sono solo i nostri */
			r = im_cmd(NULL, "EXPUNGE");
	}
done:
	if (!r) {
		char *e, path[300];
		for (p = set; *p; p = *e ? e + 1 : e) {
			unsigned long u = strtoul(p, &e, 10);
			struct po_msg *m = po_find(u);
			po_path(path, sizeof path, "m%d-%lu", po_cur, u);
			unlink(path);
			if (m) {
				memmove(m, m + 1, (po_m + po_mn - m - 1) * sizeof *m);
				po_mn--;
			}
			if (e == p)
				break;
		}
	}
	return r;
}

/* ------------------------------------------------------------ spedire */
static char *mb; /* il messaggio intero */
static size_t mb_n, mb_cap, mb_at;
static int mb_bad;
static void mb_raw(const char *s, size_t n)
{
	if (mb_n + n + 1 > mb_cap) {
		size_t c = (mb_n + n + 1) * 3 / 2 + 65536;
		char *b = realloc(mb, c);
		if (!b) {
			mb_bad = 1;
			return;
		}
		mb = b;
		mb_cap = c;
	}
	memcpy(mb + mb_n, s, n);
	mb_n += n;
	mb[mb_n] = 0;
}
static void mb_put(const char *fmt, ...)
{
	static char b[4096];
	va_list a;
	va_start(a, fmt);
	vsnprintf(b, sizeof b, fmt, a);
	va_end(a);
	mb_raw(b, strlen(b));
}
static void mb_b64(const unsigned char *s, size_t n, int wrap)
{
	static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	char l[80];
	size_t i, k = 0;
	for (i = 0; i < n; i += 3) {
		unsigned v = s[i] << 16 | (i + 1 < n ? s[i + 1] << 8 : 0) | (i + 2 < n ? s[i + 2] : 0);
		l[k++] = t[v >> 18];
		l[k++] = t[v >> 12 & 63];
		l[k++] = i + 1 < n ? t[v >> 6 & 63] : '=';
		l[k++] = i + 2 < n ? t[v & 63] : '=';
		if (k == 76) {
			mb_raw(l, k);
			if (wrap)
				mb_raw("\r\n", 2);
			k = 0;
		}
	}
	mb_raw(l, k);
	if (wrap && k)
		mb_raw("\r\n", 2);
}
static int po_ascii(const char *s)
{
	for (; *s; s++)
		if ((unsigned char)*s >= 127 || (unsigned char)*s < 32)
			return 0;
	return 1;
}
static void mb_word(const char *s, int phrase) /* un testo d'intestazione: cosi' com'e' se e' ASCII, senno' RFC 2047 */
{
	size_t n = strlen(s);
	if (po_ascii(s) && n < 200) {
		if (!phrase || !s[strcspn(s, "()<>[]:;@\\,.\"")])
			mb_put("%s", s);
		else {
			mb_put("\"");
			for (; *s; s++)
				mb_put(*s == '"' || *s == '\\' ? "\\%c" : "%c", *s);
			mb_put("\"");
		}
		return;
	}
	while (n) {
		size_t k = n > 42 ? 42 : n;
		while (k < n && (s[k] & 0xc0) == 0x80)
			k--;
		mb_put("=?UTF-8?B?");
		mb_b64((const unsigned char *)s, k, 0);
		mb_put("?=");
		s += k;
		n -= k;
		if (n)
			mb_put("\r\n ");
	}
}
static void mb_qp(const char *s) /* il testo: UTF-8, quoted-printable */
{
	char l[90];
	int k = 0;
	for (; *s; s++) {
		unsigned char c = *s;
		if (c == '\r')
			continue;
		if (c == '\n') {
			mb_raw(l, k);
			mb_raw("\r\n", 2);
			k = 0;
			continue;
		}
		if (k > 72) {
			l[k++] = '=';
			mb_raw(l, k);
			mb_raw("\r\n", 2);
			k = 0;
		}
		if (c == '=' || c >= 127 || (c < 32 && c != '\t') || ((c == ' ' || c == '\t') && (!s[1] || s[1] == '\n')) || (c == '.' && !k) || (c == 'F' && !k))
			k += sprintf(l + k, "=%02X", c);
		else
			l[k++] = c;
	}
	mb_raw(l, k);
	mb_raw("\r\n", 2);
}

static struct curl_slist *po_rcpt;
static int po_rn;
static void mb_people(const char *h, const char *list) /* "To: ..." e intanto i destinatari per il server; list puo' essere vuota */
{
	char name[160], addr[200], r[210];
	const char *p = list, *e = list + strlen(list);
	int n = 0;
	while ((p = po_addr(p, e, name, sizeof name, addr, sizeof addr)) != NULL) {
		if (!strchr(addr, '@') || strchr(addr, '<') || addr[0] == '@' || addr[strlen(addr) - 1] == '@') {
			po_why("«%s» non è un indirizzo", addr);
			mb_bad = 2;
			return;
		}
		snprintf(r, sizeof r, "<%s>", addr);
		po_rcpt = curl_slist_append(po_rcpt, r);
		po_rn++;
		if (!h)
			continue;
		mb_put(n++ ? ",\r\n " : "%s: ", h);
		if (name[0]) {
			mb_word(name, 1);
			mb_put(" ");
		}
		mb_put("%s", r);
	}
	if (n)
		mb_put("\r\n");
}

static size_t po_up(char *p, size_t s, size_t n, void *u)
{
	size_t k = s * n;
	(void)u;
	if (k > mb_n - mb_at)
		k = mb_n - mb_at;
	memcpy(p, mb + mb_at, k);
	mb_at += k;
	return k;
}
static int po_prog(void *u, curl_off_t dt, curl_off_t dn, curl_off_t ut, curl_off_t un)
{
	static int last;
	int v = mb_n ? (int)(mb_at * 100 / mb_n) : 0;
	(void)u;
	(void)dt;
	(void)dn;
	(void)ut;
	(void)un;
	if (mb_n > 100000 && v / 5 != last / 5)
		po_say("p %d", last = v);
	return 0;
}
static size_t po_null(char *p, size_t s, size_t n, void *u)
{
	(void)p;
	(void)u;
	return s * n;
}

static CURL *po_smtp(void)
{
	char url[200];
	CURL *c;
	if ((po_a.google[0] && po_gettone()) || (c = po_curl()) == NULL)
		return NULL;
	po_last[0] = 0;
	/* il nome dopo la barra e' quello con cui ci si presenta: niente nomi veri */
	snprintf(url, sizeof url, "%s://%s:%d/%%5B127.0.0.1%%5D", po_a.sport % 1000 == 465 ? "smtps" : "smtp", po_a.smtp, po_a.sport);
	curl_easy_setopt(c, CURLOPT_URL, url);
	po_chi(c, !strchr(po_a.user, '@') && strstr(po_a.smtp, "mail.me.com") ? po_a.addr : po_a.user);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, po_null);
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 100L);
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 40L);
	return c;
}

static int po_smtperr(CURLcode r, CURL *c)
{
	long code = 0;
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
	if (r == CURLE_SEND_ERROR && code >= 500 && strcasestr(po_last, "auth"))
		r = CURLE_LOGIN_DENIED;
	if ((r == CURLE_SEND_ERROR || r == CURLE_WEIRD_SERVER_REPLY || r == CURLE_RECV_ERROR) && code >= 400) {
		char t[130];
		const char *s = po_last;
		while (isdigit((unsigned char)*s) || *s == ' ' || *s == '-' || *s == '.')
			s++;
		po_dec(s, strlen(s), t, sizeof t);
		po_why("Rifiutato dal server: %s", t);
	} else
		po_curlerr(r, po_a.smtp);
	return 1;
}

static const char *po_mime(const char *n)
{
	static const struct { const char *e, *t; } m[] = {{".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"}, {".png", "image/png"}, {".gif", "image/gif"}, {".pdf", "application/pdf"},
		{".txt", "text/plain; charset=UTF-8"}, {".vcf", "text/vcard; charset=UTF-8"}, {".mp3", "audio/mpeg"}, {".zip", "application/zip"}, {".epub", "application/epub+zip"}};
	const char *d = strrchr(n, '.');
	size_t i;
	for (i = 0; d && i < sizeof m / sizeof m[0]; i++)
		if (!strcasecmp(d, m[i].e))
			return m[i].t;
	return "application/octet-stream";
}

static int po_file(char *path) /* un allegato, in coda al messaggio: "percorso", o "percorso TAB nome" se e' una copia fatta per noi, che poi non serve piu' */
{
	char *nome = strchr(path, '\t');
	const char *b = strrchr(path, '/'), *q;
	unsigned char *d;
	struct stat st;
	FILE *f;
	size_t n;

	if (nome)
		*nome++ = 0;
	b = nome ? nome : b ? b + 1 : path;
	f = fopen(path, "r");
	if (nome)
		unlink(path);
	if (f == NULL || fstat(fileno(f), &st)) {
		if (f)
			fclose(f);
		po_why("L'allegato «%.80s» non c'è più", b);
		return -1;
	}
	if (mb_n + st.st_size / 3 * 4 > 16 << 20 || !(d = malloc(st.st_size + 1))) {
		fclose(f);
		po_why("Gli allegati sono troppo grandi");
		return -1;
	}
	n = fread(d, 1, st.st_size, f);
	fclose(f);
	mb_put("Content-Type: %s\r\nContent-Transfer-Encoding: base64\r\nContent-Disposition: attachment;\r\n filename", po_mime(b));
	if (po_ascii(b) && !strpbrk(b, "\"\\"))
		mb_put("=\"%s\"\r\n\r\n", b);
	else {
		mb_put("*=UTF-8''");
		for (q = b; *q; q++)
			if (isalnum((unsigned char)*q) || strchr("-._", *q))
				mb_put("%c", *q);
			else
				mb_put("%%%02X", (unsigned char)*q);
		mb_put("\r\n\r\n");
	}
	mb_b64(d, n, 1);
	free(d);
	return 0;
}

static int po_sent(void) /* una copia nella posta inviata; Gmail la mette da solo */
{
	char q[340], b[380];
	int k, r;
	if (!po_fn && (r = po_folders()) != 0) /* acceso solo per spedire */
		return r;
	k = po_kind('S');
	if (k < 0 || strstr(po_a.imap, "gmail") || strstr(po_a.imap, "googlemail"))
		return 0;
	im_quote(q, sizeof q, po_f[k].raw);
	snprintf(b, sizeof b, "APPEND %s (\\Seen)", q);
	r = im_data(NULL, b, mb, mb_n, "");
	return r;
}
static unsigned long po_ruid;
static int po_rk;
static int po_mark_re(void)
{
	int r = po_rk && !po_fn ? po_folders() : 0;
	struct po_msg *m;
	if (!r && im_sel != po_rk)
		r = po_select(po_rk);
	if (!r)
		r = im_cmd(NULL, "UID STORE %lu +FLAGS.SILENT (\\Answered)", po_ruid);
	if (!r && po_rk == po_cur && (m = po_find(po_ruid)) != NULL)
		m->fl |= 2;
	return r;
}
static int po_try(int (*op)(void));

static int po_send(void)
{
	static const char *const dn[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}, *const mn[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
	char path[300], *b, *l, *e, *body = NULL, *to = "", *cc = "", *bcc = "", *subj = "", *mid = "", *ref = "", *att[20], bnd[40];
	unsigned char rnd[24] = {0};
	struct stat st;
	int na = 0, i, r = 1;
	time_t t;
	struct tm g;
	FILE *f;
	CURL *c;
	CURLcode cr;

	po_path(path, sizeof path, "invia");
	f = fopen(path, "r");
	if (f == NULL || fstat(fileno(f), &st) || !(b = malloc(st.st_size + 2))) {
		if (f)
			fclose(f);
		po_why("Non c'è niente da spedire");
		return 1;
	}
	b[fread(b, 1, st.st_size, f)] = 0;
	fclose(f);
	po_ruid = 0;
	for (l = b; *l; l = e) {
		char *v = l + 2;
		if ((e = strchr(l, '\n')) != NULL)
			*e++ = 0;
		else
			e = l + strlen(l);
		if (l[0] == 'T' && !l[1]) {
			body = e;
			break;
		}
		if (!l[0] || !l[1])
			continue;
		switch (l[0]) {
		case 'A': to = v; break;
		case 'C': cc = v; break;
		case 'B': bcc = v; break;
		case 'O': subj = v; break;
		case 'M': mid = v; break;
		case 'F': ref = v; break;
		case 'U': sscanf(v, "%d %lu", &po_rk, &po_ruid); break;
		case 'L': if (na < 20) att[na++] = v; break;
		}
	}
	f = fopen("/dev/urandom", "r");
	if (f) {
		if (fread(rnd, 1, sizeof rnd, f) != sizeof rnd)
			rnd[0] ^= time(NULL);
		fclose(f);
	}
	mb_n = mb_at = 0;
	mb_bad = 0;
	po_rn = 0;
	if (po_rcpt)
		curl_slist_free_all(po_rcpt);
	po_rcpt = NULL;
	t = time(NULL); /* sull'iPad l'orologio segna gia' l'ora italiana (vedi ora.py) */
	i = tx_dst(t - 3600) ? 2 : 1;
	gmtime_r(&t, &g);
	if (t > 1700000000) /* senza l'ora giusta la data la mette chi riceve */
		mb_put("Date: %s, %d %s %d %02d:%02d:%02d +0%d00\r\n", dn[g.tm_wday], g.tm_mday, mn[g.tm_mon], g.tm_year + 1900, g.tm_hour, g.tm_min, g.tm_sec, i);
	mb_put("From: ");
	if (po_a.nome[0]) {
		mb_word(po_a.nome, 1);
		mb_put(" ");
	}
	mb_put("<%s>\r\n", po_a.addr);
	mb_people("To", to);
	mb_people("Cc", cc);
	mb_people(NULL, bcc);
	if (mb_bad)
		goto out;
	if (!po_rn) {
		po_why("Manca l'indirizzo di chi lo riceve");
		goto out;
	}
	mb_put("Subject: ");
	mb_word(subj, 0);
	mb_put("\r\nMessage-ID: <");
	for (i = 0; i < 12; i++)
		mb_put("%02x", rnd[i]);
	mb_put("%s>\r\n", strchr(po_a.addr, '@') ? strchr(po_a.addr, '@') : "@ipad");
	if (mid[0]) {
		mb_put("In-Reply-To: %s\r\nReferences:", mid);
		for (l = ref; (l = strtok(l, " ")) != NULL; l = NULL)
			mb_put(" %s\r\n", l);
		mb_put(" %s\r\n", mid);
	}
	mb_put("MIME-Version: 1.0\r\n");
	for (l = bnd, i = 12; i < 24; i++)
		l += sprintf(l, "%02x", rnd[i]);
	if (na)
		mb_put("Content-Type: multipart/mixed; boundary=\"=_%s\"\r\n\r\n--=_%s\r\n", bnd, bnd);
	mb_put("Content-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n");
	mb_qp(body ? body : "");
	for (i = 0; i < na; i++) {
		mb_put("\r\n--=_%s\r\n", bnd);
		if (po_file(att[i]))
			goto out;
	}
	if (na)
		mb_put("\r\n--=_%s--\r\n", bnd);
	if (mb_bad) {
		po_why("Memoria insufficiente");
		goto out;
	}
	for (i = 0; i < 2; i++) {
		char from[140];
		c = po_smtp();
		if (c == NULL)
			goto out;
		snprintf(from, sizeof from, "<%s>", po_a.addr);
		curl_easy_setopt(c, CURLOPT_MAIL_FROM, from);
		curl_easy_setopt(c, CURLOPT_MAIL_RCPT, po_rcpt);
		curl_easy_setopt(c, CURLOPT_UPLOAD, 1L);
		curl_easy_setopt(c, CURLOPT_READFUNCTION, po_up);
		curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
		curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, po_prog);
		mb_at = 0;
		cr = curl_easy_perform(c);
		r = cr ? po_smtperr(cr, c) : 0;
		curl_easy_cleanup(c);
		if (!po_nega(cr))
			break;
	}
	if (!r) {
		po_say("i"); /* partito: il resto sono comodita' */
		po_try(po_sent);
		if (po_ruid && !po_try(po_mark_re) && po_rk == po_cur && !po_srch)
			po_write();
	}
out:
	free(b);
	if (mb_cap > 1 << 20) {
		free(mb);
		mb = NULL;
		mb_cap = 0;
	}
	return r;
}

/* ------------------------------------------------------------ prova dell'account, posta nuova */
static int po_test(void)
{
	CURL *c;
	CURLcode r;
	int bad = 0;

	im_close();
	if (im_open())
		return 1;
	if (!po_a.smtp[0]) {
		po_why("Manca il server della posta in uscita");
		return 1;
	}
	c = po_smtp();
	if (c == NULL)
		return 1;
	curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, "NOOP");
	curl_easy_setopt(c, CURLOPT_NOBODY, 1L);
	curl_easy_setopt(c, CURLOPT_TIMEOUT, 40L);
	r = curl_easy_perform(c);
	if (r) {
		po_smtperr(r, c);
		if (r == CURLE_LOGIN_DENIED && !po_nega(r))
			po_why("La posta arriva, ma non si può spedire: accesso negato");
		bad = 1;
	}
	curl_easy_cleanup(c);
	return bad;
}

static unsigned long po_seen_uid;
static int po_unseen, po_newn;
static char po_nf[80], po_ns[160];
static void po_onunseen(char *r, size_t n)
{
	char *p;
	(void)n;
	if (strncasecmp(r, "SEARCH", 6))
		return;
	for (r += 6; *r; r = p) {
		unsigned long u = strtoul(r, &p, 10);
		if (p == r)
			break;
		po_unseen++;
		po_newn += u > po_seen_uid;
	}
}
static void po_it6(const char *k, char *v)
{
	char *s, a[100];
	const char *h;
	size_t l;
	if (strncasecmp(k, "BODY[", 5))
		return;
	im_val(v, &s, &l);
	if ((h = po_head(s, l, "From", &l)) != NULL) {
		po_addr(h, h + l, po_nf, sizeof po_nf, a, sizeof a);
		if (!po_nf[0])
			snprintf(po_nf, sizeof po_nf, "%s", a);
	}
	im_val(v, &s, &l);
	if ((h = po_head(s, l, "Subject", &l)) != NULL)
		po_dec(h, l, po_ns, sizeof po_ns);
}
static void po_onnew(char *r, size_t n)
{
	(void)n;
	po_items(r, po_it6);
}
static int po_new(void)
{
	int r = po_select(0);
	if (r)
		return r;
	po_unseen = po_newn = 0;
	po_nf[0] = po_ns[0] = 0;
	r = im_cmd(po_onunseen, "UID SEARCH UNSEEN UNDELETED");
	if (r)
		return r;
	if (po_newn && po_seen_uid)
		r = im_cmd(po_onnew, "UID FETCH %lu (UID BODY.PEEK[HEADER.FIELDS (FROM SUBJECT)])", po_next ? po_next - 1 : po_seen_uid + 1);
	if (r)
		return r;
	po_say("n %d %lu %d\t%s\t%s", po_unseen, po_next, po_seen_uid ? po_newn : 0, po_nf, po_ns);
	return 0;
}

/* ------------------------------------------------------------ esecuzione */
static char *po_arg;
static int po_doL(void)
{
	int k = 0, n = 50, at = 0, r;
	sscanf(po_arg, "%d %d %n", &k, &n, &at);
	n = n < 10 ? 10 : n > PO_LIST ? PO_LIST : n;
	if (po_srch || k != po_cur)
		po_mn = po_srch = 0;
	po_cur = k; /* prima di tutto: se la cartella non si apre, i comandi che seguono non devono toccare quella di prima */
	if (k && !po_fn) {
		if ((r = po_folders()) != 0)
			return r;
		po_say("c");
	}
	if (k && at && po_arg[at] && (k < 0 || k >= po_fn || strncmp(po_lab[k], po_arg + at, sizeof po_lab[0] - 1))) {
		po_cur = -2; /* le cartelle sono cambiate: quel numero adesso e' un'altra (-1 e' "nessuna aperta") */
		po_why("Le cartelle sono cambiate");
		return 1;
	}
	r = po_list(k, n);
	if (!r && !po_fn && !(r = po_folders()))
		po_say("c");
	return r;
}
static int po_doS(void) { return po_search(po_arg); }
static int po_doR(void)
{
	unsigned long u = strtoul(po_arg, NULL, 10);
	int r = po_read(u);
	if (r)
		return r;
	po_say("r %lu", u);
	return po_flag(u, 1) < 0 ? -1 : 0;
}
static int po_doV(void) { return po_flag(strtoul(po_arg, NULL, 10), 1); }
static int po_doU(void) { return po_flag(strtoul(po_arg, NULL, 10), 0); }
static int po_doD(void)
{
	int r = po_fn ? 0 : po_folders();
	if (!r)
		r = po_delete(po_arg);
	if (!r)
		po_say("d %s", po_arg);
	return r;
}
static int po_doH(void)
{
	int r = po_page(strtoul(po_arg, NULL, 10));
	if (!r)
		po_say("h");
	return r;
}
static int po_doA(void)
{
	char *q;
	unsigned long u = strtoul(po_arg, &q, 10);
	return po_attach(u, atoi(q));
}
static int po_doN(void)
{
	po_seen_uid = strtoul(po_arg, NULL, 10);
	return po_new();
}

/* Un'operazione col collegamento aperto; se cade a meta' si ricomincia una volta. */
static int po_try(int (*op)(void))
{
	int r;
	if (!im_c && im_open())
		return -2;
	r = op();
	if (r < 0) {
		im_close();
		if (im_open())
			return -2;
		r = op();
		if (r < 0) {
			im_close();
			po_why("Il collegamento è caduto");
		}
	}
	return r;
}

static void po_exec(char *l)
{
	static const struct { char c; int (*op)(void); } t[] = {{'L', po_doL}, {'S', po_doS}, {'R', po_doR}, {'V', po_doV}, {'U', po_doU}, {'D', po_doD}, {'H', po_doH}, {'A', po_doA}, {'N', po_doN}};
	size_t i;
	int r = 0;

	po_err[0] = 0;
	po_arg = l[1] == ' ' ? l + 2 : l + 1;
	if (l[0] == 'I')
		r = po_send();
	else if (l[0] == 'T') {
		r = po_test();
		if (!r)
			po_say("t");
	} else
		for (i = 0; i < sizeof t / sizeof t[0]; i++)
			if (l[0] == t[i].c)
				r = po_try(t[i].op);
	if (r)
		po_say("e %c %s", l[0], po_err[0] ? po_err : "Non riuscito");
}

/* mentre non c'e' altro da fare: i testi dei messaggi piu' recenti, cosi' si aprono subito */
static unsigned long po_pu;
static int po_dopre(void)
{
	return po_read(po_pu);
}
static int po_ahead(void) /* 1 = ce n'era uno da preparare */
{
	static unsigned long bad[8];
	static int nb;
	char p[300];
	int i, j;

	if (!im_c || po_srch || po_cur)
		return 0;
	for (i = po_mn - 1; i >= 0 && i >= po_mn - PO_PRE; i--) {
		for (j = 0; j < 8 && bad[j] != po_m[i].uid; j++)
			;
		po_path(p, sizeof p, "m%d-%lu", po_cur, po_m[i].uid);
		if (j < 8 || !po_m[i].got || po_m[i].size > (40 << 20) || !access(p, F_OK))
			continue;
		po_pu = po_m[i].uid;
		if (po_try(po_dopre))
			bad[nb++ % 8] = po_pu;
		return 1;
	}
	return 0;
}

static int posta_main(const char *proxy, const char *dir, const char *conf)
{
	int more = 0;

	po_proxy = proxy;
	po_dir = dir;
	umask(077);
	mkdir(dir, 0700);
	curl_global_init(CURL_GLOBAL_DEFAULT);
	if (po_conf(conf)) {
		po_say("e C Manca l'account");
		return 1;
	}
	while (!po_eof) {
		char *e = strchr(po_in, '\n');
		if (e) {
			static char l[sizeof po_in];
			*e = 0;
			strcpy(l, po_in);
			po_ni -= e + 1 - po_in;
			memmove(po_in, e + 1, po_ni + 1);
			if (l[0] == 'Q')
				break;
			if (l[0] != 'X')
				po_exec(l);
			more = 1;
			continue;
		}
		if (po_ni >= (int)sizeof po_in - 1)
			po_ni = po_in[0] = 0;
		po_feed(more ? 0 : 30000);
		if (po_ni || po_eof)
			continue;
		if (more)
			more = po_ahead();
		else if (im_c && time(NULL) - im_used > 150 && im_cmd(NULL, "NOOP") < 0)
			im_close(); /* tiene vivo il collegamento */
	}
	if (im_c && !po_eof)
		im_cmd(NULL, "LOGOUT");
	im_close();
	return 0;
}

int motore(int argc, char **argv)
{
	if (argc != 3)
		return 2;
	ipad_wait_net();
	return posta_main(argv[0], argv[1], argv[2]);
}
