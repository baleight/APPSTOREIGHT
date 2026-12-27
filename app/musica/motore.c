/* motore.c - Musica: radio e podcast. Gira dentro il browser ("nsfb --app musica ...", vedi ../../browser/app.h),
 * per usare la sua curl e i suoi certificati.
 *   PROXY radio INDIRIZZO          una radio web, per il lettore (../../musica/musica.c): l'MP3 sullo standard output, senza i
 *                                  metadati ICY, e sul descrittore 3 le righe "R titolo" quando cambia il titolo
 *   PROXY radio INDIRIZZO DA       la puntata di un podcast: il file a partire dal byte DA, e prima dell'MP3 una riga di 16
 *                                  caratteri con la sua lunghezza (0 se non si sa)
 *   PROXY pc TESTO USCITA          cerca nel catalogo dei podcast di Apple (vuoto = i piu' ascoltati in Italia): righe
 *                                  "nome\tautore\tindirizzo delle puntate"
 *   PROXY pf INDIRIZZO USCITA      le puntate: righe "titolo\tindirizzo dell'MP3\tquando\tdurata in secondi\tsommario"
 * PROXY "-" = diretti. Fuori va solo l'indirizzo o il testo cercato. GPL v2, come NetSurf. */
#include "testo.h"
#include <signal.h>
#include <strings.h>

static long rd_metaint, rd_left; /* byte di audio fra un blocco di metadati e l'altro */
static int rd_mlen = -1, rd_mn;	 /* blocco di metadati in lettura: lunghezza e quanti byte */
static char rd_meta[4096], rd_title[200];

static size_t rd_header(char *p, size_t s, size_t n, void *u)
{
	size_t k = s * n;
	(void)u;
	if (k > 5 && (!strncmp(p, "HTTP/", 5) || !strncmp(p, "ICY ", 4))) {	/* una risposta nuova, dopo un rinvio */
		rd_metaint = 0;
		rd_mlen = -1;
	} else if (k > 12 && !strncasecmp(p, "icy-metaint:", 12)) {
		char v[24];
		size_t l = k - 12 < sizeof v - 1 ? k - 12 : sizeof v - 1;
		memcpy(v, p + 12, l);
		v[l] = 0;
		rd_metaint = atol(v);
		rd_left = rd_metaint;
	}
	return k;
}

static int rd_out(const char *p, size_t n)
{
	while (n) {
		ssize_t w = write(1, p, n);
		if (w <= 0)
			return -1; /* il lettore se n'e' andato */
		p += w;
		n -= w;
	}
	return 0;
}

static void rd_meta_done(void)
{
	char *a, *b, line[240];
	size_t i, l = 0;

	rd_meta[rd_mn < (int)sizeof rd_meta ? rd_mn : (int)sizeof rd_meta - 1] = 0;
	a = strstr(rd_meta, "StreamTitle='");
	if (a == NULL)
		return;
	a += 13;
	b = strstr(a, "';");
	if (b == NULL)
		b = strrchr(a, '\'');
	if (b)
		*b = 0;
	if (!strncmp(a, rd_title, sizeof rd_title - 1))
		return;
	snprintf(rd_title, sizeof rd_title, "%s", a);
	/* il titolo arriva in UTF-8 o in Latin-1: un byte alto isolato si converte */
	for (i = 0; rd_title[i] && l < sizeof line - 8; i++) {
		unsigned char c = rd_title[i], d = rd_title[i + 1];
		if (c < 32)
			continue;
		if (c >= 0xc2 && (d & 0xc0) == 0x80) {
			line[l++] = c;
			while ((rd_title[i + 1] & 0xc0) == 0x80 && l < sizeof line - 8)
				line[l++] = rd_title[++i];
		} else if (c >= 0x80) {
			line[l++] = 0xc0 | c >> 6;
			line[l++] = 0x80 | (c & 63);
		} else
			line[l++] = c;
	}
	line[l] = 0;
	{
		char out[260];
		int m = snprintf(out, sizeof out, "R %s\n", line);
		if (write(3, out, m) < 0)
			return;
	}
}

static size_t rd_data(char *p, size_t s, size_t n, void *u)
{
	size_t k = s * n, i = 0;
	(void)u;
	if (!rd_metaint)
		return rd_out(p, k) ? 0 : k;
	while (i < k) {
		if (rd_left > 0) {
			size_t m = k - i < (size_t)rd_left ? k - i : (size_t)rd_left;
			if (rd_out(p + i, m))
				return 0;
			i += m;
			rd_left -= m;
		} else if (rd_mlen < 0) {
			rd_mlen = (unsigned char)p[i++] * 16;
			rd_mn = 0;
		} else if (rd_mn < rd_mlen) {
			if (rd_mn < (int)sizeof rd_meta - 1)
				rd_meta[rd_mn] = p[i];
			rd_mn++;
			i++;
		}
		if (rd_mlen >= 0 && rd_mn >= rd_mlen) {
			if (rd_mlen)
				rd_meta_done();
			rd_mlen = -1;
			rd_left = rd_metaint;
		}
	}
	return k;
}

