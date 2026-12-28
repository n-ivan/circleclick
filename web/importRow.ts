import { button, bytes, count, element } from "./dom";
import type { Item } from "./imports";
import type { Options } from "./prepare";
import { formats, type Quality } from "./video";

interface Actions {
  cancel(): void;
  retry(): void;
  remove(): void;
  change(options: Options): void;
  applyToAll(): void;
}

interface State {
  installed: boolean;
  cancelling: boolean;
  /** The song can still take new settings. */
  configurable: boolean;
  /** Other songs in the list can still take these settings. */
  others: boolean;
}

const qualities: Record<Quality, string> = {
  saver: "Saver", balanced: "Balanced", native: "Native", large: "Large",
};

function setText(node: HTMLElement, text: string) {
  if (node.textContent !== text) node.textContent = text;
  node.hidden = !text;
}

function setting(label: string, help: string): { node: HTMLLabelElement; input: HTMLInputElement } {
  const node = element("label", "setting-check");
  const input = element("input");
  input.type = "checkbox";
  const text = element("span", "", label);
  text.append(element("small", "muted", help));
  node.append(input, text);
  return { node, input };
}

/** Draws one song or skin. Nodes stay in place while it updates, so open menus and focus survive progress. */
export class ImportRow {
  readonly node = element("article", "import-row");
  private readonly art = element("span", "art");
  private readonly title = element("h3");
  private readonly artist = element("p", "muted");
  private readonly meta = element("p", "import-meta muted");
  private readonly status = element("p", "import-status");
  private readonly meter = element("progress");
  private readonly settings = button("Settings", "quiet", () => this.toggle());
  private readonly cancel: HTMLButtonElement;
  private readonly retry: HTMLButtonElement;
  private readonly remove: HTMLButtonElement;
  private readonly panel = element("div", "import-settings");
  private readonly videoField = element("div", "setting-video");
  private readonly video = element("select");
  private readonly videoHelp = element("small", "muted");
  private readonly storyboard = setting("Include storyboard file", "Keeps the .osb script. The game doesn’t play it.");
  private readonly artwork = setting("Shrink large artwork", "Scales big backgrounds to fit the 3DS and saves space.");
  private readonly applyToAll: HTMLButtonElement;
  private open = false;

  constructor(private readonly item: Item, actions: Actions) {
    this.cancel = button("Cancel", "secondary", actions.cancel);
    this.retry = button("Retry", "secondary", actions.retry);
    this.remove = button("×", "quiet remove", actions.remove);
    this.applyToAll = button("Use for all songs", "text-button", actions.applyToAll);

    this.panel.id = `import-settings-${item.id}`;
    this.settings.setAttribute("aria-controls", this.panel.id);
    this.video.id = `import-video-${item.id}`;
    this.video.append(new Option("Don’t include", "none"));
    for (const [quality, { width, height, fps }] of Object.entries(formats))
      this.video.append(new Option(`${qualities[quality as Quality]} · ${width}×${height} · ${fps} fps`, quality));
    const videoLabel = element("label", "", "Video background");
    videoLabel.htmlFor = this.video.id;
    this.videoField.append(videoLabel, this.video, this.videoHelp);
    this.panel.append(this.videoField, this.artwork.node, this.storyboard.node, this.applyToAll);
    for (const input of [this.video, this.storyboard.input, this.artwork.input]) {
      input.addEventListener("change", () => actions.change({
        skipVideo: this.video.value === "none",
        quality: this.video.value === "none" ? this.item.options.quality : this.video.value as Quality,
        skipStoryboard: !this.storyboard.input.checked,
        optimizeArtwork: this.artwork.input.checked,
      }));
    }

    const info = element("div", "import-info");
    info.append(this.title, this.artist, this.meta, this.status, this.meter);
    const controls = element("div", "import-actions");
    controls.append(this.settings, this.retry, this.cancel, this.remove);
    this.node.append(this.art, info, controls, this.panel);
  }

