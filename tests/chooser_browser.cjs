// Run with Node and Playwright installed. Only the robot endpoints are simulated.
const assert = require('node:assert/strict');
const source = require('node:fs').readFileSync(require('node:path').join(__dirname,
  '../src/driverstation/esp32s3/index_html.h'), 'utf8');
const html = source.slice(source.indexOf('<!DOCTYPE'), source.indexOf('</html>') + 7);
async function scenario(browser, width, height) {
  const page = await browser.newPage({viewport:{width,height}});
  page.setDefaultTimeout(5000);
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  let socket, selected = '', rev = 0, unsaved = false, fail = true, hold = false, release;
  const state = () => ({phase:1,status:0,selectedMode:'auto',autoChooser:true,
    autoChooserError:false,selectedAutoId:selected,autoPeriodSeconds:30,autoRev:rev,autoUnsaved:unsaved});
  const push = data => socket.send(Buffer.from('S'+JSON.stringify(data)));
  await page.routeWebSocket('ws://robot.test/**', ws => { socket = ws; });
  await page.route('http://robot.test/**', async route => {
    const u = new URL(route.request().url()), cmd = u.searchParams.get('cmd');
    if (u.pathname === '/') return route.fulfill({contentType:'text/html',body:html});
    if (u.pathname === '/getAutoModes') {
      const json = {supported:true,selected,autoRev:rev,autoUnsaved:unsaved,
        modes:[{id:'left',label:'Sol'},{id:'right',label:'Sol'}]};
      if (hold) await new Promise(resolve => { release = resolve; });
      return route.fulfill({json});
    }
    if (cmd === 'selectAuto') {
      selected = u.searchParams.get('autoId');
      unsaved = fail;
      return route.fulfill({json:{selectedAutoId:selected,saved:!fail,autoRev:++rev}});
    }
    if (cmd) return route.fulfill({body:'OK'});
    return route.fulfill({json:u.pathname === '/getState' ? state() : {}});
  });
  await page.goto('http://robot.test/');
  const sel = page.locator('#autoRoutine'), btn = page.locator('#mcEnable');
  const retry = page.locator('#retryAutoSave');
  const loaded = () => page.waitForFunction(() => document.querySelector('#autoRoutine').options.length === 3 &&
    document.querySelector('#mcEnable').textContent === 'Start');
  await loaded();
  assert.ok(await btn.isDisabled());
  assert.deepEqual(await sel.locator('option').allTextContents(), ['Rutin seçin','Sol (left)','Sol (right)']);
  await sel.selectOption('left');
  await retry.waitFor();
  assert.match(await page.locator('#autoRoutineNote').textContent(), /Kalıcı kayıt başarısız/);
  await page.reload();
  await loaded();
  await retry.waitFor();
  fail = false;
  await retry.click();
  await retry.waitFor({state:'hidden'});
  assert.equal(unsaved, false);
  assert.equal(selected, 'left');
  const old = state();
  hold = true;
  push({...old,selectedAutoId:'new'});
  for (let i=0; !release && i<50; i++) await page.waitForTimeout(20);
  assert.ok(release);
  await sel.selectOption('right');
  await page.waitForFunction(() => document.querySelector('#autoRoutineNote').textContent.includes('(right)'));
  const response = page.waitForResponse(r => r.url().endsWith('/getAutoModes'));
  release();
  await (await response).finished();
  await page.waitForTimeout(650);
  push(old);
  await page.waitForTimeout(100);
  assert.equal(await sel.inputValue(), 'right');
  const start = page.waitForRequest(r => r.url().includes('cmd=start'));
  await btn.click();
  assert.equal(new URL((await start).url()).searchParams.get('autoId'),'right');
  push({...state(),phase:2,status:1});
  await page.waitForFunction(() => document.querySelector('#autoRoutine').disabled);
  assert.deepEqual(errors, []);
  await page.close();
  console.log('Chooser checks passed', width, height);
}
(async () => {
  const browser = await require('playwright').webkit.launch();
  try {
    await scenario(browser, 1440, 900);
    await scenario(browser, 390, 844);
  } finally { await browser.close(); }
})().catch(e => { console.error(e); process.exitCode = 1; });
