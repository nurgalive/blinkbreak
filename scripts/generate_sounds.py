#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

"""Generate the sounds BlinkBreak can play when a break ends (resources/sounds/*.wav).

Every sound is a sum of decaying sine waves, so there is no recording and no third-party license.
The result is the same on every run. All sounds get the same loudness, measured with the
A-weighting that follows how sensitive the ear is to a pitch, and stay quiet on purpose: Windows
cannot play them at a lower volume.

Run it without arguments after a change here and commit the WAV files; the build only reads them.
A new sound also needs a line in resources/sounds.rc and in src/core/break_sounds.hpp.
"""

import array
import math
import pathlib
import sys
import wave

RATE = 22050
# The loudest 100 ms of every sound, as A-weighted RMS relative to full scale: about half as loud
# (6 dB less) as the notification sound of Windows 11.
LOUDNESS = 0.055
OUTPUT = pathlib.Path(__file__).resolve().parent.parent / "resources" / "sounds"

# A partial is (frequency ratio, level, decay ratio). The decay is the time in seconds in which a
# note falls to 37 %; a partial's own decay is that times its ratio.
SOFT = [(1, 1.0, 1.0), (2, 0.22, 0.6), (3, 0.06, 0.4)]
BELL = [(0.5, 0.25, 1.3), (1, 1.0, 1.0), (1.19, 0.3, 0.8), (1.5, 0.15, 0.6), (2, 0.35, 0.6),
        (2.74, 0.15, 0.4), (3.76, 0.07, 0.25)]
WOOD = [(1, 1.0, 1.0), (3.93, 0.22, 0.3), (9.5, 0.05, 0.12)]
# Pairs of almost equal pitches beat against each other, which makes a bowl sing.
BOWL = [(1, 1.0, 1.0), (1.006, 0.6, 1.0), (2.71, 0.4, 0.7), (2.722, 0.25, 0.7), (5.15, 0.1, 0.4)]
STRING = [(k, 1.0 / k**1.7, 1.0 / k**0.7) for k in range(1, 7)]

C4, C5, E5, G5, B5, C6 = 261.63, 523.25, 659.26, 783.99, 987.77, 1046.50

# name: (length in s, attack in s, decay in s, partials, [(start in s, pitch in Hz, level)])
SOUNDS = {
    "chime": (1.5, 0.008, 0.40, SOFT, [(0.0, E5, 1.0), (0.2, B5, 0.8)]),
    "bell": (2.0, 0.004, 0.55, BELL, [(0.0, G5, 1.0)]),
    "marimba": (0.9, 0.003, 0.16, WOOD, [(0.0, C5, 1.0), (0.13, E5, 0.9), (0.26, G5, 0.9)]),
    "bowl": (3.0, 0.050, 0.95, BOWL, [(0.0, C4, 1.0)]),
    "harp": (1.5, 0.003, 0.38, STRING,
             [(0.0, C5, 0.9), (0.1, E5, 0.9), (0.2, G5, 0.9), (0.3, C6, 1.0)]),
}


def a_weight(frequency: float) -> float:
    """The A-weighting of IEC 61672 as a factor, 1 at 1 kHz."""
    f2 = frequency * frequency
    response = (12194.0**2 * f2 * f2) / (
        (f2 + 20.6**2) * math.sqrt((f2 + 107.7**2) * (f2 + 737.9**2)) * (f2 + 12194.0**2))
    return response * 1.2589


def render(sound: tuple, weighted: bool) -> list[float]:
    """Adds up the partials of every note; with `weighted`, as loud as the ear takes them."""
    length, attack, decay, partials, notes = sound
    samples = [0.0] * int(length * RATE)
    for start, pitch, note_level in notes:
        first = int(start * RATE)
        for ratio, level, decay_ratio in partials:
            frequency = pitch * ratio
            gain = note_level * level * (a_weight(frequency) if weighted else 1.0)
            step = 2 * math.pi * frequency / RATE
            fall = -1.0 / (decay * decay_ratio * RATE)
            for i in range(len(samples) - first):
                rise = min(1.0, i / (attack * RATE))
                samples[first + i] += gain * rise * math.exp(i * fall) * math.sin(step * i)
    # The end fades to silence, so the cut does not click.
    fade = int(0.15 * RATE)
    for i in range(fade):
        samples[-1 - i] *= i / fade
    return samples


def loudest_rms(samples: list[float]) -> float:
    window = RATE // 10
    return max(math.sqrt(sum(s * s for s in samples[i:i + window]) / window)
               for i in range(0, len(samples) - window + 1, window // 2))


def main() -> int:
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for name, sound in SOUNDS.items():
        gain = LOUDNESS / loudest_rms(render(sound, weighted=True))
        samples = [s * gain for s in render(sound, weighted=False)]
        peak = max(abs(s) for s in samples)
        if peak >= 1.0:
            print(f"{name}: too loud, the peak is {peak:.2f}", file=sys.stderr)
            return 1
        data = array.array("h", (round(s * 32767) for s in samples))
        if sys.byteorder == "big":
            data.byteswap()
        path = OUTPUT / f"{name}.wav"
        with wave.open(str(path), "wb") as file:
            file.setnchannels(1)
            file.setsampwidth(2)
            file.setframerate(RATE)
            file.writeframes(data.tobytes())
        print(f"{path.name}: {len(samples) / RATE:.1f} s, {path.stat().st_size // 1024} KB, "
              f"peak {peak:.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
