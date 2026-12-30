/* trova.h - chi c'e' intorno: annunci multicast, presentazioni (/register) e, se il multicast non passa, un giro degli indirizzi della rete */
static int us = -1; static int fili_reg, giro;
static void presenta(struct js *r, struct in_addr ip, int porta, int tls, const char *vista)       /* una riga D: impronta, indirizzo, porta, http o https, tipo, nome */
{
    char n[200], t[20], f[80], b[INET_ADDRSTRLEN]; const char *q = vista && *vista ? vista : js_testo(js_in(r, "fingerprint"), "");
    if (!strcasecmp(q, impronta) || !*q) return;
    pulisci(n, sizeof n, js_testo(js_in(r, "alias"), ""), 0); pulisci(t, sizeof t, js_testo(js_in(r, "deviceType"), "desktop"), 0); pulisci(f, 67, q, 0);
    inet_ntop(AF_INET, &ip, b, sizeof b); dice("D\t%s\t%s\t%d\t%s\t%s\t%s", f, b, porta, tls ? "https" : "http", t, *n ? n : b);
}
struct dove { struct in_addr ip; int porta, tls; char imp[65]; };
static int dove_da(struct js *r, struct in_addr ip, struct dove *d)     /* indirizzo e porta come li dice un messaggio; l'indirizzo e' sempre quello vero */
{
    long long p = js_num(js_in(r, "port"), PORTA); if (p < 1 || p > 65535) return -1;
    d->ip = ip; d->porta = p; d->tls = strcmp(js_testo(js_in(r, "protocol"), "https"), "http") != 0; snprintf(d->imp, sizeof d->imp, "%s", js_testo(js_in(r, "fingerprint"), "")); return 0;
}
static void annuncia(int chiedo)
{
    struct sockaddr_in g = {.sin_family = AF_INET, .sin_port = htons(PORTA)}; char b[720]; inet_aton("224.0.0.167", &g.sin_addr);
    snprintf(b, sizeof b, "{%s}", info(chiedo)); pthread_mutex_lock(&mx_us); if (us >= 0) sendto(us, b, strlen(b), MSG_NOSIGNAL | MSG_DONTWAIT, (void *)&g, sizeof g); pthread_mutex_unlock(&mx_us);
}
static int saluta(const struct dove *d, int di)                         /* ci presentiamo; di: 1 = racconta chi ha risposto. 0 = ha risposto */
{
    char vista[65], b[720], *t = 0; struct con *c = apri(d->ip, d->porta, d->tls, d->imp, vista, 0); struct js_mem m; struct js *r; int ok = -1;
    if (!c) return -1;
    c->scade = ms() + 8000; snprintf(b, sizeof b, "{%s}", info(-1));
    if (!manda_testata(c, d->ip, d->porta, "register", strlen(b), "application/json") && !con_scrivi(c, b, strlen(b)) && risposta(c, &t, 16384) == 200) { ok = 0; if (di && t && (r = js_leggi(&m, t))) { if (r->t == '{') presenta(r, d->ip, d->porta, d->tls, vista); js_libera(&m); } }
    free(t); con_chiudi(c); return ok;
}
static void *f_saluta(void *p) { if (saluta(p, 0)) annuncia(0); free(p); __sync_fetch_and_sub(&fili_reg, 1); return 0; }
static void udp_arriva(void)
{
    char b[4096]; struct sockaddr_in a; socklen_t l = sizeof a; int n = recvfrom(us, b, sizeof b - 1, MSG_DONTWAIT, (void *)&a, &l); struct js_mem m; struct js *r; struct dove d, *q;
    if (n <= 0 || !vicino(a.sin_addr) || a.sin_addr.s_addr == IO) return;
    b[n] = 0; if (!(r = js_leggi(&m, b))) return;
    if (r->t == '{' && !dove_da(r, a.sin_addr, &d) && strcasecmp(d.imp, impronta)) {
        struct js *an = js_in(r, "announce"); presenta(r, a.sin_addr, d.porta, d.tls, 0);
        if (an && an->t == 't') {               /* chiede chi c'e': si risponde a lui, e se non ci si riesce a tutti */
            if (__sync_fetch_and_add(&fili_reg, 1) < 6 && (q = malloc(sizeof *q))) { *q = d; if (!filo(f_saluta, q)) { js_libera(&m); return; } free(q); }
            __sync_fetch_and_sub(&fili_reg, 1);
        }
    }
    js_libera(&m);
}
static void *f_giro(void *x)                    /* tutti gli indirizzi x.y.z.1-254, 32 per volta: chi ha la porta aperta si saluta */
{
    unsigned base = ntohl(IO) & ~255u, i, k; (void)x;
    for (i = 1; i < 255; i += 32) {
        struct pollfd p[32]; long fine = ms() + 700; int vivi = 0; unsigned char ok[32] = {0};
        for (k = 0; k < 32; k++) {
            struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(PORTA)}; a.sin_addr.s_addr = htonl(base + i + k); p[k].fd = -1; p[k].events = POLLOUT; p[k].revents = 0;
            if (i + k > 254 || a.sin_addr.s_addr == IO) continue;
            if ((p[k].fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) >= 0) { connect(p[k].fd, (void *)&a, sizeof a); vivi++; }
        }
        while (vivi > 0 && ms() < fine && poll(p, 32, fine - ms() > 0 ? fine - ms() : 0) > 0)
            for (k = 0; k < 32; k++) if (p[k].fd >= 0 && p[k].revents) { int e = 1; socklen_t l = sizeof e; getsockopt(p[k].fd, SOL_SOCKET, SO_ERROR, &e, &l); ok[k] = !e; close(p[k].fd); p[k].fd = -1; vivi--; }
        for (k = 0; k < 32; k++) if (p[k].fd >= 0) close(p[k].fd);
        for (k = 0; k < 32; k++) if (ok[k]) { struct dove d = {.porta = PORTA, .tls = 1}; d.ip.s_addr = htonl(base + i + k); if (saluta(&d, 1)) { d.tls = 0; saluta(&d, 1); } }
    }
    __atomic_store_n(&giro, 0, __ATOMIC_RELEASE); dice("C"); return 0;
}
static void *f_a_mano(void *p) { struct dove *d = p; if (saluta(d, 1)) { d->tls = 0; if (saluta(d, 1)) dice("E\tNessuno risponde a questo indirizzo"); } free(p); return 0; }
