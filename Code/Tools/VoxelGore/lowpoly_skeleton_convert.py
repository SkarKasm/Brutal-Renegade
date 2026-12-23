#!/usr/bin/env python3
"""Convert "Lowpoly Skeleton by 606tom" (RenderHub, Extended Use License) into the
anatomical gore skeleton the voxel gore fits into each character.

    python lowpoly_skeleton_convert.py lowpolyskeleton_rigged.mb lowpoly_skeleton_data.inc

Reads the Maya binary directly (no Maya needed): every bone mesh is solid-voxelised
at kStep model units (~4 mm on a Renegade soldier) and grouped as the runtime fits
them (trunk, skull + jaw, femur, tibia + fibula, foot, humerus, radius + ulna, hand),
with the joint landmarks each group is stretched between. The rig in the file is
posed, so only each bone's own shape is used; the runtime places it.
Writes Code/VoxelGore/gore/lowpoly_skeleton_data.inc. Needs numpy and scipy.

The .inc is the model in distributable form (bone volumes, no mesh or textures) and
is kept out of the public repository (.gitignore); builds without it use the old
rod bones.
"""
import re
import struct
import sys

import numpy as np
from scipy import ndimage

STEP = 0.07   # sample spacing, model units


# ---------------------------------------------------------------- Maya binary (IFF, 64-bit)
GROUPS = {b'FOR8', b'LIS8', b'CAT8', b'PRO8'}


def parse(data, off, end, out):
    while off + 16 <= end:
        tag = data[off:off + 4]
        size = struct.unpack('>Q', data[off + 8:off + 16])[0]
        body = off + 16
        if tag in GROUPS:
            node = (tag, data[body:body + 4], [])
            out.append(node)
            parse(data, body + 4, body + size, node[2])
            off = body + size
        else:
            out.append((tag, None, data[body:body + size]))
            off = body + ((size + 7) & ~7)
    return out


def attrs(node):
    a = {}
    for tag, typ, payload in node[2]:
        if typ is None and tag != b'CREA':
            i = payload.index(b'\0')
            a[payload[:i].decode(errors='replace')] = (tag, payload[i + 1:])
    return a


def crea(node):
    payload = [x for x in node[2] if x[0] == b'CREA'][0][2]
    return payload[1:].split(b'\0')


def read_mesh(payload):
    """Maya polyMesh data: float count + xyz, edge pairs, face edge loops."""
    b = payload[1:]
    w = lambda i: struct.unpack('>I', b[i:i + 4])[0]
    nf = w(0)
    V = np.array(struct.unpack('>%df' % nf, b[4:4 + nf * 4]), dtype=np.float64).reshape(-1, 3)
    o = 4 + nf * 4
    ne = w(o)
    E = np.array(struct.unpack('>%dI' % ne, b[o + 4:o + 4 + ne * 4]), dtype=np.uint64).reshape(-1, 2) & 0x1fffffff
    o += 4 + ne * 4
    nfe = w(o)
    faces, cur = [], []
    for e in struct.unpack('>%dI' % nfe, b[o + 4:o + 4 + nfe * 4]):
        v0, v1 = int(E[e & 0x1fffffff][0]), int(E[e & 0x1fffffff][1])
        cur.append(v1 if e & 0x80000000 else v0)
        if e & 0x60000000 == 0x60000000:
            faces.append(cur)
            cur = []
    return V, faces


def load_bones(path):
    data = open(path, 'rb').read()
    root = parse(data, 0, len(data), [])[0][2]
    pivots, meshes = {}, {}
    for n in root:
        if n[1] in (b'XFRM', b'JOIN'):
            name = crea(n)[0].decode()
            a = attrs(n)
            if 'rp' in a:
                pivots[name] = np.array(struct.unpack('>3d', a['rp'][1][1:25]))
        if n[1] == b'DMSH':
            p = crea(n)
            parent = p[1].decode(errors='replace')
            a = attrs(n)
            key = next((k for k in ('o', 'ci', 'i') if k in a and a[k][0] == b'MESH'), None)
            if key is None:
                continue
            V, F = read_mesh(a[key][1])
            for k, (tag, val) in a.items():     # vertex tweaks
                if k.startswith('pt[') and tag == b'FLT3':
                    r = k[3:-1].split(':')
                    s0, s1 = int(r[0]), int(r[-1])
                    t = np.array(struct.unpack('>%df' % ((s1 - s0 + 1) * 3), val[1:1 + (s1 - s0 + 1) * 12])).reshape(-1, 3)
                    n_ = max(0, min(len(V), s1 + 1) - s0)
                    V[s0:s0 + n_] += t[:n_]
            meshes.setdefault(parent, []).append((V, F))
    bones = {}
    for name, ms in meshes.items():
        # rigged bones keep a deformed and an original shape: take the one at the bone's pivot
        rp = pivots.get(name)
        bones[name] = min(ms, key=lambda m: np.linalg.norm(m[0].mean(0) - rp) if rp is not None else 0)
    return bones, pivots


