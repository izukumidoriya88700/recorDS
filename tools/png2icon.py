#!/usr/bin/env python3
"""Convert a PNG to a DS homebrew icon: 32x32, 8bpp BMP, palette index 0 = transparent.
Usage: python3 tools/png2icon.py input.png [output.bmp] (default output: icon.bmp)
No external dependencies (pure stdlib).
"""
import struct
import sys
import zlib


def read_png(path):
    data = open(path, 'rb').read()
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise SystemExit('not a PNG')
    pos = 8
    ihdr = None
    idat = b''
    plte = None
    trns = None
    while pos < len(data):
        length, ctype = struct.unpack('>I4s', data[pos:pos + 8])
        chunk = data[pos + 8:pos + 8 + length]
        if ctype == b'IHDR':
            ihdr = struct.unpack('>IIBBBBB', chunk)
        elif ctype == b'IDAT':
            idat += chunk
        elif ctype == b'PLTE':
            plte = [tuple(chunk[i:i + 3]) for i in range(0, len(chunk), 3)]
        elif ctype == b'tRNS':
            trns = {i: chunk[i] for i in range(len(chunk))}
        elif ctype == b'IEND':
            break
        pos += 12 + length
    w, h, depth, ctype, comp, filt, interlace = ihdr
    if ctype == 3:
        if depth not in (1, 2, 4, 8) or interlace != 0:
            raise SystemExit('unsupported palette PNG (need 1/2/4/8-bit, non-interlaced)')
        if plte is None:
            raise SystemExit('palette PNG without PLTE chunk')
    elif depth not in (8, 16) or interlace != 0:
        raise SystemExit('unsupported PNG (need 8/16-bit, non-interlaced)')
    raw = zlib.decompress(idat)
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    if ctype == 3:
        bpp = 1
        stride = (w * depth + 7) // 8
    else:
        bpp = channels * depth // 8
        stride = w * bpp

    def paeth(a, b, c):
        p = a + b - c
        pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
        if pa <= pb and pa <= pc:
            return a
        if pb <= pc:
            return b
        return c

    out = bytearray()
    prev = bytearray(stride)
    i = 0
    for _ in range(h):
        f = raw[i]
        i += 1
        line = bytearray(raw[i:i + stride])
        i += stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                line[x] = (line[x] + a) & 0xFF
            elif f == 2:
                line[x] = (line[x] + b) & 0xFF
            elif f == 3:
                line[x] = (line[x] + (a + b) // 2) & 0xFF
            elif f == 4:
                line[x] = (line[x] + paeth(a, b, c)) & 0xFF
        out += line
        prev = line

    pixels = []
    for y in range(h):
        row = out[y * stride:(y + 1) * stride]
        for x in range(w):
            if ctype == 3:
                if depth == 8:
                    idx = row[x]
                else:
                    bit = x * depth
                    idx = (row[bit >> 3] >> (8 - depth - (bit & 7))) & ((1 << depth) - 1)
                r, g, b = plte[idx] if idx < len(plte) else (0, 0, 0)
                a = trns[idx] if trns is not None and idx in trns else 255
                pixels.append((r, g, b, a))
                continue
            px = row[x * bpp:(x + 1) * bpp]
            if depth == 16:
                px = px[::2]
            if ctype == 0:
                r = g = b = px[0]
                a = 255
            elif ctype == 2:
                r, g, b = px[0], px[1], px[2]
                a = 255
            elif ctype == 4:
                r = g = b = px[0]
                a = px[1]
            else:
                r, g, b, a = px[0], px[1], px[2], px[3]
            pixels.append((r, g, b, a))
    return w, h, pixels


def downscale(w, h, pixels):
    sx, sy = w / 32.0, h / 32.0
    out = []
    for dy in range(32):
        for dx in range(32):
            x0, x1 = int(dx * sx), max(int((dx + 1) * sx), int(dx * sx) + 1)
            y0, y1 = int(dy * sy), max(int((dy + 1) * sy), int(dy * sy) + 1)
            r = g = b = a = n = 0
            for y in range(y0, min(y1, h)):
                for x in range(x0, min(x1, w)):
                    pr, pg, pb, pa = pixels[y * w + x]
                    pa = 255 if pa >= 128 else 0
                    r += pr * pa
                    g += pg * pa
                    b += pb * pa
                    a += pa
                    n += 1
            if a == 0:
                out.append((0, 0, 0, 0))
            else:
                out.append((r // a, g // a, b // a, 255))
    return out


def median_cut(pixels, max_colors=255):
    colors = {}
    for p in pixels:
        colors[p] = colors.get(p, 0) + 1
    unique = list(colors.keys())
    if len(unique) <= max_colors:
        return unique
    boxes = [unique]
    while len(boxes) < max_colors:
        boxes.sort(key=lambda bx: len(bx))
        box = None
        for cand in reversed(boxes):
            if len(cand) > 1:
                box = cand
                break
        if box is None:
            break
        ranges = [(max(c[i] for c in box) - min(c[i] for c in box), i) for i in range(3)]
        ch = max(ranges)[1]
        box.sort(key=lambda c: c[ch])
        mid = len(box) // 2
        boxes.remove(box)
        boxes.append(box[:mid])
        boxes.append(box[mid:])
    return [max(b, key=lambda c: colors[c]) for b in boxes]


def nearest_palette(pal, px):
    best, bestd = 0, 1 << 30
    for i, c in enumerate(pal):
        d = (c[0] - px[0]) ** 2 + (c[1] - px[1]) ** 2 + (c[2] - px[2]) ** 2
        if d < bestd:
            best, bestd = i, d
    return best


def write_bmp(path, img, pal):
    pixel_data = bytearray()
    for y in range(31, -1, -1):
        for x in range(32):
            r, g, b, a = img[y * 32 + x]
            if a == 0:
                pixel_data.append(0)
            else:
                pixel_data.append(nearest_palette(pal, (r, g, b)) + 1)
    palette = b'\x00\x00\x00\x00'
    for c in pal:
        palette += bytes((c[2], c[1], c[0], 0))
    palette += bytes(4 * (256 - 1 - len(pal)))
    offset = 14 + 40 + 4 * 256
    size = offset + len(pixel_data)
    fh = struct.pack('<2sIHHI', b'BM', size, 0, 0, offset)
    ih = struct.pack('<IiiHHIIiiII', 40, 32, 32, 1, 8, 0, len(pixel_data), 2835, 2835, 256, 0)
    open(path, 'wb').write(fh + ih + palette + bytes(pixel_data))


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else 'input.png'
    dst = sys.argv[2] if len(sys.argv) > 2 else 'icon.bmp'
    w, h, pixels = read_png(src)
    img = downscale(w, h, pixels) if (w != 32 or h != 32) else pixels
    opaque = [(r, g, b) for r, g, b, a in img if a]
    pal = median_cut(opaque)
    write_bmp(dst, img, pal)
    for y in range(0, 32, 2):
        line = ''
        for x in range(32):
            a = img[y * 32 + x][3]
            line += '#' if a else '.'
        print(line)
    print(f'{dst}: 32x32 8bpp, {len(pal)} colors')


if __name__ == '__main__':
    main()
