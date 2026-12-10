import React from "react";

export const Section = ({ id, k, title, note, children }) => (
  <section id={id}>
    <h2><span className="k">{k}</span>{title}{note && <span className="note">{note}</span>}</h2>
    {children}
  </section>
);

export const Panel = ({ title, desc, children, className = "", right }) => (
  <div className={`panel ${className}`}>
    {(title || right) && (
      <div style={{ display: "flex", justifyContent: "space-between", gap: 8, alignItems: "baseline" }}>
        {title && <h3>{title}</h3>}
        {right}
      </div>
    )}
    {desc && <div className="desc">{desc}</div>}
    {children}
  </div>
);

export const Stat = ({ label, value, unit, sub, tone }) => (
  <div className="stat">
    <div className="l">{label}</div>
    <div className={`v ${tone || ""}`}>{value}{unit && <small>{unit}</small>}</div>
    {sub && <div className="s">{sub}</div>}
  </div>
);

export const Row = ({ k, v, dot }) => (
  <div className="status-row">
    <span className="k">{k}</span>
    <span className="v">{dot && <span className={`dot ${dot}`} />}{v}</span>
  </div>
);

export const Source = ({ kind }) => {
  const map = {
    measured: ["measured", "MEASURED · BENCHMARK"],
    live: ["live", "LIVE · MEASURED NOW"],
    recorded: ["recorded", "RECORDED RUN · REPLAYED"],
    na: ["na", "NOT MEASURED"],
  };
  const [c, t] = map[kind] || map.na;
  return <span className={`badge ${c}`}>{t}</span>;
};
