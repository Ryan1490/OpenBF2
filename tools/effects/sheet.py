# [CHOSEN, not recovered] docs/effects.md, "Light, movement, soft edges". Makes the textures of an effect out of pictures, those of simulate.py or any others of the same kind.
#
#   blender -b --factory-startup --python tools/effects/sheet.py -- <folder of the pictures> <earth|smoke|fire|blast> <columns> <where to and how they begin> [round]
#
# <name>_d.dds  colour of smoke in plain light, for textureName: the game shows the middle of a picture, seven tenths of it, so there is a margin
# <name>_a.dds  light from the right, the left, above; what it covers      fx.reliefMap, first
# <name>_b.dds  light from below, from the eye, from behind; its flames    fx.reliefMap, second, and fx.glow
# <name>_m.dds  how it moves from one picture to the next                  fx.motionMap; the number that goes with it is printed
# round: nothing touches the edge of a picture, for sprites that turn.
import math
import os
import struct
import sys

import bpy
import numpy as np

words = sys.argv[sys.argv.index('--') + 1:]
FOLDER, KIND, COLUMNS, NAME, ROUND = words[0], words[1], int(words[2]), words[3], 'round' in words[4:]


def read(name):
    picture = bpy.data.images.load(os.path.join(FOLDER, name))
    picture.colorspace_settings.name = 'Non-Color'
    texels = np.empty(picture.size[0] * picture.size[1] * 4, np.float32)
    picture.pixels.foreach_get(texels)
    texels = texels.reshape(picture.size[1], picture.size[0], 4)[::-1].copy()
    bpy.data.images.remove(picture)
    return texels


def soften(x, times=1):                 # over the last two axes
    for _ in range(times):
        x = (np.roll(x, 1, -2) + 2 * x + np.roll(x, -1, -2)) / 4
        x = (np.roll(x, 1, -1) + 2 * x + np.roll(x, -1, -1)) / 4
    return x


def halve(x):                           # over the last two axes
    return (x[..., ::2, ::2] + x[..., 1::2, ::2] + x[..., ::2, 1::2] + x[..., 1::2, 1::2]) / 4


# ---- light and cover
LOOPS = KIND == 'fire'                   # it has its flames alone, no light from outside
FIRST = '_2.exr' if LOOPS else '_0.exr'
names = sorted(f for f in os.listdir(FOLDER) if f.startswith(KIND + '_') and f.endswith(FIRST))
first = np.stack([read(f) for f in names])
second = first.copy() if LOOPS else np.stack([read(f.replace(FIRST, '_1.exr')) for f in names])
burns = os.path.exists(os.path.join(FOLDER, names[0].replace(FIRST, '_2.exr')))
flames = np.stack([read(f.replace(FIRST, '_2.exr'))[..., 1] for f in names]) if burns else np.zeros(first.shape[:3], np.float32)
if burns:
    flames = np.clip(1 - np.exp(-flames * 1.7 / max(np.percentile(flames[flames > 0.01], 95), 0.05)), 0, 1)
if LOOPS:                               # the last eight go over into the first eight: round and round
    share = (np.arange(8, dtype=np.float32) / 8)[:, None, None]
    for part in (first, second):
        part[:8] = part[-8:] * (1 - share[..., None]) + part[:8] * share[..., None]
    flames[:8] = flames[-8:] * (1 - share) + flames[:8] * share
    first, second, flames = first[:-8], second[:-8], flames[:-8]
COUNT, SIDE = first.shape[0], first.shape[1]
ROWS = math.ceil(COUNT / COLUMNS)
if KIND == 'smoke':                     # the denoiser of Cycles leaves grain in what is covered
    for part in (first, second):
        part[...] = np.moveaxis(soften(np.moveaxis(part, -1, 1), 2), 1, -1)
cover = np.clip(np.maximum(first[..., 3], flames * 0.55), 0, 1)     # flames hide a little as well: against a bright sky nothing else would be left of them
light = np.clip(np.concatenate([first[..., :3], second[..., :3]], -1) / np.maximum(cover, 0.02)[..., None], 0, 4)
empty = cover < 0.02                    # there the mean light of the picture, or filtering would bring black into the edge
for i in range(COUNT):
    light[i][empty[i]] = (light[i] * cover[i][..., None]).sum((0, 1)) / max(cover[i].sum(), 1e-3)
light = np.full_like(light, 0.6) if LOOPS else np.clip(light / np.percentile(light[..., [0, 1, 2, 4]][~empty], 99.0), 0, 1)
if ROUND:
    y, x = np.mgrid[0:SIDE, 0:SIDE] / (SIDE / 2 - 0.5) - 1
    share = np.clip((1.0 - np.sqrt(x * x + y * y)) / 0.42, 0, 1)
    cover, flames = cover * (share * share * (3 - 2 * share)), flames * (share * share * (3 - 2 * share))


