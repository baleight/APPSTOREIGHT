// gabbia.h - i programmi che aprono roba arrivata da fuori girano senza permessi: chi li avvia lo chiede con GABBIA=NOME fra le variabili di spawn() (i nomi:
// gabbia.h del sistema, dalla versione 1.2). Non possono piu' creare file dove vogliono, e quelli che devono scrivere glieli prepara chi li avvia, qui.
// Con i sistemi di prima GABBIA non la guarda nessuno, e tutto resta com'era.
#pragma once
enum { GB_RETE = 1000, GB_POSTA, GB_LETT, GB_ASC, GB_RADIO };      // i loro utenti: browser, posta, lettura, ascolto, radio
static int gb_c_e(void) { static int v = -1; if (v < 0) v = exists("/gabbia/dev"); return v; }
// Un file nuovo, sempre: al posto di quello di prima, chi sta dentro potrebbe aver lasciato un collegamento a un file nostro.
static int gb_apri(const char *p, int chi)
{
    int f; unlink(p); f = open(p, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (f >= 0 && gb_c_e()) my_syscall3(__NR_fchown32, f, chi, chi);
    return f;
}
// Una cartella tutta sua. chiusa: il programma vede solo /gabbia, e li' deve stare; col collegamento il nome (RUNDIR/...) e' lo stesso dentro e fuori.
static void gb_cart(const char *p, int chi, int chiusa)
{
    char q[100];
    if (!gb_c_e()) { mkdir(p, 0700); return; }
    snprintf(q, sizeof q, "%s%s", chiusa ? "/gabbia" : "", p); mkdir(q, 0700); my_syscall3(__NR_chown32, q, chi, chi);
    if (chiusa) my_syscall2(__NR_symlink, q, p);
}
// Un file che ha scritto lui passa a noi: solo se e' un file vero. 0 = fatto.
static int __attribute__((unused)) gb_prendi(const char *a, const char *b)
{
    struct statx x;
    if (my_syscall2(__NR_rename, a, b) < 0) return -1;
    if (my_syscall5(__NR_statx, AT_FDCWD, b, AT_SYMLINK_NOFOLLOW, STATX_TYPE, &x) < 0 || !S_ISREG(x.stx_mode)) { unlink(b); return -1; }
    if (gb_c_e()) my_syscall3(__NR_chown32, b, 0, 0);
    return 0;
}
// Uno nostro che lui deve leggere: una copia. 0 = fatto.
static int __attribute__((unused)) gb_copia(const char *a, const char *b, int chi)
{
    static char t[16384]; int i, o, r = -1;
    if ((i = open(a, O_RDONLY | O_CLOEXEC)) < 0) return -1;
    if ((o = gb_apri(b, chi)) >= 0) { while ((r = read(i, t, sizeof t)) > 0) if (write(o, t, r) != r) { r = -1; break; } close(o); if (r) unlink(b); }
    close(i); return r ? -1 : 0;
}
