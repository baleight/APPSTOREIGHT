/* manda.h - mandare i file scelti, o un testo: si chiede il permesso, poi un file per volta */
static struct {
    int va, stop, n, fd; char ses[200]; struct dove d; long long tot, fatto;            /* fd: il collegamento di adesso + 1, per interromperlo */
    struct manf { int fd; char nome[256], *testo; long long peso; } f[FILE_MAX];
} M;
static void man_vuota(void) { int i; for (i = 0; i < M.n; i++) { if (M.f[i].fd >= 0) close(M.f[i].fd); free(M.f[i].testo); } M.n = 0; }       /* con mx preso, e niente in corso */
static void man_stop(void) { if (M.va) { M.stop = 1; if (M.fd) shutdown(M.fd - 1, SHUT_RDWR); } }
static int manda_ferma(const char *id, struct in_addr ip) { if (!M.va || ip.s_addr != M.d.ip.s_addr || strcmp(id, M.ses)) return 0; man_stop(); M.stop = 2; return 1; }
static struct con *man_apri(int *finto)
{
    struct con *c = apri(M.d.ip, M.d.porta, M.d.tls, M.d.imp, 0, finto);
    pthread_mutex_lock(&mx); if (c && M.stop) { con_chiudi(c); c = 0; } if (c) M.fd = c->fd + 1; pthread_mutex_unlock(&mx); return c;
}
static void man_chiudi(struct con *c) { pthread_mutex_lock(&mx); M.fd = 0; pthread_mutex_unlock(&mx); if (c) con_chiudi(c); }
static const char *tipo_di(const struct manf *f)
{
    static const char *const t[][2] = {{"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"png", "image/png"}, {"gif", "image/gif"}, {"mp4", "video/mp4"}, {"mp3", "audio/mpeg"}, {"pdf", "application/pdf"}, {"txt", "text/plain"}, {"epub", "application/epub+zip"}};
    const char *e = strrchr(f->nome, '.'); unsigned i;
    if (f->testo) return "text/plain";
    for (i = 0; e && i < sizeof t / sizeof *t; i++) if (!strcasecmp(e + 1, t[i][0])) return t[i][1];
    return "application/octet-stream";
}
static void url(char *o, const char *s, int max) { int n = 0; for (; *s && n < max - 4; s++) if (strchr("-_.~", *s) || (*s >= '0' && *s <= '9') || ((*s | 32) >= 'a' && (*s | 32) <= 'z')) o[n++] = *s; else n += sprintf(o + n, "%%%02X", (unsigned char)*s); o[n] = 0; }
static void *f_manda(void *x)
{
    size_t cap = 2000, l; char *b = 0, *t = 0, *z = malloc(PEZZO), via[1400], u1[610], u2[610]; const char *no = "Non riuscito"; struct con *c = 0; struct js_mem m; struct js *r = 0, *fs, *k; int i, st, finto = 0; (void)x;
    for (i = 0; i < M.n; i++) cap += 6 * strlen(M.f[i].nome) + 300 + (M.f[i].testo ? 6 * strlen(M.f[i].testo) : 0);
    if (!z || !(b = malloc(cap))) { no = "Memoria finita"; goto fine; }
    l = sprintf(b, "{\"info\":{%s},\"files\":{", info(-1));
    for (i = 0; i < M.n; i++) {
        struct manf *f = M.f + i; l += sprintf(b + l, "%s\"f%d\":{\"id\":\"f%d\",\"fileName\":\"", i ? "," : "", i, i); l = js_scrivi(b + l, f->nome) - b; l += sprintf(b + l, "\",\"size\":%lld,\"fileType\":\"%s\"", f->peso, tipo_di(f));
        if (f->testo) { l += sprintf(b + l, ",\"preview\":\""); l = js_scrivi(b + l, f->testo) - b; b[l++] = '"'; }
        b[l++] = '}';
    }
    strcpy(b + l, "}}"); l += 2;
    if (!(c = man_apri(&finto))) { no = finto ? "Il dispositivo non è quello annunciato: cerca di nuovo" : "Il dispositivo non risponde"; goto fine; }
    con_tempo(c->fd, 180);                      /* di la' c'e' qualcuno che deve dire di si' */
    if (manda_testata(c, M.d.ip, M.d.porta, "prepare-upload", l, "application/json") || con_scrivi(c, b, l)) goto fine;
    st = risposta(c, &t, 256 << 10); man_chiudi(c); c = 0;
    if (st == 204) { no = 0; goto fine; }
    if (st != 200) { no = st == 403 ? "Rifiutato" : st == 401 ? "Il dispositivo chiede un PIN: toglilo per ricevere dall'iPad" : st == 409 ? "Il dispositivo è occupato" : st == 429 ? "Troppe richieste: riprova fra poco" : no; goto fine; }
    if (!t || !(r = js_leggi(&m, t)) || !(fs = js_in(r, "files")) || fs->t != '{' || !*js_testo(js_in(r, "sessionId"), "")) goto fine;
    pthread_mutex_lock(&mx); snprintf(M.ses, sizeof M.ses, "%s", js_testo(js_in(r, "sessionId"), "")); M.tot = 0;
    for (k = fs->figlio; k; k = k->dopo) if (k->k[0] == 'f' && (i = atoi(k->k + 1)) >= 0 && i < M.n) M.tot += M.f[i].peso;
    pthread_mutex_unlock(&mx); url(u1, M.ses, sizeof u1); dice("V");
    for (k = fs->figlio; k; k = k->dopo) {
        struct manf *f; long long n = 0; char nm[8]; int g;
        if (k->k[0] != 'f' || (i = atoi(k->k + 1)) < 0 || i >= M.n || (snprintf(nm, sizeof nm, "f%d", i), strcmp(nm, k->k)) || k->t != '"') continue;
        f = M.f + i; url(u2, k->s, sizeof u2); snprintf(via, sizeof via, "upload?sessionId=%s&fileId=f%d&token=%s", u1, i, u2);
        if (!(c = man_apri(&finto))) { no = "Collegamento perso"; goto fine; }
        con_tempo(c->fd, 30); if (manda_testata(c, M.d.ip, M.d.porta, via, f->peso, tipo_di(f))) { no = "Collegamento perso"; goto fine; }
        while (n < f->peso) {
            g = f->peso - n > PEZZO ? PEZZO : f->peso - n;
            if (f->testo) memcpy(z, f->testo + n, g); else if ((g = pread(f->fd, z, g, n)) <= 0) { no = "Il file è cambiato mentre partiva"; goto fine; }
            if (con_scrivi(c, z, g)) break;     /* forse ha gia' risposto di no: si guarda sotto */
            n += g; pthread_mutex_lock(&mx); M.fatto += g; pthread_mutex_unlock(&mx);
        }
        st = risposta(c, 0, 0); man_chiudi(c); c = 0;
        if (st < 200 || st > 299 || n < f->peso) { no = st == 403 ? "Annullato dall'altro dispositivo" : st == 422 ? "Il file è arrivato rovinato" : "Collegamento perso"; goto fine; }
    }
    no = 0;
fine:
    if (c) man_chiudi(c);
    if (no && *M.ses && M.stop != 2 && (c = apri(M.d.ip, M.d.porta, M.d.tls, M.d.imp, 0, 0))) { url(u1, M.ses, sizeof u1); snprintf(via, sizeof via, "cancel?sessionId=%s", u1); con_tempo(c->fd, 3); if (!manda_testata(c, M.d.ip, M.d.porta, via, 0, "application/json")) risposta(c, 0, 0); con_chiudi(c); }
    if (r) js_libera(&m);
    free(t); free(b); free(z);
    pthread_mutex_lock(&mx); if (no) dice("Y\t%s", M.stop == 1 ? "Annullato" : M.stop == 2 ? "Annullato dall'altro dispositivo" : no); else dice("K\ts");
    M.va = M.stop = 0; *M.ses = 0; pthread_mutex_unlock(&mx); return 0;
}
