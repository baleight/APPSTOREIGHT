# AppStorEight

Lo store di [Linux per iPad 1](https://github.com/baleight/PadEightOS): 18 app da aggiungere al sistema. L'iPad le scarica da qui.

| Tutte installate | Lo store | Meteo |
|---|---|---|
| <img src="immagini/home.png" width="280" alt="La Home con tutte le app installate"> | <img src="immagini/negozio.png" width="280" alt="L'elenco delle app, ognuna col bottone Installa"> | <img src="immagini/meteo.png" width="280" alt="Il meteo di oggi e dei prossimi giorni"> |
| **Scacchi**, uno degli otto giochi | **Musica** | **Agenda** |
| <img src="immagini/scacchi.png" width="280" alt="Una partita a scacchi contro l'iPad"> | <img src="immagini/musica.png" width="280" alt="Il lettore di musica con l'elenco dei brani"> | <img src="immagini/agenda.png" width="280" alt="Il calendario del mese"> |

## Installare le app

Sull'iPad, col Wi-Fi acceso: tocca **AppStorEight**, poi **Installa**. Dallo stesso posto si aggiornano e si tolgono. Le app restano anche dopo lo
spegnimento; togliendone una, i suoi documenti restano.

Senza Wi-Fi, col cavo e Linux acceso, dal PC: `python3 -I app/negozio.py installa .`

## Le app

| App | Che cosa fa | Che cosa le serve |
|---|---|---|
| Agenda | impegni, promemoria e compleanni | |
| Calcolatrice | i conti di tutti i giorni | |
| Contatti | la rubrica; legge i file `.vcf` | |
| Disegno | un foglio bianco e dieci colori | |
| Foto | guarda le immagini e sceglie lo sfondo | |
| Giochi | Memoria, Quindici, Campo minato, Quattro in fila, Scacchi, Sudoku, Solitario, 2048 | |
| Libri | testi, EPUB e PDF; i libri gratuiti di Project Gutenberg | Wi-Fi per scaricare i libri |
| Mappe | le carte di OpenStreetMap | Wi-Fi |
| Meteo | il tempo di oggi e dei prossimi giorni | Wi-Fi |
| Monitor | processore, memoria e programmi in funzione | |
| Musica | brani MP3, radio e podcast | brani dal PC, o Wi-Fi |
| Notizie | i titoli dei giornali e gli articoli, puliti | Wi-Fi |
| Pannello | sulla scrivania: lo stato del PC, i suoi comandi, le sessioni e i permessi di Claude Code | il cavo e un PC con Linux: vedi [`pannello/`](pannello/) |
| Posta | le email (IMAP e SMTP); non Outlook e Hotmail | Wi-Fi |
| Terminale | la riga di comando di Linux | |
| Video | i video copiati e convertiti dal PC | il PC, una volta |
| Wiki | Wikipedia, dizionario e traduttore, in italiano | Wi-Fi |
| YouTube | cerca e guarda i video | il PC sempre collegato, con `servizi.sh` |

**Che cosa è stato provato.** Tutte sono provate sul PC con prove automatiche, e su un iPad 1 da 64 GB con tocchi simulati. Posta **non** è mai
stata provata con una casella vera, solo con un server di prova. Per il Pannello vedi la [sua pagina](pannello/README.md#che-cosa-è-stato-provato).

## Sicurezza

Il catalogo è firmato (Ed25519). L'iPad ha la chiave pubblica e accetta solo un catalogo firmato, mai uno più vecchio di quello che conosce, e solo
pacchetti con l'impronta scritta lì dentro. Un'app gira con tutti i permessi del sistema: se ne modifichi una, leggi quello che installi.

## Scrivere un'app

Un'app è una cartella in `app/`, con almeno due file. Questi bastano:

`app/ciao/scheda.txt`, quello che si legge nello store:

```
nome Ciao
versione 1.0
simbolo waving_hand
breve Saluta
testo La spiegazione lunga, che si vede nella scheda. \n va a capo.
```

`app/ciao/ciao.c`:

```c
#include "ipadui.h"
enum { B_CIAO = B_APP, B_ANCORA };
enum { S_CIAO = S_APP };
static int volte;
static int azione(int id)
{
    if (id == B_CIAO) { go(S_CIAO); return 1; }
    if (id == B_ANCORA) { volte++; inval_all(); return 1; }
    return 0;
}
static void bottoni(void) { nav(B_ANCORA, 292, 160, ST_ACC, "Ancora"); }
static void disegna(void)
{
    char b[40]; snprintf(b, sizeof b, "Ciao! %d", volte);
    textc(&f_big, 0, H / 2, W, 40, b, C(ON_SURFACE));
}
APP = {APP_HEAD("ciao", "Ciao"), .home = B_CIAO, .ord = 300, .scr = {S_CIAO}, .hue = 9, .action = azione, .layout = bottoni, .draw = disegna};
```

- Che cosa può fare un'app è scritto in `desktop/app.h`, nei sorgenti del sistema: ogni voce di `struct app` ha la sua spiegazione. Quelle che non
  servono si lasciano fuori. Le funzioni per disegnare e scrivere sono le stesse che usa il sistema.
- **L'icona** è un simbolo di [Material Symbols](https://fonts.google.com/icons) su una tinta: la riga `simbolo` della scheda ne dice il nome, `desktop/genera.sh ciao`,
  nei sorgenti del sistema, lo disegna in `app/ciao/icona.h`. Con `#include "icona.h"` e `.sym = &ic_waving_hand` compare nella Home; senza, c'è l'iniziale del nome.
  `.hue` è la tinta, da 0 a 23.
- **I colori** si prendono per ruolo, come `C(ON_SURFACE)`: così l'app segue il tema scelto, chiaro o scuro. Ruoli, pezzi pronti e regole dei pulsanti sono nel
  [README dell'interfaccia](https://github.com/baleight/PadEightOS/blob/main/sorgenti/desktop/README.md).
- I bottoni si numerano da `B_APP`, le schermate da `S_APP`. Se la tua app deve convivere con altre nuove, parti da un numero lontano dalle loro.
- `motore.c`, se c'è, è la parte che va su Internet: gira nel processo del browser, che ha già curl e i certificati (`browser/app.h`).
- `programmi NOME` nella scheda aggiunge un programma a parte, come `foto/` o `musica/`.
- `sistema 1.1` nella scheda dice da quale versione del sistema in poi l'app funziona: su un iPad più indietro lo store lo spiega, invece di installarla.
- Un'app che si blocca più volte viene fermata dal sistema, che per il resto continua a funzionare.

## Compilare e pubblicare

Servono i sorgenti del sistema: metti le due cartelle una accanto all'altra e prepara gli strumenti come dice il
[README dei sorgenti](https://github.com/baleight/PadEightOS/blob/main/sorgenti/README.md).

```sh
sh foto/build.sh && sh musica/build.sh && sh video/build.sh       # i programmi a parte
bash pdf/mupdf.sh && sh pdf/build.sh                              # e quello per i PDF
bash app/compila.sh /tmp/app                                      # tutte le app, o solo quelle indicate dopo la cartella
python3 -I app/negozio.py pubblica /tmp/app/app /tmp/app/icone .  # pacchetti, icone e catalogo firmato
```

Una versione pubblicata non cambia più: per un aggiornamento alza `versione` in `scheda.txt` e scrivi in `novita` che cosa cambia.

Per uno store tuo servono una chiave tua (`negozio.py chiave FILE`, che scrive quella pubblica da mettere in `browser/chiave.h` del sistema) e
l'indirizzo in `etc/negozio.conf`.

## Licenze

Il codice è sotto GPL-2.0 o successiva, il programma per i PDF sotto AGPL-3.0: [LICENZE.md](LICENZE.md).

## In English

This is the app store of [Linux per iPad 1](https://github.com/baleight/PadEightOS), a Linux system for the first-generation iPad. The iPad downloads the apps from
this repository: open **AppStorEight** on it and tap **Installa**. The catalogue is signed, and the iPad refuses anything else. The apps are in Italian.
