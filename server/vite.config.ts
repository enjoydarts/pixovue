import { cloudflare } from "@cloudflare/vite-plugin";
import { defineConfig } from "vite";

export default defineConfig({
  plugins: [cloudflare({
    persistState: { path: process.env.PIXOVUE_STATE_DIR ?? ".cloudflare/state" },
  })],
});
