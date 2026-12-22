export const formats = {
  saver: { width: 256, height: 128, fps: 15, layout: 0 },
  balanced: { width: 256, height: 128, fps: 30, layout: 0 },
  native: { width: 400, height: 240, fps: 30, layout: 2 },
  large: { width: 512, height: 256, fps: 30, layout: 1 },
} as const;
export type Quality = keyof typeof formats;
export const maxFrames = 65535;
