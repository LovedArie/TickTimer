const { open, S } = require('./lib');
const fs = require('fs');
const rate = +(process.argv[2] || 1);
(async () => {
  const { ctx, p, shot } = await open({ init: fs.readFileSync(__dirname + '/init.js', 'utf8'), settle: 100 });
  const cdp = await ctx.newCDPSession(p);
  await p.waitForTimeout(4000);
  await cdp.send('Emulation.setCPUThrottlingRate', { rate });
  const busy = async () => { const m = (await cdp.send('Performance.getMetrics')).metrics; const g = n => m.find(x => x.name === n).value; return { task: g('TaskDuration'), script: g('ScriptDuration'), t: Date.now() / 1000 }; };
  await cdp.send('Performance.enable');
  const out = {};
  const run = async (name, fn, wait = 1500) => {
    await p.evaluate(() => window.__reset()); const b0 = await busy();
    await fn(); await p.waitForTimeout(wait);
    const b1 = await busy(); const r = await p.evaluate(() => window.__read());
    r.mainThreadBusyPct = Math.round(100 * (b1.task - b0.task) / (b1.t - b0.t));
    out[name] = r; console.log(name, JSON.stringify(r));
  };
  const touch = (type, x, y) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchEnd' ? [] : [{ x, y }] });
  const flick = async (y0, y1, ms = 160, steps = 10) => {
    await touch('touchStart', 195, y0);
    for (let i = 1; i <= steps; i++) { await touch('touchMove', 195, y0 + (y1 - y0) * i / steps); await p.waitForTimeout(ms / steps); }
    await touch('touchEnd');
  };
  const tap = (x, y) => p.touchscreen.tap(x, y);
  await run('idle 5s', async () => {}, 5000);
  await run('flick day x3', async () => { for (let i = 0; i < 3; i++) { await flick(650, 300); await p.waitForTimeout(900); } });
  await shot('m-flick-' + rate);
  await run('slow drag 2s', async () => { await flick(650, 250, 2000, 120); });
  await run('next day', async () => { await tap(299, 84); });
  await run('prev day', async () => { await tap(90, 84); });
  await run('tab 4 tasks', async () => { await tap(341, 815); });
  await shot('m-tab2-' + rate);
  await run('flick tasks x3', async () => { for (let i = 0; i < 3; i++) { await flick(650, 300); await p.waitForTimeout(900); } });
  await run('tab 2 calendar', async () => { await tap(146, 815); });
  await shot('m-tab3-' + rate);
  await run('tab 3 focus', async () => { await tap(243, 815); });
  await shot('m-tab4-' + rate);
  await run('tab 1 today', async () => { await tap(48, 815); });
  await run('open block', async () => { await tap(200, 495); });
  await shot('m-block-' + rate);
  await run('close (history back)', async () => { await p.goBack().catch(() => {}); });
  await shot('m-end-' + rate);
  fs.writeFileSync(S + '/result-' + rate + '.json', JSON.stringify(out, null, 1));
  await ctx.close();
})();
