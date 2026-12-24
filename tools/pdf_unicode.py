# Writes runtime/pdf_unicode.h, what Unicode says about letters. Needed only when these tables must change:
#   python tools/pdf_unicode.py > runtime/pdf_unicode.h
import sys, unicodedata as u
sys.stdout.reconfigure(newline="\n")
CLASSES = "L R AL EN ES ET AN CS NSM BN B S WS ON LRE LRO RLE RLO PDF LRI RLI FSI PDI".split()

def bidi(c):
    if 0x898 <= c <= 0x89F or 0x8CA <= c <= 0x8D2: return "NSM"  # newer than some versions of Python
    k = u.bidirectional(chr(c))
    if k: return k
    if 0x600 <= c < 0x7C0 or 0x860 <= c < 0x900 or 0xFB50 <= c < 0xFDD0 or 0xFDF0 <= c < 0xFE00 or 0xFE70 <= c < 0xFF00 or 0x1EE00 <= c < 0x1EF00: return "AL"
    if 0x590 <= c < 0x900 or 0xFB1D <= c < 0xFB50 or 0x10800 <= c < 0x11000 or 0x1E800 <= c < 0x1F000: return "R"
    if 0x20A0 <= c < 0x20D0: return "ET"
    return "L"

def rows(name, kind, items, per, note):
    print(f"\n// {note}\nstatic const {kind} {name}[] = {{")
    for i in range(0, len(items), per): print("  " + ", ".join(items[i:i + per]) + ",")
    print("};")

print("// Made by tools/pdf_unicode.py from the data of Unicode. Do not change it by hand.")
print("#ifndef AN_PDF_UNICODE_H\n#define AN_PDF_UNICODE_H\n#include <stdint.h>\n")
print("enum { " + ", ".join("AN_BIDI_" + c for c in CLASSES) + " };")
out, last = [], None
for c in range(0x110000):
    k = "L" if 0xD800 <= c < 0xE000 else bidi(c)
    if k != last: out.append(hex(c << 5 | CLASSES.index(k)))
    last = k
rows("an_uni_bidi", "uint32_t", out, 20, "Where each class of the bidi rules (UAX 9) begins: letter << 5 | class.")
out, last = [], 0
for c in range(0x3100):
    k = u.combining(chr(c))
    if k != last: out.append(hex(c << 8 | k))
    last = k
rows("an_uni_order", "uint32_t", out, 20, "Where each class of marks begins: letter << 8 | class. The class says in which order marks stand.")
out = []
for c in range(0x3100):
    d = u.decomposition(chr(c)).split()
    if len(d) == 2 and d[0][0] != "<" and u.normalize("NFC", chr(int(d[0], 16)) + chr(int(d[1], 16))) == chr(c): out.append((int(d[0], 16), int(d[1], 16), c))
rows("an_uni_pairs", "uint16_t", [f"{a},{b},{c}" for a, b, c in sorted(out)], 12, "A letter and a mark that are one letter together, sorted.")
forms = {}
for c in list(range(0xFB50, 0xFC00)) + list(range(0xFE80, 0xFEF5)):
    d = u.decomposition(chr(c)).split()
    if len(d) == 2: forms.setdefault(int(d[1], 16), {})[d[0]] = c
rows("an_uni_forms", "uint16_t", [",".join(str(x) for x in (k, *(f.get(n, 0) for n in ("<isolated>", "<final>", "<initial>", "<medial>")))) for k, f in sorted(forms.items())], 8,
     "Arabic letters with their ready forms: letter, alone, at the end, at the start, in the middle.")
print("#endif")
