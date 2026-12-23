# [CHOSEN, not recovered] docs/weather.md. Makes the sounds of the weather out of numbers: Code/Shaders/openbf2_*.wav and .ogg are what it
# writes, and the same each time.  python tools/weather/sounds.py [name ...]        It needs numpy; building the engine does not.
# What is heard over and over is long, and compressed: the game plays an .ogg out of its memory piece by piece. It takes those alone that
# name libVorbis I 20030909, which is oggenc 1.0.1: OGGENC says where that is.
import os
import subprocess
import sys
import wave

import numpy as np

FOLDER = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Code', 'Shaders')


# --- pieces ---

def shaped(chance, count, rate, curve):
    """Noise with this spectrum, `curve(hertz)`. It goes on from its end to its beginning."""
    frequencies = np.fft.rfftfreq(count, 1.0 / rate)
    spectrum = np.fft.rfft(chance.standard_normal(count)) * curve(np.maximum(frequencies, 1.0))
    spectrum[0] = 0.0
    sound = np.fft.irfft(spectrum, count)
    return sound / np.sqrt(np.mean(sound * sound))


def band(low, high, steep=2.0):
    return lambda f: 1.0 / np.sqrt((1.0 + (low / f) ** (2.0 * steep)) * (1.0 + (f / high) ** (2.0 * steep)))


def slow(chance, count, rate, seconds, swing):
    """A level around 1 that comes and goes within some `seconds`, without an end."""
    wave_ = shaped(chance, count, rate, lambda f: np.exp(-(f * seconds) ** 2) + (f < 1.5 / seconds) * 0.5)
    return np.exp(swing * wave_)


def scatter(sound, chance, count, grain, pan=True, busy=None):
    """`count` grains anywhere in the loop: `grain(chance)` gives samples and how loud; what sticks out goes on at the beginning. More of them
    where `busy` is high."""
    length = sound.shape[1]
    starts = chance.integers(0, length, count)
    if busy is not None:
        sums = np.cumsum(busy)
        starts = np.minimum(np.searchsorted(sums, chance.random(count) * sums[-1]), length - 1)
    for start in starts:
        samples, loud = grain(chance)
        places = (start + np.arange(len(samples))) % length
        side = chance.random() if pan else 0.5
        sound[0, places] += samples * loud * np.cos(side * np.pi / 2.0)
        sound[1, places] += samples * loud * np.sin(side * np.pi / 2.0)


def ring(rate, frequency, seconds, phase=0.0, bend=0.0):
    t = np.arange(int(5.0 * seconds * rate)) / rate
    return np.sin(2.0 * np.pi * frequency * t * (1.0 + bend * t) + phase) * np.exp(-t / seconds)


def write(name, sound, rate, loud=0.9, limit=0.999, level=None):
    """As loud as `loud` at its peak, or for a loop with this `level` on the average, in decibels below the most there is."""
    sound = np.atleast_2d(sound)
    sound = sound / np.quantile(np.abs(sound), limit)
    sound = np.tanh(sound * 1.1) / np.tanh(1.1)
    sound = sound / np.max(np.abs(sound)) * loud
    if level is not None:
        sound = sound * min(1.0, 10.0 ** (level / 20.0) / np.sqrt(np.mean(sound * sound)))
    data = np.round(sound.T * 32767.0).astype('<i2').tobytes()
    file = os.path.join(FOLDER, 'openbf2_%s.wav' % name)
    with wave.open(file, 'wb') as out:
        out.setnchannels(sound.shape[0])
        out.setsampwidth(2)
        out.setframerate(rate)
        out.writeframes(data)
    if level is not None:
        loop = file[:-4] + '.ogg'
        subprocess.run([os.environ.get('OGGENC', 'oggenc'), '-Q', '-q', '4', '-o', loop, file], check=True)
        os.remove(file)
        file = loop
    print('%-16s %5.1f s %6d bytes' % (name, sound.shape[1] / rate, os.path.getsize(file)))


