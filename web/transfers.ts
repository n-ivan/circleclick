import { Api, ApiError } from "./api";
import { byId, button, bytes, checkbox, count, element, empty, errorText } from "./dom";
import { prepare } from "./prepare";
import { formats, type Quality, type VideoFailure } from "./video";

type Options = Parameters<typeof prepare>[1];

interface Preview {
  id: number;
  file: File;
  selected: boolean;
  phase: "waiting" | "preparing" | "ready" | "failed";
  title?: string;
  artist?: string;
  difficulties?: number;
  size?: number;
  videoStatus?: string;
  stream?: Blob;
  art?: { url: string; bytes: number };
  error?: string;
}

const videoFailures: Record<VideoFailure, string> = {
  unsupported: "Unsupported video skipped · still artwork available",
  timeout: "Video took too long and was skipped · remove and add the beatmap to try again",
};

type Phase = "queued" | "preparing" | "uploading" | "done" | "failed" | "cancelled" | "duplicate";

interface Transfer {
  id: number;
  name: string;
  title: string;
  file?: File;
  stream?: Blob;
  options: Options;
  phase: Phase;
  sent: number;
  total: number;
  error?: string;
}

const finished = (job: Transfer) =>
  job.phase === "done" || job.phase === "failed" || job.phase === "cancelled" || job.phase === "duplicate";

function destination(filename: string): string {
  return filename.slice(0, -4).replace(/[A-Z]/g, (letter) => letter.toLowerCase());
}

function description(job: Transfer): string {
  switch (job.phase) {
    case "queued": return "Queued";
    case "preparing": return "Preparing beatmap…";
    case "uploading":
      if (job.sent >= job.total) return "Finalizing…";
      return `Uploading · ${bytes(job.sent)} of ${bytes(job.total)} · ${Math.floor(100 * job.sent / job.total)}%`;
    case "done": return "Installed";
    case "failed": return job.error || "Transfer failed.";
    case "cancelled": return job.error || "Cancelled";
    case "duplicate": return "Already installed · skipped";
  }
}

export class Transfers {
  private previews: Preview[] = [];
  private jobs: Transfer[] = [];
  private installed = new Set<string>();
  private free?: number;
  private nextId = 1;
  private previewArt = 0;
  // Converting a movie can take minutes, so previews and uploads run side by side.
  private preparing?: { id: number; controller: AbortController };
  private sending?: { id: number; controller: AbortController };
  private readonly progressNodes = new Map<number, { meter: HTMLProgressElement; status: HTMLElement }>();
  private readonly previewsNode = byId("div", "previews");
  private readonly transferNode = byId("div", "transfer-list");
  private readonly send = byId("button", "send");
  private readonly sendLabel = byId("span", "send-label");
  private readonly feedback = byId("p", "import-feedback");
  private readonly clear = byId("button", "clear-transfers");
  private readonly optionInputs = {
    skipVideo: byId("input", "skip-video"),
    benchmark: byId("input", "benchmark"),
    quality: byId("select", "video-quality"),
    skipStoryboard: byId("input", "skip-storyboard"),
    optimizeArtwork: byId("input", "optimize-art"),
  };

  constructor(
    private readonly api: Api,
    private readonly canSend: () => boolean,
    private readonly onQueue: () => void,
    private readonly onChange: () => void,
    private readonly onInstallSettled: () => Promise<void>,
  ) {
    this.wirePicker();
    this.send.addEventListener("click", () => this.enqueue());
    this.clear.addEventListener("click", () => {
      this.jobs = this.jobs.filter((job) => !finished(job));
      this.changed();
      this.kick();
    });
    for (const input of Object.values(this.optionInputs)) {
      input.addEventListener("change", () => {
        this.syncVideoOptions();
        this.resetPreviews();
      });
    }
    this.syncVideoOptions();
    this.renderPreviews();
    this.renderQueue();
  }

