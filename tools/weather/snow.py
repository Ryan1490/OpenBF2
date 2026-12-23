# [CHOSEN, not recovered] docs/weather.md. Makes the snow on the ground out of numbers: Code/Shaders/openbf2_snow.dds is what it writes,
# and the same each time. L: how bright it is, darker where it is low; A: how high. It goes on at its edges and covers three metres.
#   python tools/weather/snow.py        It needs numpy; building the engine does not.
import os
import struct

import numpy as np

FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Code', 'Shaders', 'openbf2_snow.dds')
SIDE = 1024

across, down = np.fft.rfftfreq(SIDE) * SIDE, np.fft.fftfreq(SIDE) * SIDE
waves = np.hypot(across[None, :], down[:, None])        # how often each part of a spectrum goes up and down within the picture


def noise(seed, least, most, steep):
    """Around 0, with a spread of 1: from `least` to `most` waves, those that are twice as many 2 ** -steep as high."""
    spectrum = np.fft.rfft2(np.random.default_rng(seed).standard_normal((SIDE, SIDE)))
    shape = np.maximum(waves, 1e-3) ** -steep * np.exp(-(waves / most) ** 4) * (1.0 - np.exp(-(waves / least) ** 4))
    picture = np.fft.irfft2(spectrum * shape, s=(SIDE, SIDE))
    return (picture - picture.mean()) / picture.std()


def blurred(picture, texels):
    return np.fft.irfft2(np.fft.rfft2(picture) * np.exp(-2.0 * (np.pi * texels * waves / SIDE) ** 2), s=(SIDE, SIDE))


def step(low, high, value):
    share = np.clip((value - low) / (high - low), 0.0, 1.0)
    return share * share * (3.0 - 2.0 * share)


def heights():
    # Shapes of every size, rounder above than below. The small ones are missing where the wind has left it smooth.
    large = noise(1, 1.0, 9, 2.0)
    large += 0.16 * large * large
    middle, small = noise(2, 8, 34, 1.9), noise(3, 30, 110, 1.7)
    middle += 0.30 * np.maximum(middle, 0.0) ** 1.5
    small += 0.35 * np.maximum(small, 0.0) ** 1.5
    rough = step(-0.8, 1.3, noise(4, 1.2, 6, 1.4) + 0.4 * noise(5, 6, 24, 1.0))
    # Lumps where the crust has broken, and crumbs of them.
    broken = step(0.55, 1.7, noise(6, 1.5, 7, 1.3) + 0.45 * noise(7, 7, 40, 1.0))
    lumps = np.maximum(noise(8, 26, 64, 0.6) - 0.55, 0.0) ** 0.8
    crumbs = np.maximum(noise(9, 60, 150, 0.4) - 0.8, 0.0) ** 0.8
    return (large + (0.5 + 0.5 * rough) * 0.25 * middle + (0.3 + 0.7 * rough) * 0.045 * small
            + broken * (0.22 * blurred(lumps, 2.4) + 0.07 * blurred(crumbs, 1.2)) + 0.006 * noise(10, 90, 300, 0.8))


def grains():
    """Crystals, some of them brighter than the rest: nothing else is as small as what one sees before one's feet."""
    fine = 0.75 * noise(11, 150, 512, 0.0) + 0.65 * noise(12, 60, 260, 0.6)
    return np.clip(fine + 0.35 * np.maximum(noise(13, 200, 512, 0.0) - 1.6, 0.0) ** 1.5, -2.5, 4.0)


def brightness(high):
    """What the sky leaves in hollows of four sizes, and grains."""
    light = 0.9 + 0.024 * grains()
    for texels, share in ((2, 0.35), (5, 0.55), (13, 0.6), (36, 0.45)):
        above = high - blurred(high, texels)
        light += 0.024 * share * np.where(above < 0.0, above, 0.45 * above) / above.std()
    return light


def write(name, light, high):
    levels, side = [], SIDE
    while True:
        both = np.stack([light, high], -1)
        levels.append(np.clip(both * 255.0 + 0.5, 0, 255).astype(np.uint8).tobytes())
        if side == 1:
            break
        side //= 2
        light, high = (one.reshape(side, 2, side, 2).mean(axis=(1, 3)) for one in (light, high))
    header = struct.pack('<4s7I44x', b'DDS ', 124, 0x2100F, SIDE, SIDE, 2 * SIDE, 0, len(levels))
    header += struct.pack('<8I', 32, 0x20001, 0, 16, 0xFF, 0, 0, 0xFF00) + struct.pack('<5I', 0x401008, 0, 0, 0, 0)
    with open(name, 'wb') as file:
        file.write(header + b''.join(levels))


if __name__ == '__main__':
    high = heights()
    # The widest shapes say where it lies deep: only a part of them is kept, or what is small would be lost in so few numbers.
    flat = high - 0.6 * blurred(high, 60)
    low, top = np.percentile(flat, 0.3), np.percentile(flat, 99.7)
    write(FILE, np.clip(brightness(high), 0.0, 1.0), np.clip((flat - low) / (top - low), 0.0, 1.0))
    print('%s: %d KB' % (os.path.basename(FILE), os.path.getsize(FILE) // 1024))
