"""Make the game's sounds from scratch (no samples), as 16-bit mono WAV:

  assets/audio/coin.wav    a coin chime: two quick bright notes, falling away
  assets/audio/siren.wav   an ambulance siren: a wail rising and falling,
                           made to loop without a click

(The background music is your own songs, in assets/audio/music/.)

    python tools/make_sounds.py

Any of them can be swapped for another sound by putting a WAV file of the
same name in assets/audio/.
"""
import os
import wave

import numpy as np

RATE = 22050
OUT = os.path.join(os.path.dirname(__file__), '..', 'assets', 'audio')


def save(name, samples, peak=0.9):
    samples = np.asarray(samples, dtype=np.float64)
    samples = samples / max(1e-9, np.abs(samples).max()) * peak
    data = (samples * 32767).astype('<i2').tobytes()
    with wave.open(os.path.join(OUT, name), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(data)
    print(f'{name}: {len(samples) / RATE:.2f} s, {len(data) // 1024} KB')


def square(phase, duty=0.5):
    return np.where((phase % 1.0) < duty, 1.0, -1.0)


def note_hz(n):
    """MIDI note number to Hz."""
    return 440.0 * 2.0 ** ((n - 69) / 12.0)


def coin():
    # Two notes a fifth-and-octave apart (B5 then E6), square waves with a
    # fast decay, the second ringing longer.
    t1 = np.arange(int(0.07 * RATE)) / RATE
    t2 = np.arange(int(0.32 * RATE)) / RATE
    a = square(note_hz(83) * t1, 0.25) * np.exp(-t1 * 18)
    b = square(note_hz(88) * t2, 0.25) * np.exp(-t2 * 9)
    attack = np.minimum(1.0, np.arange(len(b)) / (0.004 * RATE))
    return np.concatenate([a, b * attack])


def siren():
    # A wail: the pitch rises from 650 to 1450 Hz and falls back over 3 s,
    # twice per loop. The frequency is scaled so the loop holds a whole
    # number of cycles, so it repeats without a click.
    seconds = 6.0
    t = np.arange(int(seconds * RATE)) / RATE
    sweep = 0.5 - 0.5 * np.cos(2 * np.pi * t / 3.0)
    freq = 650.0 + 800.0 * sweep
    phase = np.cumsum(freq) / RATE
    phase *= np.round(phase[-1]) / phase[-1]
    tone = np.sin(2 * np.pi * phase) + 0.35 * np.sin(4 * np.pi * phase) + 0.15 * np.sin(6 * np.pi * phase)
    return tone


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    save('coin.wav', coin(), 0.8)
    save('siren.wav', siren(), 0.8)
