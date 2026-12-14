# Rebuilds the main menu logo of Building Panic DX from assets/logo_dx_source.png
# (any size close to 3.5:1, black background) into the two files embedded in the exe:
#  - src/logo_dx.bin  : 8-bit version for the game's BMP_TITLE image (560 x 160, same 33 colours
#                       as the original logo, black = transparent, bottom-up rows); its edges are
#                       pulled in by one pixel, the smooth version below covers them;
#  - src/logo_dx.rgba : smooth version (RGBA, top-down rows) drawn by src/interface.c over the
#                       image, with soft edges blended into the menu background.
# The original palette is read from BMP_TITLE inside original/BPANIC.EXE.
# Usage (from the repository root): python3 tools/logo_dx.py
import struct, io, numpy as np, cv2
from PIL import Image

def ressource(exe, nom):
    d = open(exe, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3C)[0]
    n = struct.unpack_from('<H', d, pe + 6)[0]
    o = pe + 0x18 + struct.unpack_from('<H', d, pe + 0x14)[0]
    secs = [struct.unpack_from('<8sIIII', d, o + 40 * i) for i in range(n)]
    def off(rva):
        for _, vs, va, rs, ro in secs:
            if va <= rva < va + max(vs, rs): return ro + rva - va
    base = off(struct.unpack_from('<I', d, pe + 0x18 + 0x60 + 8 * 2)[0])
    def ent(p):
        nn, ni = struct.unpack_from('<HH', d, p + 12)
        return [struct.unpack_from('<II', d, p + 16 + 8 * i) for i in range(nn + ni)]
    def nom_(x):
        if not x & 0x80000000: return x
        p = base + (x & 0x7FFFFFFF); l = struct.unpack_from('<H', d, p)[0]
        return d[p + 2:p + 2 + 2 * l].decode('utf-16le')
    for _, to in ent(base):
        for n2, no in ent(base + (to & 0x7FFFFFFF)):
            if nom_(n2) == nom:
                for _, lo in ent(base + (no & 0x7FFFFFFF)):
                    rva, sz = struct.unpack_from('<II', d, base + lo)
                    return d[off(rva):off(rva) + sz]

dib = ressource('original/BPANIC.EXE', 'BMP_TITLE')
orig = Image.open(io.BytesIO(b'BM' + struct.pack('<IHHI', 14 + len(dib), 0, 0, 14 + 40 + 1024) + dib))
pal = np.array(orig.getpalette()[:768]).reshape(256, 3)
utiles = sorted(set(np.array(orig).flatten().tolist()))
noir = [i for i in utiles if tuple(pal[i]) == (0, 0, 0)][0]
coul = [i for i in utiles if i != noir]

src = np.array(Image.open('assets/logo_dx_source.png').convert('RGB')).astype(np.float32)
W, H = 560, 160
fg = np.clip((src.max(2) - 25) / 50, 0, 1)                       # opacity (black background -> 0)
a = cv2.resize(fg, (W, H), interpolation=cv2.INTER_AREA)
rgb = np.clip(cv2.resize(src * fg[..., None], (W, H), interpolation=cv2.INTER_AREA) / np.maximum(a, 1e-3)[..., None], 0, 255)
open('src/logo_dx.rgba', 'wb').write(np.dstack([rgb, a * 255]).round().clip(0, 255).astype(np.uint8).tobytes())
plein = cv2.erode((a > 0.98).astype(np.uint8), np.ones((3, 3), np.uint8)) > 0
d = ((rgb[:, :, None, :] - pal[coul][None, None].astype(np.float32)) ** 2 * np.array([0.3, 0.59, 0.11])).sum(3)
ind = np.array(coul)[d.argmin(2)]; ind[~plein] = noir
open('src/logo_dx.bin', 'wb').write(ind.astype(np.uint8)[::-1].tobytes())
print('src/logo_dx.bin and src/logo_dx.rgba written')
