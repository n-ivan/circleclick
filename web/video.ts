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

export async function decodeMovie(movie: Blob, port: MessagePort, signal: AbortSignal,
                                  progress: (message: string) => void, benchmark: boolean, quality: Quality) {
  const video = document.createElement('video');
  const url = URL.createObjectURL(movie);
  video.muted = true;
  video.playsInline = true;
  video.preload = 'auto';
  const wait = (target: EventTarget, event: string) => new Promise<void>((resolve, reject) => {
    const timeout = setTimeout(fail, 15000);
    function done() {
      clearTimeout(timeout);
      target.removeEventListener(event, ready);
      video.removeEventListener('error', fail);
      signal.removeEventListener('abort', fail);
    }
    function ready() { done(); resolve(); }
    function fail() { done(); reject(new Error('Video unavailable')); }
    target.addEventListener(event, ready);
    video.addEventListener('error', fail);
    signal.addEventListener('abort', fail);
  });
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
      if (frame) {
        video.currentTime = frame / rate;
        await wait(video, 'seeked');
      }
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
  } catch {
    if (!signal.aborted) port.postMessage({ skipped: true });
  } finally {
    port.close();
    video.removeAttribute('src');
    video.load();
    URL.revokeObjectURL(url);
  }
}
