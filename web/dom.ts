export function byId<K extends keyof HTMLElementTagNameMap>(tag: K, id: string): HTMLElementTagNameMap[K] {
  const element = document.getElementById(id);
  if (element?.localName !== tag) throw new Error(`Missing ${tag}#${id}`);
  return element as HTMLElementTagNameMap[K];
}

export function element<K extends keyof HTMLElementTagNameMap>(
  tag: K, className = "", text = "",
): HTMLElementTagNameMap[K] {
  const node = document.createElement(tag);
  node.className = className;
  node.textContent = text;
  return node;
}

export function button(label: string, className: string, action: () => void): HTMLButtonElement {
  const node = element("button", className, label);
  node.type = "button";
  node.addEventListener("click", action);
  return node;
}

export function checkbox(label: string, checked: boolean, change: (checked: boolean) => void): HTMLInputElement {
  const node = element("input");
  node.type = "checkbox";
  node.setAttribute("aria-label", label);
  node.checked = checked;
  node.addEventListener("change", () => change(node.checked));
  return node;
}

export function empty(container: HTMLElement, title: string, message = "", panel = false) {
  const node = element("div", panel ? "empty panel" : "empty");
  node.append(element("h3", "", title));
  if (message) node.append(element("p", "", message));
  container.replaceChildren(node);
}

export function bytes(size: number): string {
  const units = ["B", "KB", "MB", "GB", "TB"];
  let value = size;
  let unit = 0;
  while (value >= 1024 && unit < units.length - 1) {
    value /= 1024;
    unit++;
  }
  return `${value.toLocaleString(undefined, { maximumFractionDigits: unit ? 1 : 0 })} ${units[unit]}`;
}

export function count(size: number, singular: string, plural = `${singular}s`): string {
  return `${size.toLocaleString()} ${size === 1 ? singular : plural}`;
}

export function errorText(error: unknown, fallback: string): string {
  return error instanceof Error && error.message && !(error instanceof TypeError) ? error.message : fallback;
}
