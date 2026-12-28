/* testi.h - le funzioni di testo del C che si fermano appena possono. Quelle del compilatore per l'iPad (zig 0.17) misurano prima tutta la stringa,
 * anche per guardarne l'inizio: leggere mezzo MB di risposta costava 3,5 secondi invece di 0,1. Qui valgono per tutto il programma, librerie comprese. */
#if defined __arm__ || defined PROVA_TESTI
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define T_ __attribute__((used))
T_ char *strchrnul(const char *s, int c) { for (; *s && *s != (char)c; s++) ; return (char *)s; }
T_ char *strchr(const char *s, int c) { for (; *s != (char)c; s++) if (!*s) return 0; return (char *)s; }
static void t_quali(uint32_t *m, const char *q) { for (; *q; q++) m[(uint8_t)*q >> 5] |= 1u << (*q & 31); }
T_ size_t strspn(const char *s, const char *q) { uint32_t m[8] = {0}; const char *a = s; t_quali(m, q); for (; *s && (m[(uint8_t)*s >> 5] >> (*s & 31) & 1); s++) ; return s - a; }
T_ size_t strcspn(const char *s, const char *q) { uint32_t m[8] = {0}; const char *a = s; t_quali(m, q); for (; *s && !(m[(uint8_t)*s >> 5] >> (*s & 31) & 1); s++) ; return s - a; }
T_ char *strpbrk(const char *s, const char *q) { s += strcspn(s, q); return *s ? (char *)s : 0; }
T_ char *strstr(const char *s, const char *q)
{
    size_t n = strlen(q); const char *a;
    if (!n) return (char *)s;
    for (; (s = strchr(s, *q)); s++) { for (a = q + 1; *a && *a == s[a - q]; a++) ; if (!*a) return (char *)s; }
    return 0;
}
#undef T_
#endif
