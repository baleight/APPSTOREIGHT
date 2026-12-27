/* motore.c - Libri: la biblioteca di Project Gutenberg e gli EPUB. Gira dentro il browser ("nsfb --app libri ...", vedi ../../browser/app.h),
 * per usare la sua curl e i suoi certificati.
 *   PROXY lc TESTO USCITA          cerca (vuoto = i piu' letti in italiano): righe "titolo\tautore\tnumero"
 *   PROXY lb NUMERO USCITA         scarica un libro, gia' nel formato dell'app: un capoverso per riga, "# " davanti ai capitoli e
 *                                  "## " ai titoli minori
 *   - epub FILE USCITA             lo stesso, da un file EPUB: e' uno zip con dentro pagine HTML, che si leggono nell'ordine
 *                                  dell'indice (OPF). Niente rete
 * La prima riga di USCITA e' "OK" o "ERR motivo". PROXY "-" = diretti. Fuori va solo il testo cercato. GPL v2, come NetSurf. */
#include "testo.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <zlib.h>

#define EP_VOCI 6000
#define EP_FILE (12u << 20)	/* una pagina piu' grande di cosi' non e' un libro */
#define EP_TESTO (4u << 20)	/* quanto ne tiene il lettore */

static const uint8_t *ep_z;	/* lo zip */
static size_t ep_zl, ep_dir;	/* quanto e' lungo; dove comincia l'elenco dei file */
static unsigned ep_n;

static unsigned ep_16(size_t o) { return ep_z[o] | ep_z[o + 1] << 8; }
static uint32_t ep_32(size_t o) { return ep_16(o) | (uint32_t)ep_16(o + 2) << 16; }

static int ep_open(void)	/* l'elenco dei file, in fondo allo zip */
{
	size_t o;

	if (ep_zl < 22)
		return -1;
	for (o = ep_zl - 22; ep_32(o) != 0x06054b50; o--)
		if (o == 0 || ep_zl - o > 66000)
			return -1;
	ep_n = ep_16(o + 10);
	ep_dir = ep_32(o + 16);
	return ep_dir < o ? 0 : -1;
}

/* Il file NOME (o, se non c'e' uguale, scritto con altre maiuscole), finito con uno zero; da liberare. NULL se non si puo'. */
static char *ep_read(const char *nome, size_t *lung)
{
	size_t o, l = strlen(nome), found = 0;
	unsigned i, m;
	int giro;
	uint32_t cs, us, at;
	z_stream z;
	char *b;

	for (giro = 0; giro < 2 && !found; giro++)
		for (o = ep_dir, i = 0; i < ep_n && o + 46 <= ep_zl && ep_32(o) == 0x02014b50; i++) {
			unsigned nl = ep_16(o + 28);
			if (o + 46 + nl > ep_zl)
				break;
			if (nl == l && !(giro ? strncasecmp((const char *)ep_z + o + 46, nome, l) : memcmp(ep_z + o + 46, nome, l))) {
				found = o;
				break;
			}
			o += 46 + nl + ep_16(o + 30) + ep_16(o + 32);
		}
	if (!found || (ep_16(found + 8) & 1))	/* bit 0: cifrato */
		return NULL;
	m = ep_16(found + 10);
	cs = ep_32(found + 20);
	us = ep_32(found + 24);
	at = ep_32(found + 42);
	if (us > EP_FILE || (size_t)at + 30 > ep_zl || ep_32(at) != 0x04034b50)
		return NULL;
	o = (size_t)at + 30 + ep_16(at + 26) + ep_16(at + 28);
	if (o > ep_zl || cs > ep_zl - o || (m != 0 && m != 8) || (m == 0 && cs < us) || (b = malloc((size_t)us + 1)) == NULL)
		return NULL;
	if (m == 0)
		memcpy(b, ep_z + o, us);
	else {
		memset(&z, 0, sizeof z);
		z.next_in = (Bytef *)(ep_z + o);
		z.avail_in = cs;
		z.next_out = (Bytef *)b;
		z.avail_out = us;
		if (inflateInit2(&z, -15) != Z_OK) {
			free(b);
			return NULL;
		}
		inflate(&z, Z_FINISH);	/* un file rovinato: si tiene quello che c'e' */
		us -= z.avail_out;
		inflateEnd(&z);
	}
	b[us] = 0;
	*lung = us;
	return b;
}

