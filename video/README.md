# Video

`video.c` è il lettore delle app YouTube e Video: riceve fotogrammi JPEG, li disegna e tiene il passo con l'audio. Se l'iPad è lento salta dei
fotogrammi, non resta indietro. I comandi sono in cima al file.

## YouTube

Il lavoro pesante lo fa il PC, con `servizi/tubo.py` del repository del sistema (lo avvia `servizi.sh`): cerca con yt-dlp, converte con ffmpeg in 20
fotogrammi al secondo e manda l'audio all'iPad, a `/bin/suono`. Se i video smettono di aprirsi, di solito basta aggiornare yt-dlp.

## Video copiati dal PC

`archivio.py`, nel repository del sistema, converte i filmati in `.ipv`: fotogrammi JPEG a 20 al secondo (640x360, o 1024x576 con `--alta`), un indice e audio
IMA ADPCM a 48 kHz. Sul filmato di prova: 1,3 GB l'ora, 2,5 con `--alta`; altri possono occupare di più. Poi il PC non serve.

Provato sull'iPad da 64 GB: 20 fotogrammi al secondo con tutte e due le misure.
