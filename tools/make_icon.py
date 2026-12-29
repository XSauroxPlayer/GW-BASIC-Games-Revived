"""Draws port/src/app.ico, the happy face of the PC character set on the blue of the menu: python tools/make_icon.py"""
from pathlib import Path
from PIL import Image

FACE = ['.######.', '########', '#..##..#', '########', '#..##..#', '##....##', '########', '.######.']  # character 2
BLUE, YELLOW = (0, 0, 170), (255, 255, 85)

tile = Image.new('RGB', (10, 10), BLUE)
for y, row in enumerate(FACE):
    for x, c in enumerate(row):
        if c == '#':
            tile.putpixel((1 + x, 1 + y), YELLOW)
tile.resize((256, 256), Image.NEAREST).save(
    Path(__file__).resolve().parent.parent / 'port' / 'src' / 'app.ico',
    sizes=[(16, 16), (32, 32), (48, 48), (64, 64), (256, 256)])
