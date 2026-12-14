#!/usr/bin/env python3
"""Makes a Silver Dawn character file (.sdchar) from a rigged figure (.glb,
a Mixamo skeleton, as Tripo and Mixamo make them) and Mixamo animations
(.glb, converted from Mixamo's .fbx "without skin", e.g. with
`assimp export Walking.fbx Walking.glb -f glb2`).

The animations are carried over to the figure here, once (each bone turned
as Mixamo's bone turns from its T-pose, arms and legs pointing as Mixamo's
do), and kept as each frame's skinning matrices, 30 a second; the program
then only blends them and skins the figure (app/character_model.h).

Everything is the player's: the figures and animations they made or
fetched, on their computer. Nothing of it belongs in the repository.

  make_character.py figure.glb out.sdchar --tpose T-Pose.glb \\
      --clip idle=Idle.glb --clip walk=Walking.glb --clip run=Running.glb
"""
import argparse, io, os, struct, sys
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gltf_retarget import Glb, Clip, pose_matrices
import gltf_retarget

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('figure'); ap.add_argument('out')
    ap.add_argument('--tpose', required=True)
    ap.add_argument('--clip', action='append', default=[], help='name=file.glb')
    ap.add_argument('--texture', type=int, default=1024, help='the colour picture\'s size')
    ap.add_argument('--fps', type=float, default=30)
    ap.add_argument('--scarf', action='store_true', help='a yellow scarf, knotted at --scarf-top, with physics')
    ap.add_argument('--scarf-top', type=float, default=0.80, help='the knot\'s height, in the figure\'s units')
    a = ap.parse_args()
    g = Glb(a.figure); j = g.j
    p = j['meshes'][0]['primitives'][0]
    P = g.acc(p['attributes']['POSITION']).astype(np.float32)
    N = g.acc(p['attributes']['NORMAL']).astype(np.float32)
    UV = g.acc(p['attributes']['TEXCOORD_0']).astype(np.float32)
    J = g.acc(p['attributes']['JOINTS_0']).astype(np.uint16)
    W = g.acc(p['attributes']['WEIGHTS_0']).astype(np.float32)
    I = g.acc(p['indices']).astype(np.uint32).ravel()
    mat = j['materials'][p['material']]
    tex = j['textures'][mat['pbrMetallicRoughness']['baseColorTexture']['index']]['source']
    img = g.image(tex).convert('RGBA').resize((a.texture, a.texture), Image.LANCZOS)
    skin = j['skins'][0]; joints = skin['joints']
    gltf_retarget.REST = Clip(a.tpose)
    clips = []
    for spec in a.clip:
        name, path = spec.split('=', 1)
        c = Clip(path); n = max(1, int(round(c.length * a.fps)))
        frames = np.array([pose_matrices(g, c, k / a.fps)[:, :3, :] for k in range(n)], np.float32)  # n x J x 3 x 4
        clips.append((name, a.fps, frames))
        print(f'{name}: {n} frames, {c.length:.2f} s')
    # Its height, and which way it faces (the way from its right arm to its
    # left, crossed with up).
    names = [j['nodes'][n]['name'].split(':')[-1] for n in joints]
    bind = np.linalg.inv(g.acc(skin['inverseBindMatrices']).reshape(-1, 4, 4).transpose(0, 2, 1))
    left = bind[names.index('LeftArm')][:3, 3] - bind[names.index('RightArm')][:3, 3]
    up = np.array([0, 1, 0], np.float32); fwd = np.cross(left, up); fwd /= np.linalg.norm(fwd)
    height = float(P[:, 1].max() - P[:, 1].min())
    with open(a.out + '.part', 'wb') as f:
        f.write(b'SDCH'); f.write(struct.pack('<6I', 1, len(P), len(I), len(joints), len(clips), a.texture))
        f.write(struct.pack('<4f', height, *fwd))
        for arr in (P, N, UV): f.write(arr.tobytes())
        f.write(J.tobytes()); f.write(W.tobytes()); f.write(I.tobytes())
        f.write(np.asarray(img, np.uint8).tobytes())
        for name, fps, frames in clips:
            nb = name.encode(); f.write(struct.pack('<B', len(nb))); f.write(nb)
            f.write(struct.pack('<If', len(frames), fps)); f.write(frames.tobytes())
        if a.scarf:
            write_scarf(f, P, UV, I, np.asarray(g.image(tex).convert('RGB'), np.float32) / 255, names, bind, a.scarf_top)
    os.replace(a.out + '.part', a.out)
    print('written', a.out, os.path.getsize(a.out) // 1024, 'KB')

def write_scarf(f, P, UV, I, T, names, bind, top):
    """The scarf: the yellow cloth that hangs from the knot (what of the
    yellow is joined to it, not buckles of the same colour), how far each
    point hangs (0 at the knot, 1 at the ends), points at one place (seams)
    and each point's neighbours, and the spine's ends the cloth stays
    outside of."""
    th, tw = T.shape[:2]
    col = T[np.clip((UV[:, 1] % 1) * th, 0, th - 1).astype(int), np.clip((UV[:, 0] % 1) * tw, 0, tw - 1).astype(int)]
    scarf = (col[:, 0] > 0.65) & (col[:, 1] > 0.45) & (col[:, 2] < 0.35) & (P[:, 1] < top)
    tri = I.reshape(-1, 3)
    edges = set()
    for a, b, c in tri:
        for u, v in ((a, b), (b, c), (c, a)):
            if scarf[u] and scarf[v]: edges.add((min(u, v), max(u, v)))
    key = np.round(P / 1e-4).astype(np.int64); _, group = np.unique(key, axis=0, return_inverse=True); group = group.ravel()
    adj = {}
    for u, v in edges: adj.setdefault(u, []).append(v); adj.setdefault(v, []).append(u)
    members = {}
    for v in np.nonzero(scarf)[0]: members.setdefault(group[v], []).append(v)
    seen = set(np.nonzero(scarf & (P[:, 1] > top - 0.06))[0]); todo = list(seen)
    while todo:
        v = todo.pop()
        for w in adj.get(v, []) + members.get(group[v], []):
            if w not in seen: seen.add(w); todo.append(w)
    keep = np.zeros(len(P), bool); keep[list(seen)] = True; scarf &= keep
    hang = (np.clip((top - P[:, 1]) / 0.35, 0, 1) * scarf).astype(np.float32)
    nbr = [[] for _ in range(len(P))]
    for u, v in edges:
        if scarf[u] and scarf[v]: nbr[u].append(v); nbr[v].append(u)
    starts = np.zeros(len(P) + 1, np.uint32); starts[1:] = np.cumsum([len(n) for n in nbr])
    flat = np.array([w for n in nbr for w in n], np.uint32)
    f.write(b'SCRF'); f.write(hang.tobytes()); f.write(group.astype(np.uint32).tobytes())
    f.write(starts.tobytes()); f.write(struct.pack('<I', len(flat))); f.write(flat.tobytes())
    spine, neck = names.index('Spine'), names.index('Neck')
    f.write(struct.pack('<2I', spine, neck)); f.write(bind[spine][:3, 3].astype(np.float32).tobytes()); f.write(bind[neck][:3, 3].astype(np.float32).tobytes())
    print('scarf:', int(scarf.sum()), 'points')

if __name__ == '__main__':
    main()
