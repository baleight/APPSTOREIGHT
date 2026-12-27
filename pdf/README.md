# PDF

`pdf.c` disegna i PDF per l'app Libri. È [MuPDF 1.28.7](https://mupdf.com) (Artifex, **AGPL-3.0**) più il codice di `../foto/foto.c`: scrive le pagine nella
memoria condivisa con l'interfaccia e risponde agli stessi comandi delle foto, con le pagine chieste come `FILE#N`. I comandi in più (apertura, indice,
testo, collegamenti) sono in cima al file.

- Dopo ogni pagina prepara la seguente, e smette appena arriva un comando.
- "Testo" rimette le righe in capoversi, riconosce i titoli da misura e grassetto e toglie numeri di pagina e scritte ripetute. Le scansioni non hanno testo.
- Un file malfatto non può prendere più di 150 MB di memoria. Se il programma cade, l'interfaccia lo rilancia girando pagina.
- I PDF protetti da password non si aprono.

Compilare: `mupdf.sh`, poi `build.sh`. MuPDF è compilato senza HTML, JavaScript e caratteri asiatici.
