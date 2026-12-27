/* motore.c - Wiki: enciclopedia, dizionario e traduttore. Gira dentro il browser ("nsfb --app wiki ...", vedi ../../browser/app.h),
 * per usare la sua curl e i suoi certificati.
 *   PROXY wc TESTO USCITA          cerca su it.wikipedia.org: righe "titolo\tdescrizione"
 *   PROXY wp TITOLO USCITA         una voce: titolo e capoversi, "## " davanti ai sottotitoli
 *   PROXY dc|dp ...                lo stesso, nel dizionario it.wiktionary.org
 *   PROXY tr "it|en\nTESTO" USCITA traduce (al massimo 500 byte): righe "traduzione, testo di partenza"
 * PROXY "-" = diretti. Fuori va solo il testo cercato, con un nome di programma generico. GPL v2, come NetSurf. */
#include "testo.h"

static int tx_wsearch(FILE *f)
{
	const char *p = tx_in, *t, *d, *x;
	static char line[1200];
	int k = 0;

	fprintf(f, "OK\n");
	while (k < 20 && (p = strstr(p, "{\"id\":")) != NULL) {
		const char *next = strstr(p + 5, "{\"id\":");
		if (!next)
			next = tx_in + tx_n;
		t = mt_key(p, "title");
		if (t && t < next) {
			tx_o = line;
			tx_om = sizeof line;
			tx_ol = 0;
			tx_sp = 0;
			line[0] = 0;
			tx_json(t, 0, 0);
			if (tx_ol) {
				tx_tab();
				d = mt_key(p, "description");
				if (d && d < next && *d == '"')
					tx_json(d, 0, 0);
				else if ((x = mt_key(p, "excerpt")) != NULL && x < next) {
					tx_om = tx_ol + 160;
					if (tx_om > sizeof line)
						tx_om = sizeof line;
					tx_json(x, 0, 1);
				}
				tx_om = sizeof line;
				tx_tab();
				x = mt_key(p, "key");
				if (x && x < next)
					tx_key(x);
				fprintf(f, "%s\n", line);
				k++;
			}
		}
		p = next;
	}
	return 0;
}

/* la pronuncia in caratteri fonetici qui non si puo' disegnare: via, con le parentesi che restano vuote */
static void tx_afi(char *s)
{
	char *p, *q, *w;

	for (p = s; (p = strstr(p, "AFI: ")) != NULL;) {
		q = p + 5;
		if (*q != '/' && *q != '[') {
			p = q;
			continue;
		}
		q = strchr(q + 1, *q == '/' ? '/' : ']');
		if (q == NULL || q - p > 120 || memchr(p, '\n', q - p)) {
			p += 5;
			continue;
		}
		for (q++; *q == ',' || *q == ';' || *q == ' '; q++)
			;
		memmove(p, q, strlen(q) + 1);
	}
	for (w = p = s; *p;) { /* "()" sparisce, "(; " e ", )" si richiudono */
		if (*p == ',' || *p == ';' || *p == ' ') {
			for (q = p + 1; *q == ' ' || *q == ',' || *q == ';'; q++)
				;
			if (*q == ')') {
				p = q;
				continue;
			}
		}
		if (*p == ' ' && p[1] == ',') { /* la pronuncia tolta lascia "Paris ," */
			p++;
			continue;
		}
		if (*p != '(') {
			*w++ = *p++;
			continue;
		}
		for (q = p + 1; *q == ' ' || *q == ',' || *q == ';'; q++)
			;
		if (*q == ')') {
			p = q + 1;
			if (w > s && w[-1] == ' ' && (*p == ' ' || *p == ',' || *p == '.'))
				w--;
			continue;
		}
		*w++ = *p;
		p = q;
	}
	*w = 0;
}

static int tx_wpage(FILE *f, int dict)
{
	static const char *const stop[] = {"## Note", "## Bibliografia", "## Voci correlate", "## Altri progetti", "## Collegamenti esterni"};
	static char out[524288], title[300];
	const char *t = mt_key(tx_in, "title"), *x = mt_key(tx_in, "extract");
	char *l, *e, *pending = NULL;
	static const char *const via[] = {" (vai alla coniugazione)", " (approfondimento)", " (tassonomia)", " Vedi le traduzioni"};
	int ita = 0, skip = 0, v;

	if (!x)
		return -1;
	tx_o = title;
	tx_om = sizeof title;
	tx_ol = 0;
	tx_sp = 0;
	title[0] = 0;
	if (t)
		tx_json(t, 0, 0);
	tx_o = out;
	tx_om = sizeof out;
	tx_ol = 0;
	tx_sp = 0;
	out[0] = 0;
	tx_json(x, 1, 0);
	tx_afi(out);
	if (tx_ol < 2)
		return -1;
	for (v = 0; dict && v < (int)(sizeof via / sizeof via[0]); v++) /* rimandi che qui non servono */
		while ((l = strstr(out, via[v])) != NULL)
			memmove(l, l + strlen(via[v]), strlen(l + strlen(via[v])) + 1);
	fprintf(f, "OK\n%s\n", title);
	for (l = out; l && *l; l = e) {
		size_t n, i;
		e = strchr(l, '\n');
		if (e)
			*e++ = 0;
		n = strlen(l);
		if (!n)
			continue;
		if (dict && (!strncmp(l, "AA.VV., ", 8) || (e && !strncmp(e, "AA.VV., ", 8))))
			break; /* le fonti */
		if (n > 4 && l[0] == '=' && l[1] == '=') {	/* "== Storia ==" */
			int level2 = l[2] != '=';
			while (*l == '=' || *l == ' ')
				l++;
			n = strlen(l);
			while (n && (l[n - 1] == '=' || l[n - 1] == ' '))
				l[--n] = 0;
			if (dict && level2 && ita)
				break; /* la parola italiana basta: niente altre lingue */
			if (level2 && !strcmp(l, "Italiano"))
				ita = 1;
			for (i = 0; i < sizeof stop / sizeof stop[0]; i++)
				if (!strcmp(l, stop[i] + 3))
					break;
			if (i < sizeof stop / sizeof stop[0])
				break;
			pending = l; /* un titolo senza testo sotto non si scrive */
			skip = dict && !strcmp(l, "Pronuncia"); /* i segni della pronuncia non ci sono nei caratteri */
			continue;
		}
		if (skip)
			continue;
		if (pending) {
			fprintf(f, "## %s\n", pending);
			pending = NULL;
		}
		fprintf(f, "%s\n", l);
	}
	return 0;
}