# ---- movement: the flow of Horn and Schunck, from coarse to fine
def look(picture, x, y):
    high, wide = picture.shape
    x, y = np.clip(x, 0, wide - 1.001), np.clip(y, 0, high - 1.001)
    i, j = x.astype(int), y.astype(int)
    f, g = x - i, y - j
    return picture[j, i] * (1 - f) * (1 - g) + picture[j, i + 1] * f * (1 - g) + picture[j + 1, i] * (1 - f) * g + picture[j + 1, i + 1] * f * g


def around(x):
    return (np.roll(x, 1, 0) + np.roll(x, -1, 0) + np.roll(x, 1, 1) + np.roll(x, -1, 1)) / 4


def movement(one, two, levels=5, rounds=4, steps=40, stiff=0.012):
    ones, twos = [one], [two]
    while len(ones) < levels and ones[-1].shape[0] >= 16:
        ones.append(halve(ones[-1]))
        twos.append(halve(twos[-1]))
    u = v = np.zeros_like(ones[-1])
    for one, two in zip(ones[::-1], twos[::-1]):
        if u.shape != one.shape:
            u, v = (soften(np.kron(k, np.ones((2, 2))) * 2, 2) for k in (u, v))
        y, x = np.mgrid[0:one.shape[0], 0:one.shape[1]].astype(np.float32)
        for _ in range(rounds):
            moved = look(two, x + u, y + v)
            across, down = (np.roll(moved, -1, 1) - np.roll(moved, 1, 1)) / 2, (np.roll(moved, -1, 0) - np.roll(moved, 1, 0)) / 2
            changed, u0, v0 = moved - one, u, v
            for _ in range(steps):
                mu, mv = around(u), around(v)
                pull = (across * (mu - u0) + down * (mv - v0) + changed) / (stiff + across * across + down * down)
                u, v = mu - across * pull, mv - down * pull
    return u, v


body = np.sqrt(cover) * (0.55 + 0.45 * light[..., 2]) * (1 - 0.6 * flames) + flames
moves = np.zeros((2, COUNT, SIDE, SIDE), np.float32)
for i in range(COUNT if LOOPS else COUNT - 1):
    moves[0, i], moves[1, i] = movement(soften(body[i]), soften(body[(i + 1) % COUNT]))
moves /= SIDE
FAR = float(np.percentile(np.abs(moves), 99.7)) or 0.01


