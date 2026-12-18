import { sveltekit } from '@sveltejs/kit/vite';
import { defineConfig } from 'vite';
export default defineConfig({
  plugins: [sveltekit()],
  // Bundle the contracts workspace's Zod dependency before the Cloudflare
  // adapter resolves its own transitive Zod version in the Worker bundle.
  ssr: { noExternal: ['zod'] },
});
