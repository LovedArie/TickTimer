const { chromium } = require('playwright');
const S = process.env.WEBPERF_WORK || require('os').tmpdir() + '/ticktimer-webperf';
require('fs').mkdirSync(S, { recursive: true });
exports.S = S;
exports.open = async (opts = {}) => {
  const ctx = await chromium.launchPersistentContext(S + '/profile' + (opts.profile || ''), {
    viewport: {width:390,height:844}, deviceScaleFactor: opts.dpr || 3, hasTouch: true, isMobile: true,
    args: ['--enable-precise-memory-info'] });
  const p = ctx.pages()[0] || await ctx.newPage();
  p.on('pageerror', e => console.log('[pageerror]', String(e).slice(0,300)));
  if (opts.init) await p.addInitScript(opts.init);
  await p.goto((process.env.WEBPERF_URL || 'http://127.0.0.1:8099/') + (opts.query || ''));
  await p.waitForFunction(() => document.querySelector('#screen').style.display === 'block', null, {timeout: 60000});
  await p.waitForTimeout(opts.settle || 1500);
  return { ctx, p, shot: (n) => p.screenshot({ path: S + '/' + n + '.png', scale: 'css' }) };
};