  private syncVideoOptions() {
    const { benchmark, skipVideo, quality } = this.optionInputs;
    skipVideo.disabled = benchmark.checked;
    quality.disabled = skipVideo.checked || benchmark.checked;
    const { width, height, fps } = formats[this.options.quality];
    const limit = Math.ceil(width * height / 1024) * 512 * fps * 60 / 1048576;
    byId('small', 'video-hint').textContent = benchmark.checked ?
      'Benchmark overrides video settings. Installs separately (~143 MiB).' :
      skipVideo.checked ? 'Uncheck Skip videos to convert in this browser.' :
      `Up to ${Math.ceil(limit)} MiB/min. Unchanged tiles are reused. Keep this tab open.`;
  }

  get activeCount() {
    return this.jobs.filter((job) => !finished(job)).length;
  }

  get installing() {
    return this.jobs.some((job) => job.phase === "preparing" || job.phase === "uploading");
  }

  setLibrary(ids: string[], free?: number) {
    this.installed = new Set(ids.map((id) => id.replace(/[A-Z]/g, (letter) => letter.toLowerCase())));
    this.free = free;
    this.renderPreviews();
    this.kick();
  }

  syncControls() {
    this.renderSummary();
    this.kick();
  }

  private get options(): Options {
    return {
      benchmark: this.optionInputs.benchmark.checked,
      quality: this.optionInputs.quality.value as Quality,
      skipVideo: !this.optionInputs.benchmark.checked && this.optionInputs.skipVideo.checked,
      skipStoryboard: this.optionInputs.skipStoryboard.checked,
      optimizeArtwork: this.optionInputs.optimizeArtwork.checked,
    };
  }

  private wirePicker() {
    const picker = byId("input", "files");
    const dropZone = byId("div", "drop-zone");
    byId("button", "pick-files").addEventListener("click", () => picker.click());
    picker.addEventListener("change", () => {
      if (picker.files) this.add(picker.files);
      picker.value = "";
    });
    window.addEventListener("dragover", (event) => {
      if (event.dataTransfer?.types.includes("Files")) event.preventDefault();
    });
    window.addEventListener("drop", (event) => {
      if (event.dataTransfer?.files.length) event.preventDefault();
    });
    dropZone.addEventListener("dragover", (event) => {
      if (!event.dataTransfer?.types.includes("Files")) return;
      event.preventDefault();
      event.dataTransfer.dropEffect = "copy";
      dropZone.toggleAttribute("data-dragging", true);
    });
    dropZone.addEventListener("dragleave", (event) => {
      if (!(event.relatedTarget instanceof Node) || !dropZone.contains(event.relatedTarget)) {
        dropZone.removeAttribute("data-dragging");
      }
    });
    dropZone.addEventListener("drop", (event) => {
      event.preventDefault();
      dropZone.removeAttribute("data-dragging");
      if (event.dataTransfer) this.add(event.dataTransfer.files);
    });
  }

  private add(files: FileList) {
    let ignored = 0;
    for (const file of files) {
      if (!/\.osz$/i.test(file.name)) {
        ignored++;
        continue;
      }
      this.previews.push({ id: this.nextId++, file, selected: true, phase: "waiting" });
    }
    this.feedback.hidden = !ignored;
    this.feedback.textContent = ignored ? `Ignored ${count(ignored, "file")} without an .osz extension.` : "";
    this.renderPreviews();
    this.kick();
  }

  private releaseArt(preview: Preview) {
    if (!preview.art) return;
    URL.revokeObjectURL(preview.art.url);
    this.previewArt -= preview.art.bytes;
    preview.art = undefined;
  }

  private resetPreviews() {
    for (const preview of this.previews) {
      if (preview.id === this.preparing?.id) this.preparing.controller.abort();
      this.releaseArt(preview);
      preview.phase = "waiting";
      preview.size = undefined;
      preview.stream = undefined;
      preview.videoStatus = undefined;
      preview.error = undefined;
    }
    this.renderPreviews();
    this.kick();
  }

  private removePreview(preview: Preview) {
    if (preview.id === this.preparing?.id) this.preparing.controller.abort();
    this.releaseArt(preview);
    this.previews = this.previews.filter((item) => item !== preview);
    this.renderPreviews();
    this.kick();
  }

