import React from "react";
import {
  Bar, BarChart, CartesianGrid, Cell, Legend, Line, LineChart, ReferenceLine, ResponsiveContainer, Tooltip, XAxis, YAxis,
} from "recharts";

export const C = {
  pqc: "#4ea1d3", classic: "#c49a52", hybrid: "#8f7fc9", sym: "#4fb286", none: "#6b7a8c", bad: "#d9644a", warn: "#d4a72c",
  grid: "#223041", axis: "#8a97a8",
};
const axis = { stroke: C.axis, tick: { fill: C.axis, fontSize: 11 }, tickLine: false };
const tip = { contentStyle: { background: "#0f151c", border: "1px solid #2e3b4d", fontSize: 12 }, labelStyle: { color: "#d5dde6" }, cursor: { fill: "rgba(255,255,255,0.04)" } };

export function colorFor(name) {
  if (/hybrid|\+ML/i.test(name) && /X25519|Ed25519/.test(name) && /ML-/.test(name)) return C.hybrid;
  if (/ML-KEM|ML-DSA|PQC/i.test(name)) return C.pqc;
  if (/HMAC|GMAC/i.test(name)) return C.sym;
  if (/none/i.test(name)) return C.none;
  return C.classic;
}

/* Grouped bars: data = [{group, a, b, ...}], series = [{key, name, color}] */
export function GroupedBars({ data, series, unit = "µs", log = false, height = 240, refY, refLabel, xKey = "group" }) {
  // log axis: start a factor 2 below the smallest positive value so every bar stays visible
  const positives = data.flatMap((d) => series.map((s) => d[s.key])).filter((v) => v > 0);
  const logMin = positives.length ? Math.pow(10, Math.floor(Math.log10(Math.min(...positives) / 2))) : 1;
  return (
    <ResponsiveContainer width="100%" height={height}>
      <BarChart data={data} margin={{ top: 8, right: 12, bottom: 4, left: 4 }}>
        <CartesianGrid stroke={C.grid} vertical={false} />
        <XAxis dataKey={xKey} {...axis} interval={0} />
        <YAxis {...axis} scale={log ? "log" : "auto"} domain={log ? [logMin, "auto"] : [0, "auto"]} allowDataOverflow
          tickFormatter={(v) => (v >= 1000 ? `${(v / 1000).toFixed(v >= 10000 ? 0 : 1)}k` : v < 1 ? v.toFixed(2) : `${+v.toFixed(1)}`)}
          label={{ value: unit, angle: -90, position: "insideLeft", fill: C.axis, fontSize: 11 }} />
        <Tooltip {...tip} formatter={(v, n) => [`${Number(v).toLocaleString("en-US", { maximumFractionDigits: 3 })} ${unit}`, n]} />
        <Legend wrapperStyle={{ fontSize: 11.5, color: C.axis }} />
        {refY !== undefined && <ReferenceLine y={refY} stroke={C.bad} strokeDasharray="4 3" label={{ value: refLabel, fill: C.bad, fontSize: 11, position: "insideTopRight" }} />}
        {series.map((s) => <Bar key={s.key} dataKey={s.key} name={s.name} fill={s.color} maxBarSize={34} />)}
      </BarChart>
    </ResponsiveContainer>
  );
}