# --- thunder: a channel of some kilometres, every piece of which is a small blast that arrives when its sound does ---

def thunder(name, seed, seconds, rate, distance, high):
    chance = np.random.default_rng(seed)
    length = int(seconds * rate)
    # The way of the bolt: down from the cloud in uneven steps, and one long branch aside inside of the cloud.
    step = 6.0
    down = np.arange(2600.0 + 900.0 * chance.random(), 0.0, -step)
    wander = np.cumsum(chance.standard_normal((len(down), 2)) * step * 0.55, axis=0)
    wander -= wander[-1]
    path = np.column_stack([distance + wander[:, 0], down, wander[:, 1]])
    aside = np.cumsum(chance.standard_normal((900, 3)) * step * [0.7, 0.18, 0.7] + step * np.array([0.35, 0.02, 0.5]) * np.sign(chance.random() - 0.4), axis=0)
    path = np.vstack([path, path[0] + aside])
    away = np.sqrt(np.sum(path * path, axis=1))
    early = away.min()
    times = (away - early) / 340.0 + 0.02
    along = np.gradient(path, axis=0)
    along /= np.maximum(1e-6, np.sqrt(np.sum(along * along, axis=1)))[:, None]
    # A piece is loudest at right angles to itself.
    across = 1.0 - np.abs(np.sum(along * path, axis=1) / away) ** 1.5
    size = across * (early / away) ** 1.1 * (0.35 + chance.gamma(1.2, 0.6, len(path)))
    size[len(down):] *= 0.55
    impulses = np.zeros(length)
    places = (times * rate).astype(int)
    good = places < length
    np.add.at(impulses, places[good], size[good] * chance.choice([-1.0, 1.0], good.sum(), p=[0.25, 0.75]))
    count = 2 * length
    f = np.maximum(np.fft.rfftfreq(count, 1.0 / rate), 1.0)
    # The blast of a piece: most of it near 90 hertz close by, lower with every kilometre, and air takes the high ones.
    blast = (f / 50.0) ** 0.8 / (1.0 + (f / 85.0) ** 2) ** 0.95 / (1.0 + (f / high) ** 4)
    dry = np.fft.rfft(impulses, count) * blast * np.exp(1j * 2.0 * np.pi * chance.random(len(f)) * 0.15)
    # Hills and clouds give it back for seconds.
    t = np.arange(int(4.5 * rate)) / rate
    echo = chance.standard_normal(len(t)) * np.exp(-t / 1.3) * np.minimum(1.0, t / 0.25)
    echo = np.fft.rfft(echo, count) / (1.0 + (f / (0.45 * high)) ** 2)
    sound = np.fft.irfft(dry, count)[:length]
    roll = np.fft.irfft(dry * echo, count)[:length]
    sound = sound / np.max(np.abs(sound)) + (0.35 if distance < 900.0 else 0.8) * roll / np.max(np.abs(roll))
    if distance < 500.0:                # the crack of the nearest pieces, and the tearing before it
        crack = np.zeros(length)
        for start in 0.02 + 0.35 * chance.random(34) ** 2.4:
            grain = shaped(chance, int(0.07 * rate), rate, band(300.0, 7000.0, 1.0)) * np.exp(-np.arange(int(0.07 * rate)) / (rate * 0.011))
            at = int(start * rate)
            crack[at:at + len(grain)] += grain * np.exp(-start * 5.0) * (0.3 + chance.random())
        sound += 0.4 * crack / np.max(np.abs(crack))
    sound *= np.minimum(1.0, (seconds - np.arange(length) / rate) / (0.3 * seconds)) ** 1.5
    write(name, sound, rate, 0.95, 0.9995)


# --- rain ---

