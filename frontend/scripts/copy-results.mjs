// Copies ../results/results.json (written by scripts/aggregate.py) into public/ so that
// `npm run dev` and `npm run build` always ship the current measured results.
import { copyFileSync, existsSync, mkdirSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const src = resolve(here, "../../results/results.json");
const dst = resolve(here, "../public/results.json");
if (!existsSync(src)) {
  console.warn(`[copy-results] ${src} not found: run scripts/run_all.sh first; the dashboard will show an error until then.`);
} else {
  mkdirSync(dirname(dst), { recursive: true });
  copyFileSync(src, dst);
  console.log(`[copy-results] copied results.json into public/`);
}
