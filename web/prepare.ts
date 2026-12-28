import type { Quality } from './video';

export interface Options {
  skipVideo: boolean;
  quality: Quality;
  skipStoryboard: boolean;
  optimizeArtwork: boolean;
}

/** Optional files found in the archive, whether or not they were kept. */
export interface Contents {
  video: boolean;
  storyboard: boolean;
}

export interface Prepared {
  contents: Contents;
  title: string;
  artist: string;
  /** Missing for a skin. */
  difficulties?: number;
  art?: Blob;
  stream: Blob;
  video: number;
  skipped: boolean;
}

export function prepare(file: File, options: Options, signal: AbortSignal,
                        progress: (message: string) => void = () => {}): Promise<Prepared> {
  return new Promise((resolve, reject) => {
    signal.throwIfAborted();
    const worker = new Worker('/worker.js');
    const finish = () => {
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
      finish();
      if (data.error) reject(new Error(data.error));
      else resolve(data);
    };
    worker.onerror = () => {
      finish();
      reject(new Error('Could not start the importer. Reconnect and try again.'));
    };
    worker.postMessage({ file, options });
  });
}
