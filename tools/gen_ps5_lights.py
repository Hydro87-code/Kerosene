"""The PS5 build's string lights: data/xmas/swag_left.png, swag_right.png and lit_*.png (0.15.0-ps5-beta.2).

VIModLoader shows at most 360 shapes a frame, each letter one of them, and the holiday banner's lights alone took 96: the
wires' little squares, and a bulb with its glow for every light. Here the wire, the unlit bulbs and the holly of a side
become one picture, and a bulb with its glow another, put together from the pictures gen_xmas_sprites.py drew. Only the
standard library. ui.cpp (xmas::lights) draws them on a PS5, with the same places and sizes as below.

usage: python tools/gen_ps5_lights.py
"""
import os
import struct
import zlib

DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'data', 'xmas')
BANNER_W, BANNER_H = 480.0, 95.04      # the banner at 1080p
SIDE, TALL = 0.27, 0.72                # what a side's picture covers of it
W = 256
K = W / (SIDE * BANNER_W)              # its pixels per 1080p pixel
H = int(round(TALL * BANNER_H * K / 4) * 4)
COLOURS = ('red', 'gold', 'green', 'blue', 'white')


def load(name):
    data = open(os.path.join(DIR, name + '.png'), 'rb').read()
    at, body = 8, b''
    while at < len(data):
        n, kind = struct.unpack('>I4s', data[at:at + 8])
        part = data[at + 8:at + 8 + n]
        if kind == b'IHDR':
            w, h, depth, colour, _, _, lace = struct.unpack('>IIBBBBB', part)
            assert (depth, colour, lace) == (8, 6, 0), name
        elif kind == b'IDAT':
            body += part
        at += 12 + n
    raw, stride, rows, last = zlib.decompress(body), w * 4, [], bytearray(w * 4)
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a, b, c = line[i - 4] if i >= 4 else 0, last[i], last[i - 4] if i >= 4 else 0
            if f == 1:
                p = a
            elif f == 2:
                p = b
            elif f == 3:
                p = (a + b) >> 1
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                p = a if pa <= pb and pa <= pc else b if pb <= pc else c
            else:
                p = 0
            line[i] = (line[i] + p) & 255
        rows.append(line)
        last = line
    return w, h, rows


def save(name, w, h, px):              # px: premultiplied floats, r g b a
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            r, g, b, a = px[y][x]
            raw += bytes([min(255, int(v / a * 255 + 0.5)) if a > 0 else 0 for v in (r, g, b)] + [min(255, int(a * 255 + 0.5))])
    chunk = lambda k, d: struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
    open(os.path.join(DIR, name + '.png'), 'wb').write(
        b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b''))


def over(px, w, h, x, y, c):
    if 0 <= x < w and 0 <= y < h:
        d = px[y][x]
        px[y][x] = [c[i] + d[i] * (1 - c[3]) for i in range(4)]


def sample(img, u0, v0, u1, v1):       # the mean of a box of the picture, premultiplied
    w, h, rows = img
    n, s = 3, [0.0] * 4
    for j in range(n):
        for i in range(n):
            x = min(w - 1, max(0, int(u0 + (u1 - u0) * (i + 0.5) / n)))
            y = min(h - 1, max(0, int(v0 + (v1 - v0) * (j + 0.5) / n)))
            r, g, b, a = rows[y][x * 4:x * 4 + 4]
            a /= 255.0
            for k, v in enumerate((r * a / 255.0, g * a / 255.0, b * a / 255.0, a)):
                s[k] += v / (n * n)
    return s


def put(px, w, h, img, left, top, wide, tall, opacity):
    for y in range(max(0, int(top)), min(h, int(top + tall) + 1)):
        for x in range(max(0, int(left)), min(w, int(left + wide) + 1)):
            u0, v0 = (x - left) / wide * img[0], (y - top) / tall * img[1]
            u1, v1 = (x + 1 - left) / wide * img[0], (y + 1 - top) / tall * img[1]
            if u1 <= 0 or v1 <= 0 or u0 >= img[0] or v0 >= img[1]:
                continue
            over(px, w, h, x, y, [v * opacity for v in sample(img, u0, v0, u1, v1)])


def main():
    blank = lambda w, h: [[[0.0] * 4 for _ in range(w)] for _ in range(h)]
    bulbs = {c: load('bulb_' + c) for c in COLOURS}
    glows = {c: load('glow_' + c) for c in COLOURS}
    bw, bh = BANNER_W * K, BANNER_H * K
    bulb_h, glow_h, holly_h = 0.17 * bh, 0.46 * bh, 0.44 * bh
    bulb_w = bulb_h * 28 / 44
    for side in (0, 1):
        px, off = blank(W, H), (1 - SIDE) * bw if side else 0.0
        x0, x1 = (0.775, 0.955) if side else (0.045, 0.225)
        curve = lambda u: ((x0 + (x1 - x0) * u) * bw - off, (0.17 + 0.30 * 4 * u * (1 - u)) * bh)
        thick = 1.7 * K                 # the wire, smooth: the closest point of the curve to every pixel near it
        points = [curve(i / 400.0) for i in range(401)]
        near = {}
        for cx, cy in points:
            for y in range(int(cy - thick) - 1, int(cy + thick) + 2):
                for x in range(int(cx - thick) - 1, int(cx + thick) + 2):
                    d = ((x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2) ** 0.5
                    near[x, y] = min(d, near.get((x, y), 99.0))
        for (x, y), d in near.items():
            a = max(0.0, min(1.0, thick / 2 + 0.5 - d)) * 0.9
            if a:
                over(px, W, H, x, y, [0x0E / 255 * a, 0x3A / 255 * a, 0x1C / 255 * a, a])
        for j in range(5):
            cx, cy = curve((j + 0.5) / 5)
            put(px, W, H, bulbs[COLOURS[(j + 5 * side) % 5]], cx - bulb_w / 2, cy, bulb_w, bulb_h, 0.55)
        holly_w = holly_h * 144 / 96
        put(px, W, H, load('holly_right' if side else 'holly_left'), W - holly_w if side else 0.0, 0.0, holly_w, holly_h, 1.0)
        save('swag_right' if side else 'swag_left', W, H, px)
    n = 96
    for c in COLOURS:                    # as wide as the glow, the bulb where it hangs in it
        px = blank(n, n)
        put(px, n, n, glows[c], 0, 0, n, n, 0.95)
        tall = n * 0.17 / 0.46
        put(px, n, n, bulbs[c], n / 2 - tall * 28 / 88, n / 2 - tall * 0.62, tall * 28 / 44, tall, 1.0)
        save('lit_' + c, n, n, px)
    print('swags %d x %d, lights %d x %d' % (W, H, n, n))


main()
