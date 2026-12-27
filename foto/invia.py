#!/usr/bin/env python3
"""invia.py - manda foto (o altri file) dal PC ai Documenti dell'iPad, col cavo USB.

  python3 -I invia.py foto1.jpg foto2.heic ...     le foto vengono raddrizzate e ridotte (serve ImageMagick)
  python3 -I invia.py --cosi-come-sono file ...    nessuna conversione
L'iPad le tiene in RAM e le salva da solo nella memoria interna: spazio totale dei documenti 28 MB."""
import hashlib, os, re, shutil, socket, subprocess, sys, time
IP, PORTA = "192.168.7.2", 5556
def sh(cmd, attesa=15):
    s = socket.create_connection((IP, 23), timeout=5); s.settimeout(.5); time.sleep(.4); b = b""; end = time.time()+attesa
    s.sendall((cmd+"\necho FI''NE\n").encode())
    while b"FINE" not in b and time.time() < end:
        try:
            d = s.recv(65536)
            if not d: break
            b += d
        except socket.timeout: pass
        except ConnectionError: break
    s.close()
    if b"ACCESSO SPENTO" in b: sys.exit("Sull'iPad l'accesso dal PC e' spento: accendilo in Rete, poi riprova.")
    return b.decode("utf-8", "replace")
def manda(dati, nome):
    dest, tmp = "/documenti/"+nome, "/documenti/."+nome+"~"
    sh(f"(/bin/busybox nc -l -s {IP} -p {PORTA} >'{tmp}') </dev/null >/dev/null 2>&1 &", 3); time.sleep(.3)
    s = socket.create_connection((IP, PORTA), 5); s.sendall(dati); s.shutdown(socket.SHUT_WR); s.settimeout(10)
    try: s.recv(1)
    except OSError: pass
    s.close()
    return "ARRIVATO2" in sh(f"[ $(/bin/busybox md5sum <'{tmp}' | /bin/busybox cut -c1-32) = {hashlib.md5(dati).hexdigest()} ] && /bin/busybox mv '{tmp}' '{dest}' && echo ARRIVATO$((1+1)) || /bin/busybox rm -f '{tmp}'")
def main():
    a = sys.argv[1:]; grezzo = a[:1] == ["--cosi-come-sono"]; a = a[grezzo:]
    if not a: sys.exit(__doc__)
    im = shutil.which("magick") or shutil.which("convert"); male = 0
    for p in a:
        base = re.sub(r"[^A-Za-z0-9._-]+", "-", os.path.basename(p)).strip("-.")[:80] or "file"
        try:
            if grezzo: dati = open(p, "rb").read()
            else:
                if not im: sys.exit("serve ImageMagick, oppure usa --cosi-come-sono")
                dati = subprocess.run([im, p+"[0]", "-auto-orient", "-resize", "1600x1200>", "-background", "white", "-flatten", "-strip", "-quality", "82", "jpg:-"], check=True, capture_output=True).stdout
                base = os.path.splitext(base)[0]+".jpg"
            ok = manda(dati, base)
        except (OSError, subprocess.CalledProcessError) as e: ok = False; print(f"  {p}: {e}")
        male += not ok; print(f"  {base}: {len(dati)//1024 if ok else 0} KB {'inviato' if ok else 'NON inviato'}")
    sys.exit(male != 0)
if __name__ == "__main__": main()