  private uploadName(file: File) {
    return this.options.benchmark ? 'Benchmark - ' + file.name : file.name;
  }

  private duplicateReasons(): Map<number, string> {
    const result = new Map<number, string>();
    const queued = new Set(this.jobs.filter((job) => job.file).map((job) => destination(job.name)));
    const seen = new Set<string>();
    for (const preview of this.previews) {
      const key = destination(this.uploadName(preview.file));
      if (this.installed.has(key)) result.set(preview.id, "Already installed");
      else if (queued.has(key)) result.set(preview.id, "Already in Transfers");
      else if (seen.has(key)) result.set(preview.id, "Duplicate file name");
      seen.add(key);
    }
    return result;
  }

  private renderPreviews() {
    const duplicates = this.duplicateReasons();
    if (!this.previews.length) {
      empty(this.previewsNode, "No beatmaps added", "Choose .osz files to see their details and transfer size.");
    } else {
      const focused = this.previewsNode.contains(document.activeElement) ? (document.activeElement as HTMLElement).id : "";
      const rows = this.previews.map((preview) => this.previewRow(preview, duplicates.get(preview.id)));
      this.previewsNode.replaceChildren(...rows);
      if (focused) document.getElementById(focused)?.focus({ preventScroll: true });
    }
    this.renderSummary(duplicates);
  }

  private previewRow(preview: Preview, duplicate?: string): HTMLElement {
    const row = element("article", "preview-row");
    const title = preview.title || preview.file.name;
    const selected = checkbox(`Transfer ${title}`, preview.selected && !duplicate, (checked) => {
      preview.selected = checked;
      this.renderSummary();
    });
    selected.id = `preview-select-${preview.id}`;
    selected.disabled = Boolean(duplicate) || preview.phase === "failed";
    const art = element("span", "art");
    if (preview.art) {
      const img = element("img");
      img.src = preview.art.url;
      img.alt = "";
      img.loading = "lazy";
      img.decoding = "async";
      art.append(img);
    }
    const info = element("div", "preview-info");
    info.append(element("h3", "", title));
    if (preview.artist) info.append(element("p", "muted", preview.artist));
    if (preview.videoStatus) info.append(element("p", "muted", preview.videoStatus));
    const stats = element("div", "preview-stats");
    if (duplicate) {
      row.toggleAttribute("data-skipped", true);
      stats.append(element("p", "warning", duplicate), element("p", "muted", "Skipped"));
    } else if (preview.phase === "ready") {
      stats.append(element("p", "", count(preview.difficulties ?? 0, "difficulty", "difficulties")),
        element("p", "bytes muted", bytes(preview.size ?? 0)));
    } else if (preview.phase === "failed") {
      stats.append(element("p", "error", preview.error));
    } else {
      stats.append(element("p", "muted", preview.phase === "preparing" ? "Preparing preview…" : "Waiting to prepare"));
    }
    const remove = button("×", "quiet remove-preview", () => this.removePreview(preview));
    remove.id = `preview-remove-${preview.id}`;
    remove.setAttribute("aria-label", `Remove ${title} from import`);
    row.append(selected, art, info, stats, remove);
    return row;
  }

  private selectedPreviews(duplicates = this.duplicateReasons()) {
    return this.previews.filter((preview) =>
      preview.selected && preview.phase !== "failed" && !duplicates.has(preview.id));
  }

  private renderSummary(duplicates?: Map<number, string>) {
    const selected = this.selectedPreviews(duplicates);
    const original = selected.reduce((total, item) => total + item.file.size, 0);
    const prepared = selected.reduce((total, item) => total + (item.size ?? 0), 0);
    const waiting = selected.some((item) => item.phase !== "ready");
    const free = byId("p", "import-free");
    byId("dd", "original-size").textContent = bytes(original);
    byId("dd", "transfer-size").textContent = waiting ? "Preparing…" : bytes(prepared);
    free.textContent = this.free === undefined ? "Free space unavailable" : `${bytes(this.free)} free on SD card`;
    const tooLarge = this.free !== undefined && prepared > this.free;
    if (tooLarge) free.textContent += " · transfer exceeds available space";
    free.classList.toggle("warning", tooLarge);
    this.send.disabled = !selected.length || waiting || tooLarge || !this.canSend();
    this.sendLabel.textContent = selected.length ? `Send ${count(selected.length, "song")} to 3DS` : "Send to 3DS";
  }

