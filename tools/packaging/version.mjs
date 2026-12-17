import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

export const version = readFileSync(new URL('../../VERSION', import.meta.url), 'utf8').replace(/\r?\n$/, '');
const [major, minor, patch] = version.split('.').map(Number);
if (!/^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)$/.test(version) ||
    major > 63 || minor > 63 || patch > 15) {
  throw new Error('VERSION must be major.minor.patch with no leading zeros and a maximum of 63.63.15');
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  if (process.argv[2] === '--header') {
    console.log(`#define CIRCLECLICK_VERSION "v${version}"`);
  } else if (process.argv[2] === '--cia') {
    console.log((major << 10) | (minor << 4) | patch);
  } else if (process.argv[2] === '--check-tag') {
    if (process.argv[3] !== 'v' + version) throw new Error(`Expected release tag v${version}`);
  } else {
    throw new Error('Expected --header, --cia or --check-tag TAG');
  }
}