/* ---- XML quanto basta: un marcatore alla volta */
static const char *ep_next(const char *p, const char *e, const char **nome, size_t *nl, const char **fine)	/* il prossimo <...>: nome senza prefisso */
{
	const char *a, *b;

	if (p < e && (p = memchr(p, '<', e - p)) != NULL) {
		if (e - p > 4 && !memcmp(p, "<!--", 4)) {	/* un commento conta come un marcatore qualunque */
			for (a = p + 4; a < e - 2 && memcmp(a, "-->", 3); a++)
				;
			*nome = p;
			*nl = 0;
			*fine = a < e - 2 ? a + 3 : e;
			return p;
		}
		b = memchr(p, '>', e - p);
		if (b == NULL)
			return NULL;
		for (a = p + 1; a < b && !isspace((unsigned char)*a) && !(*a == '/' && a > p + 1); a++)
			;
		*nome = p + 1;
		*nl = a - p - 1;
		for (; *nl && (a = memchr(*nome, ':', *nl)) != NULL; *nome = a + 1)
			*nl -= a + 1 - *nome;
		*fine = b + 1;
		return p;
	}
	return NULL;
}
static int ep_is(const char *n, size_t l, const char *tag) { return strlen(tag) == l && !strncasecmp(n, tag, l); }

static int ep_att(const char *p, const char *e, const char *nome, char *o, size_t max)	/* l'attributo NOME del marcatore fra P ed E */
{
	size_t l = strlen(nome), k = 0;
	char q;

	for (; p + l + 3 < e; p++)
		if (isspace((unsigned char)p[0]) && !strncasecmp(p + 1, nome, l)) {
			const char *s = p + 1 + l;
			while (s < e && isspace((unsigned char)*s))
				s++;
			if (s >= e || *s != '=')
				continue;
			for (s++; s < e && isspace((unsigned char)*s); s++)
				;
			if (s >= e || (*s != '"' && *s != '\''))
				continue;
			for (q = *s++; s < e && *s != q && k < max - 1; s++) {
				if (!strncmp(s, "&amp;", 5))
					s += 4, o[k++] = '&';
				else
					o[k++] = *s;
			}
			o[k] = 0;
			return 1;
		}
	o[0] = 0;
	return 0;
}

static void ep_path(char *o, size_t max, const char *dir, const char *href)	/* DIR/HREF, senza percentuali, ".." e "#..." */
{
	char t[600], *w = t, *s, *seg[64];
	int n = 0;
	unsigned x;

	if (href[0] != '/')
		w += snprintf(t, sizeof t, "%s", dir);
	for (; *href && *href != '#' && w < t + sizeof t - 1; href++)
		if (*href == '%' && isxdigit((unsigned char)href[1]) && isxdigit((unsigned char)href[2]) && sscanf(href + 1, "%2x", &x) == 1 && x)
			*w++ = x, href += 2;
		else
			*w++ = *href;
	*w = 0;
	for (s = strtok(t, "/"); s != NULL; s = strtok(NULL, "/")) {
		if (!strcmp(s, "..")) {
			if (n)
				n--;
		} else if (strcmp(s, ".") && n < 64)
			seg[n++] = s;
	}
	o[0] = 0;
	for (x = 0; (int)x < n; x++)
		if (strlen(o) + strlen(seg[x]) + 2 < max) {
			if (x)
				strcat(o, "/");
			strcat(o, seg[x]);
		}
}

static int ep_latin1(const char *b, size_t n)	/* la codifica dichiarata in testa */
{
	char t[400];
	size_t i;

	if (n > sizeof t - 1)
		n = sizeof t - 1;
	for (i = 0; i < n; i++)
		t[i] = b[i] ? tolower((unsigned char)b[i]) : ' ';
	t[n] = 0;
	return strstr(t, "iso-8859-1") != NULL || strstr(t, "windows-1252") != NULL;
}

/* ---- una pagina HTML */
static size_t ep_rig;		/* dove comincia la riga che si sta scrivendo */
static int ep_tit;		/* 1 un capitolo, 2 un titolo minore */
static size_t ep_ult;		/* l'ultimo titolo di capitolo, se dopo non c'e' ancora testo (+1); due di fila diventano uno */

