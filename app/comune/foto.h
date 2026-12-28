// foto.h - il programma che apre le immagini (../../foto/foto.c): un processo a parte, vivo solo nelle schermate che lo usano. Disegna in
// RUNDIR/foto.fb: prima meta' la griglia, seconda meta' l'immagine intera. Chi la include sceglie FOTOBIN e scrive ph_got().
#include "comune/gabbia.h"
static int ph_pid, ph_in = -1, ph_ev = -1, ph_pw; static unsigned *ph_px;      // ph_pw: per che larghezza e' il disegno
static void ph_got(int c, const int *v);        // una risposta del programma: la lettera e i suoi numeri
static void ph_cmd(const char *s) { if (ph_in >= 0) write(ph_in, s, strlen(s)); }
static void ph_cell(int i, int *x, int *y) { if (PORT) { *x = 10 + i % 3 * 253; *y = 14 + i / 3 * 228; } else { *x = 16 + i % 4 * 250; *y = 14 + i / 4 * 220; } }       // 242x208
static void ph_close(void)
{
    if (ph_pid) kill(ph_pid, SIGTERM); ph_pid = 0; if (ph_in >= 0) close(ph_in); if (ph_ev >= 0) close(ph_ev); ph_in = ph_ev = -1;
    if (ph_px) { my_syscall2(__NR_munmap, ph_px, PG_AREA * 8); ph_px = 0; unlink(RUNDIR "/foto.fb"); }
}
static int ph_start(void)
{
    static char *av[] = {(char *)FOTOBIN, 0}, *ev[] = {(char *)"NSIPAD_SHM=" RUNDIR "/foto.fb", (char *)"GABBIA=lettura", 0}; int fd; long p;
    ph_close();
    if ((fd = gb_apri(RUNDIR "/foto.fb", GB_LETT)) >= 0) {
        if (!my_syscall2(__NR_ftruncate, fd, PG_AREA * 8)) { p = my_syscall6(__NR_mmap2, 0, PG_AREA * 8, PROT_READ, MAP_SHARED, fd, 0); if ((unsigned long)p < (unsigned long)-4095) ph_px = (unsigned *)p; }
        close(fd);
    }
    ph_pw = 0;
    if (!ph_px || !exists(FOTOBIN) || !(ph_pid = spawn(av, ev, RUNDIR "/foto.log", &ph_in, &ph_ev))) return 0;
    my_syscall3(__NR_fcntl, ph_in, F_SETFL, 0);     // un elenco lungo deve arrivare intero
    return 1;
}
static int ph_died(int pid) { if (!pid || pid != ph_pid) return 0; ph_pid = 0; ph_close(); return 1; }
static void ph_tick(void)
{
    static char b[1024]; static int n; int r, v[5], i; char *s, *e; const char *q;
    if (ph_ev < 0) { n = 0; return; }
    if ((r = read(ph_ev, b + n, sizeof b - 1 - n)) <= 0) return;
    n += r; b[n] = 0;
    for (s = b; (e = strchr(s, '\n')); s = e + 1) {
        *e = 0; for (i = 0, q = s + 2; i < 5; i++) { v[i] = atoi(q); q = skip(q, 1); }
        if (s[0] == 'W') { ph_pw = v[0]; inval_all(); } else ph_got(s[0], v);
    }
    n -= s - b; memmove(b, s, n); if (n == (int)sizeof b - 1) n = 0;
}
static void ph_put(int k)                       // sullo schermo la griglia (0) o l'immagine intera (1), se e' pronta
{
    int x, y;
    if (ph_px && ph_pw == W) for (y = imax(cy0, TOPH); y < imin(cy1, NAVY); y++) { const unsigned *s = ph_px + k * PG_AREA + (y - TOPH) * W; unsigned *d = bb + y * W; for (x = cx0; x < cx1; x++) if (s[x]) d[x] = s[x] & 0xffffff; }
}
