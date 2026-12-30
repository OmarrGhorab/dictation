import { defineConfig } from 'cf/config';

// Only files: Cloudflare serves those free of charge, however many people visit.
export default defineConfig({
  worker: { name: 'dictation', compatibilityDate: '2026-12-01', assets: { notFoundHandling: '404-page' } },
});
