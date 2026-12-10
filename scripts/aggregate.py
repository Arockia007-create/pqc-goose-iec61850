"""Aggregates results/raw/* into results/results.json (dashboard input), results/csv/*.csv and results/RESULTS.md.

Trials: for micro-benchmarks every statistic is reported as the median over trials, with the per-trial medians
kept so spread across trials is visible. For end-to-end runs the per-frame logs of all trials are pooled before
percentiles are computed. Nothing here invents a value: every number comes from a raw file."""
import csv, glob, json, os, re, statistics as st

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RAW = os.path.join(ROOT, "results", "raw")
OUT = os.path.join(ROOT, "results")
STATS = ["min_us", "median_us", "mean_us", "p95_us", "p99_us", "p999_us", "max_us", "stddev_us"]


def read_rows(pattern):
    rows = {}
    files = sorted(glob.glob(os.path.join(RAW, pattern)))
    for f in files:
        with open(f) as fh:
            for r in csv.DictReader(fh):
                if not r.get("name"):
                    continue
                rows.setdefault((r["group"], r["name"]), []).append(r)
    return rows, len(files)


def combine(trials):
    out = {"n_per_trial": int(trials[0]["n"]), "bytes": int(trials[0]["bytes"]), "trials": len(trials)}
    for s in STATS:
        vals = [float(t[s]) for t in trials]
        out[s] = round(st.median(vals), 3)
    out["trial_medians_us"] = [round(float(t["median_us"]), 3) for t in trials]
    return out


def pct(sorted_vals, p):
    if not sorted_vals:
        return None
    i = min(len(sorted_vals) - 1, int(p * len(sorted_vals)))
    return sorted_vals[i]


