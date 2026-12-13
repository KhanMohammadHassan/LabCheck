// M14-C Playwright browser journey (real Chromium via system Chrome).
//
// Prerequisites (dev machine):
//   mkdir ~/m14c-e2e && cd ~/m14c-e2e && npm init -y && npm i playwright-core
//   cp <repo>/portal/e2e/journey.mjs .
// Server: portal serving with a seeded invite (see docs/reports/2026-12-13_m14c.md).
//
// Usage:
//   BASE_URL=http://100.124.146.34:18000 INVITE_CODE=<code> node journey.mjs
import { chromium } from 'playwright-core';
import fs from 'node:fs';

const BASE = process.env.BASE_URL || 'http://100.124.146.34:18000';
const INVITE = process.env.INVITE_CODE;
const USERNAME = process.env.USERNAME || `e2e_${Date.now().toString(36)}`;
const PASSWORD = process.env.PASSWORD || 'PlaywrightPass123';
const SHOTS = process.env.SHOTS || './shots';
if (!INVITE) { console.error('INVITE_CODE env is required'); process.exit(2); }
fs.mkdirSync(SHOTS, { recursive: true });

const PRIME_C = `#include <stdio.h>
int main(void){
  int n; if(scanf("%d", &n)!=1) return 0;
  if(n<=1){ printf("%d is not a prime number.\\n", n); return 0; }
  for(int i=2; i*i<=n; i++){
    if(n%i==0){ printf("%d is not a prime number.\\n", n); return 0; }
  }
  printf("%d is a prime number.\\n", n);
  return 0;
}
`;

function step(ok, label) {
  console.log(`${ok ? 'PASS' : 'FAIL'} ${label}`);
  if (!ok) throw new Error(label);
}

const browser = await chromium.launch({ channel: 'chrome', headless: true });
const page = await browser.newPage({ viewport: { width: 1400, height: 900 } });
const consoleErrors = [];
page.on('console', (msg) => { if (msg.type() === 'error') consoleErrors.push(msg.text()); });
page.on('pageerror', (err) => consoleErrors.push(String(err)));

try {
  // Landing + register (invite redemption is the real student entry path).
  await page.goto(`${BASE}/`, { waitUntil: 'domcontentloaded' });
  step(await page.locator('text=LabCheck').first().isVisible(), 'landing shows LabCheck');
  await page.goto(`${BASE}/register`, { waitUntil: 'domcontentloaded' });
  await page.fill('input[name="invite_code"]', INVITE);
  await page.fill('input[name="username"]', USERNAME);
  await page.fill('input[name="display_name"]', 'E2E Student');
  await page.fill('input[name="password"]', PASSWORD);
  await Promise.all([
    page.waitForURL('**/dashboard', { timeout: 15000 }),
    page.click('button[type="submit"]'),
  ]);
  step(true, 'register redirects to dashboard');
  await page.screenshot({ path: `${SHOTS}/01-dashboard.png`, fullPage: true });

  // Open EXP04-Q02 workspace from the dashboard list.
  await page.waitForSelector('a[href="/challenges/EXP04-Q02"]', { timeout: 15000 });
  await Promise.all([
    page.waitForSelector('.cm-content', { timeout: 15000 }),
    page.click('a[href="/challenges/EXP04-Q02"]'),
  ]);
  const problemText = await page.locator('.problem-pane').innerText();
  step(/prime/i.test(problemText), 'workspace problem pane shows prime task');

  // Paste solution into CodeMirror (insertText avoids auto-close-bracket
  // mangling that per-key typing causes; still exercises doc-change autosave).
  await page.click('.cm-content');
  await page.keyboard.press('ControlOrMeta+A');
  await page.keyboard.insertText(PRIME_C);
  await page.waitForFunction(
    () => /Saved v\d+/.test(document.getElementById('save-status')?.textContent || ''),
    null, { timeout: 20000 },
  );
  step(true, 'autosave persisted draft (Saved vN)');

  // Run with sample stdin 7 -> prime output panel.
  await page.fill('#custom-stdin', '7');
  await page.click('#run-btn');
  await page.waitForFunction(
    () => (document.getElementById('output-panel')?.textContent || '').includes('is a prime number'),
    null, { timeout: 30000 },
  );
  step(true, 'Run shows prime output for stdin 7');
  await page.screenshot({ path: `${SHOTS}/02-workspace-run.png`, fullPage: true });

  // Submit -> ACCEPTED + history entry.
  await page.click('#submit-btn');
  await page.waitForFunction(
    () => (document.getElementById('output-panel')?.textContent || '').includes('ACCEPTED'),
    null, { timeout: 60000 },
  );
  step(true, 'Submit graded ACCEPTED in UI');
  await page.waitForFunction(
    () => (document.getElementById('history-list')?.textContent || '').includes('#1'),
    null, { timeout: 15000 },
  );
  step(true, 'attempt history shows #1');
  await page.screenshot({ path: `${SHOTS}/03-workspace-submitted.png`, fullPage: true });

  // Reload: draft code restored from server.
  await page.reload({ waitUntil: 'domcontentloaded' });
  await page.waitForSelector('.cm-content', { timeout: 15000 });
  await page.waitForFunction(
    () => (document.querySelector('.cm-content')?.textContent || '').includes('prime number'),
    null, { timeout: 20000 },
  );
  step(true, 'draft restored after reload');

  // Logout revokes access.
  await page.click('#logout-btn');
  await page.waitForURL('**/login', { timeout: 15000 });
  step(true, 'logout redirects to login');
  await page.goto(`${BASE}/dashboard`, { waitUntil: 'domcontentloaded' });
  await page.waitForFunction(() => location.pathname.includes('/login'), null, { timeout: 15000 });
  step(true, 'dashboard after logout redirects to login');

  const relevantErrors = consoleErrors.filter((e) => !/favicon/i.test(e));
  if (relevantErrors.length) console.log('CONSOLE_ERRORS:', relevantErrors.slice(0, 5));
  step(relevantErrors.length === 0, `no console errors (got ${relevantErrors.length})`);
  console.log('JOURNEY_ALL_PASS');
} catch (err) {
  console.error('JOURNEY_FAIL:', err.message);
  try { await page.screenshot({ path: `${SHOTS}/failure.png`, fullPage: true }); } catch {}
  process.exitCode = 1;
} finally {
  await browser.close();
}
