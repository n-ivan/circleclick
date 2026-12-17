import { createHash } from 'node:crypto';
import { readFileSync, readdirSync } from 'node:fs';
import { join, relative } from 'node:path';
import { parseArgs } from 'node:util';
import { version } from './version.mjs';
import { DICTIONARY_TABLE, MATERIAL_ANIMATIONS, readPictureBanner } from './animate_banner.mjs';

function check(condition, message) {
  if (!condition) throw new Error(message);
}

function slice(data, offset, size) {
  check(offset >= 0 && offset + size <= data.length, 'truncated container');
  return data.subarray(offset, offset + size);
}

function findContent(cia) {
  const align = n => Math.ceil(n / 64) * 64;
  check(cia.readUInt32LE(0) === 0x2020 && cia.readUInt32LE(4) === 0, 'unexpected CIA header');
  check(cia[0x20] === 0x80, 'missing primary CIA content');
  let start = align(align(0x2020) + cia.readUInt32LE(8));
  for (const [name, field, offset] of [['ticket', 12, 0xa6], ['title metadata', 16, 0x9c]]) {
    const section = slice(cia, start, cia.readUInt32LE(field));
    // makerom prefixes each signed body with a 0x140-byte RSA-2048/SHA-256 block.
    check(section.readUInt32BE(0) === 0x10004, 'unexpected signature type in ' + name);
    const packed = section.readUInt16BE(0x140 + offset);
    const actual = [packed >> 10, (packed >> 4) & 63, packed & 15].join('.');
    check(actual === version, `${name} version ${actual}, expected ${version}`);
    start = align(start + section.length);
  }
  const content = slice(cia, start, Number(cia.readBigUInt64LE(0x18)));
  check(content.toString('latin1', 0x100, 0x104) === 'NCCH', 'invalid NCCH');
  return content;
}

function verifyExeFS(exefs, icon, banner) {
  const files = new Map();
  for (let entry = 0; entry < 10 * 16; entry += 16) {
    if (!exefs[entry]) continue;
    const name = exefs.toString('latin1', entry, entry + 8).replace(/\0+$/, '');
    files.set(name, slice(exefs, 0x200 + exefs.readUInt32LE(entry + 8), exefs.readUInt32LE(entry + 12)));
  }
  check(files.get('.code')?.length, 'CIA has no executable code');
  check(icon.toString('latin1', 0, 4) === 'SMDH' && files.get('icon')?.equals(icon), 'SMDH mismatch');
  check(banner.toString('latin1', 0, 4) === 'CBMD' && files.get('banner')?.equals(banner), 'banner mismatch');
}

function verifyRomFS(romfs, root) {
  check(romfs.toString('latin1', 0, 4) === 'IVFC', 'CIA has no RomFS');
  const files = readdirSync(root, { recursive: true, withFileTypes: true }).filter(file => file.isFile());
  check(files.length, 'source RomFS is empty');
  for (const file of files) {
    const path = join(file.parentPath, file.name);
    check(romfs.includes(Buffer.from(file.name, 'utf16le')) && romfs.includes(readFileSync(path)),
      'missing RomFS payload for ' + relative(root, path));
  }
  return files.length;
}

function verifyMotion(banner) {
  const model = readPictureBanner(banner);
  const pointer = address => address + model.readInt32LE(address);
  const entry = DICTIONARY_TABLE + MATERIAL_ANIMATIONS * 8;
  check(model.readUInt32LE(entry) === 1, 'missing material animation');
  const animation = pointer(pointer(entry + 4) + 40);
  check(model.toString('latin1', animation, animation + 4) === 'CANM', 'missing animation data');
  const frames = model.readFloatLE(animation + 20);
  check(model.readUInt32LE(animation + 16) === 1 && frames > 0 && model.readUInt32LE(animation + 24) === 1,
    'invalid animation loop');

  const element = pointer(pointer(animation + 28) + 40);
  const curve = pointer(pointer(element + 24) + 20);
  const count = model.readUInt32LE(curve + 12);
  const first = curve + 20;
  const last = first + (count - 1) * 16;
  check(count >= 3 && model.readFloatLE(first) === 0 && model.readFloatLE(last) === frames,
    'missing loop endpoints');
  const initial = model.readFloatLE(first + 4);
  let moves = false;
  for (let key = first + 16; key < last; key += 16) {
    const offset = model.readFloatLE(key + 4);
    check(Number.isFinite(offset), 'invalid motion offset');
    if (offset !== initial) moves = true;
  }
  check(moves && model.readFloatLE(last + 4) === initial, 'missing motion');
  return frames;
}

function verify(cia, icon, banner, romfs, animated) {
  const content = findContent(cia);
  const title = content.readBigUInt64LE(0x118).toString(16).toUpperCase().padStart(16, '0');
  check(title === '000400000F8C1700', 'unexpected title ID ' + title);
  check(content[0x18d] & 2, 'NCCH is non-executable');
  check(content[0x18f] & 4, 'NCCH is encrypted');
  const priority = content[0x40f];
  check(priority >= 32 && priority < 64, 'invalid application thread priority ' + priority);

  // Bit 20 on a range's end descriptor enables caching, which can hide DSP buffer updates.
  const caps = Array.from({ length: 28 }, (_, i) => content.readUInt32LE(0x570 + 4 * i));
  for (const start of [0x1ff50000, 0x1ff70000]) {
    const first = 0xff800000 + (start >>> 12);
    check(caps.some((cap, i) => cap === first && caps[i + 1] === first + 8),
      'DSP memory at 0x' + start.toString(16) + ' must be mapped as uncached read/write I/O');
  }

  const unit = 512 * 2 ** content[0x18e];
  const section = field => slice(content, content.readUInt32LE(field) * unit, content.readUInt32LE(field + 4) * unit);
  const logo = section(0x198);
  check(logo.length === 8192 && logo.equals(readFileSync(new URL('circleclick.lz11', import.meta.url))),
    'missing or incorrect native launch logo');
  check(createHash('sha256').update(logo).digest().equals(content.subarray(0x130, 0x150)), 'launch logo hash mismatch');
  verifyExeFS(section(0x1a0), icon, banner);
  const count = verifyRomFS(section(0x1b0), romfs);
  console.log(`Verified CIA ${title} v${version}, executable, launch logo, icon, banner and ${count} RomFS files.`);
  if (animated) console.log(`Verified ${verifyMotion(banner)} looping banner animation frames.`);
}

try {
  const { positionals, values } = parseArgs({ allowPositionals: true, options: { animated: { type: 'boolean' } } });
  check(positionals.length === 4, 'usage: node verify_cia.mjs CIA ICON BANNER ROMFS [--animated]');
  const [cia, icon, banner, romfs] = positionals;
  verify(readFileSync(cia), readFileSync(icon), readFileSync(banner), romfs, values.animated);
} catch (error) {
  console.error('CIA check failed:', error.message);
  process.exitCode = 1;
}
