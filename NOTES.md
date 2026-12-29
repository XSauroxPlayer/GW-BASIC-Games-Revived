# Notes

Eleven GW-BASIC games from one floppy disk (files dated 1981-1990): 747, ARTILL, BJ, BREAK, DONKEY, HOPPER, OTHELLO,
PONG, SNAKE, STARLANE, VAMPIRE. BJ and HOPPER are saved as text, the others as tokens. The disk also holds
GWBASIC.EXE 2.0, the reference for everything below; it is Microsoft's and is not distributed.

## The interpreter (`port/src`)

| File | What it does |
| --- | --- |
| `program.c` | loads a program, tokenised or text; tokenises text lines |
| `basic.c` | expressions, variables, statements, traps (ON KEY, ON ERROR), files, PEEK/POKE/CALL |
| `number.c` | how GW-BASIC reads, rounds and prints numbers, PRINT USING, RND |
| `screen.c`, `graphics.c` | CGA text (40/80 columns) and SCREEN 1/2, DRAW, PAINT, GET/PUT, CIRCLE |
| `music.c`, `sound.c` | SOUND and PLAY, the speaker through waveOut |
| `main.c` | window, clock, keyboard, settings, test mode |
| `menu.c` | the list of games with rules and keys |

Only what the eleven games use is implemented; any other statement raises "Advanced feature".

- Three threads: the window, the game, the sound. The picture is scaled in software and copied with BitBlt: no
  graphics API, no change of resolution.
- Machine code: the games CALL two short routines. They are recognised by their bytes and done in C: HOPPER moves its
  lanes, BREAK scrolls a window of the text screen.
- The memory that the games touch is emulated: the video memory at B800, the BIOS keyboard buffer (0:41A, 0:41C), the
  equipment word, BASIC's own data segment. Writes to the monochrome adapter are ignored.
- `CHAIN`/`RUN "other program"` (the menu of the original disk) returns to our list.
- Files can be opened only by plain name, in the `games` folder.

## Timing

The originals have no timer: their speed is that of the interpreter. Every operation adds its cost in microseconds to
an emulated clock (`cost()` in `basic.c`) and the game waits when it is ahead of the real one. The costs were measured
with timing loops in GWBASIC.EXE under DOSBox at 300 cycles, about an 8088 at 4.77 MHz. They are therefore those of an
emulated PC, not of a real one.

Music counts whole ticks of the 18.2 Hz clock, aligned to the clock, as measured on the original: a very short pause
still lasts one tick.

## Repairs (`tools/repair_games.py`)

The files on the disk are repaired while the game folder is built; each repair checks the bytes that it replaces.
The repaired files were loaded and listed again with the original GWBASIC.EXE.

- **BJ, PONG**: characters above 127 had lost their high bit (frames, target, a letter). In PONG the target must be
  character 178, as the program looks for it on the screen.
- **PONG 6205**: `POKE 106,0` empties the keyboard just before each look at it, so that the title missed most keys.
- **ARTILL**: an array called `WINDOW`, a reserved word of the later GW-BASIC, is now `WN`.
- **VAMPIRE**: one wrong letter in a text.
- **747**: typed in from the magazine and incomplete. `ZS`, the airspeed on the panel, was never computed during the
  take-off, so it stayed at 0, no key answered on the runway and every take-off failed; and the program ended at the
  first turn of the climb, after line 12094. Three lines are *reconstructed* from the rest of the program, they do not
  come from the magazine: `11272 ZS=FIX(AS)`, `12096 IF ZS>380 THEN ZS=380`, `12098 GOTO 10310`.
  With them take-off, climb, cruise, VOR, ILS approach and landing all work. The wind `WS` of line 11270 is never set
  either: left as it is (no wind).
- **OTHELLO 1510**: after "HAI VINTO" it jumped to 840, which took the last move for a new one: "MOSSA ERRATA", and no
  new game. Now it goes to 1530, as a draw does in line 1500.

## Left as in the originals

- BREAK 890, OTHELLO 880 and PONG 5080 name lines that do not exist; play never gets there.
- OTHELLO starts with the four discs in two columns instead of crossed, as its DATA lines say.
- HOPPER has a joystick question; there is no joystick here: answer K.
- 747 ends the flight if the keys for flaps or wheels are pressed too early or too late.

## Caps Lock and arrows

Caps Lock is emulated as always on, as some games compare only capital letters. In 747, BREAK and PONG the arrow keys
are turned into the keys that the game knows (U , . D; F5 F6; \ /).

## Tests

`BasicGames.exe --test PROGRAM.BAS|MENU [--folder dir\] [--keys "delay:key,..."] [--seconds n] [--shots dir] [--every s]
[--log file] [--speed x]` runs without a window on a virtual clock, always the same way (date 01-01-1985, 10:00).
`tools/run_game.py` wraps it and makes a sheet of the screens; `tools/window_test.py` tests the real window.