  private enqueue() {
    if (this.send.disabled) return;
    const items = this.selectedPreviews();
    const options = this.options;
    for (const preview of items) {
      this.jobs.push({
        id: this.nextId++, name: this.uploadName(preview.file), title: preview.title || preview.file.name, file: preview.file,
        options, stream: preview.stream, phase: "queued", sent: 0, total: preview.size ?? 0,
      });
      this.releaseArt(preview);
    }
    const sent = new Set(items);
    this.previews = this.previews.filter((preview) => !sent.has(preview));
    this.onQueue();
    this.changed();
    this.kick();
  }

  private cancel(job: Transfer) {
    if (job.phase === "queued") {
      job.phase = "cancelled";
    } else if (this.sending?.id === job.id) {
      this.sending.controller.abort();
    }
    this.changed();
  }

  private retry(job: Transfer) {
    if (!job.file) return;
    job.error = undefined;
    job.sent = 0;
    job.phase = "queued";
    this.changed();
    this.kick();
  }

  private renderQueue() {
    this.clear.hidden = !this.jobs.some(finished);
    const active = this.activeCount;
    byId("p", "transfer-count").textContent = this.jobs.length
      ? `${active} active · ${this.jobs.filter((job) => job.phase === "done").length} installed`
      : "Send prepared beatmaps to your 3DS.";
    this.progressNodes.clear();
    if (!this.jobs.length) {
      empty(this.transferNode, "No transfers yet", "Add beatmaps on the Import tab to start a transfer.");
      return;
    }
    const focused = this.transferNode.contains(document.activeElement) ? (document.activeElement as HTMLElement).id : "";
    this.transferNode.replaceChildren(...this.jobs.map((job) => this.transferRow(job)));
    if (focused) document.getElementById(focused)?.focus({ preventScroll: true });
  }

  private transferRow(job: Transfer): HTMLElement {
    const row = element("article", "transfer-row");
    const details = element("div");
    details.append(element("h3", "", job.title));
    if (job.title !== job.name) details.append(element("p", "muted", job.name));
    const cancelling = this.sending?.id === job.id && this.sending.controller.signal.aborted && !finished(job);
    const tone = job.phase === "failed" ? "error" : job.phase === "duplicate" ? "warning" : "muted";
    const status = element("p", tone, cancelling ? "Cancelling…" : description(job));
    details.append(status);
    if (job.phase === "uploading") {
      const meter = element("progress");
      meter.setAttribute("aria-label", `Upload progress for ${job.title}`);
      details.append(meter);
      this.progressNodes.set(job.id, { meter, status });
      if (!cancelling) this.showProgress(job);
    }
    row.append(details);
    if (!finished(job) || job.file) {
      const action = finished(job) ? "Retry" : "Cancel";
      const control = button(action, "secondary", () => finished(job) ? this.retry(job) : this.cancel(job));
      control.id = `transfer-action-${job.id}`;
      control.setAttribute("aria-label", `${action} transfer for ${job.title}`);
      control.disabled = cancelling;
      row.append(control);
    }
    return row;
  }

  private showProgress(job: Transfer) {
    const nodes = this.progressNodes.get(job.id);
    if (!nodes || this.sending?.controller.signal.aborted) return;
    const next = description(job);
    if (nodes.status.textContent !== next) nodes.status.textContent = next;
    if (job.sent < job.total) {
      nodes.meter.max = job.total;
      nodes.meter.value = job.sent;
    } else {
      nodes.meter.removeAttribute("value");
    }
  }