# ---------------------------------------------------------------- solid voxels
def solid(V, F):
    lo = V.min(0) - 2 * STEP
    n = np.ceil((V.max(0) + 2 * STEP - lo) / STEP).astype(int) + 1
    surf = np.zeros(n, bool)
    for f in F:
        for k in range(1, len(f) - 1):
            A, B, C = V[f[0]], V[f[k]], V[f[k + 1]]
            L = max(np.linalg.norm(B - A), np.linalg.norm(C - A), np.linalg.norm(C - B))
            m = int(np.ceil(L / (STEP * 0.5))) + 1
            u, v = np.meshgrid(np.linspace(0, 1, m + 1), np.linspace(0, 1, m + 1))
            keep = (u + v) <= 1
            P = A + np.outer(u[keep], B - A) + np.outer(v[keep], C - A)
            I = np.floor((P - lo) / STEP).astype(int)
            surf[I[:, 0], I[:, 1], I[:, 2]] = True
    lab, _ = ndimage.label(~surf)
    border = np.unique(np.concatenate([lab[0].ravel(), lab[-1].ravel(), lab[:, 0].ravel(), lab[:, -1].ravel(),
                                       lab[:, :, 0].ravel(), lab[:, :, -1].ravel()]))
    inside = ~np.isin(lab, border)
    return lo + (np.argwhere(inside) + 0.5) * STEP


