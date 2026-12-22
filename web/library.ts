import { Api, type DeleteTarget, type Library, type Song } from "./api";
import { byId, button, bytes, checkbox, count, element, empty } from "./dom";

export interface DeleteItem {
  label: string;
  target: DeleteTarget;
}

const artworkLimit = 64 * 1024 * 1024;

/**
 * Loads artwork as it scrolls into view. The console serves one request at a time, so pictures
 * are kept and reused when a search, refresh or tab change draws the same songs again.
 */
class Thumbnails {
  private observer?: IntersectionObserver;
  private controller = new AbortController();
  private nodes = new Map<string, HTMLElement>();
  private visible = new Set<string>();
  private loading = new Set<string>();
  private cache = new Map<string, { image: HTMLImageElement; bytes: number }>();
  private cached = 0;

  constructor(private readonly api: Api) {}

  connect(artwork: Map<string, HTMLElement>) {
    this.disconnect();
    this.nodes = artwork;
    const songs = new Map<Element, string>();
    for (const [song, node] of artwork) {
      const saved = this.cache.get(song);
      if (saved) {
        // Move the song to the end so the least recently shown artwork goes first.
        this.cache.delete(song);
        this.cache.set(song, saved);
        node.append(saved.image);
      } else {
        node.toggleAttribute("data-loading", true);
        songs.set(node, song);
      }
    }
    if (typeof IntersectionObserver === "undefined") {
      this.visible = new Set(songs.values());
      this.load();
      return;
    }
    this.observer = new IntersectionObserver((entries) => {
      for (const entry of entries) {
        const song = songs.get(entry.target)!;
        if (entry.isIntersecting) this.visible.add(song);
        else this.visible.delete(song);
      }
      this.load();
    }, { rootMargin: "120px" });
    for (const node of songs.keys()) this.observer.observe(node);
  }

  disconnect() {
    this.observer?.disconnect();
    this.observer = undefined;
    this.nodes = new Map();
    this.visible.clear();
  }

  /** Drops artwork for songs that were removed or replaced. */
  forget(changed: (song: string) => boolean) {
    for (const song of [...this.cache.keys()]) if (changed(song)) this.drop(song);
  }

  clear() {
    this.controller.abort();
    this.controller = new AbortController();
    this.loading.clear();
    this.forget(() => true);
  }

  private drop(song: string) {
    const saved = this.cache.get(song);
    if (!saved) return;
    URL.revokeObjectURL(saved.image.src);
    this.cached -= saved.bytes;
    this.cache.delete(song);
  }

  private load() {
    for (const song of this.visible) {
      if (this.loading.size >= 2) return;
      if (this.loading.has(song)) continue;
      this.visible.delete(song);
      const node = this.nodes.get(song);
      if (node) this.observer?.unobserve(node);
      void this.fetch(song);
    }
  }

  private async fetch(song: string) {
    const { signal } = this.controller;
    this.loading.add(song);
    try {
      const art = await this.api.artwork(song, signal);
      if (!art || signal.aborted) return;
      const image = element("img", "fresh");
      image.src = URL.createObjectURL(art);
      image.alt = "";
      image.addEventListener("animationend", () => image.classList.remove("fresh"), { once: true });
      try {
        await image.decode();
        signal.throwIfAborted();
      } catch (error) {
        URL.revokeObjectURL(image.src);
        throw error;
      }
      this.cache.set(song, { image, bytes: art.size });
      this.cached += art.size;
      for (const old of [...this.cache.keys()]) {
        if (this.cached <= artworkLimit) break;
        if (!this.nodes.has(old)) this.drop(old);
      }
      this.nodes.get(song)?.append(image);
    } catch {
      // The placeholder stays, and the next redraw tries again.
    } finally {
      if (!signal.aborted) {
        this.loading.delete(song);
        this.visible.delete(song);
        this.nodes.get(song)?.removeAttribute("data-loading");
        this.load();
      }
    }
  }
}

const pageSize = 24;
const compare = new Intl.Collator(undefined, { numeric: true, sensitivity: "base" });

export class LibraryView {
  private songs: Song[] = [];
  private selected = new Set<string>();
  private chartSelection = new Set<string>();
  private visibleSongs: Song[] = [];
  private shown = false;
  private detailsId?: string;
  private page = 0;
  private layout = "grid";

  private readonly thumbs: Thumbnails;
  private readonly host = byId("div", "songs");
  private readonly search = byId("input", "search");
  private readonly sort = byId("select", "sort");
  private readonly selectPage = byId("input", "select-page");
  private readonly deleteSongs = byId("button", "delete-songs");
  private readonly details = byId("dialog", "details-dialog");

