"""Gen 2: a quick picture of an Armored Core 2 stage as acr-import exports it
(<import>/gen2/ac2/stages/<id>/: visual*.obj, sky.obj, texture-NN.png), seen
from start 1 a little behind and above the AC. A software renderer (numpy +
Pillow), textured and in the export's vertex colours, for checking an export
without the game.

    python stage_view.py <import>/gen2/ac2/stages/150 out.png
"""
import sys, os, re, math, glob
import numpy as np
from PIL import Image
def load_mtl(p):
    m = {}; cur = None
    if not os.path.exists(p): return m
    for l in open(p):
        t = l.split()
        if not t: continue
        if t[0] == 'newmtl': cur = t[1]; m[cur] = {}
        elif t[0] == 'map_Kd': m[cur]['tex'] = t[1]
        elif t[0] == 'Kd': m[cur]['kd'] = tuple(float(x) for x in t[1:4])
    return m
def load_obj(p):
    V=[]; C=[]; T=[]; F=[]; mat=None
    for l in open(p):
        if l.startswith('v '):
            t = l.split(); V.append([float(x) for x in t[1:4]]); C.append([float(x) for x in t[4:7]] if len(t) >= 7 else [0.5,0.5,0.5])
        elif l.startswith('vt '):
            t = l.split(); T.append([float(t[1]), float(t[2])])
        elif l.startswith('usemtl'): mat = l.split()[1]
        elif l.startswith('f '):
            idx = [x.split('/') for x in l.split()[1:]]
            F.append(([int(a[0])-1 for a in idx], [int(a[1])-1 if len(a) > 1 and a[1] else -1 for a in idx], mat))
    return np.array(V), np.array(C), np.array(T) if T else np.zeros((1,2)), F
def render(d, eye, yaw, out, W=640, H=400, fov=50, pitch=-8, sky=True):
    texc = {}
    def tex(name):
        if name not in texc:
            texc[name] = np.asarray(Image.open(os.path.join(d, name)).convert('RGBA'), np.float32)
        return texc[name]
    img = np.zeros((H, W, 3), np.float32); img[:] = (40, 50, 70); zb = np.full((H, W), 1e30)
    cy, sy = math.cos(yaw), math.sin(yaw); cp, sp = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    f = (H/2) / math.tan(math.radians(fov/2))
    files = (['sky.obj'] if sky and os.path.exists(os.path.join(d,'sky.obj')) else []) + sorted(glob.glob(os.path.join(d,'visual*.obj')))
    for fn in files:
        fn = os.path.basename(fn)
        isky = fn == 'sky.obj'
        V, C, T, F = load_obj(os.path.join(d, fn)); M = load_mtl(os.path.join(d, fn.replace('.obj','.mtl')))
        P = V - (0 if isky else np.array(eye))
        # camera: forward = (sin yaw, 0, cos yaw)
        x = P[:,0]*cy - P[:,2]*sy; z = P[:,0]*sy + P[:,2]*cy; y = P[:,1]
        y2 = y*cp - z*sp; z2 = y*sp + z*cp
        for vi, ti, mat in F:
            if len(vi) != 3: continue
            zz = z2[vi]
            if (zz < 30).any(): continue
            sx = W/2 + f * x[vi] / zz; syy = H/2 - f * y2[vi] / zz
            x0, x1 = int(max(0, sx.min())), int(min(W-1, sx.max())) + 1
            y0, y1 = int(max(0, syy.min())), int(min(H-1, syy.max())) + 1
            if x0 >= x1 or y0 >= y1 or (x1-x0)*(y1-y0) > W*H: continue
            gx, gy = np.meshgrid(np.arange(x0, x1) + .5, np.arange(y0, y1) + .5)
            dd = (syy[1]-syy[2])*(sx[0]-sx[2]) + (sx[2]-sx[1])*(syy[0]-syy[2])
            if abs(dd) < 1e-9: continue
            w0 = ((syy[1]-syy[2])*(gx-sx[2]) + (sx[2]-sx[1])*(gy-syy[2]))/dd
            w1 = ((syy[2]-syy[0])*(gx-sx[2]) + (sx[0]-sx[2])*(gy-syy[2]))/dd
            w2 = 1-w0-w1
            m = (w0>=0)&(w1>=0)&(w2>=0)
            if not m.any(): continue
            iz = w0/zz[0] + w1/zz[1] + w2/zz[2]; depth = 1/iz
            if isky: depth = depth*0 + 1e29
            sub = zb[y0:y1, x0:x1]; m &= depth < sub
            col = (w0[...,None]*C[vi[0]] + w1[...,None]*C[vi[1]] + w2[...,None]*C[vi[2]]) * 255 / 128
            mm = M.get(mat, {})
            if 'tex' in mm and ti[0] >= 0:
                im = tex(mm['tex']); h, w = im.shape[:2]
                uvw = [T[ti[k]]/zz[k] for k in range(3)]
                u = (w0*uvw[0][0] + w1*uvw[1][0] + w2*uvw[2][0])/iz; v = (w0*uvw[0][1] + w1*uvw[1][1] + w2*uvw[2][1])/iz
                texel = im[((1-v)*h).astype(int) % h, (u*w).astype(int) % w]
                m &= texel[...,3] > 128
                c = texel[...,:3] * col
            else:
                c = np.array(mm.get('kd', (0.5,0.5,0.5)))*255*col
            img[y0:y1, x0:x1][m] = np.clip(c,0,255)[m]; sub[m] = depth[m]
    Image.fromarray(img.astype(np.uint8)).save(out)
if __name__ == '__main__':
    d = sys.argv[1]
    toml = open(os.path.join(d,'stage.toml')).read()
    s1 = [int(x) for x in re.search(r'start_1 = \[([^\]]*)\]', toml).group(1).split(',')]
    # file x/facing -> OBJ space: OBJ x = file x; y up = -y; z = z. facing f faces (sin f, cos f) in file x.
    eye = [s1[0], -s1[1] + 250, s1[2]]
    yaw = s1[3] * 2*math.pi/4096
    # move back behind the AC a bit
    eye[0] -= math.sin(yaw)*600; eye[2] -= math.cos(yaw)*600
    render(d, eye, yaw, sys.argv[2])
