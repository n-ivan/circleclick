export interface Options {
  skipVideo: boolean;
  skipStoryboard: boolean;
  optimizeArtwork: boolean;
}

export interface Prepared {
  title: string;
  artist: string;
  difficulties: number;
  art?: Blob;
  archive: Blob;
}

export function prepare(file: File, options: Options, signal: AbortSignal): Promise<Prepared> {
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
