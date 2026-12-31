import { test, expect } from './fixtures.js';

// 3D without a graphics card, so this runs anywhere.
test.use({
  launchOptions: {
    args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'],
  },
});

test.describe('with the character', () => {
  /** `#frames` stops the clock: `run(ms)` moves it, so a slow machine sees the same thing as a fast one. */
  const open = async (page, section) => {
    await page.goto('/#frames');
    await page.waitForFunction(() => window.run, null, { timeout: 30_000 });
    if (section)
      await page.evaluate(
        (id) => document.getElementById(id).scrollIntoView({ behavior: 'instant' }),
        section,
      );
    await run(page, 1500);
  };
  const run = (page, ms) => page.evaluate((n) => window.run(n), ms);

  test('starts by itself and keeps moving', async ({ page }) => {
    // Small, because this one runs on the real clock.
    await page.setViewportSize({ width: 320, height: 480 });
    await page.goto('/#3d');
    await expect(page.locator('#hero')).toContainText('Talk.');
    await expect(page.locator('.bub:not(#live)')).toBeVisible({ timeout: 40_000 });
  });

  test('holding Space talks, letting go sends the words', async ({ page }) => {
    await open(page, 'try');
    await run(page, 1000);
    await page.keyboard.down('Space');
    await run(page, 4000);
    await page.keyboard.up('Space');
    await run(page, 4000);
    await expect(page.locator('#pane')).toContainText('It went well, can we talk on Thursday?');
    await expect(page.locator('#pane')).toContainText('Is two o’clock good?');
    await expect(page.locator('#time')).toContainText('8 words in');
  });

  test('the internet can be turned off', async ({ page }) => {
    await open(page, 'off');
    await page.getByRole('button', { name: 'The internet is on' }).click();
    await run(page, 300);
    await expect(page.getByRole('button', { name: 'The internet is off' })).toHaveAttribute(
      'aria-pressed',
      'false',
    );
    await expect(page.locator('#say')).toHaveText('Still here!');
  });

  test('the assistant does what it is asked, and asks before it sends', async ({ page }) => {
    await open(page, 'do');
    const screen = page.locator('#screen');
    await page.getByRole('button', { name: 'Tell Maya' }).click();
    await expect(screen).toHaveAttribute('data-stage', 'asking', { timeout: 20000 });
    await run(page, 300);
    await expect(page.locator('#say')).toHaveText('Shall I?');
    await expect(page.locator('.talk .me')).toHaveCount(0);
    await page.getByRole('button', { name: 'Yes, send it' }).click();
    await expect(page.locator('.talk .me')).toBeVisible();
    await expect(screen).toHaveAttribute('data-stage', 'done');
  });

  test('picking a language writes in it', async ({ page }) => {
    await open(page, 'lang');
    await page.locator('.lg[data-name=Arabic]').evaluate((b) => b.click());
    await run(page, 3000);
    await expect(page.locator('#greet')).toContainText('الخميس');
    await expect(page.locator('#greet')).toHaveAttribute('dir', 'rtl');
  });

  test('every room of the app opens, and the character follows', async ({ page }) => {
    await open(page, 'app');
    const go = async (room) => {
      await page.locator('.side').getByRole('button', { name: room }).click();
      await run(page, 1500);
    };
    await go('Voice control');
    await expect(page.locator('#say')).toHaveText('I’m all ears.');
    await go('Dictionary');
    await page.getByLabel('Teach me a name').fill('Amira');
    await page.getByRole('button', { name: 'Add' }).click();
    await run(page, 100);
    await expect(page.locator('.chips span').first()).toHaveText('Amira');
    await expect(page.locator('#say')).toHaveText('Got it, Amira!');
    await expect(page.getByLabel('Teach me a name')).toHaveValue('');
    await go('Snippets');
    await page.getByRole('button', { name: 'bug report' }).click();
    await run(page, 3000);
    await expect(page.locator('#main')).toContainText(
      'What I did, what I expected, and what happened instead.',
    );
    await go('Languages');
    await page.locator('.ln', { hasText: 'French' }).click();
    await run(page, 1000);
    await expect(page.locator('#say')).toHaveText('Bonjour!');
    await expect(page.locator('#main h3')).toHaveAttribute('aria-label', /French\./);
    await go('Settings');
    await page.getByRole('button', { name: 'Play sounds' }).click();
    await expect(page.getByRole('button', { name: 'Play sounds' })).toHaveAttribute('aria-pressed', 'true');
    await go('Home');
    await page.getByLabel('Search what you said').fill('milk');
    await expect(page.locator('.said')).toHaveCount(1);
  });

  test('choosing a computer changes the button and the picture', async ({ page }) => {
    await open(page, 'download');
    await page.locator('#os').getByRole('button', { name: 'Mac' }).click();
    await run(page, 800);
    await expect(page.locator('#say')).toHaveText('M1 or newer? Nice.');
    await page.locator('#chip').getByRole('button', { name: 'Intel' }).click();
    await expect(page.locator('#picker')).toContainText('For Intel Macs');
    await expect(page.locator('#scr')).toHaveClass(/on-mac/);
    await page.locator('#fdl').getByRole('link', { name: 'Windows' }).click();
    await expect(page.locator('#picker')).toHaveAttribute('data-pick', 'win');
  });

  for (const [width, height] of [
    [390, 844],
    [768, 1024],
    [1920, 1080],
  ])
    test(`nothing sticks out sideways at ${width}`, async ({ page }) => {
      await page.setViewportSize({ width, height });
      await open(page);
      expect(
        await page.evaluate(() => document.documentElement.scrollWidth - innerWidth),
      ).toBeLessThanOrEqual(0);
    });

  test('works for people who asked for less motion', async ({ page }) => {
    await page.emulateMedia({ reducedMotion: 'reduce' });
    await page.goto('/#3d');
    await expect(page.locator('body')).not.toHaveClass(/no3d/);
    await expect(page.locator('#live')).toBeAttached({ timeout: 30_000 });
    await expect(page.locator('h1')).toBeVisible();
  });

  test('a computer without a graphics card gets the drawing', async ({ page }) => {
    await page.goto('/');
    await expect(page.locator('body')).toHaveClass(/no3d/);
  });
});
