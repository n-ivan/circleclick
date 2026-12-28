import { Api, ApiError, type Library } from "./api";
import { byId, bytes, count, element, empty, errorText } from "./dom";
import { deleteButton, LibraryView, selectionRows, type DeleteItem } from "./library";
import { Imports } from "./imports";

type Page = "library" | "import" | "storage";

const sessionKey = "circleclick-wireless-token";
const tabs = document.querySelector<HTMLElement>(".tabs")!;
const tabButtons = [...tabs.querySelectorAll<HTMLButtonElement>("button[data-page]")];
const refreshButtons = document.querySelectorAll<HTMLButtonElement>("[data-refresh]");
const connecting = byId("section", "connecting");
const pair = byId("section", "pair");
const pairForm = byId("form", "pair-form");
const pairCode = byId("input", "pair-code");
const pairError = byId("p", "pair-error");
const workspace = byId("div", "workspace");
const notice = byId("div", "notice");
const deleteDialog = byId("dialog", "delete-dialog");
const archiveSelection = new Set<string>();

let data: Library | undefined;
let currentPage: Page = "library";
let connection: "waiting" | "checking" | "online" | "offline" = "waiting";
let refreshPending: Promise<void> | undefined;
let refreshAbort = new AbortController();
let slowTimer = 0;
let noticeTimer = 0;
let deleting = false;

const api = new Api(expire);
const library = new LibraryView(api, confirmDelete);
const imports = new Imports(api, canSend, () => showPage("import"), syncControls, () => refresh(false));

function persist(token: string) {
  api.token = token;
  try {
    if (token) sessionStorage.setItem(sessionKey, token);
    else sessionStorage.removeItem(sessionKey);
  } catch {
    // Pairing can still work when browser storage is unavailable.
  }
}

/** Shows the pairing form, the connecting screen or the workspace. */
function showScreen() {
  const ready = Boolean(api.token && data);
  pair.hidden = Boolean(api.token);
  connecting.hidden = !api.token || ready;
  workspace.hidden = !ready;
  tabs.hidden = !ready;
  if (ready) showPage(currentPage);
  else library.show(false);
}

function connectingState(text: string, error?: { title: string; message: string }) {
  connecting.toggleAttribute("data-error", Boolean(error));
  byId("h1", "connecting-title").textContent = error?.title ?? "Connecting to your 3DS";
  byId("p", "connecting-text").textContent = error?.message ?? text;
}

/** Loads the first library behind a full page, because nothing can be used until it arrives. */
async function connect() {
  const actions = byId("div", "connecting-actions");
  const retry = byId("button", "connect-again");
  connection = "checking";
  connectingState("Loading your songs…");
  actions.hidden = true;
  showScreen();
  clearTimeout(slowTimer);
  slowTimer = window.setTimeout(() => {
    connectingState("Still loading. A large library can take a while. Keep Wireless transfer open on your 3DS.");
    retry.hidden = true;
    actions.hidden = false;
  }, 8000);
  await refresh(false);
  clearTimeout(slowTimer);
  if (!api.token || data) return;
  retry.hidden = false;
  actions.hidden = false;
  retry.focus();
}

function forget(message = "") {
  clearTimeout(slowTimer);
  refreshAbort.abort();
  persist("");
  if (deleteDialog.open) deleteDialog.close();
  const details = byId("dialog", "details-dialog");
  if (details.open) details.close();
  data = undefined;
  connection = "waiting";
  library.setData(undefined);
  imports.setLibrary([], []);
  showScreen();
  pairCode.value = "";
  pairError.textContent = message;
  pairError.hidden = !message;
  pairCode.focus();
  syncControls();
}

function expire() {
  forget("Pairing expired. Enter the code shown on your 3DS.");
}

function showPage(page: Page) {
  currentPage = page;
  for (const tab of tabButtons) {
    const name = tab.dataset.page as Page;
    byId("section", name).hidden = name !== page;
    if (name === page) tab.setAttribute("aria-current", "page");
    else tab.removeAttribute("aria-current");
  }
  library.show(page === "library" && Boolean(api.token));
  syncControls();
}

function canSend() {
  return Boolean(api.token && data && connection === "online" && !deleting && !refreshPending);
}

function canDelete() {
  return canSend() && !imports.installing && !imports.activeCount;
}

function updateDevice() {
  const status = {
    waiting: "Awaiting pairing",
    checking: "Connecting…",
    online: "3DS connected",
    offline: "3DS unreachable",
  };
  byId("div", "device").dataset.connection = connection;
  byId("button", "reconnect").hidden = connection !== "offline";
  byId("span", "connection").textContent = deleting ? "Deleting…" :
    refreshPending && connection === "online" ? "Updating…" : status[connection];
  const free = byId("small", "device-free");
  free.hidden = !data;
  if (data) free.textContent = `${bytes(data.usage.free)} free`;
}

