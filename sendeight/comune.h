/* comune.h - le poche cose che servono dappertutto: orologio, righe verso l'interfaccia, testi arrivati da fuori resi innocui */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include "../youtube/json.h"
#define PORTA 53317
#define API "/api/localsend/v2/"
#define PEZZO 65536
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER, mx_dice = PTHREAD_MUTEX_INITIALIZER, mx_us = PTHREAD_MUTEX_INITIALIZER;    /* mx: tutto lo stato; mx_dice: le righe in uscita; mx_us: il socket degli annunci */
static char alias[64], cartella[200], impronta[65];
static in_addr_t io_;                           /* il nostro indirizzo sul Wi-Fi; 0 = non c'e'. Lo cambia solo il giro principale, lo leggono tutti */
#define IO __atomic_load_n(&io_, __ATOMIC_RELAXED)
static int ricevo;                              /* 1 = la porta e' aperta */
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }

/* una riga per l'interfaccia: i campi sono separati da tabulazioni */
static void dice(const char *f, ...)
{
    static char b[40000]; va_list a; int n, i, r;
    pthread_mutex_lock(&mx_dice); va_start(a, f); n = vsnprintf(b, sizeof b - 1, f, a); va_end(a);
    if (n > (int)sizeof b - 2) n = sizeof b - 2;
    b[n++] = '\n'; for (i = 0; i < n && (r = write(3, b + i, n - i)) > 0; i += r) ;
    pthread_mutex_unlock(&mx_dice);
}
/* copia un testo di altri togliendo comandi, byte che non sono UTF-8 e i segni che ne invertono il verso ("gpj.exe"). acapo: "\n" diventa \ e n */
static char *pulisci(char *o, int max, const char *s, int acapo)
{
    int n = 0; const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        int l = *p < 0x80 ? 1 : *p >= 0xC2 && *p < 0xE0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : *p >= 0xF0 && *p < 0xF5 ? 4 : 0, i; unsigned c;
        for (i = 1; i < l; i++) if ((p[i] & 0xC0) != 0x80) { l = 0; break; }
        if (!l) { p++; continue; }
        if (n + l + 2 > max) break;
        if (acapo && (*p == '\n' || *p == '\\')) { o[n++] = '\\'; o[n++] = *p++ == '\n' ? 'n' : '\\'; continue; }
        if (*p < 32 || *p == 127) { if (*p == '\t') o[n++] = ' '; p++; continue; }
        c = l == 2 ? (p[0] & 31) << 6 | (p[1] & 63) : l == 3 ? (p[0] & 15) << 12 | (p[1] & 63) << 6 | (p[2] & 63) : 0;
        if ((c >= 0x80 && c < 0xA0) || c == 0x200E || c == 0x200F || (c >= 0x2028 && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || (c >= 0xD800 && c < 0xE000)) { p += l; continue; }
        memcpy(o + n, p, l); n += l; p += l;
    }
    o[n] = 0; return o;
}
/* un nome di file: solo l'ultimo pezzo del percorso, mai nascosto, mai vuoto; se e' lungo si accorcia prima dell'estensione */
static char *nome_file(char *o, int max, const char *s)
{
    char t[1024], *p, *q, *e; int n, le;
    pulisci(t, sizeof t, s, 0);
    for (p = q = t; *q; q++) if (*q == '/' || *q == '\\') p = q + 1;
    while (*p == '.' || *p == ' ') p++;
    n = strlen(p); while (n && (p[n - 1] == ' ' || p[n - 1] == '.')) p[--n] = 0;
    if (!n) { snprintf(o, max, "file"); return o; }
    if (n < max) { strcpy(o, p); return o; }
    e = strrchr(p, '.'); le = e && strlen(e) < 12 ? strlen(e) : 0; n = max - 1 - le;
    while (n > 0 && ((unsigned char)p[n] & 0xC0) == 0x80) n--;
    memcpy(o, p, n); memcpy(o + n, le ? e : "", le); o[n + le] = 0; return o;
}
static char *js_scrivi(char *o, const char *s)  /* un testo per JSON; o deve avere posto per 6 volte tanto */
{
    for (; *s; s++) { unsigned char c = *s; if (c == '"' || c == '\\') { *o++ = '\\'; *o++ = c; } else if (c < 32) o += sprintf(o, "\\u%04x", c); else *o++ = c; }
    *o = 0; return o;
}
static void caso(char *o) { unsigned char b[16]; int i; if (RAND_bytes(b, 16) != 1) abort(); for (i = 0; i < 16; i++) sprintf(o + 2 * i, "%02x", b[i]); }
static void esadecimale(char *o, const unsigned char *b, int n) /* maiuscolo, come le app ufficiali: confrontano le impronte lettera per lettera */
{ int i; for (i = 0; i < n; i++) sprintf(o + 2 * i, "%02X", b[i]); }
static int filo(void *(*f)(void *), void *d)
{
    pthread_t t; pthread_attr_t a; int r;
    pthread_attr_init(&a); pthread_attr_setstacksize(&a, 256 << 10); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    r = pthread_create(&t, &a, f, d); pthread_attr_destroy(&a); return r;
}
static int vicino(struct in_addr a) { in_addr_t io = IO; return io && ((ntohl(a.s_addr) ^ ntohl(io)) >> 16) == 0; }     /* si parla solo con la rete di casa */
/* chi siamo, senza le parentesi */
static const char *info(int annuncio)
{
    static __thread char b[700]; char n[400]; js_scrivi(n, alias);
    snprintf(b, sizeof b, "\"alias\":\"%s\",\"version\":\"2.0\",\"deviceModel\":\"iPad 1\",\"deviceType\":\"mobile\",\"fingerprint\":\"%s\",\"port\":%d,\"protocol\":\"https\",\"download\":false%s",
        n, impronta, PORTA, annuncio < 0 ? "" : annuncio ? ",\"announce\":true" : ",\"announce\":false");
    return b;
}
