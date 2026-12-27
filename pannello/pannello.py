#!/usr/bin/env python3
"""pannello.py - lo stato di questo PC e i suoi comandi, sull'iPad 1 con Linux: e' la parte per il PC dell'app Pannello.

    pannello.py             parte e aspetta: appena sull'iPad si apre il Pannello, si collega (Ctrl+C per fermarlo)
    pannello.py installa    lo fa partire da solo, con la tua sessione;  pannello.py togli: non piu'
    pannello.py controlla   legge pannello.toml e dice se qualcosa non va
    pannello.py avvisa TESTO...     un avviso sull'iPad, da uno script
    pannello.py claude      collega Claude Code: quote, e rispondere dall'iPad quando chiede un permesso. Mostra la modifica alle sue impostazioni e
                            aspetta un si';  pannello.py claude togli: come prima

Le pagine, i pulsanti e i comandi sono in ~/.config/pannello/pannello.toml, che nasce la prima volta gia' riempito: si puo' cambiare mentre
gira. Passa tutto dal cavo USB: e' questo programma che si collega all'iPad (192.168.7.2, porta 3131), mai il contrario, e solo dalla scheda di
rete del cavo. L'iPad manda il nome del pulsante toccato; quale comando gli corrisponde lo sa solo il file qui sul PC.
Che cosa si dicono e' scritto all'inizio di ../app/pannello/pannello.c. Servono Python 3.11 e Linux; niente altro da installare."""
import collections, concurrent.futures, difflib, fcntl, glob, itertools, json, os, re, select, shlex, shutil, signal, socket, string, struct, subprocess, sys, threading, time, tomllib, unicodedata

