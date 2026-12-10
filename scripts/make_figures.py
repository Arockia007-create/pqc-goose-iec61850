#!/usr/bin/env python3
"""Static result figures for the documentation, drawn only from measured files in results/.

usage: python3 scripts/make_figures.py      -> docs/research/figures/*.png
Needs matplotlib. Every value plotted is read from results/csv or results/raw/frames; nothing is typed in.
"""
import csv, glob, os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CSV = os.path.join(ROOT, "results", "csv")
FRAMES = os.path.join(ROOT, "results", "raw", "frames")
OUT = os.path.join(ROOT, "docs", "research", "figures")

TEXT, TEXT2, GRID, SURFACE = "#191919", "#666666", "#e6e6e6", "#ffffff"
BLUE, ORANGE, AQUA, GRAY, RED = "#257de0", "#f47230", "#00b894", "#a3a3a3", "#d93a3a"
NOTE = "Measured on one cloud VM (Xeon 2.3 GHz, 4 vCPU, Ubuntu 24.04), GOOSE over a Linux veth pair (simulated Ethernet)."

plt.rcParams.update({
    "font.family": "DejaVu Sans", "font.size": 10, "text.color": TEXT, "axes.labelcolor": TEXT2,
    "axes.edgecolor": GRID, "xtick.color": TEXT2, "ytick.color": TEXT2, "axes.grid": True,
    "grid.color": GRID, "grid.linewidth": 0.8, "axes.axisbelow": True, "figure.facecolor": SURFACE,
    "axes.facecolor": SURFACE, "axes.spines.top": False, "axes.spines.right": False, "figure.dpi": 100,
})


def rows(name):
    with open(os.path.join(CSV, name)) as f:
        return list(csv.DictReader(f))


def finish(fig, name, title):
    fig.suptitle(title, x=0.01, ha="left", fontsize=13, fontweight="bold")
    fig.text(0.01, -0.06, NOTE, fontsize=8, color=TEXT2)
    fig.savefig(os.path.join(OUT, name), dpi=200, bbox_inches="tight")
    plt.close(fig)
    print("wrote", os.path.join("docs", "research", "figures", name))


def short(cfg):
    return (cfg.replace("Classical ", "").replace("PQC ", "").replace("Hybrid ", "Hybrid\n")
            .replace(" + ", " +\n", 1) if not cfg.startswith("Hybrid") else "Hybrid\nX25519+ML-KEM-768 +\nEd25519+ML-DSA-65")


def fig_handshake():
    r = [x for x in rows("expAB_handshakes.csv") if x["measurement"] == "CPU total"]
    veth = {x["configuration"]: x for x in rows("expAB_handshakes.csv") if x["measurement"] == "wall-clock TCP veth"}
    names = [short(x["configuration"]) for x in r]
    colors = [BLUE if x["configuration"].startswith("PQC") else GRAY for x in r]
    fig, (a, b) = plt.subplots(1, 2, figsize=(11, 4.2), gridspec_kw={"wspace": 0.55})
    y = range(len(r))
    med = [float(x["median_us"]) for x in r]
    a.barh(y, med, color=colors, height=0.55)
    a.scatter([float(x["p99_us"]) for x in r], y, marker="|", s=250, color=TEXT, zorder=3, label="p99")
    a.scatter([float(veth[x["configuration"]]["median_us"]) for x in r], y, marker="o", s=40, facecolor=SURFACE,
              edgecolor=TEXT, zorder=3, label="median over TCP across veth")
    for i, v in enumerate(med):
        a.text(v / 2, i, f"{v:.0f}", va="center", ha="center", color=SURFACE, fontsize=9, fontweight="bold")
    a.set_yticks(list(y), names); a.invert_yaxis()
    a.set_xlabel("µs, both parties (bar = median CPU)"); a.set_title("Handshake time", loc="left", fontsize=11)
    a.set_xlim(0, 1900)
    a.legend(frameon=False, fontsize=8, loc="upper right")
    by = [int(x["bytes_on_wire"]) for x in r]
    b.barh(y, by, color=colors, height=0.55); b.set_xscale("log")
    for i, v in enumerate(by):
        b.text(v * 1.15, i, f"{v:,} B", va="center", fontsize=9)
    b.set_yticks(list(y), names); b.invert_yaxis(); b.set_xlim(100, 60000)
    b.set_xlabel("bytes on the wire, 3 messages (log scale)"); b.set_title("Handshake size", loc="left", fontsize=11)
    finish(fig, "handshake_cost.png", "Session establishment: post-quantum vs classical")


