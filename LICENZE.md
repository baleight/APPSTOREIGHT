# Licenze

Le app sono sotto la **GNU General Public License**, versione 2 o successiva ([LICENSE](LICENSE)). Nessuna garanzia: vedi le sezioni 11 e 12.

`pdf/pdf.c`, il programma che disegna i PDF per l'app Libri, è sotto la **GNU Affero General Public License**, versione 3 o successiva
([testo](licenze/mupdf-agpl-3.0.txt)), perché contiene MuPDF.

## Programmi di altri autori

Sono dentro i pacchetti delle app. I sorgenti si scaricano dai siti dei loro autori con `terzi/scarica.sh`, nel repository del sistema; quelli di
MuPDF e di FFmpeg sono anche tra i file delle pagine delle versioni di questo repository, gli altri tra quelli del sistema.

| Programma | Licenza | In quali app |
|---|---|---|
| [MuPDF 1.28.7](https://mupdf.com), Artifex Software | [AGPL-3.0](licenze/mupdf-agpl-3.0.txt) | Libri |
| Le librerie dentro MuPDF | [ognuna la sua](licenze/mupdf-librerie.txt) | Libri |
| [FFmpeg 8.1.4](https://ffmpeg.org), solo le parti per H.264, AAC e MP4, senza modifiche | [LGPL-2.1 o successiva](licenze/ffmpeg-lgpl-2.1.txt) | YouTube, SpotifEight |
| [curl 8.24.0](https://curl.se), [OpenSSL 3.5.10](https://www.openssl.org) | [curl](licenze/curl.txt), [Apache-2.0](licenze/openssl.txt) | YouTube, SpotifEight; SendEight solo OpenSSL |
| [minimp3](https://github.com/lieff/minimp3) | [CC0](licenze/minimp3.txt) | Musica |
| libjpeg-turbo 3.2.2, libpng 1.6.59, zlib 1.4 | [IJG e BSD](licenze/libjpeg-turbo.txt), [libpng](licenze/libpng.txt), [zlib](licenze/zlib.txt) | Cornice, Foto, Libri, Navigatore, Posta, SpotifEight, Video, Wallpaper, YouTube |
| musl | [MIT](licenze/musl.txt) | tutti i programmi |
| [Material Symbols Rounded](https://github.com/google/material-design-icons), Google | [Apache-2.0](licenze/material-symbols.txt) | tutte: i simboli, negli `icona.h` |

SpotifEight prende da [ytui-music](https://github.com/sudipghimire533/ytui-music) (GPL-2.0) l'idea di dividere chi cerca, chi suona e l'interfaccia, e da
[SimpMusic](https://github.com/maxrave-dev/SimpMusic) alcune idee delle schermate. Non contiene codice, icone o immagini di nessuno dei due, e non ha legami con loro né con Spotify.

SendEight parla il [protocollo di LocalSend](https://github.com/localsend/protocol), riscritto in C da zero: non contiene codice né immagini di LocalSend, e non ha legami coi suoi autori.

## Immagini di Wallpaper

L'app non contiene immagini: le scarica dal sito dello Studio Ghibli ([ghibli.jp](https://www.ghibli.jp/works/)), che le mette a disposizione chiedendo di usarle
«entro i limiti del buon senso». Restano dei loro autori (© Studio Ghibli e aventi diritto) e **non sono coperte dalla GPL** né da altre licenze di questo repository.
Questo progetto non ha legami con lo Studio Ghibli.

## Servizi su Internet

Le app usano servizi di altri, con le loro condizioni. A ognuno arriva quello che cerchi o apri, insieme all'indirizzo Internet da cui ti colleghi.

| App | Con chi parla |
|---|---|
| Agenda, Contatti | nessuno; se colleghi l'account Google, il sistema scarica impegni e contatti da Google |
| Libri | [Project Gutenberg](https://www.gutenberg.org) |
| Mappe | [OpenStreetMap](https://www.openstreetmap.org/copyright) (ODbL): le carte, e Nominatim per le ricerche |
| Meteo | [Open-Meteo](https://open-meteo.com) (CC BY 4.0) |
| Musica | le radio dell'elenco, i siti dei podcast; per cercare i podcast, l'elenco di Apple (iTunes) |
| Navigatore | i siti che apri, e Google come con qualsiasi Chrome |
| Notizie | i giornali dell'elenco |
| Posta | il server della tua casella, dal PC |
| SendEight | nessuno su Internet: solo i dispositivi sulla tua rete |
| SpotifEight | [YouTube Music](https://music.youtube.com) per tutto quello che cerchi e ascolti; [LRCLIB](https://lrclib.net) per i testi, che riceve titolo e artista quando apri Testo; [SponsorBlock](https://sponsor.ajay.app) (dati CC BY-NC-SA 4.0) per le parti senza musica, che riceve solo le prime quattro lettere dell'impronta del video. Gli ultimi due si spengono in Opzioni |
| Wallpaper | il sito dello [Studio Ghibli](https://www.ghibli.jp), che riceve il nome delle immagini che guardi |
| Wiki | Wikipedia e Wikizionario (CC BY-SA 4.0); le traduzioni sono di [MyMemory](https://mymemory.translated.net) |
| YouTube | [YouTube](https://www.youtube.com), e Google per i suggerimenti mentre scrivi e, solo se lo accendi, per le iscrizioni del tuo account |

Nomi e marchi sono dei loro proprietari, che non hanno niente a che fare con questo progetto.
