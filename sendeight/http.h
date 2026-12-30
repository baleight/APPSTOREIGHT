/* http.h - quel tanto di HTTP/1.1 che serve: una richiesta per collegamento, corpi con Content-Length o a pezzi (chunked), tempi e misure con un limite */
#define TESTATA 8192
struct con { int fd; SSL *l; long scade; int n, da; char b[TESTATA + 1]; };     /* scade: oltre quest'ora si chiude, qualunque cosa faccia l'altro (0 = mai) */
struct corpo { long long resto; int pezzi, fine; };                             /* resto: quanto manca, o quanto manca al pezzo */
struct richiesta { char metodo[8], via[1024]; struct corpo c; int codice; };
static void con_tempo(int s, int sec) { struct timeval t = {sec, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); }
static int con_grezzo(struct con *c, void *b, int n)
{
    int r;
    if (c->scade && ms() > c->scade) return -1;
    do r = c->l ? SSL_read(c->l, b, n) : recv(c->fd, b, n, 0); while (!c->l && r < 0 && errno == EINTR);
    if (r <= 0 && c->l) return SSL_get_error(c->l, r) == SSL_ERROR_ZERO_RETURN ? 0 : -1;
    return r;
}
static int con_leggi(struct con *c, void *b, int n)
{
    if (c->da < c->n) { if (n > c->n - c->da) n = c->n - c->da; memcpy(b, c->b + c->da, n); c->da += n; return n; }
    return con_grezzo(c, b, n);
}
static int con_scrivi(struct con *c, const void *b, int n)
{
    const char *p = b; int r;
    while (n > 0) { r = c->l ? SSL_write(c->l, p, n) : send(c->fd, p, n, MSG_NOSIGNAL); if (r <= 0) return -1; p += r; n -= r; }
    return 0;
}
static void con_chiudi(struct con *c) { if (c->l) { SSL_shutdown(c->l); SSL_free(c->l); } if (c->fd >= 0) close(c->fd); free(c); }

