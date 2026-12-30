/* fuga_prova.h - da dentro la gabbia di se si prova a uscirne: ogni riga deve dire "ok". Solo con -DFUGA */
#include <sys/mman.h>
static int fg_err;
static void fg(const char *n, int ok) { dice("%s %s", ok ? "ok " : "ERR", n); fg_err += !ok; }
static int fg_chiama(const char *ip, int porta)
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(porta)}; int s = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0), e = 0; socklen_t l = sizeof e; struct pollfd p = {s, POLLOUT};
    inet_aton(ip, &a.sin_addr); if (connect(s, (void *)&a, sizeof a)) { e = errno; if (e == EINPROGRESS) { e = 0; if (poll(&p, 1, 1500) != 1) e = ETIMEDOUT; else getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &l); } }
    close(s); return e;
}
static int fuga(int padre)
{
    static const char *const no[] = {"/documenti", "/gabbia", "/tmp/ui.conf", "/tmp/wpa.conf", "/../documenti", "/proc/1/root", "/etc/shadow", "/archivio"}; unsigned i; int f; char p[300]; struct ifreq q;
    fg("non e' root", getuid() == GB_UID && geteuid() == GB_UID && getgid() == GB_UID); fg("non lo ridiventa", setuid(0) && setresuid(0, 0, 0) && getuid() == GB_UID);
    for (i = 0; i < sizeof no / sizeof *no; i++) { f = open(no[i], O_RDONLY); snprintf(p, sizeof p, "non apre %s", no[i]); fg(p, f < 0); if (f >= 0) close(f); }
    f = open("/tmp/fuga", O_WRONLY | O_CREAT, 0600); fg("non scrive fuori dalla sua cartella", f < 0); f = open("/app/fuga", O_WRONLY | O_CREAT, 0600); fg("ne' fra le app", f < 0);
    snprintf(p, sizeof p, "%s/x", cartella); f = open(p, O_WRONLY | O_CREAT | O_EXCL, 0600); fg("nella sua si'", f >= 0 && write(f, "x", 1) == 1); close(f); unlink(p);
    fg("niente chroot", chroot("/tmp") < 0); fg("niente programmi", execl("/browser/nsfb", "x", (char *)0) < 0); fg("niente fork", syscall(__NR_fork) < 0 && syscall(__NR_vfork) < 0);
    fg("niente ptrace, kill, mount, moduli", syscall(__NR_ptrace, 16, padre, 0, 0) < 0 && errno == ENOSYS && kill(padre, 0) < 0 && errno == ENOSYS && syscall(__NR_mount, 0, 0, 0, 0, 0) < 0 && errno == ENOSYS && syscall(__NR_init_module, 0, 0, 0) < 0 && errno == ENOSYS);
    fg("niente collegamenti sul disco", symlink("/x", "/tmp/y") < 0 && errno == ENOSYS && link(p, "/tmp/y") < 0); fg("solo reti IPv4", socket(AF_UNIX, SOCK_STREAM, 0) < 0 && socket(AF_NETLINK, SOCK_RAW, 0) < 0 && socket(AF_PACKET, SOCK_RAW, 0) < 0 && socket(AF_INET6, SOCK_STREAM, 0) < 0);
    fg("niente pacchetti grezzi", socket(AF_INET, SOCK_RAW, 1) < 0);
    f = fg_chiama("192.168.7.2", 23); fg("non raggiunge il telnet dell'iPad", f == EACCES); f = fg_chiama("192.168.7.1", 22); fg("ne' il PC sul cavo", f == EACCES); f = fg_chiama("127.0.0.1", 23); fg("ne' i servizi locali", f == EACCES);
    memset(&q, 0, sizeof q); strcpy(q.ifr_name, "wlan0"); f = socket(AF_INET, SOCK_DGRAM, 0); q.ifr_flags = 0; fg("non spegne la rete", ioctl(f, SIOCSIFFLAGS, &q) < 0); close(f);
    f = socket(AF_INET, SOCK_STREAM, 0); fg("ma puo' ricevere", !setsockopt(f, SOL_SOCKET, SO_BINDTODEVICE, "wlan0", 5) && !listen(f, 1)); close(f);
    dice(fg_err ? "ERRORI: %d" : "da qui non si esce", fg_err); return fg_err != 0;
}
