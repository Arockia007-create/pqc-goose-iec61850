import React, { useEffect, useMemo, useState } from "react";
import { Panel, Row, Section, Source, Stat } from "./components/ui.jsx";
import { Bars, C, GroupedBars, Histogram, SeriesChart, colorFor } from "./components/charts.jsx";
import { DATASETS, MODE_KEYS, download, fmt, fmtInt, liveStatus, loadResults, runLive, toCsv } from "./services/data.js";

const DEADLINE = 3000; // µs, IEC 61850-5 transfer time class for type 1A (trip) messages
const NAV = [
  ["overview", "A", "System overview"], ["monitor", "B", "GOOSE monitoring"], ["bench", "C", "PQC vs classical"],
  ["frame", "D", "Per-frame authentication"], ["deadline", "E", "3 ms deadline"], ["security", "F", "Security monitoring"],
  ["perf", "G", "Performance analytics"], ["research", "H", "Research results"],
];
const MAC_MODES = ["none", "HMAC-SHA256-128", "AES-128-GMAC", "Ed25519-per-frame", "ECDSA-P256-per-frame"];

function pctl(sorted, p) { return sorted.length ? sorted[Math.min(sorted.length - 1, Math.floor(p * sorted.length))] : null; }

/* Turn a live run returned by scripts/live_server.py into the same shape as a recorded e2e entry. */
function fromLive(live) {
  const s = live.summary;
  const tot = live.frames.filter((f) => f.total_us !== null).map((f) => f.total_us);
  const sorted = [...tot].sort((a, b) => a - b);
  const comp = (k) => {
    const v = live.frames.filter((f) => f[k] !== null).map((f) => f[k]).sort((a, b) => a - b);
    return v.length ? { min: v[0], median: pctl(v, 0.5), mean: v.reduce((a, b) => a + b, 0) / v.length, p95: pctl(v, 0.95), p99: pctl(v, 0.99), max: v[v.length - 1] } : null;
  };
  const hi = Math.max(50, pctl(sorted, 0.999) || 50);
  const width = Math.max(5, Math.round(hi / 40 / 5) * 5);
  const bins = {};
  sorted.forEach((x) => { const b = Math.min(Math.floor(x / width), Math.floor(hi / width) + 1); bins[b] = (bins[b] || 0) + 1; });
  return {
    mode: s.mode, dataset: s.dataset, variant: "live", runs: [s],
    series: tot.slice(0, 600).map((v) => +v.toFixed(2)),
    histogram: Object.entries(bins).map(([b, c]) => ({ from_us: b * width, to_us: (+b + 1) * width, count: c })),
    pooled: {
      frames_sent: s.sent, frames_received: s.received, frames_lost: s.lost, deadline_misses: s.deadline_misses,
      compliance_pct: s.compliance_pct, total: comp("total_us"), publisher: comp("publisher_us"), network: comp("network_us"),
      subscriber: comp("subscriber_us"), jitter_us: s.jitter_us, stddev_us: s.stddev_us,
      budget_remaining_at_p99_us: sorted.length ? DEADLINE - pctl(sorted, 0.99) : null, throughput_fps: s.throughput_fps,
      pub_cpu_us_per_frame: s.pub_cpu_us_per_frame, sub_cpu_us_per_frame: s.sub_cpu_us_per_frame,
      pub_cpu_util_pct: s.pub_cpu_util_pct, sub_cpu_util_pct: s.sub_cpu_util_pct, max_rss_kb: s.max_rss_kb,
      frame_bytes: s.frame_bytes, handshake: s.handshake, handshake_cpu_us: s.handshake_cpu_us, handshake_bytes: s.handshake_bytes,
      attacks_injected: s.attacks_injected, rejected: s.rejected, duplicates_accepted: s.duplicates_accepted,
    },
  };
}

