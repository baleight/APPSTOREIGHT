// google.h - l'account Google collegato in AppStorEight (dal sistema 1.3: desktop/google.h), per le app che lo usano: Posta, Agenda, Contatti e YouTube.
// I dati li scarica il sistema, e qui si leggono soltanto. L'account puo' non esserci, e coi sistemi di prima non c'e' mai: allora tutto va come sempre.
#pragma once
#define GL_DIR RUNDIR "/google"
static char gl_chi[200];                        // con chi ci si e' collegati
static int __attribute__((unused)) gl_c_e(const char *cosa)     // questa app puo' usare l'account: "posta", "agenda", "contatti" o "youtube"
{
    static char b[300]; char *t; const char *p; int l = strlen(cosa);
    gl_chi[0] = b[0] = 0; if (rdfile(GL_DIR "/chi", b, sizeof b) < 2 || !(t = strchr(b, '\t'))) return 0;
    for (*t++ = 0, p = t; (p = strstr(p, cosa)); p += l) if ((p == t || p[-1] == ',') && (!p[l] || p[l] == ',' || p[l] == '\n')) { strlcpy(gl_chi, b, sizeof gl_chi); return 1; }
    return 0;
}
static int __attribute__((unused)) gl_sa(void)  // questo sistema lo sa fare
{ char v[16]; const char *p; v[0] = 0; rdfile(STREL, v, sizeof v); p = strchr(v, '.'); return atoi(v) > 1 || (atoi(v) == 1 && p && atoi(p + 1) >= 3); }
static void __attribute__((unused)) gl_apri(void)       // la pagina dell'account, in AppStorEight
{ struct app *a = ap_id("appstoreight"); if (a && a->scr[0]) { go(a->scr[0]); a->action(B_ROW + 300); } }
static int __attribute__((unused)) gl_nuovo(const char *file, long *v)  // e' cambiato, o sparito, dall'ultima volta: v, che parte da 0, ricorda com'era
{
    struct stat st; char p[80]; long n = 1; snprintf(p, sizeof p, GL_DIR "/%s", file);
    if (!stat(p, &st)) n = ((unsigned long)st.st_mtime * 31 + (unsigned long)st.st_size) * 31 + (unsigned long)st.st_ino + 2;
    if (n == *v) return 0;
    *v = n; return 1;
}
