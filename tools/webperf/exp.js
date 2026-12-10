// node exp.js <dprOverride|0> <probe 0/1>   -> per-frame cost for a fixed flick script, at 1x and 4x CPU
const { open, S } = require('./lib'); const fs = require('fs');
const dpr = +process.argv[2] || 0, probe = process.argv[3] === '1';
(async () => {
  let init = fs.readFileSync(__dirname + '/init.js', 'utf8');
  if (dpr) init = `Object.defineProperty(window,'devicePixelRatio',{get:()=>${dpr}});` + init;
  init += `;(()=>{let f;window.__paint={n:0,px:0};Object.defineProperty(window,'ttPaint',{configurable:true,get:()=>f,set:(g)=>{f=(n,px)=>{window.__paint.n+=n;window.__paint.px+=px;return g(n,px);};}});})();`;
  const { ctx, p, shot } = await open({ init, settle: 100, query: probe ? '?probe' : '' });
  const cdp = await ctx.newCDPSession(p); await p.waitForTimeout(4000);
  if (probe) { await p.touchscreen.tap(120, 60); await p.waitForTimeout(800); await p.evaluate(() => { const h = document.querySelector('#hud'); if (h) h.style.display = 'none'; }); }
  const touch = (type, x, y) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchEnd' ? [] : [{ x, y }] });
  const flick = async (y0, y1, ms = 160, steps = 10) => { await touch('touchStart', 195, y0);
    for (let i = 1; i <= steps; i++) { await touch('touchMove', 195, y0 + (y1 - y0) * i / steps); await p.waitForTimeout(ms / steps); } await touch('touchEnd'); };
  const script = async () => { for (let i = 0; i < 4; i++) { await flick(650, 300); await p.waitForTimeout(900); await flick(300, 650); await p.waitForTimeout(900); } };
  const active = (profile) => { let t = 0; const idle = new Set(profile.nodes.filter(n => ['(idle)', '(program)', '(root)'].includes(n.callFrame.functionName)).map(n => n.id));
    profile.samples.forEach((s, i) => { if (!idle.has(s)) t += profile.timeDeltas[i]; }); return t / 1000; };
  await cdp.send('Profiler.enable');
  const one = async (label, rate) => {
    await cdp.send('Emulation.setCPUThrottlingRate', { rate });
    await p.evaluate(() => { window.__reset(); window.__paint.n = 0; window.__paint.px = 0; });
    if (rate === 1) await cdp.send('Profiler.start');
    await script(); await p.waitForTimeout(probe ? 1500 : 300);
    let act = null; if (rate === 1) act = active((await cdp.send('Profiler.stop')).profile);
    const r = await p.evaluate(() => Object.assign(window.__read(), { paint: window.__paint, canvas: [...document.querySelectorAll('canvas')].map(c => c.width + 'x' + c.height).join(' ') }));
    console.log(`${label} dpr=${dpr || 3} cpu/${rate}: uploads ${r.uploads} (${r.MpxPerUpload} Mpx each)` + (act ? `  cpu ${act.toFixed(0)} ms = ${(act / r.uploads).toFixed(1)} ms/frame` : '') +
      `  p95 ${r.p95} max ${r.max} >50ms ${r.over50}` + (probe ? `  Qt paints ${r.paint.n}, ${(r.paint.px / 1e6 / Math.max(1, r.paint.n)).toFixed(2)} Mpx dirty each` : '') + `  canvas ${r.canvas}`);
  };
  await one('day  ', 1); await one('day  ', 4);
  await p.touchscreen.tap(341, 815); await p.waitForTimeout(1000);   // Tasks: the 4th of the iPhone's 4 tabs
  await one('tasks', 1); await one('tasks', 4);
  await p.touchscreen.tap(146, 815); await p.waitForTimeout(1500);   // Calendar: the week view
  await one('week', 1); await one('week', 4);
  if (dpr) await shot('dpr-' + dpr);
  await cdp.send('Emulation.setCPUThrottlingRate', { rate: 1 });
  await p.touchscreen.tap(48, 815); await p.waitForTimeout(1500);
  await ctx.close();
})();
