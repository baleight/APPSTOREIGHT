// elenco.h - i film: come si chiamano i file sul sito dello Studio Ghibli (www.ghibli.jp/gallery/NOME001.jpg e thumb-NOME001.png), il titolo, quante immagini
static const struct { const char *file, *nome; short n; } fm_l[] = {
    {"totoro", "Il mio vicino Totoro", 50}, {"ponyo", "Ponyo sulla scogliera", 50}, {"chihiro", "La città incantata", 50}, {"howl", "Il castello errante di Howl", 50},
    {"mononoke", "Principessa Mononoke", 50}, {"nausicaa", "Nausicaä della Valle del vento", 50}, {"laputa", "Laputa - Castello nel cielo", 50}, {"majo", "Kiki - Consegne a domicilio", 50},
    {"karigurashi", "Arrietty", 50}, {"kimitachi", "Il ragazzo e l'airone", 50}, {"kazetachinu", "Si alza il vento", 50}, {"kaguyahime", "La storia della Principessa splendente", 50},
    {"marnie", "Quando c'era Marnie", 50}, {"kokurikozaka", "La collina dei papaveri", 50}, {"porco", "Porco Rosso", 50}, {"mimi", "I sospiri del mio cuore", 50},
    {"tanuki", "Pom Poko", 50}, {"ged", "I racconti di Terramare", 50}, {"baron", "La ricompensa del gatto", 50}, {"omoide", "Pioggia di ricordi", 50},
    {"umi", "Si sente il mare", 50}, {"yamada", "I miei vicini Yamada", 50}, {"redturtle", "La tartaruga rossa", 50}, {"aya", "Earwig e la strega", 50},
    {"ghiblies", "Ghiblies episodio 2", 50}, {"onyourmark", "On Your Mark", 28},
};
static int fm_num(int f, int k) { return k + 1 + (f == 9 ? (k >= 14) + (k >= 16) : 0); }        // del Ragazzo e l'airone sul sito mancano la 15 e la 18
