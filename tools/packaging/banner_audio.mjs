// Generate CircleClick's original HOME Menu cue as 16-bit PCM.
import { writeFileSync } from 'node:fs';

const RATE = 22050;
const DURATION = 0.64;
const NOTES = [[0, 523.25], [0.10, 659.25], [0.20, 783.99], [0.34, 1046.50]];
const PCM_HEADER_SIZE = 44;

function roundEven(value) {
  const lower = Math.floor(value);
  return value - lower === 0.5 && lower % 2 === 0 ? lower : Math.round(value);
}

function makeWav() {
  const samples = Math.round(RATE * DURATION);
  const bytes = samples * 2;
  const wav = Buffer.alloc(PCM_HEADER_SIZE + bytes);
  wav.write('RIFF', 0, 'ascii');
  wav.writeUInt32LE(36 + bytes, 4);
  wav.write('WAVEfmt ', 8, 'ascii');
  wav.writeUInt32LE(16, 16);
  wav.writeUInt16LE(1, 20);
  wav.writeUInt16LE(1, 22);
  wav.writeUInt32LE(RATE, 24);
  wav.writeUInt32LE(RATE * 2, 28);
  wav.writeUInt16LE(2, 32);
  wav.writeUInt16LE(16, 34);
  wav.write('data', 36, 'ascii');
  wav.writeUInt32LE(bytes, 40);

  for (let index = 0; index < samples; ++index) {
    const time = index / RATE;
    let value = 0;
    for (const [start, frequency] of NOTES) {
      const age = time - start;
      if (age < 0 || age >= 0.29) continue;
      const attack = Math.min(age / 0.009, 1);
      const decay = (1 - age / 0.29) ** 3;
      const phase = 2 * Math.PI * frequency * age;
      const tone = Math.sin(phase) + 0.23 * Math.sin(2 * phase);
      value += 0.17 * attack * decay * tone;
    }
    wav.writeInt16LE(roundEven(value * 32767), PCM_HEADER_SIZE + index * 2);
  }
  return wav;
}

try {
  if (process.argv.length !== 3) throw new Error('usage: node banner_audio.mjs output');
  writeFileSync(process.argv[2], makeWav());
} catch (error) {
  console.error('Banner audio generation failed:', error.message);
  process.exitCode = 1;
}
