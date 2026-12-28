import { Api, ApiError } from "./api";
import { byId, bytes, count, errorText } from "./dom";
import { ImportRow } from "./importRow";
import { prepare, type Contents, type Options } from "./prepare";

type Phase = "waiting" | "preparing" | "ready" | "starting" | "uploading" | "done" | "failed";

/** One song or skin archive, from the moment it is added until it is installed. */
export interface Item {
  id: number;
  file: File;
  skin: boolean;
  options: Options;
  phase: Phase;
  /** Send was pressed. The song uploads as soon as it is prepared. */
  queued: boolean;
  title: string;
  artist: string;
  difficulties?: number;
  contents?: Contents;
  art?: string;
  /** Size of the prepared song, known once it is ready. */
  size?: number;
  /** Kept only when preparing again would mean converting a movie twice. */
  stream?: Blob;
  sent: number;
  progress?: string;
  note?: string;
  error?: string;
}

const defaults: Options = { skipVideo: true, quality: "balanced", skipStoryboard: true, optimizeArtwork: true };

/** The archive name as the console compares it. The extension keeps songs and skins apart. */
function destination(filename: string): string {
  return filename.replace(/[A-Z]/g, (letter) => letter.toLowerCase());
}

/** For example "2 songs and 1 skin". */
function describe(items: Item[]): string {
  const skins = items.filter((item) => item.skin).length;
  const songs = items.length - skins;
  return [songs && count(songs, "song"), skins && count(skins, "skin")].filter(Boolean).join(" and ");
}

/** Whether two choices give the same result for a song, given what its archive contains. */
function sameResult(a: Options, b: Options, contents?: Contents): boolean {
  const video = contents?.video === false ||
    (a.skipVideo === b.skipVideo && (a.skipVideo || a.quality === b.quality));
  const storyboard = contents?.storyboard === false || a.skipStoryboard === b.skipStoryboard;
  return video && storyboard && a.optimizeArtwork === b.optimizeArtwork;
}

export class Imports {
  private items: Item[] = [];
  private installed = new Set<string>();
  private free?: number;
  private nextId = 1;
  // Converting a movie can take a while, so preparing and uploading run side by side.
  private preparing?: { item: Item; controller: AbortController };
  private sending?: { item: Item; controller: AbortController };
  private readonly rows = new Map<Item, ImportRow>();
  private readonly list = byId("div", "import-list");
  private readonly send = byId("button", "send");
  private readonly clear = byId("button", "clear-finished");
  private readonly feedback = byId("p", "import-feedback");

  constructor(
    private readonly api: Api,
    private readonly canSend: () => boolean,
    private readonly onAdd: () => void,
    private readonly onChange: () => void,
    private readonly onInstallSettled: () => Promise<void>,
  ) {
    this.wirePicker();
    this.send.addEventListener("click", () => this.queueAll());
    this.clear.addEventListener("click", () => {
      for (const item of this.items.filter((item) => item.phase === "done" || this.isInstalled(item))) this.discard(item);
      this.changed();
    });
    window.addEventListener("beforeunload", (event) => {
      if (this.activeCount) event.preventDefault();
    });
    this.render();
  }

  get activeCount() {
    return this.items.filter((item) => item.queued).length;
  }

  get installing() {
    return this.items.some((item) => item.phase === "starting" || item.phase === "uploading");
  }

  setLibrary(songs: string[], skins: string[], free?: number) {
    this.installed = new Set([...songs.map((id) => `${id}.osz`), ...skins.map((id) => `${id}.osk`)].map(destination));
    this.free = free;
    for (const item of this.items) if (this.isInstalled(item)) item.queued = false;
    this.render();
    this.kick();
  }

  syncControls() {
    this.renderBar();
    this.kick();
  }

  private wirePicker() {
    const picker = byId("input", "files");
    const dropZone = byId("div", "drop-zone");
    const hasFiles = (event: DragEvent) => Boolean(this.api.token && event.dataTransfer?.types.includes("Files"));
    dropZone.addEventListener("click", (event) => {
      if (event.target !== picker) picker.click();
    });
    picker.addEventListener("change", () => {
      if (picker.files) this.add(picker.files);
      picker.value = "";
    });
    // Files can be dropped anywhere. Missing the box must not make the browser open the archive.
    window.addEventListener("dragover", (event) => {
      if (!event.dataTransfer?.types.includes("Files")) return;
      event.preventDefault();
      event.dataTransfer.dropEffect = this.api.token ? "copy" : "none";
      document.body.toggleAttribute("data-dragging", hasFiles(event));
    });
    window.addEventListener("dragleave", (event) => {
      if (!event.relatedTarget) document.body.removeAttribute("data-dragging");
    });
    window.addEventListener("drop", (event) => {
      if (!event.dataTransfer?.types.includes("Files")) return;
      event.preventDefault();
      document.body.removeAttribute("data-dragging");
      if (hasFiles(event)) this.add(event.dataTransfer.files);
    });
  }

