# glTF reading and Mixamo retargeting for make_character.py (see there).
import json, struct, io
import numpy as np
from PIL import Image
CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}
class Glb:
    def __init__(self, path):
        d = open(path, 'rb').read()
        jl = struct.unpack_from('<I', d, 12)[0]; self.j = json.loads(d[20:20 + jl])
        bl = struct.unpack_from('<I', d, 20 + jl)[0]; self.bin = d[28 + jl:28 + jl + bl]
    def view(self, i):
        v = self.j['bufferViews'][i]; o = v.get('byteOffset', 0); return self.bin[o:o + v['byteLength']], v.get('byteStride')
    def acc(self, i):
        a = self.j['accessors'][i]; raw, stride = self.view(a['bufferView'])
        n = NC[a['type']]; t = CT[a['componentType']]; off = a.get('byteOffset', 0)
        isz = np.dtype(t).itemsize * n
        if stride and stride != isz:
            arr = np.frombuffer(raw, np.uint8)[off:].copy()
            rows = [np.frombuffer(arr[k * stride:k * stride + isz].tobytes(), t) for k in range(a['count'])]
            out = np.array(rows)
        else:
            out = np.frombuffer(raw, t, count=a['count'] * n, offset=off).reshape(a['count'], n)
        if a.get('normalized'): out = out.astype(np.float32) / np.iinfo(t).max
        return out
    def image(self, i):
        im = self.j['images'][i]; raw, _ = self.view(im['bufferView']); return Image.open(io.BytesIO(raw)).convert('RGB')
def quat_to_m(q):
    x, y, z, w = q; n = x*x + y*y + z*z + w*w; s = 2 / n if n else 0
    return np.array([[1 - s*(y*y + z*z), s*(x*y - z*w), s*(x*z + y*w)],
                     [s*(x*y + z*w), 1 - s*(x*x + z*z), s*(y*z - x*w)],
                     [s*(x*z - y*w), s*(y*z + x*w), 1 - s*(x*x + y*y)]])
def trs(node):
    M = np.eye(4)
    if 'matrix' in node: return np.array(node['matrix']).reshape(4, 4).T
    R = quat_to_m(node.get('rotation', [0, 0, 0, 1])); S = np.diag(node.get('scale', [1, 1, 1]))
    M[:3, :3] = R @ S; M[:3, 3] = node.get('translation', [0, 0, 0]); return M

class Skeleton:
    def __init__(self, g):
        self.g = g; j = g.j; self.nodes = j['nodes']
        self.parent = {}
        for i, n in enumerate(self.nodes):
            for c in n.get('children', []): self.parent[c] = i
        self.by_name = {n.get('name', '').split(':')[-1]: i for i, n in enumerate(self.nodes)}
        self.rest_local = [trs(n) for n in self.nodes]
    def globals(self, local):
        G = [None] * len(self.nodes)
        def go(i):
            if G[i] is None: G[i] = (go(self.parent[i]) if i in self.parent else np.eye(4)) @ local[i]
            return G[i]
        for i in range(len(self.nodes)): go(i)
        return G

class Clip:
    def __init__(self, path):
        self.g = Glb(path); self.sk = Skeleton(self.g); a = self.g.j['animations'][0]
        self.ch = []
        for c in a['channels']:
            s = a['samplers'][c['sampler']]
            self.ch.append((c['target']['node'], c['target']['path'], self.g.acc(s['input'])[:, 0], self.g.acc(s['output'])))
        self.length = max(c[2].max() for c in self.ch)
    def local_at(self, t):
        local = [m.copy() for m in self.sk.rest_local]
        parts = {}
        for node, path, times, vals in self.ch:
            k = np.searchsorted(times, t % self.length if self.length else 0)
            k0 = max(0, min(len(times) - 1, k - 1)); k1 = min(len(times) - 1, k0 + 1)
            f = 0 if times[k1] == times[k0] else ((t % self.length) - times[k0]) / (times[k1] - times[k0]); f = min(max(f, 0), 1)
            v = vals[k0] * (1 - f) + vals[k1] * f
            if path == 'rotation': v = v / np.linalg.norm(v)
            parts.setdefault(node, {})[path] = v
        for node, p in parts.items():
            # Assimp splits an FBX bone into helper nodes (its translation,
            # pre-rotation) above it, but its keys hold the bone's whole
            # transform: the helpers are then left out.
            h = self.sk.parent.get(node)
            while h is not None and '$AssimpFbx$' in self.sk.nodes[h].get('name', ''):
                local[h] = np.eye(4); h = self.sk.parent.get(h)
            n = dict(self.sk.nodes[node]); n.pop('matrix', None)
            if 'rotation' in p: n['rotation'] = list(p['rotation'])
            if 'translation' in p: n['translation'] = list(p['translation'])
            if 'scale' in p: n['scale'] = list(p['scale'])
            local[node] = trs(n)
        return local

