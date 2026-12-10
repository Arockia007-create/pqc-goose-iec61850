// Loads measured results produced by scripts/aggregate.py, and talks to the optional live backend
// (scripts/live_server.py). Nothing in the dashboard is computed from constants: every number comes from here.

export async function loadResults() {
  const r = await fetch("./results.json", { cache: "no-store" });
  if (!r.ok) throw new Error(`results.json: HTTP ${r.status}`);
  return r.json();
}

export async function liveStatus() {
  try {
    const r = await fetch("/api/status", { cache: "no-store" });
    if (!r.ok) return null;
    return r.json();
  } catch {
    return null;
  }
}

export async function runLive({ mode, dataset, frames, periodUs, attackEvery, handshake }) {
  const r = await fetch("/api/run", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ mode, dataset, frames, period_us: periodUs, attack_every: attackEvery, handshake }),
  });
  if (!r.ok) throw new Error(await r.text());
  return r.json();
}

export function download(name, text, type) {
  const url = URL.createObjectURL(new Blob([text], { type }));
  const a = document.createElement("a");
  a.href = url;
  a.download = name;
  a.click();
  URL.revokeObjectURL(url);
}

export function toCsv(rows) {
  if (!rows.length) return "";
  const cols = Object.keys(rows[0]);
  const esc = (v) => {
    const s = v === null || v === undefined ? "" : String(v);
    return /[",\n]/.test(s) ? `"${s.replace(/"/g, '""')}"` : s;
  };
  return [cols.join(","), ...rows.map((r) => cols.map((c) => esc(r[c])).join(","))].join("\n");
}

export const MODE_KEYS = {
  none: 0, "HMAC-SHA256-128": 1, "AES-128-GMAC": 2, "Ed25519-per-frame": 3, "ECDSA-P256-per-frame": 4, "ML-DSA-65-per-frame": 5,
};
export const DATASETS = ["trip (3 values)", "medium (24 values)", "large (120 values)"];

export const fmt = (v, d = 1) => (v === null || v === undefined || Number.isNaN(v) ? "–" : Number(v).toFixed(d));
export const fmtInt = (v) => (v === null || v === undefined ? "–" : Number(v).toLocaleString("en-US"));
