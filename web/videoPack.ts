import { formats, maxFrames, type Quality } from './video';

const sector = 512, tile = 32, keyInterval = 8;
const padded = (size: number) => Math.ceil(size / sector) * sector;

// CCV2 stores GPU-native ETC1 tiles. A full-sized record resets the chain;
// shorter records contain a changed-tile bitmap followed by the changed tiles.
// Keep at most one second or so of output in JS memory before making a Blob.
export class VideoPack {
  private readonly header: Uint8Array<ArrayBuffer>;
  private readonly previous: Uint8Array<ArrayBuffer>;
  private readonly packet: Uint8Array<ArrayBuffer>;
  private readonly parts: Blob[] = [];
  private readonly pending = new Uint8Array(1024 * 1024);
  private used = 0;
  private size: number;
  private index = 0;

  constructor(quality: Quality, private count: number, private budget: number) {
    if (!Number.isInteger(count) || count < 1 || count > maxFrames) throw new Error('Invalid frame count');
    const { width, height, fps } = formats[quality];
    const bytes = width * height / 2;
    this.previous = new Uint8Array(bytes);
    this.packet = new Uint8Array(padded(bytes));
    this.size = padded(16 + count);
    this.header = new Uint8Array(this.size);
    this.header.set(new TextEncoder().encode('CCV2ETC1'));
    const view = new DataView(this.header.buffer);
    view.setUint16(8, width, true);
    view.setUint8(10, fps);
    view.setUint32(12, count, true);
  }

  private flush() {
    if (this.used) this.parts.push(new Blob([this.pending.subarray(0, this.used)]));
    this.used = 0;
  }

  append(frame: Uint8Array) {
    if (frame.length !== this.previous.length || this.index >= this.count) throw new Error('Invalid video frame');
    const packet = this.packet;
    let length = packet.length;
    if (this.index % keyInterval) {
      const before = new Uint32Array(this.previous.buffer);
      const now = new Uint32Array(frame.buffer, frame.byteOffset, frame.length / 4);
      let cursor = Math.ceil(frame.length / tile / 8);
      packet.fill(0, 0, cursor);
      for (let i = 0; i < frame.length / tile; ++i) {
        const start = i * tile / 4;
        let word = start;
        while (word < start + tile / 4 && now[word] === before[word]) ++word;
        if (word === start + tile / 4) continue;
        if (cursor + tile > packet.length - sector) {
          cursor = packet.length;
          break;
        }
        packet[i >> 3] |= 1 << (i & 7);
        packet.set(frame.subarray(i * tile, (i + 1) * tile), cursor);
        cursor += tile;
      }
      length = padded(cursor);
      packet.fill(0, cursor, length);
    }
    if (length === packet.length) {
      packet.set(frame);
      packet.fill(0, frame.length);
    }
    this.size += length;
    if (this.size > this.budget) throw new Error('The song would exceed 512 MiB with this video. Choose a lower quality.');
    this.header[16 + this.index++] = length / sector;
    if (this.used + length > this.pending.length) this.flush();
    this.pending.set(packet.subarray(0, length), this.used);
    this.used += length;
    this.previous.set(frame);
  }

  finish() {
    if (this.index !== this.count) throw new Error('Incomplete video');
    this.flush();
    return new Blob([this.header, ...this.parts]);
  }
}