static void ep_riga(void)	/* fine del capoverso */
{
	size_t l = tx_ol - ep_rig, seg = ep_tit == 1 ? 2 : 3;

	if (l == 0 || (l == 4 && !memcmp(tx_o + ep_rig, "\xe2\x80\xa2 ", 4))) {	/* niente, o un pallino che aspetta il suo testo */
		tx_sp = 0;
		return;
	}
	if (tx_ol + 16 < tx_om) {
		if (ep_tit && l < 300) {
			if (ep_tit == 1 && ep_ult == ep_rig && ep_rig > 0) {	/* "Capitolo 1", poi "Il viaggio" */
				memmove(tx_o + ep_rig + 2, tx_o + ep_rig, l + 1);
				memcpy(tx_o + ep_rig - 1, " - ", 3);
				tx_ol += 2;
			} else {
				memmove(tx_o + ep_rig + seg, tx_o + ep_rig, l + 1);
				memcpy(tx_o + ep_rig, ep_tit == 1 ? "# " : "## ", seg);
				tx_ol += seg;
			}
		} else if (tx_o[ep_rig] == '#') {	/* un # in testa alla riga sarebbe un titolo */
			memmove(tx_o + ep_rig + 1, tx_o + ep_rig, l + 1);
			tx_o[ep_rig] = ' ';
			tx_ol++;
		}
	}
	tx_nl();
	ep_rig = tx_ol;
	ep_ult = ep_tit == 1 ? tx_ol : 0;
}

static void ep_html(const char *b, size_t n)
{
	static const char *const blocchi[] = {"p", "div", "br", "li", "ul", "ol", "tr", "table", "blockquote", "section", "article", "header", "footer", "aside", "figure",
		"figcaption", "pre", "hr", "dt", "dd", "dl", "body", "center", "address", "nav", "main", "title"};
	static const char *const salta[] = {"head", "script", "style", "svg", "math", "rt", "rp"};
	const char *p = b, *e = b + n, *t, *nome, *fine, *via = NULL;	/* via: si e' dentro un elemento da saltare */
	size_t nl, i;
	int latin = ep_latin1(b, n), chiude;

	while (p < e) {
		t = ep_next(p, e, &nome, &nl, &fine);
		if (via == NULL && (t == NULL ? e : t) > p)
			tx_text(p, t == NULL ? e : t, latin);
		if (t == NULL)
			break;
		p = fine;
		chiude = nl > 0 && *nome == '/';
		if (chiude)
			nome++, nl--;
		for (i = 0; i < sizeof salta / sizeof salta[0]; i++)
			if (ep_is(nome, nl, salta[i])) {
				if (via == NULL && !chiude && fine[-2] != '/')
					via = salta[i];
				else if (chiude && via == salta[i])
					via = NULL;
			}
		if (via != NULL)
			continue;
		if (nl == 2 && (*nome == 'h' || *nome == 'H') && nome[1] >= '1' && nome[1] <= '6') {
			ep_riga();
			ep_tit = chiude ? 0 : nome[1] <= '2' ? 1 : 2;
			continue;
		}
		for (i = 0; i < sizeof blocchi / sizeof blocchi[0]; i++)
			if (ep_is(nome, nl, blocchi[i])) {
				if (ep_tit && ep_is(nome, nl, "br"))	/* un titolo su due righe */
					tx_sp = 1;
				else
					ep_riga();
				if (!chiude && ep_is(nome, nl, "li") && tx_ol == ep_rig)
					tx_raw("\xe2\x80\xa2 ");
				break;
			}
		if (ep_is(nome, nl, "td") || ep_is(nome, nl, "th"))
			tx_sp = 1;
	}
	ep_riga();
	ep_tit = 0;
}

