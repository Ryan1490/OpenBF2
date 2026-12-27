# [CHOSEN, not recovered] docs/stun.md, docs/suppression.md. Makes what rings in the ears of a player out of numbers: Code/Shaders/openbf2_ringing.wav, openbf2_heartbeat.wav and
# openbf2_pressed.wav are what it writes, and the same each time.  python tools/feel/sounds.py   Nothing but Python is needed, and the engine is built without it.
# Each one is a loop: everything in it goes round a whole number of times, so that its end is its beginning.
import math
import os
import random
import struct
import wave

FOLDER = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Code', 'Shaders')
RATE = 22050


def write(name, sound, loud):
    most = max(abs(x) for x in sound)
    with wave.open(os.path.join(FOLDER, 'openbf2_%s.wav' % name), 'wb') as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b''.join(struct.pack('<h', int(round(32767.0 * loud * x / most))) for x in sound))
    print('%-10s %.1f s, %.1f dB on the average' % (name, len(sound) / RATE, 20.0 * math.log10(loud / most * math.sqrt(sum(x * x for x in sound) / len(sound)))))


def tones(seconds, parts):
    """parts: turns in the whole loop, how loud, phase."""
    count = int(seconds * RATE)
    sound = [0.0] * count
    for turns, loud, phase in parts:
        step = 2.0 * math.pi * turns / count
        for i in range(count):
            sound[i] += loud * math.sin(step * i + phase)
    return sound


def rush(chance, seconds, low, high, loud, count):
    """Noise between two frequencies, out of so many tones."""
    parts = []
    for _ in range(count):
        hertz = low * (high / low) ** chance.random()
        parts.append((round(hertz * seconds), loud * chance.uniform(0.4, 1.0) / math.sqrt(count) * (low / hertz) ** 0.35, chance.uniform(0.0, 2.0 * math.pi)))
    return tones(seconds, parts)


def thump(sound, at, hertz, seconds, loud):
    """One beat: a low blow whose tone falls."""
    for i in range(int(6.0 * seconds * RATE)):
        t = i / RATE
        sound[(int(at * RATE) + i) % len(sound)] += loud * math.sin(2.0 * math.pi * hertz * (t - 0.45 * t * t / (t + seconds))) * math.exp(-t / seconds) * min(1.0, t / 0.006)


def ringing():
    # Two high tones that beat against each other, a third one far above, and a breath of air. No recording has it: every ear rings at a pitch of its own.
    seconds = 4.0
    sound = tones(seconds, [(4210 * 4, 0.60, 0.0), (4210 * 4 + 5, 0.34, 1.0), (4212 * 4 + 1, 0.22, 2.1), (6316 * 4, 0.16, 0.4), (6316 * 4 + 3, 0.10, 2.0), (2105 * 4 + 1, 0.05, 0.9)])
    air = rush(random.Random(7), seconds, 3000.0, 7000.0, 0.16, 90)
    write('ringing', [a + b for a, b in zip(sound, air)], 0.55)


def heartbeat():
    seconds = 4.0
    sound = rush(random.Random(11), seconds, 45.0, 160.0, 0.05, 60)
    for beat in range(4):
        thump(sound, 0.05 + beat, 62.0, 0.055, 1.0)
        thump(sound, 0.33 + beat, 78.0, 0.040, 0.6)
    write('heartbeat', sound, 0.85)


def pressed():
    # The blood in his ears, and a heart that runs.
    seconds = 4.0
    chance = random.Random(19)
    low, high = rush(chance, seconds, 50.0, 220.0, 0.5, 160), rush(chance, seconds, 350.0, 1100.0, 0.12, 90)
    count = len(low)
    sound = [(a + b) * (1.0 + 0.35 * math.sin(2.0 * math.pi * 2.0 * i / count) + 0.2 * math.sin(2.0 * math.pi * 7.0 * i / count + 1.0)) for i, (a, b) in enumerate(zip(low, high))]
    for beat in range(9):
        thump(sound, 0.02 + beat * seconds / 9.0, 58.0, 0.045, 0.55)
        thump(sound, 0.17 + beat * seconds / 9.0, 72.0, 0.032, 0.3)
    write('pressed', sound, 0.8)


if __name__ == '__main__':
    ringing()
    heartbeat()
    pressed()
