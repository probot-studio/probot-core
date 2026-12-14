// Run with Playwright WebKit and Node. Robot events are simulated.
const assert = require('node:assert/strict');
const path = require('node:path');
const source = require('node:fs').readFileSync(path.join(__dirname,
  '../src/driverstation/esp32s3/index_html.h'), 'utf8');
const html = source.slice(source.indexOf('<!DOCTYPE'), source.indexOf('</html>') + 7);
async function scenario(browser, width) {
  const page = await browser.newPage({viewport:{width,height:844}});
  const errors = [];
  page.on('pageerror', err => errors.push(err.message));
  let state = {phase:1,status:0,selectedMode:'auto',checks:1,autoPeriodSeconds:30};
  let report = {complete:false,session:1,ready:false,items:[]}, socket, calls=0;
  await page.routeWebSocket('ws://robot.test/**', ws => { socket=ws; });
  await page.route('http://robot.test/**', async route => {
    const uri = new URL(route.request().url()).pathname;
    if (uri === '/') return route.fulfill({contentType:'text/html',body:html});
    if (uri === '/checks') ++calls;
    return route.fulfill({json:uri === '/getState' ? state : uri === '/checks' ? report : {}});
  });
  const send = () => socket.send(Buffer.from('S'+JSON.stringify(state)));
  await page.goto('http://robot.test/');
  const check = async (enabled, text, name) => {
    await page.waitForFunction(({enabled,text}) => {
      const el = id => document.getElementById(id);
      return el('mcEnable').disabled === !enabled && el('drvInit').disabled === !enabled &&
        !el('mcDisable').disabled && !el('drvStop').disabled &&
        el('checkList').textContent.includes(text);
    }, {enabled,text}, {timeout:5000});
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= document.documentElement.clientWidth));
    console.log(width, name, 'START', enabled, 'STOP enabled');
    if (process.env.PROBOT_EVIDENCE && ['blocked','ready'].includes(name)) {
      await page.locator('#checkList').scrollIntoViewIfNeeded();
      await page.screenshot({path:path.join(process.env.PROBOT_EVIDENCE, name+'-'+width+'.png')});
    }
  };
  await check(false,'bekleniyor','pending');
  report = {complete:true,session:1,ready:false,items:[['IMU',3,'Kalibrasyon gerekli']]};
  await check(false,'Kalibrasyon','blocked');
  report = {complete:true,session:1,ready:true,items:[['IMU',1,''],['Kamera',2,'Görüntü yok']]};
  await check(true,'Görüntü','ready');
  state.phase=3;
  state.selectedMode='teleop';
  state.checks=2;
  send();
  await check(false,'bekleniyor','new session');
  await page.waitForTimeout(650);
  await check(false,'bekleniyor','old reply ignored');
  report = {session:2,complete:true,invalid:true,items:[]};
  await check(false,'düzeltin','invalid');
  delete state.checks;
  send();
  await check(true,'','opt-out');
  assert.ok(await page.locator('#checkList').isHidden());
  const old = calls;
  await page.waitForTimeout(800);
  assert.equal(calls,old);
  assert.deepEqual(errors,[]);
  console.log(width, 'no polling after opt-out, no page errors');
  await page.close();
}
(async () => {
  const browser = await require('playwright').webkit.launch();
  try {
    for (const width of [1440,390]) await scenario(browser,width);
  } finally { await browser.close(); }
})().catch(err => { console.error(err); process.exitCode=1; });
