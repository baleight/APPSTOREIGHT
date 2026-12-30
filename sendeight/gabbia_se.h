/* gabbia_se.h - chi parla con la rete non e' root, vede solo /gabbia e al kernel puo' chiedere poche cose. Le gabbie del sistema (desktop/gabbia.h) non
 * lasciano ricevere collegamenti: questa si', e per il resto e' uguale. Utente 1006. */
#define GB_UID 1006
#ifndef PROVA
#include <grp.h>
#include <stddef.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <asm/unistd.h>
#include <linux/fib_rules.h>
#include <linux/filter.h>
#include <linux/rtnetlink.h>
#include <linux/seccomp.h>
static int gb_strade(void)                      /* da dentro niente servizi dell'iPad: quello del cavo e quelli locali. Come gb_strade() del sistema; se la regola c'e' gia' va bene */
{
    static const unsigned char no[2][5] = {{24, 192, 168, 7, 0}, {8, 127, 0, 0, 0}}; int i, ok = 0, s = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
    struct { struct nlmsghdr n; struct fib_rule_hdr r; struct nlattr a; unsigned char dst[4]; struct nlattr b; unsigned pref; struct nlattr c; struct fib_rule_uid_range u; } m;
    struct { struct nlmsghdr n; struct nlmsgerr e; char x[256]; } a;
    if (s < 0) return -1;
    con_tempo(s, 3);
    for (i = 0; i < 2; i++) {
        memset(&m, 0, sizeof m); m.n.nlmsg_len = sizeof m; m.n.nlmsg_type = RTM_NEWRULE; m.n.nlmsg_flags = NLM_F_REQUEST | NLM_F_CREATE | NLM_F_EXCL | NLM_F_ACK;
        m.r.family = AF_INET; m.r.dst_len = no[i][0]; m.r.action = FR_ACT_PROHIBIT; m.a.nla_len = m.b.nla_len = 8; m.c.nla_len = 12;
        m.a.nla_type = FRA_DST; memcpy(m.dst, no[i] + 1, 4); m.b.nla_type = FRA_PRIORITY; m.pref = 1; m.c.nla_type = FRA_UID_RANGE; m.u.start = m.u.end = GB_UID;
        if (send(s, &m, sizeof m, 0) == sizeof m && recv(s, &a, sizeof a, 0) >= (int)(sizeof a.n + sizeof(int)) && a.n.nlmsg_type == NLMSG_ERROR && (!a.e.error || a.e.error == -EEXIST)) ok++;
    }
    close(s); return ok == 2 ? 0 : -1;
}
static int gb_filtro(void)
{
    static const unsigned si[] = {__NR_restart_syscall, __NR_exit, __NR_exit_group, __NR_clone, __NR_getpid, __NR_gettid, __NR_tkill, __NR_tgkill,
        __NR_read, __NR_write, __NR_readv, __NR_writev, __NR_pread64, __NR_open, __NR_openat, __NR_close, __NR__llseek, __NR_fcntl64, __NR_ioctl, __NR_fstat64, __NR_statx, __NR_unlink, __NR_unlinkat,
        __NR_brk, __NR_mmap2, __NR_munmap, __NR_mremap, __NR_mprotect, __NR_madvise, __NR_poll, __NR_ppoll, __NR_ppoll_time64, __NR_futex, __NR_futex_time64, __NR_set_robust_list, __NR_set_tid_address, __NR_sched_yield, __NR_membarrier,
        __NR_rt_sigaction, __NR_rt_sigprocmask, __NR_rt_sigreturn, __NR_sigreturn, __NR_nanosleep, __NR_clock_nanosleep, __NR_clock_nanosleep_time64, __NR_clock_gettime, __NR_clock_gettime64, __NR_gettimeofday, __NR_getrandom,
        __NR_getuid32, __NR_geteuid32, __NR_getgid32, __NR_getegid32, __NR_connect, __NR_bind, __NR_listen, __NR_accept, __NR_accept4, __NR_getsockname, __NR_getpeername, __NR_send, __NR_sendto, __NR_sendmsg, __NR_recv, __NR_recvfrom, __NR_recvmsg,
        __NR_shutdown, __NR_setsockopt, __NR_getsockopt, __ARM_NR_cacheflush, __ARM_NR_set_tls, __ARM_NR_get_tls};
    enum { N = sizeof si / sizeof *si }; static struct sock_filter f[N + 7]; struct sock_fprog p = {N + 7, f}; int i, n = 0;
    _Static_assert(N < 250, "i salti di un filtro arrivano a 255");
    #define F_(...) f[n++] = (struct sock_filter)__VA_ARGS__
    F_(BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)));
    F_(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_socket, 0, 3));
    F_(BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[0])));
    F_(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AF_INET, N + 2, 0));
    F_(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EAFNOSUPPORT));
    for (i = 0; i < N; i++) F_(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, si[i], N - i, 0));
    F_(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | ENOSYS));
    F_(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW));
    #undef F_
    return prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &p, 0, 0);
}
static int gabbia(void)                         /* se un passo non riesce non si va in rete */
{
    struct rlimit z = {0, 0};
    if (chroot("/gabbia") || chdir("/") || setgroups(0, 0) || setresgid(GB_UID, GB_UID, GB_UID) || setresuid(GB_UID, GB_UID, GB_UID)) return -1;
    setrlimit(RLIMIT_CORE, &z); if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) return -1;
    return gb_filtro();
}
#else
static int gb_strade(void) { return 0; }
static int gabbia(void) { return 0; }           /* le prove sul PC: qui non c'e' /gabbia. La prova di fuga si fa sull'iPad (test/prova_fuga_se.sh) */
#endif