function syncControls() {
  updateDevice();
  const blocked = !canDelete();
  document.body.toggleAttribute("data-mutation-blocked", blocked);
  for (const control of document.querySelectorAll<HTMLButtonElement>("button[data-delete]")) {
    control.disabled = blocked || control.hasAttribute("data-empty");
  }
  for (const control of refreshButtons) {
    control.disabled = Boolean(refreshPending) || deleting || imports.installing;
    control.setAttribute("aria-busy", String(Boolean(refreshPending)));
  }
  const queueCount = byId("span", "queue-count");
  queueCount.hidden = !imports.activeCount;
  queueCount.textContent = String(imports.activeCount);
  imports.syncControls();
}

function showNotice(message: string, tone: "info" | "busy" | "error" = "info") {
  byId("p", "notice-text").textContent = message;
  notice.hidden = false;
  notice.dataset.tone = tone;
  clearTimeout(noticeTimer);
  if (tone === "info") noticeTimer = window.setTimeout(() => { notice.hidden = true; }, 5000);
}

function refresh(manual: boolean): Promise<void> {
  if (!api.token) return Promise.resolve();
  if (refreshPending) return refreshPending;
  refreshAbort = new AbortController();
  const { signal } = refreshAbort;
  const load = async () => {
    try {
      const next = await api.library(signal);
      if (signal.aborted) return;
      const first = !data;
      data = next;
      connection = "online";
      if (first) showScreen();
      library.setData(next);
      renderStorage();
      imports.setLibrary(next.songs.map((song) => song.id), next.skins, next.usage.free);
      if (manual) showNotice("Library and storage updated.");
    } catch (error) {
      if (signal.aborted) return;
      connection = "offline";
      if (data) {
        showNotice(errorText(error, "Could not reach the 3DS. Check the Wireless transfer screen and refresh."), "error");
      } else {
        connectingState("", {
          title: error instanceof ApiError ? "Couldn’t load your library" : "Couldn’t reach your 3DS",
          message: errorText(error, "Check that Wireless transfer is still open on the 3DS, then try again."),
        });
      }
    }
  };
  refreshPending = load().finally(() => {
    refreshPending = undefined;
    syncControls();
  });
  syncControls();
  return refreshPending;
}

async function pairWithCode(event: SubmitEvent) {
  event.preventDefault();
  if (!pairForm.reportValidity()) return;
  const submit = pairForm.querySelector("button")!;
  submit.disabled = true;
  submit.setAttribute("aria-busy", "true");
  submit.textContent = "Pairing…";
  pairCode.readOnly = true;
  pairError.hidden = true;
  try {
    const result = await api.pair(pairCode.value);
    if (typeof result.token !== "string" || !result.token) throw new Error("The 3DS did not return a pairing token.");
    persist(result.token);
    pairCode.value = "";
    notice.hidden = true;
    void connect();
  } catch (error) {
    const status = error instanceof ApiError ? error.status : 0;
    pairError.textContent = status === 401 ? "That code doesn’t match. Check the code on your 3DS and try again."
      : status === 429 ? "Too many attempts. Wait 30 seconds, then try again."
      : errorText(error, "Could not reach the 3DS. Check the Wireless transfer screen and try again.");
    pairError.hidden = false;
    pairCode.focus();
  } finally {
    pairCode.readOnly = false;
    submit.disabled = false;
    submit.removeAttribute("aria-busy");
    submit.textContent = "Pair with 3DS";
  }
}

const storageLabels = [
  { key: "songs", label: "Songs", color: "#24e9f2" },
  { key: "skins", label: "Skins", color: "#ffd84d" },
  { key: "cache", label: "Cache", color: "#f58aca" },
  { key: "settings", label: "Settings", color: "#ffa86b" },
  { key: "scores", label: "Scores", color: "#b8abff" },
  { key: "archives", label: "Archives", color: "#71dda2" },
  { key: "free", label: "Free", color: "#374e78" },
] as const;

