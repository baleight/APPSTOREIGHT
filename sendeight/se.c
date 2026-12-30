/* se.c - SendEight: manda e riceve file con le app compatibili con LocalSend (protocollo v2, github.com/localsend/protocol), sul Wi-Fi di casa. GPL v2 o successiva.
 *   se NOME CARTELLA CHIAVI DOCUMENTI ARCHIVIO     CARTELLA: dove arrivano i file (dentro la gabbia); CHIAVI: dove sta il certificato
 * Due processi: il portiere (root) legge i comandi e apre i file da mandare; l'altro, in gabbia, parla con la rete, e dei file vede solo quelli gia' aperti.
 * Comandi, una riga ciascuno: r0 r1 riceve; m BYTE quanto puo' ricevere; s n si' o no a chi chiede; c cerca; g giro degli indirizzi; i IP a mano; z svuota; f PERCORSO;
 *   t TESTO (\n e \\); v IP PORTA http|https IMPRONTA manda; a annulla
 * Righe in uscita (fd 3), coi campi separati da tabulazioni: P pronto; W INDIRIZZO (0 = niente Wi-Fi); D IMPRONTA IP PORTA PROTOCOLLO TIPO NOME; C giro finito; Q N BYTE NOME, poi N righe
 *   q I BYTE NOME; G r|s FATTI TOTALE; F I FILE NOME ricevuto; K r|s finito; X PERCHE' ricezione chiusa; Y PERCHE' invio fallito; V accettato; T NOME TESTO; E AVVISO */
