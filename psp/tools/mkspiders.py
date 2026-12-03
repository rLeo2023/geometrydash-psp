#!/usr/bin/env python3
"""
mkspiders.py - spider icon sheets for the PSP port, from pre-cut spider PNGs.

Each spider has 4 parts, each with up to 4 layers (main, secondary, extra, glow).
They go in one sheet, 16 sprites per spider:

    (spider - 1) * 16 + (part - 1) * 4 + layer   (0 main, 1 second, 2 extra, 3 glow)

Missing layers become a transparent pixel.

Usage: mkspiders.py <spider images dir> <work folder> <out.psheet>
  spider images dir contains spider_NN_PP_001.png, _2_001.png, _extra_001.png, _glow_001.png
"""
import os, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mkatlas

SPIDERS = 69
LAYERS = ('_001.png', '_2_001.png', '_extra_001.png', '_glow_001.png')

def main():
    src, work, out = sys.argv[1:4]
    os.makedirs(work, exist_ok=True)
    blank = os.path.join(work, 'blank.png')
    Image.new('RGBA', (1, 1), (0, 0, 0, 0)).save(blank)

    files = []
    for r in range(1, SPIDERS + 1):
        for part in range(1, 5):
            base = f'spider_{r:02d}_{part:02d}'
            for suf in LAYERS:
                fn = os.path.join(src, base + suf)
                files.append(fn if os.path.exists(fn) else blank)

    images = [Image.open(f).convert('RGBA') for f in files]
    place, sizes = mkatlas.pack(images, 'edge')
    canvases = [Image.new('RGBA', s, (0, 0, 0, 0)) for s in sizes]
    for i, img in enumerate(images):
        pi, x, y, p = place[i]
        mkatlas.blit(canvases[pi], img, x, y, p, 'edge')
    psm = mkatlas.PSM_T8
    with open(out, 'wb') as f:
        import struct
        f.write(b'PSH1' + struct.pack('<II', len(images), len(canvases)))
        for c in canvases:
            data, _ = mkatlas.encode(c, psm, 'rgba8888')
            f.write(struct.pack('<HHB3x', c.size[0], c.size[1], psm | mkatlas.PSM_SWIZZLED))
            f.write(data)
        for i, img in enumerate(images):
            pi, x, y, p = place[i]
            f.write(struct.pack('<HHHHHH', pi, x, y, img.size[0], img.size[1], 0))
    print(f'{os.path.basename(out)}: {len(images)} images, {len(canvases)} pages')

if __name__ == '__main__':
    main()
