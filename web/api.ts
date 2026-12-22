export interface Chart {
  id: string;
  name: string;
  bytes: number;
  issue: string;
}

export interface Song {
  id: string;
  title: string;
  artist: string;
  bytes: number;
  art: boolean;
  charts: Chart[];
}

export interface Library {
  songs: Song[];
  archives: { id: string; bytes: number }[];
  usage: Record<"songs" | "cache" | "settings" | "scores" | "archives" | "free", number>;
}

export type DeleteTarget =
  | { kind: "song"; song: string }
  | { kind: "chart"; song: string; chart: string }
  | { kind: "archive"; archive: string }
  | { kind: "cache" };

export class ApiError extends Error {
  constructor(readonly status: number, message: string) {
    super(message);
  }
}

function apiError(status: number, body: unknown): ApiError {
  const reason = body && typeof body === "object" && "error" in body && typeof body.error === "string"
    ? body.error
    : "";
  return new ApiError(status, reason || `The 3DS returned an error (HTTP ${status}).`);
}

export class Api {
  token = "";

  constructor(private readonly onExpired: () => void) {}

  private fail(status: number, body: unknown, token: string): never {
    if (token && this.token === token && status === 401) this.onExpired();
    throw apiError(status, body);
  }

  private async request(path: string, init: RequestInit = {}, token = this.token): Promise<Response> {
    const headers = new Headers(init.headers);
    if (token) headers.set("Authorization", `Bearer ${token}`);
    const response = await fetch(path, { ...init, headers, cache: "no-store", redirect: "error" });
    if (!response.ok) this.fail(response.status, await response.json().catch(() => null), token);
    return response;
  }

  async benchmark() {
    return (await this.request('/api/benchmark')).blob();
  }

  private async textPost<T>(path: string, body: string, token = this.token): Promise<T> {
    const response = await this.request(path, {
      method: "POST",
      headers: { "Content-Type": "text/plain" },
      body,
    }, token);
    return response.json();
  }

  pair(code: string) {
    return this.textPost<{ token: string }>("/api/pair", code, "");
  }

  async library(): Promise<Library> {
    return (await this.request("/api/library")).json();
  }

  async artwork(song: string, signal: AbortSignal): Promise<Blob | undefined> {
    const response = await this.request(`/api/art?song=${encodeURIComponent(song)}`, { signal });
    const type = response.headers.get("Content-Type") || "";
    const limit = 8 * 1024 * 1024;
    if (!type.startsWith("image/") || Number(response.headers.get("Content-Length")) > limit) {
      await response.body?.cancel();
      return;
    }
    const reader = response.body?.getReader();
    if (!reader) return;
    const chunks: Uint8Array<ArrayBuffer>[] = [];
    let bytes = 0;
    try {
      while (true) {
        const next = await reader.read();
        if (next.done) return new Blob(chunks, { type });
        bytes += next.value.byteLength;
        if (bytes > limit) return;
        chunks.push(next.value);
      }
    } finally {
      await reader.cancel().catch(() => {});
    }
  }

  delete(target: DeleteTarget) {
    return this.textPost<{ ok: true }>("/api/delete", new URLSearchParams({ ...target }).toString());
  }

  install(name: string, stream: Blob, signal: AbortSignal, progress: (sent: number) => void): Promise<void> {
    const token = this.token;
    return new Promise((resolve, reject) => {
      if (signal.aborted) {
        reject(new DOMException("Transfer cancelled.", "AbortError"));
        return;
      }
      const xhr = new XMLHttpRequest();
      const abort = () => xhr.abort();
      signal.addEventListener("abort", abort, { once: true });
      xhr.open("POST", `/api/install?name=${encodeURIComponent(name)}`);
      xhr.responseType = "json";
      xhr.setRequestHeader("Authorization", `Bearer ${token}`);
      xhr.setRequestHeader("Content-Type", "application/octet-stream");
      xhr.upload.onprogress = (event) => progress(Math.min(event.loaded, stream.size));
      xhr.upload.onload = () => progress(stream.size);
      xhr.onload = () => {
        if (xhr.status >= 200 && xhr.status < 300 && xhr.response?.ok === true) {
          resolve();
          return;
        }
        try {
          this.fail(xhr.status, xhr.response, token);
        } catch (error) {
          reject(error);
        }
      };
      xhr.onerror = () => reject(new Error("The connection to the 3DS was interrupted."));
      xhr.onabort = () => reject(new DOMException("Transfer cancelled.", "AbortError"));
      xhr.onloadend = () => signal.removeEventListener("abort", abort);
      // A Blob lets the browser send Content-Length from its known size.
      xhr.send(stream);
    });
  }
}
