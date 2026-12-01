#!/bin/bash
# tools/bake_v3.sh — Bake V3 multi-strike font + icon bitmaps for PCM Next UI.
#
# Usage:
#   NOTO_SC_TTF=/path/to/NotoSansSC-var.ttf NOTO_KR_TTF=/path/to/NotoSansKR-var.ttf ./tools/bake_v3.sh
#   ./tools/bake_v3.sh [fonts/studio_v3.fnt] [fonts/studio_v3_ko.fnt]
#
# Strikes must match v3_theme.h:
#   FS_FOOT 12 / FS_BODY 16 / FS_TITLE 24 / FS_NUM 40 / FS_BIG 72
set -e
cd "$(dirname "$0")/.."

OUT="${1:-fonts/studio_v3.fnt}"
KO="${2:-${OUT%.fnt}_ko.fnt}"
SC_TTF="${NOTO_SC_TTF:-fonts/NotoSansSC-var.ttf}"
KR_TTF="${NOTO_KR_TTF:-fonts/NotoSansKR-var.ttf}"

[ -f "$SC_TTF" ] || { echo "Missing NotoSansSC TTF: set NOTO_SC_TTF=/path/to/NotoSansSC-var.ttf"; exit 1; }
[ -f "$KR_TTF" ] || { echo "Missing NotoSansKR TTF: set NOTO_KR_TTF=/path/to/NotoSansKR-var.ttf"; exit 1; }

mkdir -p "$(dirname "$OUT")" "$(dirname "$KO")"
FINAL="$OUT"; FINAL_KO="$KO"
OUT="$FINAL.tmp"; KO="$FINAL_KO.tmp"
rm -f "$OUT" "$KO"
trap 'rm -f "$OUT" "$KO"' EXIT

BODY_SIZES="12,16@450,24@450"
python3 tools/bake_font.py \
  --body-font "$SC_TTF" \
  --weight Medium \
  --charset gb2312+big5-1+trad-gb+punct-zh+font-all \
  --sizes "$BODY_SIZES,40:ascii@450,72:digits@450" \
  --bin "$OUT"

python3 tools/bake_icons.py --fnt "$OUT"

python3 tools/bake_font.py --supplement \
  --body-font "$SC_TTF" \
  --alt-font "$KR_TTF:hangul" \
  --weight Medium \
  --sizes "$BODY_SIZES" \
  --bin "$KO"

ls -l "$OUT" "$KO"
python3 - "$OUT" "$KO" <<'PY'
import sys, os, struct, re
m = re.search(r'#define\s+STUDIO_FONT_CAP\s+\(\s*(\d+)\s*\*\s*(\d+)\s*\)', open('ui/sys/font_cap.h', encoding='utf-8').read())
assert m, 'STUDIO_FONT_CAP missing in ui/sys/font_cap.h'
cap = int(m.group(1)) * int(m.group(2))
FKO_ALIGN = 16

def load(path, magic):
    d = open(path, 'rb').read()
    if d[:4] != magic:
        sys.stderr.write("BAD magic %s: %r\n" % (path, d[:4])); sys.exit(1)
    ns = struct.unpack('<I', d[4:8])[0]
    offs = struct.unpack('<%dI' % ns, d[8:8+4*ns])
    bad = [(i, o) for i, o in enumerate(offs) if o % 4]
    if bad:
        sys.stderr.write("Unaligned strike offsets in %s: %s\n" % (path, bad)); sys.exit(1)
    st = {}
    for o in offs:
        assert d[o:o+4] == b'SFNT'
        ng, asc, px = struct.unpack('<III', d[o+4:o+16])
        tab = {}
        for k in range(ng):
            cp, w, h, xo, yo, adv, _p, off = struct.unpack_from('<i6hi', d, o + 20 + 20*k)
            tab[cp] = (w, h, xo, yo, adv, off)
        st[px] = (asc, tab, o + 20 + 20*ng)
    print("OK %s: %d strikes, %s" % (os.path.basename(path), ns, magic.decode()))
    return d, st

base_p, ko_p = sys.argv[1], sys.argv[2]
d, B = load(base_p, b'SFNM')
dk, K = load(ko_p, b'SFNK')
nb, nk = len(d), len(dk)
tot = ((nb + FKO_ALIGN - 1) // FKO_ALIGN) * FKO_ALIGN + nk
print("Base %.2f MB + KO %.2f MB = %.2f MB / Cap %.2f MB" % (nb/1048576.0, nk/1048576.0, tot/1048576.0, cap/1048576.0))
if tot > cap:
    sys.stderr.write("Exceeded STUDIO_FONT_CAP (%d bytes)\n" % cap); sys.exit(1)

need = set()
for ln in open('tools/charsets/trad_of_gb2312.txt', encoding='utf-8'):
    ln = ln.rstrip('\n')
    if ln and not ln.startswith('#'): need.add(ord(ln))
for px in (12, 16, 24):
    assert px in B, f"Missing base strike {px}"
    assert px in K, f"Missing KO strike {px}"
    assert B[px][0] == K[px][0], f"Ascent mismatch at {px}px"
PY

mv -f "$OUT" "$FINAL"
mv -f "$KO" "$FINAL_KO"
trap - EXIT
ls -l "$FINAL" "$FINAL_KO"
