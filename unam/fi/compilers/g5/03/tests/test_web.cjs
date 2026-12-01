// Standalone browser regression. Requires Node.js and Playwright with Chromium.
const assert = require('node:assert/strict');
const path = require('node:path');
const { pathToFileURL } = require('node:url');
const { chromium } = require('playwright');

async function checkLocalPage() {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH });
  try {
    const page = await browser.newPage();
    const errors = [];
    page.on('pageerror', error => errors.push(error.message));
    const entry = path.resolve(__dirname, '../../../../../../docs/index.html');
    await page.goto(pathToFileURL(entry).href);
    const output = page.locator('#program-output');
    const execution = page.locator('#execution');
    await output.waitFor({ state: 'visible' });
    assert.equal(await page.locator('#execute').isEnabled(), true);
    assert.equal(await output.textContent(), '5\n');
    assert.match(await page.locator('#program-image').textContent(), /CALL incrementa, 1 -> 0/);

    const source = page.locator('#source');
    await source.fill((await source.inputValue()).replace('incrementa(4)', 'incrementa(9)'));
    assert.equal(await execution.isVisible(), true);
    assert.equal(await output.textContent(), '');
    await page.locator('#execute').click();
    assert.equal(await output.textContent(), '10\n');

    await source.fill('int main() { return 1 / 0; }');
    await page.locator('#execute').click();
    assert.match(await page.locator('#execution-status').textContent(), /division by zero/);
    assert.equal(await page.locator('#stage-link span').textContent(), 'Linked');
    assert.equal(await page.locator('#stage-vm span').textContent(), 'Failed');
    await page.locator('#run').click();
    assert.equal(await execution.isVisible(), true);
    assert.equal(await page.locator('#image-details').isHidden(), true);
    await page.locator('#clear').click();
    assert.equal(await execution.isVisible(), true);
    assert.deepEqual(errors, []);
    console.log('Passed: file:// startup, execution, diagnostics and editor reset.');
  } finally {
    await browser.close();
  }
}

checkLocalPage().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