# ---- textures
def sheet(*channels):
    pictures = np.stack(channels, -1)
    side = pictures.shape[1]
    out = np.zeros((ROWS * side, COLUMNS * side, len(channels)), np.float32)
    for i in range(COUNT):
        out[i // COLUMNS * side:(i // COLUMNS + 1) * side, i % COLUMNS * side:(i % COLUMNS + 1) * side] = pictures[i]
    return out


def levels(texels):
    out = [texels]
    while all(k % 8 == 0 for k in out[-1].shape[:2]):
        out.append(np.moveaxis(halve(np.moveaxis(out[-1], -1, 0)), 0, -1))
    return out


def dxt5(texels):                       # each block along the line that its colours lie on
    high, wide = texels.shape[:2]
    blocks = (np.clip(texels, 0, 1) * 255).reshape(high // 4, 4, wide // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4)
    alpha, colour = blocks[..., 3], blocks[..., :3]
    most, least = np.round(alpha.max(1)), np.round(alpha.min(1))
    pick = np.clip(np.round((most[:, None] - alpha) / np.maximum(most - least, 1e-3)[:, None] * 7), 0, 7).astype(np.uint64)
    pick = np.where(pick == 0, 0, np.where(pick == 7, 1, pick + 1)).astype(np.uint64)
    picks = np.zeros(len(blocks), np.uint64)
    for i in range(16):
        picks |= pick[:, i] << np.uint64(3 * i)
    middle = colour.mean(1, keepdims=True)
    away = colour - middle
    spread = np.einsum('nij,nik->njk', away, away)
    axis = np.full((len(blocks), 3), 0.577)
    for _ in range(6):
        axis = np.einsum('njk,nk->nj', spread, axis)
        axis /= np.maximum(np.linalg.norm(axis, axis=1, keepdims=True), 1e-6)
    along = np.einsum('nij,nj->ni', away, axis)

    def pack(x):
        x = np.clip(x, 0, 255) / 255
        return np.round(x[:, 0] * 31).astype(np.uint32) << 11 | np.round(x[:, 1] * 63).astype(np.uint32) << 5 | np.round(x[:, 2] * 31).astype(np.uint32)

    def unpack(e):
        return np.stack([(e >> 11) * 255 / 31, (e >> 5 & 63) * 255 / 63, (e & 31) * 255 / 31], -1)

    e0, e1 = pack(middle[:, 0] + axis * along.max(1, keepdims=True)), pack(middle[:, 0] + axis * along.min(1, keepdims=True))
    e0, e1 = np.maximum(e0, e1), np.minimum(e0, e1)
    p0, p1 = unpack(e0), unpack(e1)
    palette = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 1)
    nearest = ((colour[:, :, None] - palette[:, None]) ** 2).sum(-1).argmin(-1).astype(np.uint32)
    colours = np.zeros(len(blocks), np.uint32)
    for i in range(16):
        colours |= nearest[:, i] << np.uint32(2 * i)
    out = np.zeros(len(blocks), np.dtype([('a0', 'u1'), ('a1', 'u1'), ('picks', 'u1', 6), ('c0', '<u2'), ('c1', '<u2'), ('colours', '<u4')]))
    out['a0'], out['a1'], out['c0'], out['c1'], out['colours'] = most, least, e0, e1, colours
    out['picks'] = np.where(most == least, np.uint64(0), picks).astype('<u8').view('u1').reshape(-1, 8)[:, :6]
    return out.tobytes()


def write(ending, texels, packed=True):
    high, wide = texels.shape[:2]
    all_levels = levels(texels)
    head = struct.pack('<4s7I44x', b'DDS ', 124, 0x21007 | (0x80000 if packed else 0x8), high, wide, wide * high if packed else wide * 4, 0, len(all_levels))
    head += struct.pack('<2I4s5I', 32, 4 if packed else 0x41, b'DXT5' if packed else bytes(4), *((0,) * 5 if packed else (32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000)))
    head += struct.pack('<5I', 0x401008, 0, 0, 0, 0)
    with open(NAME + ending, 'wb') as out:
        out.write(head)
        for texels in all_levels:
            out.write(dxt5(texels) if packed else (np.clip(texels[..., [2, 1, 0, 3]], 0, 1) * 255 + 0.5).astype('u1').tobytes())
    print('%s%s: %d x %d' % (NAME, ending, wide, high))


def margin(pictures):                   # half as many texels, and only the middle seven tenths in use
    side = SIDE // 2
    small, at = halve(pictures), ((np.arange(side) + 0.5) / side - 0.5) * math.sqrt(2) + 0.5
    inside = (at > 0) & (at < 1)
    place = np.clip(at * side - 0.5, 0, side - 1.001)
    i = place.astype(int)
    f = (place - i).astype(np.float32)
    small = small[:, i] * (1 - f)[:, None] + small[:, i + 1] * f[:, None]
    small = small[:, :, i] * (1 - f) + small[:, :, i + 1] * f
    return small, inside[:, None] & inside


plain = np.clip(0.34 * light[..., 2] + 0.30 * light[..., 1] + 0.14 * light[..., 0] + 0.22 * light[..., 4] + 0.10, 0, 1)
small, inside = margin(plain)
hides = np.maximum(cover, flames) if burns else cover
thick, hot = margin(hides)[0] * inside, margin(flames)[0]
# The colours of the shader openbf2_particles.fx: Flame.
grey = 0 if LOOPS else small * margin(cover)[0] * (1 - np.clip(hot * 1.6, 0, 1))       # where it burns one sees the flame, not what the sun makes of its smoke
colours = [np.clip((grey + one) / np.maximum(thick, 0.02), 0, 1) if burns else small for one in (hot * 2.4, hot * hot * 1.45, hot * hot * hot * 0.62)]
write('_d.dds', sheet(*colours, thick))
write('_a.dds', sheet(light[..., 0], light[..., 1], light[..., 2], cover))
write('_b.dds', sheet(light[..., 3], light[..., 4], light[..., 5], flames if burns else cover))
u, v = np.clip(halve(halve(moves)) / FAR * 0.5 + 0.5, 0, 1)
write('_m.dds', sheet(u, v, np.full_like(u, 0.5), np.ones_like(u)), packed=False)
print('ObjectTemplate.setAnimationFrameWidthRelative %.6f' % (1 / COLUMNS))
print('ObjectTemplate.setAnimationFrameHeightRelative %.6f' % (1 / ROWS))
print('ObjectTemplate.animationFrameCount %d' % COUNT)
print('ObjectTemplate.animationFrameCountX %d' % COLUMNS)
print('ObjectTemplate.fx.motionMap <texture> %.4f' % FAR)
