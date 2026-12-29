#!/usr/bin/env python3
"""posta.py - Geary sull'iPad 1 con Linux: e' la parte per il PC dell'app Posta.

    posta.py             parte e aspetta: appena sull'iPad si apre Posta, si collega (Ctrl+C per fermarlo)
    posta.py installa    lo fa partire da solo, con la tua sessione;  posta.py togli: non piu'
    posta.py controlla   dice se su questo PC manca qualcosa
    posta.py dimentica   cancella account, password e messaggi scaricati di questa Posta (sul server restano)

Fa come navigatore.py, con cui divide quasi tutto: Geary gira qui, in uno schermo privato (schermo.py) che sul PC non si vede, e l'iPad gli fa da schermo,
dita e tastiera. Il recinto (bubblewrap) ha una casa sua, un bus D-Bus suo e un portachiavi suo: del PC vede solo la cartella degli scaricamenti dell'iPad, e il
portachiavi vero no. Le password stanno in quel portachiavi, dentro DATI: lo legge solo chi usa questo PC, ma non c'e' un'altra password sopra.
A Geary il dito si presenta come un mouse (schermo.py, "topo"): col tocco non apre i messaggi, e strisciando sull'elenco cade.
GPL-2.0 o successiva."""
import base64, email.utils, fcntl, os, re, shutil, signal, subprocess, sys, time, urllib.parse
sys.dont_write_bytecode = True
import navigatore as N