def drop(rate, low, high, softest, spread):
    """A small splash: a few milliseconds of noise around one frequency."""
    def grain(chance):
        frequency = np.exp(chance.uniform(np.log(low), np.log(high)))
        seconds = 0.0008 + 0.0035 * chance.random() * (low / frequency) ** 0.3
        t = np.arange(int(6.0 * seconds * rate)) / rate
        samples = chance.standard_normal(len(t)) * np.exp(-t / seconds) * 0.5
        samples += np.sin(2.0 * np.pi * frequency * t + 6.28 * chance.random()) * np.exp(-t / seconds)
        return samples, softest * np.exp(spread * chance.standard_normal())
    return grain


def blip(rate):
    """The bubble of a drop that falls into a puddle."""
    def grain(chance):
        return ring(rate, chance.uniform(900.0, 3200.0), 0.004 + 0.012 * chance.random(), 0.0, 9.0), 0.35 * np.exp(0.6 * chance.standard_normal())
    return grain


def showers(chance, count, rate, swing):
    """How hard it rains: sheets of it that the wind drives past, some seconds long, and slower changes behind them."""
    return slow(chance, count, rate, 2.6, 0.6 * swing) * slow(chance, count, rate, 9.0, swing)


def hiss(chance, count, rate, low, high, busy):
    """The drops that are too far away to be heard one by one: softer above, and each ear has its own."""
    return np.stack([shaped(chance, count, rate, lambda f: band(low, high, 1.0)(f) * (f / 1000.0) ** -0.7) * slow(chance, count, rate, 1.1, 0.07)
                     for _ in range(2)]) * busy


def rain_light():
    chance, rate, seconds = np.random.default_rng(21), 32000, 37
    count = seconds * rate
    busy = showers(chance, count, rate, 0.22)
    sound = hiss(chance, count, rate, 350.0, 5200.0, busy) * 0.13
    scatter(sound, chance, 620 * seconds, drop(rate, 1000.0, 6500.0, 0.15, 0.8), busy=busy)
    scatter(sound, chance, 75 * seconds, drop(rate, 420.0, 2400.0, 0.5, 0.7), busy=busy ** 1.5)
    scatter(sound, chance, 7 * seconds, blip(rate))
    write('rain_light', sound, rate, 0.8, level=-25.0)


def rain_heavy():
    chance, rate, seconds = np.random.default_rng(22), 32000, 41
    count = seconds * rate
    busy = showers(chance, count, rate, 0.20)
    sound = hiss(chance, count, rate, 110.0, 4200.0, busy) * 0.75
    scatter(sound, chance, 1700 * seconds, drop(rate, 600.0, 5500.0, 0.22, 0.85), busy=busy)
    scatter(sound, chance, 230 * seconds, drop(rate, 220.0, 1500.0, 0.6, 0.7), busy=busy ** 1.5)
    scatter(sound, chance, 24 * seconds, blip(rate))
    write('rain_heavy', sound, rate, 0.85, level=-20.0)