def main(src, dst):
    bones, pivots = load_bones(src)
    S = {k: solid(V, F) for k, (V, F) in bones.items() if k not in ('Hyoid_bone', 'Thyroid_cartilage', 'Cricoid_cartilage')}
    names = lambda rx: [k for k in S if re.fullmatch(rx, k)]
    mirror = lambda P: P * np.array([-1.0, 1, 1])

    def ends(P, a, b):
        d = (b - a) / np.linalg.norm(b - a)
        s = (P - a) @ d
        return P[s.argmin()], P[s.argmax()]

    # Trunk: centre bones, left-side girdle and ribs mirrored for a symmetric chest.
    centre = ['Sternum', 'HipBone', 'Sacrum'] + names(r'LumbarVertebra\d') + names(r'ThoracicVertebra\d+') + \
        names(r'CervicalVertebra\d') + ['Axis', 'Atlas']
    side = names(r'(Rib\d|FalseRib\d+|FloatingRib\d+)_Left') + ['Clavicle_Left', 'Scapula_Left']
    trunk = np.vstack([S[n] for n in centre] + [S[n] for n in side] + [mirror(S[n]) for n in side])
    skull = np.vstack([S['Cranium'], S['Mandible']])
    foot_names = [k for k in S if k.endswith('_Left') and re.search('Talus|Calcaneus|Navicular|Cuboid|Cuneiform|Metatarsal|FootProximal|FootMiddle|FootDistal', k)]
    hand_names = [k for k in S if k.endswith('_Right') and re.search('Phalanx|Metacarpal|Capitate|Hamate|Lunate|Scaphoid|Trapez|Triquetrum|Pisiform', k)]

    # Landmarks. Legs: the file's left leg (+x). Arm: the hanging arm (on the model's right, -x).
    hip = pivots['Femur_Left']
    knee = (ends(S['Femur_Left'], hip, S['Tibia_Left'].mean(0))[1] +
            ends(S['Tibia_Left'], S['Femur_Left'].mean(0), S['Talus_Left'].mean(0))[0]) / 2
    ankle = S['Talus_Left'].mean(0)
    toes = np.vstack([S[k] for k in foot_names if 'Distal' in k]).mean(0)
    ball = np.mean([ends(S['Metatarsal%d_Left' % i], ankle, toes)[1] for i in range(1, 6)], 0)
    shoulder = pivots['Humerus_Left']
    forearm = np.vstack([S['Ulna_Left'], S['Radius_Left']])
    elbow = (ends(S['Humerus_Left'], shoulder, S['Radius_Left'].mean(0))[1] +
             ends(forearm, shoulder, S['Radius_Left'].mean(0))[0]) / 2
    wrist = ends(forearm, shoulder, S['Radius_Left'].mean(0))[1]
    hand = np.vstack([S[n] for n in hand_names])
    carpals = np.vstack([S[k] for k in hand_names if not re.search('Phalanx|Metacarpal', k)])
    tip = S['DistalPhalanx3_Right']
    hand_a = ends(carpals, carpals.mean(0), tip.mean(0))[0]
    hand_b = ends(tip, carpals.mean(0), tip.mean(0))[1]
    _, vec = np.linalg.eigh((hand - hand.mean(0)).T @ (hand - hand.mean(0)))
    palm = vec[:, 0] if vec[2, 0] >= 0 else -vec[:, 0]
    c7, atlas, cranium = pivots['CervicalVertebra7'], pivots['Atlas'], pivots['Cranium']
    Z = np.array([0, 0, 1.0])
    groups = [  # name, samples, native side (+1 left, -1 right, 0 centre), a, b, front reference
        ('TORSO', trunk, 0, np.array([0, hip[1], hip[2]]), c7, Z),
        ('SKULL', skull, 0, cranium, np.array([0, skull[:, 1].max(), cranium[2]]), Z),
        ('THIGH', np.vstack([S['Femur_Left'], S['Patella_Left']]), 1, hip, knee, Z),
        ('CALF', np.vstack([S['Tibia_Left'], S['Fibula_Left']]), 1, knee, ankle, Z),
        ('FOOT', np.vstack([S[n] for n in foot_names]), 1, ankle, ball, knee - ankle),
        ('UPPERARM', S['Humerus_Left'], -1, shoulder, elbow, Z),
        ('FOREARM', forearm, -1, elbow, wrist, Z),
        ('HAND', hand, -1, hand_a, hand_b, palm),
    ]
    consts = dict(hipY=hip[1], hipZ=hip[2], hipHalf=hip[0], neckY=c7[1], neckZ=c7[2], headY=atlas[1], headZ=atlas[2],
                  shoulderY=shoulder[1], shoulderHalf=abs(shoulder[0]),
                  handOverForearm=np.linalg.norm(hand_b - hand_a) / np.linalg.norm(wrist - elbow),
                  toeOverShin=np.linalg.norm(ball - ankle) / np.linalg.norm(ankle - knee))

    out = ['// GENERATED by Code/Tools/VoxelGore/lowpoly_skeleton_convert.py - do not edit.',
           '// Bone volumes sampled from "Lowpoly Skeleton by 606tom" (RenderHub, Extended Use License):',
           "// solid-voxel sample points of each bone group in the source model's space (units / kStep),",
           "// plus the anatomical landmarks the runtime fits between a character's own joints.",
           "// Model space: +x = the skeleton's left, +y = up, +z = forward.",
           '#pragma once',
           'namespace gore { namespace skeleton_data {',
           'static const float kStep = %gf;' % STEP,
           'struct Group { const char* name; int first, count, nativeSide; float a[3], b[3], front[3]; };',
           'static const Group kGroups[] = {']
    vec3 = lambda v: '{' + ','.join('%.5ff' % x for x in v) + '}'
    first, packed = 0, []
    for name, P, side_, a, b, f in groups:
        Q = np.unique(np.round(P / STEP).astype(np.int16), axis=0)
        out.append('    {"%s", %d, %d, %d, %s, %s, %s},' % (name, first, len(Q), side_, vec3(a), vec3(b), vec3(f)))
        first += len(Q)
        packed.append(Q)
    out.append('};')
    for k, v in consts.items():
        out.append('static const float k%s = %.5ff;' % (k[0].upper() + k[1:], float(v)))
    P = np.vstack(packed)
    out.append('static const int kPointCount = %d;' % len(P))
    out.append('static const short kPoints[][3] = {')
    for i in range(0, len(P), 12):
        out.append(','.join('{%d,%d,%d}' % tuple(p) for p in P[i:i + 12]) + ',')
    out += ['};', '}} // namespace gore::skeleton_data']
    open(dst, 'w', newline='\r\n').write('\n'.join(out) + '\n')
    print('%s: %d samples, %s' % (dst, len(P), ', '.join('%s %d' % (g[0], len(q)) for g, q in zip(groups, packed))))


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
