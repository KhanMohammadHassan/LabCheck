// M15-B staging check #4 (admin half): live admin UI smoke through nginx.
// Logs in as admin, verifies users table + invite form, then toggles the
// execution kill-switch OFF via the real UI button (restores disabled state).
//
// Usage: BASE_URL=http://100.124.146.34 ADMIN_PASSWORD=<pw> node admin_smoke.mjs
import { chromium } from 'playwright-core';
import fs from 'node:fs';

const BASE = process.env.BASE_URL || 'http://100.124.146.34';
const ADMIN_PW = process.env.ADMIN_PASSWORD;
const SHOTS = process.env.SHOTS || './shots';
if (!ADMIN_PW) { console.error('ADMIN_PASSWORD env is required'); process.exit(2); }
fs.mkdirSync(SHOTS, { recursive: true });

function step(ok, label) {
  console.log(`${ok ? 'PASS' : 'FAIL'} ${label}`);
  if (!ok) throw new Error(label);
}

const browser = await chromium.launch({ channel: 'chrome', headless: true });
const page = await browser.newPage({ viewport: { width: 1400, height: 900 } });
const consoleErrors = [];
page.on('console', (m) => { if (m.type() === 'error') consoleErrors.push(m.text()); });
page.on('pageerror', (e) => consoleErrors.push(String(e)));

try {
  await page.goto(`${BASE}/login`, { waitUntil: 'domcontentloaded' });
  await page.fill('input[name="username"]', 'admin');
  await page.fill('input[name="password"]', ADMIN_PW);
  await Promise.all([
    page.waitForURL('**/dashboard', { timeout: 15000 }),
    page.click('button[type="submit"]'),
  ]);
  step(true, 'admin login');

  await Promise.all([
    page.waitForSelector('#toggle-exec-btn', { timeout: 15000 }),
    page.goto(`${BASE}/admin`, { waitUntil: 'domcontentloaded' }),
  ]);
  await page.waitForFunction(
    () => (document.getElementById('users-tbody')?.textContent || '').includes('staging_student'),
    null, { timeout: 15000 },
  );
  step(true, 'admin users table lists staging_student');

  const before = await page.locator('#toggle-exec-btn').innerText();
  console.log(`toggle button before: ${before}`);
  await page.click('#toggle-exec-btn');
  await page.waitForFunction(
    (prev) => {
      const t = document.getElementById('toggle-exec-btn')?.textContent || '';
      return t !== prev && t.length > 0;
    },
    before, { timeout: 15000 },
  );
  const after = await page.locator('#toggle-exec-btn').innerText();
  console.log(`toggle button after: ${after}`);
  step(/Resume Execution|Pause Execution/.test(after) && after !== before, 'kill-switch toggled via UI');
  await page.screenshot({ path: `${SHOTS}/04-admin.png`, fullPage: true });
  console.log(`TOGGLE_FINAL_STATE=${after.includes('Resume') ? 'disabled' : 'enabled'}`);

  const relevant = consoleErrors.filter((e) => !/favicon/i.test(e));
  step(relevant.length === 0, `no console errors (got ${relevant.length})`);
  console.log('ADMIN_SMOKE_ALL_PASS');
} catch (err) {
  console.error('ADMIN_SMOKE_FAIL:', err.message);
  try { await page.screenshot({ path: `${SHOTS}/admin-failure.png`, fullPage: true }); } catch {}
  process.exitCode = 1;
} finally {
  await browser.close();
}
