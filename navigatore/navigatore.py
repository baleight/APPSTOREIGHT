#!/usr/bin/env python3
"""navigatore.py - Chrome sull'iPad 1 con Linux: e' la parte per il PC dell'app Navigatore.

    navigatore.py             parte e aspetta: appena sull'iPad si apre il Navigatore, si collega (Ctrl+C per fermarlo)
    navigatore.py installa    lo fa partire da solo, con la tua sessione;  navigatore.py togli: non piu'
    navigatore.py controlla   dice se su questo PC manca qualcosa
    navigatore.py dimentica   cancella accessi, cookie, cronologia e schede di questo browser
    navigatore.py google      per usare il tuo account Google anche in Posta, Agenda, Contatti e YouTube: dice che cosa serve

L'iPad ha 256 MB di memoria: un browser di oggi non ci sta. Cosi' Chrome gira qui, in uno schermo privato (schermo.py) che sul PC non si vede, e
l'iPad gli fa da schermo, dita e tastiera. Ha un profilo suo, separato da quello del Chrome che usi sul PC, e sta in un recinto (bubblewrap): dei
file del PC vede solo la cartella degli scaricamenti dell'iPad.
Passa tutto dal cavo USB: e' questo programma che si collega all'iPad (192.168.7.2, porta 3132), mai il contrario. Dall'iPad accetta solo tocchi,
testo, tasti e indirizzi http. Che cosa si dicono e' scritto all'inizio di nv.c.
Servono Linux, Python 3.10, Google Chrome (o Chromium), bubblewrap, libpixman e libturbojpeg.  GPL-2.0 o successiva."""
import collections, fcntl, json, os, queue, re, select, shlex, shutil, signal, socket, sqlite3, struct, subprocess, sys, time
if (QUI := os.path.dirname(os.path.abspath(__file__))) not in sys.path: sys.path.insert(0, QUI)          # con python3 -I non c'e'
import consenso

IPAD, PORTA, VERSIONE = "192.168.7.2", 3132, 1
DATI = os.path.join(os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share"), "navigatore")
CORSA = os.path.join(os.environ.get("XDG_RUNTIME_DIR") or DATI, "navigatore")
CONTI = os.environ.get("NAVIGATORE_CONTI")
RESTA = 600                                     # secondi che Chrome resta aperto se l'iPad sparisce senza salutare (il cavo)
GRANDE = 90000                                  # pixel: i pezzi piu' piccoli partono subito nitidi
CW, CH, QUIETE = 128, 64, .2                    # le caselle in cui si ricorda dove l'immagine e' solo discreta, e dopo quanto si rifa' nitida
BROWSER = [("/opt/google/chrome/chrome", "/etc/opt/chrome"), ("/usr/lib/chromium/chromium", "/etc/chromium"), ("/usr/lib64/chromium-browser/chromium-browser", "/etc/chromium"), ("/usr/lib/chromium-browser/chromium-browser", "/etc/chromium")]
ETC = ["resolv.conf", "hosts", "nsswitch.conf", "ssl", "ca-certificates", "ca-certificates.conf", "pki", "fonts", "ld.so.cache", "ld.so.conf", "ld.so.conf.d", "gtk-3.0", "gai.conf", "host.conf", "mime.types", "alternatives"]
CRITERI = {     # le regole che Chrome segue (chrome://policy): valgono solo per questo, perche' il file si vede solo dentro il recinto
    "URLBlocklist": ["file://*", "devtools://*", "localhost", "127.0.0.1", "0.0.0.0", "[::1]", "192.168.7.1", "192.168.7.2"], "URLAllowlist": [f"http://127.0.0.1:{p}" for p in consenso.PORTE], "LocalNetworkAccessBlockedForUrls": ["*"], "DeveloperToolsAvailability": 2, "RemoteDebuggingAllowed": False, "BackgroundModeEnabled": False,
    "SyncDisabled": True, "BrowserSignin": 0, "PasswordManagerEnabled": False, "ExtensionInstallBlocklist": ["*"], "DefaultGeolocationSetting": 2, "DefaultNotificationsSetting": 2, "AudioCaptureAllowed": False, "VideoCaptureAllowed": False,
    "ScreenCaptureAllowed": False, "DefaultWebUsbGuardSetting": 2, "DefaultWebHidGuardSetting": 2, "DefaultSerialGuardSetting": 2, "DefaultWebBluetoothGuardSetting": 2, "PrintingEnabled": False, "MetricsReportingEnabled": False,
    "PromptForDownloadLocation": False, "DownloadDirectory": "/scaricati", "DefaultBrowserSettingEnabled": False, "RestoreOnStartup": 1, "PromotionsEnabled": False, "BrowserGuestModeEnabled": False, "BrowserAddPersonEnabled": False,
    "HardwareAccelerationModeEnabled": False, "GenAILocalFoundationalModelSettings": 1, "AIModeSettings": 1, "HelpMeWriteSettings": 2, "TabCompareSettings": 2, "HistorySearchSettings": 2, "LensOverlaySettings": 1, "LensRegionSearchEnabled": False,
    "DefaultFileSystemReadGuardSetting": 2, "DefaultFileSystemWriteGuardSetting": 2, "DefaultLocalFontsSetting": 2, "DefaultIdleDetectionSetting": 2, "DefaultSensorsSetting": 2, "DefaultWindowManagementSetting": 2, "EnableMediaRouter": False,
    "BrowserLabsEnabled": False, "DefaultSearchProviderEnabled": True, "WebAppInstallByUserEnabled": False, "UrlKeyedAnonymizedDataCollectionEnabled": False, "SpellCheckServiceEnabled": False, "ImportSavedPasswords": False}
OPZIONI = ["--ozone-platform=wayland", "--disable-gpu", "--enable-wayland-ime", "--wayland-text-input-version=3", "--password-store=basic", "--no-first-run", "--no-default-browser-check", "--disable-breakpad", "--lang=it",
           "--top-chrome-touch-ui=enabled", "--touch-events=enabled", "--enable-features=OverlayScrollbar", "--disable-features=TouchDragAndDrop"]

# il motore scelto in Internet, nelle impostazioni: vale anche per la barra di Chrome (nell'ordine di ws_e, in webconf.h)
MOTORI = [("DuckDuckGo", "https://duckduckgo.com/?q={searchTerms}"), ("Bing", "https://www.bing.com/search?q={searchTerms}"), ("Google", "https://www.google.com/search?q={searchTerms}"), ("Wikipedia", "https://it.wikipedia.org/w/index.php?search={searchTerms}")]

def scaricati():                                # la cartella degli scaricamenti dell'utente, e dentro una per l'iPad
    try: d = subprocess.run(["xdg-user-dir", "DOWNLOAD"], capture_output=True, text=True, timeout=5).stdout.strip()
    except (OSError, subprocess.TimeoutExpired): d = ""
    return os.path.join(d if d and d != os.path.expanduser("~") else os.path.expanduser("~/Downloads"), "iPad")
def browser(): return next(((b, c) for b, c in BROWSER if os.access(b, os.X_OK)), None)
def di(*a): print(*a, file=sys.stderr, flush=True)


# ------------------------------------------------------------------ che cosa mandare
def _area(r): return (r[2] - r[0]) * (r[3] - r[1])
def _unione(a, b): return min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3])
def unisci(rett, W, H):                         # pochi rettangoli (x0, y0, x1, y1) al posto di tanti, allineati ai quadratini del JPEG
    r = list({(x & ~15, y & ~15, min(W, x + w + 15 & ~15), min(H, y + h + 15 & ~15)) for x, y, w, h in rett})
    while len(r) > 1:
        c = min(((_area(u := _unione(r[i], r[j])) - _area(r[i]) - _area(r[j]), i, j, u) for i in range(len(r)) for j in range(i)), key=lambda t: t[0]) if len(r) <= 24 else None
        if not c:                               # tantissimi: uno solo
            u = r[0]
            for x in r[1:]: u = _unione(u, x)
            return [u]
        if c[0] > 6000 and len(r) <= 5: break   # riunirli vorrebbe dire rimandare troppo di quello che non e' cambiato
        r[c[1]] = c[3]; del r[c[2]]
    return r


