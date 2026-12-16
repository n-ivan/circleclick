"""Generate CircleClick's original HOME Menu cue as 16-bit PCM."""

import argparse
import math
import struct
import wave
from pathlib import Path


RATE = 22050
DURATION = 0.64
NOTES = ((0.00, 523.25), (0.10, 659.25), (0.20, 783.99), (0.34, 1046.50))


def cue():
    samples = bytearray()
    for index in range(round(RATE * DURATION)):
        time = index / RATE
        value = 0.0
        for start, frequency in NOTES:
            age = time - start
            if 0.0 <= age < 0.29:
                attack = min(age / 0.009, 1.0)
                decay = (1.0 - age / 0.29) ** 3
                phase = math.tau * frequency * age
                tone = math.sin(phase) + 0.23 * math.sin(2 * phase)
                value += 0.17 * attack * decay * tone
        samples.extend(struct.pack("<h", round(value * 32767)))
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with wave.open(str(args.output), "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(cue())


if __name__ == "__main__":
    main()
