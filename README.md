# GW-BASIC Games Revived

[Italiano](README.it.md)

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

Eleven BASIC games for the first IBM PCs, found together on an old floppy disk, on Windows 10 and 11. One small
program reads and runs the original `.BAS` files: a GW-BASIC interpreter written for them, with the CGA screen, the
PC speaker and the speed of an IBM PC at 4.77 MHz. No DOS, no emulator, nothing to install.

![The list, Hopper, Donkey and Breakout](docs/screenshot.png)

| Game | |
| --- | --- |
| 747 IFR Flight Simulator | take off, cruise and land on instruments alone (from BYTE magazine) |
| Artillery | two gun companies on either side of a mountain, two players |
| Blackjack | against the dealer, with doubling, splitting and insurance |
| Breakout | bricks in text mode, with walls that can close in |
| Donkey | the driving game that came with the IBM PC |
| Hopper | cross the road and the river |
| Othello | against the computer, five levels (in Italian) |
| Pong-Pong | place the paddles to send the ball onto the targets |
| Snake | eat, grow, avoid yourself; ten screens |
| Star Lanes | found and merge space shipping companies, 2-4 players |
| Vampire's Castle | a text adventure |

## Play

1. Download `GW-BASIC-Games-Revived.zip` from the [releases](../../releases) and unzip it anywhere.
2. Start `BasicGames.exe`, choose a game with the arrows and press Enter. The list shows the rules and the keys of
   each game, in English or Italian.

| Key | Action |
| --- | --- |
| F12 | from a game back to the list |
| F11 / Alt+Enter | full screen |
| L, S, V | in the list: language, speed, volume |
| Esc | in the list: quit |

Caps Lock is always on inside the games, as some of them only know capital letters. Hopper is played with the
keyboard: answer K to its first question. A whole flight in 747 is explained step by step in
[docs/README-Revived.txt](docs/README-Revived.txt).

## What it does

- Runs the original programs, not remakes: the interpreter was compared with the original GW-BASIC 2.0 on numbers,
  random numbers, printing, graphics, music and time taken by each statement.
- Repairs what the copies on the floppy had lost: frames and symbols in Blackjack and Pong-Pong, a word in Vampire's
  Castle, an array name in Artillery that GW-BASIC refuses.
- Makes 747 playable: the listing had been typed in from the magazine and three lines were missing, so the airspeed
  stayed at 0 and no take-off could succeed. They are reconstructed, not taken from the magazine.
- Othello offers another game after you win; before, it answered "MOSSA ERRATA" (wrong move).
- The arrow keys work in 747, Breakout and Pong-Pong too, next to the original keys.
- Sharp picture at any size, 4:3, full screen without changing the resolution. Everything stays in the game folder.

## Settings

`BasicGames.ini`, written next to the exe:

| Key | Values |
| --- | --- |
| `Language` | `auto`, `en`, `it` (the list; the games keep their own language) |
| `Speed` | `100` = IBM PC, `200` twice as fast |
| `Volume` | `0`-`100` |
| `Fullscreen` | `0` or `1` |

Hopper keeps its best scores in `games\HOPPER.SCO`.

## Building

Needs Visual Studio 2022 (C compiler and CMake) and Python 3; no other library. Put the eleven original `.BAS` files
in `original/`, then:

```
build.bat
```

builds `port/build/Release/BasicGames.exe` and the game folder `game/`, with the repaired programs
(`tools/repair_games.py`). `tools/make_dist.ps1` makes `dist/GW-BASIC-Games-Revived.zip`.

How the interpreter works, the timing and every repair: [NOTES.md](NOTES.md).

## Testing

These need Python with Pillow.

- `python tools/run_game.py HOPPER 30 5 "2:K"` plays a game without a window on a virtual clock, with scripted keys,
  and leaves the screens in `scratch/run/HOPPER/sheet.png`.
- `python tools/window_test.py` plays with the real window on a hidden desktop: keys, resizing, full screen, CPU use,
  closing.
- `python tools/run_dosbox.py` runs a program with the original GWBASIC.EXE (not included) in DOSBox Staging.

## License

The interpreter and the tools: MIT, see [LICENSE](LICENSE). The games and their data belong to their rights holders.
The CGA font comes from the [Ultimate Oldschool PC Font Pack](https://int10h.org/oldschool-pc-fonts/) by VileR,
CC BY-SA 4.0 ([docs/FONT-LICENSE.txt](docs/FONT-LICENSE.txt)).

## Support

If you enjoy this port, you can support my work on [Ko-fi](https://ko-fi.com/xsauroxplayer).
