// Add a looping material animation to bannertool's picture banner.
import { readFileSync, writeFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const CGFX_HEADER_SIZE = 0x14;
const DICTIONARY_COUNT = 16;
export const DICTIONARY_TABLE = 0x1c;
export const MATERIAL_ANIMATIONS = 10;

const FRAMES = 120;
const KEYFRAMES = [[0, 0], [36, 0.036], [84, -0.028], [FRAMES, 0]];
const CGFX_HEADER = Buffer.from('43474658fffe140000000005', 'hex');

function decompressLz11(source) {
  if (source[0] !== 0x11) throw new Error('expected an LZ11-compressed CGFX model');
  let size = source.readUIntLE(1, 3);
  let cursor = 4;
  if (size === 0) {
    size = source.readUInt32LE(cursor);
    cursor += 4;
  }

  const output = Buffer.alloc(size);
  let written = 0;
  const next = () => source.readUInt8(cursor++);
  while (written < size) {
    const flags = next();
    for (let bit = 7; bit >= 0 && written < size; --bit) {
      if (!(flags & (1 << bit))) {
        output[written++] = next();
        continue;
      }

      const first = next();
      let second = next();
      const mode = first >> 4;
      let length, last;
      if (mode === 0) {
        length = (((first & 15) << 4) | (second >> 4)) + 17;
        last = next();
      } else if (mode === 1) {
        const third = next();
        last = next();
        length = (((first & 15) << 12) | (second << 4) | (third >> 4)) + 273;
        second = third;
      } else {
        length = mode + 1;
        last = second;
        second = first;
      }

      const distance = (((second & 15) << 8) | last) + 1;
      if (distance > written || written + length > size) {
        throw new Error('invalid LZ11 back-reference');
      }
      for (let remaining = length; remaining > 0; --remaining) {
        output[written] = output[written - distance];
        ++written;
      }
    }
  }
  return output;
}

export function readPictureBanner(banner) {
  if (banner.toString('latin1', 0, 4) !== 'CBMD') {
    throw new Error('expected a CBMD picture banner');
  }
  return decompressLz11(banner.subarray(banner.readUInt32LE(8)));
}

function setPointer(data, address, target) {
  data.writeInt32LE(target - address, address);
}

function writeDictionary(data, address, name, value) {
  const end = data.indexOf(0, name);
  const referenceBit = 8 * (end - name - 1) + 31 - Math.clz32(data[end - 1]);
  data.write('DICT', address, 'ascii');
  data.writeUInt32LE(44, address + 4);
  data.writeUInt32LE(1, address + 8);
  data.writeUInt32LE(0xffffffff, address + 12);
  data.writeUInt16LE(1, address + 16);
  data.writeUInt32LE(referenceBit, address + 28);
  data.writeUInt16LE(1, address + 34);
  setPointer(data, address + 36, name);
  setPointer(data, address + 40, value);
}

function animate(picture) {
  const tableEnd = DICTIONARY_TABLE + DICTIONARY_COUNT * 8;
  const material = DICTIONARY_TABLE + MATERIAL_ANIMATIONS * 8;
  if (picture.length < tableEnd || !picture.subarray(0, 12).equals(CGFX_HEADER) ||
      picture.toString('latin1', CGFX_HEADER_SIZE, CGFX_HEADER_SIZE + 4) !== 'DATA' ||
      picture.readUInt32LE(material) || picture.readUInt32LE(material + 4)) {
    throw new Error('unsupported bannertool picture model');
  }

  const dictionary = tableEnd;
  const animation = dictionary + 44;
  const elements = animation + 40;
  const element = elements + 44;
  const track = element + 28;
  const curve = track + 24;
  const end = curve + 20 + KEYFRAMES.length * 16;
  const added = Math.ceil((end - tableEnd) / 128) * 128;

  // Relative pointers inside the original model stay valid. Keep IMAG aligned.
  const data = Buffer.alloc(picture.length + added);
  picture.copy(data, 0, 0, tableEnd);
  picture.copy(data, tableEnd + added, tableEnd);
  for (let entry = DICTIONARY_TABLE + 4; entry < tableEnd; entry += 8) {
    const offset = picture.readInt32LE(entry);
    if (offset) setPointer(data, entry, entry + offset + added);
  }
  data.writeUInt32LE(data.length, 0x0c);
  data.writeUInt32LE(picture.readUInt32LE(0x18) + added, 0x18);

  const findName = (name) => {
    const offset = data.indexOf(name + '\0', end);
    if (offset < 0) throw new Error(`missing CGFX name ${name}`);
    return offset;
  };
  const modelName = findName('COMMON');
  const groupName = findName('MaterialAnimation');
  const channelName = findName('Materials["mt_banner"].TextureCoordinators[0].Translate');

  data.writeUInt32LE(1, material);
  setPointer(data, material + 4, dictionary);
  writeDictionary(data, dictionary, modelName, animation);
  data.write('CANM', animation, 'ascii');
  data.writeUInt32LE(0x05000000, animation + 4);
  setPointer(data, animation + 8, modelName);
  setPointer(data, animation + 12, groupName);
  data.writeUInt32LE(1, animation + 16);
  data.writeFloatLE(FRAMES, animation + 20);
  data.writeUInt32LE(1, animation + 24);
  setPointer(data, animation + 28, elements);
  writeDictionary(data, elements, channelName, element);

  // The U channel stays at zero. The V channel carries the animation.
  data.writeUInt32LE(1, element);
  setPointer(data, element + 4, channelName);
  setPointer(data, element + 8, channelName);
  data.writeUInt32LE(3, element + 16);
  setPointer(data, element + 24, track);
  data.writeFloatLE(FRAMES, track + 4);
  data.writeUInt32LE(4, track + 12);
  data.writeUInt32LE(1, track + 16);
  setPointer(data, track + 20, curve);
  data.writeFloatLE(FRAMES, curve + 4);
  data.writeUInt32LE(8, curve + 8);
  data.writeUInt32LE(KEYFRAMES.length, curve + 12);
  data.writeFloatLE(1 / FRAMES, curve + 16);
  for (const [index, [frame, value]] of KEYFRAMES.entries()) {
    const key = curve + 20 + index * 16;
    data.writeFloatLE(frame, key);
    data.writeFloatLE(value, key + 4);
  }
  return data;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const [input, output] = process.argv.slice(2);
  try {
    if (process.argv.length !== 4) throw new Error('usage: node animate_banner.mjs picture_banner output');
    writeFileSync(output, animate(readPictureBanner(readFileSync(input))));
  } catch (error) {
    console.error('Banner animation failed:', error.message);
    process.exitCode = 1;
  }
}