def rain_roof():
    chance, rate, seconds = np.random.default_rng(23), 22050, 29
    count = seconds * rate
    busy = showers(chance, count, rate, 0.22)
    sound = np.stack([shaped(chance, count, rate, band(80.0, 800.0, 1.0)) for _ in range(2)]) * busy * 0.35

    def knock(chance):
        body = ring(rate, np.exp(chance.uniform(np.log(120.0), np.log(800.0))), 0.006 + 0.016 * chance.random(), 6.28 * chance.random())
        body[:len(body) // 3] += chance.standard_normal(len(body) // 3) * np.exp(-np.arange(len(body) // 3) / (rate * 0.0012)) * 0.3
        return body, 0.5 * np.exp(0.8 * chance.standard_normal())
    scatter(sound, chance, 560 * seconds, knock, busy=busy)
    scatter(sound, chance, 130 * seconds, drop(rate, 600.0, 2600.0, 0.13, 0.7), busy=busy)
    write('rain_roof', sound, rate, 0.8, level=-23.0)


def rain_metal():
    chance, rate, seconds = np.random.default_rng(24), 22050, 31
    count = seconds * rate
    busy = showers(chance, count, rate, 0.22)
    sound = np.stack([shaped(chance, count, rate, band(220.0, 2300.0, 0.9)) for _ in range(2)]) * busy * 0.16
    modes = np.sort(np.exp(chance.uniform(np.log(300.0), np.log(4600.0), 60)))

    def ping(chance):
        # A sheet has its own tones, and each drop wakes some of those near one another.
        first = chance.integers(0, len(modes) - 8)
        length = int(0.16 * rate)
        samples = np.zeros(length)
        for mode in modes[first + chance.choice(8, 4, replace=False)]:
            one = ring(rate, mode, 0.010 + 0.022 * chance.random() * (900.0 / mode) ** 0.4, 6.28 * chance.random())[:length]
            samples[:len(one)] += one * (900.0 / mode) ** 0.45
        samples[:30] += chance.standard_normal(30) * np.exp(-np.arange(30) / 8.0)
        return samples, 0.4 * np.exp(0.85 * chance.standard_normal())
    scatter(sound, chance, 300 * seconds, ping, busy=busy)
    write('rain_metal', sound, rate, 0.8, level=-23.0)


# --- wind and sand ---

def howl(chance, count, rate, low, high, narrow, seconds):
    """Noise through a gap whose size keeps changing: a band that wanders, made of short overlapping pieces."""
    way = shaped(chance, count, rate, lambda f: np.exp(-(f * seconds) ** 2))
    middle = np.exp(np.log(low) + (np.log(high) - np.log(low)) * (0.5 + 0.5 * np.tanh(0.8 * way)))
    size = 4096
    hop = size // 4
    pieces = int(np.ceil(count / hop))
    sound, window = np.zeros(count), np.hanning(size + 1)[:size]
    f = np.fft.rfftfreq(size, 1.0 / rate)
    for i in range(pieces):
        start = i * count // pieces
        centre = middle[(start + size // 2) % count]
        spectrum = np.fft.rfft(chance.standard_normal(size)) * np.exp(-0.5 * ((f - centre) / (centre * narrow)) ** 2)
        sound[(start + np.arange(size)) % count] += np.fft.irfft(spectrum, size) * window
    return sound / np.sqrt(np.mean(sound * sound))


def wind_light():
    chance, rate = np.random.default_rng(31), 11025
    count = 53 * rate
    body = [shaped(chance, count, rate, lambda f: band(70.0, 420.0, 1.0)(f) * (f / 100.0) ** -0.5) for _ in range(2)]
    gust = slow(chance, count, rate, 3.0, 0.26) * slow(chance, count, rate, 11.0, 0.34)
    sound = np.stack([0.8 * body[side] * gust + 0.4 * howl(chance, count, rate, 260.0, 620.0, 0.35, 2.5) * gust ** 1.5 for side in range(2)])
    write('wind_light', sound, rate, 0.75, level=-25.0)


def wind_strong():
    chance, rate = np.random.default_rng(32), 16000
    count = 59 * rate
    gust = slow(chance, count, rate, 2.2, 0.30) * slow(chance, count, rate, 8.0, 0.32)
    whistle = howl(chance, count, rate, 420.0, 1050.0, 0.07, 2.0) * gust ** 2.5
    sound = []
    for side in range(2):
        body = shaped(chance, count, rate, lambda f: band(45.0, 700.0, 0.8)(f) * (f / 100.0) ** -0.45)
        flutter = slow(chance, count, rate, 0.16, 0.22)
        sound.append(body * gust * flutter + 0.5 * howl(chance, count, rate, 300.0, 900.0, 0.3, 1.4) * gust ** 1.6 + 0.16 * whistle)
    write('wind_strong', np.stack(sound), rate, 0.85, level=-20.0)


def sand():
    chance, rate, seconds = np.random.default_rng(33), 32000, 43
    count = seconds * rate
    gust = slow(chance, count, rate, 1.3, 0.25) * slow(chance, count, rate, 7.0, 0.30)
    sound = np.stack([shaped(chance, count, rate, band(1900.0, 7000.0, 1.2)) * slow(chance, count, rate, 0.05, 0.30) * gust ** 1.4 * 0.45 +
                      shaped(chance, count, rate, lambda f: band(80.0, 600.0, 0.9)(f) * (f / 100.0) ** -0.4) * gust for _ in range(2)])
    scatter(sound, chance, 1500 * seconds, drop(rate, 2200.0, 9000.0, 0.2, 0.8), busy=gust ** 1.5)
    write('sand', sound, rate, 0.8, level=-20.0)


# --- steps in snow: thousands of crystals that break ---

def crunch(name, seed, seconds, presses, rate=32000):
    chance = np.random.default_rng(seed)
    count = int(seconds * rate)
    sound = np.zeros(count)
    for at, length, loud, grains in presses:
        starts = at + length * chance.beta(1.6, 2.6, grains)
        for start in starts:
            frequency = np.exp(chance.normal(np.log(2300.0), 0.5))
            decay = 0.0006 + 0.0022 * chance.random()
            t = np.arange(int(6.0 * decay * rate)) / rate
            grain = (np.sin(2.0 * np.pi * frequency * t + 6.28 * chance.random()) + 0.6 * chance.standard_normal(len(t))) * np.exp(-t / decay)
            place = int(start * rate)
            room = min(len(grain), count - place)
            if room > 0:
                sound[place:place + room] += grain[:room] * loud * chance.lognormal(0.0, 0.7)
        # What gives way under it: a dull push, and the creak of packed snow.
        t = np.arange(count) / rate - at
        push = np.where(t > 0.0, np.sin(2.0 * np.pi * 95.0 * t) * np.exp(-t / 0.035) * np.minimum(1.0, t / 0.006), 0.0)
        creak = shaped(chance, count, rate, band(700.0, 1500.0, 3.0)) * np.where((t > 0.0) & (t < length), np.sin(np.pi * np.clip(t / length, 0.0, 1.0)) ** 2, 0.0)
        creak *= 1.0 + 0.8 * np.sin(2.0 * np.pi * (70.0 + 40.0 * chance.random()) * t)
        sound += loud * (1.1 * push + 0.55 * creak)
    sound *= np.minimum(1.0, (seconds - np.arange(count) / rate) / 0.05)
    write(name, sound, rate, 0.9, 0.9995)


def steps():
    for i in range(4):
        chance = np.random.default_rng(400 + i)
        second = 0.13 + 0.03 * chance.random()
        crunch('step_snow%d' % (i + 1), 41 + i, 0.42, [(0.004, 0.13, 1.0, 260), (second, 0.17, 0.7 + 0.2 * chance.random(), 240)])
    for i in range(2):
        crunch('prone_snow%d' % (i + 1), 51 + i, 0.75, [(0.01, 0.45, 0.6, 420), (0.25, 0.42, 0.7, 380)])


def thunders():
    for i in range(3):
        thunder('thunder_near%d' % (i + 1), 61 + i, 8.0, 22050, 90.0 + 130.0 * i, 6000.0)
        thunder('thunder_middle%d' % (i + 1), 71 + i, 10.0, 11025, 1000.0 + 350.0 * i, 700.0)
        thunder('thunder_far%d' % (i + 1), 81 + i, 12.0, 11025, 3200.0 + 900.0 * i, 170.0)


MAKERS = [thunders, rain_light, rain_heavy, rain_roof, rain_metal, wind_light, wind_strong, sand, steps]

if __name__ == '__main__':
    for maker in MAKERS:
        if len(sys.argv) < 2 or maker.__name__ in sys.argv[1:]:
            maker()