static CURL *pd_c; /* podcast */
static long long pd_from = -1, pd_skip;
static int pd_head;

static size_t pd_data(char *p, size_t s, size_t n, void *u)
{
	size_t k = s * n, i = 0;
	(void)u;
	if (!pd_head) {
		char h[32];
		long code = 0;
		curl_off_t len = -1;
		curl_easy_getinfo(pd_c, CURLINFO_RESPONSE_CODE, &code);
		curl_easy_getinfo(pd_c, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &len);
		if (code != 206) /* il server manda tutto il file: l'inizio si butta */
			pd_skip = pd_from;
		snprintf(h, sizeof h, "%015lld\n", len <= 0 ? 0LL : (long long)len + (code == 206 ? pd_from : 0));
		pd_head = 1;
		if (rd_out(h, 16))
			return 0;
	}
	if (pd_skip > 0) {
		i = pd_skip < (long long)k ? (size_t)pd_skip : k;
		pd_skip -= i;
	}
	return rd_out(p + i, k - i) ? 0 : k;
}

static int radio_main(const char *proxy, const char *url, const char *from)
{
	struct curl_slist *hd = NULL, *ok = NULL;
	CURL *c;
	int r;

	signal(SIGPIPE, SIG_IGN);
	curl_global_init(CURL_GLOBAL_DEFAULT);
	c = curl_easy_init();
	if (c == NULL)
		return 1;
	if (from == NULL)
		hd = curl_slist_append(hd, "Icy-MetaData: 1");
	ok = curl_slist_append(ok, "ICY 200 OK");
	curl_easy_setopt(c, CURLOPT_URL, url);
	curl_easy_setopt(c, CURLOPT_PROXY, strcmp(proxy, "-") ? proxy : "");
	curl_easy_setopt(c, CURLOPT_HTTPHEADER, hd);
	curl_easy_setopt(c, CURLOPT_HTTP200ALIASES, ok);
	curl_easy_setopt(c, CURLOPT_USERAGENT, "ipad1-linux-radio/1.0");
	curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(c, CURLOPT_MAXREDIRS, 10L); /* i podcast passano da diversi contatori di ascolti */
	curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 12L);
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 500L);
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 20L);
	curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, rd_header);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, rd_data);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
	if (from != NULL) {
		static char range[32];
		pd_c = c;
		pd_from = atoll(from);
		if (pd_from > 0) {
			snprintf(range, sizeof range, "%lld-", pd_from);
			curl_easy_setopt(c, CURLOPT_RANGE, range);
		}
		curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, NULL);
		curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, pd_data);
	}
	if (getenv("METEO_CA"))
		curl_easy_setopt(c, CURLOPT_CAINFO, getenv("METEO_CA"));
	r = curl_easy_perform(c);
	curl_easy_cleanup(c);
	return r ? 1 : 0;
}

/* ------------------------------------------------------------ podcast */
/* la classifica italiana: i numeri dei podcast, separati da virgole */
static int tx_ptop(char *o, size_t n)
{
	const char *p = tx_in;
	size_t l = 0;
	int k = 0;

	o[0] = 0;
	while (k < 50 && (p = strstr(p, "\"im:id\":\"")) != NULL && l + 16 < n) {
		p += 9;
		if (k++)
			o[l++] = ',';
		while (isdigit((unsigned char)*p) && l + 2 < n)
			o[l++] = *p++;
		o[l] = 0;
	}
	return k;
}

static int tx_pcat(FILE *f)
{
	static char line[1400];
	const char *p = tx_in, *t;
	int k = 0;

	fprintf(f, "OK\n");
	while (k < 50 && (p = strstr(p, "\"wrapperType\"")) != NULL) {
		const char *next = strstr(p + 5, "\"wrapperType\""), *u = mt_key(p, "feedUrl");
		if (!next)
			next = tx_in + tx_n;
		t = mt_key(p, "collectionName");
		if (t && t < next && u && u < next && *u == '"') { /* senza indirizzo si ascolta solo dall'applicazione di Apple */
			tx_o = line;
			tx_om = 200;
			tx_ol = 0;
			tx_sp = 0;
			line[0] = 0;
			tx_json(t, 0, 0);
			if (tx_ol) {
				tx_om = sizeof line;
				tx_tab();
				tx_om = tx_ol + 160;
				t = mt_key(p, "artistName");
				if (t && t < next)
					tx_json(t, 0, 0);
				t = mt_key(p, "primaryGenreName");
				if (t && t < next && *t == '"') {
					tx_raw(" \xe2\x80\xa2 ");
					tx_json(t, 0, 0);
				}
				tx_om = sizeof line;
				tx_tab();
				tx_key(u);
				fprintf(f, "%s\n", line);
				k++;
			}
		}
		p = next;
	}
	return 0;
}

