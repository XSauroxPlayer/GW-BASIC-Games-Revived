"""Builds the playable game folder: the exe, the repaired program files and the documents.

    python tools/build.py [--data <folder with the original .BAS files>] [--exe <BasicGames.exe>] [--out <game folder>]

The settings and the scores of the player are kept. A missing file stops the build: releases must be complete.
"""
import argparse, shutil, sys
from pathlib import Path

from repair_games import GAMES, repaired

ROOT = Path(__file__).resolve().parent.parent

ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
ap.add_argument('--data', type=Path, default=ROOT / 'original')
ap.add_argument('--exe', type=Path, default=ROOT / 'port' / 'build' / 'Release' / 'BasicGames.exe')
ap.add_argument('--out', type=Path, default=ROOT / 'game')
args = ap.parse_args()

copies = {'BasicGames.exe': args.exe, 'README-Revived.txt': ROOT / 'docs' / 'README-Revived.txt',
          'FONT-LICENSE.txt': ROOT / 'docs' / 'FONT-LICENSE.txt', 'LICENSE.txt': ROOT / 'LICENSE'}
for f in [*copies.values(), *(args.data / f'{g}.BAS' for g in GAMES)]:
    if not f.is_file():
        sys.exit(f'missing: {f}')
(args.out / 'games').mkdir(parents=True, exist_ok=True)
for name, source in copies.items():
    shutil.copy2(source, args.out / name)
for g in GAMES:
    (args.out / 'games' / f'{g}.BAS').write_bytes(repaired(g, (args.data / f'{g}.BAS').read_bytes()))
print(f'game folder: {args.out}, {len(GAMES)} games')