REST = None
MIRROR = False
AIM = True
def pose_matrices(char, clip, t, rest_clip='/tmp/anim/TPose.glb'):
    """Skinning matrices at time t: each bone turned in the world as the
    clip's bone turns from Mixamo's T-pose (rest_clip), from the
    character's own T-pose (its bind pose)."""
    global REST
    if REST is None: REST = Clip(rest_clip)
    j = char.j; skin = j['skins'][0]; joints = skin['joints']
    IBM = char.acc(skin['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1)
    bind = np.linalg.inv(IBM)
    csk = Skeleton(char)
    def unscaled(R): return R / (np.cbrt(abs(np.linalg.det(R))) or 1.0)
    now = clip.sk.globals(clip.local_at(t)); rest = REST.sk.globals(REST.local_at(0))
    def rot(sk, G, name):
        i = sk.by_name.get(name); return None if i is None else unscaled(G[i][:3, :3])
    # The clip's armature (the Hips' first real parent), turned to the character's world.
    hp = clip.sk.parent.get(clip.sk.by_name['Hips'])
    while hp is not None and '$AssimpFbx$' in clip.sk.nodes[hp].get('name', ''): hp = clip.sk.parent.get(hp)
    # The clip's world turned onto the character's, by their T-poses: the
    # way across (left leg from right) and the way up (head from hips).
    def frame(across, up):
        x = across / np.linalg.norm(across); y = up - x * (up @ x); y /= np.linalg.norm(y); z = np.cross(x, y)
        return np.stack([x, y, z], 1)
    def at(sk, G, name): return G[sk.by_name[name]][:3, 3]
    Fs = frame(at(REST.sk, rest, 'LeftArm') - at(REST.sk, rest, 'RightArm'), at(REST.sk, rest, 'Head') - at(REST.sk, rest, 'Hips'))
    bi = {char.j['nodes'][n]['name'].split(':')[-1]: k for k, n in enumerate(joints)}
    L, Rn_ = ('RightArm', 'LeftArm') if MIRROR else ('LeftArm', 'RightArm')
    Fc = frame(bind[bi[L]][:3, 3] - bind[bi[Rn_]][:3, 3], bind[bi['Head']][:3, 3] - bind[bi['Hips']][:3, 3])
    C = Fc @ Fs.T        # Clip world to character world.
    A = C.T
    names = [char.j['nodes'][n]['name'].split(':')[-1] for n in joints]
    if MIRROR: names = [n.replace('Left', '#').replace('Right', 'Left').replace('#', 'Right') for n in names]
    jparent = {}
    for k, n in enumerate(joints):
        p = csk.parent.get(n)
        while p is not None and p not in joints: p = csk.parent.get(p)
        if p is not None: jparent[k] = joints.index(p)
    G = [None] * len(joints)
    def go(k):
        if G[k] is not None: return G[k]
        Rn, Rr = rot(clip.sk, now, names[k]), rot(REST.sk, rest, names[k])
        D = A.T @ (Rn @ Rr.T) @ A if Rn is not None and Rr is not None else (G[jparent[k]][:3, :3] @ bind[jparent[k]][:3, :3].T if k in jparent else np.eye(3))
        # Legs and arms point where the clip's do (not only turn as much):
        # the character's own stance in its T-pose (legs apart, knees in)
        # is not carried into every step.
        base = names[k]
        if AIM and any(base.endswith(x) for x in ('UpLeg', 'Leg', 'Arm', 'ForeArm')) and k in jparent and Rn is not None:
            kids = [c for c, pa in jparent.items() if pa == k]
            ci = clip.sk.by_name.get(names[kids[0]]) if kids else None
            if kids and ci is not None:
                si = clip.sk.by_name[base]
                want = A.T @ (now[ci][:3, 3] - now[si][:3, 3]); want /= np.linalg.norm(want) + 1e-9
                have = D @ (bind[kids[0]][:3, 3] - bind[k][:3, 3]); have /= np.linalg.norm(have) + 1e-9
                axis = np.cross(have, want); sn = np.linalg.norm(axis); cs = have @ want
                if sn > 1e-6:
                    axis /= sn; ang = np.arctan2(sn, cs)
                    K = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
                    D = (np.eye(3) + np.sin(ang) * K + (1 - np.cos(ang)) * K @ K) @ D
        M = np.eye(4); M[:3, :3] = D @ bind[k][:3, :3]
        if k in jparent:
            P = go(jparent[k]); Pb = bind[jparent[k]]
            M[:3, 3] = (P[:3, :3] @ Pb[:3, :3].T) @ (bind[k][:3, 3] - Pb[:3, 3]) + P[:3, 3]
        else:
            M[:3, 3] = bind[k][:3, 3]
            i_n, i_r = clip.sk.by_name.get('Hips'), REST.sk.by_name.get('Hips')
            up = Fs[:, 1]; yn = now[i_n][:3, 3] @ up; yr = rest[i_r][:3, 3] @ up
            if yr: M[1, 3] += (yn - yr) * bind[k][1, 3] / yr
        G[k] = M; return M
    return np.array([go(k) @ IBM[k] for k in range(len(joints))])

def skinned(char, mats):
    p = char.j['meshes'][0]['primitives'][0]
    P = char.acc(p['attributes']['POSITION']).astype(np.float64); N = char.acc(p['attributes']['NORMAL']).astype(np.float64)
    J = char.acc(p['attributes']['JOINTS_0']).astype(int); W = char.acc(p['attributes']['WEIGHTS_0']).astype(np.float64)
    M = np.einsum('vk,vkij->vij', W, mats[J])
    return np.einsum('vij,vj->vi', M[:, :3, :3], P) + M[:, :3, 3], np.einsum('vij,vj->vi', M[:, :3, :3], N)