  private add(files: FileList) {
    let ignored = 0;
    let repeated = 0;
    const present = new Set(this.items.filter((item) => item.phase !== "done").map((item) => destination(item.file.name)));
    for (const file of files) {
      const key = destination(file.name);
      if (!/\.os[zk]$/i.test(file.name)) {
        ignored++;
      } else if (present.has(key)) {
        repeated++;
      } else {
        present.add(key);
        this.items.push({
          id: this.nextId++, file, skin: /\.osk$/i.test(file.name), options: { ...defaults }, phase: "waiting", queued: false,
          title: file.name.replace(/\.os[zk]$/i, ""), artist: "", sent: 0,
        });
      }
    }
    const messages = [];
    if (ignored) messages.push(`Skipped ${count(ignored, "file")} without an .osz or .osk extension.`);
    if (repeated) messages.push(`Skipped ${count(repeated, "file")} already in the list.`);
    this.feedback.hidden = !messages.length;
    this.feedback.textContent = messages.join(" ");
    this.onAdd();
    this.changed();
  }

  private isInstalled(item: Item) {
    return (item.phase === "waiting" || item.phase === "preparing" || item.phase === "ready" || item.phase === "failed") &&
      this.installed.has(destination(item.file.name));
  }

  private isEditable(item: Item) {
    return !item.queued && item.phase !== "done" && !this.isInstalled(item);
  }

  private setOptions(item: Item, options: Options) {
    const same = sameResult(item.options, options, item.contents);
    item.options = { ...options };
    if (same) return;
    if (this.preparing?.item === item) this.preparing.controller.abort();
    this.reset(item);
  }

  private reset(item: Item) {
    item.phase = "waiting";
    item.size = undefined;
    item.stream = undefined;
    item.progress = undefined;
    item.note = undefined;
    item.error = undefined;
  }

  private discard(item: Item) {
    if (this.preparing?.item === item) this.preparing.controller.abort();
    if (item.art) URL.revokeObjectURL(item.art);
    this.items = this.items.filter((other) => other !== item);
  }

  private cancel(item: Item) {
    if (this.sending?.item === item) this.sending.controller.abort();
    else item.queued = false;
    this.changed();
  }

  private retry(item: Item) {
    // A song that never got as far as uploading needs preparing again.
    if (item.size === undefined) this.reset(item);
    else item.phase = "ready";
    item.error = undefined;
    item.queued = true;
    this.changed();
  }

  private sendable() {
    return this.items.filter((item) => this.isEditable(item) && item.phase !== "failed");
  }

  private queueAll() {
    for (const item of this.sendable()) {
      item.queued = true;
      item.note = undefined;
    }
    this.changed();
  }

  private render() {
    for (const [item, row] of this.rows) {
      if (this.items.includes(item)) continue;
      row.node.remove();
      this.rows.delete(item);
    }
    const configurable = this.configurable;
    for (const item of this.items) {
      let row = this.rows.get(item);
      if (!row) {
        row = new ImportRow(item, {
          cancel: () => this.cancel(item),
          retry: () => this.retry(item),
          remove: () => {
            this.discard(item);
            this.changed();
          },
          change: (options) => {
            this.setOptions(item, options);
            this.changed();
          },
          applyToAll: () => {
            for (const other of this.items) if (!other.skin && this.isEditable(other)) this.setOptions(other, item.options);
            this.changed();
          },
        });
        this.rows.set(item, row);
        this.list.append(row.node);
      }
      this.updateRow(item, configurable);
    }
    this.list.hidden = !this.items.length;
    byId("div", "drop-zone").toggleAttribute("data-compact", this.items.length > 0);
    this.renderBar();
  }

  /** How many songs still take settings. Skins have none. */
  private get configurable() {
    return this.items.filter((item) => !item.skin && this.isEditable(item)).length;
  }

  private updateRow(item: Item, configurable = this.configurable) {
    this.rows.get(item)?.update({
      installed: this.isInstalled(item),
      cancelling: this.sending?.item === item && this.sending.controller.signal.aborted && item.queued,
      configurable: !item.skin && this.isEditable(item),
      others: configurable > 1,
    });
  }

