#include "menu.h"
#include "basic.h"
#include "host.h"
#include "screen.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    const char *program, *title, *credits;
    const char *about[2], *keys[2]; /* English, Italian */
    int arrows[4];
} Game;

/* In alphabetical order of the title. */
static const Game games[] = {
    { "747.BAS", "747 IFR Flight Simulator", "Jean Szymanski, 1981-1982",
      { "Take off, cruise and land a Boeing 747 on instruments alone. The program comes from BYTE magazine. Once "
        "cleared: B, F, L; stay on the runway and at 150 knots press Up once; then, before 1200 feet, W, L, S.",
        "Decollo, crociera e atterraggio di un Boeing 747 con i soli strumenti. Il programma viene dalla rivista BYTE. "
        "Quando sei autorizzato: B, F, L; resta in pista e a 150 nodi premi Su una volta; poi, sotto i 1200 piedi, W, L, S." },
      { "B brakes, F/S more or less thrust\nUp/Down (U/D) nose\nLeft/Right (, .) rudder, / centres it\n"
        "L flaps, W wheels, Q reverse thrust\nV VOR frequency, R VOR radial, A auto/OBS\nC flare, M missed approach",
        "B freni, F/S più o meno potenza\nSu/Giù (U/D) muso\nSinistra/Destra (, .) timone, / lo centra\n"
        "L flap, W carrello, Q spinta inversa\nV frequenza VOR, R radiale VOR, A auto/OBS\nC richiamata, M mancato avvicinamento" },
      { 'U', ',', '.', 'D' } },
    { "ARTILL.BAS", "Artillery", "Joe Lipska, 1982",
      { "Two gun companies on either side of a mountain. The players fire in turn: allow for the wind, and dig through the "
        "mountain if you cannot clear it.",
        "Due batterie di cannoni ai lati di una montagna. I giocatori sparano a turno: tieni conto del vento e, se non riesci a "
        "scavalcare la montagna, scavala." },
      { "Two players on the same keyboard\nType angle,speed and Enter: for example 70,100",
        "Due giocatori sulla stessa tastiera\nScrivi angolo,velocità e Invio (per es. 70,100)" },
      { 0 } },
    { "BJ.BAS", "Blackjack", "Adapted by Patrick Leabo",
      { "Twenty-one against the dealer, with doubling, splitting and insurance.",
        "Il ventuno contro il banco, con raddoppio, divisione della coppia e assicurazione." },
      { "Type the wager and Enter; END to stop\nH card, Enter stand, D double, S split\nF10 sound on or off",
        "Scrivi la puntata e Invio; END per finire\nH carta, Invio sto, D raddoppia, S divide\nF10 suoni sì o no" },
      { 0 } },
    { "BREAK.BAS", "Breakout", "Michael and Lenny Heyman",
      { "Knock down the wall with a happy face instead of a ball. If you like, without a ceiling or with walls that slowly "
        "come towards you.",
        "Abbatti il muro con una faccina al posto della pallina. Volendo, senza soffitto o con i muri che pian piano ti vengono "
        "incontro." },
      { "Left/Right move the paddle\nF1..F10 as in the original: odd keys left, even keys right, by 1 to 5 places",
        "Sinistra/Destra muovono la racchetta\nF1..F10 come nell'originale: dispari a sinistra, pari a destra, da 1 a 5 posti" },
      { 0, 0x3F00, 0x4000, 0 } },
    { "DONKEY.BAS", "Donkey", "IBM, 1981-1982",
      { "The game that came with the first IBM PC: drive along the road and dodge the donkeys.",
        "Il gioco che accompagnava il primo PC IBM: guida lungo la strada e schiva gli asini." },
      { "Space changes lane\nEsc ends the game", "Spazio cambia corsia\nEsc finisce la partita" },
      { 0 } },
    { "HOPPER.BAS", "Hopper", "",
      { "A frog must cross the road and then the river, on logs and lily pads, and reach the five gaps on the far bank before "
        "the time runs out. It keeps the ten best scores.",
        "Una rana deve attraversare la strada e poi il fiume, su tronchi e foglie di ninfea, e arrivare alle cinque tane sull'altra "
        "riva prima che scada il tempo. Conserva i dieci punteggi migliori." },
      { "K (keyboard) at the first question\nArrows, or 8 4 6 2\nY or N at the last question",
        "K (tastiera) alla prima domanda\nFrecce, oppure 8 4 6 2\nY (sì) o N (no) all'ultima domanda" },
      { 0 } },
    { "OTHELLO.BAS", "Othello", "",
      { "Othello (Reversi) against the computer, with five levels. The game speaks Italian.",
        "Othello (Reversi) contro il computer, con cinque livelli. Il gioco è già in italiano." },
      { "At the start: the level, then 1 = the computer begins, 2 = you begin\nArrows move, Enter places the piece\n"
        "P pass, R start again",
        "All'inizio: il livello, poi 1 = comincia il computer, 2 = cominci tu\nFrecce per spostarsi, Invio posa la pedina\n"
        "P passa, R ricomincia" },
      { 0 } },
    { "PONG.BAS", "Pong-Pong", "E. M. Davis, 1982",
      { "The ball never stops: place paddles in its path to turn it towards the target, before the target moves away. "
        "The paddles stay on the board.",
        "La pallina non si ferma mai: metti racchette sulla sua strada per mandarla contro il bersaglio, prima che si sposti. "
        "Le racchette restano sul campo." },
      { "First type any number and Enter\nArrows Right (/) and Left (\\) place a paddle",
        "All'inizio scrivi un numero qualsiasi e Invio\nFrecce destra (/) e sinistra (\\): una racchetta" },
      { 0, '\\', '/', 0 } },
    { "SNAKE.BAS", "Snake", "Brett Kelts",
      { "The snake eats and grows: do not hit the walls, the obstacles or yourself. Ten different screens.",
        "Il serpente mangia e cresce: non urtare i muri, gli ostacoli o te stesso. Dieci schermi diversi." },
      { "C for the arrows, F for F1 and F2 (turn)\nThen the screen, 0 to 9; ? lists them",
        "C per le frecce, F per F1 e F2 (girano)\nPoi lo schermo, da 0 a 9; ? li elenca" },
      { 0 } },
    { "STARLANE.BAS", "Star Lanes", "",
      { "Space trade for 2 to 4 players. Found shipping companies among the stars, make them grow and merge, and buy their "
        "shares: the richest one wins.",
        "Commercio spaziale per 2-4 giocatori. Fonda compagnie di navigazione tra le stelle, falle crescere e fondere, e compra "
        "le loro azioni: vince il più ricco." },
      { "Space at the title, then the number of players and their names\nType one of the five moves offered (say 3A)\n"
        "M map, S shares",
        "Spazio al titolo, poi numero e nomi dei giocatori\nScrivi una delle cinque mosse, per esempio 3A\n"
        "M mappa, S azioni" },
      { 0 } },
    { "VAMPIRE.BAS", "Vampire's Castle", "",
      { "A text adventure in English: explore the castle and find out what your goal is.",
        "Avventura testuale in inglese: esplora il castello e scopri qual è il tuo scopo." },
      { "Type short phrases in English: LOOK, GET <object>, DROP <object>, GO <place>, INVENTORY\n"
        "N S E W U D to walk",
        "Scrivi brevi frasi in inglese: LOOK (guarda), GET (prendi), DROP (lascia), GO (vai), INVENTORY\n"
        "N S E W U D per muoversi" },
      { 0 } },
};