class Disegno:
    """i pezzi cambiati partono subito, a qualita' media se sono grandi; poi, dove non cambia piu' niente, la stessa cosa nitida"""
    def __init__(s, S):
        from schermo import Jpeg
        s.S, s.j, s.da_rifare = S, Jpeg(), {}
    def pezzo(s, x0, y0, x1, y1, bene, ultimo):
        d = s.j(s.S, x0, y0, x1 - x0, y1 - y0, 90 if bene else 75, 0 if bene else 2)
        return struct.pack("<IBHHHHBHH", 13 + len(d), 70, x0, y0, x1 - x0, y1 - y0, ultimo, s.S.W, s.S.H) + d
    def subito(s, ora):                         # -> i byte di un fotogramma, o b""
        r = unisci(s.S.prendi(), s.S.W, s.S.H); o = []
        for i, (x0, y0, x1, y1) in enumerate(r):
            bene = (x1 - x0) * (y1 - y0) <= GRANDE; o.append(s.pezzo(x0, y0, x1, y1, bene, i == len(r) - 1))
            for cy in range(y0 // CH, (y1 + CH - 1) // CH):
                for cx in range(x0 // CW, (x1 + CW - 1) // CW):
                    if not bene: s.da_rifare[cy, cx] = ora
                    elif (cy, cx) in s.da_rifare: s.da_rifare[cy, cx] = ora
        return b"".join(o)
    def quando(s): return min(s.da_rifare.values()) + QUIETE if s.da_rifare else None
    def nitido(s, ora):                         # una striscia alla volta: se intanto si tocca, il tocco non aspetta
        pronte = {c for c, t in s.da_rifare.items() if ora - t >= QUIETE}
        if not pronte: return b""
        cy, cx = min(pronte); a = cx; b = cy + 1
        while (cy, a) in pronte: a += 1
        if all((cy + 1, x) in pronte for x in range(cx, a)): b += 1
        for y in range(cy, b):
            for x in range(cx, a): del s.da_rifare[y, x]
        return s.pezzo(cx * CW, cy * CH, min(s.S.W, a * CW), min(s.S.H, b * CH), True, 1)
    def scorda(s): s.da_rifare = {}


# ------------------------------------------------------------------ il suono: un'uscita finta, solo per questo Chrome, da cui lo si riprende
class Suono:
    USCITA = "navigatore_ipad"
    def __init__(s): s.modulo = s.p = None; s.muto = 0
    def pronta(s):                              # il nome da dare a Chrome, o None se qui il suono non si puo' prendere
        if s.modulo: return s.USCITA
        if not (shutil.which("pactl") and shutil.which("parec")): return None
        s._togli_vecchie()
        r = subprocess.run(["pactl", "load-module", "module-null-sink", "sink_name=" + s.USCITA, "rate=48000", "channels=2", "sink_properties=device.description=iPad"], capture_output=True, text=True)
        s.modulo = r.stdout.strip() if r.returncode == 0 else None; return s.USCITA if s.modulo else None
    def _togli_vecchie(s):                      # rimasta da un'altra volta
        for r in subprocess.run(["pactl", "list", "short", "modules"], capture_output=True, text=True).stdout.splitlines():
            if s.USCITA in r: subprocess.run(["pactl", "unload-module", r.split("\t")[0]], capture_output=True)
    def ascolta(s):
        if s.modulo and not s.p: s.p = subprocess.Popen(["parec", "-d", s.USCITA + ".monitor", "--format=s16le", "--rate=48000", "--channels=2", "--latency-msec=20"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL); os.set_blocking(s.p.stdout.fileno(), False)
    def fd(s): return s.p.stdout.fileno() if s.p else None
    def leggi(s):                               # b"" = silenzio: non si manda niente
        try: d = os.read(s.p.stdout.fileno(), 32768)
        except BlockingIOError: return b""
        except OSError: d = b""
        if not d: s.zitto(); return b""
        s.muto = s.muto + len(d) if d.count(0) == len(d) else 0
        return d if s.muto < 96000 else b""
    def zitto(s):
        if s.p: s.p.kill(); s.p.stdout.close(); s.p.wait(); s.p = None
    def via(s):
        s.zitto()
        if s.modulo: subprocess.run(["pactl", "unload-module", s.modulo], capture_output=True); s.modulo = None


# ------------------------------------------------------------------ Chrome, nel suo recinto
class Chrome:
    def __init__(s, uscita, motore=2): s.uscita, s.motore, s.tinta = uscita, motore, ""; s.p = None; s.nato = s.finire = 0
    def recinto(s, etc):
        r = ["bwrap", "--unshare-pid", "--unshare-ipc", "--unshare-uts", "--unshare-cgroup-try", "--hostname", "ipad", "--die-with-parent", "--new-session", "--cap-drop", "ALL", "--ro-bind", "/usr", "/usr", "--tmpfs", "/etc"]
        for n in ETC: r += ["--ro-bind-try", "/etc/" + n, "/etc/" + n]
        if os.path.exists("/etc/localtime"): r += ["--symlink", os.path.realpath("/etc/localtime"), "/etc/localtime"]         # il fuso orario si legge dal nome a cui porta
        for a in ("lib", "lib64", "bin", "sbin"): r += ["--symlink", os.readlink("/" + a), "/" + a] if os.path.islink("/" + a) else ["--ro-bind-try", "/" + a, "/" + a]
        r += ["--ro-bind-try", "/opt/google", "/opt/google", "--proc", "/proc", "--dev", "/dev", "--tmpfs", "/dev/shm", "--ro-bind", "/sys", "/sys", "--tmpfs", "/tmp", "--ro-bind-try", "/run/systemd/resolve", "/run/systemd/resolve",
              "--ro-bind-try", "/run/NetworkManager", "/run/NetworkManager", "--ro-bind", os.path.join(DATI, "criteri"), etc + "/policies/managed", "--bind", os.path.join(DATI, "casa"), "/casa", "--bind", os.path.join(DATI, "chrome"), "/profilo",
              "--bind", s.scaricati, "/scaricati", "--dir", "/corsa", "--ro-bind", os.path.join(CORSA, "schermo"), "/corsa/schermo"]
        if s.uscita: r += ["--ro-bind-try", os.path.join(os.environ.get("XDG_RUNTIME_DIR", "/nessuno"), "pulse/native"), "/corsa/suono"]
        return r
    def parte(s, scuro, tinta, url=None):
        prog, etc = browser(); s.scaricati = os.environ.get("NAVIGATORE_SCARICATI") or scaricati(); os.makedirs(s.scaricati, exist_ok=True)
        for d in ("casa", "chrome", "criteri"): os.makedirs(os.path.join(DATI, d), mode=0o700, exist_ok=True)
        os.chmod(DATI, 0o700)
        s.tinta = tinta; s.criteri()
        s._preferenze(); amb = {"HOME": "/casa", "PATH": "/usr/bin:/bin", "LANG": os.environ.get("LANG", "it_IT.UTF-8"), "XDG_RUNTIME_DIR": "/corsa", "WAYLAND_DISPLAY": "/corsa/schermo", "GTK_THEME": "Adwaita:dark" if scuro else "Adwaita"}
        if os.environ.get("TZ"): amb["TZ"] = os.environ["TZ"]
        if s.uscita: amb.update(PULSE_SERVER="unix:/corsa/suono", PULSE_SINK=s.uscita)
        a = [prog, "--user-data-dir=/profilo"] + OPZIONI + (["--force-dark-mode"] if scuro else []) + ([] if s.uscita else ["--mute-audio"]) + shlex.split(os.environ.get("NAVIGATORE_OPZIONI", "")) + ([url] if url else [])
        with open(os.path.join(DATI, "chrome.log"), "wb") as log: s.p = subprocess.Popen(s.recinto(etc) + a, env=amb, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
        s.nato = time.monotonic(); s.finire = 0
    def criteri(s):                             # Chrome li rilegge da solo quando cambiano
        n, u = MOTORI[s.motore]
        with open(os.path.join(DATI, "criteri", "ipad.json"), "w") as f: json.dump({**CRITERI, "DefaultSearchProviderName": n, "DefaultSearchProviderKeyword": n.lower(), "DefaultSearchProviderSearchURL": u, **({"BrowserThemeColor": s.tinta} if s.tinta else {})}, f)
    def _preferenze(s):                         # se l'ultima volta e' stato interrotto (la corrente, il PC spento) riapre le schede senza chiedere; i file da mandare a un sito si cercano fra gli scaricati
        f = os.path.join(DATI, "chrome/Default/Preferences"); os.makedirs(os.path.dirname(f), mode=0o700, exist_ok=True)
        try:
            with open(f, encoding="utf-8") as g: d = json.load(g)
        except FileNotFoundError: d = {}
        except (OSError, ValueError): return    # rovinato: ci pensa Chrome
        if not isinstance(d, dict): return
        if d.get("profile", {}).get("exit_type", "Normal") != "Normal": d["profile"]["exit_type"] = "Normal"
        d["selectfile"] = {**d.get("selectfile", {}), "last_directory": "/scaricati"}
        with open(f + "~", "w", encoding="utf-8") as g: json.dump(d, g, ensure_ascii=False, separators=(",", ":"))
        os.replace(f + "~", f)
    def vivo(s): return s.p is not None and s.p.poll() is None
    def capo(s):                                # il processo principale di Chrome, dentro il recinto
        da = [s.p.pid]
        while da:
            p = da.pop(0)
            try:
                with open(f"/proc/{p}/cmdline", "rb") as f: c = f.read().split(b"\0")
                if os.path.basename(c[0]) in (b"chrome", b"chromium", b"chromium-browser") and not any(x.startswith(b"--type=") for x in c): return p
                with open(f"/proc/{p}/task/{p}/children") as f: da += [int(x) for x in f.read().split()]
            except OSError: pass
        return None
    def apri(s, url):                           # come scrivere "chrome INDIRIZZO" quando gira gia': glielo si chiede dalla sua presa, che sta nel recinto. Si apre in una scheda nuova, senza una pagina di prima
        try:
            via = os.readlink(os.path.join(DATI, "chrome/SingletonSocket"))
            if not re.fullmatch(r"/tmp/[\w.]+/SingletonSocket", via): return False
            with socket.socket(socket.AF_UNIX) as k:
                k.settimeout(1); k.connect(f"/proc/{s.capo()}/root{via}"); k.sendall(b"\0".join([b"START", b"/", b"chrome", url.encode()])); k.shutdown(socket.SHUT_WR); return k.recv(16).startswith(b"ACK")
        except OSError: return False
    def saluta(s):                              # con garbo: salva i cookie e le schede. Intanto lo schermo deve restare acceso, senno' li perde
        if not s.vivo() or s.finire: return
        s.finire = time.monotonic() + 8; p = s.capo()
        try: os.kill(p or s.p.pid, signal.SIGTERM)
        except ProcessLookupError: pass
    def perche(s):                              # l'ultima cosa utile che ha detto
        try:
            with open(os.path.join(DATI, "chrome.log"), errors="replace") as f: r = [x.strip() for x in f if x.strip() and not re.search("dbus|gcm|devtools|drmGet|vaapi|machine-id", x, re.I)]
            return re.sub(r"^\[[^]]*\]\s*", "", r[-1])[:160] if r else ""
        except OSError: return ""


# ------------------------------------------------------------------ il collegamento con l'iPad
def scheda_usb():                               # la rete del cavo: (nome, indirizzo di questo PC). Solo se e' davvero una presa USB
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        for n in sorted(os.listdir("/sys/class/net")):
            if "/usb" not in os.path.realpath(f"/sys/class/net/{n}/device"): continue
            try: ip = socket.inet_ntoa(fcntl.ioctl(s.fileno(), 0x8915, struct.pack("256s", n.encode()[:15]))[20:24])
            except OSError: continue
            if ip.startswith("192.168.7."): return n, ip
    return None


VUOTA = re.compile("Nuova scheda|New Tab")
class Navigatore:
    PORTA, NOME = PORTA, "Chrome"               # la Posta (posta.py) ha i suoi
    def __init__(s, dove=None):
        s.dove, s.ipad, s.S, s.D, s.chrome, s.suono, s.copione = dove, None, None, None, None, Suono(), None; s.motore, s.cattura, s.preso = 2, 0, None; s.consenso = None; s.esiti = queue.SimpleQueue(); s.campana = os.pipe()
        s.basta = s.riparti = False; s.vede = False; s.volo = 0; s.riprova = s.battuto = s.sparito = s.guardato = 0; s.buf = b""; s.appunti = s.torna = s.biscotti = None; s.menu_era = False; s.indietro = 0; s.nostro = False; s.google = "0"; s.W, s.H, s.scuro, s.tinta = 1024, 676, False, ""; s.visti = None; s.aspetta = s.t_volo = 0; s.conti = [0, 0, 0, 0.]; s.partiti = collections.deque(maxlen=4); s.t_conti = 0

    # ---- la presa
    def collega(s):
        k = socket.socket(); k.settimeout(.5)
        try:
            if not s.dove:
                u = scheda_usb()
                if not u: k.close(); return
                try: k.setsockopt(socket.SOL_SOCKET, 25, u[0].encode() + b"\0")         # SO_BINDTODEVICE: solo dal cavo
                except PermissionError: pass    # kernel piu' vecchi del 5.7
                k.bind((u[1], 0))
            # se l'iPad si riavvia o si stacca il cavo nessuno saluta: ce ne si accorge entro una decina di secondi, e ci si ricollega
            k.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
            for o, v in ((socket.TCP_KEEPIDLE, 4), (socket.TCP_KEEPINTVL, 2), (socket.TCP_KEEPCNT, 3), (socket.TCP_USER_TIMEOUT, 10000)): k.setsockopt(socket.IPPROTO_TCP, o, v)
            k.connect(s.dove or (IPAD, s.PORTA)); k.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); k.settimeout(5)
        except OSError: k.close(); return
        s.ipad = k; s.buf = b""; s.volo = 0; s.vede = False; s.manda("I", f"{VERSIONE} {socket.gethostname()}")
    def manda(s, tipo, d=b""):
        if isinstance(d, str): d = d.replace("\n", " ").encode()
        s.spedisci(struct.pack("<IB", len(d), ord(tipo)) + d)
    def spedisci(s, b):
        if not s.ipad: return
        try: s.ipad.sendall(b); s.conti[1] += len(b)
        except OSError: s.perso()
    def perso(s):                               # l'app si e' chiusa, o il cavo e' staccato
        if s.ipad: s.ipad.close(); s.ipad = None
        s.vede = False; s.sparito = time.monotonic(); s.suono.zitto()

    # ---- quello che dice l'iPad: una riga per ogni cosa
    def dall_ipad(s):
        try: d = s.ipad.recv(65536)
        except OSError: d = b""
        if not d: s.perso(); return
        s.buf += d; *righe, s.buf = s.buf.split(b"\n")
        if len(s.buf) > 1 << 17: s.perso(); return
        for r in righe:
            try: s.riga(r.decode("utf-8", "replace"))
            except (ValueError, IndexError) as e: di(f"Una riga dell'iPad che non capisco ({r[:1]!r}): {e}")
            if not s.ipad: return
    def riga(s, r):
        c, a = r[:1], r[2:]; S = s.S
        if c == "a":
            s.volo = max(0, s.volo - 1); s.conti[2] += 1; s.conti[3] += time.monotonic() - s.partiti.popleft() if s.partiti else 0
        elif c == "t" and S: t, n, x, y = a.split(); S.tocco(t, int(n) & 1, max(0, min(S.W - 1, int(x))), max(0, min(S.H - 1, int(y)))) if t in ("g", "m", "s", "x") else None
        elif c == "x" and S: S.scrivi("".join(x for x in a if x >= " ")[:4000])
        elif c == "k" and S: s.tasto(a)
        elif c == "c": s.appunti = a.replace("\x1f", "\n")[:8000]; S and S.appunti(s.appunti)
        elif c == "V":                          # l'iPad si presenta: versione, misure della pagina, tema
            v, w, h, scuro, tinta = a.split()
            if int(v) != VERSIONE: di(f"L'app sull'iPad e' di un'altra versione ({v}, qui {VERSIONE}): aggiorna quella o questo programma."); s.perso(); s.riprova = time.monotonic() + 30; return
            s.W, s.H, s.scuro, s.tinta = max(320, min(1024, int(w))), max(320, min(1024, int(h))), scuro == "1", "#" + tinta if re.fullmatch(r"[0-9a-f]{6}", tinta) else ""
        elif c == "s": w, h = a.split(); s.W, s.H = max(320, min(1024, int(w))), max(320, min(1024, int(h))); S and S.ridimensiona(s.W, s.H); s.D and s.D.scorda()
        elif c == "v": s.visibile(a == "1")
        elif c == "o": s.apri(a)
        elif c == "p": s.prima(a)
        elif c == "u" and S: s.copione = s._indirizzo(); s.aspetta = 0
        elif c == "m":
            if 0 <= int(a) < len(MOTORI) and int(a) != s.motore:
                s.motore = int(a)
                if s.chrome: s.chrome.motore = s.motore; s.chrome.criteri()
        elif c == "g": s.chiedi_google(a)
        elif c == "q": s.chrome and s.chrome.saluta()
    def tasto(s, nome):                         # "intero" fa come F11; ma se a tutto schermo ci e' andato il sito (un video), si esce con Esc
        if nome == "intero" and s.S.pieno() and not s.nostro: nome = "esc"
        elif nome == "intero": s.nostro = not s.S.pieno()
        elif nome == "indietro" and s.menu(): nome = "esc"          # prima si chiude quello che sta sopra la pagina: un menu, i suggerimenti della barra
        elif nome == "indietro" and len(s.S.top) > 1 and not s.freccia(): s.S.chiudi_ultima(); return
        s.S.comando(nome)
        if nome == "indietro": s.indietro = time.monotonic()
    def di_pieno(s, si): s.nostro = s.nostro and si; s.manda("G", "1" if si else "0")
    def visibile(s, si):
        s.vede = si
        if not si: return
        if s.chrome and s.chrome.vivo() and not s.chrome.finire: s.S.ridimensiona(s.W, s.H); s.S.tutto(); s.D.scorda(); s.torna = None; s.di_titolo(s.S.titolo); s.di_campo(s.S.campo); s.di_pieno(s.S.pieno()); s.manda("W", s.google); s.suono.ascolta()
        elif s.chrome: s.riparti = True         # sta ancora chiudendo: appena ha finito si riapre
        else: s.accendi()

    # ---- Chrome
    def accendi(s, url=None):
        from schermo import Schermo
        if not browser() or not shutil.which("bwrap"): s.manda("E", "Sul PC manca " + ("bubblewrap" if browser() else "Google Chrome") + ": lancia navigatore.py controlla"); return
        os.makedirs(CORSA, mode=0o700, exist_ok=True); s.riparti = False
        s.S = Schermo(s.W, s.H, os.path.join(CORSA, "schermo"), open(os.environ["NAVIGATORE_REGISTRO"], "w") if os.environ.get("NAVIGATORE_REGISTRO") else None); s.S.su_titolo, s.S.su_campo, s.S.su_copia, s.S.su_pieno = s.di_titolo, s.di_campo, s.di_copia, s.di_pieno; s.nostro = False
        s.D = Disegno(s.S); s.chrome = Chrome(None if os.environ.get("NAVIGATORE_MUTO") else s.suono.pronta(), s.motore); s.chrome.parte(s.scuro, s.tinta, url); s.suono.ascolta(); s.visti = s.torna = None
        if s.appunti: s.S.appunti(s.appunti)
    def spento(s):                              # Chrome non c'e' piu': chiuso dall'utente, da noi o caduto
        c = s.chrome; s.chrome = None; s.S.spegni(); s.S = s.D = s.copione = None; s.volo = 0; s.suono.via(); ora = time.monotonic()
        if s.riparti and s.ipad: s.accendi(); return
        if c.p.returncode and ora - c.nato < 5 and not c.finire: di(s.NOME, "non parte:", c.perche()); s.manda("E", s.NOME + " non parte: " + c.perche())
        else: s.manda("X")
    def apri(s, url):
        if not re.fullmatch(r"https?://[^\s\x00-\x1f\x7f\"<>\\]{1,2000}", url): return
        if not s.chrome: s.accendi(url)
        elif s.S and not s.chrome.apri(url): s.copione = s._apri(url); s.aspetta = 0; s.passo()
    def prima(s, url):                          # Internet appena aperto: se Chrome non ha niente da mostrare, la pagina di apertura
        if re.fullmatch(r"https?://[^\s\x00-\x1f\x7f\"<>\\]{1,2000}", url) and s.S and not s.copione: s.copione = s._prima(url); s.aspetta = 0
    def _prima(s, url):
        S = s.S; yield (lambda: S.fk and S.titolo), 10
        yield None, .3
        if VUOTA.match(S.titolo or ""): yield from s._apri(url)
    def _indirizzo(s):                          # l'indirizzo della pagina, per i preferiti dell'iPad: lo si copia dalla barra, come farebbe una persona. Gli appunti restano quelli di prima
        S = s.S; s.preso = None; s.cattura = time.monotonic() + 3; S.comando("indirizzo"); yield (lambda: (S.campo or {}).get("scopo") == "url"), 1
        S.comando("tutto"); yield None, .05
        S.comando("copia"); yield (lambda: s.preso is not None), 1.5
        S.comando("esc"); yield None, .05
        S.comando("esc"); s.cattura = 0
        if s.appunti: S.appunti(s.appunti)
        s.manda("O", "pagina " + (s.preso if re.fullmatch(r"https?://[^\s\x00-\x1f\x7f\"<>\\]{1,1000}", s.preso or "") else "-"))
    def _apri(s, url):                          # di riserva: scrivendolo nella barra, come farebbe una persona
        S = s.S; yield (lambda: S.fk and S.titolo), 10
        S.comando("indirizzo" if VUOTA.match(S.titolo) else "scheda"); yield (lambda: (S.campo or {}).get("scopo") == "url"), 2
        S.scrivi(url); yield None, .12
        S.comando("canc"); yield None, .05      # via quello che la barra avesse aggiunto da se'
        S.comando("invio")
    def passo(s):
        ora = time.monotonic()
        while s.copione:
            if s.aspetta:
                cond, fine = s.aspetta
                if not (cond and cond()) and ora < fine: return
            try: c, t = next(s.copione); s.aspetta = (c, ora + t)
            except StopIteration: s.copione = None; s.aspetta = 0
    def di_titolo(s, t): s.manda("T", re.sub(r" [-–—] (Google Chrome|Chromium)$", "", t)[:200])
    def di_campo(s, c):                         # dove si scrive: il tipo e il rettangolo del cursore
        S = s.S
        if s.cattura > time.monotonic(): return
        if not c: s.manda("K", "0"); return
        x, y, w, h = c.get("cursore", (0, -1, 0, 0)); ox, oy = S.dove(S.fk) if S.fk else (0, 0); s.manda("K", f"1 {c.get('scopo', 'normale')} {x + (ox or 0)} {y + (oy or 0) if y >= 0 else -1} {w} {h}")
    def di_copia(s, t):
        if s.cattura > time.monotonic(): s.preso = t; return
        s.appunti = t[:8000]; s.ipad and s.spedisci(struct.pack("<IB", len(b := t.encode()[:40000]), 67) + b)
    def freccia(s):                             # la freccia indietro di Chrome e' accesa? Si guarda com'e' disegnata: spenta e' piu' tenue di quella per ricaricare, che le sta accanto
        S = s.S; W4 = S.W * 4; v = lambda x, y: S.px[y * W4 + x * 4 + 1]
        m = v(S.W - 26, 57); punti = "".join("#" if abs(v(S.W - 26, y) - m) > 60 else " " for y in range(57, 80)).split()
        if len(punti) != 3: return False        # i tre puntini del menu non ci sono: e' una finestrella senza barra
        def segno(cx): f = v(cx - 11, 57); return max(abs(v(x, y) - f) for y in range(57, 80) for x in range(cx - 11, cx + 12))
        r = segno(120); return r > 40 and segno(24) > r * .75
    def menu(s): return any(u.mappata and w >= 100 and h >= 60 for u in s.S.pop for w, h in [(u.geo or (0, 0, u.w, u.h))[2:]])          # i piu' piccoli sono le maniglie del testo scelto e le scritte che spiegano un pulsante
    def puo_tornare(s):                         # alla pagina di prima, o alla finestra di prima
        si = len(s.S.top) > 1 or s.menu() or s.freccia()
        if si != s.torna: s.torna = si; s.manda("B", "1" if si else "0")
    def di_scaricati(s, ora):                   # un file finito di arrivare
        if ora < s.guardato: return
        s.guardato = ora + 2; s.di_google()
        try: ci = {n for n in os.listdir(s.chrome.scaricati) if not n.endswith((".crdownload", ".tmp")) and not n.startswith(".")}
        except OSError: return
        if s.visti is not None:
            for n in sorted(ci - s.visti)[:2]: s.manda("M", f"Scaricato sul PC, in {os.path.basename(os.path.dirname(s.chrome.scaricati))}/iPad: {n}"[:200])
        s.visti = ci
    def di_google(s):                           # si e' entrati con Google? Basta che ci sia il biscotto: che cosa c'e' scritto non si guarda
        for f in ("Default/Network/Cookies", "Default/Cookies"):
            f = os.path.join(DATI, "chrome", f)
            try: q = os.stat(f).st_mtime_ns
            except OSError: continue
            if q != s.biscotti:
                try:
                    d = sqlite3.connect(f"file:{f.replace('%', '%25').replace('?', '%3f').replace('#', '%23')}?mode=ro&immutable=1", uri=True, timeout=0)
                    try: s.google = "1" if d.execute("select 1 from cookies where host_key='.google.com' and name='SAPISID' limit 1").fetchone() else "0"
                    finally: d.close()
                    s.biscotti = q
                except sqlite3.Error: return    # lo stava scrivendo: al prossimo giro
                s.manda("W", s.google)
            return

    # ---- il permesso di Google per le altre app dell'iPad: vedi consenso.py
    def chiedi_google(s, a):                    # "?": e' tutto pronto? Senno' per che cosa: posta,agenda...
        cl = consenso.cliente()
        if a == "?": s.manda("O", "pronto" if cl else "manca"); return
        if not cl: s.manda("O", "manca"); return
        cose = [x for x in consenso.COSE if x in a.split(",")]; s.consenso and s.consenso.chiudi(); s.consenso = None
        if not cose: return
        try: s.consenso = consenso.Consenso(cl, cose, s.esito_google)
        except OSError: s.manda("O", "no Sul PC non c'è una porta libera: chiudi il Navigatore e riprova"); return
        s.apri(s.consenso.indirizzo())
    def esito_google(s, *r): s.esiti.put(r); os.write(s.campana[1], b"!")         # da un altro filo: la campana sveglia il giro
    def arrivato_google(s):
        os.read(s.campana[0], 99)
        while not s.esiti.empty():
            c, errore, d = s.esiti.get(); c.fine = time.monotonic() + 15           # la pagina che dice com'e' andata
            if errore: s.manda("O", "no " + errore); continue
            s.manda("O", " ".join(("si", d["cliente"], d["segreto"], d["gettone"], ",".join(d["cose"]), d["indirizzo"])))       # se intanto l'iPad e' andato via si perde, e si rifa'
            if s.ipad and s.S and not s.copione: s.copione = s._fatto(); s.aspetta = 0
    def _fatto(s):                              # l'iPad torna su AppStorEight da solo: la pagina non serve piu'
        S = s.S; bene = lambda: S.titolo.startswith(consenso.TITOLO); yield bene, 8
        yield None, 2.5
        if bene(): S.comando("chiudi")

    # ---- il giro
    def lavora(s, ora):
        c = s.chrome
        if c and not c.vivo(): s.spento(); return
        if c and c.finire and ora > c.finire: c.p.kill(); return
        if not s.S: return
        if s.copione: s.passo()
        if s.consenso and ora > s.consenso.fine: s.consenso.chiudi(); s.consenso = None
        # Chrome disegna gli avvisi di un sito dentro la sua finestra: da qui non si vedono. Ma finche' ce n'e' uno la pagina non cambia: se "Indietro" non ha mosso niente nella barra, si chiude quello
        if s.indietro and ora - s.indietro > .6:
            if s.S.barra < s.indietro and not s.S.pieno(): s.S.comando("esc")
            s.indietro = 0
        if not s.ipad and c and not c.finire and ora - s.sparito > RESTA: c.saluta()
        if s.volo and ora - s.t_volo > 5: s.volo = 0            # l'iPad non ha risposto: si va avanti lo stesso
        if s.ipad and s.vede:
            if s.volo < 2:
                if any(x < 136 and y < 80 for x, y, w, h in s.S.sporco) or s.menu() != s.menu_era: s.menu_era = s.menu(); s.puo_tornare()
                b = s.D.subito(ora) if s.S.sporco else s.D.nitido(ora) if not s.volo else b""
                if b: s.volo += 1; s.t_volo = ora; s.conti[0] += 1; s.partiti.append(ora); s.spedisci(b)
            if s.volo < 2 and ora - s.battuto >= .016 and s.S.aspetta(): s.battuto = ora; s.S.battito()
            s.di_scaricati(ora)
        elif c.finire and ora - s.battuto >= .1: s.battuto = ora; s.S.battito()          # mentre chiude non deve restare ad aspettare
    def quanto(s, ora):                         # quanto si puo' dormire
        t = [1.0]
        if not s.ipad: t.append(s.riprova - ora)
        if s.S:
            if s.copione: t.append(.02)
            if s.indietro: t.append(s.indietro + .61 - ora)
            if s.chrome.finire: t.append(.05)
            if s.vede and s.volo < 2:
                if s.S.aspetta(): t.append(s.battuto + .016 - ora)
                if not s.volo and (q := s.D.quando()): t.append(q - ora)
        return max(0, min(t))
    def giro(s):
        while not s.basta or s.chrome:
            ora = time.monotonic()
            if s.basta and s.chrome: s.chrome.saluta()
            if not s.ipad and not s.basta and ora >= s.riprova: s.riprova = ora + 1; s.collega()
            f = (s.S.descrittori() if s.S else []) + ([s.ipad.fileno()] if s.ipad else []) + ([s.suono.fd()] if s.suono.p else []) + [s.campana[0]]
            for x in select.select(f, [], [], s.quanto(ora))[0]:
                if s.ipad and x == s.ipad.fileno(): s.dall_ipad()
                elif x == s.campana[0]: s.arrivato_google()
                elif s.suono.p and x == s.suono.fd():
                    d = s.suono.leggi()
                    if d and s.ipad: s.manda("A", d)
                elif s.S: s.S.leggi(x)
            s.lavora(time.monotonic())
            if CONTI and ora - s.t_conti >= 1:      # per le prove: quanti fotogrammi al secondo, quanti KB, e quanto ci mette l'iPad a prenderne uno
                n, b, k, t = s.conti; s.conti = [0, 0, 0, 0.]; s.t_conti = ora
                if n: di(f"{n} fotogrammi, {b // 1024} KB, {t / max(1, k) * 1000:.1f} ms l'uno")
        s.suono.via(); s.perso()


# ------------------------------------------------------------------ comandi
UNITA = """[Unit]
Description=Navigatore: Chrome sull'iPad
After=graphical-session.target

[Service]
ExecStart={python} {file}
Restart=on-failure
RestartSec=5
KillMode=mixed
TimeoutStopSec=15

[Install]
WantedBy=default.target
"""
def manca():
    m = []
    if not browser(): m.append("Google Chrome (https://www.google.com/chrome), oppure Chromium del tuo sistema: non le versioni Snap o Flatpak")
    if not shutil.which("bwrap"): m.append("bubblewrap: e' il recinto che separa Chrome dai file del PC")
    try: import schermo
    except SystemExit as e: m.append(str(e))
    if not (shutil.which("pactl") and shutil.which("parec")): m.append("pactl e parec (pacchetto pulseaudio-utils, o libpulse): senza, funziona ma non si sente")
    return m
def installa(si=True, nome="navigatore", unita=None, file=__file__, dati=None):
    d = os.path.join(os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config"), "systemd/user"); f = f"{d}/{nome}.service"; q = lambda x: '"' + x.replace("\\", "\\\\").replace('"', '\\"').replace("%", "%%") + '"'
    if si:
        os.makedirs(d, exist_ok=True)
        with open(f, "w") as g: g.write((unita or UNITA).format(python=q(sys.executable), file=q(os.path.abspath(file))))
        subprocess.run(["systemctl", "--user", "daemon-reload"], check=True); subprocess.run(["systemctl", "--user", "enable", "--now", nome + ".service"], check=True)
        print(f"Fatto: d'ora in poi parte da solo ({f}).\nPer vedere che cosa dice: journalctl --user -u {nome}")
    else:
        subprocess.run(["systemctl", "--user", "disable", "--now", nome + ".service"]); os.path.exists(f) and os.unlink(f); subprocess.run(["systemctl", "--user", "daemon-reload"])
        print(f"Tolto. Accessi e schede restano in {dati or DATI}: per cancellarli, {nome}.py dimentica")
def unico():                                    # uno alla volta: due sullo stesso profilo si darebbero noia
    os.makedirs(DATI, mode=0o700, exist_ok=True); f = open(os.path.join(DATI, "in-uso"), "w")
    try: fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError: raise SystemExit("Il Navigatore gira gia' su questo PC (forse l'hai installato: systemctl --user status navigatore).")
    return f
def main():
    a = sys.argv[1:]
    if a == ["installa"] or a == ["togli"]: installa(a == ["installa"]); return
    if a == ["controlla"]: m = manca(); print("\n".join("Manca " + x for x in m) if m else f"C'e' tutto: {browser()[0]}, bubblewrap, le librerie e il suono."); raise SystemExit(bool(m))
    if a and a[0] == "google": consenso.comando(a[1:]); return
    if a == ["dimentica"]:
        f = unico(); shutil.rmtree(os.path.join(DATI, "chrome"), ignore_errors=True); shutil.rmtree(os.path.join(DATI, "casa"), ignore_errors=True); print("Cancellati accessi, cookie, cronologia e schede. I file scaricati restano."); return
    if a and not (len(a) == 2 and a[0] == "--dove"): print(__doc__); return
    f = unico(); m = manca()
    if m: print("\n".join("Manca " + x for x in m), file=sys.stderr)
    n = Navigatore((a[1].split(":")[0], int(a[1].split(":")[1])) if a else None)
    def ferma(*_): n.basta = True
    signal.signal(signal.SIGTERM, ferma); signal.signal(signal.SIGINT, ferma); di("Pronto: apri il Navigatore sull'iPad."); n.giro()


if __name__ == "__main__": main()
