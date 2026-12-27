"""Turns Barlow (SIL Open Font License) into the smooth fonts the board draws. Needs Pillow.
   python3 make-fonts.py <folder with Barlow_500Medium.ttf and Barlow_600SemiBold.ttf>"""
import struct, sys, pathlib
from PIL import Image, ImageDraw, ImageFont
folder = pathlib.Path(sys.argv[1]); chars = [chr(c) for c in range(33, 127)] + ['–', '’']
find = lambda n: str(next(folder.rglob(n)))
out = ['// Made by make-fonts.py from Barlow, SIL Open Font License 1.1, https://github.com/jpt/barlow', '#pragma once', '#include <stdint.h>']
for name, file, size, only in [('font16', 'Barlow_500Medium.ttf', 16, None), ('font20', 'Barlow_500Medium.ttf', 20, None), ('font26', 'Barlow_600SemiBold.ttf', 26, None), ('font40', 'Barlow_600SemiBold.ttf', 40, None), ('font76', 'Barlow_600SemiBold.ttf', 76, '0123456789–')]:
    f = ImageFont.truetype(find(file), size); rows, bits = [], b''
    for c in sorted(only or chars):
        x0, y0, x1, y1 = f.getbbox(c, anchor='ls'); w, h = x1 - x0, y1 - y0
        im = Image.new('L', (w, h)); ImageDraw.Draw(im).text((-x0, -y0), c, 255, f, anchor='ls')
        rows.append(struct.pack('>7i', ord(c), h, w, round(f.getlength(c)), -y0, x0, 0)); bits += im.tobytes()
    asc = -f.getbbox('d', anchor='ls')[1] if not only else -f.getbbox('0', anchor='ls')[1]; desc = f.getbbox('p', anchor='ls')[3] if not only else 1
    data = struct.pack('>6i', len(rows), 11, size, 0, asc, desc) + b''.join(rows) + bits
    out.append(f'const uint8_t {name}[] = {{{",".join(map(str, data))}}};')
pathlib.Path(__file__).with_name('fonts.h').write_text('\n'.join(out) + '\n')