static int ep_book(FILE *f)
{
	static struct { char id[80], href[360]; } *voce;
	char *c, *opf, dir[600], nome[600], a[600];
	const char *p, *e, *t, *n, *fine, *an, *b;
	size_t cl, ol, nl;
	int nv = 0, i, letti = 0, cifrato;

	if (ep_open())
		return -1;
	if ((c = ep_read("META-INF/container.xml", &cl)) == NULL)
		return -1;
	dir[0] = 0;
	for (p = c, e = c + cl; !dir[0] && (t = ep_next(p, e, &n, &nl, &fine)) != NULL; p = fine)
		if (ep_is(n, nl, "rootfile") && ep_att(t, fine, "full-path", a, sizeof a))
			ep_path(dir, sizeof dir, "", a);
	free(c);
	c = ep_read("META-INF/encryption.xml", &cl);	/* c'e' anche solo per i caratteri: conta se il testo non si legge */
	cifrato = c != NULL;
	free(c);
	if (!dir[0] || (opf = ep_read(dir, &ol)) == NULL || (voce = calloc(EP_VOCI, sizeof *voce)) == NULL)
		return -1;
	if ((c = strrchr(dir, '/')) != NULL)
		c[1] = 0;
	else
		dir[0] = 0;
	tx_om = EP_TESTO;
	if ((tx_o = malloc(tx_om)) == NULL)
		return -1;
	tx_ol = tx_sp = tx_o[0] = 0;
	tx_lib = 1;
	i = ep_latin1(opf, ol);
	if ((an = tx_tag(opf, opf + ol, "dc:title", &b)) != NULL && b > an) {
		tx_raw("# ");
		tx_text(an, b, i);
		tx_nl();
	}
	if ((an = tx_tag(opf, opf + ol, "dc:creator", &b)) != NULL && b > an) {
		tx_text(an, b, i);
		tx_nl();
	}
	ep_rig = tx_ol;
	for (p = opf, e = opf + ol; (t = ep_next(p, e, &n, &nl, &fine)) != NULL; p = fine)
		if (ep_is(n, nl, "item") && nv < EP_VOCI && ep_att(t, fine, "id", voce[nv].id, sizeof voce[0].id) && ep_att(t, fine, "href", voce[nv].href, sizeof voce[0].href))
			nv++;
	for (p = opf; (t = ep_next(p, e, &n, &nl, &fine)) != NULL; p = fine) {
		if (!ep_is(n, nl, "itemref") || !ep_att(t, fine, "idref", a, sizeof a))
			continue;
		for (i = 0; i < nv && strcmp(voce[i].id, a); i++)
			;
		if (i == nv)
			continue;
		ep_path(nome, sizeof nome, dir, voce[i].href);
		if ((c = ep_read(nome, &cl)) == NULL)
			continue;
		letti++;
		ep_html(c, cl);
		free(c);
	}
	free(opf);
	if (tx_ol < 40 || !letti)
		return cifrato ? -2 : -1;
	fputs("OK\n", f);
	return fwrite(tx_o, 1, tx_ol, f) == tx_ol ? 0 : -3;
}

