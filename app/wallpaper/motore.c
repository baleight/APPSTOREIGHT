/* motore.c - Wallpaper: le immagini dal sito dello Studio Ghibli. Gira dentro il browser ("nsfb --app wallpaper ...", vedi ../../browser/app.h),
 * per usare la sua curl e i suoi certificati, e nella sua gabbia.
 *   PROXY CARTELLA
 * Resta acceso: dallo standard input legge "M nome" (una miniatura), "J nome" (l'immagine intera, prima di tutto il resto) e "X" (lascia
 * perdere quelle in coda); sul descrittore 3 risponde "m nome" (e' in CARTELLA/nome.png), "j nome" (CARTELLA/nome.jpg) o "e nome". PROXY "-" =
 * diretti. Al sito va solo il nome dell'immagine che si guarda, con un nome di programma generico. GPL v2, come NetSurf. */
#include "rete.h"
#include <poll.h>

#define WQ 64
#define WMAX 4000000

static unsigned char *wq_in;
static size_t wq_n;

static size_t wq_data(char *p, size_t s, size_t n, void *u)
{
	size_t k = s * n;
	(void)u;
	if (k > WMAX - wq_n)
		return 0; /* troppo grande: si interrompe */
	memcpy(wq_in + wq_n, p, k);
	wq_n += k;
	return k;
}

static void wq_reply(char c, const char *nome)
{
	char b[80];
	int n = snprintf(b, sizeof b, "%c %s\n", c, nome);
	if (write(3, b, n) != n)
		exit(0);
}

static int wq_get(CURL *c, const char *base, const char *dir, const char *nome, int intera)
{
	char url[300], path[300], tmp[310];
	long code = 0;
	FILE *f;

	wq_n = 0;
	snprintf(url, sizeof url, intera ? "%s/%s.jpg" : "%s/thumb-%s.png", base, nome);
	curl_easy_setopt(c, CURLOPT_URL, url);
	if (curl_easy_perform(c) != CURLE_OK)
		return -1;
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
	if (code != 200 || wq_n < 100 || memcmp(wq_in, intera ? "\xff\xd8" : "\x89P", 2))
		return -1;
	snprintf(path, sizeof path, "%s/%s.%s", dir, nome, intera ? "jpg" : "png");
	snprintf(tmp, sizeof tmp, "%s~", path);
	f = fopen(tmp, "w");
	if (f == NULL)
		return -1;
	if (fwrite(wq_in, 1, wq_n, f) != wq_n || fclose(f)) {
		unlink(tmp);
		return -1;
	}
	return rename(tmp, path);
}

static int buono(const char *s) /* un nome di elenco.h: solo lettere e cifre */
{
	size_t i, n = strlen(s);
	for (i = 0; i < n; i++)
		if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9')))
			return 0;
	return n > 0 && n < 40;
}

int motore(int argc, char **argv)
{
	static struct { char nome[40]; int intera; } q[WQ];
	static char in[4096];
	const char *base = getenv("WALL_BASE"); /* serve solo alle prove dal PC */
	int nq = 0, ni = 0;
	CURL *c;

	if (argc != 2)
		return 2;
	if (base == NULL)
		base = "https://www.ghibli.jp/gallery";
	ipad_wait_net();
	curl_global_init(CURL_GLOBAL_DEFAULT);
	c = curl_easy_init();
	wq_in = malloc(WMAX);
	if (c == NULL || wq_in == NULL)
		return 1;
	curl_easy_setopt(c, CURLOPT_PROXY, strcmp(argv[0], "-") ? argv[0] : "");
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, wq_data);
	curl_easy_setopt(c, CURLOPT_USERAGENT, "ipad1-linux-wallpaper/1.1");
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
	curl_easy_setopt(c, CURLOPT_TIMEOUT, 40L);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);

	for (;;) {
		struct pollfd p = { 0, POLLIN, 0 };
		if (poll(&p, 1, nq ? 0 : -1) > 0) {
			char *s, *e;
			ssize_t r = read(0, in + ni, sizeof in - 1 - ni);
			if (r <= 0)
				break; /* l'app si e' chiusa */
			ni += r;
			in[ni] = 0;
			for (s = in; (e = strchr(s, '\n')); s = e + 1) {
				*e = 0;
				if (s[0] == 'X')
					nq = 0;
				else if ((s[0] == 'M' || s[0] == 'J') && s[1] == ' ' && buono(s + 2) && nq < WQ) {
					int i = s[0] == 'J' ? 0 : nq;
					if (i < nq)
						memmove(q + 1, q, nq * sizeof q[0]);
					strcpy(q[i].nome, s + 2);
					q[i].intera = s[0] == 'J';
					nq++;
				}
			}
			ni -= s - in;
			memmove(in, s, ni);
			if (ni == (int)sizeof in - 1)
				ni = 0;
			continue; /* prima tutti i comandi arrivati, poi le immagini */
		}
		if (nq) {
			char nome[40];
			int intera = q[0].intera;
			strcpy(nome, q[0].nome);
			memmove(q, q + 1, --nq * sizeof q[0]);
			wq_reply(wq_get(c, base, argv[1], nome, intera) ? 'e' : intera ? 'j' : 'm', nome);
		}
	}
	curl_easy_cleanup(c);
	return 0;
}
