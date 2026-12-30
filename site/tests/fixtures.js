import { test as base, expect } from '@playwright/test';

/** Fails a test when the page logs an error or can't load something. */
export const test = base.extend({
  page: async ({ page }, use) => {
    const problems = [];
    page.on('pageerror', (e) => problems.push(e.message));
    page.on('console', (m) => m.type() === 'error' && problems.push(m.text()));
    page.on('response', (r) => r.status() >= 400 && problems.push(`${r.status()} ${r.url()}`));
    await use(page);
    expect(problems).toEqual([]);
  },
});

export { expect };