def fig_per_frame():
    r = [x for x in rows("expC_per_frame.csv") if x["dataset"].startswith("trip")]
    names = [x["protection"] for x in r]
    sym = {"none": GRAY, "HMAC-SHA256-128": AQUA, "AES-128-GMAC": AQUA}
    colors = [sym.get(n, ORANGE) for n in names]
    fig, (a, b) = plt.subplots(1, 2, figsize=(11, 3.8), gridspec_kw={"wspace": 0.6})
    y = range(len(r))
    cost = [float(x["publisher_median_us"]) + float(x["subscriber_median_us"]) for x in r]
    a.barh(y, cost, color=colors, height=0.55); a.set_xscale("log"); a.set_xlim(0.1, 1000)
    for i, v in enumerate(cost):
        a.text(v * 1.15, i, f"{v:.2f} µs" if v < 10 else f"{v:.0f} µs", va="center", fontsize=9)
    a.set_yticks(list(y), names); a.invert_yaxis()
    a.set_xlabel("publisher + subscriber CPU per frame, median µs (log)")
    a.set_title("Per-frame processing cost (trip frame)", loc="left", fontsize=11)
    size = [int(x["frame_B"]) for x in r]
    b.barh(y, size, color=colors, height=0.55)
    b.axvline(1518, color=RED, linewidth=1.5, linestyle="--")
    b.text(1580, -0.45, "1500-byte MTU (1518 B frame)", color=RED, fontsize=8, va="center")
    for i, v in enumerate(size):
        b.text(v + 40, i, f"{v:,} B", va="center", fontsize=9)
    b.set_yticks(list(y), names); b.invert_yaxis(); b.set_xlim(0, 4300)
    b.set_xlabel("frame size, bytes"); b.set_title("Frame size", loc="left", fontsize=11)
    finish(fig, "per_frame_cost.png", "Per-frame protection: symmetric tags (green) vs per-frame signatures (orange)")


def load_frames(pattern):
    v = []
    for p in sorted(glob.glob(os.path.join(FRAMES, pattern))):
        with open(p) as f:
            v += [float(x["total_us"]) for x in csv.DictReader(f) if x["total_us"]]
    return sorted(v)


def fig_ccdf():
    fig, a = plt.subplots(figsize=(9, 4.6))
    series = [("no protection", "m0_d0_t*.csv", GRAY), ("HMAC-SHA256-128", "m1_d0_t*.csv", BLUE),
              ("AES-128-GMAC", "m2_d0_t*.csv", ORANGE)]
    for label, pat, col in series:
        v = load_frames(pat)
        n = len(v)
        ccdf = [1 - i / n for i in range(n)]
        a.step(v, ccdf, where="post", color=col, linewidth=2, label=f"{label} (n = {n:,})")
    a.set_xscale("log"); a.set_yscale("log")
    a.axvline(3000, color=RED, linewidth=1.5, linestyle="--")
    a.text(3150, 0.3, "3 ms\ndeadline", color=RED, fontsize=9)
    a.set_xlabel("one-way transfer time, µs (log)"); a.set_ylabel("share of frames slower than x (log)")
    a.set_ylim(1e-5, 1.2)
    a.legend(frameon=False, fontsize=9, loc="lower left")
    finish(fig, "transfer_time_ccdf.png",
           "Transfer-time tail, trip frames at 1 ms, ML-KEM-768 + ML-DSA-65 session (3 trials pooled)")


def fig_e2e():
    want = [("m0_d0", "none, baseline"), ("m1_d0", "HMAC, baseline"), ("m2_d0", "GMAC, baseline"),
            ("m1_d0_classic", "HMAC, classical session"), ("m1_d0_rt", "HMAC, SCHED_FIFO"),
            ("m2_d0_rt", "GMAC, SCHED_FIFO"), ("m1_d0_load", "HMAC, CPU load"),
            ("m2_d0_loadrt", "GMAC, load + SCHED_FIFO"), ("m4_d0", "ECDSA per frame"),
            ("m5_d0_jumbo", "ML-DSA-65 per frame, MTU 9000")]
    d = {x["run"]: x for x in rows("expD_end_to_end.csv")}
    sel = [(d[k], lab) for k, lab in want if k in d]
    fig, a = plt.subplots(figsize=(9, 4.8))
    y = range(len(sel))
    for i, (x, lab) in enumerate(sel):
        p99, mx = float(x["p99_us"]), float(x["max_us"])
        a.plot([p99, mx], [i, i], color=GRID, linewidth=2, zorder=1)
        a.scatter([p99], [i], color=BLUE, s=60, zorder=3, label="p99" if i == 0 else None)
        a.scatter([mx], [i], color=TEXT, marker="D", s=40, zorder=3, label="max (worst frame)" if i == 0 else None)
        a.text(max(mx, 3000) * 1.25, i, f"{int(x['deadline_misses'])} of {int(x['sent']):,} over 3 ms",
               va="center", fontsize=8, color=TEXT2)
    a.axvline(3000, color=RED, linewidth=1.5, linestyle="--")
    a.set_xscale("log"); a.set_xlim(50, 400000)
    a.set_yticks(list(y), [lab for _, lab in sel]); a.invert_yaxis()
    a.set_xlabel("one-way transfer time, µs (log); red line = 3 ms")
    a.legend(frameon=False, fontsize=9, loc="lower right", bbox_to_anchor=(1.0, 1.0), ncol=2)
    finish(fig, "e2e_p99_max.png", "End-to-end runs: p99 and worst frame against the 3 ms deadline")


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    fig_handshake(); fig_per_frame(); fig_ccdf(); fig_e2e()
