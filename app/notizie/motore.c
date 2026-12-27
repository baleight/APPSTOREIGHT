/* motore.c - Notizie. Gira dentro il browser ("nsfb --app notizie ...", vedi ../../browser/app.h),
 * per usare la sua curl e i suoi certificati.
 *   PROXY rss INDIRIZZO USCITA     il notiziario (RSS o Atom): righe "titolo\tindirizzo\tquando\tsommario"
 *   PROXY art INDIRIZZO USCITA     una notizia: titolo e capoversi, come "Leggi" di Internet
 * PROXY "-" = diretti. Fuori va solo l'indirizzo chiesto. GPL v2, come NetSurf. */
#include "testo.h"

static int tx_rss(FILE *f)
{
	const char *end = tx_in + tx_n, *p = tx_in, *it, *a, *b, *fine;
	int latin = tx_latin1(), k = 0, atom = 0;
	static char line[4096];
	const char *tag = "item";

	if (!tx_tag(p, end, "item", &fine)) {
		tag = "entry";
		atom = 1;
	}
	fprintf(f, "OK\n");
	while (k < 60 && (it = tx_tag(p, end, tag, &fine)) != NULL) {
		const char *ie = fine;
		char when[24] = "";
		p = fine;
		tx_o = line;
		tx_om = sizeof line;
		tx_ol = 0;
		line[0] = 0;
		tx_sp = 0;
		if (!(a = tx_tag(it, ie, "title", &b)))
			continue;
		tx_om = 300;
		tx_text(a, b, latin);
		tx_om = sizeof line;
		if (!tx_ol)
			continue;
		tx_tab();
		if (atom) {
			const char *l = strstr(it, "<link");
			while (l && l < ie) {
				const char *h = strstr(l, "href=\""), *gt = strchr(l, '>');
				if (h && gt && h < gt) {
					const char *q = strchr(h + 6, '"');
					if (q) {
						tx_sp = 0;
						tx_text(h + 6, q, 0);
					}
					break;
				}
				l = strstr(l + 5, "<link");
			}
		} else if ((a = tx_tag(it, ie, "link", &b)) != NULL) {
			while (a < b && (*a == ' ' || *a == '\n' || *a == '\r' || *a == '\t'))
				a++;
			if (b - a > 9 && !memcmp(a, "<![CDATA[", 9))
				a += 9;
			tx_sp = 0;
			while (a < b && *a != ' ' && *a != '\n' && *a != '\r' && *a != '<' && strncmp(a, "]]>", 3)) {
				if (!strncmp(a, "&amp;", 5)) {
					tx_raw("&");
					a += 5;
				} else {
					char c[2] = {*a++, 0};
					tx_raw(c);
				}
			}
		}
		if ((a = tx_tag(it, ie, atom ? "published" : "pubDate", &b)) != NULL || (a = tx_tag(it, ie, atom ? "updated" : "dc:date", &b)) != NULL)
			tx_when(a, b, when, sizeof when);
		tx_tab();
		tx_raw(when);
		tx_tab();
		if ((a = tx_tag(it, ie, atom ? "summary" : "description", &b)) != NULL) {
			size_t stop = tx_ol + 600;
			tx_om = stop < sizeof line ? stop : sizeof line;
			tx_html(a, b, latin);
			tx_om = sizeof line;
		}
		fprintf(f, "%s\n", line);
		k++;
	}
	return k ? 0 : -1;
}

int motore(int argc, char **argv)
{
	if (argc != 4)
		return 2;
	ipad_wait_net();
	if (strcmp(argv[1], "rss"))
		return testo_main(argv[0], argv[2], argv[3]);
	return tx_make(tx_open(argv[0]), argv[2], argv[3], tx_rss);
}
