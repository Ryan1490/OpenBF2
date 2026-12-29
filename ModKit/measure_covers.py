# measure_covers.py <folder of the mod> <file to write> [folder of a mod that it builds on ...]
# How much the pictures of its particles cover: for openbf2.effects.hide 1, which hides from bots who stands behind the dust of an explosion. A dedicated server has no pictures, so the mod says it:
# this writes a line "openbf2.effects.cover <texture> <depth>" for each, and openbf2.con of the mod runs the file: "run openbf2_covers.con".
import glob, io, math, os, re, struct, sys, zipfile

LIMIT = 0.97                                                    # a picture is never quite opaque over a whole pixel


def depth(alpha):
    return -math.log(1.0 - min(alpha, LIMIT))


def of_blocks(data, at, many, step, read):
    known, total = {}, 0.0
    for i in range(many):
        block = data[at + i * step:at + i * step + 8]
        if block not in known:
            known[block] = sum(depth(a / 255.0) for a in read(block)) / 16.0
        total += known[block]
    return total / many


def dxt5(block):
    a, b = block[0], block[1]
    steps = [a, b] + ([((7 - k) * a + k * b) // 7 for k in range(1, 7)] if a > b else [((5 - k) * a + k * b) // 5 for k in range(1, 5)] + [0, 255])
    bits = int.from_bytes(block[2:8], 'little')
    return [steps[bits >> 3 * k & 7] for k in range(16)]


def dxt3(block):
    bits = int.from_bytes(block, 'little')
    return [(bits >> 4 * k & 15) * 17 for k in range(16)]


def measured(data):
    """The mean depth over the whole picture, or None: it has no alpha that is worth a line."""
    if data[:4] != b'DDS ':
        return None
    high, wide = struct.unpack_from('<II', data, 12)
    levels, four, bits = struct.unpack_from('<I', data, 28)[0], data[84:88], struct.unpack_from('<I', data, 88)[0]
    at = 128
    while max(wide, high) > 256 and levels > 1:                 # a smaller one of the same picture says as much
        at += max(wide // 4, 1) * max(high // 4, 1) * 16 if four in (b'DXT5', b'DXT4', b'DXT3', b'DXT2') else wide * high * bits // 8
        wide, high, levels = max(wide // 2, 1), max(high // 2, 1), levels - 1
    if four in (b'DXT5', b'DXT4'):
        return of_blocks(data, at, max(wide // 4, 1) * max(high // 4, 1), 16, dxt5)
    if four in (b'DXT3', b'DXT2'):
        return of_blocks(data, at, max(wide // 4, 1) * max(high // 4, 1), 16, dxt3)
    if four == b'\0\0\0\0' and bits == 32:
        alphas = data[at + 3:at + wide * high * 4:4]
        table = [depth(a / 255.0) for a in range(256)]
        return sum(table[a] for a in alphas) / max(len(alphas), 1)
    return None


def archives(folder, what):
    return [p for p in glob.glob(folder + '/*.zip') + glob.glob(folder + '/Objects/*.zip') + glob.glob(folder + '/OpenBF2/*.zip') if re.search(what, os.path.basename(p), re.I)]


def short(name):
    name = name.lower().replace('\\', '/')
    name = name[:-4] if name.endswith(('.dds', '.tga')) else name
    return '/'.join(name.split('/')[-2:])


def main():
    mod, out, others = sys.argv[1], sys.argv[2], sys.argv[3:]
    wanted = {}
    for path in [p for folder in [mod] + others for p in archives(folder, 'server|client')]:
        with zipfile.ZipFile(path) as z:
            for name in z.namelist():
                if not name.lower().endswith(('.con', '.tweak')):
                    continue
                text = z.read(name).decode('latin1').replace('\r', '')
                for block in re.split(r'(?im)^(?=ObjectTemplate\.(?:create|activeSafe)\s)', text):
                    if not re.match(r'(?i)ObjectTemplate\.(create|activeSafe)\s+(SpriteParticleSystem|NonScreenAlignedParticleSystem)\s', block):
                        continue
                    if re.search(r'(?im)^ObjectTemplate\.particleType\s+(Additive|PointSprite)', block):
                        continue
                    found = re.search(r'(?im)^ObjectTemplate\.textureName\s+"?([^\s"]+)', block)
                    if found:
                        wanted[short(found.group(1))] = found.group(1)
    lines, left = [], dict(wanted)
    for folder in [mod] + others:
        for path in archives(folder, 'client'):
            with zipfile.ZipFile(path) as z:
                for name in z.namelist():
                    key = short(name)
                    if key in left and name.lower().endswith('.dds'):
                        mean = measured(z.read(name))
                        if mean is not None:
                            lines.append('openbf2.effects.cover %s %.3f' % (left.pop(key).replace('\\', '/'), mean))
    with io.open(out, 'w', encoding='latin1', newline='\r\n') as f:
        f.write('rem How deep the pictures of the particles are, by measure_covers.py: for openbf2.effects.hide\n' + '\n'.join(sorted(lines)) + '\n')
    print('%d pictures measured, %d not found: %s' % (len(lines), len(left), ', '.join(sorted(left)[:12])))


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit(__doc__ or 'measure_covers.py <folder of the mod> <file to write> [folder of a mod that it builds on ...]')
    main()
