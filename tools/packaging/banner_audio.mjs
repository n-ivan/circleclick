// Generate the silent 16-bit PCM track that a HOME Menu banner requires.
import { writeFileSync } from 'node:fs';

const RATE = 22050;
const DURATION = 0.64;
const PCM_HEADER_SIZE = 44;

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
  return wav;
}

try {
  if (process.argv.length !== 3) throw new Error('usage: node banner_audio.mjs output');
  writeFileSync(process.argv[2], makeWav());
} catch (error) {
  console.error('Banner audio generation failed:', error.message);
  process.exitCode = 1;
}