QUI = os.path.dirname(os.path.abspath(__file__))
RADICE = os.environ.get("PANNELLO_RADICE", "")          # per le prove: un'altra cartella al posto di /
CASA = os.path.join(os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config"), "pannello")
FILE = os.path.join(CASA, "pannello.toml")
PRESA = os.path.join(os.environ.get("XDG_RUNTIME_DIR") or os.path.expanduser("~/.cache/pannello"), "pannello.sock")      # per "avvisa" e per claude.py
QUOTE = os.path.join(os.environ.get("XDG_CACHE_HOME") or os.path.expanduser("~/.cache"), "pannello", "quote.json")       # le scrive claude.py
CLAUDE = os.environ.get("CLAUDE_CONFIG_DIR") or os.path.expanduser("~/.claude")
IPAD, PORTA, VERSIONE = "192.168.7.2", 3131, 1


# ------------------------------------------------------------------ attrezzi
def leggi(p, senza=""):
    try:
        with open(RADICE + p, encoding="utf-8", errors="replace") as f: return f.read().strip()
    except OSError: return senza
def intero(p, senza=None):
    try: return int(leggi(p))
    except ValueError: return senza
def comando(*a, attesa=4, **k):                         # l'uscita di un programma; None se manca o va male
    try: r = subprocess.run(a, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=attesa, env={**os.environ, "LC_ALL": "C.UTF-8"}, **k)
    except (OSError, subprocess.TimeoutExpired): return None
    return r.stdout.decode(errors="replace") if r.returncode == 0 else None
def cifra(v, n=1): return f"{v:.{n}f}".replace(".", ",")            # 9.84 -> "9,8"
def misura(b, base=1024):                               # byte -> "148 GB"
    for u in ("B", "KB", "MB", "GB", "TB"):
        if b < 1000 or u == "TB": return f"{cifra(b) if b < 9.95 and u != 'B' else round(b)} {u}"
        b /= base
def durata(s):                                          # secondi -> "1 h 20 min"
    m = int(s // 60)
    return f"{m // 60} h {m % 60} min" if 60 <= m < 600 and m % 60 else f"{m // 60} h" if m >= 60 else f"{max(1, m)} min"
def minuti(s): s = int(max(0, s)); return f"{s // 3600}:{s // 60 % 60:02d}:{s % 60:02d}" if s >= 3600 else f"{s // 60}:{s % 60:02d}"
SCRIVIBILI = set(range(32, 127)) | set(range(160, 256)) | {0x2022, 0x2026, 0x2039, 0x203a, 0x2190, 0x2191, 0x2192, 0x2193}      # i segni che ci sono nei caratteri dell'iPad
SIMILI = str.maketrans({"’": "'", "‘": "'", "“": '"', "”": '"', "„": '"', "–": "-", "—": "-", "‐": "-", "‑": "-", "−": "-", "→": "→", "\t": " ", "\n": " ", "\r": " ", " ": " ", "€": "EUR", "œ": "oe", "Œ": "OE", "ł": "l", "Ł": "L", "đ": "d", "ı": "i"})
def pulito(t, lungo=400):                               # solo segni che l'iPad sa scrivere: gli altri si avvicinano, o si tolgono
    o = []
    for c in str(t)[:lungo * 2].translate(SIMILI):
        if ord(c) in SCRIVIBILI: o.append(c); continue
        b = "".join(x for x in unicodedata.normalize("NFKD", c) if ord(x) in SCRIVIBILI)
        o.append(b or ("?" if unicodedata.category(c)[0] in "LN" else ""))
    return re.sub(r"\s+", " ", "".join(o)).strip()[:lungo]


# ------------------------------------------------------------------ il disegno
CARATTERI = {"piccolo": 0, "testo": 1, "nome": 2, "titolo": 3, "cifre": 4, "grande": 5, "fisso": 6}
COLORI = dict(zip("testo tenue accento primario su_primario primario_b su_primario_b secondario_b su_secondario_b terziario su_terziario terziario_b su_terziario_b bene bene_barra bene_b su_bene_b "
                  "attento attento_barra attento_b su_attento_b errore errore_barra errore_b su_errore_b scheda fondo cassa cassa_alta cassa_altissima contorno contorno_tenue su_errore".split(),
                  string.ascii_letters))                # i nomi dei colori del tema dell'iPad, e la lettera con cui si mandano
NORMALE, PRINCIPALE, PERICOLOSO, CONTORNATO, TESTO, SPENTO, SCELTO = range(7)
def _simboli():
    try: t = open(os.path.join(QUI, "../app/pannello/simboli.txt"), encoding="utf-8").read()
    except OSError: sys.exit("Manca ../app/pannello/simboli.txt: pannello.py va lasciato nella cartella di AppStorEight.")
    n = [x.rstrip("+") for r in t.split("\n") if not r.startswith("#") for x in r.split()]
    return {x: i for i, x in enumerate(n)}
SIMBOLI = _simboli()

class Misure:                                           # lo schermo dell'iPad, com'e' girato adesso
    def __init__(s, v):
        s.W, s.H, s.alto, s.basso = v[:4]; s.sopra, s.alti = v[4::2], v[5::2]; s.verticale = s.H > s.W
    def posto(s, c, r, w, h):                           # dalla griglia (12 x 6; in verticale 6 x 12) ai pixel
        nc, nr = (6, 12) if s.verticale else (12, 6)
        X = lambda c: 12 + int(c * (s.W - 16) / nc); Y = lambda r: s.alto + 4 + int(r * (s.basso - s.alto - 4) / nr)
        return X(c), Y(r), X(c + w) - X(c) - 8, Y(r + h) - Y(r) - 8

class Foglio:                                           # un riquadro: le coordinate partono dal suo angolo
    def __init__(s, m, x, y, w, h): s.m, s.x, s.y, s.w, s.h, s.righe, s.azioni = m, x, y, w, h, [], {}
    def alto(s, f): return s.m.alti[CARATTERI[f]]
    def fondo(s, colore="scheda"): s.righe.append(f"r {COLORI[colore]} 16 {s.x} {s.y} {s.w} {s.h}")
    def rettangolo(s, colore, x, y, w, h, raggio=12): s.righe.append(f"r {COLORI[colore]} {raggio} {s.x + int(x)} {s.y + int(y)} {int(w)} {int(h)}")
    def linea(s, x, y, w): s.righe.append(f"l {s.x + int(x)} {s.y + int(y)} {int(w)}")
    def testo(s, f, colore, x, y, t, w=0, lato=0):      # lato 0: comincia in x; 1: finisce in x; 2: al centro di x..x+w
        s.righe.append(f"t {CARATTERI[f]} {lato} {COLORI[colore]} {s.x + int(x)} {s.y + int(y)} {int(w)} {pulito(t)}")
    def fisso(s, colore, x, y, t): s.righe.append(f"t 6 0 {COLORI[colore]} {s.x + int(x)} {s.y + int(y)} 0 {fedele(t)}")       # un comando, un pezzo di programma: com'e', 10 pixel a carattere
    def segue(s, f, colore, dx, t): s.righe.append(f"+ {CARATTERI[f]} {COLORI[colore]} {dx} {pulito(t)}")
    def paragrafo(s, f, colore, x, y, w, n, t): s.righe.append(f"p {CARATTERI[f]} {COLORI[colore]} {s.x + int(x)} {s.y + int(y)} {int(w)} {n} " + "\x1f".join(pulito(r, 900) for r in str(t).split("\n"))[:1500])
    def simbolo(s, colore, x, y, nome): s.righe.append(f"s {COLORI[colore]} {s.x + int(x)} {s.y + int(y)} {SIMBOLI.get(nome, -1)}")
    def tondo(s, fondo, colore, x, y, nome): s.righe.append(f"b {COLORI[fondo]} {COLORI[colore]} {s.x + int(x)} {s.y + int(y)} {SIMBOLI.get(nome, -1)}")
    def barra(s, colore, x, y, w, v): s.righe.append(f"g {COLORI[colore]} {s.x + int(x)} {s.y + int(y)} {int(w)} {max(0, min(1000, int(v * 1000)))}")       # v da 0 a 1
    def grafico(s, colore, x, y, w, h, valori, n=60, pieno=1):      # valori da 0 a 1, i piu' nuovi a destra; n: quanti ce ne stanno
        v = list(valori)[-n:]
        if len(v) < 2: return
        k = int(w * (len(v) - 1) / (n - 1)); s.righe.append(f"G {COLORI[colore]} {pieno} {s.x + int(x + w - k)} {s.y + int(y)} {k} {int(h)} " + "".join(f"{max(0, min(100, round(a * 100))):02x}" for a in v))
    def immagine(s, x, y, w, h, raggio=16): s.righe.append(f"i {s.x + int(x)} {s.y + int(y)} {int(w)} {int(h)} {raggio}")
    def _nome(s, id, fa): s.azioni[id] = fa; return id
    def pulsante(s, id, fa, x, y, w, h, t="", simbolo=None, tipo=NORMALE):
        s.righe.append(f"B {tipo} {s.x + int(x)} {s.y + int(y)} {int(w)} {int(h)} {SIMBOLI.get(simbolo, -1)} {s._nome(id, fa) if tipo != SPENTO else id} {pulito(t, 60)}")      # spento: se il suo nome arriva lo stesso, non conta
    def grande(s, id, fa, x, y, w, h, t, simbolo): s.righe.append(f"T {s.x + int(x)} {s.y + int(y)} {int(w)} {int(h)} {SIMBOLI.get(simbolo, SIMBOLI['apps'])} {s._nome(id, fa)} {pulito(t, 60)}")
    def interruttore(s, id, fa, x, y, acceso): s.righe.append(f"L {s.x + int(x)} {s.y + int(y)} {int(bool(acceso))} {s._nome(id, fa)}")
    def zona(s, id, fa, x, y, w, h, raggio=12): s.righe.append(f"H {raggio} {s.x + int(x)} {s.y + int(y)} {int(w)} {int(h)} {s._nome(id, fa)}")
    def cursore(s, id, fa, x, y, w, v): s.righe.append(f"V {s.x + int(x)} {s.y + int(y)} {int(w)} {max(0, min(1000, round(v * 1000)))} {s._nome(id, fa)}")
    # pezzi che si ripetono
    def titolo(s, simbolo, t, destra=""):
        s.fondo(); s.simbolo("accento", 16, 12, simbolo); s.testo("nome", "tenue", 50, 12 + (24 - s.alto("nome")) // 2, t, s.w - 66)
        if destra: s.testo("piccolo", "tenue", s.w - 18, 12 + (24 - s.alto("piccolo")) // 2, destra, s.w - 90 - 9 * len(t), 1)
    def numero(s, x, y, n, u=""): s.testo("cifre", "testo", x, y, n); u and s.segue("titolo", "tenue", 5, u)
    def voce(s, x, y, w, t, v, quanto, colore): s.testo("testo", "testo", x, y, t, w - 110); s.testo("piccolo", "tenue", x + w, y + 2, v, 0, 1); s.barra(colore, x, y + 28, w, quanto)      # nome, valore e sotto la barra
    def vuoto(s, t): s.testo("testo", "tenue", 18, (s.h + 24 - s.alto("testo")) // 2, t, s.w - 36, 2)


# ------------------------------------------------------------------ da dove vengono i dati. Ognuna gira solo mentre si vede una pagina che la usa
class Fonte:
    ogni, respiro = 2.0, .05                            # secondi fra una lettura e l'altra; quanto si aspetta dopo un "subito", che spesso ne arrivano tanti insieme
    def __init__(s, avvisa): s.avvisa, s.dato, s.pronta, s._giro, s._sveglia, s._guasto = avvisa, None, False, 0, threading.Event(), None
    def accendi(s):
        s._giro += 1; s._sveglia = threading.Event(); s.pronta = False; s.comincia()
        threading.Thread(target=s._gira, args=(s._giro, s._sveglia), daemon=True).start()
    def spegni(s): s._giro += 1; s._sveglia.set(); s.finisce()
    def subito(s): s._sveglia.set()                     # rileggi adesso
    def comincia(s): pass
    def finisce(s): pass
    def leggi(s): return None
    def metti(s, d):
        if d != s.dato: s.dato = d; s.avvisa()
    def _gira(s, g, sv):
        while s._giro == g:
            sv.clear()
            try: d = s.leggi(); s._guasto = None
            except Exception as e:                      # un file che sparisce, un programma che risponde male: si riprova al giro dopo
                d = None
                if repr(e) != s._guasto: s._guasto = repr(e); print(f"{type(s).__name__}: {e!r}", file=sys.stderr, flush=True)
            if s._giro != g: return
            s.metti(d)
            if not s.pronta: s.pronta = True; s.avvisa()
            if sv.wait(s.ogni - time.monotonic() % s.ogni): time.sleep(s.respiro)      # tutte allo stesso battito: all'iPad arriva una cosa sola al secondo
def ripreso(s):                                         # si riapre una pagina lasciata da poco: il grafico continua, coi secondi mancanti riempiti dalla media (i contatori non si fermano)
    if time.monotonic() - getattr(s, "quando", -99) > 60: s.prima, s.storia = None, collections.deque(maxlen=60)
def segna(s, v): t = time.monotonic(); s.storia.extend([v] * max(1, min(60, round(t - s.quando)))); s.quando = t

def sensori():                                          # (che cosa, nome, valore in gradi o giri) di /sys/class/hwmon
    r = []
    for h in sorted(glob.glob(RADICE + "/sys/class/hwmon/hwmon*")):
        h = h[len(RADICE):]; n = leggi(h + "/name")
        for f in sorted(glob.glob(f"{RADICE}{h}/temp*_input") + glob.glob(f"{RADICE}{h}/fan*_input")):
            f = f[len(RADICE):]; v = intero(f); k = os.path.basename(f)[:-6]
            if v is not None: r.append((n, k, leggi(f"{h}/{k}_label"), v / 1000 if k.startswith("temp") else v))
    return r
CPU_T = {"coretemp": "Package id 0", "k10temp": "Tctl", "zenpower": "Tdie", "cpu_thermal": ""}
def gradi_cpu(v=None):
    v = sensori() if v is None else v
    for n, k, e, t in v:
        if n in CPU_T and (e == CPU_T[n] or (not e and k == "temp1")): return t
    return next((t for n, k, e, t in v if n in CPU_T and k.startswith("temp")), None)

class Processore(Fonte):
    ogni = 1.0
    def comincia(s): ripreso(s); s.n = 0
    def leggi(s):
        v = [int(x) for x in leggi("/proc/stat").split("\n")[0].split()[1:9]]; fermo, tutto = v[3] + v[4], sum(v)
        if s.prima is None: s.prima, s.quando = (fermo, tutto), time.monotonic(); time.sleep(.25); return s.leggi()
        a, b = fermo - s.prima[0], tutto - s.prima[1]; s.prima = fermo, tutto
        uso = max(0., min(1., 1 - a / b)) if b > 0 else 0.; segna(s, uso)
        if s.n % 3 == 0:                                # frequenza e gradi cambiano piu' piano
            f = [intero(p[len(RADICE):], 0) for p in glob.glob(RADICE + "/sys/devices/system/cpu/cpu[0-9]*/cpufreq/scaling_cur_freq")]
            s.mhz, s.gradi = (sum(f) / len(f) / 1000 if f else 0), gradi_cpu()
            s.quanti = len(glob.glob(RADICE + "/sys/devices/system/cpu/cpu[0-9]*")) or os.cpu_count()
        s.n += 1
        return {"uso": uso, "ghz": s.mhz / 1000, "gradi": s.gradi, "quanti": s.quanti, "storia": tuple(s.storia)}
class Memoria(Fonte):
    def leggi(s):
        m = {k: int(v.split()[0]) * 1024 for k, v in (r.split(":", 1) for r in leggi("/proc/meminfo").split("\n") if ":" in r)}
        return {"tot": m["MemTotal"], "uso": m["MemTotal"] - m["MemAvailable"], "scambio": m.get("SwapTotal", 0) - m.get("SwapFree", 0)}
def batterie(): return [p[len(RADICE):] for p in sorted(glob.glob(RADICE + "/sys/class/power_supply/*")) if leggi(p[len(RADICE):] + "/type") == "Battery" and leggi(p[len(RADICE):] + "/scope") != "Device"]
class Batteria(Fonte):
    ogni = 5.0
    def comincia(s): s.media = None
    def leggi(s):
        ora = pieno = flusso = 0.; stato = ""; carica = []
        for p in batterie():
            a = "energy" if intero(p + "/energy_full") else "charge"; f = intero(p + "/energy_full") or intero(p + "/charge_full") or 0; carica.append((intero(p + "/capacity", 0), f or 1))
            ora += intero(f"{p}/{a}_now", 0); pieno += f; flusso += abs(intero(p + ("/power_now" if a == "energy" else "/current_now"), 0) or 0); x = leggi(p + "/status"); stato = x if x in ("Charging", "Discharging") or not stato else stato
        if not carica: return None
        s.media = flusso if s.media is None or stato != s.stato else s.media * .7 + flusso * .3; s.stato = stato; resta = 0
        if s.media and stato in ("Charging", "Discharging"): resta = 3600 * ((pieno - ora) if stato == "Charging" else ora) / s.media
        return {"quanto": sum(a * b for a, b in carica) / sum(b for _, b in carica), "stato": stato, "resta": round(resta, -2) if 60 < resta < 86400 else 0}
def scheda_di_rete():                                   # quella da cui si va su Internet
    r = [x.split() for x in leggi("/proc/net/route").split("\n")[1:]]; r = sorted((int(x[6]), x[0]) for x in r if len(x) > 7 and x[1] == "00000000")
    return r[0][1] if r else None
class Rete(Fonte):
    ogni = 1.0
    def comincia(s): ripreso(s)
    def leggi(s):
        n = scheda_di_rete(); ora = time.monotonic()
        if not n: s.prima = None; return {"scheda": None}
        a, b = (intero(f"/sys/class/net/{n}/statistics/{x}_bytes", 0) for x in ("rx", "tx"))
        if s.prima is None or s.prima[0] != n: s.prima, s.quando = (n, ora, a, b), ora; time.sleep(.3); return s.leggi()
        t = max(.05, ora - s.prima[1]); g, v = max(0, a - s.prima[2]) / t, max(0, b - s.prima[3]) / t; s.prima = n, ora, a, b; segna(s, (g, v))
        return {"scheda": n, "senza_fili": os.path.isdir(f"{RADICE}/sys/class/net/{n}/wireless"), "giu": g, "su": v, "storia": tuple(s.storia)}
def dischi():                                           # (dispositivo, dove): ogni disco vero una volta sola, prima il sistema
    visti, r = set(), []
    for x in leggi("/proc/mounts").split("\n"):
        c = x.split()
        if len(c) < 3 or not c[0].startswith("/dev/") or c[2] in ("squashfs", "iso9660") or c[1].startswith(("/boot", "/efi", "/snap", "/var/lib/")) or "loop" in c[0] or c[0] in visti: continue
        visti.add(c[0]); r.append((c[0], c[1].encode().decode("unicode_escape", "replace")))
    return sorted(r, key=lambda x: (x[1] != "/", x[1]))
class Dischi(Fonte):
    def comincia(s): s.prima, s.n, s.spazio = None, 0, []
    def leggi(s):
        if s.n % 10 == 0:
            s.spazio = []
            for _, p in dischi():
                try: v = os.statvfs(RADICE + p)
                except OSError: continue
                if v.f_blocks: s.spazio.append((p, (v.f_blocks - v.f_bfree) * v.f_frsize, (v.f_blocks - v.f_bfree + v.f_bavail) * v.f_frsize))
        s.n += 1; a = b = 0; ora = time.monotonic()
        for x in leggi("/proc/diskstats").split("\n"):
            c = x.split()
            if len(c) > 9 and re.fullmatch(r"sd[a-z]+|nvme\d+n\d+|vd[a-z]+|mmcblk\d+", c[2]): a += int(c[5]) * 512; b += int(c[9]) * 512
        p, s.prima = s.prima, (ora, a, b); t = ora - p[0] if p else 1
        return {"spazio": tuple(s.spazio), "legge": max(0, a - p[1]) / t if p else 0, "scrive": max(0, b - p[2]) / t if p else 0}
class Temperature(Fonte):
    ogni = 3.0
    NOMI = (("nvme", "Disco"), ("drivetemp", "Disco"), ("iwlwifi", "Wi-Fi"), ("ath", "Wi-Fi"), ("mt7", "Wi-Fi"), ("amdgpu", "Grafica"), ("nouveau", "Grafica"), ("spd5118", "Memoria"), ("jc42", "Memoria"), ("acpitz", "Scheda madre"))
    def leggi(s):
        v = sensori(); g = gradi_cpu(v); r = [("Processore", g, "°C")] if g is not None else []; visti = collections.Counter()
        for n, k, e, t in v:
            if k.startswith("fan"): r.append(("Ventola", t, "giri")); continue
            c = next((b for a, b in s.NOMI if n.startswith(a)), None)
            if not c or not 0 < t < 130 or (n, "x") in visti: continue              # di ogni sensore la prima misura
            visti[(n, "x")] += 1; visti[c] += 1; r.append((c if visti[c] == 1 else f"{c} {visti[c]}", t, "°C"))
        r.sort(key=lambda x: (x[0] == "Scheda madre", x[2] == "giri")); return tuple(r)
class Processi(Fonte):
    def comincia(s): s.prima = None
    def tutti(s):
        r = {}
        for p in os.listdir(RADICE + "/proc"):
            if not p.isdigit(): continue
            t = leggi(f"/proc/{p}/stat"); i, j = t.find("("), t.rfind(")")
            if j < 0: continue
            c = t[j + 2:].split(); m = leggi(f"/proc/{p}/statm").split(); n = t[i + 1:j]
            if len(n) == 15: b = os.path.basename(leggi(f"/proc/{p}/cmdline").split("\0")[0].split(" ")[0]); n = b if b.startswith(n) else n      # il kernel taglia i nomi a 15 lettere
            if len(c) > 19 and c[1] != "2" and p != "2": r[p, c[19]] = n, int(c[11]) + int(c[12]), max(0, int(m[1]) - int(m[2])) * 4096 if len(m) > 2 else 0
        return r
    def leggi(s):
        t = s.tutti(); ora = time.monotonic()
        if s.prima is None: s.prima = ora, t; time.sleep(.5); return s.leggi()
        passo = (ora - s.prima[0]) * os.sysconf("SC_CLK_TCK") * (os.cpu_count() or 1); v = collections.defaultdict(lambda: [0., 0])
        for k, (n, tic, mem) in t.items():
            n = NOMI_PROC.get(n, n); v[n][0] += max(0, tic - s.prima[1].get(k, (0, tic))[1]) / passo; v[n][1] += mem
        s.prima = ora, t; s.sin = sorted(((n, a) for n, (a, _) in v.items()), key=lambda x: (-x[1], x[0]))[:6]
        return {"cpu": tuple((n, round(a, 3)) for n, a in s.sin), "mem": tuple(sorted(((n, b >> 20) for n, (_, b) in v.items()), key=lambda x: (-x[1], x[0]))[:6])}
NOMI_PROC = {x: "firefox" for x in ("Isolated Web Co", "Web Content", "WebExtensions", "Privileged Cont", "RDD Process", "Socket Process", "Utility Process", "Isolated Servic", "GeckoMain", "file:// Content", "forkserver")}      # i pezzi di Firefox

class ConEventi(Fonte):                                 # rilegge quando un programma che resta aperto dice che qualcosa e' cambiato
    ascolta, conta = (), r""
    ogni = 30.0
    def comincia(s):
        s.figlio = None; s.fine = False
        if s.ascolta and shutil.which(s.ascolta[0]): threading.Thread(target=s._ascolta, args=(s._giro,), daemon=True).start()
        else: s.ogni = 2.0
    def finisce(s):
        if s.figlio: s.figlio.terminate()
    def _ascolta(s, g):
        try: s.figlio = f = subprocess.Popen(s.ascolta, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, env={**os.environ, "LC_ALL": "C.UTF-8"}, text=True, errors="replace")
        except OSError: s.ogni = 2.0; return
        if s._giro != g: f.terminate()
        for r in f.stdout:
            if s._giro != g: break
            if re.search(s.conta, r): s.subito()
        f.terminate(); f.wait()
        if s._giro == g: s.ogni = 2.0; s.subito()       # e' finito da solo: d'ora in poi si guarda ogni due secondi

class Audio(ConEventi):
    ascolta, conta, respiro = ("pactl", "subscribe"), r"on (sink|source|server|card) ", .15
    QUALI = {"vol": "@DEFAULT_AUDIO_SINK@", "mic": "@DEFAULT_AUDIO_SOURCE@"}
    def leggi(s):
        d = {}
        for k, n in s.QUALI.items():
            m = re.search(r"Volume: ([\d.]+)( \[MUTED\])?", comando("wpctl", "get-volume", n) or "")
            if m: d[k] = min(1., float(m[1])); d[k + ".muto"] = bool(m[2])
        t = comando("wpctl", "inspect", s.QUALI["vol"]) if d else None; m = re.search(r'node\.(?:nick|description) = "([^"]+)"', t or ""); d["nome"] = m[1] if m else ""
        return d if len(d) > 1 else None
    def volume(s, k, v): s.metti({**(s.dato or {}), k: v / 1000, k + ".muto": False}); comando("wpctl", "set-mute", s.QUALI[k], "0") if v else None; comando("wpctl", "set-volume", s.QUALI[k], f"{v / 1000:.3f}")
    def muto(s, k): comando("wpctl", "set-mute", s.QUALI[k], "toggle"); s.subito()

class Musica(Fonte):                                    # i lettori che parlano MPRIS: browser, Spotify, VLC...
    ogni = 1.5
    PROP = ("/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "GetAll", "s")
    def comincia(s): s.nomi, s.ultimo, s.visto = {}, None, {}
    def tutte(s, chi, che):
        t = comando("busctl", "--user", "--json=short", "--timeout=2", "call", chi, *s.PROP, che); return {k: v["data"] for k, v in json.loads(t)["data"][0].items()} if t else {}
    def leggi(s):
        t = comando("busctl", "--user", "--json=short", "--timeout=2", "list"); r = []
        for x in json.loads(t) if t else []:
            n = x.get("name", "") if isinstance(x, dict) else str(x)
            if n.startswith("org.mpris.MediaPlayer2.") and "playerctld" not in n:
                p = s.tutte(n, "org.mpris.MediaPlayer2.Player")
                if p.get("Metadata") or p.get("PlaybackStatus") == "Playing": r.append((n, p))
        if not r: return None
        def ordine(x): suona = x[1].get("PlaybackStatus") == "Playing"; return (not suona, x[0] != s.ultimo)
        n, p = min(r, key=ordine); s.ultimo = n; m = {k: v.get("data") for k, v in (p.get("Metadata") or {}).items() if isinstance(v, dict)}
        if n not in s.nomi: s.nomi[n] = s.tutte(n, "org.mpris.MediaPlayer2").get("Identity") or n.split(".")[3]
        art = m.get("xesam:artist") or []; art = ", ".join(art) if isinstance(art, list) else str(art); tot = (m.get("mpris:length") or 0) / 1e6
        return {"chi": n, "dove": s.nomi[n], "titolo": m.get("xesam:title") or "Senza titolo", "artista": art, "suona": p.get("PlaybackStatus") == "Playing", "tot": tot, "pos": (p.get("Position") or 0) / 1e6, "letto": time.monotonic(),
                "copertina": m.get("mpris:artUrl") or "", "avanti": bool(p.get("CanGoNext")), "indietro": bool(p.get("CanGoPrevious"))}
    def metti(s, d):                                    # il tempo che passa lo conta chi disegna: qui conta solo quello che cambia davvero
        a, b = ({k: v for k, v in (x or {}).items() if k not in ("pos", "letto")} for x in (s.dato, d)); salto = d and s.dato and abs(tempo_musica(s.dato) - d["pos"]) > 2; s.dato = d
        if a != b or salto: s.avvisa()
    def fai(s, che):
        if s.dato: comando("busctl", "--user", "--timeout=2", "call", s.dato["chi"], "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", che); time.sleep(.15); s.subito()
def tempo_musica(d): t = d["pos"] + (time.monotonic() - d["letto"] if d["suona"] else 0); return min(t, d["tot"]) if d["tot"] else t

def nome_programma(app, _c={}):                         # "org.gnome.Nautilus" -> "File"
    if app in _c: return _c[app]
    p = [os.path.expanduser("~/.local/share")] + (os.environ.get("XDG_DATA_DIRS") or "/usr/local/share:/usr/share").split(":") + ["/var/lib/flatpak/exports/share"]; r = app.rsplit(".", 1)[-1].capitalize()
    for d in p:
        for f in glob.glob(glob.escape(d) + "/applications/*.desktop"):
            if os.path.basename(f)[:-8].lower() == app.lower(): _c[app] = desktop(f).get("Name") or r; return _c[app]
    _c[app] = r; return r
def desktop(f):                                         # le righe che servono di un file .desktop, col nome in italiano se c'e'
    r = {}
    try: t = open(f, encoding="utf-8", errors="replace").read().split("[Desktop Entry]", 1)[1].split("\n[", 1)[0]
    except (OSError, IndexError): return r
    for x in t.split("\n"):
        k, _, v = x.partition("=")
        if k.strip() in ("Name", "Exec", "Terminal", "Name[it]"): r[k.strip()] = v.strip()
    r["Name"] = r.get("Name[it]") or r.get("Name", ""); return r

class Spazi(ConEventi):                                 # gli spazi di lavoro di niri, col programma che si vede in ognuno
    ascolta, conta, respiro = ("niri", "msg", "--json", "event-stream"), r'^\{"(Workspace|WindowsChanged|WindowOpened|WindowClosed|WindowFocus)', .08
    def leggi(s):
        a, b = (comando("niri", "msg", "--json", x) for x in ("workspaces", "windows"))
        if not a: return None
        fin = json.loads(b or "[]"); r = []; per = {f["id"]: f for f in fin}; quanti = collections.Counter(f["workspace_id"] for f in fin); schermi = {w["output"] for w in json.loads(a)}
        for w in sorted(json.loads(a), key=lambda w: (str(w["output"]), w["idx"])):
            f = per.get(w["active_window_id"]) or next((x for x in fin if x["workspace_id"] == w["id"]), None); n = w["name"] or (nome_programma(f["app_id"] or "") if f else "")
            r.append({"id": w["id"], "idx": w["idx"], "schermo": w["output"] if len(schermi) > 1 else None, "nome": n, "altri": max(0, quanti[w["id"]] - 1), "qui": w["is_focused"], "avvisa": w["is_urgent"]})
        return tuple(tuple(x.items()) for x in r)
    def vai(s, w):
        if w["schermo"]: comando("niri", "msg", "action", "focus-monitor", w["schermo"])
        comando("niri", "msg", "action", "focus-workspace", str(w["idx"])); s.subito()

# ------------------------------------------------------------------ Claude Code: quote, sessioni, permessi
def claude(): return shutil.which("claude") or next((p for p in map(os.path.expanduser, ("~/.local/bin/claude", "~/.claude/local/claude", "/usr/local/bin/claude")) if os.access(p, os.X_OK)), None)
def collegato_a_claude():                               # (permessi, quote): che cosa c'e' di nostro nelle impostazioni di Claude Code
    try: d = json.load(open(os.path.join(CLAUDE, "settings.json"), encoding="utf-8"))
    except (OSError, ValueError): return False, False
    return "claude.py" in json.dumps((d.get("hooks") or {}).get("PermissionRequest") or ""), "claude.py" in json.dumps(d.get("statusLine") or "")
class Quote(Fonte):                                     # le percentuali che claude.py mette da parte ogni volta che Claude Code aggiorna la riga sotto il prompt
    def leggi(s):
        try: d = json.load(open(QUOTE, encoding="utf-8")); q = {k: (float(a), int(b)) for k, (a, b) in d["quote"].items()}
        except (OSError, ValueError, KeyError, TypeError, AttributeError): q = {}
        return {"quote": q, "quando": int(d["quando"]) if q else 0, "minuto": int(time.time() // 60), "collegato": collegato_a_claude()[1]}
class Sessioni(Fonte):                                  # il modo previsto per saperle e' "claude agents --json": si chiede quando cambiano i file delle sessioni, e comunque ogni 20 secondi
    ogni = 1.0
    def comincia(s): s.segno, s.letto, s.tutte = None, -99., None
    def leggi(s):
        f = {}
        for p in glob.glob(glob.escape(CLAUDE) + "/sessions/*.json"):
            try: f[os.path.basename(p)[:-5]] = os.stat(p).st_mtime
            except OSError: pass
        if f != s.segno or time.monotonic() - s.letto > 20: s.segno, s.letto, s.tutte = f, time.monotonic(), sessioni(f)
        return {"minuto": int(time.time() // 60), "tutte": s.tutte}
def sessioni(file={}):                                  # None: Claude Code non c'e', o non risponde
    c = claude(); t = comando(c, "agents", "--json", attesa=8) if c else None
    if t is None: return None
    r = []
    for x in json.loads(t):
        w, st, v = x.get("waitingFor") or "", x.get("status"), x.get("state"); dove = str(x.get("cwd") or "")
        stato = ("chiede" if "permission" in w else "domanda" if "input" in w else "aspetta") if st == "waiting" or v == "blocked" else "errore" if v == "failed" else "lavora" if st == "busy" or v == "working" else "ferma"
        r.append({"id": x.get("sessionId") or "", "pid": x.get("pid") or 0, "nome": x.get("name") or os.path.basename(dove), "dove": os.path.basename(dove) or "/", "stato": stato, "da": file.get(str(x.get("pid"))), "nata": (x.get("startedAt") or 0) / 1000})
    return sorted(r, key=lambda x: (("chiede", "domanda", "aspetta", "lavora", "errore", "ferma").index(x["stato"]), -(x["da"] or x["nata"])))
class Telnet(Fonte):                                    # chi sta usando il telnet dell'iPad puo' anche fingere un dito sul vetro: finche' succede, e per un minuto dopo, da li' non si consente niente a Claude
    ogni = .5
    visto = -99.
    def leggi(s):
        if any(x.split()[2:3] == ["0207A8C0:0017"] for x in leggi("/proc/net/tcp").split("\n")[1:]): s.visto = time.monotonic()      # 192.168.7.2:23
        return time.monotonic() - s.visto < 60

# Quanto e' delicata una richiesta. Un tocco solo basta per quello che si riconosce: leggere, e lavorare sui file del progetto coi programmi di tutti i
# giorni. Per tutto il resto ne servono due, e si dice perche'. Nel dubbio e' delicata: qui si puo' solo sbagliare dalla parte della prudenza.
PERICOLI = {n: t for t, v in (
    ("cancella dei file", "rm rmdir unlink shred truncate trash"), ("ferma dei programmi", "kill pkill killall fuser"), ("installa dei programmi", "pip pip3 pipx uv npx bunx gem brew poetry conda"),
    ("cambia il sistema", "sudo doas su pkexec run0 systemctl service pacman yay paru apt apt-get dpkg dnf yum zypper apk flatpak snap mount umount mkfs dd fdisk sfdisk parted wipefs chmod chown chgrp chattr setfacl crontab at useradd usermod userdel passwd modprobe sysctl iptables nft ufw firewall-cmd hostnamectl timedatectl nmcli ip reboot shutdown poweroff halt loginctl"),
    ("usa la rete", "curl wget ssh scp sftp rsync nc ncat netcat socat telnet ftp gh glab aws gcloud az kubectl docker podman rclone"),
    ("esegue uno script", "eval exec source . env xargs nohup setsid parallel watch script expect bash sh zsh fish dash ksh python python3 node deno perl ruby php lua awk gawk sed for do done while until if then else fi case esac function { } ! [[ ((")) for n in v.split()}
def _gruppi(*g): return {n: no for no, v in g for n in v.split()}
LEGGONO = _gruppi(((), "ls cat head tail wc grep egrep fgrep stat du df pwd echo printf whoami id uname which type basename dirname realpath readlink cut tr diff cmp jq nl tac rev seq sleep true false test [ md5sum sha256sum sha1sum cksum strings od hexdump column ffprobe"),        # e le opzioni con cui scrivono, o eseguono altro
    (("-o", "--output", "--compress-program"), "sort"), (("-o",), "tree"), (("-x", "-X", "--exec", "--exec-batch"), "fd"), (("--pre", "--hostname-bin"), "rg"), (("-s", "--set"), "date"), (("-C", "--compile"), "file"))
LAVORANO = _gruppi(((), "mkdir touch ninja pytest ruff black isort flake8 eslint prettier tsc jest vitest shellcheck clang-format clang-tidy gofmt rustfmt gcc g++ cc c++ clang clang++ rustc go bun meson git python python3 node"),       # nel progetto, o in /tmp: fuori no
    (("-S", "--build-and-test"), "ctest"), (("--eval", "-E"), "make"), (("-E", "-P", "--install", "--open"), "cmake"), (("--config", "--manifest-path"), "cargo"), (("--init-hook", "--load-plugins"), "pylint"), (("--install-types", "--python-executable"), "mypy"), (("--script-shell", "--node-options"), "npm pnpm yarn"))
SOTTO = {n: v.split() for n, v in {"cargo": "build check test clippy fmt doc tree bench run", "go": "build test vet fmt list version", "npm": "test t run run-script ls outdated", "pnpm": "test run ls", "yarn": "test run", "bun": "test run", "meson": "compile test setup",
                                   "git": "status diff log show add commit branch switch blame ls-files rev-parse describe shortlog stash tag"}.items()}
GIT_NO = {"branch": ("-d", "-D", "-m", "-M", "-f", "--delete", "--move", "--force"), "tag": ("-d", "-f", "--delete", "--force"), "switch": ("-f", "-C", "--force", "--discard-changes", "--force-create"), "commit": ("--amend",)}
ESEGUE = {**dict.fromkeys("gcc g++ cc c++ clang clang++".split(), r"-wrapper|-fplugin|-specs|-B|-fuse-ld|@"), "rustc": r"(-C)?linker|@", "go": r"--?(exec|toolexec|vettool|overlay|modfile)\b", "make": r"SHELL=|\w+=.*[\s;|&<>]"}      # gli argomenti con cui fanno partire altro
TEMP = "/tmp"
MODULI = "pytest unittest py_compile compileall json.tool mypy ruff black".split()     # python3 -m ...
VARIABILI = set("CI DEBUG FORCE_COLOR NO_COLOR LANG LC_ALL TZ NODE_ENV RUST_BACKTRACE VERBOSE V".split())
PUBBLICA = re.compile(r"(^|[-_:])(un)?(install|deploy|publish|release|upload|push|flash)", re.I)
SEGRETI = re.compile(r"(?<![\w-])\.(ssh|gnupg|aws|kube|netrc|npmrc|pypirc|env)(?![a-z])|id_(rsa|ed25519|ecdsa)|\.(pem|key|p12|pfx|kdbx)\b|passw|segret|secret|credential|(?<![a-z])tokens?(?![a-z])", re.I)
def ha(p, *op):                                         # c'e' una di queste opzioni? Anche insieme ad altre (-uo) o abbreviata (--outp=x)
    lunghe = [a.split("=")[0] for a in p if a[:2] == "--" and a.split("=")[0] != "--"]; corte = "".join(a[1:] for a in p if a[:1] == "-" and a[:2] != "--")
    return any(any(o.startswith(a) for a in lunghe) if o[:2] == "--" else o[1] in corte for o in op)
def dentro(p, dove):                                    # e' un file del progetto (o in /tmp), e non uno nascosto (.git, .env, .claude...)?
    if not dove or not p or p[0] == "~" or "$" in p: return False
    a, b = os.path.realpath(dove), os.path.realpath(os.path.join(dove, p))
    return any(c != "/" and (b == c or (b.startswith(c + "/") and not any(x.startswith(".") for x in b[len(c) + 1:].split("/")))) for c in (a, TEMP))
def fuori(a, dove): return not dove or any(not dentro(v, dove) for x in a for v in [x.split("=", 1)[-1]] if v != "/dev/null" and re.match(r"[~/]|(.*/)?\.\.(/|$)|.*\$", v))       # gli argomenti di un programma escono dal progetto?
def comandi_in(c):                                      # i comandi di una riga di shell: [(parole, file in cui scrive)]. ValueError se le virgolette non tornano
    s = shlex.shlex(c.replace("\\\n", " "), posix=True, punctuation_chars=";&|()<>\n"); s.whitespace, s.whitespace_split, s.commenters = " \t\r", True, ""; v = list(s); o = [([], [])]; i = 0
    while i < len(v):
        w = v[i]; i += 1
        if not w or w.strip(";&|()<>\n"): o[-1][0].append(w); continue
        if "<" not in w and ">" not in w: o.append(([], [])); continue
        if re.match(r"[;|()\n]|&&|&(?!>)", w): o.append(([], []))
        f = v[i] if i < len(v) else ""; i += 1
        if ">" in w and f != "/dev/null" and not (w[-1] == "&" and re.fullmatch(r"\d+|-", f)): o[-1][1].append(f)
    return [x for x in o if x[0] or x[1]]
def _programma(p, qui):                                 # perche' un comando e' delicato, o "", e in che cartella si resta
    while p and re.match(r"\w+=", p[0]):
        if p[0].split("=")[0] not in VARIABILI: return "cambia l'ambiente in cui gira", qui
        p = p[1:]
    while p and p[0] in ("time", "timeout", "nice"):    # si guarda quello che fanno partire
        w, p = p[0], p[1:]
        while p and p[0][:1] == "-": p = p[2:] if p[0] in ("-k", "-s", "-n") else p[1:]
        if w == "timeout": p = p[1:]
    if not p: return "", qui
    n, a = p[0], p[1:]; n = os.path.basename(n) if os.path.dirname(n) in ("/bin", "/usr/bin") else n; liberi = [x for x in a if x[:1] != "-"]; sub = liberi[0] if liberi else ""
    if n == "cd": q = os.path.join(qui, sub) if qui and sub and sub[0] != "~" and "$" not in sub else ""; return "", q if q and dentro(q, qui) else None
    if n == "command": return ("", qui) if a[:1] in (["-v"], ["-V"]) else ("esegue uno script", qui)
    if n == "sed": return ("" if all(re.fullmatch(r"-[nEruz]+|--(quiet|silent|regexp-extended|null-data)", x) for x in a if x[:1] == "-") and re.fullmatch(r"[\d,$p\s;]+|s([/|#,])(?:(?!\1).)*\1(?:(?!\1).)*\1[gi\d]*", sub, re.S) else "cambia dei file con sed" if ha(a, "-i", "--in-place") else "esegue uno script"), qui
    if n in ("awk", "gawk"): return ("" if liberi and not re.search(r"system|getline|[|>@]", " ".join(a)) and all(x[:2] in ("-F", "-v") for x in a if x[:1] == "-") else "esegue uno script"), qui
    if n == "find": return ("cancella dei file, o esegue altri comandi" if any(re.match(r"-(delete|exec|ok|fprint|fls)", x) for x in a) else ""), qui
    if n in ("cp", "mv"): return ("" if len(liberi) > 1 and all(dentro(x, qui) for x in liberi) and not ha(a, "-t", "--target-directory") else "copia o sposta file fuori dal progetto"), qui
    if n == "tee": return ("" if all(x == "/dev/null" or dentro(x, qui) for x in liberi) else "scrive fuori dal progetto"), qui
    if n in ("uniq", "xxd"): return ("" if len(liberi) < 2 and not ha(a, "-r") else "scrive in un file"), qui
    if n in LEGGONO: return ("scrive in un file, o esegue altri comandi" if ha(a, *LEGGONO[n]) else ""), qui
    if n in LAVORANO:
        if n in ("python", "python3") and a not in (["--version"], ["-V"]) and not (a[:1] == ["-m"] and a[1:2] and a[1] in MODULI) or n == "node" and a[:1] not in (["--version"], ["--check"], ["-c"]): return "esegue uno script", qui
        if n == "git" and sub == "push": return "pubblica il lavoro", qui
        if n in SOTTO and (not a or a[0] != sub or sub not in SOTTO[n]):
            if n != "git": return "installa o pubblica qualcosa", qui
            return ("usa la rete" if sub in ("fetch", "pull", "clone", "ls-remote", "submodule", "remote") else "cancella o riscrive il lavoro in git" if a and a[0] == sub and sub in ("reset", "clean", "checkout", "restore", "rebase", "rm", "mv", "merge", "revert", "cherry-pick", "gc", "reflog", "filter-branch", "update-ref") else "usa git in un modo insolito"), qui
        if n == "git" and (ha(a[1:], *GIT_NO.get(sub, ())) or (sub == "stash" and a[1:2] and a[1] in ("drop", "clear"))): return "cancella o riscrive il lavoro in git", qui
        if n == "git" and ha(a[1:], "--output", "--ext-diff"): return "scrive in un file, o esegue altri comandi", qui
        if ha(a, *LAVORANO[n]) or any(re.match(ESEGUE.get(n, "(?!)"), x) for x in a): return "esegue altri comandi", qui
        if any(PUBBLICA.search(x) for x in (liberi if n in ("make", "ninja") else liberi[1:2] if n in SOTTO and n != "git" else [])): return "installa o pubblica qualcosa", qui
        return ("lavora fuori dal progetto" if n != "git" and fuori(a, qui) or not qui or any(x[:2] == "-o" and x[2:] and not dentro(x[2:], qui) for x in a if n in ("gcc", "g++", "cc", "c++", "clang", "clang++", "rustc")) else ""), qui
    return PERICOLI.get(n) or f"usa {n[:40]}, che non è fra i comandi che conosco", qui
def delicato(strumento, dati, dove):                    # "" oppure perche', da leggere dopo "Attenzione:"
    tutto = json.dumps(dati, ensure_ascii=False); r = []
    if any(unicodedata.category(c) in ("Cc", "Cf", "Co", "Cs", "Zl", "Zp") for v in _testi(dati) for c in v if c not in "\n\t\r"): r.append("contiene caratteri che non si vedono")
    if dati.get("dangerouslyDisableSandbox"): r.append("chiede di uscire dalla sandbox")
    if strumento in ("Bash", "Monitor"):
        c = str(dati.get("command") or ""); qui = dove
        if SEGRETI.search(c): r.append("tocca file che possono contenere password o chiavi")
        if re.search(r"`|\$\(|<\(|>\(|<<", c): r.append("contiene uno script")
        else:
            try: v = comandi_in(c)
            except ValueError: v = [(["{"], [])]
            for p, f in v:
                x, qui = _programma(p, qui); x and r.append(x)
                if not all(dentro(y, qui) for y in f): r.append("scrive fuori dal progetto")
    elif strumento in ("Edit", "MultiEdit", "Write", "NotebookEdit", "Read", "Glob", "Grep", "LS", "NotebookRead"):
        p = str(dati.get("file_path") or dati.get("notebook_path") or dati.get("path") or "")
        if SEGRETI.search(p): r.append("tocca file che possono contenere password o chiavi")
        if strumento in ("Edit", "MultiEdit", "Write", "NotebookEdit") and not dentro(p, dove): r.append("cambia un file nascosto, o fuori dal progetto")
    elif strumento not in ("WebFetch", "WebSearch", "TodoWrite"): r.append("usa un servizio collegato a Claude" if strumento.startswith("mcp__") else "non conosco questo strumento")
    r = list(dict.fromkeys(r)); return "" if not r else r[0] + (", e poi " + r[1] if len(r) > 1 else "")
def _testi(x): return [x] if isinstance(x, str) else [t for k, v in x.items() for t in [str(k), *_testi(v)]] if isinstance(x, dict) else [t for v in x for t in _testi(v)] if isinstance(x, list) else []

# Come si racconta: quello che si approva si deve vedere tutto, e com'e'
def fedele(t):                                          # i segni che l'iPad non sa scrivere, e quelli che non si vedono, diventano il loro codice
    t = "".join(c if ord(c) in SCRIVIBILI and c not in "\xa0\xad" else "    " if c == "\t" else f"\\x{ord(c):02x}" if ord(c) < 256 else f"\\u{ord(c):04x}" if ord(c) < 65536 else f"\\U{ord(c):08x}" for c in t)
    return re.sub(r" {30,}", lambda m: f" [{len(m[0])} spazi] ", t)
def confronto(a, b):                                    # solo le righe che cambiano, con due di contorno
    o = []
    for r in itertools.islice(difflib.unified_diff(a.split("\n"), b.split("\n"), n=2, lineterm=""), 2, None):
        if r[:2] == "@@": o and o.append(("tenue", "···"))
        else: o.append(({"+": "bene", "-": "errore"}.get(r[0], "tenue"), r))
    return o or [("tenue", "(non cambia niente)")]
def racconta(strumento, d, dove):                       # -> (titolo, [(colore, riga)])
    v = lambda k: d[k] if isinstance(d.get(k), str) else ""; testo = lambda t, c="testo": [(c, r) for r in t.split("\n")]
    altri = lambda *gia: [("attento", f"{k}: {json.dumps(x, ensure_ascii=False)}") for k, x in d.items() if k not in gia and x not in (None, False, "")]
    def file(k):
        p = v(k); r = os.path.relpath(p, dove) if dove and p.startswith(dove.rstrip("/") + "/") else p.replace(os.path.expanduser("~"), "~", 1) if p.startswith(os.path.expanduser("~") + "/") else p
        return [("accento", r)]
    if strumento in ("Bash", "Monitor"): return "Eseguire un comando", altri("command", "description", "timeout", "timeout_ms") + testo(v("command"))
    if strumento == "Edit": return "Modificare un file", file("file_path") + altri("file_path", "old_string", "new_string") + confronto(v("old_string"), v("new_string"))
    if strumento == "MultiEdit": return "Modificare un file", file("file_path") + altri("file_path", "edits") + [r for e in d.get("edits") or [] if isinstance(e, dict) for r in [("tenue", "···"), *confronto(str(e.get("old_string") or ""), str(e.get("new_string") or ""))]]
    if strumento == "Write":
        p, nuovo = v("file_path"), v("content"); c_e = os.path.exists(p)
        try: prima = open(p, encoding="utf-8").read() if c_e and os.path.getsize(p) < 300000 else None
        except (OSError, UnicodeDecodeError): prima = None
        return "Riscrivere un file" if c_e else "Creare un file", file("file_path") + altri("file_path", "content") + (confronto(prima, nuovo) if prima is not None and max(prima.count("\n"), nuovo.count("\n")) < 3000 else testo(nuovo))
    if strumento == "NotebookEdit": return "Modificare un quaderno", file("notebook_path") + altri("notebook_path", "new_source") + testo(v("new_source"))
    if strumento in ("Read", "NotebookRead"): return "Leggere un file", file("file_path" if v("file_path") else "notebook_path") + altri("file_path", "notebook_path")
    if strumento in ("Glob", "Grep", "LS"): return "Cercare nei file", altri()
    if strumento == "WebFetch": return "Aprire una pagina web", [("accento", v("url"))] + altri("url", "prompt") + testo(v("prompt"), "tenue")
    if strumento == "WebSearch": return "Cercare su Internet", testo(v("query")) + altri("query")
    m = re.fullmatch(r"mcp__(.+?)__(.+)", strumento); return f"Usare {m[2]} ({m[1]})" if m else f"Usare {strumento or 'uno strumento'}", testo(json.dumps(d, ensure_ascii=False, indent=1))
def a_capo(righe, n):                                   # in righe di n caratteri; quelle che continuano rientrano di due spazi
    o = []; vuote = 0
    for c, r in righe:
        r = fedele(r); vuote = 0 if r.strip() else vuote + 1; k = n; davanti = ""
        if vuote > 2: o[-1] = ("tenue", f"[{vuote} righe vuote]"); continue
        while len(r) > k: j = r.rfind(" ", k // 2, k + 1); j = k if j < 0 else j + 1; o.append((c, davanti + r[:j])); r = r[j:]; davanti, k = "  ", n - 2
        o.append((c, davanti + r))
    return o
class Richiesta:                                        # un permesso che Claude aspetta. L'hook (claude.py permesso) resta collegato finche' non si risponde, qui o sul PC
    conta = itertools.count(1)
    def __init__(s, presa, d):
        s.n, s.presa, s.nata, s.ora = next(Richiesta.conta), presa, time.monotonic(), time.time(); s.sessione, s.dove, s.strumento = (str(d.get(k) or "") for k in ("session_id", "cwd", "tool_name"))
        dati = d["tool_input"] if isinstance(d.get("tool_input"), dict) else {}; s.titolo, s.righe = racconta(s.strumento, dati, s.dove); s.perche = delicato(s.strumento, dati, s.dove)
        s.spiega = dati["description"] if s.strumento in ("Bash", "Monitor") and isinstance(dati.get("description"), str) else ""; s.vista, s.pagina, s.lette, s.aspettava = None, 0, [], False

GIORNI, MESI = "lunedì martedì mercoledì giovedì venerdì sabato domenica".split(), "gennaio febbraio marzo aprile maggio giugno luglio agosto settembre ottobre novembre dicembre".split()
def ore(t): x = time.localtime(t); return f"""{"all'" if x.tm_hour == 1 else "alle "}{x.tm_hour}:{x.tm_min:02d}"""
def giorno(t, dal=False):                               # "" se e' oggi; "ieri", "domani", "venerdì", "il 3 gennaio"
    a, b = time.localtime(t), time.localtime(); m = lambda x: time.mktime((x.tm_year, x.tm_mon, x.tm_mday, 12, 0, 0, 0, 0, -1)); d = round((m(a) - m(b)) / 86400)
    return {0: "", -1: "ieri", 1: "domani"}.get(d, GIORNI[a.tm_wday] if abs(d) < 7 else f"{'' if dal else 'il '}{a.tm_mday} {MESI[a.tm_mon - 1]}")
def finestra_di(pid):                                   # la finestra di niri in cui gira un programma: si risale di padre in padre
    f = {w["pid"]: w["id"] for w in json.loads(comando("niri", "msg", "--json", "windows") or "[]") if w.get("pid")} if niri() else {}
    while pid > 1 and pid not in f: t = leggi(f"/proc/{pid}/stat"); pid = int(t[t.rfind(")") + 2:].split()[1]) if ")" in t else 0
    return f.get(pid)


# ------------------------------------------------------------------ i comandi
def niri(): return bool(os.environ.get("NIRI_SOCKET")) and shutil.which("niri")
FINITO = """d=$(date +%s); sh -c "$1"; r=$?; case $r in 0) m=fatto;; 127) m="il programma non c'è";; *) m="non riuscito (codice $r)";; esac; [ -n "$5" ] || { [ $r != 0 ] && [ $(($(date +%s) - d)) -lt 20 ]; } || exit 0; exec "$2" -I "$3" avvisa "$4: $m\""""
def avvia(c, nome, dillo=False):                        # deve restare aperto anche se questo si ferma. Se va male subito l'iPad lo dice; con dillo, anche quando ha finito
    a = ["sh", "-c", FINITO, "sh", c, sys.executable, os.path.abspath(__file__), nome, "1" if dillo else ""]
    if niri() and comando("niri", "msg", "action", "spawn", "--", *a) is not None: return
    if shutil.which("systemd-run") and comando("systemd-run", "--user", "--quiet", "--collect", *a) is not None: return
    subprocess.Popen(a, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
def blocca():
    if not (shutil.which("noctalia") and comando("noctalia", "msg", "session", "lock") is not None): comando("loginctl", "lock-session")
GIA_PRONTI = {                                          # azione = "...": quelle che dipendono dal PC
    "blocca": ("Blocca il PC", "lock", blocca),
    "spegni-schermo": ("Spegni lo schermo", "bedtime", lambda: comando("niri", "msg", "action", "power-off-monitors") if niri() else comando("xset", "dpms", "force", "off")),
    "istantanea": ("Istantanea", "screenshot_monitor", lambda: comando("niri", "msg", "action", "screenshot-screen") if niri() else avvia("gnome-screenshot || spectacle -b", "Istantanea")),
    "sospendi": ("Sospendi il PC", "power_settings_new", lambda: comando("systemctl", "suspend"))}


# ------------------------------------------------------------------ i riquadri
class Riquadro:
    fonti, simbolo, nome = (), "apps", ""
    def __init__(s, conf, amb, chi): s.c, s.amb, s.chi = conf, amb, chi; s.nome = conf.get("titolo", s.nome); s.simbolo = conf.get("simbolo", s.simbolo); s.prepara()
    def prepara(s): pass
    def d(s, f): return s.amb.fonti[f].dato
    def mostra(s, f):                                   # finche' non si e' letto niente c'e' solo il titolo
        if all(s.amb.fonti[x].pronta for x in s.fonti): s.disegna(f)
        else: f.titolo(s.simbolo, s.nome)
    def disegna(s, f): f.titolo(s.simbolo, s.nome)
class RProcessore(Riquadro):
    fonti, simbolo, nome = ("processore",), "memory", "Processore"
    def disegna(s, f):
        d = s.d("processore"); f.titolo(s.simbolo, s.nome)
        if not d: return
        f.numero(18, 46, str(round(d["uso"] * 100)), "%"); f.testo("piccolo", "tenue", 18, 108, ", ".join(([cifra(d["ghz"]) + " GHz"] if d["ghz"] else []) + ([f"{round(d['gradi'])} °C"] if d["gradi"] else [])), 128)
        f.testo("piccolo", "tenue", 18, 130, f"{d['quanti']} processori", 128); f.grafico("accento", 150, 52, f.w - 168, f.h - 70, d["storia"])
class RMemoria(Riquadro):
    fonti, simbolo, nome = ("memoria",), "memory_alt", "Memoria"
    def disegna(s, f):
        d = s.d("memoria"); f.titolo(s.simbolo, s.nome)
        if not d: return
        G = 1 << 30; q = d["uso"] / d["tot"]; f.numero(18, 46, cifra(d["uso"] / G), "GB"); f.testo("piccolo", "tenue", 18, 108, f"di {cifra(d['tot'] / G)} GB in uso" + (f", {cifra(d['scambio'] / G)} di scambio" if d["scambio"] > G / 20 else ""), f.w - 36)
        f.barra("errore_barra" if q > .93 else "attento_barra" if q > .85 else "primario", 18, f.h - 34, f.w - 36, q)
class RBatteria(Riquadro):
    fonti, simbolo, nome = ("batteria",), "battery_full", "Batteria del PC"
    def disegna(s, f):
        d = s.d("batteria"); carica = d and d["stato"] in ("Charging", "Full", "Not charging"); f.titolo("battery_charging_full" if carica else "battery_alert" if d and d["quanto"] <= 15 else s.simbolo, s.nome)
        if not d: f.vuoto("Questo PC non ha batteria"); return
        t = f"in carica, piena fra {durata(d['resta'])}" if d["stato"] == "Charging" and d["resta"] else "in carica" if d["stato"] == "Charging" else "carica" if carica else f"ancora {durata(d['resta'])}" if d["resta"] else "in uso"
        f.numero(18, 46, str(round(d["quanto"])), "%"); f.testo("piccolo", "tenue", 18, 108, t, f.w - 36)
        f.barra("bene_barra" if carica or d["quanto"] > 30 else "attento_barra" if d["quanto"] > 15 else "errore_barra", 18, f.h - 34, f.w - 36, d["quanto"] / 100)
class RRete(Riquadro):
    fonti, simbolo, nome = ("rete",), "lan", "Rete"
    def disegna(s, f):
        d = s.d("rete"); f.titolo("wifi" if d and d.get("senza_fili") else s.simbolo, s.nome)
        if not d: return
        if not d["scheda"]: f.vuoto("Il PC non è in rete"); return
        for y, k, c, t in ((52, "giu", "accento", "ricevuti"), (112, "su", "terziario", "inviati")):
            f.simbolo(c, 16, y, "arrow_downward" if k == "giu" else "arrow_upward"); f.testo("nome", "testo", 46, y + 1, misura(d[k], 1000) + "/s", 104); f.testo("piccolo", "tenue", 46, y + 23, t)
        top = max(50000, max(max(x) for x in d["storia"]) * 1.1); f.grafico("accento", 150, 52, f.w - 168, f.h - 70, [a / top for a, _ in d["storia"]]); f.grafico("terziario", 150, 52, f.w - 168, f.h - 70, [b / top for _, b in d["storia"]], pieno=0)
class RDischi(Riquadro):
    fonti, simbolo, nome = ("dischi",), "storage", "Dischi"
    def disegna(s, f):
        d = s.d("dischi"); f.titolo(s.simbolo, s.nome)
        if not d: return
        y, scelti = 52, s.c.get("cartelle")
        for p, uso, tot in d["spazio"]:
            if (scelti and p not in scelti) or y > f.h - 48: continue
            q = uso / tot; t = s.c.get("nomi", {}).get(p) or ("Sistema" if p == "/" else os.path.basename(p) or p)
            f.voce(18, y, f.w - 36, t, f"{misura(uso)} di {misura(tot)}", q, "errore_barra" if q > .93 else "attento_barra" if q > .85 else "primario"); y += 56
        if y < f.h - 30: f.testo("piccolo", "tenue", 18, max(y, f.h - 56), f"Legge {misura(d['legge'], 1000)}/s, scrive {misura(d['scrive'], 1000)}/s", f.w - 36)
class RTemperature(Riquadro):
    fonti, simbolo, nome = ("temperature",), "device_thermostat", "Temperature"
    def disegna(s, f):
        d = s.d("temperature"); f.titolo(s.simbolo, s.nome)
        if not d: f.vuoto("Nessun sensore"); return
        for i, (n, v, u) in enumerate(d[:int((f.h - 60) // 36)]):
            y = 50 + i * 36; i and f.linea(18, y - 6, f.w - 36); f.testo("testo", "testo", 18, y, n, f.w - 110)
            f.testo("nome", "errore" if u == "°C" and v >= 95 else "attento" if u == "°C" and v >= 85 else "testo", f.w - 18, y + 1, f"{round(v)} {u}", 0, 1)
class RProcessi(Riquadro):
    fonti, simbolo, nome = ("processi",), "apps", "Processi più pesanti"
    def disegna(s, f):
        d = s.d("processi"); f.titolo(s.simbolo, s.nome)
        if not d: return
        w = f.w // 2 - 32; due = f.w - 18 - w; top = max([x for _, x in d["cpu"]] + [.25]); alto = max([x for _, x in d["mem"]] + [1024])
        for x, k, c, t, u in ((18, "cpu", "primario", "processore", lambda v: f"{round(v * 100)}%"), (due, "mem", "terziario", "memoria", lambda v: f"{cifra(v / 1024)} GB" if v >= 1000 else f"{v} MB")):
            f.testo("piccolo", "tenue", x + w, 17, t, 0, 1)
            for i, (a, v) in enumerate(d[k][:int((f.h - 56) // 38)]): y = 52 + i * 38; f.testo("testo", "testo", x, y, a, 154); f.barra(c, x + 162, y + 8, w - 236, v / (top if k == "cpu" else alto)); f.testo("piccolo", "tenue", x + w, y + 2, u(v), 0, 1)

class RAudio(Riquadro):
    fonti, simbolo, nome = ("audio",), "volume_up", "Audio del PC"
    def disegna(s, f):
        d, a = s.d("audio"), s.amb.fonti["audio"]; f.titolo(s.simbolo, s.nome, d["nome"] if d else "")
        if not d: f.vuoto("Non trovo l'audio di questo PC (serve wpctl)"); return
        v = [x for x in (("vol", "volume_up", "volume_off"), ("mic", "mic", "mic_off")) if x[0] in d][:int((f.h - 46) // 56)]; passo = min(80, (f.h - 54) / max(1, len(v)))
        for i, (k, si, no) in enumerate(v):
            y = 46 + (f.h - 54 - passo * len(v)) / 2 + passo * i + (passo - 48) / 2
            z = d[k + ".muto"]; f.pulsante(k + ".muto", lambda v, k=k: a.muto(k), 18, y, 48, 48, simbolo=no if z else si, tipo=SCELTO if not z else CONTORNATO)
            f.cursore(k, lambda v, k=k: a.volume(k, v), 78, y + 2, f.w - 78 - 76, 0 if z else d[k]); f.testo("nome", "tenue" if z else "testo", f.w - 18, y + 14, "muto" if z else f"{round(d[k] * 100)}%", 0, 1)
class RMusica(Riquadro):
    fonti, simbolo, nome = ("musica",), "music_note", "Musica"
    def disegna(s, f):
        d, a = s.d("musica"), s.amb.fonti["musica"]; f.titolo(s.simbolo, s.nome, d["dove"] if d else "")
        if not d: f.vuoto("Sul PC non suona niente"); return
        if s.amb.copertina(d["copertina"]): f.immagine(18, 54, 76, 76)
        else: f.rettangolo("terziario_b", 18, 54, 76, 76, 16); f.simbolo("su_terziario_b", 44, 80, "music_note")
        f.testo("titolo", "testo", 108, 62, d["titolo"], f.w - 126); f.testo("testo", "tenue", 108, 92, d["artista"], f.w - 126); t = tempo_musica(d)
        if d["tot"] > 1: f.barra("primario", 18, f.h - 52, f.w - 210, t / d["tot"]); f.testo("piccolo", "tenue", 18, f.h - 38, f"{minuti(t)} di {minuti(d['tot'])}")
        x, y = f.w - 178, f.h - 64
        f.pulsante("mus.indietro", lambda v: a.fai("Previous"), x, y, 48, 48, simbolo="skip_previous", tipo=NORMALE if d["indietro"] else SPENTO); f.pulsante("mus.pausa", lambda v: a.fai("PlayPause"), x + 56, y, 48, 48, simbolo="pause" if d["suona"] else "play_arrow", tipo=PRINCIPALE)
        f.pulsante("mus.avanti", lambda v: a.fai("Next"), x + 112, y, 48, 48, simbolo="skip_next", tipo=NORMALE if d["avanti"] else SPENTO)
class RSpazi(Riquadro):
    fonti, simbolo, nome = ("spazi",), "desktop_windows", "Spazi di lavoro"
    def disegna(s, f):
        d = s.d("spazi"); f.titolo(s.simbolo, s.nome)
        if not d: f.vuoto("Servono gli spazi di lavoro di niri"); return
        d = [dict(x) for x in d][:14]; col = min(len(d), 8 if f.w > 900 else 5); w = (f.w - 36 - (col - 1) * 8) / col; w = min(w, 240)
        for i, x in enumerate(d):
            y = 44 + i // col * 56
            if y + 48 > f.h: break
            f.pulsante(f"spazio.{x['id']}", lambda v, x=x: s.amb.fonti["spazi"].vai(x), 18 + i % col * (w + 8), y, w, 48, f"{x['idx']}  {x['nome']}" + (f" +{x['altri']}" if x["altri"] else ""), tipo=PRINCIPALE if x["qui"] else PERICOLOSO if x["avvisa"] else NORMALE)
class RPulsanti(Riquadro):
    simbolo, nome = "apps", ""
    def prepara(s):
        s.voci = []
        for i, v in enumerate(s.c.get("voci", [])[:14]):
            if not isinstance(v, dict): raise ErroreConf("ogni voce si scrive così: { nome = \"...\", simbolo = \"...\", comando = \"...\" }")
            a = v.get("azione"); g = GIA_PRONTI.get(a)
            if a and not g: raise ErroreConf(f"azione \"{a}\" non esiste: ci sono {', '.join(GIA_PRONTI)}")
            if not a and not v.get("comando"): raise ErroreConf(f"alla voce \"{v.get('nome', i + 1)}\" manca comando, o azione")
            n, si = v.get("nome") or (g[0] if g else v["comando"].split()[0]), v.get("simbolo") or (g[1] if g else "apps")
            if si not in SIMBOLI: raise ErroreConf(f"il simbolo \"{si}\" non c'è: i nomi sono in app/pannello/simboli.txt")
            s.voci.append((f"p.{s.chi}.{i}", n, si, (lambda v, g=g: g[2]()) if g else (lambda x, c=v["comando"], n=n, d=bool(v.get("avvisa")): avvia(c, n, d)), bool(v.get("conferma"))))
    def disegna(s, f):
        if s.nome: f.titolo(s.simbolo, s.nome)
        else: f.fondo()
        n = len(s.voci); y0 = 48 if s.nome else 16
        if not n: f.vuoto("Nessun pulsante: aggiungili in pannello.toml"); return
        sotto = 16 if f.h - y0 >= 64 else 8; alte, strette = max(1, int((f.h - y0 - sotto + 8) // 56)), max(1, int((f.w - 28) // 72))       # al massimo: righe alte 48 pixel e colonne larghe 64
        largo = 118 if s.c.get("grandi") else 150
        col = min(strette, max(1, min(n, int((f.w - 28) // (largo + 8))), -(-n // alte))); righe = min(alte, -(-n // col)); posti = righe * col
        if posti >= n: col = -(-n // righe)             # file pari: 3 e 3, non 5 e 1
        w = (f.w - 36 - (col - 1) * 8) / col; h = (f.h - y0 - sotto - (righe - 1) * 8) / righe; k = min(h, 56); dove = lambda i: (18 + i % col * (w + 8), y0 + i // col * (h + 8))
        for i, (id, t, si, fa, sicuro) in enumerate(s.voci[:n if posti >= n else posti - 1]):
            x, y = dove(i); chiede = s.amb.attesa.get(id, 0) > time.monotonic()
            if sicuro: fa = lambda v, id=id, fa=fa: s.amb.conferma(id, fa)
            if s.c.get("grandi") and h >= 100 and not chiede: f.grande(id, fa, x, y, w, h, t, si)
            else: f.pulsante(id, fa, x, y + (h - k) / 2, w, k, "Tocca ancora" if chiede else t, si, PERICOLOSO if chiede else NORMALE)
        if posti < n: x, y = dove(posti - 1); f.pulsante(f"p.{s.chi}.altri", None, x, y + (h - k) / 2, w, k, f"+{n - posti + 1}", tipo=SPENTO)       # il riquadro e' troppo piccolo
class RAvvisi(Riquadro):                                # quelli mandati con "pannello.py avvisa"
    simbolo, nome = "notifications", "Avvisi"
    def disegna(s, f):
        f.titolo(s.simbolo, s.nome); n = int((f.h - 48) // 52)
        if not s.amb.avvisi: f.vuoto("Nessun avviso"); return
        f.pulsante(f"p.{s.chi}.via", lambda v: s.amb.avvisi.clear(), f.w - 130, 4, 116, 40, "Togli", "close", TESTO)
        for i, (ora, t) in enumerate(list(s.amb.avvisi)[:n]): y = 52 + i * 52; i and f.linea(18, y - 6, f.w - 36); f.testo("piccolo", "tenue", 18, y + 2, ora); f.paragrafo("testo", "testo", 76, y, f.w - 94, 1, t)
class RScript(Riquadro):                                # quello che scrive un programma tuo, riletto ogni tanto
    simbolo, nome = "terminal", ""
    def prepara(s):
        c = s.c.get("comando"); s.k = f"script.{s.chi}"
        if not c: raise ErroreConf("al riquadro \"script\" manca comando")
        class F(Fonte):
            ogni = max(1., float(s.c.get("ogni", 30)))
            def leggi(z):
                try: r = subprocess.run(["sh", "-c", c], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20); return r.stdout.decode(errors="replace").strip()[:2000]
                except subprocess.TimeoutExpired: return "Non ha risposto in 20 secondi"
        s.fonte = F(s.amb.avvisa); s.fonti = (s.k,)
    def disegna(s, f):
        f.titolo(s.simbolo, s.nome or s.c["comando"].split()[0]); t = s.d(s.k); g = s.c.get("caratteri", "testo"); g = g if g in ("piccolo", "testo", "titolo", "fisso", "grande") else "testo"
        if t: f.paragrafo(g, "testo", 18, 48, f.w - 36, int((f.h - 58) // (f.alto(g) + 2)), t)
class RQuota(Riquadro):                                 # Claude Code: quanto si e' usato
    fonti, simbolo, nome, quale = ("quote",), "schedule", "Ultime 5 ore", "five_hour"
    def disegna(s, f):
        d = s.d("quote"); q = d["quote"].get(s.quale) if d else None; ora = time.time(); f.titolo(s.simbolo, s.nome, f"letta {giorno(d['quando'])} {ore(d['quando'])}".replace("  ", " ") if q and ora - d["quando"] > 1200 else "")
        if not q: f.vuoto("Arriva con la prossima risposta di Claude" if d and d["collegato"] else "Per vederla, sul PC: pannello.py claude"); return
        n, fino = (0, q[1]) if q[1] < ora else q; g = giorno(fino); f.numero(18, 46, str(round(n)), "%"); f.barra("errore_barra" if n >= 95 else "attento_barra" if n >= 80 else "primario", 18, 122, f.w - 36, n / 100)
        f.testo("testo", "tenue", 18, 144, f"{'Si è azzerata' if fino < ora else 'Si azzera'} {g + ' ' if g else ''}{ore(fino)}", f.w - 36)
class RSettimana(RQuota): nome, quale = "Questa settimana", "seven_day"
class RSessioni(Riquadro):
    fonti, simbolo, nome = ("sessioni",), "terminal", "Sessioni"
    def disegna(s, f):
        d = s.d("sessioni"); v = d["tutte"] if d else None; f.titolo(s.simbolo, s.nome)
        if v is None: f.vuoto("Non trovo Claude Code su questo PC" if not claude() else "Claude Code non risponde"); return
        if not v: f.vuoto("Nessuna sessione aperta"); return
        passo = 78 if len(v) * 78 <= f.h - 48 else 70; n = int((f.h - 48) // passo)
        if len(v) > n: v, resto = v[:n], len(v) - n; f.testo("piccolo", "tenue", f.w - 18, 17, f"e altre {resto}" if resto > 1 else "e un'altra", 0, 1)
        for i, x in enumerate(v):
            y = 52 + i * passo; st = x["stato"]; aspetta = st in ("chiede", "domanda", "aspetta"); c1, c2, si = {"lavora": ("primario", "su_primario", "bolt"), "ferma": ("secondario_b", "su_secondario_b", "check"), "errore": ("errore_b", "su_errore_b", "error")}.get(st, ("terziario", "su_terziario", "help" if st == "domanda" else "warning"))
            if aspetta: f.rettangolo("terziario_b", 8, y - 4, f.w - 16, passo - 6)
            elif i and v[i - 1]["stato"] not in ("chiede", "domanda", "aspetta"): f.linea(72, y - 7, f.w - 90)
            f.tondo(c1, c2, 18, y + 12, si); g = giorno(x["da"], True) if x["da"] else ""; da = time.time() - x["da"] if x["da"] else 0
            t = {"chiede": "Aspetta il tuo permesso", "domanda": "Ha una domanda per te", "aspetta": "Aspetta te, sul PC", "lavora": f"Lavora da {durata(da)}" if da > 60 else "Lavora", "errore": "Si è fermata con un errore"}.get(st)
            t = t or ("Ferma" if not x["da"] else "Appena aperta" if x["da"] - x["nata"] < 5 and da < 600 else f"Ha finito {ore(x['da'])}" if not g else f"Ferma {'dal' if g[0].isdigit() else 'da'} {g}")
            f.testo("nome", "su_terziario_b" if aspetta else "testo", 72, y + 11, x["nome"], f.w - 90); f.testo("piccolo", "su_terziario_b" if aspetta else "tenue", 72, y + 34, t + (f", in {x['dove']}" if x["dove"] != x["nome"] else ""), f.w - 90)
            if x["pid"] and niri(): f.zona(f"cs.{x['pid']}", lambda v, x=x: s.apri(x), 8, y - 4, f.w - 16, passo - 6)
    def apri(s, x):                                     # un tocco: sul PC viene avanti la sua finestra
        w = finestra_di(x["pid"])
        if w is None: s.amb.da_dire.append("Non trovo la sua finestra")
        else: comando("niri", "msg", "action", "focus-window", "--id", str(w))
class RPermessi(Riquadro):                              # Claude chiede, e si risponde da qui. La domanda resta anche sul PC: vale la prima risposta
    fonti, simbolo, nome = ("sessioni", "telnet"), "robot_2", "Permessi"
    PRIMA = 1.                                          # i pulsanti si accendono dopo un secondo: chi stava per toccare altro non risponde per sbaglio
    def chiave(s, r, che): return f"cp.{che}.{r.n}"
    def pronta(s, r): return r.vista is not None and time.monotonic() - r.vista >= s.PRIMA and s.d("telnet") is not None
    def mostra(s, f): s.disegna(f)                      # la domanda si vede subito, anche se le sessioni si fanno aspettare
    def rispondi(s, r, si):                             # quello che conta si ricontrolla qui, al momento del tocco
        if s.pronta(r) and not (si and (not s.c.get("consenti", True) or s.amb.fonti["telnet"].leggi() or not r.lette)): s.amb.rispondi(r, si)
    def disegna(s, f):
        if not s.amb.richieste: s.niente(f); return
        r = s.amb.richieste[0]; quante = len(s.amb.richieste); u = next((x["nome"] for x in (s.d("sessioni") or {}).get("tutte") or [] if x["id"] == r.sessione), None) or os.path.basename(r.dove) or "Claude Code"
        if r.vista is None: r.vista = time.monotonic(); s.amb.fra(s.PRIMA + .03)
        da = time.time() - r.ora; f.titolo(s.simbolo, "Claude chiede il permesso", f"1 di {quante}" if quante > 1 else ""); f.testo("titolo", "testo", 18, 50, r.titolo, f.w - 36); f.testo("testo", "tenue", 18, 80, f"{u}, {'adesso' if da < 60 else durata(da) + ' fa'}", f.w - 36)
        y = 110
        if r.spiega: f.testo("piccolo", "tenue", 18, 106, r.spiega, f.w - 36); y = 132
        telnet, giu = s.d("telnet"), f.h - 72; alto = giu - 68 - y; n = max(1, int((alto - 16) // 21)); righe = a_capo(r.righe, int((f.w - 64) // 10)); piu = len(righe) > n
        if piu: righe = a_capo(r.righe, int((f.w - 128) // 10))
        pagine = [righe[i:i + n] for i in range(0, len(righe), n)]
        if not r.lette or r.lette[0] != (len(pagine), n): r.lette, r.pagina = [(len(pagine), n), set()], 0        # girando l'iPad le pagine cambiano: si ricomincia dalla prima
        r.pagina = min(r.pagina, len(pagine) - 1); r.lette[1].add(r.pagina); tutto, lungo = len(r.lette[1]) == len(pagine), len(pagine) > 15
        avviso = (("Da qui puoi solo negare", "In pannello.toml c'è consenti = false") if not s.c.get("consenti", True) else ("Il telnet dell'iPad è in uso: da qui puoi solo negare", "Passa da sé dopo un minuto. Intanto si può rispondere sul PC") if telnet else
                  ("È troppo lungo per leggerlo qui", "Per consentirlo rispondi sul PC") if lungo else ("Attenzione: " + r.perche, "Per consentirlo servono due tocchi" if tutto else "Per consentirlo prima leggi il resto, con le frecce") if r.perche else ("Leggi anche il resto, con le frecce", "Poi potrai consentirlo") if not tutto else None)
        f.rettangolo("cassa_altissima", 18, y, f.w - 36, alto)
        for i, (c, t) in enumerate(pagine[r.pagina]): f.fisso(c, 32, y + 9 + i * 21, t)
        if piu:
            x = f.w - 74
            if r.pagina: f.pulsante(s.chiave(r, "su"), lambda v: s.sfoglia(r, -1), x, y + 8, 48, 48, simbolo="arrow_upward")
            if r.pagina < len(pagine) - 1: f.pulsante(s.chiave(r, "giu"), lambda v: s.sfoglia(r, 1), x, y + alto - 56, 48, 48, simbolo="arrow_downward")
            if alto > 134: f.testo("piccolo", "testo", x - 8, y + (alto - f.alto("piccolo")) / 2, f"{r.pagina + 1} di {len(pagine)}", 64, 2)
        if avviso: f.rettangolo("attento_b", 18, giu - 60, f.w - 36, 52); f.simbolo("su_attento_b", 32, giu - 46, "warning"); f.testo("testo", "su_attento_b", 68, giu - 57, avviso[0], f.w - 100); f.testo("piccolo", "su_attento_b", 68, giu - 32, avviso[1], f.w - 100)
        else: f.paragrafo("piccolo", "tenue", 18, giu - 54, f.w - 36, 2, "La domanda resta anche sul PC: vale la prima risposta.")
        w = (f.w - 44) / 2; pronta = s.pronta(r); id = s.chiave(r, "si"); chiede = s.amb.attesa.get(id, 0) > time.monotonic(); puo = pronta and tutto and not lungo and not telnet and s.c.get("consenti", True); fa = lambda v: s.rispondi(r, True)
        f.pulsante(s.chiave(r, "no"), lambda v: s.rispondi(r, False), 18, giu, w, 56, "Nega", "close", CONTORNATO if pronta else SPENTO)
        f.pulsante(id, (lambda v: s.amb.conferma(id, fa)) if r.perche else fa, 26 + w, giu, w, 56, "Tocca ancora" if chiede and puo else "Consenti", "warning" if chiede and puo else "check", SPENTO if not puo else PERICOLOSO if chiede else PRINCIPALE)
    def sfoglia(s, r, d): r.pagina = max(0, r.pagina + d)
    def niente(s, f):
        f.titolo(s.simbolo, s.nome); v = list(s.amb.risposte)[:int((f.h - 110) // 44)]
        if not collegato_a_claude()[0]:
            f.paragrafo("testo", "tenue", 18, 56, f.w - 36, 4, "Per rispondere da qui quando Claude Code chiede un permesso, sul PC, nella cartella di AppStorEight:"); f.rettangolo("cassa_altissima", 18, 136, f.w - 36, 44, 8); f.fisso("testo", 32, 148, "python3 pannello/pannello.py claude"); return
        if not v: f.vuoto("Claude non sta chiedendo niente"); return
        f.testo("testo", "tenue", 18, 54, "Claude non sta chiedendo niente. Le ultime risposte:", f.w - 36)
        for i, (ora, si, t) in enumerate(v): y = 96 + i * 44; i and f.linea(18, y - 8, f.w - 36); f.simbolo("bene" if si else "errore", 18, y, "check" if si else "close"); f.testo("piccolo", "tenue", 52, y + 3, ora); f.testo("testo", "testo", 104, y + 1, t, f.w - 122)
RIQUADRI = {"processore": RProcessore, "memoria": RMemoria, "batteria": RBatteria, "rete": RRete, "dischi": RDischi, "temperature": RTemperature, "processi": RProcessi, "audio": RAudio, "musica": RMusica,
            "spazi": RSpazi, "pulsanti": RPulsanti, "avvisi": RAvvisi, "script": RScript,
            "claude-5-ore": RQuota, "claude-settimana": RSettimana, "claude-sessioni": RSessioni, "claude-permessi": RPermessi}
FONTI = {"processore": Processore, "memoria": Memoria, "batteria": Batteria, "rete": Rete, "dischi": Dischi, "temperature": Temperature, "processi": Processi, "audio": Audio, "musica": Musica, "spazi": Spazi,
         "quote": Quote, "sessioni": Sessioni, "telnet": Telnet}


# ------------------------------------------------------------------ pannello.toml
class ErroreConf(Exception): pass
def trova(*nomi): return next((n for n in nomi if shutil.which(n)), None)
def programmi():                                        # quelli da mettere nel file la prima volta: solo se ci sono
    r = []; b = (comando("xdg-settings", "get", "default-web-browser") or "").strip()
    t = trova("alacritty", "kitty", "foot", "ghostty", "wezterm", "konsole", "ptyxis", "gnome-terminal", "xfce4-terminal", "xterm"); t and r.append(("Terminale", "terminal", t))
    for d in ("~/.local/share", "/usr/local/share", "/usr/share", "/var/lib/flatpak/exports/share"):
        f = os.path.expanduser(f"{d}/applications/{b}")
        if b and os.path.isfile(f): x = desktop(f); r.append((x["Name"], "language", re.sub(r" ?%[a-zA-Z]", "", x.get("Exec", "")).strip())); break
    else: t = trova("firefox", "chromium", "google-chrome-stable"); t and r.append((t.split("-")[0].capitalize(), "language", t))
    for n, si, c in (("File", "folder", ("nautilus", "dolphin", "thunar", "nemo", "pcmanfm")), ("Editor", "edit", ("zed", "zeditor", "code", "codium", "gnome-text-editor", "kate", "mousepad")), ("Scrittura", "draft", ("libreoffice",)), ("Posta", "mail", ("thunderbird", "geary", "evolution")),
                     ("Musica", "music_note", ("spotify", "rhythmbox", "elisa")), ("Immagini", "image", ("gimp", "krita", "loupe")), ("Chat", "chat", ("telegram-desktop", "Telegram", "signal-desktop")), ("Giochi", "sports_esports", ("steam", "lutris", "heroic"))):
        t = trova(*c); t and r.append((n, si, t + (" --writer" if t == "libreoffice" else "")))
    return r[:6]
def predefinito():
    q = json.dumps; bat = bool(batterie()); prog = ",\n".join(f"    {{ nome = {q(n, ensure_ascii=False)}, simbolo = {q(si)}, comando = {q(c, ensure_ascii=False)} }}" for n, si, c in programmi())
    return f"""# Il Pannello dell'iPad: quali pagine, che cosa c'è in ognuna e quali comandi si possono dare. Si può cambiare mentre gira.
#
# Ogni riquadro ha un tipo e un posto su una griglia di 12 colonne per 6 righe: posto = [colonna, riga, larghezza, altezza], contando da 0.
# "verticale" è il posto con l'iPad in piedi, su 6 colonne per 12 righe; se manca, ci pensa il programma. Si possono usare le mezze righe: 1.5
#
# Tipi: processore memoria batteria rete dischi temperature processi audio musica spazi avvisi
#   claude-5-ore claude-settimana claude-sessioni claude-permessi     prima: pannello.py claude. In claude-permessi: consenti = false, da qui si
#              può solo negare; si_apre = false, la pagina non viene avanti da sola quando Claude chiede qualcosa
#   pulsanti   voci = [{{ nome, simbolo, comando }}, ...]; grandi = true: col simbolo sopra. In una voce: conferma = true, chiede un secondo tocco;
#              avvisa = true, dice quando ha finito; al posto di comando, azione = "blocca", "spegni-schermo", "istantanea" o "sospendi"
#   script     comando = "..." e ogni = 30 (secondi): mostra quello che scrive un tuo programma; caratteri = "fisso", "titolo", "grande"
# I nomi dei simboli sono in app/pannello/simboli.txt, nel repository di AppStorEight.

sempre_acceso = false        # true: finché il Pannello è aperto e il PC collegato, lo schermo dell'iPad non si spegne

[[pagina]]
nome = "Stato"
simbolo = "monitoring"
riquadri = [
  {{ tipo = "processore",  posto = [0, 0, 5, 2], verticale = [0, 0, 3, 3] }},
  {{ tipo = "memoria",     posto = [5, 0, {4 if bat else 7}, 2], verticale = [3, 0, 3, 3] }},
""" + ("""  { tipo = "batteria",    posto = [9, 0, 3, 2], verticale = [0, 6, 3, 3] },
""" if bat else "") + f"""  {{ tipo = "rete",        posto = [0, 2, 5, 2], verticale = [0, 3, 3, 3] }},
  {{ tipo = "dischi",      posto = [5, 2, 4, 2], verticale = [3, 3, 3, 3] }},
  {{ tipo = "temperature", posto = [9, 2, 3, 2], verticale = [{'3, 6, 3' if bat else '0, 6, 6'}, 3] }},
  {{ tipo = "processi",    posto = [0, 4, 12, 2], verticale = [0, 9, 6, 3] }},
]

[[pagina]]
nome = "Comandi"
simbolo = "tune"
riquadri = [
  {{ tipo = "audio",  posto = [0, 0, 6, 2], verticale = [0, 0, 6, 3] }},
  {{ tipo = "musica", posto = [6, 0, 6, 2], verticale = [0, 3, 6, 3] }},
""" + ("""  { tipo = "spazi",  posto = [0, 2, 12, 1], verticale = [0, 6, 6, 1.5] },
""" if niri() else "") + f"""  {{ tipo = "pulsanti", titolo = "Apri sul PC", simbolo = "apps", grandi = true, posto = [0, {'3, 12, 2' if niri() else '2, 12, 3'}], verticale = [0, {'7.5, 6, 3' if niri() else '6, 6, 4.5'}], voci = [
{prog}
  ] }},
  {{ tipo = "pulsanti", posto = [0, 5, 12, 1], verticale = [0, 10.5, 6, 1.5], voci = [
    {{ azione = "blocca" }},
    {{ azione = "spegni-schermo" }},
    {{ azione = "istantanea" }}
  ] }},
]
""" + ("""
[[pagina]]
nome = "Claude Code"
simbolo = "robot_2"
riquadri = [
  { tipo = "claude-5-ore",     posto = [0, 0, 6, 2], verticale = [0, 0, 3, 2.5] },
  { tipo = "claude-settimana", posto = [6, 0, 6, 2], verticale = [3, 0, 3, 2.5] },
  { tipo = "claude-sessioni",  posto = [0, 2, 5, 4], verticale = [0, 2.5, 6, 3.5] },
  { tipo = "claude-permessi",  posto = [5, 2, 7, 4], verticale = [0, 6, 6, 6] },
]
""" if claude() else "")
def in_piedi(r):                                        # un posto in verticale per i riquadri che non lo dicono: uno sotto l'altro, i larghi da soli e gli altri a due a due
    if all("verticale" in x for x in r): return [x["verticale"] for x in r]
    o, y, meta = {}, 0., None
    for i, x in sorted(enumerate(r), key=lambda a: (a[1]["posto"][1], a[1]["posto"][0])):
        c, _, w, h = x["posto"]; h *= 1.5
        if w >= 8: y = max(y, meta[1]) if meta else y; meta = None; o[i] = [0, y, 6, h]; y += h
        elif meta: o[i] = [3, meta[0], 3, h]; y = max(meta[1], meta[0] + h); meta = None
        else: o[i] = [0, y, 3, h]; meta = (y, y + h)
    tot = max([a[1] + a[3] for a in o.values()] + [12.]); return [[a[0], a[1] * 12 / tot, a[2], a[3] * 12 / tot] for _, a in sorted(o.items())]
def carica(amb, testo):                                 # -> le pagine: (nome, simbolo, [(riquadro, posto, posto in verticale)])
    try: c = tomllib.loads(testo)
    except tomllib.TOMLDecodeError as e: raise ErroreConf(str(e)) from None
    pp = c.get("pagina")
    if not isinstance(pp, list) or not pp: raise ErroreConf("non c'è nessuna [[pagina]]")
    o = []
    for i, p in enumerate(pp[:12]):
        rr = p.get("riquadri", [])[:24]; v = []; n = str(p.get("nome", f"Pagina {i + 1}"))
        for k, r in enumerate(rr):
            dove = f"pagina \"{n}\", riquadro {k + 1}"
            if not isinstance(r, dict) or r.get("tipo") not in RIQUADRI: raise ErroreConf(f"{dove}: il tipo deve essere uno fra {', '.join(RIQUADRI)}")
            for x in ("posto", "verticale"):
                q = r.get(x); larga, alta = (12, 6) if x == "posto" else (6, 12)
                if q is None and x == "verticale": continue
                if not isinstance(q, list) or len(q) != 4 or not all(isinstance(a, (int, float)) for a in q) or min(q[:2]) < 0 or min(q[2:]) <= 0 or q[0] + q[2] > larga or q[1] + q[3] > alta: raise ErroreConf(f"{dove}: {x} = [colonna, riga, larghezza, altezza], dentro {larga} x {alta}")
            try: v.append(RIQUADRI[r["tipo"]](r, amb, f"{i}.{k}"))
            except ErroreConf as e: raise ErroreConf(f"{dove}: {e}") from None
        o.append((n, str(p.get("simbolo", "-")), list(zip(v, [r["posto"] for r in rr], in_piedi(rr)))))
    return o, bool(c.get("sempre_acceso"))


# ------------------------------------------------------------------ l'iPad
class Ambiente:                                         # quello che i riquadri hanno in comune
    def __init__(s):
        s.buco = os.pipe(); [os.set_blocking(x, False) for x in s.buco]; s.fonti = {k: F(s.avvisa) for k, F in FONTI.items()}; s.accese = set(); s.avvisi = collections.deque(maxlen=20); s.attesa = {}
        s.operai = concurrent.futures.ThreadPoolExecutor(4); s.art = (None, None); s.da_dire = collections.deque(maxlen=5); s.cursori = {}; s.serratura = threading.Lock()
        s.richieste, s.risposte = [], collections.deque(maxlen=12)      # i permessi che Claude sta aspettando, e quelli a cui si e' gia' risposto
    def avvisa(s):                                      # qualcosa e' cambiato: si ridisegna (si puo' chiamare da qualunque filo)
        try: os.write(s.buco[1], b"x")
        except OSError: pass
    def fra(s, sec): t = threading.Timer(sec, s.avvisa); t.daemon = True; t.start()
    def permesso(s, c, t):                              # Claude chiede (gira nel suo filo, finche' l'hook resta collegato)
        d = json.loads(t)
        if d.get("tool_name") in ("AskUserQuestion", "ExitPlanMode") or len(s.richieste) >= 20: return      # vogliono una risposta scritta: sul PC
        r = Richiesta(c, d); s.richieste.append(r); s.avvisa(); c.settimeout(None)
        try: c.recv(1)                                  # non manda piu' niente: si torna quando se ne va, o quando si e' risposto
        except OSError: pass
        s.lascia(r)
    def lascia(s, r):                                   # non aspetta piu': si e' risposto sul PC, o Claude si e' chiuso
        if r in s.richieste: s.richieste.remove(r); s.avvisa()
        try: r.presa.shutdown(socket.SHUT_RDWR)
        except OSError: pass
    def rispondi(s, r, si):
        if r not in s.richieste: return
        try: r.presa.sendall(b"si\n" if si else b"no\n"); s.risposte.appendleft((time.strftime("%H:%M"), si, " ".join(x for _, x in r.righe[:3])))
        except OSError: s.da_dire.append("Claude non aspettava più questa risposta")
        s.lascia(r)
    def scadute(s, tutte):                              # si e' gia' risposto sul PC? La sua sessione aspettava e non aspetta piu', o e' cambiata dopo la domanda
        st = {x["id"]: x for x in tutte or ()}
        for r in list(s.richieste):
            x = st.get(r.sessione)
            if x and x["stato"] in ("chiede", "domanda", "aspetta"): r.aspettava = True
            elif x and (r.aspettava or (x["da"] or 0) > r.ora + .3): s.lascia(r)
    def usa(s, quali):                                  # accende solo le fonti che servono
        for k in s.accese - quali: s.fonti[k].spegni() if k in s.fonti else None
        for k in quali - s.accese: s.fonti[k].accendi()
        s.accese = set(quali)
    def conferma(s, id, fa):                            # il primo tocco chiede, il secondo fa: entro 4 secondi, ma non subito, che puo' essere un tocco doppio per sbaglio
        ora, fino = time.monotonic(), s.attesa.get(id, 0)
        if ora >= fino: s.attesa[id] = ora + 4
        elif ora > fino - 3.6: s.attesa[id] = 0; fa(None)
    def fai(s, id, fa, v):
        def lavora():
            try: fa(v)
            except Exception as e: print(f"{id}: {e!r}", file=sys.stderr, flush=True)
            s.avvisa()
        s.operai.submit(lavora)
    def scorri(s, id, fa, v):                           # un cursore: mentre un comando gira arrivano altri valori, e conta solo l'ultimo
        with s.serratura: gira = id in s.cursori; s.cursori[id] = v
        if gira: return
        def lavora(_):
            while True:
                with s.serratura:
                    x = s.cursori.pop(id, None)
                    if x is None: return
                    s.cursori[id] = None
                fa(x)
                with s.serratura:
                    if s.cursori.get(id) is None: s.cursori.pop(id, None); return
        s.fai(id, lavora, v)
    def copertina(s, url):                              # True se e' pronta (la manda Sessione): solo file di questo PC, e solo se c'e' ffmpeg
        if not url.startswith("file://") or not shutil.which("ffmpeg"): return False
        if s.art[0] != url:
            s.art = (url, None)
            def fa(_):
                import urllib.parse
                p = urllib.parse.unquote(url[7:]); r = subprocess.run(["ffmpeg", "-v", "error", "-i", p, "-frames:v", "1", "-vf", "scale=76:76:force_original_aspect_ratio=increase,crop=76:76", "-pix_fmt", "rgb565le", "-f", "rawvideo", "-"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=8)
                if len(r.stdout) == 76 * 76 * 2 and s.art[0] == url: s.art = (url, r.stdout)
            s.fai("copertina", fa, None)
        return s.art[1] is not None

class Finita(Exception): pass
class Sessione:                                         # un collegamento con l'iPad, da quando si apre il Pannello a quando si chiude
    def __init__(s, amb, presa):
        s.amb, s.presa, s.resto, s.m, s.pag, s.mandati, s.azioni, s.arrivati = amb, presa, b"", None, 0, {}, {}, {}
        s.n = s.volo = 0; s.t_volo = s.t_manda = s.t_file = s.sporco = 0.; s.tocco = -9.; s.pagine, s.acceso, s.firma, s.errore, s.art, s.nuova = [], False, None, None, None, True; s.torna, s.aperte = None, 0
    def riga(s, r):
        c = r.split(" ")
        if c[0] == "V":
            if c[1] != str(VERSIONE): s.presa.sendall(f"V {VERSIONE}\n".encode()); raise Finita(f"l'app sull'iPad parla la versione {c[1]}, questo programma la {VERSIONE}: aggiorna AppStorEight e l'app")
            s.m = Misure([int(x) for x in c[2:20]]); s.nuova = s.saluto = True
        elif c[0] == "p" and s.saluto: s.pag, s.nuova, s.saluto = max(0, int(c[1])), True, False       # dopo le misure dice la pagina in cui era: non e' un tocco
        elif c[0] == "p": s.vai(int(c[1]))
        elif c[0] == "k" and int(c[1]) == s.volo: s.volo = 0
        elif c[0] in "ts" and len(c) > 1 and c[1] in s.azioni:              # solo i pulsanti che si vedono adesso
            fa = s.azioni[c[1]]; s.tocco = time.monotonic()
            if c[0] == "s": s.amb.scorri(c[1], fa, max(0, min(1000, int(c[2]))))
            else: s.amb.fai(c[1], fa, None)
    def vai(s, i): s.pag, s.nuova, s.tocco, s.torna = max(0, i), True, time.monotonic(), None
    def da_sola(s, ora):                                # Claude chiede qualcosa: se nessuno sta toccando viene avanti la sua pagina, e quando si e' risposto si torna a quella di prima
        q = next((i for i, (_, _, v) in enumerate(s.pagine) if any(isinstance(r, RPermessi) for r, _, _ in v)), None); rr = s.amb.richieste
        if q is None: return
        if rr and rr[-1].n > s.aperte and s.pag != q:
            if ora - s.tocco > 8 and ora - s.dette_a > 3.5 and next(r for r, _, _ in s.pagine[q][2] if isinstance(r, RPermessi)).c.get("si_apre", True): s.aperte, s.torna, s.pag, s.nuova = rr[-1].n, s.pag, q, True
            elif s.dette != rr[-1].n: s.dette, s.dette_a = rr[-1].n, ora; s.amb.da_dire.append("Claude chiede il permesso")
        elif rr: s.aperte = max(s.aperte, rr[-1].n) if s.pag == q else s.aperte
        elif s.torna is not None and s.pag == q: s.pag, s.torna, s.nuova = min(s.torna, len(s.pagine) - 1), None, True
    dette, dette_a, saluto = 0, -9., False              # l'ultimo avviso in basso: finche' si vede la pagina non viene avanti, che le coprirebbe i pulsanti
    def file(s):                                        # pannello.toml e' cambiato?
        try: x = os.stat(FILE); f = (x.st_mtime_ns, x.st_size)
        except OSError: f = None
        if f == s.firma and (s.pagine or s.errore): return
        s.firma = f; s.nuova = True
        try:
            if f is None: scrivi_predefinito(); s.firma = None
            p, s.acceso = carica(s.amb, open(FILE, encoding="utf-8").read()); s.errore = None
            s.amb.usa(set()); s.pagine = p; s.amb.fonti = {k: x for k, x in s.amb.fonti.items() if k in FONTI} | {r.k: r.fonte for _, _, v in p for r, _, _ in v if isinstance(r, RScript)}
        except (ErroreConf, OSError, UnicodeDecodeError) as e:      # restano le pagine di prima, se c'erano
            s.errore = str(e); print(f"{FILE}: {e}", file=sys.stderr, flush=True); s.pagine and s.amb.da_dire.append("pannello.toml ha un errore: resta com'era")
    def foglio(s, posto): return Foglio(s.m, *s.m.posto(*posto))
    def componi(s):                                     # -> [righe da mandare]
        o = []
        if s.nuova:
            for r in list(s.amb.richieste): r.vista = None
            s.pag = min(s.pag, max(0, len(s.pagine) - 1)); s.mandati = {}; s.nuova = False; o += [f"V {VERSIONE} {pulito(socket.gethostname(), 30)}", f"N {len(s.pagine)} {s.pag}"]
            o += [f"n {i} {si or '-'} {pulito(n, 24)}" for i, (n, si, _) in enumerate(s.pagine)] + ["Z", f"A {int(s.acceso)}"]
        azioni = {}; rr = s.pagine[s.pag][2] if s.pagine else []
        if s.errore and not s.pagine:
            f = s.foglio((0, 0, 6, 3) if s.m.verticale else (2, 1, 8, 3)); f.titolo("error", "pannello.toml non va bene"); f.paragrafo("testo", "testo", 18, 56, f.w - 36, 5, s.errore); fogli = [(0, f)]
        else:
            fogli = []; s.amb.usa({x for r, _, _ in rr for x in r.fonti} | ({"telnet"} if any(isinstance(r, RPermessi) for _, _, v in s.pagine for r, _, _ in v) else set()) | ({"sessioni"} if s.amb.richieste else set()))
            for k, (r, p, v) in enumerate(rr):
                f = s.foglio(v if s.m.verticale else p)
                try: r.mostra(f)
                except Exception as e: print(f"{type(r).__name__}: {e!r}", file=sys.stderr, flush=True); f = s.foglio(v if s.m.verticale else p); f.titolo("error", r.nome or "Riquadro"); f.vuoto("Qualcosa non va: guarda sul PC")
                fogli.append((k, f))
        a = s.amb.art[1]
        if a is not None and a is not s.art and "musica" in s.amb.accese:
            import base64
            s.art = a; o.append("I 76 76 " + base64.b64encode(a).decode()); s.mandati = {k: t for k, t in s.mandati.items() if "\ni " not in t}
        for k, f in fogli:
            azioni.update(f.azioni); t = "\n".join([f"Q {k} {f.x} {f.y} {f.w} {f.h}", *f.righe, "."])
            if s.mandati.get(k) != t: s.mandati[k] = t; o.append(t)
        while s.amb.da_dire: o.append("M " + pulito(s.amb.da_dire.popleft(), 70))
        s.azioni = azioni; return o
    def giro(s, attesa):                                # aspetta l'iPad, o una novita' dalle fonti
        pronti = select.select([s.presa, s.amb.buco[0]], [], [], attesa)[0]; ora = time.monotonic()
        if s.amb.buco[0] in pronti:
            s.sporco = s.sporco or ora
            try: os.read(s.amb.buco[0], 4096)
            except OSError: pass
        if s.presa in pronti:
            b = s.presa.recv(4096)
            if not b: raise Finita("")
            s.resto += b
            if len(s.resto) > 65536: raise Finita("l'iPad manda cose senza senso")
            *v, s.resto = s.resto.split(b"\n")
            for x in v: s.riga(x.decode(errors="replace"))
        if s.volo and ora - s.t_volo > 8: raise Finita("l'iPad non risponde più")
    def dura(s):                                        # un aggiornamento al secondo, aspettando che tutte le fonti abbiano detto la loro; subito, se qualcuno sta toccando
        ultima = 0.; s.presa.settimeout(5)
        while True:
            ora = time.monotonic(); presto = s.nuova or ora - s.tocco < 2
            quando = ora if s.nuova else min(ultima + 1.05, max(s.sporco + (.02 if presto else .15), ultima + (.05 if presto else .6)) if s.sporco else 1e9)
            if s.m and not s.volo and ora >= quando:
                if ora - s.t_file > 2: s.t_file = ora; s.file()
                x = s.amb.fonti["sessioni"]; s.amb.richieste and "sessioni" in s.amb.accese and x.pronta and x.dato and s.amb.scadute(x.dato["tutte"])
                s.sporco = 0.; s.da_sola(ora); o = s.componi(); ultima = ora
                if o or ora - s.t_manda > 2: s.n = s.n % 90000 + 1; s.volo = s.n; s.t_volo = s.t_manda = ora; s.presa.sendall(("\n".join(o + [f"K {s.n}"]) + "\n").encode())
            s.giro(.5 if s.volo or not s.m else max(.005, min(.5, quando - ora)))

def scheda_usb():                                       # la rete del cavo: (nome, indirizzo di questo PC). Solo se e' davvero una presa USB
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    with s:
        for n in sorted(os.listdir("/sys/class/net")):
            if "/usb" not in os.path.realpath(f"/sys/class/net/{n}/device"): continue
            try: ip = socket.inet_ntoa(fcntl.ioctl(s.fileno(), 0x8915, struct.pack("256s", n.encode()[:15]))[20:24])
            except OSError: continue
            if ip.startswith("192.168.7."): return n, ip
    return None
def collega(dove=None):                                 # -> la presa, o None se l'iPad non c'e' o il Pannello non e' aperto
    s = socket.socket(); s.settimeout(3)
    try:
        if not dove:
            u = scheda_usb()
            if not u: s.close(); return None
            try: s.setsockopt(socket.SOL_SOCKET, 25, u[0].encode() + b"\0")     # SO_BINDTODEVICE: solo dal cavo
            except PermissionError: pass                # kernel piu' vecchi del 5.7
            s.bind((u[1], 0))
        s.connect(dove or (IPAD, PORTA)); s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); return s
    except OSError: s.close(); return None

def ascolta_presa(amb):                                 # per i programmi di questo utente: gli avvisi degli script (A) e i permessi che chiede Claude Code (P)
    try: os.unlink(PRESA)
    except OSError: pass
    s = socket.socket(socket.AF_UNIX); v = os.umask(0o177); s.bind(PRESA); os.umask(v); s.listen(16)
    def uno(c):
        with c:
            try:
                c.settimeout(5); b = b""
                if struct.unpack("3i", c.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))[1] != os.getuid(): return
                while b"\n" not in b and len(b) < 40 and (x := c.recv(4096)): b += x
                che, n = (testa := b.partition(b"\n"))[0].split(); n = int(n); b = testa[2]
                while len(b) < n <= 8 << 20 and (x := c.recv(65536)): b += x
                if len(b) != n: return
                if che == b"P": amb.permesso(c, b)
                elif che == b"A" and (t := pulito(b.decode(errors="replace"))): amb.avvisi.appendleft((time.strftime("%H:%M"), t)); amb.da_dire.append(t); amb.avvisa()
            except OSError: pass
            except Exception as e: print(f"Una richiesta che non capisco ({type(e).__name__}): la domanda resta sul PC", file=sys.stderr, flush=True)      # mai quello che c'era scritto
    def gira():
        while True: threading.Thread(target=uno, args=(s.accept()[0],), daemon=True).start()
    threading.Thread(target=gira, daemon=True).start()

def scrivi_predefinito():
    os.makedirs(CASA, exist_ok=True)
    with open(FILE, "x", encoding="utf-8") as f: f.write(predefinito())
def parti(dove=None):
    os.makedirs(os.path.dirname(PRESA), 0o700, exist_ok=True); solo = open(PRESA + ".lock", "w")
    try: fcntl.flock(solo, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError: sys.exit("pannello.py sta già girando (per vedere che cosa dice: journalctl --user -u pannello).")
    amb = Ambiente(); os.path.exists(FILE) or scrivi_predefinito(); ascolta_presa(amb); detto = None
    def dico(t):
        nonlocal detto
        if t and t != detto: print(t, flush=True)
        detto = t
    dico("Pronto: apri il Pannello sull'iPad."); pulizia = 0.
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    try:
        while True:
            p = collega(dove)
            if not p:                                   # intanto Claude puo' chiedere: quando si apre il Pannello la domanda e' li', se vale ancora
                if amb.richieste and time.monotonic() - pulizia > 15: pulizia = time.monotonic(); amb.scadute(sessioni())
                time.sleep(1.5); continue
            dico("iPad collegato.")
            try: Sessione(amb, p).dura()
            except (Finita, OSError, ValueError, IndexError) as e: dico(str(e) if isinstance(e, Finita) and str(e) else "Pannello chiuso.")
            finally: p.close(); amb.usa(set())
            time.sleep(1.5)
    finally: amb.usa(set())

UNITA = """[Unit]
Description=Pannello dell'iPad
PartOf=graphical-session.target
After=graphical-session.target

[Service]
ExecStart={python} -I {file}
Restart=on-failure
RestartSec=5

[Install]
WantedBy=graphical-session.target
"""
def installa(si=True):
    d = os.path.join(os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config"), "systemd/user"); f = f"{d}/pannello.service"; q = lambda x: '"' + x.replace("\\", "\\\\").replace('"', '\\"').replace("%", "%%") + '"'
    if si:
        os.makedirs(d, exist_ok=True); open(f, "w").write(UNITA.format(python=q(sys.executable), file=q(os.path.abspath(__file__)))); subprocess.run(["systemctl", "--user", "daemon-reload"], check=True)
        subprocess.run(["systemctl", "--user", "enable", "--now", "pannello.service"], check=True); print(f"Fatto: d'ora in poi parte da solo ({f}).\nPer vedere che cosa dice: journalctl --user -u pannello")
    else: subprocess.run(["systemctl", "--user", "disable", "--now", "pannello.service"]); os.path.exists(f) and os.unlink(f); subprocess.run(["systemctl", "--user", "daemon-reload"]); print("Tolto. Le tue pagine restano in " + FILE)
def collega_claude(via=False, chiedi=True):              # aggiunge a ~/.claude/settings.json l'hook dei permessi e la riga delle quote, o li toglie
    f = os.path.realpath(os.path.join(CLAUDE, "settings.json")); nostro = shlex.join(["python3", "-I", os.path.join(QUI, "claude.py")])
    try: vecchio = open(f, encoding="utf-8").read()
    except FileNotFoundError: vecchio = ""
    try: d = json.loads(vecchio or "{}"); assert isinstance(d, dict)
    except (ValueError, AssertionError): sys.exit(f"{f} non è un file JSON valido: non lo tocco.")
    prima = json.dumps(d); h = d.get("hooks") or {}; g = [{**x, "hooks": y} for x in h.get("PermissionRequest") or [] if (y := [z for z in x.get("hooks") or [] if "claude.py" not in str(z.get("command"))])]; r = d.get("statusLine") or {}; c = str(r.get("command") or "")
    if "claude.py" in c: c = c.partition(" quote")[2].strip(); c = shlex.split(c)[0] if c else ""      # la riga che c'era prima della nostra
    if not via: g.append({"hooks": [{"type": "command", "command": nostro + " permesso", "timeout": 3600}]}); d["statusLine"] = {**r, "type": "command", "command": nostro + " quote" + (" " + shlex.quote(c) if c else "")}
    elif c: d["statusLine"] = {**r, "command": c}
    else: d.pop("statusLine", None)
    if g: h["PermissionRequest"] = g
    else: h.pop("PermissionRequest", None)
    if h: d["hooks"] = h
    else: d.pop("hooks", None)
    if json.dumps(d) == prima: print("È già tutto a posto."); return
    nuovo = json.dumps(d, indent=2, ensure_ascii=False) + "\n"; print("\n".join(difflib.unified_diff(vecchio.splitlines(), nuovo.splitlines(), f, f + " (nuovo)", lineterm="")) + "\n")
    if not via: print("Con questa modifica, quando Claude Code chiede un permesso lo si vede anche sull'iPad; sul PC lo chiede lo stesso, e vale la prima risposta. Sotto il prompt compare la riga delle quote." if not c else "Le quote si leggono passando dalla riga che hai già, che resta com'è.")
    if not chiedi: return
    try: si = input("Va bene? [s/N] ").strip().lower() in ("s", "si", "sì", "y", "yes")
    except EOFError: si = False
    if not si: print("Non ho cambiato niente."); return
    if vecchio: copia = f"{f}.prima-del-pannello"; copia += time.strftime("-%Y%m%d-%H%M%S") if os.path.exists(copia) else ""; shutil.copy2(f, copia); print(f"Copia di prima: {copia}")
    os.makedirs(os.path.dirname(f), exist_ok=True); p = f + ".nuovo"
    with open(os.open(p, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, os.stat(f).st_mode & 0o777 if vecchio else 0o600), "w", encoding="utf-8") as o: o.write(nuovo)
    os.replace(p, f); print("Fatto. Vale per le sessioni di Claude Code che si aprono da adesso.")
def main():
    a = sys.argv[1:]
    if sys.version_info < (3, 11): sys.exit("Serve Python 3.11 o più nuovo.")
    if not a: parti()
    elif a[0] == "prova" and len(a) == 2: h, _, n = a[1].rpartition(":"); parti((h, int(n)))       # verso un'interfaccia che gira sul PC
    elif a[0] == "controlla":
        os.path.exists(FILE) or scrivi_predefinito()
        try: p, _ = carica(Ambiente(), open(FILE, encoding="utf-8").read())
        except ErroreConf as e: sys.exit(f"{FILE}: {e}")
        print(f"{FILE}: a posto, " + ", ".join(f"{n} ({len(r)})" for n, _, r in p))
    elif a[0] in ("installa", "togli"): installa(a[0] == "installa")
    elif a[0] == "claude" and a[1:] in ([], ["togli"], ["mostra"]): collega_claude(a[1:] == ["togli"], a[1:] != ["mostra"])
    elif a[0] == "avvisa" and len(a) > 1:
        try:
            with socket.socket(socket.AF_UNIX) as s: s.connect(PRESA); b = " ".join(a[1:]).encode()[:4000]; s.sendall(b"A %d\n" % len(b) + b)
        except OSError: sys.exit("pannello.py non sta girando.")
    else: sys.exit(__doc__)
if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: pass
