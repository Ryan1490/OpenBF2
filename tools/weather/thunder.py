# [CHOSEN, not recovered] docs/weather.md. Makes the thunder of the weather out of numbers: Code/Shaders/openbf2_thunder_*.wav
# are what it writes, and the same each time.  python tools/weather/thunder.py
import array
import math
import os
import random
import wave

RATE = 22050
FOLDER = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Code', 'Shaders')


def clap(sound, chance, start, attack, length, low, high, size):
    """Noise between two frequencies that swells up in `attack` seconds and dies away in `length`."""
    take = 1.0 - math.exp(-2.0 * math.pi * high / RATE)
    leave = 1.0 - math.exp(-2.0 * math.pi * low / RATE)
    first = second = third = under = 0.0
    begin = int(start * RATE)
    loud = size * (RATE / 2.0 / high) ** 0.5        # what the filter takes away
    for i in range(begin, min(len(sound), begin + int(7.0 * length * RATE))):
        first += take * (chance.gauss(0.0, 1.0) - first)
        second += take * (first - second)
        third += take * (second - third)
        under += leave * (third - under)
        after = (i - begin) / RATE
        sound[i] += (third - under) * loud * (1.0 - math.exp(-after / attack)) * math.exp(-after / length)


def thunder(name, seed, seconds, claps, low, high, attack, crack):
    chance = random.Random(seed)
    sound = [0.0] * int(seconds * RATE)
    # A bolt is kilometres long: its pieces are heard one after the other.
    for i in range(claps):
        start = chance.random() ** 1.6 * seconds * 0.62
        size = (0.35 + 0.65 * chance.random()) * math.exp(-start / (seconds * 0.4))
        clap(sound, chance, start, attack, 0.25 + 0.9 * chance.random(), low, high * (0.5 + chance.random()), size)
    for i in range(26 if crack else 0):
        start = 0.02 + 0.5 * chance.random() ** 2.2
        clap(sound, chance, start, 0.0004, 0.008 + 0.05 * chance.random(), 180.0, 5200.0,
             (0.7 + 1.3 * chance.random()) * math.exp(-start * 2.0))
    loud = sorted(abs(value) for value in sound)[int(0.997 * len(sound))]
    for i, value in enumerate(sound):
        ends = min(1.0, (seconds - i / RATE) / (0.35 * seconds))
        sound[i] = math.tanh(1.5 * value / loud * ends)
    most = max(abs(value) for value in sound)
    samples = array.array('h', (int(round(value / most * 0.94 * 32767)) for value in sound))
    with wave.open(os.path.join(FOLDER, 'openbf2_thunder_%s.wav' % name), 'wb') as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(samples.tobytes())
    print(name, '%.1f s' % seconds)


thunder('near', 11, 6.0, 22, 28.0, 900.0, 0.010, True)
thunder('middle', 12, 7.5, 26, 26.0, 330.0, 0.060, False)
thunder('far', 13, 9.0, 22, 24.0, 130.0, 0.250, False)