export default function App() {
  const [R, setR] = useState(null);
  const [err, setErr] = useState(null);
  const [mode, setMode] = useState("HMAC-SHA256-128");
  const [ds, setDs] = useState(0);
  const [hsCfg, setHsCfg] = useState("pqc");
  const [backend, setBackend] = useState(null);
  const [live, setLive] = useState(null);
  const [liveBusy, setLiveBusy] = useState(false);
  const [liveErr, setLiveErr] = useState(null);

  useEffect(() => { loadResults().then(setR).catch((e) => setErr(String(e))); liveStatus().then(setBackend); }, []);

  const recordedKey = useMemo(() => {
    const m = MODE_KEYS[mode];
    if (hsCfg === "classic" && ds === 0 && (m === 1 || m === 2)) return `m${m}_d0_classic`;
    return `m${m}_d${ds}`;
  }, [mode, ds, hsCfg]);

  if (err) return <div className="err">Could not load measured results: {err}. Run scripts/run_all.sh, then copy results/results.json to frontend/public/.</div>;
  if (!R) return <div className="err" style={{ color: "#8a97a8" }}>Loading measured results…</div>;

  const recorded = R.e2e[recordedKey];
  const view = live || recorded;
  const viewKind = live ? "live" : "recorded";
  const P = view ? view.pooled : null;
  const env = R.environment;
  const classicAvailable = ds === 0 && (mode === "HMAC-SHA256-128" || mode === "AES-128-GMAC");

  async function doLive() {
    setLiveBusy(true); setLiveErr(null);
    try {
      const r = await runLive({ mode: MODE_KEYS[mode], dataset: ds, frames: 3000, periodUs: 1000, attackEvery: 100, handshake: hsCfg === "classic" ? "classic" : "pqc" });
      setLive(fromLive(r));
    } catch (e) { setLiveErr(String(e)); }
    setLiveBusy(false);
  }

  // ---------- derived tables ----------
  const kexOps = ["keygen", "encaps", "decaps"].map((op) => ({
    group: op, ecdh: R.kex["ECDH-P256"][op].median_us, x25519: R.kex["X25519"][op].median_us, mlkem: R.kex["ML-KEM-768"][op].median_us, hybrid: R.kex["X25519+ML-KEM-768"][op].median_us,
  }));
  const sigOps = ["keygen", "sign", "verify"].map((op) => ({
    group: op, ecdsa: R.sig["ECDSA-P256"][op].median_us, ed: R.sig["Ed25519"][op].median_us, mldsa: R.sig["ML-DSA-65"][op].median_us, hybrid: R.sig["Ed25519+ML-DSA-65"][op].median_us,
  }));
  const sizeRows = [
    ...Object.entries(R.kex).map(([a, x]) => ({ alg: a, kind: "KEM / key agreement", pk: x.sizes.public_key, wire: x.sizes.ciphertext, wireLabel: "ciphertext / share" })),
    ...Object.entries(R.sig).map(([a, x]) => ({ alg: a, kind: "Signature", pk: x.sizes.public_key, wire: x.sizes.signature, wireLabel: "signature" })),
  ];
  const hsRows = Object.entries(R.handshake_cpu).map(([cfg, x]) => ({
    cfg, cpu: x.total.median_us, cpu99: x.total.p99_us, kex: x["kex-part"].median_us, sig: x["sig-part"].median_us, bytes: x.total.bytes,
    lo: R.handshake_net[cfg]?.loopback?.median_us, veth: R.handshake_net[cfg]?.veth?.median_us, veth99: R.handshake_net[cfg]?.veth?.p99_us,
  }));
  const short = (c) => c.replace("Classical ", "").replace("PQC ", "").replace("Hybrid ", "Hybrid ");
  const tiny = (c) => (c.startsWith("Hybrid") ? "Hybrid" : c.replace("Classical ", "").replace("PQC ", "").replace("ECDH-P256 + ECDSA-P256", "P-256 ECDH+ECDSA").replace("ML-KEM-768 + ML-DSA-65", "ML-KEM+ML-DSA").replace(" + ", "+"));
  const frameDs = R.frame[DATASETS[ds]] || {};
  const frameRows = Object.entries(frameDs).map(([m, x]) => ({ mode: m, ...x }));
  const e2eBaseline = Object.entries(R.e2e).filter(([, e]) => e.variant === "baseline" && e.dataset === DATASETS[ds]);
  const shortMode = (m) => m.replace("HMAC-SHA256-128", "HMAC").replace("AES-128-GMAC", "GMAC").replace("-per-frame", " sig.").replace("ECDSA-P256", "ECDSA").replace("ML-DSA-65", "ML-DSA");
  const p99Bars = e2eBaseline.map(([, e]) => ({ name: shortMode(e.mode), value: e.pooled.total?.p99 ?? 0 }));
  const allE2E = Object.entries(R.e2e).map(([k, e]) => ({ k, ...e }));
  const maxrate = allE2E.filter((e) => e.variant === "maxrate");
  const secTests = R.security_tests;
  const secPass = secTests.filter((t) => t.pass === "PASS").length;
  const injectedTotal = P ? Object.values(P.attacks_injected).reduce((a, b) => a + b, 0) : 0;
  const rejectedTotal = P ? Object.values(P.rejected).reduce((a, b) => a + b, 0) : 0;
  const accepted = P ? P.frames_received : 0;
  const mldsaJumbo = R.e2e["m5_d0_jumbo"], mldsa1500 = R.e2e["m5_d0_mtu1500"];
  const hmacTrip = R.e2e["m1_d0"]?.pooled, gmacTrip = R.e2e["m2_d0"]?.pooled, noneTrip = R.e2e["m0_d0"]?.pooled;
  const pqHs = R.handshake_cpu["PQC ML-KEM-768 + ML-DSA-65"], clHs = R.handshake_cpu["Classical ECDH-P256 + ECDSA-P256"];
  const worstBaseline = allE2E.filter((e) => e.variant === "baseline" && e.pooled.total).reduce((m, e) => Math.max(m, e.pooled.total.max), 0);
  const totalMisses = allE2E.filter((e) => e.variant !== "mtu1500").reduce((m, e) => m + e.pooled.deadline_misses, 0);

  const exportJson = () => download("pqc_goose_results.json", JSON.stringify(R, null, 1), "application/json");
  const exportCsv = () => {
    const rows = allE2E.map((e) => ({
      run: e.k, protection: e.mode, dataset: e.dataset, variant: e.variant, handshake: e.pooled.handshake, frame_bytes: e.pooled.frame_bytes,
      sent: e.pooled.frames_sent, received: e.pooled.frames_received, lost: e.pooled.frames_lost, median_us: e.pooled.total?.median, p95_us: e.pooled.total?.p95,
      p99_us: e.pooled.total?.p99, max_us: e.pooled.total?.max, jitter_us: e.pooled.jitter_us, deadline_misses: e.pooled.deadline_misses, compliance_pct: e.pooled.compliance_pct,
    }));
    download("pqc_goose_end_to_end.csv", toCsv(rows), "text/csv");
  };
  const exportBenchCsv = () => {
    const rows = [];
    for (const [a, x] of Object.entries(R.kex)) for (const op of ["keygen", "encaps", "decaps"]) rows.push({ family: "KEM", algorithm: a, operation: op, median_us: x[op].median_us, p95_us: x[op].p95_us, p99_us: x[op].p99_us, bytes: x[op].bytes });
    for (const [a, x] of Object.entries(R.sig)) for (const op of ["keygen", "sign", "verify"]) rows.push({ family: "Signature", algorithm: a, operation: op, median_us: x[op].median_us, p95_us: x[op].p95_us, p99_us: x[op].p99_us, bytes: x[op].bytes });
    download("pqc_goose_crypto_benchmarks.csv", toCsv(rows), "text/csv");
  };

  return (
    <div className="app">
      <nav className="nav">
        <div className="brand">
          <div className="sys">GOOSE-PQC / SAS-SEC</div>
          <div className="sub">IEC 61850 GOOSE · post-quantum session security analysis</div>
        </div>
        {NAV.map(([id, k, t]) => <a key={id} href={`#${id}`}><span className="k">{k}</span>{t}</a>)}
        <div className="foot">
          Data: results.json<br />{R.trials} trials per benchmark<br />Captured {env.date_utc}<br />
          <span className="muted">Link: Linux veth pair (virtual Ethernet), not a physical substation LAN.</span>
        </div>
      </nav>

      <main>
        <div className="topbar">
          <div>
            <h1>Post-Quantum Session Security for IEC 61850 GOOSE</h1>
            <div className="meta">{env.cpu} · {env.cores} vCPU · {env.os} · kernel {env.kernel} · liboqs {env.liboqs} · {env.openssl.split(" (")[0]}</div>
          </div>
          <div className="controls">
            <label className="ctl">Frame protection
              <select value={mode} onChange={(e) => { setMode(e.target.value); setLive(null); }}>
                {MAC_MODES.map((m) => <option key={m}>{m}</option>)}
              </select>
            </label>
            <label className="ctl">GOOSE data set
              <select value={ds} onChange={(e) => { setDs(+e.target.value); setLive(null); }}>
                {DATASETS.map((d, i) => <option key={d} value={i}>{d}</option>)}
              </select>
            </label>
            <label className="ctl">Session handshake
              <select value={hsCfg} onChange={(e) => { setHsCfg(e.target.value); setLive(null); }}>
                <option value="pqc">ML-KEM-768 + ML-DSA-65</option>
                <option value="classic">ECDH-P256 + ECDSA-P256</option>
              </select>
            </label>
            <label className="ctl">Live backend
              <button className="primary" disabled={!backend || liveBusy} onClick={doLive} title={backend ? "Runs goose_e2e now on the backend host" : "Start scripts/live_server.py to enable"}>
                {liveBusy ? "Running 3,000 frames…" : backend ? "Run live measurement" : "Backend offline"}
              </button>
            </label>
            <label className="ctl">Export
              <span style={{ display: "flex", gap: 6 }}>
                <button onClick={exportJson}>JSON</button><button onClick={exportCsv}>CSV e2e</button><button onClick={exportBenchCsv}>CSV crypto</button>
              </span>
            </label>
          </div>
        </div>
        {liveErr && <div className="panel bad small">Live run failed: {liveErr}</div>}
        {hsCfg === "classic" && !classicAvailable && !live && (
          <div className="panel warn small">The recorded classical-handshake runs cover the trip data set with HMAC/GMAC only. Showing the PQC-session run for this selection; use "Run live measurement" to measure this combination.</div>
        )}

        {/* ---------------- A ---------------- */}
        <Section id="overview" k="A" title="System overview" note={<Source kind={viewKind} />}>
          <div className="grid g4">
            <Panel title="Publisher IED">
              <Row k="Interface" v="veth0 (raw Ethernet, EtherType 0x88B8)" dot="ok" />
              <Row k="GoCB" v="GenericIO/LLN0$GO$gcbTrip" />
              <Row k="Stack" v="libiec61850 encoder" />
              <Row k="Frames sent" v={fmtInt(P?.frames_sent)} />
            </Panel>
            <Panel title="Subscriber IED">
              <Row k="Interface" v="veth1 (AF_PACKET)" dot={P && P.frames_received > 0 ? "ok" : "bad"} />
              <Row k="Frames accepted" v={fmtInt(P?.frames_received)} />
              <Row k="Frames lost" v={fmtInt(P?.frames_lost)} dot={P?.frames_lost ? "bad" : "ok"} />
              <Row k="Parser" v="libiec61850 GooseReceiver" />
            </Panel>
            <Panel title="Session (control plane)">
              <Row k="Handshake" v={P?.handshake || "–"} dot="ok" />
              <Row k="Key confirmation" v="HMAC finished, verified" />
              <Row k="Handshake CPU" v={`${fmt(view?.runs?.[0]?.handshake_cpu_us)} µs`} />
              <Row k="Handshake bytes" v={`${fmtInt(view?.runs?.[0]?.handshake_bytes)} B`} />
            </Panel>
            <Panel title="Data plane">
              <Row k="Per-frame protection" v={mode} />
              <Row k="Frame size" v={`${fmtInt(P?.frame_bytes)} B`} />
              <Row k="Replay window" v="64-bit counter, strict" />
              <Row k="Transfer p99" v={`${fmt(P?.total?.p99)} µs`} dot={P?.total && P.total.p99 < DEADLINE ? "ok" : "bad"} />
            </Panel>
          </div>
        </Section>

        {/* ---------------- B ---------------- */}
        <Section id="monitor" k="B" title="GOOSE monitoring" note={<>{view?.dataset} · {view?.mode} · <Source kind={viewKind} /></>}>
          <div className="grid g6" style={{ marginBottom: 12 }}>
            <Stat label="Total frames on wire" value={fmtInt((P?.frames_sent || 0) + injectedTotal)} sub="legitimate + injected" />
            <Stat label="Authenticated" value={fmtInt(accepted)} tone="ok" sub="tag valid, sequence fresh" />
            <Stat label="Rejected" value={fmtInt(rejectedTotal)} tone={rejectedTotal === injectedTotal ? "ok" : "bad"} sub={`of ${fmtInt(injectedTotal)} injected attacks`} />
            <Stat label="Replay detections" value={fmtInt(P?.rejected?.replay)} sub="duplicate sequence numbers" />
            <Stat label="Attack frames accepted" value={fmtInt(P?.duplicates_accepted)} tone={P?.duplicates_accepted ? "bad" : "ok"} />
            <Stat label="Achieved rate" value={fmt(P?.throughput_fps, 0)} unit="frames/s" sub="1 ms publishing period" />
          </div>
          <div className="grid g2">
            <Panel title="Transfer time per GOOSE frame" desc="Application hand-over at the publisher → listener callback at the subscriber, first 600 frames of the run.">
              {view?.series?.length ? <SeriesChart series={view.series} /> : <div className="muted small">No frames were delivered in this configuration.</div>}
            </Panel>
            <Panel title="Traffic on the subscriber interface" desc="Frames received, by verdict. Attack frames are injected on the link by an on-path attacker every 100 frames.">
              <Bars layout="vertical" height={240} unit="frames" yKey="value" data={[
                { name: "accepted (legitimate)", value: accepted, color: C.sym },
                { name: "rejected: replay", value: P?.rejected?.replay || 0, color: C.warn },
                { name: "rejected: bad tag (tampered)", value: P?.rejected?.bad_tag || 0, color: C.bad },
                { name: "rejected: wrong session key", value: P?.rejected?.wrong_session || 0, color: C.bad },
                { name: "rejected: no security trailer", value: P?.rejected?.malformed || 0, color: C.bad },
              ]} log />
            </Panel>
          </div>
        </Section>

        {/* ---------------- C ---------------- */}
        <Section id="bench" k="C" title="PQC vs classical benchmarking" note={<><Source kind="measured" /> median of {R.trials} trial medians, n = {R.kex["ML-KEM-768"].keygen.n_per_trial.toLocaleString()} per trial</>}>
          <div className="grid g2">
            <Panel title="Key establishment: ML-KEM-768 vs ECDH" desc="Median CPU time per operation. For ECDH, 'encaps' is ephemeral keygen + derive, 'decaps' is derive.">
              <GroupedBars data={kexOps} series={[
                { key: "ecdh", name: "ECDH P-256", color: C.classic }, { key: "x25519", name: "X25519", color: "#8c6f3c" },
                { key: "mlkem", name: "ML-KEM-768", color: C.pqc }, { key: "hybrid", name: "X25519+ML-KEM-768", color: C.hybrid }]} />
            </Panel>
            <Panel title="Device authentication: ML-DSA-65 vs ECDSA" desc="Median CPU time per operation over a 32-byte transcript hash.">
              <GroupedBars data={sigOps} series={[
                { key: "ecdsa", name: "ECDSA P-256", color: C.classic }, { key: "ed", name: "Ed25519", color: "#8c6f3c" },
                { key: "mldsa", name: "ML-DSA-65", color: C.pqc }, { key: "hybrid", name: "Ed25519+ML-DSA-65", color: C.hybrid }]} />
            </Panel>
            <Panel title="Full authenticated session establishment" desc="3-message SIGMA-style handshake with key confirmation. CPU = both parties, in-process. TCP = wall-clock across the veth link (1.5 RTT, kernel stack, segmentation).">
              <GroupedBars height={260} data={hsRows.map((h) => ({ group: tiny(h.cfg), cpu: h.cpu, veth: h.veth }))}
                series={[{ key: "cpu", name: "CPU time (median)", color: C.pqc }, { key: "veth", name: "TCP over veth (median)", color: "#5d6b7d" }]} />
            </Panel>
            <Panel title="Key, ciphertext and signature sizes" desc="Bytes. The 1500-byte Ethernet MTU is the limit for a single GOOSE frame.">
              <div className="scroll">
                <table className="t">
                  <thead><tr><th>Algorithm</th><th>Role</th><th className="n">Public key</th><th className="n">Ciphertext / signature</th><th className="n">Fits one frame</th></tr></thead>
                  <tbody>{sizeRows.map((r) => (
                    <tr key={r.alg}><td><span className="sw" style={{ background: colorFor(r.alg) }} />{r.alg}</td><td className="muted">{r.kind}</td><td className="n">{r.pk.toLocaleString()}</td><td className="n">{r.wire.toLocaleString()}</td>
                      <td className={`n ${r.wire > 1400 ? "bad" : "ok"}`}>{r.wire > 1400 ? "no" : "yes"}</td></tr>))}</tbody>
                </table>
              </div>
              <table className="t" style={{ marginTop: 10 }}>
                <thead><tr><th>Handshake</th><th className="n">CPU med.</th><th className="n">CPU p99</th><th className="n">TCP veth med.</th><th className="n">TCP veth p99</th><th className="n">Bytes</th></tr></thead>
                <tbody>{hsRows.map((h) => (<tr key={h.cfg}><td>{short(h.cfg)}</td><td className="n">{fmt(h.cpu)}</td><td className="n">{fmt(h.cpu99)}</td><td className="n">{fmt(h.veth)}</td><td className="n">{fmt(h.veth99)}</td><td className="n">{h.bytes.toLocaleString()}</td></tr>))}</tbody>
              </table>
              <div className="small muted" style={{ marginTop: 6 }}>All times in µs.</div>
            </Panel>
          </div>
        </Section>

        {/* ---------------- D ---------------- */}
        <Section id="frame" k="D" title="Per-frame authentication" note={<>{DATASETS[ds]} · <Source kind="measured" /></>}>
          <div className="grid g4" style={{ marginBottom: 12 }}>
            {["HMAC-SHA256-128", "AES-128-GMAC"].map((m) => frameDs[m] && (
              <React.Fragment key={m}>
                <Stat label={`${m} generate`} value={fmt(frameDs[m].tag.median_us, 2)} unit="µs" sub={`p99 ${fmt(frameDs[m].tag.p99_us, 2)} µs`} />
                <Stat label={`${m} verify`} value={fmt(frameDs[m].verify.median_us, 2)} unit="µs" sub={`p99 ${fmt(frameDs[m].verify.p99_us, 2)} µs · +${frameDs[m].overhead_bytes} B/frame`} />
              </React.Fragment>
            ))}
          </div>
          <div className="grid g2">
            <Panel title="Tag generation and verification per frame (log scale)" desc="Real libiec61850 frames. Signature modes shown for contrast: they are what the data plane avoids.">
              <GroupedBars log height={260} data={frameRows.filter((r) => r.mode !== "none").map((r) => ({ group: shortMode(r.mode).replace(" sig.", "*"), tag: r.tag.median_us, verify: r.verify.median_us }))}
                series={[{ key: "tag", name: "generate / sign", color: C.pqc }, { key: "verify", name: "verify", color: C.sym }]} />
              <div className="small muted">* per-frame digital signature</div>
            </Panel>
            <Panel title="Frame processing cost and size" desc="Publisher = libiec61850 encode + tag. Subscriber = verify + replay check + libiec61850 parse. µs, median.">
              <table className="t">
                <thead><tr><th>Protection</th><th className="n">Frame B</th><th className="n">+B</th><th className="n">Publisher</th><th className="n">Subscriber</th><th className="n">≤1500 B</th></tr></thead>
                <tbody>{frameRows.map((r) => (
                  <tr key={r.mode}><td>{r.mode}</td><td className="n">{r.frame_bytes}</td><td className="n">{r.overhead_bytes}</td><td className="n">{fmt(r.pub.median_us, 2)}</td><td className="n">{fmt(r.sub.median_us, 2)}</td>
                    <td className={`n ${r.fits_1500B_mtu ? "ok" : "bad"}`}>{r.fits_1500B_mtu ? "yes" : "no"}</td></tr>))}</tbody>
              </table>
            </Panel>
          </div>
        </Section>

        {/* ---------------- E ---------------- */}
        <Section id="deadline" k="E" title="3 ms deadline analysis" note={<>type 1A trip messages · <Source kind={viewKind} /></>}>
          <div className="grid g6" style={{ marginBottom: 12 }}>
            <Stat label="Median transfer" value={fmt(P?.total?.median)} unit="µs" />
            <Stat label="P95" value={fmt(P?.total?.p95)} unit="µs" />
            <Stat label="P99" value={fmt(P?.total?.p99)} unit="µs" />
            <Stat label="Max observed" value={fmt(P?.total?.max)} unit="µs" tone={P?.total?.max > DEADLINE ? "bad" : ""} />
            <Stat label="Budget left at P99" value={fmt(P?.budget_remaining_at_p99_us, 0)} unit="µs" sub={P?.total ? `${fmt(100 * P.total.p99 / DEADLINE, 2)} % of 3 ms used` : ""} tone="ok" />
            <Stat label="Deadline compliance" value={fmt(P?.compliance_pct, 2)} unit="%" sub={`${fmtInt(P?.deadline_misses)} misses · ${fmtInt(P?.frames_lost)} lost of ${fmtInt(P?.frames_sent)}`} tone={P?.compliance_pct === 100 ? "ok" : "bad"} />
          </div>
          <div className="grid g2">
            <Panel title={`P99 transfer time by protection: ${DATASETS[ds]}`} desc="Recorded runs, all trials pooled. Red line: 3 ms deadline (linear scale shows how small the used share is).">
              <Bars data={p99Bars} refY={DEADLINE} refLabel="3 ms" height={250} />
            </Panel>
            <Panel title="Latency budget decomposition (median)" desc="Where the time goes for the selected configuration.">
              <GroupedBars height={250} xKey="group" data={[{ group: "publisher (encode+tag)", v: P?.publisher?.median }, { group: "network (kernel+veth)", v: P?.network?.median }, { group: "subscriber (verify+parse)", v: P?.subscriber?.median }]}
                series={[{ key: "v", name: "µs (median)", color: C.pqc }]} />
            </Panel>
            <Panel title="Deadline misses across all recorded runs" desc={`Frames over 3 ms, by the stage that took longest. ${fmtInt(R.deadline_miss_attribution.frames_received_all_runs)} frames delivered in total; hypervisor steal time on this VM: ${fmtInt(R.environment.cpu_steal_ticks_since_boot)} ticks.`}>
              <Bars layout="vertical" height={170} unit="frames" data={Object.entries(R.deadline_miss_attribution.misses_by_dominant_component).map(([k, v]) => ({ name: k === "network" ? "network (kernel delivery / wake-up)" : k === "publisher" ? "publisher stalled" : "subscriber stalled", value: v, color: k === "network" ? C.warn : C.bad }))} />
              <div className="small muted">In every miss the crypto work was at most about 0.1 ms (under 1 µs for HMAC/GMAC); the rest is time the thread or packet waited for the OS or hypervisor. Unprotected frames miss the same way.</div>
            </Panel>
            <Panel title="Tail latency vs scheduling (HMAC / GMAC, trip)" desc="P99 and worst frame, µs. H = HMAC, G = GMAC; rt = SCHED_FIFO 80 for publisher and subscriber; load = 3 busy processes on the other cores.">
              <GroupedBars height={220} data={["m1_d0", "m1_d0_rt", "m1_d0_load", "m1_d0_loadrt", "m2_d0", "m2_d0_rt", "m2_d0_load", "m2_d0_loadrt"].filter((k) => R.e2e[k]).map((k) => ({ group: k.replace("m1_d0", "H").replace("m2_d0", "G").replace("_loadrt", " load+rt").replace("_load", " load").replace("_rt", " rt").replace(/^([HG])$/, "$1 base"), p99: R.e2e[k].pooled.total.p99, max: R.e2e[k].pooled.total.max }))}
                series={[{ key: "p99", name: "p99", color: C.pqc }, { key: "max", name: "max", color: C.warn }]} refY={DEADLINE} refLabel="3 ms" log />
            </Panel>
            <Panel className="span2" title="All recorded end-to-end runs" desc="Pooled across trials. Max is the single worst frame observed. Misses count frames above 3 ms; lost frames count as not compliant.">
              <div className="scroll">
                <table className="t">
                  <thead><tr><th>Run</th><th>Protection</th><th>Data set</th><th>Variant</th><th className="n">Sent</th><th className="n">Lost</th><th className="n">Median</th><th className="n">P95</th><th className="n">P99</th><th className="n">Max</th><th className="n">Jitter</th><th className="n">Misses</th><th className="n">Compliance</th></tr></thead>
                  <tbody>{allE2E.map((e) => (
                    <tr key={e.k}><td className="mono small">{e.k}</td><td>{e.mode}</td><td>{e.dataset}</td><td className="muted">{e.variant}</td>
                      <td className="n">{fmtInt(e.pooled.frames_sent)}</td><td className={`n ${e.pooled.frames_lost ? "bad" : ""}`}>{fmtInt(e.pooled.frames_lost)}</td>
                      <td className="n">{fmt(e.pooled.total?.median)}</td><td className="n">{fmt(e.pooled.total?.p95)}</td><td className="n">{fmt(e.pooled.total?.p99)}</td>
                      <td className={`n ${e.pooled.total?.max > DEADLINE ? "bad" : ""}`}>{fmt(e.pooled.total?.max)}</td><td className="n">{fmt(e.pooled.jitter_us)}</td>
                      <td className={`n ${e.pooled.deadline_misses ? "bad" : ""}`}>{fmtInt(e.pooled.deadline_misses)}</td>
                      <td className={`n ${e.pooled.compliance_pct === 100 ? "ok" : "bad"}`}>{fmt(e.pooled.compliance_pct, 2)} %</td></tr>))}</tbody>
                </table>
              </div>
              <div className="small muted" style={{ marginTop: 6 }}>µs. maxrate = back-to-back publishing (throughput test, no pacing); load = 3 busy processes on the other cores; rt = SCHED_FIFO priority; loadrt = both; jumbo = MTU 9000 link (outside the GOOSE standard); mtu1500 = ML-DSA-65 per-frame signature on a standard link.</div>
            </Panel>
          </div>
        </Section>

        {/* ---------------- F ---------------- */}
        <Section id="security" k="F" title="Security monitoring" note={<><Source kind="measured" /> {secPass}/{secTests.length} tests passed</>}>
          <div className="grid g4" style={{ marginBottom: 12 }}>
            <Stat label="Replay attacks rejected" value={fmtInt(P?.rejected?.replay)} sub={`of ${fmtInt(P?.attacks_injected?.replay)} injected on the wire`} tone="ok" />
            <Stat label="Payload tampering rejected" value={fmtInt(P?.rejected?.bad_tag)} sub={`of ${fmtInt(P?.attacks_injected?.tamper)} injected`} tone="ok" />
            <Stat label="Wrong-session frames rejected" value={fmtInt(P?.rejected?.wrong_session)} sub={`of ${fmtInt(P?.attacks_injected?.wrong_session)} injected`} tone="ok" />
            <Stat label="Unauthenticated frames rejected" value={fmtInt(P?.rejected?.malformed)} sub={`of ${fmtInt(P?.attacks_injected?.unauthenticated)} injected`} tone="ok" />
          </div>
          <Panel title="Security test log (Experiment E)" desc="Control-plane fault injection on every handshake configuration, and data-plane attacks on every frame protection mode. Real libiec61850 frames.">
            <div className="scroll" style={{ maxHeight: 420 }}>
              <table className="t">
                <thead><tr><th>#</th><th>Suite</th><th>Test</th><th>Expected</th><th>Observed</th><th>Result</th></tr></thead>
                <tbody>{secTests.map((t, i) => (
                  <tr key={i}><td className="n muted">{i + 1}</td><td>{t.suite}</td><td>{t.test}</td><td className="mono small">{t.expected}</td><td className="mono small">{t.observed}</td>
                    <td className={t.pass === "PASS" ? "ok" : "bad"}>{t.pass}</td></tr>))}</tbody>
              </table>
            </div>
          </Panel>
        </Section>

        {/* ---------------- G ---------------- */}
        <Section id="perf" k="G" title="Performance analytics" note={<Source kind={viewKind} />}>
          <div className="grid g6" style={{ marginBottom: 12 }}>
            <Stat label="Jitter (mean |Δ|)" value={fmt(P?.jitter_us)} unit="µs" sub={`σ ${fmt(P?.stddev_us)} µs`} />
            <Stat label="Publisher CPU / frame" value={fmt(P?.pub_cpu_us_per_frame)} unit="µs" sub={`${fmt(P?.pub_cpu_util_pct, 2)} % of one core`} />
            <Stat label="Subscriber CPU / frame" value={fmt(P?.sub_cpu_us_per_frame)} unit="µs" sub={`${fmt(P?.sub_cpu_util_pct, 2)} % of one core`} />
            <Stat label="Peak memory (RSS)" value={fmt((P?.max_rss_kb || 0) / 1024, 1)} unit="MiB" sub="whole publisher+subscriber process" />
            {maxrate.slice(0, 2).map((e) => <Stat key={e.k} label={`Max rate · ${e.mode}`} value={fmtInt(Math.round(e.pooled.throughput_fps))} unit="frames/s" sub={`${fmtInt(e.pooled.frames_lost)} lost of ${fmtInt(e.pooled.frames_sent)}`} />)}
          </div>
          <div className="grid g2">
            <Panel title="Transfer-time distribution" desc="All frames of the selected configuration, all trials pooled.">
              {view?.histogram ? <Histogram bins={view.histogram} /> : <div className="muted small">No frames delivered.</div>}
            </Panel>
            <Panel title="Throughput, back-to-back publishing" desc="Frames/s delivered when the publisher sends without pacing (trip data set). Shows the per-frame cost ceiling, not a GOOSE operating point.">
              <Bars data={maxrate.map((e) => ({ name: shortMode(e.mode), value: Math.round(e.pooled.throughput_fps) }))} unit="frames/s" height={220} />
            </Panel>
          </div>
        </Section>

        {/* ---------------- H ---------------- */}
        <Section id="research" k="H" title="Research results" note={<Source kind="measured" />}>
          <div className="grid g2">
            <Panel title="Classical baseline vs proposed PQC configuration">
              <table className="t">
                <thead><tr><th>Metric</th><th className="n">ECDH-P256 + ECDSA-P256</th><th className="n">ML-KEM-768 + ML-DSA-65</th></tr></thead>
                <tbody>
                  <tr><td>Handshake CPU, median (µs)</td><td className="n">{fmt(clHs.total.median_us)}</td><td className="n">{fmt(pqHs.total.median_us)}</td></tr>
                  <tr><td>Handshake CPU, p99 (µs)</td><td className="n">{fmt(clHs.total.p99_us)}</td><td className="n">{fmt(pqHs.total.p99_us)}</td></tr>
                  <tr><td>Handshake over veth TCP, median (µs)</td><td className="n">{fmt(R.handshake_net["Classical ECDH-P256 + ECDSA-P256"]?.veth?.median_us)}</td><td className="n">{fmt(R.handshake_net["PQC ML-KEM-768 + ML-DSA-65"]?.veth?.median_us)}</td></tr>
                  <tr><td>Handshake bytes on wire</td><td className="n">{clHs.total.bytes.toLocaleString()}</td><td className="n">{pqHs.total.bytes.toLocaleString()}</td></tr>
                  <tr><td>GOOSE p99 with HMAC, trip (µs)</td><td className="n">{fmt(R.e2e["m1_d0_classic"]?.pooled.total?.p99)}</td><td className="n">{fmt(hmacTrip?.total?.p99)}</td></tr>
                  <tr><td>GOOSE p99 with GMAC, trip (µs)</td><td className="n">{fmt(R.e2e["m2_d0_classic"]?.pooled.total?.p99)}</td><td className="n">{fmt(gmacTrip?.total?.p99)}</td></tr>
                </tbody>
              </table>
              <div className="small muted" style={{ marginTop: 6 }}>After the session is established the data plane is identical, so per-frame latency should not depend on the handshake; the two right-hand rows check that.</div>
            </Panel>
            <Panel title="Key observations (computed from the measured data)">
              <ul className="prose">
                <li>ML-KEM-768 keygen+encaps+decaps takes {fmt(R.kex["ML-KEM-768"].total_median_us)} µs vs {fmt(R.kex["ECDH-P256"].total_median_us)} µs for ECDH P-256 on this CPU (AVX2 build of liboqs vs OpenSSL 3.0 EVP).</li>
                <li>ML-DSA-65 verifies in {fmt(R.sig["ML-DSA-65"].verify.median_us)} µs vs {fmt(R.sig["ECDSA-P256"].verify.median_us)} µs for ECDSA, but its signature is {R.sig["ML-DSA-65"].sizes.signature.toLocaleString()} B vs ≤{R.sig["ECDSA-P256"].sizes.signature} B, and the PQC handshake moves {pqHs.total.bytes.toLocaleString()} B instead of {clHs.total.bytes.toLocaleString()} B.</li>
                <li>Per-frame HMAC-SHA256 costs {fmt(R.frame[DATASETS[0]]["HMAC-SHA256-128"].tag.median_us, 2)} µs to generate and AES-GMAC {fmt(R.frame[DATASETS[0]]["AES-128-GMAC"].tag.median_us, 2)} µs on a trip frame, for +{R.frame[DATASETS[0]]["HMAC-SHA256-128"].overhead_bytes} B.</li>
                <li>End-to-end over the veth link, HMAC-protected trip frames reach p99 {fmt(hmacTrip?.total?.p99)} µs (unprotected: {fmt(noneTrip?.total?.p99)} µs); the worst single frame across all baseline runs was {fmt(worstBaseline)} µs. Frames over 3 ms across all runs except the MTU-1500 ML-DSA run: {fmtInt(totalMisses)} of {fmtInt(R.deadline_miss_attribution.frames_received_all_runs)} ({fmt(100 * totalMisses / R.deadline_miss_attribution.frames_received_all_runs, 3)} %), all caused by OS/VM stalls rather than crypto work.</li>
                <li>An ML-DSA-65 signature per frame makes a {fmtInt(mldsaJumbo?.pooled.frame_bytes)} B frame: on a standard 1500 B link {fmtInt(mldsa1500?.pooled.frames_lost)} of {fmtInt(mldsa1500?.pooled.frames_sent)} frames were lost (not transmittable); only on a jumbo-frame link did it deliver (p99 {fmt(mldsaJumbo?.pooled.total?.p99)} µs).</li>
              </ul>
            </Panel>
            <Panel title="Limitations">
              <ul className="prose small">
                <li>Single host: publisher and subscriber share one VM and one clock; the link is a Linux veth pair, not a physical NIC, switch or IED. Absolute network figures are optimistic compared with substation hardware.</li>
                <li>x86-64 server CPU with AVX2/AES-NI/SHA-NI; embedded IED processors (e.g. ARM Cortex-A/R) will be several times slower, PQC especially.</li>
                <li>The frame trailer follows the structure of IEC 62351-6 (extension after the APDU, length in Reserved1) but is not byte-exact with the standard's encoding; no GDOI/IEC 62351-9 key distribution is implemented; the handshake is pairwise, not a multicast group-key protocol.</li>
                <li>OpenSSL 3.0 EVP overhead inflates classical timings relative to optimised raw implementations.</li>
                <li>Results from {R.trials} trials on one machine; no physical-network fault injection or long-duration soak test.</li>
              </ul>
            </Panel>
            <Panel title="Research contribution (defensible scope)">
              <ul className="prose small">
                <li>An open, reproducible C prototype that combines libiec61850 GOOSE encoding/parsing with liboqs ML-KEM-768/ML-DSA-65 session establishment and IEC 62351-6-style HMAC/GMAC frame protection, with classical (ECDH/ECDSA P-256, X25519/Ed25519) and hybrid baselines under identical conditions.</li>
                <li>One-way transfer time measured with a single clock and decomposed into publisher, network and subscriber parts, reported as p95/p99/max and deadline compliance, rather than round-trip averages.</li>
                <li>Measured evidence of the frame-size constraint: per-frame ML-DSA-65 cannot traverse a standard 1500 B GOOSE link, which motivates separating public-key operations (session set-up) from the symmetric data plane.</li>
                <li>Not novel on their own: control/data plane separation, HMAC/GMAC per-frame authentication (IEC 62351-6), and PQC for IEC 61850 (Gstür et al. 2026, Hussain et al. 2024). The contribution is the combination, the measurement method and the open artefact.</li>
              </ul>
            </Panel>
          </div>
        </Section>
        <div className="small muted" style={{ marginTop: 30 }}>Every value on this page is read from results.json (generated by scripts/aggregate.py from the raw benchmark output) or, when "LIVE" is shown, from a run executed by the backend at that moment. No values are hard-coded.</div>
      </main>
    </div>
  );
}