/* One bar per item, coloured by algorithm family */
export function Bars({ data, xKey = "name", yKey = "value", unit = "µs", log = false, height = 240, refY, refLabel, layout = "horizontal" }) {
  if (layout === "vertical") {
    return (
      <ResponsiveContainer width="100%" height={height}>
        <BarChart data={data} layout="vertical" margin={{ top: 4, right: 30, bottom: 4, left: 4 }}>
          <CartesianGrid stroke={C.grid} horizontal={false} />
          <XAxis type="number" {...axis} scale={log ? "log" : "auto"} domain={log ? [1, "auto"] : [0, "auto"]} allowDataOverflow
            tickFormatter={(v) => (v >= 1000 ? `${(v / 1000).toFixed(1)}k` : `${+Number(v).toFixed(2)}`)} />
          <YAxis type="category" dataKey={xKey} {...axis} width={190} />
          <Tooltip {...tip} formatter={(v) => [`${Number(v).toLocaleString("en-US", { maximumFractionDigits: 3 })} ${unit}`, yKey]} />
          {refY !== undefined && <ReferenceLine x={refY} stroke={C.bad} strokeDasharray="4 3" label={{ value: refLabel, fill: C.bad, fontSize: 11, position: "top" }} />}
          <Bar dataKey={yKey} maxBarSize={18}>
            {data.map((d, i) => <Cell key={i} fill={d.color || colorFor(d[xKey])} />)}
          </Bar>
        </BarChart>
      </ResponsiveContainer>
    );
  }
  return (
    <ResponsiveContainer width="100%" height={height}>
      <BarChart data={data} margin={{ top: 8, right: 12, bottom: 4, left: 4 }}>
        <CartesianGrid stroke={C.grid} vertical={false} />
        <XAxis dataKey={xKey} {...axis} interval={0} />
        <YAxis {...axis} scale={log ? "log" : "auto"} domain={log ? ["auto", "auto"] : [0, "auto"]} allowDataOverflow />
        <Tooltip {...tip} formatter={(v) => [`${Number(v).toLocaleString("en-US", { maximumFractionDigits: 3 })} ${unit}`, yKey]} />
        {refY !== undefined && <ReferenceLine y={refY} stroke={C.bad} strokeDasharray="4 3" label={{ value: refLabel, fill: C.bad, fontSize: 11, position: "insideTopRight" }} />}
        <Bar dataKey={yKey} maxBarSize={40}>
          {data.map((d, i) => <Cell key={i} fill={d.color || colorFor(d[xKey])} />)}
        </Bar>
      </BarChart>
    </ResponsiveContainer>
  );
}

export function Histogram({ bins, height = 220, deadlineUs }) {
  const data = bins.map((b) => ({ x: Math.round(b.from_us), count: b.count, label: `${Math.round(b.from_us)}–${Math.round(b.to_us)} µs` }));
  return (
    <ResponsiveContainer width="100%" height={height}>
      <BarChart data={data} margin={{ top: 8, right: 12, bottom: 4, left: 4 }} barCategoryGap={1}>
        <CartesianGrid stroke={C.grid} vertical={false} />
        <XAxis dataKey="x" {...axis} label={{ value: "transfer time (µs, bin start)", position: "insideBottom", offset: -2, fill: C.axis, fontSize: 11 }} height={34} />
        <YAxis {...axis} label={{ value: "frames", angle: -90, position: "insideLeft", fill: C.axis, fontSize: 11 }} />
        <Tooltip {...tip} labelFormatter={(_, p) => (p && p[0] ? p[0].payload.label : "")} formatter={(v) => [v, "frames"]} />
        {deadlineUs && <ReferenceLine x={deadlineUs} stroke={C.bad} />}
        <Bar dataKey="count" fill={C.pqc} />
      </BarChart>
    </ResponsiveContainer>
  );
}

export function SeriesChart({ series, height = 220, deadlineUs = 3000, showDeadline = true }) {
  const data = series.map((v, i) => ({ seq: i, v }));
  const max = Math.max(...series, 1);
  return (
    <ResponsiveContainer width="100%" height={height}>
      <LineChart data={data} margin={{ top: 8, right: 12, bottom: 4, left: 4 }}>
        <CartesianGrid stroke={C.grid} vertical={false} />
        <XAxis dataKey="seq" {...axis} label={{ value: "GOOSE sqNum", position: "insideBottom", offset: -2, fill: C.axis, fontSize: 11 }} height={34} />
        <YAxis {...axis} domain={[0, showDeadline ? Math.max(deadlineUs * 1.05, max) : "auto"]} scale="linear"
          label={{ value: "µs", angle: -90, position: "insideLeft", fill: C.axis, fontSize: 11 }} />
        <Tooltip {...tip} formatter={(v) => [`${v} µs`, "transfer time"]} labelFormatter={(l) => `sqNum ${l}`} />
        {showDeadline && <ReferenceLine y={deadlineUs} stroke={C.bad} strokeDasharray="4 3" label={{ value: "3 ms deadline", fill: C.bad, fontSize: 11, position: "insideTopRight" }} />}
        <Line type="linear" dataKey="v" stroke={C.pqc} dot={false} strokeWidth={1} isAnimationActive={false} />
      </LineChart>
    </ResponsiveContainer>
  );
}
