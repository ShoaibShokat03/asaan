# Makes the small font of tests/run/pdf-font.an as base64: boxes in place of letters, so that no real font is copied.
# It has A, space, the four forms of the Arabic beh as old presentation forms, and teh with no forms at all.
import base64, struct
glyphs = [0, 0x20, 0x41, 0xFE8F, 0xFE90, 0xFE91, 0xFE92, 0x62A]
maps = sorted([(c, i) for i, c in enumerate(glyphs) if c] + [(0x628, 3)])
u16 = lambda *v: struct.pack('>%dH' % len(v), *[x & 0xFFFF for x in v])
def box(high): return u16(1, 100, 0, 500, high, 3, 0) + bytes([1] * 4) + u16(100, 400, 0, -400, 0, 0, high, 0)
glyf, loca = b'', [0]
for i, c in enumerate(glyphs):
    if c != 0x20: g = box(300 + 50 * i); glyf += g + b'\0' * (-len(g) % 4)
    loca.append(len(glyf) // 2)
n = len(maps) + 1
ends, starts = [c for c, _ in maps] + [0xFFFF], [c for c, _ in maps] + [0xFFFF]
deltas = [g - c for c, g in maps] + [1]
sub = u16(n * 2, 0, 0, 0, *ends, 0, *starts, *deltas, *[0] * n)
sub = u16(4, 6 + len(sub), 0) + sub
tables = {
    b'cmap': u16(0, 1, 3, 1, 0, 12) + sub, b'glyf': glyf,
    b'head': u16(1, 0, 1, 0, 0, 0, 0x5F0F, 0x3CF5, 0, 1000) + b'\0' * 16 + u16(0, 0, 600, 800, 0, 8, 2, 0, 0),
    b'hhea': u16(1, 0, 800, -200, 0, 600, *[0] * 11, len(glyphs)), b'hmtx': u16(600, 100) * len(glyphs),
    b'loca': u16(*loca), b'maxp': u16(1, 0, len(glyphs), 4, 1, 0, 0, 1) + u16(*[0] * 8)}
out, at, body = struct.pack('>IHHHH', 0x10000, len(tables), 64, 2, 48), 12 + 16 * len(tables), b''
for k, t in sorted(tables.items()):
    t += b'\0' * (-len(t) % 4)
    out += k + struct.pack('>III', sum(struct.unpack('>%dI' % (len(t) // 4), t)) & 0xFFFFFFFF, at + len(body), len(t)); body += t
print(base64.b64encode(out + body).decode())
