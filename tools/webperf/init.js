(() => {
  const M = window.__m = { gaps: [], long: [], puts: [], events: {}, marks: [], lastInput: 0, inputToPaint: [] };
  let last = performance.now();
  const raf = (t) => { M.gaps.push(t - last); last = t; requestAnimationFrame(raf); };
  requestAnimationFrame(raf);
  try { new PerformanceObserver(l => { for (const e of l.getEntries()) M.long.push(e.duration); }).observe({ entryTypes: ['longtask'] }); } catch (e) {}
  const wrap = (proto, name, px) => {
    const orig = proto[name]; if (!orig) return;
    proto[name] = function (...a) {
      const t0 = performance.now(); const r = orig.apply(this, a); const t1 = performance.now();
      M.puts.push({ api: name, px: px(a, this), ms: t1 - t0, t: t0 });
      if (M.lastInput) { M.inputToPaint.push(t1 - M.lastInput); M.lastInput = 0; }
      return r;
    };
  };
  wrap(CanvasRenderingContext2D.prototype, 'putImageData', (a) => a.length >= 7 ? a[5] * a[6] : a[0].width * a[0].height);
  wrap(CanvasRenderingContext2D.prototype, 'drawImage', (a) => a.length >= 5 ? a[3] * a[4] : (a[0].width * a[0].height));
  if (window.WebGL2RenderingContext) wrap(WebGL2RenderingContext.prototype, 'texSubImage2D', (a) => a[4] * a[5]);
  for (const n of ['pointerdown', 'pointermove', 'pointerup', 'pointercancel', 'touchstart', 'touchmove', 'touchend'])
    window.addEventListener(n, () => { M.events[n] = (M.events[n] || 0) + 1; if (n === 'pointerup') M.lastInput = performance.now(); }, true);
  let tm; Object.defineProperty(window, 'ttMark', { configurable: true, get: () => tm,
    set: (f) => { tm = (n) => { M.marks.push([n, performance.now()]); return f(n); }; } });
  window.__reset = () => { M.gaps.length = 0; M.long.length = 0; M.puts.length = 0; M.inputToPaint.length = 0; M.events = {}; last = performance.now(); };
  window.__read = () => {
    const s = M.gaps.slice().sort((a, b) => a - b); const q = (p) => s.length ? s[Math.floor(p * (s.length - 1))] : 0;
    const px = M.puts.reduce((a, b) => a + b.px, 0), pms = M.puts.reduce((a, b) => a + b.ms, 0);
    const big = M.puts.map(p => p.px).sort((a, b) => b - a);
    return { frames: s.length, p50: +q(.5).toFixed(1), p95: +q(.95).toFixed(1), max: +q(1).toFixed(0), over50: s.filter(x => x > 50).length,
      over100: s.filter(x => x > 100).length, longTasks: M.long.length, longMs: +M.long.reduce((a, b) => a + b, 0).toFixed(0), longMax: +Math.max(0, ...M.long).toFixed(0),
      uploads: M.puts.length, api: [...new Set(M.puts.map(p => p.api))].join(','), MpxTotal: +(px / 1e6).toFixed(2), MpxPerUpload: M.puts.length ? +(px / 1e6 / M.puts.length).toFixed(2) : 0,
      MpxMax: +((big[0] || 0) / 1e6).toFixed(2), uploadMs: +pms.toFixed(0), inputToPaint: M.inputToPaint.map(x => +x.toFixed(0)), events: M.events };
  };
})();
