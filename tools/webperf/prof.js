const { open, S } = require('./lib');
const fs = require('fs');
(async () => {
  const { ctx, p } = await open({ init: fs.readFileSync(__dirname + '/init.js', 'utf8'), settle: 100 });
  const cdp = await ctx.newCDPSession(p);
  await p.waitForTimeout(4000);
  await cdp.send('Profiler.enable'); await cdp.send('Profiler.setSamplingInterval', { interval: 200 });
  const touch = (type, x, y) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchEnd' ? [] : [{ x, y }] });
  const flick = async (y0, y1, ms = 160, steps = 10) => { await touch('touchStart', 195, y0);
    for (let i = 1; i <= steps; i++) { await touch('touchMove', 195, y0 + (y1 - y0) * i / steps); await p.waitForTimeout(ms / steps); } await touch('touchEnd'); };
  const tap = (x, y) => p.touchscreen.tap(x, y);
  const prof = async (name, fn, wait) => {
    await cdp.send('Profiler.start'); const t0 = Date.now(); await fn(); await p.waitForTimeout(wait);
    const { profile } = await cdp.send('Profiler.stop'); const wall = Date.now() - t0;
    fs.writeFileSync(S + '/prof-' + name + '.json', JSON.stringify({ wall, profile }));
  };
  await prof('idle', async () => {}, 5000);
  await prof('flickday', async () => { for (let i = 0; i < 6; i++) { await flick(650, 300); await p.waitForTimeout(700); await flick(300, 650); await p.waitForTimeout(700);} }, 300);
  await prof('nextday', async () => { for (let i = 0; i < 5; i++) { await tap(299, 84); await p.waitForTimeout(400); await tap(90, 84); await p.waitForTimeout(400);} }, 300);
  await prof('tabs', async () => { for (let i = 0; i < 4; i++) for (const x of [146, 243, 341, 48]) { await tap(x, 815); await p.waitForTimeout(400); } }, 300);
  await tap(146, 815); await p.waitForTimeout(800);
  await prof('flicktasks', async () => { for (let i = 0; i < 6; i++) { await flick(650, 300); await p.waitForTimeout(700); await flick(300, 650); await p.waitForTimeout(700);} }, 300);
  await tap(48, 815); await p.waitForTimeout(800);
  await ctx.close();
})();
