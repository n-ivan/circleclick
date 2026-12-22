import { decodeMovie, type Quality, type VideoFailure } from './video';

export interface Options {
  skipVideo: boolean;
  quality: Quality;
  benchmark: boolean;
  skipStoryboard: boolean;
  optimizeArtwork: boolean;
}

export interface Prepared {
  title: string;
  artist: string;
  difficulties: number;
  art?: Blob;
  stream: Blob;
  video: number;
  skipped?: VideoFailure;
}

export function prepare(file: File, options: Options, signal: AbortSignal,
                        progress: (message: string) => void = () => {}): Promise<Prepared> {
  return new Promise((resolve, reject) => {
    signal.throwIfAborted();
    const worker = new Worker('/worker.js');
    const decoding = new AbortController();
    const finish = () => {
      decoding.abort();
      worker.terminate();
      signal.removeEventListener('abort', cancel);
    };
    const cancel = () => {
      finish();
      reject(signal.reason);
    };
    signal.addEventListener('abort', cancel, { once: true });
    worker.onmessage = ({ data }) => {
      if (data.progress) return progress(data.progress);
      if (data.port) {
        void decodeMovie(data.video, data.port, decoding.signal, progress, options.benchmark, options.quality);
        return;
      }
      finish();
      if (data.error) reject(new Error(data.error));
      else resolve(data);
    };
    worker.onerror = () => {
      finish();
      reject(new Error('Could not start the beatmap importer. Reconnect and try again.'));
    };
    worker.postMessage({ file, options });
  });
}