  private toggle() {
    this.open = !this.open;
    this.panel.hidden = !this.open;
    this.settings.setAttribute("aria-expanded", String(this.open));
    if (this.open) this.panel.scrollIntoView({ block: "nearest" });
  }

  describe(installed: boolean): string {
    const { item } = this;
    if (installed) return "Already on your 3DS";
    switch (item.phase) {
      case "waiting": return "Waiting…";
      case "preparing": return item.progress ?? "Preparing…";
      case "ready": return item.queued ? "Waiting to send" : item.note ?? "";
      case "starting": return "Starting…";
      case "uploading": {
        const total = item.size ?? 0;
        return item.sent >= total ? "Finishing on your 3DS…"
          : `Sending · ${bytes(item.sent)} of ${bytes(total)} · ${Math.floor(100 * item.sent / total)}%`;
      }
      case "done": return item.skin ? "Installed. Choose it on your 3DS in Settings > Gameplay > Skin." : "Installed";
      case "failed": return item.error ?? "Something went wrong.";
    }
  }

  private metadata(): string {
    const { skin, difficulties, size, file, contents, options } = this.item;
    return [
      skin && "Skin",
      difficulties !== undefined && count(difficulties, "difficulty", "difficulties"),
      bytes(size ?? file.size),
      contents?.video && (options.skipVideo ? "Video not included" : `${qualities[options.quality]} video`),
    ].filter(Boolean).join(" · ");
  }

  private updateMeter(visible: boolean) {
    const { item } = this;
    this.meter.hidden = !visible;
    if (!visible) return;
    const converted = /(\d+)%/.exec(item.progress ?? "");
    if (item.phase === "uploading" && item.sent < (item.size ?? 0)) {
      this.meter.max = item.size!;
      this.meter.value = item.sent;
    } else if (item.phase === "preparing" && converted) {
      this.meter.max = 100;
      this.meter.value = Number(converted[1]);
    } else {
      this.meter.removeAttribute("value");
    }
  }

  update({ installed, cancelling, configurable, others }: State) {
    const { item } = this;
    const { options, contents } = item;
    setText(this.title, item.title);
    setText(this.artist, item.artist);
    setText(this.meta, this.metadata());
    setText(this.status, cancelling ? "Cancelling…" : this.describe(installed));
    this.status.dataset.tone = installed ? "warning" : item.phase === "failed" ? "error"
      : item.phase === "done" ? "success" : item.phase === "ready" && item.note ? "warning" : "";
    this.updateMeter(!installed && ["preparing", "starting", "uploading"].includes(item.phase));
    if (item.art && !this.art.firstChild) {
      const image = element("img", "fresh");
      image.src = item.art;
      image.alt = "";
      this.art.append(image);
    }

    this.cancel.hidden = !item.queued;
    this.cancel.disabled = cancelling;
    this.retry.hidden = installed || item.phase !== "failed";
    this.remove.hidden = item.queued;
    for (const [node, action] of [[this.cancel, "Cancel sending"], [this.retry, "Retry"],
      [this.remove, "Remove"], [this.settings, "Settings for"]] as const)
      node.setAttribute("aria-label", `${action} ${item.title}`);

    this.settings.hidden = !configurable;
    this.settings.setAttribute("aria-expanded", String(this.open));
    this.panel.hidden = !configurable || !this.open;
    // Until the archive has been read, assume it has everything.
    this.videoField.hidden = contents?.video === false;
    this.storyboard.node.hidden = contents?.storyboard === false;
    this.applyToAll.hidden = !others;
    this.video.value = options.skipVideo ? "none" : options.quality;
    this.storyboard.input.checked = !options.skipStoryboard;
    this.artwork.input.checked = options.optimizeArtwork;
    const { width, height, fps } = formats[options.quality];
    const limit = Math.ceil(width * height / 1024) * 512 * fps * 60 / 1048576;
    setText(this.videoHelp, options.skipVideo ? "The song will show still artwork."
      : `Converted in this browser. Adds up to ${Math.ceil(limit)} MB per minute, usually less.`);
  }
}
