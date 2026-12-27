/* motore.c - Mappe: i riquadri e i luoghi di OpenStreetMap. Gira dentro il browser ("nsfb --app mappe ...", vedi ../../browser/app.h),
 * per usare la sua curl e i suoi certificati.
 *   PROXY CARTELLA
 * Resta acceso: dallo standard input legge "T z x y" (un riquadro),
 * "X" (lascia perdere quelli in coda) e "G testo" (cerca un luogo); sul descrittore 3 risponde "t z x y" (il riquadro e'
 * in CARTELLA/z_x_y, 256x256 pixel XRGB), "e z x y", "g X Y Z nome" (X e Y in pixel del mondo al livello 19, Z il
 * livello a cui mostrarlo) o "n motivo". PROXY "-" = diretti. Fuori vanno solo i riquadri guardati e il testo cercato,
 * con un nome di programma generico, come chiedono le regole di OpenStreetMap. GPL v2, come NetSurf. */
#include "rete.h"
#include <math.h>
#include <png.h>
#include <poll.h>

#define MQ 96
#define MW19 134217728.0 /* larghezza del mondo in pixel al livello 19 */
#define MPI 3.14159265358979323846

static unsigned char mq_in[300000]; /* un riquadro PNG, o la risposta della ricerca */
static size_t mq_n;

static size_t mq_data(char *p, size_t s, size_t n, void *u)
{
	size_t k = s * n;
	(void)u;
	if (k >= sizeof mq_in - mq_n)
		return 0; /* troppo grande: si interrompe */
	memcpy(mq_in + mq_n, p, k);
	mq_n += k;
	return k;
}

static void mq_reply(const char *s)
{
	size_t n = strlen(s);
	while (n) {
		ssize_t w = write(3, s, n);
		if (w <= 0)
			exit(0);
		s += w;
		n -= w;
	}
}

static int mq_get(CURL *c, const char *url)
{
	long code = 0;
	mq_n = 0;
	curl_easy_setopt(c, CURLOPT_URL, url);
	if (curl_easy_perform(c) != CURLE_OK)
		return -1;
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
	mq_in[mq_n] = 0;
	return code == 200 ? 0 : -1;
}

static int mq_tile(CURL *c, const char *base, const char *dir, int z, int x, int y)
{
	static unsigned char px[256 * 256 * 4];
	char url[256], path[256], tmp[264];
	png_image im;
	FILE *f;

	snprintf(url, sizeof url, "%s/%d/%d/%d.png", base, z, x, y);
	if (mq_get(c, url))
		return -1;
	memset(&im, 0, sizeof im);
	im.version = PNG_IMAGE_VERSION;
	if (!png_image_begin_read_from_memory(&im, mq_in, mq_n))
		return -1;
	if (im.width != 256 || im.height != 256) {
		png_image_free(&im);
		return -1;
	}
	im.format = PNG_FORMAT_BGRA;
	if (!png_image_finish_read(&im, NULL, px, 0, NULL))
		return -1;
	snprintf(path, sizeof path, "%s/%d_%d_%d", dir, z, x, y);
	snprintf(tmp, sizeof tmp, "%s~", path);
	f = fopen(tmp, "w");
	if (f == NULL)
		return -1;
	if (fwrite(px, 1, sizeof px, f) != sizeof px) {
		fclose(f);
		unlink(tmp);
		return -1;
	}
	fclose(f);
	return rename(tmp, path);
}

/* il valore che segue una chiave, anche se e' una stringa */
static double mq_num(const char *p)
{
	return p ? atof(p + (*p == '"')) : 0;
}

static double mq_wy(double lat)
{
	double r = (lat > 85 ? 85 : lat < -85 ? -85 : lat) * MPI / 180;
	return (1 - log(tan(MPI / 4 + r / 2)) / MPI) / 2 * MW19;
}