function renderStorage() {
  const host = byId("div", "storage-content");
  if (!data) return;
  const { usage, archives } = data;
  const layout = element("div", "storage-layout");
  const overview = element("div", "panel storage-card");
  overview.append(element("h2", "", "SD card"));
  const total = storageLabels.reduce((sum, { key }) => sum + usage[key], 0);
  const bar = element("div", "storage-bar");
  bar.setAttribute("aria-hidden", "true");
  const legend = element("dl", "storage-usage");
  for (const { key, color, label } of storageLabels) {
    const segment = element("span");
    segment.style.backgroundColor = color;
    segment.style.flexBasis = total ? `${100 * usage[key] / total}%` : "0";
    bar.append(segment);
    const row = element("div");
    const name = element("dt");
    const swatch = element("span", "swatch");
    swatch.style.backgroundColor = color;
    name.append(swatch, document.createTextNode(label));
    row.append(name, element("dd", "bytes", bytes(usage[key])));
    legend.append(row);
  }
  const cache = element("div", "actions");
  const clearCache = deleteButton("Clear cache", "Clear cache", () => confirmDelete([{
    label: "Cache", target: { kind: "cache" },
  }]));
  clearCache.disabled ||= usage.cache === 0;
  clearCache.toggleAttribute("data-empty", usage.cache === 0);
  cache.append(clearCache);
  overview.append(bar, legend, cache);
  const archiveList = element("div", "storage-archives");
  const present = new Set(archives.map((archive) => archive.id));
  for (const id of archiveSelection) if (!present.has(id)) archiveSelection.delete(id);
  const archiveHeading = element("div", "heading");
  archiveHeading.append(element("h2", "", "Archives"));
  archiveList.append(archiveHeading);
  if (!archives.length) {
    const message = element("div", "panel");
    empty(message, "No archives on the SD card");
    archiveList.append(message);
  } else {
    archiveList.append(selectionRows(
      archives.map((archive) => ({ label: archive.id, target: { kind: "archive", archive: archive.id } })),
      archiveSelection, confirmDelete, (index) => ({ size: archives[index].bytes }), "Select all archives",
    ));
  }
  layout.append(overview, archiveList);
  host.replaceChildren(layout);
}

function confirmDelete(items: DeleteItem[]) {
  if (!items.length || !canDelete() || deleteDialog.open) return;
  const kind = items[0].target.kind;
  const labels = { song: "song", chart: "difficulty", archive: "archive", cache: "cache" };
  const label = labels[kind];
  byId("h2", "delete-title").textContent = kind === "cache" ? "Clear cache?" :
    `Delete ${count(items.length, label, kind === "chart" ? "difficulties" : `${label}s`)}?`;
  byId("p", "delete-message").textContent = kind === "song"
    ? "This permanently removes the selected song folders, including their difficulties and artwork."
    : "This permanently removes the listed data from the SD card.";
  const list = byId("ul", "delete-items");
  list.replaceChildren(...items.slice(0, 8).map((item) => element("li", "", item.label)));
  if (items.length > 8) list.append(element("li", "", `And ${items.length - 8} more`));
  const confirm = deleteDialog.querySelector<HTMLButtonElement>('button[value="delete"]')!;
  confirm.textContent = kind === "cache" ? "Clear cache" : "Delete";
  deleteDialog.returnValue = "";
  deleteDialog.addEventListener("close", () => {
    if (deleteDialog.returnValue === "delete" && canDelete()) void deleteItems(items);
  }, { once: true });
  deleteDialog.showModal();
}

async function deleteItems(items: DeleteItem[]) {
  deleting = true;
  syncControls();
  let removed = 0;
  let failed = 0;
  let reason = "";
  const token = api.token;
  try {
    for (const [index, item] of items.entries()) {
      showNotice(item.target.kind === "cache" ? "Clearing cache…"
        : `Deleting ${item.label}${items.length > 1 ? ` (${index + 1} of ${items.length})` : ""}…`, "busy");
      try {
        await api.delete(item.target);
        removed++;
      } catch (error) {
        failed++;
        reason ||= errorText(error, "Could not reach the 3DS.");
        if (!(error instanceof ApiError) || api.token !== token) break;
      }
    }
    if (api.token !== token) return;
    await refresh(false);
    if (api.token !== token) return;
    if (failed) {
      const remaining = items.length - removed - failed;
      showNotice(`${removed} deleted. ${failed} failed.${remaining ? ` ${remaining} left to delete.` : ""} ${reason}`, "error");
    } else if (connection === "online") {
      showNotice(items[0].target.kind === "cache" ? "Cache cleared." : `${count(removed, "item")} deleted.`);
    }
  } finally {
    deleting = false;
    syncControls();
  }
}

pairForm.addEventListener("submit", (event) => void pairWithCode(event));
pairCode.addEventListener("input", () => {
  pairCode.value = pairCode.value.replace(/[^0-9]/g, "");
  pairError.hidden = true;
});
for (const tab of tabButtons) tab.addEventListener("click", () => showPage(tab.dataset.page as Page));
for (const refreshButton of refreshButtons) refreshButton.addEventListener("click", () => void refresh(true));
byId("button", "connect-again").addEventListener("click", () => void connect());
byId("button", "new-code").addEventListener("click", () => forget());
byId("button", "notice-close").addEventListener("click", () => { notice.hidden = true; });

try {
  api.token = sessionStorage.getItem(sessionKey) || "";
} catch {
  api.token = "";
}
if (api.token) {
  void connect();
} else {
  showScreen();
  pairCode.focus();
}
syncControls();