static int epub_main(const char *file, const char *out)
{
	char tmp[600];
	struct stat st;
	FILE *f;
	int fd = open(file, O_RDONLY), r;

	if (fd < 0 || fstat(fd, &st) || st.st_size < 22 || st.st_size > (200 << 20))
		return mt_fail(out, "Questo libro non si può aprire");
	ep_zl = st.st_size;
	ep_z = mmap(NULL, ep_zl, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (ep_z == MAP_FAILED)
		return mt_fail(out, "Memoria insufficiente");
	snprintf(tmp, sizeof tmp, "%s~", out);
	if ((f = fopen(tmp, "w")) == NULL)
		return 1;
	r = ep_book(f);
	if (fclose(f) != 0 && r == 0)
		r = -3;
	if (r) {
		unlink(tmp);
		return mt_fail(out, r == -2 ? "Questo libro è protetto: si legge solo con l'app di chi l'ha venduto" : r == -3 ? "Memoria piena" : "Questo libro non si può leggere");
	}
	return rename(tmp, out) ? 1 : 0;
}

/* ------------------------------------------------------------ libri di Project Gutenberg */
/* Il catalogo OPDS, quello fatto per i lettori di libri elettronici: "titolo\tautore\tnumero". */
static int tx_catalog(FILE *f)
{
	const char *end = tx_in + tx_n, *p = tx_in, *it, *a, *b, *fine;
	static char line[600];
	int k = 0;

	fprintf(f, "OK\n");
	while (k < 25 && (it = tx_tag(p, end, "entry", &fine)) != NULL) {
		const char *ie = fine, *n;
		int id = 0;
		p = fine;
		a = tx_tag(it, ie, "id", &b);
		n = a ? strstr(a, "/ebooks/") : NULL;
		if (n && n < b)
			id = atoi(n + 8);
		if (id <= 0 || !(a = tx_tag(it, ie, "title", &b))) /* autori e argomenti non sono libri */
			continue;
		tx_o = line;
		tx_om = 260;
		tx_ol = 0;
		tx_sp = 0;
		line[0] = 0;
		tx_text(a, b, 0);
		if (tx_ol > 10 && !strcmp(line + tx_ol - 10, " (Italian)"))
			tx_ol -= 10;
		while (tx_ol && (line[tx_ol - 1] == '.' || line[tx_ol - 1] == ' '))
			tx_ol--;
		line[tx_ol] = 0;
		if (!tx_ol)
			continue;
		tx_om = 420;
		tx_tab();
		if ((a = tx_tag(it, ie, "content", &b)) != NULL && !(b - a > 9 && !strncmp(b - 9, "downloads", 9))) /* senza autore c'e' il numero dei lettori */
			tx_text(a, b, 0);
		fprintf(f, "%s\t%d\n", line, id);
		k++;
	}
	return k;
}

/* Un pezzo di testo semplice, senza i segni del corsivo ("_cosi'_"). */
static void tx_plain(const char *s, const char *end)
{
	const unsigned char *p = (const unsigned char *)s, *e = (const unsigned char *)end;
	while (p < e) {
		if (*p == '_')
			p++;
		else
			tx_cp(tx_utf8(&p, e, 0));
	}
}

/* Le righe sono spezzate a 72 caratteri, con una riga vuota fra i capoversi e quattro prima dei capitoli. Qui un capoverso
 * diventa una riga, i versi restano com'erano, "# " apre un capitolo e "## " un titolo minore. */
/* l'ultima parola e' un numero, anche romano: "Canto I", "CAPITOLO 3.", "XII" */
static int tx_num(const char *s)
{
	size_t n = strlen(s), i;

	while (n && (s[n - 1] == '.' || s[n - 1] == ' '))
		n--;
	for (i = n; i && s[i - 1] != ' '; i--)
		;
	return n > i && (strspn(s + i, "IVXLC") >= n - i || strspn(s + i, "0123456789") >= n - i);
}
static int tx_book(FILE *f)
{
	static char *lines[4096];
	char *end = tx_in + tx_n, *p, *q, *e;
	char *title = NULL, *author = NULL;
	int blank = 0, n, i;
	size_t since = 0, m;

	for (p = tx_in; *p; p++)
		if (*p == '\r')
			*p = ' ';
	p = strstr(tx_in, "*** START OF");
	if (!p || !(p = strchr(p, '\n')))
		return -1;
	*p++ = 0;
	e = strstr(p, "*** END OF");
	if (e)
		*(end = e) = 0;
	if (end - p < 300)
		return -1;
	title = strstr(tx_in, "\nTitle: ");
	author = strstr(tx_in, "\nAuthor: ");
	tx_om = 3 * (size_t)(end - p) / 2 + 65536;
	tx_o = malloc(tx_om);
	if (!tx_o)
		return -1;
	tx_ol = 0;
	tx_sp = 0;
	tx_o[0] = 0;
	if (title) {
		tx_raw("# ");
		q = strchr(title + 8, '\n');
		tx_plain(title + 8, q ? q : title + 8 + strlen(title + 8));
		tx_nl();
	}
	if (author) {
		q = strchr(author + 9, '\n');
		tx_plain(author + 9, q ? q : author + 9 + strlen(author + 9));
		tx_nl();
		tx_nl();
	}
	while (p < end) {
		size_t len = 0, widest = 0, full = 0;
		int ind = 99, table = 0, level = 0, drop;
		char *s, *last;

		for (n = 0; p < end && n < (int)(sizeof lines / sizeof lines[0]); p = q ? q + 1 : end) { /* un blocco: fino alla riga vuota */
			q = memchr(p, '\n', end - p);
			if (q)
				*q = 0;
			for (s = p; *s == ' ' || *s == '\t'; s++)
				;
			if (!*s) {
				if (n) {
					if (q)
						*q = '\n'; /* la si riconta dopo */
					break;
				}
				blank++;
				continue;
			}
			if (s - p < ind)
				ind = s - p;
			for (last = s + strlen(s); last > s && last[-1] == ' '; last--)
				;
			*last = 0;
			m = last - s;
			len += m + 1;
			if (m > widest)
				widest = m;
			if (m >= 54)
				full++;
			if (strstr(s, "   "))
				table = 1;
			lines[n++] = s;
		}
		if (!n)
			break;
		s = lines[0];
		last = lines[n - 1] + strlen(lines[n - 1]) - 1;
		drop = (s[0] == '[' && (strstr(s, "llustrazion") || strstr(s, "llustration"))) || !strncasecmp(s, "Produced by ", 12); /* figure che non ci sono */
		if (drop) {
			blank = 0;
			continue;
		}
		if (n <= 3 && len <= 110 && blank >= 3 && !strchr(",;:", *last) && strncasecmp(s, "fine", 4) && (ind < 2 || since >= 400 || (n == 1 && len <= 50 && tx_num(s))))
			level = blank >= 4 ? 1 : 2;
		blank = 0;
		if (level) {
			if (tx_ol > 1 && tx_o[tx_ol - 1] == '\n' && tx_o[tx_ol - 2] == '\n')
				tx_ol--; /* lo spazio sopra i titoli lo mette il lettore */
			tx_raw(level == 1 ? "# " : "## ");
			tx_sp = 0;
			for (i = 0; i < n; i++) {
				tx_plain(lines[i], lines[i] + strlen(lines[i]));
				tx_sp = 1;
			}
			tx_nl();
			since = 0;
			continue;
		}
		tx_lib = 1;
		if (n > 1 && (table || (ind >= 2 && full * 4 < (size_t)(n - 1) * 3))) { /* versi, frontespizio, tabelle */
			for (i = 0; i < n; i++) {
				tx_plain(lines[i], lines[i] + strlen(lines[i]));
				tx_nl();
			}
		} else {
			for (i = 0; i < n; i++) {
				tx_plain(lines[i], lines[i] + strlen(lines[i]));
				tx_sp = 1;
			}
			tx_nl();
		}
		tx_lib = 0;
		tx_nl();
		since += len;
	}
	if (tx_ol < 300)
		return -1;
	fputs("OK\n", f);
	return fwrite(tx_o, 1, tx_ol, f) == tx_ol ? 0 : -1;
}

/* ------------------------------------------------------------ comandi */
static CURL *gu_c;
static char gu_url[2048];

static int gu_cerca(FILE *f)
{
	char *q;

	if (tx_catalog(f))
		return 0;
	q = strstr(gu_url, "+l.it");
	if (q == NULL)
		return -1;
	memmove(q, q + 5, strlen(q + 5) + 1); /* niente in italiano: si cerca in tutte le lingue */
	rewind(f);
	if (!tx_get(gu_c, gu_url))
		tx_catalog(f);
	return 0;
}

int motore(int argc, char **argv)
{
	const char *base = getenv("TESTO_LIBRI"); /* solo per le prove dal PC */
	char *q;
	int libro;

	if (argc != 4)
		return 2;
	if (!strcmp(argv[1], "epub"))
		return epub_main(argv[2], argv[3]);
	ipad_wait_net();
	libro = !strcmp(argv[1], "lb");
	if (!base)
		base = "https://www.gutenberg.org";
	gu_c = tx_open(argv[0]);
	if (gu_c == NULL)
		return mt_fail(argv[3], "Errore interno");
	curl_easy_setopt(gu_c, CURLOPT_TIMEOUT, 180L);
	q = curl_easy_escape(gu_c, argv[2], 0);
	if (libro)
		snprintf(gu_url, sizeof gu_url, "%s/ebooks/%s.txt.utf-8", base, q);
	else
		snprintf(gu_url, sizeof gu_url, "%s/ebooks/search.opds/?query=%s%sl.it+!cat.audio&sort_order=downloads", base, q, *q ? "+" : "");
	curl_free(q);
	if (libro)
		tx_net = "Questo libro non si può scaricare";
	return tx_make(gu_c, gu_url, argv[3], libro ? tx_book : gu_cerca);
}