#define COUNT ((int)(sizeof games / sizeof *games))

enum { BLUE = 0x10, TEXT = 0x17, BRIGHT = 0x1F, YELLOW = 0x1E, CYAN = 0x1B, BAR = 0x70 }; /* text attributes */
enum { KEY_UP = 0x4800, KEY_DOWN = 0x5000, KEY_HOME = 0x4700, KEY_END = 0x4F00, ENTER = 13, ESC = 27 };

const int *menu_arrows(const char *program)
{
    for (int i = 0; i < COUNT; i++)
        if (!strcmp(games[i].program, program))
            for (int k = 0; k < 4; k++) if (games[i].arrows[k]) return games[i].arrows;
    return NULL;
}

/* The next character of a UTF-8 text in the character set of the PC; only the Italian accents are needed. */
static int next(const char **s)
{
    static const struct { uint8_t second, pc; } accents[] = {
        { 0xA0, 0x85 }, { 0xA8, 0x8A }, { 0xA9, 0x82 }, { 0xAC, 0x8D }, { 0xB2, 0x95 }, { 0xB9, 0x97 },
    };
    int c = (uint8_t)*(*s)++;
    if (c != 0xC3) return c;
    int second = (uint8_t)*(*s)++;
    for (int i = 0; i < 6; i++) if (accents[i].second == second) return accents[i].pc;
    return '?';
}

static int width(const char *s, const char *end) { int n = 0; while (s < end) { next(&s); n++; } return n; }

static void put(int row, int col, int attribute, const char *s) { while (*s) screen_cell(row, col++, next(&s), attribute); }

/* Writes a text on several lines, broken between words. Returns the row after the last one. */
static int paragraph(int row, int col, int columns, int attribute, const char *s)
{
    int x = 0;
    while (*s) {
        const char *end = s + strcspn(s, " \n");
        int n = width(s, end);
        if (x && x + n > columns) { row++; x = 0; }
        while (s < end) screen_cell(row, col + x++, next(&s), attribute);
        if (*s == '\n') { row++; x = 0; s++; }
        else if (*s) { x++; s++; }
    }
    return row + 1;
}