  constructor(api: Api, private readonly confirmDelete: (items: DeleteItem[]) => void) {
    this.thumbs = new Thumbnails(api);
    for (const control of [this.search, this.sort]) {
      control.addEventListener("input", () => {
        this.page = 0;
        this.render();
      });
    }
    byId("button", "grid-view").addEventListener("click", () => this.changeLayout("grid"));
    byId("button", "list-view").addEventListener("click", () => this.changeLayout("list"));
    byId("button", "previous-page").addEventListener("click", () => this.changePage(-1));
    byId("button", "next-page").addEventListener("click", () => this.changePage(1));
    this.selectPage.addEventListener("change", () => {
      for (const song of this.visibleSongs) this.select(song.id, this.selectPage.checked);
      this.host.querySelectorAll<HTMLInputElement>('input[type="checkbox"]').forEach((input) => {
        input.checked = this.selectPage.checked;
      });
      this.updateSelection();
    });
    this.deleteSongs.addEventListener("click", () => {
      this.confirmDelete(this.songs.filter((song) => this.selected.has(song.id)).map(this.songItem));
    });
    this.deleteSongs.dataset.delete = "";
    byId("button", "close-details").addEventListener("click", () => this.details.close());
    this.details.addEventListener("close", () => {
      // Closing a song also clears any chart selection for that song.
      if (!this.details.open) {
        this.detailsId = undefined;
        this.chartSelection.clear();
      }
    });
  }

  setData(data?: Library) {
    const sizes = new Map(this.songs.map((song) => [song.id, song.bytes]));
    this.songs = data?.songs ?? [];
    const current = new Map(this.songs.map((song) => [song.id, song.bytes]));
    if (data) this.thumbs.forget((id) => !current.has(id) || current.get(id) !== sizes.get(id));
    else this.thumbs.clear();
    const ids = new Set(this.songs.map((song) => song.id));
    this.selected = new Set([...this.selected].filter((id) => ids.has(id)));
    if (this.shown) this.render();
    if (this.details.open) this.renderDetails();
  }

  show(visible: boolean) {
    this.shown = visible;
    if (visible) this.render();
    else this.thumbs.disconnect();
  }

  private changeLayout(layout: string) {
    this.layout = layout;
    this.host.classList.toggle("list", layout === "list");
    byId("button", "grid-view").setAttribute("aria-pressed", String(layout === "grid"));
    byId("button", "list-view").setAttribute("aria-pressed", String(layout === "list"));
  }

  private changePage(delta: number) {
    this.page += delta;
    this.render();
  }

  private ordered(): Song[] {
    const query = this.search.value.toLocaleLowerCase().trim().split(/\s+/).filter(Boolean);
    const order = this.sort.value;
    const songs = this.songs.filter((song) => {
      if (!query.length) return true;
      const haystack = [song.title, song.artist, song.id, ...song.charts.map((chart) => chart.name)]
        .join(" ").toLocaleLowerCase();
      return query.every((part) => haystack.includes(part));
    });
    return songs.sort((left, right) => {
      const primary = order === "artist" ? compare.compare(left.artist, right.artist)
        : order === "size" ? right.bytes - left.bytes
        : order === "charts" ? right.charts.length - left.charts.length
        : 0;
      return primary || compare.compare(left.title, right.title) || compare.compare(left.id, right.id);
    });
  }

  private render() {
    const songs = this.ordered();
    const pages = Math.max(1, Math.ceil(songs.length / pageSize));
    this.page = Math.min(Math.max(0, this.page), pages - 1);
    this.visibleSongs = songs.slice(this.page * pageSize, (this.page + 1) * pageSize);
    byId("p", "library-count").textContent = `${songs.length === this.songs.length ? count(songs.length, "song")
      : `${songs.length} of ${count(this.songs.length, "song")}`} on your 3DS`;
    byId("span", "select-page-label").textContent = pages > 1 ? "Select this page" : "Select all";
    byId("div", "pagination").hidden = pages <= 1;
    byId("span", "page-label").textContent = `Page ${this.page + 1} of ${pages}`;
    byId("button", "previous-page").disabled = this.page === 0;
    byId("button", "next-page").disabled = this.page + 1 === pages;
    this.updateSelection();
    const artwork = new Map<string, HTMLElement>();
    if (!this.visibleSongs.length) {
      if (this.songs.length) empty(this.host, "No matching songs", "Try another title, artist, or difficulty.", true);
      else empty(this.host, "No songs installed", "Add beatmaps from the Import tab.", true);
    } else {
      this.host.replaceChildren(...this.visibleSongs.map((song) => this.card(song, artwork)));
    }
    this.thumbs.connect(artwork);
  }

  private select(id: string, checked: boolean) {
    if (checked) this.selected.add(id);
    else this.selected.delete(id);
  }

  private updateSelection() {
    const onPage = this.visibleSongs.filter((song) => this.selected.has(song.id)).length;
    this.selectPage.checked = Boolean(onPage) && onPage === this.visibleSongs.length;
    this.selectPage.indeterminate = Boolean(onPage) && onPage < this.visibleSongs.length;
    this.selectPage.disabled = !this.visibleSongs.length;
    byId("div", "song-selection").hidden = !this.visibleSongs.length && !this.selected.size;
    byId("span", "selected-count").textContent = this.selected.size ? `${this.selected.size} selected` : "";
    this.deleteSongs.toggleAttribute("data-empty", !this.selected.size);
    this.deleteSongs.disabled = !this.selected.size || document.body.hasAttribute("data-mutation-blocked");
  }