/* ------------------------------------------------------------ Traduttore (api.mymemory.translated.net) */
/* righe "traduzione, testo di partenza": prima quella scelta dal servizio, poi le altre trovate nelle sue memorie */
static int tx_trad(FILE *f, const char *from)
{
	static char got[9][1600], line[2400];
	const char *p = strstr(tx_in, "\"responseData\""), *t, *s;
	int n = 0, i, k;

	if (p == NULL)
		return -1;
	t = mt_key(p, "translatedText");
	s = NULL;
	for (k = 0; k < 40 && n < 9; k++) {
		if (t != NULL && *t == '"') {
			tx_o = got[n];
			tx_om = sizeof got[n] - 8;
			tx_ol = 0;
			tx_sp = 0;
			got[n][0] = 0;
			tx_json(t, 0, 1);
			if (!strncmp(got[n], "MYMEMORY WARNING", 16))
				return tx_why = "Per oggi le traduzioni gratuite sono finite", -1;
			if (!strncmp(got[n], "QUERY LENGTH", 12) || !strncmp(got[n], "NO QUERY SPECIFIED", 18))
				return -1;
			for (i = 0; i < n && strcasecmp(got[i], got[n]); i++)
				;
			if (tx_ol && i == n) {
				tx_o = line;
				tx_om = sizeof line;
				tx_ol = 0;
				tx_sp = 0;
				line[0] = 0;
				if (s != NULL)
					tx_json(s, 0, 1);
				if (n == 0)
					fputs("OK\n", f);
				fprintf(f, "%s\t%s\n", got[n], s != NULL ? line : from);
				n++;
			}
		}
		p = strstr(p + 1, k ? "{\"id\":" : "\"matches\"");
		if (p != NULL && !k)
			p = strstr(p, "{\"id\":");
		if (p == NULL)
			break;
		t = mt_key(p, "translation");
		s = mt_key(p, "segment");
	}
	return n ? 0 : -1;
}

/* ------------------------------------------------------------ comandi */
static const char *wk_from; /* il testo da tradurre */
static int wk_voce(FILE *f) { return tx_wpage(f, 0); }
static int wk_parola(FILE *f) { return tx_wpage(f, 1); }
static int wk_trad(FILE *f) { return tx_trad(f, wk_from); }

int motore(int argc, char **argv)
{
	static char url[2048];
	const char *m, *arg, *base;
	char *q;
	CURL *c;

	if (argc != 4 || strlen(argv[1]) != 2)
		return 2;
	ipad_wait_net();
	m = argv[1];
	arg = argv[2];
	c = tx_open(argv[0]);
	if (c == NULL)
		return mt_fail(argv[3], "Errore interno");
	if (!strcmp(m, "tr")) {
		base = getenv("TESTO_TRAD"); /* solo per le prove dal PC */
		if (!base)
			base = "https://api.mymemory.translated.net";
		arg = strchr(arg, '\n') != NULL ? arg : "it|en\n";
		wk_from = strchr(arg, '\n') + 1;
		q = curl_easy_escape(c, wk_from, 0);
		snprintf(url, sizeof url, "%s/get?langpair=%.2s%%7C%.2s&q=%s", base, arg, arg + 3, q);
		curl_free(q);
		return tx_make(c, url, argv[3], wk_trad);
	}
	base = getenv("TESTO_WIKI"); /* solo per le prove dal PC */
	if (!base)
		base = m[0] == 'd' ? "https://it.wiktionary.org" : "https://it.wikipedia.org";
	q = curl_easy_escape(c, arg, 0);
	if (m[1] == 'c')
		snprintf(url, sizeof url, "%s/w/rest.php/v1/search/page?q=%s&limit=20", base, q);
	else
		snprintf(url, sizeof url, "%s/w/api.php?action=query&prop=extracts&explaintext=1&redirects=1&format=json&formatversion=2&titles=%s", base, q);
	curl_free(q);
	return tx_make(c, url, argv[3], m[1] == 'c' ? tx_wsearch : m[0] == 'd' ? wk_parola : wk_voce);
}