/* legge fino alla riga vuota; in *t la testata, che finisce con uno zero. Quello che c'e' dopo resta per il corpo */
static char *testata(struct con *c)
{
    char *e; int r;
    for (;;) {
        c->b[c->n] = 0;
        if ((e = strstr(c->b, "\r\n\r\n"))) { e[2] = 0; c->da = e + 4 - c->b; return c->b; }
        if (memchr(c->b, 0, c->n)) return 0;    /* dopo la riga vuota gli zeri vanno bene: e' gia' il corpo */
        if (c->n >= TESTATA || (r = con_grezzo(c, c->b + c->n, TESTATA - c->n)) <= 0) return 0;
        c->n += r;
    }
}
static int campo(const char *t, const char *nome, char *o, int max)     /* il valore di un'intestazione; -1 se c'e' due volte */
{
    int l = strlen(nome), n = 0; const char *p = t, *e;
    while ((p = strstr(p, "\r\n"))) {
        p += 2; if (strncasecmp(p, nome, l) || p[l] != ':') continue;
        if (n++) return -1;
        p += l + 1; while (*p == ' ' || *p == '\t') p++;
        e = strstr(p, "\r\n"); if (!e) return -1;
        while (e > p && (e[-1] == ' ' || e[-1] == '\t')) e--;
        if (e - p >= max) return -1;
        memcpy(o, p, e - p); o[e - p] = 0;
    }
    return n;
}
static int corpo_da(const char *t, struct corpo *k, int senno)          /* senno: 1 = senza misura il corpo arriva fino alla chiusura (le risposte) */
{
    char v[40], w[40]; int a = campo(t, "Content-Length", v, sizeof v), b = campo(t, "Transfer-Encoding", w, sizeof w);
    memset(k, 0, sizeof *k);
    if (a < 0 || b < 0 || (a && b)) return -1;                          /* tutte e due: e' il trucco di chi vuole infilare una seconda richiesta */
    if (b) { if (strcasecmp(w, "chunked")) return -1; k->pezzi = 1; return 0; }
    if (a) { if (!*v || strlen(v) > 15 || v[strspn(v, "0123456789")]) return -1; k->resto = atoll(v); k->fine = !k->resto; return 0; }
    if (senno) k->resto = 1LL << 40; else k->fine = 1;
    return 0;
}
static int riga_corta(struct con *c, char *o, int max) { int n = 0; char x; while (con_leggi(c, &x, 1) == 1) { if (x == '\n') { if (n && o[n - 1] == '\r') n--; o[n] = 0; return n; } if (n >= max - 1) return -1; o[n++] = x; } return -1; }
static int corpo_leggi(struct con *c, struct corpo *k, void *b, int n)  /* 0 = finito, -1 = rotto */
{
    char r[80]; int i;
    if (k->fine) return 0;
    if (k->pezzi && !k->resto) {
        if (k->pezzi == 2 && riga_corta(c, r, sizeof r) != 0) return -1;
        if ((i = riga_corta(c, r, sizeof r)) <= 0 || !strspn(r, "0123456789abcdefABCDEF") || strspn(r, "0123456789abcdefABCDEF") > 10) return -1;
        k->pezzi = 2; k->resto = strtoll(r, 0, 16);
        if (!k->resto) { for (i = 0; i < 20; i++) { int l = riga_corta(c, r, sizeof r); if (l < 0) return -1; if (!l) { k->fine = 1; return 0; } } return -1; }
    }
    if (n > k->resto) n = k->resto;
    if ((i = con_leggi(c, b, n)) <= 0) return i == 0 && k->resto > 1LL << 39 ? 0 : -1;
    k->resto -= i; if (!k->resto && !k->pezzi) k->fine = 1;
    return i;
}
static char *corpo_testo(struct con *c, struct corpo *k, int max)       /* tutto in memoria, con uno zero in fondo; 0 = troppo o rotto */
{
    int n = 0, r, cap = 4096; char *b = malloc(cap + 1), *q;
    while (b && (r = corpo_leggi(c, k, b + n, cap - n)) != 0) {
        if (r < 0) { free(b); return 0; }
        if ((n += r) == cap) { if (cap >= max || !(q = realloc(b, (cap *= 2) + 1))) { free(b); return 0; } b = q; }
    }
    if (b) { b[n] = 0; if (memchr(b, 0, n)) { free(b); return 0; } }
    return b;
}
static void rispondi(struct con *c, int codice, const char *corpo)
{
    char t[200]; int n = corpo ? strlen(corpo) : 0;
    snprintf(t, sizeof t, "HTTP/1.1 %d %s\r\nContent-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", codice, codice < 300 ? "OK" : "No", n);
    if (codice == 204) snprintf(t, sizeof t, "HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n");
    if (!con_scrivi(c, t, strlen(t)) && n && codice != 204) con_scrivi(c, corpo, n);
}
static int richiesta(struct con *c, struct richiesta *q)                /* 0 = buona */
{
    char *t = testata(c), *a, *b, v[40];
    if (!t || !(a = strchr(t, ' ')) || a - t > 7 || !(b = strchr(++a, ' ')) || b - a >= (int)sizeof q->via || strncmp(b, " HTTP/1.", 8)) return -1;
    memcpy(q->metodo, t, a - 1 - t); q->metodo[a - 1 - t] = 0; memcpy(q->via, a, b - a); q->via[b - a] = 0;
    if (corpo_da(t, &q->c, 0)) return -1;
    if (campo(t, "Expect", v, sizeof v) == 1 && !strcasecmp(v, "100-continue")) con_scrivi(c, "HTTP/1.1 100 Continue\r\n\r\n", 25);
    return 0;
}
/* si e' risposto prima che l'altro finisse di mandare: se si chiudesse subito, la risposta andrebbe persa insieme al collegamento */
static void scola(struct con *c, struct corpo *k)
{
    char *b = malloc(PEZZO); int n = 0, r; if (!b) return;
    if (c->l) SSL_shutdown(c->l); else shutdown(c->fd, SHUT_WR);
    con_tempo(c->fd, 2); c->scade = ms() + 3000; while (n < 8 << 20 && (r = recv(c->fd, b, PEZZO, 0)) > 0 && ms() < c->scade) n += r;
    free(b); (void)k;
}
static int parametro(const char *via, const char *nome, char *o, int max)       /* ?nome=valore, coi %XX sciolti */
{
    const char *p = strchr(via, '?'); int l = strlen(nome), n = 0;
    while (p) {
        p++;
        if (!strncmp(p, nome, l) && p[l] == '=') {
            for (p += l + 1; *p && *p != '&'; p++) { int c = (unsigned char)*p; if (c == '%') { char h[3] = {p[1], p[1] ? p[2] : 0, 0}; if (strspn(h, "0123456789abcdefABCDEF") != 2) return 0; c = strtol(h, 0, 16); p += 2; } if (!c || n >= max - 1) return 0; o[n++] = c; }
            o[n] = 0; return 1;
        }
        p = strchr(p, '&');
    }
    return 0;
}