def main():
    res = {"generated_by": "scripts/aggregate.py", "provenance": "measured", "units": "microseconds unless noted"}
    res["environment"] = json.load(open(os.path.join(RAW, "environment.json")))

    # ---------- Experiments A + B: primitives and in-process handshakes ----------
    rows, ntr = read_rows("crypto_t*.csv")
    res["trials"] = ntr
    kex, sig, hs = {}, {}, {}
    for (g, name), trials in rows.items():
        c = combine(trials)
        if g == "kex":
            alg, op = name.rsplit(" ", 1)
            kex.setdefault(alg, {})[op] = c
        elif g == "sig":
            alg, op = name.rsplit(" ", 1)
            sig.setdefault(alg, {})[op] = c
        elif g == "handshake":
            cfg, part = name.rsplit(" ", 1)
            hs.setdefault(cfg, {})[part] = c
    # sizes (bytes column semantics documented in bench_crypto.c)
    for alg, d in kex.items():
        d["sizes"] = {"public_key": d["keygen"]["bytes"], "ciphertext": d["encaps"]["bytes"], "shared_secret": d["decaps"]["bytes"]}
        d["total_median_us"] = round(sum(d[o]["median_us"] for o in ("keygen", "encaps", "decaps")), 3)
    for alg, d in sig.items():
        d["sizes"] = {"public_key": d["keygen"]["bytes"], "signature": d["sign"]["bytes"]}
    res["kex"], res["sig"], res["handshake_cpu"] = kex, sig, hs

    # ---------- handshakes over TCP ----------
    hn = {}
    for link, pat in (("loopback", "handshake_lo_t*.csv"), ("veth", "handshake_veth_t*.csv")):
        r2, _ = read_rows(pat)
        for (g, name), trials in r2.items():
            cfg = name.split("|")[0]
            hn.setdefault(cfg, {})[link] = combine(trials)
    res["handshake_net"] = hn

    # ---------- Experiment C: per-frame protection ----------
    r3, _ = read_rows("frame_t*.csv")
    fr = {}
    for (g, name), trials in r3.items():
        ds, mode, what = name.split("|")
        fr.setdefault(ds, {}).setdefault(mode, {})[g.replace("frame-", "")] = combine(trials)
    for ds, modes in fr.items():
        base = modes.get("none", {})
        for mode, d in modes.items():
            d["frame_bytes"] = d["pub"]["bytes"]
            d["overhead_bytes"] = d["pub"]["bytes"] - base["pub"]["bytes"] if base else None
            d["fits_1500B_mtu"] = d["pub"]["bytes"] <= 1514  # 1500 B payload + 14 B Ethernet header
    res["frame"] = fr

    # ---------- Experiment D: end-to-end ----------
    e2e = {}
    for jf in sorted(glob.glob(os.path.join(RAW, "e2e_*.json"))):
        tag = os.path.basename(jf)[4:-5]
        txt = open(jf).read().strip()
        if not txt:
            continue
        summ = json.loads(txt)
        m = re.match(r"m(\d)_d(\d)_(.+)", tag)
        variant = re.sub(r"(^|_)t\d+$", "", m.group(3)) or "baseline"
        key = f"m{m.group(1)}_d{m.group(2)}" + ("" if variant == "baseline" else "_" + variant)
        e = e2e.setdefault(key, {"mode": summ["mode"], "dataset": summ["dataset"], "variant": variant, "runs": []})
        e["runs"].append(summ)
        frames = []
        lost = 0
        with open(os.path.join(RAW, "frames", tag + ".csv")) as fh:
            for r in csv.DictReader(fh):
                if r["total_us"]:
                    frames.append({k: float(r[k]) for k in ("total_us", "publisher_us", "network_us", "subscriber_us")})
                else:
                    lost += 1
        e.setdefault("_frames", []).extend(frames)
        e["lost_total"] = e.get("lost_total", 0) + lost
        if "series" not in e:
            e["series"] = [round(f["total_us"], 2) for f in frames[:600]]
    for key, e in e2e.items():
        fr_ = e.pop("_frames")
        sent = sum(r["sent"] for r in e["runs"])
        tot = sorted(f["total_us"] for f in fr_)
        def comp(k):
            v = sorted(f[k] for f in fr_)
            if not v:
                return None
            return {"min": round(v[0], 2), "median": round(pct(v, .5), 2), "mean": round(st.mean(v), 2),
                    "p95": round(pct(v, .95), 2), "p99": round(pct(v, .99), 2), "max": round(v[-1], 2)}
        misses = sum(1 for x in tot if x > 3000)
        attr = {"network": 0, "publisher": 0, "subscriber": 0}
        for f in fr_:
            if f["total_us"] > 3000:
                dom = max(("network", "publisher", "subscriber"), key=lambda k: f[k + "_us"])
                attr[dom] += 1
        e["pooled"] = {
            "frames_sent": sent, "frames_received": len(tot), "frames_lost": sent - len(tot),
            "deadline_misses": misses,
            "miss_dominant_component": attr,
            "compliance_pct": round(100.0 * (len(tot) - misses) / sent, 4) if sent else 0,
            "total": comp("total_us"), "publisher": comp("publisher_us"), "network": comp("network_us"),
            "subscriber": comp("subscriber_us"),
            "jitter_us": round(st.mean(r["jitter_us"] for r in e["runs"]), 2),
            "stddev_us": round(st.pstdev(tot), 2) if len(tot) > 1 else 0,
            "budget_remaining_at_p99_us": round(3000 - pct(tot, .99), 1) if tot else None,
            "throughput_fps": round(st.mean(r["throughput_fps"] for r in e["runs"]), 1),
            "pub_cpu_us_per_frame": round(st.mean(r["pub_cpu_us_per_frame"] for r in e["runs"]), 2),
            "sub_cpu_us_per_frame": round(st.mean(r["sub_cpu_us_per_frame"] for r in e["runs"]), 2),
            "pub_cpu_util_pct": round(st.mean(r["pub_cpu_util_pct"] for r in e["runs"]), 2),
            "sub_cpu_util_pct": round(st.mean(r["sub_cpu_util_pct"] for r in e["runs"]), 2),
            "max_rss_kb": max(r["max_rss_kb"] for r in e["runs"]),
            "frame_bytes": e["runs"][0]["frame_bytes"],
            "handshake": e["runs"][0]["handshake"],
            "attacks_injected": {k: sum(r["attacks_injected"][k] for r in e["runs"]) for k in e["runs"][0]["attacks_injected"]},
            "rejected": {k: sum(r["rejected"][k] for r in e["runs"]) for k in e["runs"][0]["rejected"]},
            "duplicates_accepted": sum(r["duplicates_accepted"] for r in e["runs"]),
        }
        # histogram of total latency (10 us bins up to the p99.9, then overflow)
        if tot:
            hi = max(50.0, pct(tot, .999))
            width = max(5.0, round(hi / 40 / 5) * 5)
            bins = {}
            for x in tot:
                b = min(int(x // width), int(hi // width) + 1)
                bins[b] = bins.get(b, 0) + 1
            e["histogram"] = [{"from_us": b * width, "to_us": (b + 1) * width, "count": c} for b, c in sorted(bins.items())]
    res["e2e"] = e2e

    # platform evidence for tail latency: hypervisor steal time since boot
    try:
        steal = int(open("/proc/stat").readline().split()[8])
        res["environment"]["cpu_steal_ticks_since_boot"] = steal
    except Exception:
        pass
    allm = {"network": 0, "publisher": 0, "subscriber": 0}
    nfr = 0
    for e in e2e.values():
        for k, v in e["pooled"]["miss_dominant_component"].items():
            allm[k] += v
        nfr += e["pooled"]["frames_received"]
    res["deadline_miss_attribution"] = {"frames_received_all_runs": nfr, "misses_by_dominant_component": allm,
        "note": "For each frame over 3 ms, the stage (publisher = encode+tag+send call, network = kernel+veth+wakeup, subscriber = verify+parse+callback) that took the longest."}

    # ---------- Experiment E ----------
    with open(os.path.join(RAW, "security_tests.csv")) as fh:
        res["security_tests"] = list(csv.DictReader(fh))

    # ---------- write outputs ----------
    json.dump(res, open(os.path.join(OUT, "results.json"), "w"), indent=1)
    write_csvs(res)
    write_md(res)


def write_csvs(res):
    d = os.path.join(OUT, "csv")
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "expA_key_establishment.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["algorithm", "operation", "median_us", "p95_us", "p99_us", "mean_us", "trial_medians_us", "public_key_B", "ciphertext_B"])
        for a, x in res["kex"].items():
            for op in ("keygen", "encaps", "decaps"):
                w.writerow([a, op, x[op]["median_us"], x[op]["p95_us"], x[op]["p99_us"], x[op]["mean_us"], " ".join(map(str, x[op]["trial_medians_us"])), x["sizes"]["public_key"], x["sizes"]["ciphertext"]])
    with open(os.path.join(d, "expB_signatures.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["algorithm", "operation", "median_us", "p95_us", "p99_us", "mean_us", "trial_medians_us", "public_key_B", "signature_B"])
        for a, x in res["sig"].items():
            for op in ("keygen", "sign", "verify"):
                w.writerow([a, op, x[op]["median_us"], x[op]["p95_us"], x[op]["p99_us"], x[op]["mean_us"], " ".join(map(str, x[op]["trial_medians_us"])), x["sizes"]["public_key"], x["sizes"]["signature"]])
    with open(os.path.join(d, "expAB_handshakes.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["configuration", "measurement", "median_us", "p95_us", "p99_us", "bytes_on_wire"])
        for cfg, x in res["handshake_cpu"].items():
            for part in ("total", "initiator", "responder", "kex-part", "sig-part"):
                w.writerow([cfg, "CPU " + part, x[part]["median_us"], x[part]["p95_us"], x[part]["p99_us"], x["total"]["bytes"]])
        for cfg, x in res["handshake_net"].items():
            for link, y in x.items():
                w.writerow([cfg, "wall-clock TCP " + link, y["median_us"], y["p95_us"], y["p99_us"], y["bytes"]])
    with open(os.path.join(d, "expC_per_frame.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["dataset", "protection", "frame_B", "overhead_B", "fits_1500B_MTU", "tag_median_us", "verify_median_us", "publisher_median_us", "subscriber_median_us", "tag_p99_us", "verify_p99_us"])
        for ds, modes in res["frame"].items():
            for m, x in modes.items():
                w.writerow([ds, m, x["frame_bytes"], x["overhead_bytes"], x["fits_1500B_mtu"], x["tag"]["median_us"], x["verify"]["median_us"], x["pub"]["median_us"], x["sub"]["median_us"], x["tag"]["p99_us"], x["verify"]["p99_us"]])
    with open(os.path.join(d, "expD_end_to_end.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["run", "protection", "dataset", "variant", "handshake", "frame_B", "sent", "received", "lost", "min_us", "median_us", "mean_us", "p95_us", "p99_us", "max_us", "jitter_us", "deadline_misses", "compliance_pct", "throughput_fps", "pub_cpu_us_per_frame", "sub_cpu_us_per_frame"])
        for k, e in res["e2e"].items():
            p = e["pooled"]
            t = p["total"] or {}
            w.writerow([k, e["mode"], e["dataset"], e["variant"], p["handshake"], p["frame_bytes"], p["frames_sent"], p["frames_received"], p["frames_lost"], t.get("min"), t.get("median"), t.get("mean"), t.get("p95"), t.get("p99"), t.get("max"), p["jitter_us"], p["deadline_misses"], p["compliance_pct"], p["throughput_fps"], p["pub_cpu_us_per_frame"], p["sub_cpu_us_per_frame"]])
    with open(os.path.join(d, "expE_security_tests.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(res["security_tests"][0].keys()))
        w.writeheader()
        w.writerows(res["security_tests"])


def write_md(res):
    L = []
    env = res["environment"]
    L.append("# Measured results\n")
    L.append(f"Generated from `results/raw/` by `scripts/aggregate.py`. {res['trials']} trials per micro-benchmark; values are the median over trials of each statistic. All times in microseconds (µs).\n")
    L.append(f"Environment: {env['cpu']}, {env['cores']} vCPU, {env['os']}, kernel {env['kernel']}, {env['compiler']}, `{env['cflags']}`, {env['openssl'].split(' (')[0]}, liboqs {env['liboqs']} ({env['liboqs_commit']}), libiec61850 {env['libiec61850_commit']}. {env['virtualisation']}.\n")
    L.append("## Experiment A: key establishment\n")
    L.append("| Algorithm | keygen | encaps | decaps | sum | p99 encaps | public key (B) | ciphertext (B) |\n|---|---|---|---|---|---|---|---|")
    for a, x in res["kex"].items():
        L.append(f"| {a} | {x['keygen']['median_us']:.1f} | {x['encaps']['median_us']:.1f} | {x['decaps']['median_us']:.1f} | {x['total_median_us']:.1f} | {x['encaps']['p99_us']:.1f} | {x['sizes']['public_key']} | {x['sizes']['ciphertext']} |")
    L.append("\nFor ECDH, 'encaps' = generate an ephemeral key + derive; 'ciphertext' = the ephemeral public key.\n")
    L.append("## Experiment B: signatures (device authentication)\n")
    L.append("| Algorithm | keygen | sign | verify | p99 sign | p99 verify | public key (B) | signature (B) |\n|---|---|---|---|---|---|---|---|")
    for a, x in res["sig"].items():
        L.append(f"| {a} | {x['keygen']['median_us']:.1f} | {x['sign']['median_us']:.1f} | {x['verify']['median_us']:.1f} | {x['sign']['p99_us']:.1f} | {x['verify']['p99_us']:.1f} | {x['sizes']['public_key']} | {x['sizes']['signature']} |")
    L.append("\n## Session establishment (mutually authenticated handshake)\n")
    L.append("| Configuration | CPU total median | CPU p99 | TCP loopback median | TCP veth median | TCP veth p99 | bytes on wire |\n|---|---|---|---|---|---|---|")
    for cfg, x in res["handshake_cpu"].items():
        n = res["handshake_net"].get(cfg, {})
        lo, ve = n.get("loopback", {}), n.get("veth", {})
        L.append(f"| {cfg} | {x['total']['median_us']:.1f} | {x['total']['p99_us']:.1f} | {lo.get('median_us', float('nan')):.1f} | {ve.get('median_us', float('nan')):.1f} | {ve.get('p99_us', float('nan')):.1f} | {x['total']['bytes']} |")
    L.append("\n## Experiment C: per-frame protection (libiec61850 frames)\n")
    L.append("| Data set | Protection | frame (B) | +B | ≤1500 B MTU | tag | verify | publisher (encode+tag) | subscriber (verify+parse) |\n|---|---|---|---|---|---|---|---|---|")
    for ds, modes in res["frame"].items():
        for m, x in modes.items():
            L.append(f"| {ds} | {m} | {x['frame_bytes']} | {x['overhead_bytes']} | {'yes' if x['fits_1500B_mtu'] else '**no**'} | {x['tag']['median_us']:.2f} | {x['verify']['median_us']:.2f} | {x['pub']['median_us']:.2f} | {x['sub']['median_us']:.2f} |")
    L.append("\n## Experiment D: end-to-end GOOSE transfer time over the veth link (3 ms budget)\n")
    L.append("| Run | Protection | Data set | Variant | sent | lost | median | p95 | p99 | max | jitter | misses > 3 ms | within 3 ms | throughput (frames/s) |\n|---|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    for k, e in sorted(res["e2e"].items()):
        p = e["pooled"]
        t = p["total"]
        if t:
            L.append(f"| {k} | {e['mode']} | {e['dataset']} | {e['variant']} | {p['frames_sent']} | {p['frames_lost']} | {t['median']:.1f} | {t['p95']:.1f} | {t['p99']:.1f} | {t['max']:.1f} | {p['jitter_us']:.1f} | {p['deadline_misses']} | {p['compliance_pct']:.2f} % | {p['throughput_fps']:.0f} |")
        else:
            L.append(f"| {k} | {e['mode']} | {e['dataset']} | {e['variant']} | {p['frames_sent']} | {p['frames_lost']} | – | – | – | – | – | – | {p['compliance_pct']:.2f} % | – |")
    L.append("\n## Experiment E: security tests\n")
    ok = sum(1 for t in res["security_tests"] if t["pass"] == "PASS")
    L.append(f"{ok}/{len(res['security_tests'])} tests passed.\n")
    L.append("| Suite | Test | Expected | Observed | Result |\n|---|---|---|---|---|")
    for t in res["security_tests"]:
        L.append(f"| {t['suite']} | {t['test']} | {t['expected']} | {t['observed']} | {t['pass']} |")
    open(os.path.join(OUT, "RESULTS.md"), "w").write("\n".join(L) + "\n")


if __name__ == "__main__":
    main()