#include "comune.h"
#include "identita.h"
#include "http.h"
#include "trova.h"
#include "ricevi.h"
#include "manda.h"
#include "gabbia_se.h"
#ifdef FUGA
#include "fuga_prova.h"          /* solo per la prova: test/prova_fuga_se.sh */
#endif
#define RIGA 36000
static const char *rete = "wlan0"; static int ts = -1;
static struct in_addr indirizzo(void)
{
    struct ifreq q; struct in_addr a = {0}; int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0); memset(&q, 0, sizeof q); strcpy(q.ifr_name, rete);
    if (s >= 0 && !ioctl(s, SIOCGIFADDR, &q)) a = ((struct sockaddr_in *)&q.ifr_addr)->sin_addr;
    if (s >= 0) close(s);
    return a;
}
static int apri_porta(int tipo, struct in_addr ip)
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(PORTA), .sin_addr = ip}; int on = 1, s = socket(AF_INET, tipo | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (s < 0) return -1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    if (setsockopt(s, SOL_SOCKET, SO_BINDTODEVICE, rete, strlen(rete)) || bind(s, (void *)&a, sizeof a) || (tipo == SOCK_STREAM && listen(s, 8))) { close(s); return -1; }
    return s;
}
static void porte(void)                         /* le porte come devono essere adesso */
{
    struct in_addr ora = indirizzo(); int u;
    if (ora.s_addr != IO) {
        pthread_mutex_lock(&mx_us); if (us >= 0) close(us); us = -1; pthread_mutex_unlock(&mx_us); if (ts >= 0) close(ts); ts = -1; pthread_mutex_lock(&mx); ric_chiudi("Il Wi-Fi è cambiato"); man_stop(); __atomic_store_n(&io_, ora.s_addr, __ATOMIC_RELAXED); pthread_mutex_unlock(&mx); dice("W\t%s", ora.s_addr ? inet_ntoa(ora) : "0");
    }
    if (!ora.s_addr) return;
    if (us < 0 && (u = apri_porta(SOCK_DGRAM, (struct in_addr){INADDR_ANY})) >= 0) {
        struct ip_mreqn m = {.imr_address = ora}; unsigned char no = 0; inet_aton("224.0.0.167", &m.imr_multiaddr);
        setsockopt(u, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m); setsockopt(u, IPPROTO_IP, IP_MULTICAST_IF, &m, sizeof m); setsockopt(u, IPPROTO_IP, IP_MULTICAST_LOOP, &no, 1);
        pthread_mutex_lock(&mx_us); us = u; pthread_mutex_unlock(&mx_us);
    }
    if (!ricevo && ts >= 0) { close(ts); ts = -1; }
    if (ricevo && ts < 0) ts = apri_porta(SOCK_STREAM, ora);
}
static int annunci; static long annuncio_t;
static void cerca(void) { annunci = 3; annuncio_t = 0; }
static void comando(char *b, int fd)            /* fd: il file aperto dal portiere, o -1 */
{
    char *v = b + 1; while (*v == ' ') v++;
    if (*b == 'c') { cerca(); return; }
    if (*b == 'g') { if (IO && !__atomic_exchange_n(&giro, 1, __ATOMIC_ACQ_REL) && filo(f_giro, 0)) __atomic_store_n(&giro, 0, __ATOMIC_RELEASE); return; }
    pthread_mutex_lock(&mx);
    switch (*b) {
    case 'r': ricevo = *v == '1'; if (!ricevo) ric_chiudi("Ricezione spenta"); break;
    case 'm': R.max = atoll(v); break;
    case 's': case 'n': if (R.st == R_CHIEDE) { R.st = *b == 's' ? R_VA : R_NO; R.ultimo = ms(); pthread_cond_broadcast(&cv); } break;
    case 'a': ric_chiudi("Annullato"); man_stop(); break;
    case 'z': if (!M.va) man_vuota(); break;
    case 'x': dice("E\tNon si può mandare: %s", v); break;
    case 'f': case 't':
        if (M.va || M.n == FILE_MAX || (*b == 'f' && fd < 0)) break;
        {   struct manf *f = M.f + M.n; char *t = strchr(v, '\t'), *o, *p; memset(f, 0, sizeof *f); f->fd = -1;
            if (*b == 'f') { if (!t) break; *t = 0; f->peso = atoll(v); snprintf(f->nome, sizeof f->nome, "%s", t + 1); f->fd = fd; fd = -1; M.n++; break; }
            if (!(f->testo = strdup(v))) break;
            for (o = p = f->testo; *p; p++) if (*p == '\\' && p[1]) { p++; *o++ = *p == 'n' ? '\n' : *p; } else *o++ = *p;
            *o = 0; f->peso = o - f->testo; strcpy(f->nome, "testo.txt"); M.n++; } break;
    case 'i': case 'v': {
        struct dove d = {.porta = PORTA, .tls = 1}, *q; char ip[20] = "", pr[8] = "", h[65] = ""; int n = sscanf(v, "%19s %d %7s %64s", ip, &d.porta, pr, h);
        if (n < 1 || !inet_aton(ip, &d.ip) || d.porta < 1 || d.porta > 65535 || !vicino(d.ip)) { dice("%s\tL'indirizzo non è di questa rete", *b == 'i' ? "E" : "Y"); break; }
        d.tls = strcmp(pr, "http") != 0; strcpy(d.imp, h);
        if (*b == 'i') { if ((q = malloc(sizeof *q))) { *q = d; if (filo(f_a_mano, q)) free(q); } break; }
        if (M.va || !M.n) break;
        M.d = d; M.va = 1; M.stop = M.fd = 0; M.fatto = M.tot = 0; *M.ses = 0; if (filo(f_manda, 0)) { M.va = 0; dice("Y\tMemoria finita"); } } break;
    }
    pthread_mutex_unlock(&mx); if (fd >= 0) close(fd);
}
static int in_rete(int k)                       /* il processo in gabbia; k: i comandi dal portiere */
{
    static char b[RIGA + 1]; long lente = 0, svelte = 0; long long gr = -1, gs = -1;
    if (id_prepara()) return 3;
    dice("P"); cerca();
    for (;;) {
        struct pollfd p[3]; long t = ms(); int svelto;
        if (t >= lente) { lente = t + 2000; porte(); }
        if (annunci && t >= annuncio_t && us >= 0) { annuncia(1); annuncio_t = t + (annunci == 3 ? 400 : 1500); annunci--; }
        if (t >= svelte) {
            svelte = t + 250; pthread_mutex_lock(&mx);
            if (R.st == R_VA && R.fatto != gr) dice("G\tr\t%lld\t%lld", gr = R.fatto, R.tot);
            if (M.va && M.tot && M.fatto != gs) dice("G\ts\t%lld\t%lld", gs = M.fatto, M.tot);
            if (R.st == R_VA && !R.attivi && t - R.ultimo > 30000) ric_chiudi("Chi mandava non risponde più");
            pthread_mutex_unlock(&mx);
        }
        pthread_mutex_lock(&mx); svelto = R.st == R_VA || M.va; pthread_mutex_unlock(&mx);
        p[0] = (struct pollfd){k, POLLIN}; p[1] = (struct pollfd){us, POLLIN}; p[2] = (struct pollfd){ts, POLLIN};
        if (poll(p, 3, svelto || annunci ? 250 : 1000) < 0 && errno != EINTR) return 1;
        if (p[0].revents) {
            union { struct cmsghdr h; char b[CMSG_SPACE(sizeof(int))]; } a; struct iovec v = {b, RIGA}; struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1, .msg_control = &a, .msg_controllen = sizeof a}; int fd = -1; ssize_t n = recvmsg(k, &m, MSG_CMSG_CLOEXEC); struct cmsghdr *h;
            if (n <= 0) return 0;               /* il portiere non c'e' piu' */
            if ((h = CMSG_FIRSTHDR(&m)) && h->cmsg_type == SCM_RIGHTS && h->cmsg_len == CMSG_LEN(sizeof fd)) memcpy(&fd, CMSG_DATA(h), sizeof fd);
            b[n] = 0; comando(b, fd); porte();
        }
        if (p[1].revents) { int i; for (i = 0; i < 16; i++) udp_arriva(); }
        if (p[2].revents) {
            struct sockaddr_in a; socklen_t l = sizeof a; int s = accept4(ts, (void *)&a, &l, SOCK_CLOEXEC); struct ospite *o;
            if (s >= 0) {
                if (__sync_fetch_and_add(&collegati, 1) < COLL_MAX && vicino(a.sin_addr) && (o = malloc(sizeof *o))) { o->s = s; o->ip = a.sin_addr; if (!filo(f_servi, o)) continue; free(o); }
                __sync_fetch_and_sub(&collegati, 1); close(s);
            }
        }
    }
}
static void passa(int k, const char *b, int n, int fd)
{
    union { struct cmsghdr h; char b[CMSG_SPACE(sizeof(int))]; } a; struct iovec v = {(void *)b, n}; struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1};
    if (fd >= 0) { memset(&a, 0, sizeof a); m.msg_control = &a; m.msg_controllen = sizeof a; a.h.cmsg_level = SOL_SOCKET; a.h.cmsg_type = SCM_RIGHTS; a.h.cmsg_len = CMSG_LEN(sizeof fd); memcpy(CMSG_DATA(&a.h), &fd, sizeof fd); }
    if (sendmsg(k, &m, MSG_NOSIGNAL) < 0) _exit(1);
}
static void apre(int k, const char *p, char *const dir[2])              /* solo file veri, dentro i Documenti o l'archivio */
{
    char v[400], r[4096]; const char *n = strrchr(p, '/'); struct stat s; int i, l, fd = -1, ok = 0;
    if (n && realpath(p, r)) for (i = 0; i < 2; i++) { l = strlen(dir[i]); ok |= l > 1 && !strncmp(r, dir[i], l) && r[l] == '/' && !strstr(r + l, "/."); }
    if (ok && ((fd = open(r, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)) < 0 || fstat(fd, &s) || !S_ISREG(s.st_mode))) ok = 0;
    if (ok) i = snprintf(v, sizeof v, "f%lld\t%.250s", (long long)s.st_size, n + 1); else i = snprintf(v, sizeof v, "x%.250s", n ? n + 1 : p);
    passa(k, v, i, ok ? fd : -1); if (fd >= 0) close(fd);
}
int main(int argc, char **argv)
{
    static char b[RIGA + 1]; int k[2], n = 0, r, salta = 0, pid; char *e, dentro[210];
    if (argc != 6) return 2;
    signal(SIGPIPE, SIG_IGN); pulisci(alias, sizeof alias, argv[1], 0); snprintf(cartella, sizeof cartella, "%s", argv[2]);
#ifdef PROVA
    if (getenv("SE_RETE")) rete = getenv("SE_RETE");
    snprintf(dentro, sizeof dentro, "%s", cartella);
#else
    snprintf(dentro, sizeof dentro, "/gabbia%s", cartella);
#endif
    if (id_file(argv[3]) || gb_strade() || socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, k)) { dice("E\tNon si può partire"); return 3; }
    mkdir(dentro, 0700);
