#!/usr/bin/env python3
"""claude.py - quello che Claude Code chiama per il Pannello dell'iPad. Lo mette al suo posto "pannello.py claude"; a mano non serve.

    claude.py permesso           l'hook PermissionRequest: passa la richiesta a pannello.py e aspetta che qualcuno risponda sull'iPad. Intanto
                                 Claude l'ha chiesto anche sul PC, come sempre, e vale la prima risposta che arriva. Se pannello.py non gira, o
                                 dall'iPad non arriva niente, esce in silenzio: da solo non approva e non nega mai.
    claude.py quote [COMANDO]    la statusLine: mette da parte le quote (percentuali e orari, nient'altro) e scrive la riga sotto il prompt:
                                 quella di COMANDO, se prima ce n'era uno, oppure le quote.

Sta da solo, e non dentro pannello.py, perche' Claude lo chiama spesso: cosi' parte in pochi millesimi di secondo."""
import json, os, socket, struct, sys, time

PRESA = os.path.join(os.environ.get("XDG_RUNTIME_DIR") or os.path.expanduser("~/.cache/pannello"), "pannello.sock")      # le stesse di pannello.py
QUOTE = os.path.join(os.environ.get("XDG_CACHE_HOME") or os.path.expanduser("~/.cache"), "pannello", "quote.json")
NO = "The user denied this request from the iPad panel. Do not try to get the same result another way: say what you need and why, and wait for an answer."

def permesso():
    t = sys.stdin.buffer.read(8 << 20); r = b""
    try:
        with socket.socket(socket.AF_UNIX) as s:
            s.connect(PRESA)
            if struct.unpack("3i", s.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))[1] != os.getuid(): return      # dall'altra parte dev'esserci un programma di questo utente
            s.sendall(b"P %d\n" % len(t) + t)
            while len(r) < 3 and (b := s.recv(3 - len(r))): r += b
    except OSError: return
    d = {b"si\n": {"behavior": "allow"}, b"no\n": {"behavior": "deny", "message": NO}}.get(r)
    if d: print(json.dumps({"hookSpecificOutput": {"hookEventName": "PermissionRequest", "decision": d}}))

def unisci(prima, ora):                                 # piu' sessioni aperte scrivono ognuna quello che sa: nella stessa finestra di tempo vale il numero piu' alto
    o = dict(prima)
    for k, (quanto, fino) in ora.items():
        p = o.get(k)
        if not p or fino > p[1] + 60 or (abs(fino - p[1]) <= 60 and quanto > p[0]): o[k] = [quanto, fino]
    return o
def quote(altro):
    t = sys.stdin.buffer.read(4 << 20); numero = lambda x: isinstance(x, (int, float)) and not isinstance(x, bool)
    try: v = json.loads(t).get("rate_limits") or {}
    except (ValueError, AttributeError): v = {}
    ora = {k: [round(float(v[k]["used_percentage"]), 1), int(v[k]["resets_at"])] for k in ("five_hour", "seven_day") if isinstance(v, dict) and isinstance(v.get(k), dict) and numero(v[k].get("used_percentage")) and numero(v[k].get("resets_at"))}
    try:
        with open(QUOTE, encoding="utf-8") as f: d = json.load(f)
        prima, quando = {k: x for k, x in d["quote"].items() if len(x) == 2}, d["quando"]
    except (OSError, ValueError, KeyError, TypeError, AttributeError): prima, quando = {}, 0
    n = unisci(prima, ora)
    if ora and (n != prima or time.time() - quando > 60):
        try:
            os.makedirs(os.path.dirname(QUOTE), 0o700, exist_ok=True); p = f"{QUOTE}.{os.getpid()}"
            with open(os.open(p, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w", encoding="utf-8") as f: json.dump({"quote": n, "quando": int(time.time())}, f)
            os.replace(p, QUOTE)
        except OSError: pass
    if altro:
        import subprocess
        sys.exit(subprocess.run(altro, shell=True, input=t).returncode)
    print("   ".join(f"{nome} {round(n[k][0])}%" for k, nome in (("five_hour", "5 ore"), ("seven_day", "settimana")) if k in n and n[k][1] > time.time()))

if __name__ == "__main__":
    if sys.argv[1:2] == ["permesso"]: permesso()
    elif sys.argv[1:2] == ["quote"]: quote(" ".join(sys.argv[2:]))
    else: sys.exit(__doc__)