/* ---- noi che chiamiamo */
static int chiama(struct in_addr ip, int porta, int attesa)             /* un collegamento, con un tempo massimo */
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(porta), .sin_addr = ip}; struct pollfd p; int e = 0, s; socklen_t l = sizeof e;
    if (!vicino(ip) || ip.s_addr == IO || (s = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) < 0) return -1;
    p.fd = s; p.events = POLLOUT;
    if (connect(s, (void *)&a, sizeof a) && (errno != EINPROGRESS || poll(&p, 1, attesa) != 1 || getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &l) || e)) { close(s); return -1; }
    fcntl(s, F_SETFL, 0); return s;
}
/* imp: l'impronta che deve avere (vuota: non si sa); vista: quella che ha. 0 = non risponde, o non e' lui (*finto) */
static struct con *apri(struct in_addr ip, int porta, int tls, const char *imp, char *vista, int *finto)
{
    struct con *c; int s = chiama(ip, porta, 4000); X509 *x; unsigned char h[32]; unsigned n = 32; char v[65] = "";
    if (s < 0) return 0;
    if (!(c = calloc(1, sizeof *c))) { close(s); return 0; }
    c->fd = s; con_tempo(s, 10);
    if (tls) {
        if (!(c->l = SSL_new(cx_cli)) || !SSL_set_fd(c->l, s) || SSL_connect(c->l) != 1) goto no;
        if (!(x = SSL_get1_peer_certificate(c->l))) goto no;
        X509_digest(x, EVP_sha256(), h, &n); X509_free(x); esadecimale(v, h, 32);
        if (imp && strlen(imp) == 64 && strcasecmp(imp, v)) { if (finto) *finto = 1; goto no; }
    }
    if (vista) strcpy(vista, v);
    return c;
no: con_chiudi(c); return 0;
}
static int manda_testata(struct con *c, struct in_addr ip, int porta, const char *via, long long lungo, const char *tipo)
{
    char t[1600]; snprintf(t, sizeof t, "POST " API "%s HTTP/1.1\r\nHost: %s:%d\r\nContent-Type: %s\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n", via, inet_ntoa(ip), porta, tipo, lungo);
    return con_scrivi(c, t, strlen(t));
}
static int risposta(struct con *c, char **corpo, int max)               /* il codice, o -1 */
{
    char *t; struct corpo k; int n;
    do { c->n -= c->da; memmove(c->b, c->b + c->da, c->n); c->da = 0; if (!(t = testata(c)) || strncmp(t, "HTTP/1.", 7) || strlen(t) < 12) return -1; n = atoi(t + 9); } while (n == 100);
    if (corpo) { *corpo = 0; if (n == 204 || corpo_da(t, &k, 1) || !(*corpo = corpo_testo(c, &k, max))) *corpo = 0; }
    return n;
}