  private renderBar() {
    const sendable = this.sendable();
    const active = this.activeCount;
    const done = this.items.filter((item) => item.phase === "done").length;
    const pending = [...sendable, ...this.items.filter((item) => item.queued && item.phase !== "uploading")];
    const needed = pending.reduce((total, item) => total + (item.size ?? 0), 0);
    const tooLarge = this.free !== undefined && needed > this.free;
    const ready = sendable.reduce((total, item) => total + (item.size ?? 0), 0);
    const measured = sendable.every((item) => item.size !== undefined);
    byId("div", "import-bar").hidden = !this.items.length;
    byId("p", "import-summary").textContent = [
      sendable.length && `${describe(sendable)} to send${measured ? ` · ${bytes(ready)}` : ""}`,
      active && `${active} left to send`,
      done && `${done} installed`,
    ].filter(Boolean).join(" · ") || "Nothing to send";
    const free = byId("p", "import-free");
    free.textContent = this.free === undefined ? "" : tooLarge
      ? `Not enough space. ${bytes(this.free)} free on SD card` : `${bytes(this.free)} free on SD card`;
    free.classList.toggle("warning", tooLarge);
    this.clear.hidden = !this.items.some((item) => item.phase === "done" || this.isInstalled(item));
    this.send.hidden = !sendable.length;
    this.send.disabled = tooLarge;
    this.send.textContent = `Send ${describe(sendable)}`;
  }

  private changed() {
    this.render();
    this.onChange();
    this.kick();
  }

  private async prepareItem(item: Item, controller: AbortController) {
    const { signal } = controller;
    item.phase = "preparing";
    this.updateRow(item);
    try {
      const result = await prepare(item.file, item.options, signal, (message) => {
        if (signal.aborted || item.progress === message) return;
        item.progress = message;
        this.updateRow(item);
      });
      if (signal.aborted) return;
      if (result.video || result.skipped) item.stream = result.stream;
      if (result.skipped) item.note = "This video can’t be converted. The song will show still artwork.";
      item.title = result.title || item.title;
      item.artist = result.artist;
      item.difficulties = result.difficulties;
      item.contents = result.contents;
      item.size = result.stream.size;
      if (!item.art && result.art && result.art.size <= 512 * 1024) item.art = URL.createObjectURL(result.art);
      item.phase = "ready";
    } catch (error) {
      if (signal.aborted) return;
      item.phase = "failed";
      item.queued = false;
      item.error = errorText(error, "Could not prepare this file.");
    } finally {
      if (!signal.aborted) item.progress = undefined;
    }
  }

  private async install(item: Item, controller: AbortController) {
    let requested = false;
    let settled = false;
    item.phase = "starting";
    item.sent = 0;
    this.changed();
    try {
      const stream = item.stream ?? (await prepare(item.file, item.options, controller.signal)).stream;
      controller.signal.throwIfAborted();
      item.size = stream.size;
      item.phase = "uploading";
      this.changed();
      requested = true;
      await this.api.install(item.file.name, stream, controller.signal, (sent) => {
        item.sent = sent;
        this.updateRow(item);
      });
      item.phase = "done";
      item.stream = undefined;
      this.installed.add(destination(item.file.name));
      if (this.free !== undefined) this.free = Math.max(0, this.free - stream.size);
      settled = true;
    } catch (error) {
      if (error instanceof ApiError && error.status === 409) {
        item.phase = "ready";
        this.installed.add(destination(item.file.name));
      } else if (controller.signal.aborted && this.api.token) {
        item.phase = "ready";
        item.note = requested && item.sent >= (item.size ?? 0) ? "Cancelled. It may already be installed." : "Cancelled";
      } else {
        item.phase = "failed";
        item.error = this.api.token ? errorText(error, "Could not send this file.") : "Pairing expired. Pair again, then retry.";
      }
    }
    item.queued = false;
    byId("p", "import-announcement").textContent = `${item.title}. ${this.rows.get(item)?.describe(this.isInstalled(item)) ?? ""}`;
    this.changed();
    // The console rescans every song for a library update, so finish a batch before asking for one.
    if (requested && this.api.token && !(settled && this.nextToSend())) await this.onInstallSettled();
  }

  private nextToSend() {
    return this.items.find((item) => item.queued && item.phase === "ready");
  }

  private kick() {
    if (!this.api.token) return;
    if (!this.sending) void this.sendQueued();
    if (!this.preparing) void this.prepareWaiting();
  }

  private async sendQueued() {
    while (this.api.token && this.canSend()) {
      const item = this.nextToSend();
      if (!item) return;
      const controller = new AbortController();
      this.sending = { item, controller };
      try {
        await this.install(item, controller);
      } finally {
        this.sending = undefined;
      }
      this.changed();
    }
  }

  private async prepareWaiting() {
    while (this.api.token) {
      const waiting = this.items.filter((item) => item.phase === "waiting" && !this.isInstalled(item));
      const item = waiting.find((item) => item.queued) ?? waiting[0];
      if (!item) return;
      const controller = new AbortController();
      this.preparing = { item, controller };
      try {
        await this.prepareItem(item, controller);
      } finally {
        this.preparing = undefined;
      }
      this.changed();
    }
  }
}
