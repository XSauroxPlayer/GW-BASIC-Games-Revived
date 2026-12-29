"""Plays a game without a window: python tools/run_game.py GAME seconds [every] [keys]
keys: "delay:key,delay:key,..." (ENTER ESC SPACE UP DOWN LEFT RIGHT F1..F10 or a character).
Leaves scratch/run/<GAME>/log.txt and sheet.png (the screens, in order)."""
import glob, os, shutil, subprocess, sys
from PIL import Image

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
game, seconds = sys.argv[1].upper(), sys.argv[2]
every = sys.argv[3] if len(sys.argv) > 3 else '5'
keys = sys.argv[4] if len(sys.argv) > 4 else ''
out = os.path.join(root, 'scratch', 'run', game)
shutil.rmtree(out, ignore_errors=True)
shutil.copytree(os.path.join(root, 'game'), out)  # tools/build.py makes it
name = 'MENU' if game == 'MENU' else game + '.BAS'
subprocess.run([os.path.join(out, 'BasicGames.exe'), '--test', name, '--shots', out,
                '--every', every, '--seconds', seconds, '--log', os.path.join(out, 'log.txt'), '--keys', keys], timeout=120)
shots = sorted(glob.glob(out + '/*.bmp'))
w, h, columns = 480, 360, 4
sheet = Image.new('RGB', (w * columns, h * ((len(shots) + columns - 1) // columns)))
for i, s in enumerate(shots):
    with Image.open(s) as im:
        sheet.paste(im.convert('RGB').resize((w, h), Image.LANCZOS), (i % columns * w, i // columns * h))
    os.remove(s)
sheet.save(os.path.join(out, 'sheet.png'))
print(open(os.path.join(out, 'log.txt')).read()[-1500:])
