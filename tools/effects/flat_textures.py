# Writes the hard-edged white shapes the flat effects use into data/effects/textures:
# square pixels, thin hexagons, diamonds, rings, frames, line sparks, and crisp copies of
# make_textures.py's bit atlas. Each pixel is 3x3 supersampled for clean edges.
# Usage: uv run --no-project --with pillow python3 tools/effects/flat_textures.py data/effects/textures
import math, os, sys
from PIL import Image
OUT = sys.argv[1]
N = 256; S = 3

def make(name, inside):
    img = Image.new('RGBA', (N, N), (255, 255, 255, 0)); px = img.load()
    for y in range(N):
        for x in range(N):
            c = 0
            for sy in range(S):
                for sx in range(S):
                    u = ((x + (sx + .5) / S) / N) * 2 - 1; v = ((y + (sy + .5) / S) / N) * 2 - 1
                    c += inside(u, v)
            px[x, y] = (255, 255, 255, int(255 * c / (S * S) + .5))
    img.save(os.path.join(OUT, name + '.png'))

hexd = lambda u, v: max(abs(u) * 0.866 + abs(v) * 0.5, abs(v))	# a flat-topped hexagon's "radius"
# a square outline (a frame)
make('fx_frame', lambda u, v: 0.74 < max(abs(u), abs(v)) < 0.92)
# a thin line with square ends: a spark along its flight
make('fx_line_v', lambda u, v: abs(u) < 0.14 and abs(v) < 0.9)
# a thin diamond outline
make('fx_diamond_s', lambda u, v: 0.42 < abs(u) + abs(v) < 0.56)
# a hexagon: a thin outer line and a hairline inside it
make('fx_hex2', lambda u, v: 0.56 < hexd(u, v) < 0.62 or 0.47 < hexd(u, v) < 0.495)
# a solid hexagon panel, the same outer size as fx_hex2
make('fx_hexfill', lambda u, v: hexd(u, v) < 0.62)
# a solid square pixel
make('fx_square', lambda u, v: max(abs(u), abs(v)) < 0.45)
# thin round and hexagonal rings for shockwaves on the ground
make('fx_ring_thin', lambda u, v: 0.9 < math.hypot(u, v) < 0.94)
make('fx_hexring_thin', lambda u, v: 0.9 < hexd(u, v) * 1.5 < 0.94)
# a crisp copy of make_textures.py's 0/1 bit atlas: the same layout, hard edges, 4x the size
im = Image.open(os.path.join(OUT, 'fx_bits.png')).convert('RGBA')
big = im.resize((im.width * 4, im.height * 4), Image.NEAREST)
out = Image.new('RGBA', big.size, (255, 255, 255, 0)); out.putalpha(big.getchannel('A').point(lambda x: 255 if x >= 128 else 0))
out.save(os.path.join(OUT, 'fx_bits_flat.png'))