static void draw(int chosen)
{
    const Game *g = &games[chosen];
    int it = settings.italian;
    char t[80];
    for (int row = 1; row <= 25; row++) for (int col = 1; col <= 80; col++) screen_cell(row, col, ' ', row == 1 ? BAR : BLUE);
    put(1, 3, BAR, "GW-BASIC Games");
    put(1, it ? 43 : 41, BAR, it ? "Undici giochi per i primi PC IBM" : "Eleven games for the first IBM PCs");
    for (int i = 0; i < COUNT; i++) {
        int row = 4 + i, a = i == chosen ? BAR : BRIGHT;
        for (int col = 2; col <= 28; col++) screen_cell(row, col, ' ', i == chosen ? BAR : BLUE);
        put(row, 3, a, games[i].title);
    }
    for (int row = 3; row <= 20; row++) screen_cell(row, 30, 0xB3, CYAN);
    put(4, 33, YELLOW, g->title);
    if (*g->credits) put(5, 33, TEXT, g->credits);
    int row = paragraph(7, 33, 47, BRIGHT, g->about[it]);
    paragraph(row + 1, 33, 47, CYAN, g->keys[it]);

    for (int col = 1; col <= 80; col++) screen_cell(21, col, 0xC4, CYAN);
    put(22, 3, YELLOW, it ? "Invio" : "Enter");
    put(22, 9, TEXT, it ? "gioca" : "play");
    put(22, 21, YELLOW, "F12");
    put(22, 25, TEXT, it ? "dal gioco torna qui" : "back here from a game");
    put(22, 51, YELLOW, "Esc");
    put(22, 55, TEXT, it ? "esce" : "quit");
    put(24, 3, YELLOW, "L");
    put(24, 5, TEXT, it ? "lingua: italiano" : "language: English");
    put(24, 24, YELLOW, "S");
    snprintf(t, sizeof t, it ? "velocità: %g%s" : "speed: %g%s", settings.speed, settings.speed == 1 ? it ? "x (PC del 1981)" : "x (1981 PC)" : "x");
    put(24, 26, TEXT, t);
    put(24, 55, YELLOW, "V");
    snprintf(t, sizeof t, "volume: %d%%", settings.volume);
    put(24, 57, TEXT, t);
    put(24, 70, YELLOW, "F11");
    put(24, 74, TEXT, it ? "schermo" : "screen");
}

static double next_speed(double now)
{
    static const double speeds[] = { 1, 1.5, 2, 3, 5, 10 };
    for (int i = 0; i < 6; i++) if (speeds[i] > now + 0.01) return speeds[i];
    return speeds[0];
}

/* Plays a game, again and again as the player likes. Returns 0 when the window closes. */
static int play(const Game *g)
{
    wchar_t folder[1100];
    swprintf(folder, 1100, L"%lsgames\\", settings.folder);
    for (;;) {
        int left, key = 0;
        EndReason reason = basic_run(folder, g->program, g->arrows);
        if (reason == END_LEFT) return host_leaving() != 2;
        host_message(settings.italian ? " Invio = gioca ancora   Esc = elenco " : " Enter = play again   Esc = list ");
        while (!(left = host_leaving()) && key != ENTER && key != ESC)
            if ((key = host_key()) == -1) host_wait(0.02); else key &= 255;
        host_message(NULL);
        if (left || key == ESC) return left != 2;
    }
}

void menu_run(void)
{
    int chosen = 0, show = 1;
    for (;;) {
        if (show == 1) {
            screen_reset();
            screen_mode(0, 80);
            scr.cursor_on = 0;
            scr.border = 1;
        }
        if (show) draw(chosen);
        show = 0;
        if (host_leaving() == 2) return;
        int key = host_key();
        if (key == -1) { host_wait(0.02); continue; }
        show = 2;
        if (key == KEY_UP) chosen = (chosen + COUNT - 1) % COUNT;
        else if (key == KEY_DOWN) chosen = (chosen + 1) % COUNT;
        else if (key == KEY_HOME) chosen = 0;
        else if (key == KEY_END) chosen = COUNT - 1;
        else switch (key & 255) {
        case ENTER: if (!play(&games[chosen])) return; show = 1; break;
        case ESC: return;
        case 'l': case 'L': settings.italian = !settings.italian; host_settings_changed(); break;
        case 's': case 'S': settings.speed = next_speed(settings.speed); host_settings_changed(); break;
        case 'v': case 'V': settings.volume = settings.volume >= 100 ? 0 : settings.volume / 20 * 20 + 20; host_settings_changed(); break;
        }
    }
}
