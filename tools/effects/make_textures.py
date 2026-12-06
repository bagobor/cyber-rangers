# Writes the particle textures the battle hits use into data/effects/textures:
# white shapes on alpha, so an effect's colour tints them.
#   fx_bits.png  2x2 atlas: a pixel, a hollow pixel, a 0 and a 1
#   fx_scan.png  2x2 atlas: broken scanline dashes, for glitch lines
#   fx_hex.png   one hexagon cell, for the firewall's honeycomb
# Usage: python3 tools/effects/make_textures.py data/effects/textures
import math, os, struct, sys, zlib

OUT = sys.argv[1]
T = 32  # tile size in pixels

def png(path, w, h, alpha):
    raw = b''.join(b'\x00' + b''.join(bytes((255, 255, 255, max(0, min(255, int(alpha[y][x] * 255 + 0.5)))))
                                      for x in range(w)) for y in range(h))
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
    print('made', path)

def blank(w, h):
    return [[0.0] * w for _ in range(h)]

def box(img, x0, y0, x1, y1, a=1.0):
    for y in range(max(0, y0), min(len(img), y1)):
        for x in range(max(0, x0), min(len(img[0]), x1)):
            img[y][x] = max(img[y][x], a)

GLYPHS = {
    '0': ['.###.', '#...#', '#..##', '#.#.#', '##..#', '#...#', '.###.'],
    '1': ['..#..', '.##..', '..#..', '..#..', '..#..', '..#..', '.###.'],
}

def glyph(img, ox, oy, ch, cell=3):
    rows = GLYPHS[ch]
    gx = ox + (T - 5 * cell) // 2
    gy = oy + (T - 7 * cell) // 2
    for r, row in enumerate(rows):
        for c, v in enumerate(row):
            if v == '#':
                box(img, gx + c * cell, gy + r * cell, gx + (c + 1) * cell, gy + (r + 1) * cell)

os.makedirs(OUT, exist_ok=True)

bits = blank(2 * T, 2 * T)
box(bits, 9, 9, 23, 23)                                  # a pixel
box(bits, T + 8, 8, 2 * T - 8, 24)                       # a hollow pixel
box(bits, T + 12, 12, 2 * T - 12, 20, 0.0)
for y in range(12, 20):
    for x in range(T + 12, 2 * T - 12):
        bits[y][x] = 0.0
glyph(bits, 0, T, '0')
glyph(bits, T, T, '1')
png(os.path.join(OUT, 'fx_bits.png'), 2 * T, 2 * T, bits)

scan = blank(2 * T, 2 * T)
dashes = [[(2, 14), (17, 30)], [(1, 9), (12, 20), (24, 31)], [(3, 28)], [(1, 6), (9, 22), (26, 30)]]
for k, segs in enumerate(dashes):
    ox, oy = (k % 2) * T, (k // 2) * T
    for a, b in segs:
        box(scan, ox + a, oy + 14, ox + b, oy + 18)
        box(scan, ox + a, oy + 13, ox + b, oy + 19, 0.35)
png(os.path.join(OUT, 'fx_scan.png'), 2 * T, 2 * T, scan)

H = 64
hexa = blank(H, H)
def hexdist(u, v):  # 1 on a pointy-top hexagon's edge
    u, v = abs(u), abs(v)
    return max(u * math.sqrt(3) / 2 + v * 0.5, v)
for y in range(H):
    for x in range(H):
        u = (x + 0.5) / H * 2 - 1
        v = (y + 0.5) / H * 2 - 1
        d = hexdist(u, v) / 0.86
        edge = max(0.0, 1 - abs(d - 1) / 0.07)
        fill = 0.18 if d < 1 else 0.0
        hexa[y][x] = max(min(1.0, edge * 1.2), fill)
png(os.path.join(OUT, 'fx_hex.png'), H, H, hexa)