  private changed() {
    this.renderPreviews();
    this.renderQueue();
    this.onChange();
  }

  private async preparePreview(preview: Preview, controller: AbortController) {
    preview.phase = "preparing";
    this.renderPreviews();
    try {
      const result = await prepare(preview.file, this.options, controller.signal, message => {
        if (controller.signal.aborted || preview.videoStatus === message) return;
        preview.videoStatus = message;
        this.renderPreviews();
      });
      if (controller.signal.aborted) return;
      // Do not seek and encode the whole movie again when Send is pressed.
      if (result.video || result.skipped) preview.stream = result.stream;
      const { width, height, fps } = formats[this.options.quality];
      preview.videoStatus = result.skipped ? videoFailures[result.skipped] :
        this.options.benchmark ? "Benchmark ready · 6 passes" :
        result.video ? `Video ready · ${width}×${height} · ${fps} fps` : undefined;
      preview.title = result.title;
      preview.artist = result.artist;
      preview.difficulties = result.difficulties;
      preview.size = result.stream.size;
      if (result.art && result.art.size <= 512 * 1024 && this.previewArt + result.art.size <= 8 * 1024 * 1024) {
        preview.art = { url: URL.createObjectURL(result.art), bytes: result.art.size };
        this.previewArt += result.art.size;
      }
      preview.phase = "ready";
    } catch (error) {
      if (controller.signal.aborted) return;
      preview.videoStatus = undefined;
      preview.phase = "failed";
      preview.error = errorText(error, "Could not prepare this beatmap.");
    } finally {
      this.renderPreviews();
    }
  }

  private async install(job: Transfer, controller: AbortController) {
    if (!job.file) return;
    if (this.installed.has(destination(job.name))) {
      job.stream = undefined;
      job.phase = "duplicate";
      job.file = undefined;
      this.changed();
      return;
    }
    let requested = false;
    job.phase = "preparing";
    this.changed();
    try {
      const stream = job.stream ?? (await prepare(job.file, job.options, controller.signal)).stream;
      if (controller.signal.aborted) throw new DOMException("Transfer cancelled.", "AbortError");
      job.total = stream.size;
      job.sent = 0;
      job.phase = "uploading";
      this.changed();
      requested = true;
      await this.api.install(job.name, stream, controller.signal, (sent) => {
        job.sent = sent;
        this.showProgress(job);
      });
      job.phase = "done";
      job.file = undefined;
    } catch (error) {
      if (controller.signal.aborted && this.api.token) {
        job.phase = "cancelled";
        if (requested && job.sent >= job.total) job.error = "Cancelled · installation may have finished";
      } else if (error instanceof ApiError && error.status === 409) {
        job.phase = "duplicate";
        job.file = undefined;
      } else {
        job.phase = "failed";
        job.error = errorText(error, "Could not transfer this beatmap.");
      }
    }
    if (!job.file) job.stream = undefined;
    byId("p", "transfer-announcement").textContent = `${job.title}. ${description(job)}`;
    if (requested && this.api.token) await this.onInstallSettled();
    this.changed();
  }

  kick() {
    if (!this.api.token) return;
    if (!this.sending) void this.sendQueued();
    if (!this.preparing) void this.prepareWaiting();
  }

  private async sendQueued() {
    while (this.api.token && this.canSend()) {
      const job = this.jobs.find((item) => item.phase === "queued");
      if (!job) return;
      const controller = new AbortController();
      this.sending = { id: job.id, controller };
      try {
        await this.install(job, controller);
      } finally {
        this.sending = undefined;
      }
    }
  }

  private async prepareWaiting() {
    while (this.api.token) {
      const duplicates = this.duplicateReasons();
      const preview = this.previews.find((item) => item.phase === "waiting" && !duplicates.has(item.id));
      if (!preview) return;
      const controller = new AbortController();
      this.preparing = { id: preview.id, controller };
      try {
        await this.preparePreview(preview, controller);
      } finally {
        this.preparing = undefined;
      }
    }
  }
}