DATI = os.path.join(os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share"), "posta-ipad")
CORSA = os.path.join(os.environ.get("XDG_RUNTIME_DIR") or DATI, "posta-ipad")
CASA = os.path.join(DATI, "casa")
MASSIMO = 25 << 20                              # byte: un allegato piu' grande i server non lo vogliono
APRONO = ["application/pdf", "application/zip", "application/msword", "application/vnd.openxmlformats-officedocument.wordprocessingml.document", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
          "application/vnd.ms-excel", "application/vnd.oasis.opendocument.text", "text/plain", "text/calendar", "text/vcard", "image/jpeg", "image/png", "image/gif", "image/webp", "audio/mpeg", "video/mp4"]
PARTE = r'''printf x | gnome-keyring-daemon --unlock --components=secrets >/dev/null
pronto() { dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:org.gnome.Geary 2>/dev/null | grep -q "boolean true"; }
(while :; do while IFS= read -r u; do i=0; until pronto || [ $i -gt 60 ]; do sleep .3; i=$((i+1)); done; geary "$u"; done < /corsa/apri; done) &
exec geary "$@"'''


def scrivi(f, testo, modo=0o600):
    os.makedirs(os.path.dirname(f), mode=0o700, exist_ok=True)
    with open(f, "w", encoding="utf-8") as g: g.write(testo)
    os.chmod(f, modo)
def sezioni(f, nuove):                          # {"sezione": {chiave: valore}} in un file .ini di Geary: il resto non si tocca
    try:
        with open(f, encoding="utf-8") as g: r = g.read().splitlines()
    except FileNotFoundError: r = []
    for sez, cose in nuove.items():
        if f"[{sez}]" not in r: r += ["", f"[{sez}]"]
        i = r.index(f"[{sez}]") + 1; j = next((k for k in range(i, len(r)) if r[k].startswith("[")), len(r))
        r[i:j] = [x for x in r[i:j] if x.partition("=")[0] not in cose] + [f"{k}={v}" for k, v in cose.items()]
    scrivi(f, "\n".join(r).strip("\n") + "\n")


class Geary:                                    # con le stesse maniglie di navigatore.Chrome
    def __init__(s): s.p = None; s.nato = s.finire = 0; s.apri_ = s.apre = None
    def recinto(s):
        r = ["bwrap", "--unshare-pid", "--unshare-ipc", "--unshare-uts", "--unshare-cgroup-try", "--hostname", "ipad", "--die-with-parent", "--new-session", "--cap-drop", "ALL", "--ro-bind", "/usr", "/usr", "--tmpfs", "/etc"]
        for n in N.ETC + ["dbus-1", "machine-id", "passwd", "group"]: r += ["--ro-bind-try", "/etc/" + n, "/etc/" + n]
        if os.path.exists("/etc/localtime"): r += ["--symlink", os.path.realpath("/etc/localtime"), "/etc/localtime"]
        for a in ("lib", "lib64", "bin", "sbin"): r += ["--symlink", os.readlink("/" + a), "/" + a] if os.path.islink("/" + a) else ["--ro-bind-try", "/" + a, "/" + a]
        r += ["--proc", "/proc", "--dev", "/dev", "--tmpfs", "/dev/shm", "--ro-bind", "/sys", "/sys", "--tmpfs", "/tmp", "--ro-bind-try", "/run/systemd/resolve", "/run/systemd/resolve", "--ro-bind-try", "/run/NetworkManager", "/run/NetworkManager",
              "--bind", CASA, "/casa", "--bind", s.scaricati, "/scaricati", "--dir", "/corsa"]
        for n in ("schermo", "apri", "apre"): r += ["--ro-bind" if n == "schermo" else "--bind", os.path.join(CORSA, n), "/corsa/" + n]
        if os.environ.get("POSTA_CA"): r += ["--tmpfs", "/etc/ca-certificates/trust-source/anchors", "--ro-bind", os.environ["POSTA_CA"], "/etc/ca-certificates/trust-source/anchors/prova.pem"]       # solo per le prove
        return r
    def prepara(s):
        s.scaricati = os.environ.get("NAVIGATORE_SCARICATI") or N.scaricati(); os.makedirs(s.scaricati, exist_ok=True); os.makedirs(CASA, mode=0o700, exist_ok=True); os.chmod(DATI, 0o700); os.makedirs(CASA + "/.cache/geary", exist_ok=True)
        os.makedirs(CASA + "/allegati", mode=0o700, exist_ok=True)
        # Geary non deve mai cominciare a trascinare un messaggio: se non ne ha uno scelto cade (_conversation_list_view_on_drag_begin)
        sezioni(CASA + "/.config/glib-2.0/settings/keyfile", {"org/gnome/desktop/peripherals/mouse": {"drag-threshold": 30000}, "org/gnome/Geary": {"window-maximize": "true"}, "org/gnome/desktop/sound": {"event-sounds": "false"}})
        scrivi(CASA + "/.config/gtk-3.0/gtk.css", "row entry { min-width: 300px; }\n")
        scrivi(CASA + "/.config/user-dirs.dirs", 'XDG_DOWNLOAD_DIR="/scaricati"\nXDG_DOCUMENTS_DIR="/scaricati"\nXDG_DESKTOP_DIR="/scaricati"\n')
        # un collegamento si apre in Internet, sull'iPad; un allegato va fra gli scaricati del PC
        scrivi(CASA + "/apri", '#!/bin/sh\ncase "$1" in http:*|https:*) printf "%s\\n" "$1" > /corsa/apre;; *) f="${1#file://}"; cp --backup=numbered -- "$f" /scaricati/;; esac\n', 0o700)
        scrivi(CASA + "/.local/share/applications/ipad.desktop", "[Desktop Entry]\nType=Application\nName=iPad\nExec=/casa/apri %u\nMimeType=x-scheme-handler/http;x-scheme-handler/https;" + ";".join(APRONO) + ";\n")
        scrivi(CASA + "/.config/mimeapps.list", "[Default Applications]\n" + "".join(f"{m}=ipad.desktop\n" for m in ["x-scheme-handler/http", "x-scheme-handler/https"] + APRONO))
        for n in ("apri", "apre"):
            f = os.path.join(CORSA, n)
            if os.path.lexists(f): os.unlink(f)
            os.mkfifo(f, 0o600)
        s.chiudi(); s.apri_, s.apre = (os.open(os.path.join(CORSA, n), os.O_RDWR | os.O_NONBLOCK | os.O_CLOEXEC) for n in ("apri", "apre"))
    def chiudi(s):
        for f in (s.apri_, s.apre):
            if f is not None: os.close(f)
        s.apri_ = s.apre = None
    def parte(s, scuro, url=None):
        s.prepara()
        amb = {"HOME": "/casa", "PATH": "/usr/bin:/bin", "LANG": os.environ.get("LANG", "it_IT.UTF-8"), "XDG_RUNTIME_DIR": "/corsa", "WAYLAND_DISPLAY": "/corsa/schermo", "GDK_BACKEND": "wayland", "GTK_IM_MODULE": "wayland",
               "GTK_THEME": "Adwaita:dark" if scuro else "Adwaita", "GSETTINGS_BACKEND": "keyfile", "WEBKIT_DISABLE_DMABUF_RENDERER": "1", "WEBKIT_DISABLE_COMPOSITING_MODE": "1", "NO_AT_BRIDGE": "1"}
        if os.environ.get("TZ"): amb["TZ"] = os.environ["TZ"]
        with open(os.path.join(DATI, "geary.log"), "wb") as log: s.p = subprocess.Popen(s.recinto() + ["dbus-run-session", "--", "sh", "-c", PARTE, "sh"] + ([url] if url else []), env=amb, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
        s.nato = time.monotonic(); s.finire = 0
    def vivo(s): return s.p is not None and s.p.poll() is None
    def apri(s, url):                           # a Geary gia' aperto: glielo dice un altro "geary", dentro il recinto
        try: os.write(s.apri_, url.encode() + b"\n"); return True
        except (OSError, TypeError): return False
    def capo(s):                                # il processo di Geary, dentro il recinto
        da = [s.p.pid]
        while da:
            p = da.pop(0)
            try:
                with open(f"/proc/{p}/comm") as f: c = f.read().strip()
                if c == "geary": return p
                with open(f"/proc/{p}/task/{p}/children") as f: da += [int(x) for x in f.read().split()]
            except OSError: pass
        return None
    def saluta(s):                              # con garbo: finisce di scrivere quello che ha in mano
        if not s.vivo() or s.finire: return
        s.finire = time.monotonic() + 8
        if not s.apri_ or not s.apri("--quit"): s.p.terminate()
    def perche(s):
        try:
            with open(os.path.join(DATI, "geary.log"), errors="replace") as f: r = [x.strip() for x in f if x.strip() and not re.search("dbus|enchant|goa|GCR|portal|parser|DOCTYPE|\\^|Gdk:Event", x, re.I)]
            return r[-1][:160] if r else ""
        except OSError: return ""


class Posta(N.Navigatore):
    PORTA, NOME = 3133, "Geary"
    def __init__(s, dove=None): super().__init__(dove); s.arriva = s.primo = None; s.dopo = 0; s.giu = [], 0; s.resto = b""
    def accendi(s, url=None):
        from schermo import Schermo
        if m := manca(): s.manda("E", "Sul PC manca " + m[0].split(":")[0] + ": lancia posta.py controlla"); return
        os.makedirs(CORSA, mode=0o700, exist_ok=True); s.riparti = False; s.resto = b""
        s.S = Schermo(s.W, s.H, os.path.join(CORSA, "schermo"), open(os.environ["NAVIGATORE_REGISTRO"], "w") if os.environ.get("NAVIGATORE_REGISTRO") else None, topo=True)
        s.S.su_titolo, s.S.su_campo, s.S.su_copia = s.di_titolo, s.di_campo, s.di_copia; s.D = N.Disegno(s.S); s.chrome = Geary(); s.chrome.parte(s.scuro, url); s.visti = s.torna = None; s.primo = None; s.dopo = 0
        if s.appunti: s.S.appunti(s.appunti)
    def spento(s): s.chrome.chiudi(); shutil.rmtree(CASA + "/allegati", ignore_errors=True); super().spento()
    def riga(s, r):
        c, a = r[:1], r[2:]
        if c in "opumg": return                 # le cose di Chrome qui non ci sono
        if c == "w": s.componi(urllib.parse.quote(email.utils.parseaddr(a)[1][:300] or a.strip()[:300], safe="@"))
        elif c == "f": s.file(r)
        else:
            campo = s.S and s.S.campo; super().riga(r)
            if c == "t" and s.S:
                s.primo = None; v = a.split()
                if a[:1] == "g": s.giu = v[2:], time.monotonic()
                elif a[:1] == "s" and v[2:] == s.giu[0] and time.monotonic() - s.giu[1] < .5:
                    x, y = map(int, v[2:])
                    if len(s.S.top) == 1 and y > 50 and x > s.lista() and not s.S.menu() and not s.freccia(): s.primo = time.monotonic() + .5, x, y
                if a[:1] == "s" and campo: s.dopo = time.monotonic() + .4
    def componi(s, dest):                       # un messaggio nuovo, in Geary che sia gia' aperto o no
        if s.chrome and s.chrome.finire: s.riparti = True; return
        if not s.chrome: s.accendi("mailto:" + dest)
        else: s.chrome.apri("mailto:" + dest); s.primo = None
    def file(s, r):                             # "f lunghezza nome", e poi "f+ pezzo" finche' non c'e' tutto
        if r[1:2] != "+":
            n, _, nome = r[2:].partition(" "); n = int(n); nome = re.sub(r"[\x00-\x1f/\\]", "_", nome).lstrip(".")[:120] or "file"
            s.arriva = [n, nome, bytearray()] if 0 < n <= MASSIMO else None; return
        if not s.arriva: return
        n, nome, b = s.arriva; b += base64.b64decode(r[3:], validate=True)
        if len(b) < n: return
        s.arriva = None
        if len(b) != n: return
        d = os.path.join(CASA, "allegati", str(time.monotonic_ns())); os.makedirs(d, mode=0o700)
        with open(os.path.join(d, nome), "wb") as f: f.write(b)
        s.manda("O", "preso"); s.componi("?attach=" + urllib.parse.quote(f"/casa/allegati/{os.path.basename(d)}/{nome}"))
    def tasto(s, nome):
        if nome != "indietro": s.S.comando(nome); return
        if s.S.menu(): s.S.chiudi_pop()
        elif len(s.S.top) > 1: s.S.chiudi_ultima()
        elif s.freccia(): s.S.tocco("g", 0, 24, 22); s.S.tocco("s", 0, 24, 22)
        s.torna = None
    def freccia(s):                             # in alto a sinistra c'e' un pulsante (la freccia, o "Annulla")? Si guarda se ha un bordo; nella prima pagina li' c'e' solo la rotellina, piu' piccola
        S = s.S; v = lambda x, y: S.px[(y * S.W + x) * 4 + 1]
        return any(abs(v(24, y) - v(2, y)) > 8 for y in (5, 6, 7)) and any(abs(v(24, y) - v(2, y)) > 8 for y in (38, 39, 40, 41))
    def lista(s): return 360 if s.S.W > s.S.H else 0         # dove comincia l'elenco dei messaggi: a sinistra ci sono le cartelle
    def accesa(s, y):                           # la riga e' del blu di quello che e' scelto?
        b, g, r = s.S.px[(i := (y * s.S.W + s.lista() + 8) * 4):i + 3]; return b > 150 and b > r + 90 and g > r
    def puo_tornare(s):
        si = len(s.S.top) > 1 or s.S.menu() or s.freccia()
        if si != s.torna: s.torna = si; s.manda("B", "1" if si else "0")
    def di_titolo(s, t): s.manda("T", t.replace("—", "•")[:200])          # i caratteri dell'iPad la lineetta lunga non ce l'hanno
    def di_google(s): pass
    def lavora(s, ora):
        super().lavora(ora)
        if not s.S or not s.chrome or not s.chrome.vivo(): return
        # A volte il primo tocco su un messaggio lo sceglie e basta (la riga si accende, ma l'elenco resta): allora lo si tocca di nuovo noi
        if s.primo and ora > s.primo[0]:
            _, x, y = s.primo; s.primo = None
            if len(s.S.top) == 1 and not s.S.menu() and not s.freccia() and s.accesa(y): s.S.tocco("g", 0, x, y); s.S.tocco("s", 0, x, y)
        # Toccando sotto il testo di un messaggio, Geary ci va ma non dice che si puo' scrivere: se ne accorge con un tasto
        if s.dopo and ora > s.dopo:
            s.dopo = 0
            if not s.S.campo and not s.S.menu() and len(s.S.top) == 1 and s.freccia(): s.S.comando("inizio")
        try: s.resto += os.read(s.chrome.apre, 4096)
        except (OSError, TypeError): return
        *v, s.resto = s.resto.split(b"\n"); s.resto = s.resto[-4096:]
        for u in v:
            u = u.decode("utf-8", "replace")
            if re.fullmatch(r"https?://[^\s\x00-\x1f\x7f\"<>\\]{1,2000}", u): s.manda("O", "link " + u)
    def quanto(s, ora): return min(super().quanto(ora), *(max(0, t - ora) + .01 for t in (s.primo and s.primo[0], s.dopo) if t), .4 if s.S and s.vede else 1)


UNITA = N.UNITA.replace("Navigatore: Chrome", "Posta: Geary")
def manca():
    m = []
    for p, x in (("geary", "Geary: su Arch, Debian, Ubuntu e Fedora e' il pacchetto geary"), ("bwrap", "bubblewrap: e' il recinto che separa Geary dai file del PC"), ("dbus-run-session", "dbus-run-session: e' nel pacchetto di D-Bus"),
                 ("gnome-keyring-daemon", "gnome-keyring: ci stanno le password")):
        if not shutil.which(p): m.append(x)
    try: import schermo
    except SystemExit as e: m.append(str(e))
    return m
def unico():
    os.makedirs(DATI, mode=0o700, exist_ok=True); f = open(os.path.join(DATI, "in-uso"), "w")
    try: fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError: raise SystemExit("La Posta dell'iPad gira gia' su questo PC (forse l'hai installata: systemctl --user status posta).")
    return f
def main():
    a = sys.argv[1:]
    if a == ["installa"] or a == ["togli"]: N.installa(a == ["installa"], "posta", UNITA, __file__, DATI); return
    if a == ["controlla"]: m = manca(); print("\n".join("Manca " + x for x in m) if m else "C'e' tutto: Geary, bubblewrap, D-Bus, il portachiavi e le librerie."); raise SystemExit(bool(m))
    if a == ["dimentica"]: f = unico(); shutil.rmtree(CASA, ignore_errors=True); print("Cancellati account, password e messaggi scaricati. Sul server la posta resta, e anche i file fra gli scaricati."); return
    if a and not (len(a) == 2 and a[0] == "--dove"): print(__doc__); return
    f = unico(); m = manca()
    if m: print("\n".join("Manca " + x for x in m), file=sys.stderr)
    shutil.rmtree(CASA + "/allegati", ignore_errors=True)
    p = Posta((a[1].split(":")[0], int(a[1].split(":")[1])) if a else None)
    def ferma(*_): p.basta = True
    signal.signal(signal.SIGTERM, ferma); signal.signal(signal.SIGINT, ferma); N.di("Pronto: apri Posta sull'iPad."); p.giro()


if __name__ == "__main__": main()