  private songItem(song: Song): DeleteItem {
    return { label: song.title || song.id, target: { kind: "song", song: song.id } };
  }

  private card(song: Song, artwork: Map<string, HTMLElement>): HTMLElement {
    const card = element("article", "panel song");
    const art = element("span", "art");
    art.setAttribute("aria-hidden", "true");
    if (song.art) artwork.set(song.id, art);
    const main = element("div", "song-main");
    const title = element("h3");
    const label = song.title || song.id;
    title.append(button(label, "song-title", () => this.openDetails(song)));
    const issues = song.charts.filter((chart) => chart.issue).length;
    main.append(title, element("p", "song-artist muted", song.artist || "Unknown artist"),
      element("p", "song-meta", `${count(song.charts.length, "difficulty", "difficulties")} · ${bytes(song.bytes)}`));
    if (issues) main.append(element("p", "song-meta warning", count(issues, "difficulty issue")));
    const actions = element("div", "song-actions");
    const select = element("label");
    select.append(checkbox(`Select ${label}`, this.selected.has(song.id), (checked) => {
      this.select(song.id, checked);
      this.updateSelection();
    }), document.createTextNode("Select"));
    const del = deleteButton("Delete", `Delete ${label}`, () => this.confirmDelete([this.songItem(song)]));
    actions.append(select, del);
    card.append(art, main, actions);
    return card;
  }

  private openDetails(song: Song) {
    this.detailsId = song.id;
    this.chartSelection.clear();
    this.renderDetails();
    this.details.showModal();
  }

  private renderDetails() {
    const song = this.songs.find((candidate) => candidate.id === this.detailsId);
    if (!song) {
      if (this.details.open) this.details.close();
      return;
    }
    byId("h2", "details-title").textContent = song.title || song.id;
    byId("p", "details-artist").textContent = `${song.artist || "Unknown artist"} · ${count(song.charts.length, "difficulty", "difficulties")}`;
    const content = byId("div", "details-content");
    const charts = new Set(song.charts.map((chart) => chart.id));
    this.chartSelection = new Set([...this.chartSelection].filter((id) => charts.has(id)));
    if (!song.charts.length) {
      empty(content, "No difficulties found");
      return;
    }
    const items = song.charts.map((chart): DeleteItem => ({
      label: chart.name || chart.id,
      target: { kind: "chart", song: song.id, chart: chart.id },
    }));
    content.replaceChildren(selectionRows(items, this.chartSelection, this.confirmDelete, (index) => {
      const chart = song.charts[index];
      return { size: chart.bytes, issue: chart.issue };
    }, "Select all difficulties"));
  }
}

export function deleteButton(label: string, accessibleLabel: string, action: () => void) {
  const node = button(label, "danger", action);
  node.setAttribute("aria-label", accessibleLabel);
  node.dataset.delete = "";
  node.disabled = document.body.hasAttribute("data-mutation-blocked");
  return node;
}

export function selectionRows(
  items: DeleteItem[],
  selected: Set<string>,
  confirmDelete: (items: DeleteItem[]) => void,
  metadata: (index: number) => { size: number; issue?: string },
  selectLabel: string,
): DocumentFragment {
  const key = (item: DeleteItem) => item.target.kind === "chart" ? item.target.chart
    : item.target.kind === "archive" ? item.target.archive : item.label;
  const group = element("div", "selection");
  const all = element("label");
  const status = element("span");
  status.setAttribute("aria-live", "polite");
  const bulk = deleteButton("Delete selected", "Delete selected items", () => {
    confirmDelete(items.filter((item) => selected.has(key(item))));
  });
  const list = element("div", "panel");
  const checks: HTMLInputElement[] = [];
  const selectAll = checkbox(selectLabel, false, (checked) => {
    items.forEach((item, index) => {
      if (checked) selected.add(key(item));
      else selected.delete(key(item));
      checks[index].checked = checked;
    });
    update();
  });
  const update = () => {
    const total = items.filter((item) => selected.has(key(item))).length;
    selectAll.checked = Boolean(total) && total === items.length;
    selectAll.indeterminate = Boolean(total) && total < items.length;
    status.textContent = total ? `${total} selected` : "";
    bulk.toggleAttribute("data-empty", !total);
    bulk.disabled = !total || document.body.hasAttribute("data-mutation-blocked");
  };
  all.append(selectAll, document.createTextNode(selectLabel));
  group.append(all, status, bulk);
  const rows = items.map((item, index) => {
    const row = element("div", "data-row");
    const check = checkbox(`Select ${item.label}`, selected.has(key(item)), (checked) => {
      if (checked) selected.add(key(item));
      else selected.delete(key(item));
      update();
    });
    checks.push(check);
    const name = element("div", "data-name");
    name.append(element("p", "", item.label));
    const meta = metadata(index);
    if (meta.issue) name.append(element("p", "error", meta.issue));
    row.append(check, name, element("span", "bytes", bytes(meta.size)),
      deleteButton("Delete", `Delete ${item.label}`, () => confirmDelete([item])));
    return row;
  });
  list.replaceChildren(...rows);
  update();
  const fragment = document.createDocumentFragment();
  fragment.append(group, list);
  return fragment;
}
