import { test, expect } from './fixtures.js';

test.use({ launchOptions: { args: ['--disable-gpu', '--disable-3d-apis'] } });

test.describe('without 3D', () => {
  test('the page is whole, and never downloads the scene', async ({ page }) => {
    const scripts = [];
    page.on('request', (r) => scripts.push(r.url()));
    await page.goto('/');
    await expect(page.locator('body')).toHaveClass(/no3d/);
    await expect(page.locator('h1')).toBeVisible();
    await expect(page.locator('.needs3d').first()).toBeHidden();
    await expect(page.locator('.lg').first()).toBeVisible();
    await page.locator('.side').getByRole('button', { name: 'Settings' }).click();
    await expect(page.locator('#main')).toContainText('Set me up.');
    expect(scripts.filter((u) => u.includes('/scene-'))).toEqual([]);
  });

  test('the assistant starts working when somebody scrolls to it', async ({ page }) => {
    await page.goto('/');
    await expect(page.locator('#screen')).toHaveAttribute('data-stage', 'waiting');
    await page.locator('#screen').scrollIntoViewIfNeeded();
    await expect(page.locator('.player')).toHaveText('Rain on the roof', { timeout: 15000 });
    await page.getByRole('button', { name: 'What’s an 18 percent tip' }).click();
    await expect(page.locator('.told')).toContainText('18% of 240 is 43.20', { timeout: 15000 });
  });

  test('all languages can be searched', async ({ page }) => {
    await page.goto('/');
    await page.getByRole('button', { name: 'see all 81 languages' }).click();
    const dialog = page.getByRole('dialog', { name: 'All languages' });
    await expect(dialog.getByRole('listitem')).toHaveCount(81);
    await dialog.getByLabel('Search languages').fill('uzbek');
    await expect(dialog.getByRole('listitem')).toHaveCount(3);
    await dialog.getByRole('button', { name: 'Close' }).click();
    await expect(dialog).toBeHidden();
  });

  test('every link on the page leads somewhere on it', async ({ page }) => {
    await page.goto('/');
    const lost = await page.evaluate(() =>
      [...document.querySelectorAll('a[href^="#"]')]
        .map((a) => a.getAttribute('href'))
        .filter((h) => !document.querySelector(h)),
    );
    expect(lost).toEqual([]);
  });
});

test.describe('without JavaScript', () => {
  test.use({ javaScriptEnabled: false });

  test('everything can still be read', async ({ page }) => {
    await page.goto('/');
    for (const text of [
      'Talk. I’ll type.',
      'Ask, and',
      'What you dictate',
      'What do you speak?',
      'What shall',
      'Get me on your computer.',
    ])
      await expect(page.getByRole('heading', { name: text })).toBeVisible();
    await expect(page.locator('#holdkeys')).toBeHidden();
  });
});

test('everything clickable shows the hand', async ({ page }) => {
  await page.goto('/');
  const wrong = await page.evaluate(() =>
    [...document.querySelectorAll('a[href], button, summary')]
      .filter((e) => getComputedStyle(e).cursor !== 'pointer')
      .map((e) => e.outerHTML.slice(0, 80)),
  );
  expect(wrong).toEqual([]);
});

test('answers and the language list open smoothly', async ({ page }) => {
  await page.goto('/');
  /** How something looks on each frame of the first third of a second after a click. */
  const looks = (button, target, property) =>
    page.evaluate(
      async ([b, t, p]) => {
        const seen = new Set();
        document.querySelector(b).click();
        for (const start = performance.now(); performance.now() - start < 350;) {
          await new Promise(requestAnimationFrame);
          const e = document.querySelector(t);
          seen.add(p === 'height' ? e.offsetHeight : getComputedStyle(e)[p]);
        }
        return seen.size;
      },
      [button, target, property],
    );
  expect(await looks('#faq details:last-child summary', '#faq details:last-child', 'height')).toBeGreaterThan(
    2,
  );
  expect(await looks('[commandfor=dlg]', '#dlg', 'opacity')).toBeGreaterThan(2);
});
