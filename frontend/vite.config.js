import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

// base "./" so the built dashboard works from any folder or static host
export default defineConfig({
  base: "./",
  plugins: [react()],
  server: { proxy: { "/api": "http://127.0.0.1:8061" } },
});
