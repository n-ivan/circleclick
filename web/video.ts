// A <video> element works over the console's plain HTTP origin, unlike
// WebCodecs. Keep only one decoded frame in flight to the WASM worker.
export const formats = {
  saver: { width: 256, height: 128, fps: 15, layout: 0 },
  balanced: { width: 256, height: 128, fps: 30, layout: 0 },
  native: { width: 400, height: 240, fps: 30, layout: 2 },
  large: { width: 512, height: 256, fps: 30, layout: 1 },
} as const;
export type Quality = keyof typeof formats;
export const frameBytes = 256 * 128 / 2;
export const maxFrames = 65535;
export type VideoFailure = 'unsupported' | 'timeout';

class Timeout extends Error {}

// The seeked event can arrive before the new picture is ready to draw. Start listening before
// the seek, then wait briefly: seeking within one source frame may not present anything.
// Hidden tabs throttle callbacks and timers, so there an occasional repeat is better than a stall.
function presented(video: HTMLVideoElement) {
  if (document.hidden || !video.requestVideoFrameCallback) return async () => {};
  let handle = 0;
  const frame = new Promise<void>(resolve => { handle = video.requestVideoFrameCallback(() => resolve()); });
  return async () => {
    let timer: ReturnType<typeof setTimeout> | undefined;
    await Promise.race([frame, new Promise<void>(resolve => { timer = setTimeout(resolve, 100); })]);
    clearTimeout(timer);
    video.cancelVideoFrameCallback(handle);
  };
}

export async function decodeMovie(movie: Blob, port: MessagePort, signal: AbortSignal,
                                  progress: (message: string) => void, benchmark: boolean, quality: Quality,
                                  stepTimeout = 15000) {
  const video = document.createElement('video');
  const url = URL.createObjectURL(movie);
  video.muted = true;
  video.playsInline = true;
  video.preload = 'auto';
  const wait = (target: EventTarget, event: string, ready = () => true) => new Promise<void>((resolve, reject) => {
    const timeout = setTimeout(() => { done(); reject(new Timeout('Video timed out')); }, stepTimeout);
    function done() {
      clearTimeout(timeout);
      target.removeEventListener(event, check);
      video.removeEventListener('error', fail);
      signal.removeEventListener('abort', fail);
    }
    function check() { if (ready()) { done(); resolve(); } }
    function fail() { done(); reject(new Error('Video unavailable')); }
    target.addEventListener(event, check);
    video.addEventListener('error', fail);
    signal.addEventListener('abort', fail);
  });
  // A busy computer can stall one seek in a long movie. Try it again before giving up.
  const seek = async (time: number) => {
    for (let attempt = 1; ; ++attempt) {
      const drawn = presented(video);
      video.currentTime = time;
      try {
        // An event left over from an earlier attempt arrives while the new seek is running.
        await wait(video, 'seeked', () => !video.seeking);
        return await drawn();
      } catch (error) {
        if (!(error instanceof Timeout) || attempt === 3) throw error;
      }
    }
  };
  try {
    port.start();
    video.src = url;
    await wait(video, 'loadeddata');
    const format = benchmark ? formats.balanced : formats[quality];
    const rate = format.fps;
    const count = benchmark ? 32 * rate : Math.ceil(video.duration * rate);
    if (benchmark && !(video.duration >= 32)) throw new Error('Need 32 seconds of video');
    if (!video.videoWidth || !video.videoHeight || !Number.isFinite(count) || count < 1 ||
        count > maxFrames) throw new Error('Invalid duration');
    const contexts = (benchmark ? [format, formats.large] : [format]).map(({ width, height }) => {
      const canvas = document.createElement('canvas');
      canvas.width = width;
      canvas.height = height;
      const context = canvas.getContext('2d', { willReadFrequently: true });
      if (!context) throw new Error('Canvas unavailable');
      context.imageSmoothingQuality = 'high';
      return context;
    });
    const w = Math.min(video.videoWidth, video.videoHeight * 400 / 240);
    const h = Math.min(video.videoHeight, video.videoWidth * 240 / 400);
    for (let frame = 0; frame < count; ++frame) {
      // Aim inside the frame. On its boundary, rounding can pick the one before. The middle of
      // a 15 fps frame is itself a boundary in a 30 fps movie, so stay clear of that too.
      await seek(Math.min((frame + 0.3) / rate, video.duration));
      const buffers = contexts.map(context => {
        const { width, height } = context.canvas;
        context.drawImage(video, (video.videoWidth - w) / 2, (video.videoHeight - h) / 2, w, h,
                          0, 0, width, height);
        return context.getImageData(0, 0, width, height).data.buffer;
      });
      port.postMessage({ pixels: buffers[0], large: buffers[1], count }, buffers);
      await wait(port, 'message');
      if (frame % rate === 0) progress(`Converting video · ${Math.floor(100 * frame / count)}%`);
    }
    port.postMessage({ done: true });
  } catch (error) {
    const skipped: VideoFailure = error instanceof Timeout ? 'timeout' : 'unsupported';
    if (!signal.aborted) port.postMessage({ skipped });
  } finally {
    port.close();
    video.removeAttribute('src');
    video.load();
    URL.revokeObjectURL(url);
  }
}