static void mq_search(CURL *c, const char *base, const char *what)
{
	static char url[1024], name[96], reply[200];
	const char *p, *lat, *lon, *bb;
	char *q, *comma;
	double x, y, w, h;
	int z = 16;

	q = curl_easy_escape(c, what, 0);
	snprintf(url, sizeof url, "%s/search?format=jsonv2&limit=1&accept-language=it&q=%s", base, q);
	curl_free(q);
	if (mq_get(c, url)) {
		mq_reply("n Non riesco a collegarmi\n");
		return;
	}
	p = (const char *)mq_in;
	lat = mt_key(p, "lat");
	lon = mt_key(p, "lon");
	if (lat == NULL || lon == NULL) {
		mq_reply("n Luogo non trovato\n");
		return;
	}
	x = (mq_num(lon) + 180) / 360 * MW19;
	y = mq_wy(mq_num(lat));
	mt_str(mt_key(p, "name"), name, sizeof name);
	if (!name[0]) {
		mt_str(mt_key(p, "display_name"), name, sizeof name);
		comma = strchr(name, ',');
		if (comma)
			*comma = 0;
	}
	bb = mt_key(p, "boundingbox"); /* [latitudine minima, massima, longitudine minima, massima] */
	if (bb && mt_item(bb, 3)) {
		w = (mq_num(mt_item(bb, 3)) - mq_num(mt_item(bb, 2))) / 360 * MW19;
		h = mq_wy(mq_num(mt_item(bb, 0))) - mq_wy(mq_num(mt_item(bb, 1)));
		for (z = 16; z > 3 && (w / (1 << (19 - z)) > 900 || h / (1 << (19 - z)) > 600); z--)
			;
	}
	snprintf(reply, sizeof reply, "g %d %d %d %s\n", (int)x, (int)y, z, name);
	mq_reply(reply);
}

static int mappa_main(const char *proxy, const char *dir)
{
	/* le variabili servono solo alle prove dal PC */
	const char *tiles = getenv("MAPPA_TILES"), *search = getenv("MAPPA_CERCA");
	static struct { int z, x, y; } q[MQ];
	static char in[4096], reply[64];
	int nq = 0, ni = 0;
	CURL *c;

	if (tiles == NULL)
		tiles = "https://tile.openstreetmap.org";
	if (search == NULL)
		search = "https://nominatim.openstreetmap.org";
	curl_global_init(CURL_GLOBAL_DEFAULT);
	c = curl_easy_init();
	if (c == NULL)
		return 1;
	curl_easy_setopt(c, CURLOPT_PROXY, strcmp(proxy, "-") ? proxy : "");
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, mq_data);
	curl_easy_setopt(c, CURLOPT_USERAGENT, "ipad1-linux-mappe/1.0");
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
	curl_easy_setopt(c, CURLOPT_TIMEOUT, 25L);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
	if (getenv("METEO_CA"))
		curl_easy_setopt(c, CURLOPT_CAINFO, getenv("METEO_CA"));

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
				int z, x, y;
				*e = 0;
				if (s[0] == 'X')
					nq = 0;
				else if (s[0] == 'G' && s[1] == ' ')
					mq_search(c, search, s + 2);
				else if (nq < MQ && sscanf(s, "T %d %d %d", &z, &x, &y) == 3) {
					q[nq].z = z;
					q[nq].x = x;
					q[nq++].y = y;
				}
			}
			ni -= s - in;
			memmove(in, s, ni);
			if (ni == (int)sizeof in - 1)
				ni = 0;
			continue; /* prima tutti i comandi arrivati, poi i riquadri */
		}
		if (nq) {
			int z = q[0].z, x = q[0].x, y = q[0].y;
			memmove(q, q + 1, --nq * sizeof q[0]);
			snprintf(reply, sizeof reply, "%c %d %d %d\n", mq_tile(c, tiles, dir, z, x, y) ? 'e' : 't', z, x, y);
			mq_reply(reply);
		}
	}
	curl_easy_cleanup(c);
	return 0;
}

int motore(int argc, char **argv)
{
	if (argc != 2)
		return 2;
	ipad_wait_net();
	return mappa_main(argv[0], argv[1]);
}