static int tx_secs(const char *s, const char *e) /* "3600", "45:10" o "01:47:28" */
{
	int v = 0, n = 0;

	if (e - s > 9 && !strncmp(s, "<![CDATA[", 9))
		s += 9;
	for (; s < e; s++)
		if (isdigit((unsigned char)*s))
			n = n < 1000000 ? n * 10 + *s - '0' : n;
		else if (*s == ':') {
			v = (v + n) * 60;
			n = 0;
		} else if (*s != ' ' && *s != '\n')
			break;
	return v + n;
}

static int tx_pfeed(FILE *f)
{
	static char line[2600];
	const char *end = tx_in + tx_n, *p = tx_in, *it, *a, *b, *fine;
	int latin = tx_latin1(), k = 0, other = 0;

	tx_year = 1;
	fprintf(f, "OK\n");
	while (k < 100 && (it = tx_tag(p, end, "item", &fine)) != NULL) {
		const char *ie = fine, *u, *q, *gt;
		char when[24] = "";
		int mp3;
		p = fine;
		if (fine >= end || !(a = tx_tag(it, ie, "title", &b)))
			continue;
		tx_o = line;
		tx_om = 260;
		tx_ol = 0;
		tx_sp = 0;
		line[0] = 0;
		tx_text(a, b, latin);
		tx_om = sizeof line;
		for (a = strstr(it, "<enclosure"), u = NULL; a && a < ie && !u; a = strstr(a + 5, "<enclosure"))
			u = a;
		gt = u ? strchr(u, '>') : NULL;
		if (!tx_ol || !gt || gt > ie)
			continue;
		q = strstr(u, "type=\"");
		mp3 = q && q < gt && (!strncmp(q + 6, "audio/mpeg", 10) || !strncmp(q + 6, "audio/mp3", 9));
		q = strstr(u, "url=\"");
		if (!q || q > gt || !(a = strchr(q += 5, '"')) || a - q > 480)
			continue;
		if (!mp3 && !((fine = strstr(q, ".mp3")) != NULL && fine < a)) { /* AAC o video: qui non si sentono */
			other++;
			continue;
		}
		tx_tab();
		while (q < a) {
			if (!strncmp(q, "&amp;", 5)) {
				tx_raw("&");
				q += 5;
			} else {
				char c[2] = {*q++, 0};
				if ((unsigned char)c[0] > 32)
					tx_raw(c);
			}
		}
		if ((a = tx_tag(it, ie, "pubDate", &b)) != NULL)
			tx_when(a, b, when, sizeof when);
		tx_tab();
		tx_raw(when);
		tx_tab();
		a = tx_tag(it, ie, "itunes:duration", &b);
		snprintf(when, sizeof when, "%d", a ? tx_secs(a, b) : 0);
		tx_raw(when);
		tx_tab();
		if ((a = tx_tag(it, ie, "description", &b)) != NULL || (a = tx_tag(it, ie, "itunes:summary", &b)) != NULL) {
			tx_om = tx_ol + 220;
			tx_html(a, b, latin);
		}
		fprintf(f, "%s\n", line);
		k++;
	}
	if (k)
		return 0;
	if (other)
		tx_why = "Questo podcast non è in MP3";
	return -1;
}

/* ------------------------------------------------------------ comandi */
int motore(int argc, char **argv)
{
	static char url[2048], ids[1000];
	const char *base = getenv("TESTO_POD"); /* solo per le prove dal PC */
	char *q;
	CURL *c;

	if (argc < 3)
		return 2;
	ipad_wait_net();
	if (!strcmp(argv[1], "radio"))
		return radio_main(argv[0], argv[2], argc > 3 ? argv[3] : NULL);
	if (argc != 4)
		return 2;
	c = tx_open(argv[0]);
	if (c == NULL)
		return mt_fail(argv[3], "Errore interno");
	if (!strcmp(argv[1], "pf")) {
		tx_stop = 900000; /* certi elenchi hanno migliaia di puntate: bastano le ultime */
		return tx_make(c, argv[2], argv[3], tx_pfeed);
	}
	if (!base)
		base = "https://itunes.apple.com";
	if (argv[2][0]) {
		q = curl_easy_escape(c, argv[2], 0);
		snprintf(url, sizeof url, "%s/search?media=podcast&country=IT&limit=50&term=%s", base, q);
		curl_free(q);
	} else {
		snprintf(url, sizeof url, "%s/it/rss/toppodcasts/limit=50/json", base);
		if (tx_get(c, url) || !tx_ptop(ids, sizeof ids))
			return mt_fail(argv[3], tx_net);
		snprintf(url, sizeof url, "%s/lookup?country=IT&id=%s", base, ids);
	}
	return tx_make(c, url, argv[3], tx_pcat);
}
