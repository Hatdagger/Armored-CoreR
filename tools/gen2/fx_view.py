"""Preview AC2's weapon effects as acr-import exported them (gen2/ac2/fx/fx.txt).

Usage:
  python3 fx_view.py <import>/gen2/ac2/fx 150 151 57 [--frames 8] [--out fx.png] [--side]

Draws each effect id over its life, one row per effect, on a black ground with
a white bar one AC2 AC tall (10.16 units) for scale. The view looks along -x
(the effect's forward, +z, to the right) or, with --front, along -z. Additive
effects add, the others blend by alpha. Same rules as the game's
src/platform/sdl3/fx_gen2.c (curves, flipbook frames, colour 128 = 1.0), so
it is a quick check of the reading in docs/research/gen2-effects.md.
"""
import sys, os, math
import numpy as np
from PIL import Image

AC = 10.16


def load(folder):
    models, fx = {}, {}
    cur = None
    for line in open(os.path.join(folder, 'fx.txt')):
        w = line.split()
        if not w or w[0] == '#':
            continue
        if w[0] == 'model':
            cur = models.setdefault(int(w[1]), [])
        elif w[0] == 't':
            tex = int(w[1]); v = list(map(float, w[2:]))
            cur.append((tex, [v[i * 9:(i + 1) * 9] for i in range(3)]))
        elif w[0] == 'fx':
            n = list(map(float, w[1:]))
            r = dict(id=int(n[0]), type=int(n[1]), draw=int(n[3]), life=int(n[4]), step=int(n[5]),
                     model=int(n[6]), count=int(n[7]), sub=int(n[8]), ck=n[11:15],
                     col=[n[15:19], n[19:23], n[23:27]], sk=n[27:30],
                     scl=[n[30:33], n[33:36], n[36:39]], spin=n[39:42])
            fx[r['id']] = r
    return models, fx


def curve(a, k, e, kf, frame, life):
    """AC2's three-key curve (0x194a50): start at frame 0, key at frame kf (0: none), end at life - 1."""
    if life <= 1 or frame <= 0:
        return a
    last = life - 1
    if kf <= 0:
        return a + (e - a) * frame / last          # no key: start to end
    if frame <= kf:
        return a + (k - a) * frame / kf
    if kf >= last:
        return k
    return k + (e - k) * (frame - kf) / (last - kf)


def state(r, frame):
    col = [curve(r['col'][0][c], r['col'][1][c], r['col'][2][c], r['ck'][c], frame, r['life']) / 128 for c in range(4)]
    scl = [curve(r['scl'][0][c], r['scl'][1][c], r['scl'][2][c], r['sk'][c], frame, r['life']) for c in range(3)]
    pic = r['model']
    if r['count'] > 1:
        pic += min(r['count'] - 1, frame * r['count'] // max(1, r['life']))
    return pic, col, scl


def render(folder, ids, frames, front):
    models, fx = load(folder)
    texs = {}
    cell, ppu = 160, 4.0     # pixels a cell, pixels an AC2 unit
    img = np.zeros((cell * len(ids), cell * frames, 3), np.float32)
    for row, i in enumerate(ids):
        r = fx.get(i)
        if not r:
            continue
        life = max(1, r['life'])
        for f in range(frames):
            frame = f * life // frames if life > 1 else 0
            pic, col, scl = state(r, frame)
            ox, oy = f * cell + cell * 0.3, row * cell + cell * 0.7
            for tex, cs in models.get(pic, []):
                if tex not in texs:
                    p = os.path.join(folder, 'tex-%03d.png' % tex)
                    texs[tex] = np.asarray(Image.open(p).convert('RGBA'), np.float32) / 255 if os.path.exists(p) else None
                t = texs[tex]
                pts = []
                for c in cs:
                    x, y, z = c[0] * scl[0], c[1] * scl[1], c[2] * scl[2]
                    sx = (x if front else z) * ppu + ox
                    pts.append((sx, oy - y * ppu, c[3], c[4], np.array(c[5:9]) / 255))
                tri(img, pts, t, col, r['draw'] & 8)
        img[row * cell + int(cell * 0.7) - int(AC * ppu): row * cell + int(cell * 0.7), 4:6] = 1
    return Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8))


def tri(img, p, tex, col, add):
    xs = [q[0] for q in p]; ys = [q[1] for q in p]
    x0, x1 = max(0, int(min(xs))), min(img.shape[1] - 1, int(max(xs)) + 1)
    y0, y1 = max(0, int(min(ys))), min(img.shape[0] - 1, int(max(ys)) + 1)
    if x0 >= x1 or y0 >= y1:
        return
    (ax, ay), (bx, by), (cx, cy) = [(q[0], q[1]) for q in p]
    den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
    if abs(den) < 1e-9:
        return
    gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
    l0 = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / den
    l1 = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / den
    l2 = 1 - l0 - l1
    m = (l0 >= 0) & (l1 >= 0) & (l2 >= 0)
    if not m.any():
        return
    u = l0 * p[0][2] + l1 * p[1][2] + l2 * p[2][2]
    v = l0 * p[0][3] + l1 * p[1][3] + l2 * p[2][3]
    vc = l0[..., None] * p[0][4] + l1[..., None] * p[1][4] + l2[..., None] * p[2][4]
    if tex is not None:
        h, w = tex.shape[:2]
        tx = tex[np.clip((v * h).astype(int), 0, h - 1), np.clip((u * w).astype(int), 0, w - 1)]
    else:
        tx = np.ones(u.shape + (4,), np.float32)
    rgb = tx[..., :3] * vc[..., :3] * np.array(col[:3])
    a = np.clip(tx[..., 3] * vc[..., 3] * col[3], 0, 1)
    dst = img[y0:y1, x0:x1]
    out = dst + rgb * a[..., None] if add else dst * (1 - a[..., None]) + rgb * a[..., None]
    dst[m] = out[m]


if __name__ == '__main__':
    a = sys.argv[1:]
    frames, out, front = 8, 'fx.png', False
    if '--frames' in a: i = a.index('--frames'); frames = int(a[i + 1]); del a[i:i + 2]
    if '--out' in a: i = a.index('--out'); out = a[i + 1]; del a[i:i + 2]
    if '--front' in a: a.remove('--front'); front = True
    render(a[0], [int(x, 0) for x in a[1:]], frames, front).save(out)
    print(out)