#ifndef PROVA
    if (lchown(dentro, GB_UID, GB_UID)) return 3;
#endif
    if ((pid = fork()) < 0) return 3;
    if (!pid) {
        close(k[0]); close(0); open("/dev/null", O_RDONLY);
        if (gabbia()) { dice("E\tNon si può partire: manca la protezione"); _exit(4); }
#ifdef FUGA
        _exit(fuga(getppid()));
#endif
        _exit(in_rete(k[1]));
    }
    close(k[1]); OPENSSL_cleanse(pem, sizeof pem);
    for (;;) {                                  /* il portiere: dalla rete non legge niente */
        struct pollfd p[2] = {{0, POLLIN}, {k[0], 0}};
        if (poll(p, 2, -1) < 0) continue;
        if (p[1].revents) { waitpid(pid, &r, 0); return WIFEXITED(r) ? WEXITSTATUS(r) : 5; }
        if ((r = read(0, b + n, RIGA - n)) <= 0) break;
        n += r; b[n] = 0;
        while ((e = memchr(b, '\n', n))) {
            *e = 0; if (!salta && e > b) { if (*b == 'f') apre(k[0], b + 1 + (b[1] == ' '), argv + 4); else passa(k[0], b, e - b, -1); }
            salta = 0; n -= e + 1 - b; memmove(b, e + 1, n); b[n] = 0;
        }
        if (n == RIGA) { salta = 1; n = 0; }
    }
    close(k[0]); waitpid(pid, 0, 0); return 0;
}
