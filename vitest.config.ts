import { defineConfig } from 'vitest/config';
export default defineConfig({
  test: {
    include: [
      'tests/unit/**/*.test.ts',
      'tests/workers/**/*.test.ts',
      'packages/**/*.test.ts',
      'apps/api/**/*.test.ts',
    ],
    exclude: ['**/node_modules/**', '**/dist/**'],
  },
});
