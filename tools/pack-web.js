// ---------------------------------------------------------------------------
// pack-web.js -- turn a WebAssembly build into the folder a server sends
// (docs/design-addendum-ios-performance.md, IP-3).
//
//   node tools/pack-web.js <build dir> <web dir> <out dir>
//
// WHAT IT DOES, in order:
//   1. empties <out dir>, so no file from an older build is left behind
//   2. copies ticktimer.wasm, ticktimer.js and qtloader.js under a name that
//      carries 12 hex digits of their SHA-256. A name that changes exactly
//      when the content does is what lets the server say "immutable".
//   3. writes those names into index.html: the two <script src> lines and
//      the assetNames table that locateFile reads
//   4. writes a .br (brotli 11) and a .gz (gzip 9) copy beside every text
//      and wasm file. Caddy sends them as they are (precompressed), so the
//      slow, small setting is paid once here and never per request.
//   5. prints every file's raw, gzip and brotli size
//
// WHY NODE: the Emscripten SDK ships one, so build-wasm.bat needs no new
// tool, and Node's zlib has brotli. Windows PowerShell 5.1 has none.
//
// ASCII only, like the .bat that calls it.
// ---------------------------------------------------------------------------
'use strict';
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const crypto = require('crypto');

const [buildDir, webDir, outDir] = process.argv.slice(2);
if (!buildDir || !webDir || !outDir) {
  console.error('usage: node pack-web.js <build dir> <web dir> <out dir>');
  process.exit(2);
}

const fail = (msg) => { console.error('  [X] pack-web: ' + msg); process.exit(1); };
const read = (dir, name) => {
  const f = path.join(dir, name);
  if (!fs.existsSync(f)) fail('missing ' + f);
  return fs.readFileSync(f);
};

// 1. A clean folder. Refuse anything that does not look like ours, because
//    this line deletes: the folder must be new, empty, or hold an index.html.
if (fs.existsSync(outDir)) {
  const old = fs.readdirSync(outDir);
  if (old.length && !old.includes('index.html'))
    fail(outDir + ' is not empty and has no index.html; not deleting it');
  fs.rmSync(outDir, { recursive: true, force: true });
}
fs.mkdirSync(path.join(outDir, 'icons'), { recursive: true });

const rows = [];
const write = (name, data, compress) => {
  fs.writeFileSync(path.join(outDir, name), data);
  let gz = null, br = null;
  if (compress) {
    gz = zlib.gzipSync(data, { level: 9 });
    br = zlib.brotliCompressSync(data, { params: {
      [zlib.constants.BROTLI_PARAM_QUALITY]: 11,
      [zlib.constants.BROTLI_PARAM_LGWIN]: 24,
      [zlib.constants.BROTLI_PARAM_SIZE_HINT]: data.length } });
    fs.writeFileSync(path.join(outDir, name + '.gz'), gz);
    fs.writeFileSync(path.join(outDir, name + '.br'), br);
  }
  rows.push([name, data.length, gz ? gz.length : null, br ? br.length : null]);
};

// 2. The three build outputs, under hashed names.
const hashed = {};
for (const name of ['ticktimer.wasm', 'ticktimer.js', 'qtloader.js']) {
  const data = read(buildDir, name);
  const hash = crypto.createHash('sha256').update(data).digest('hex').slice(0, 12);
  const ext = path.extname(name);
  hashed[name] = path.basename(name, ext) + '.' + hash + ext;
  write(hashed[name], data, true);
}

// 3. index.html learns the names. Each marker must be there exactly once:
//    a page that silently kept a plain name would load nothing.
let html = read(webDir, 'index.html').toString('utf8');
const swap = (from, to) => {
  if (html.split(from).length !== 2)
    fail('index.html: expected exactly one "' + from + '"');
  html = html.replace(from, to);
};
swap('<script src="ticktimer.js"></script>', '<script src="' + hashed['ticktimer.js'] + '"></script>');
swap('<script src="qtloader.js"></script>', '<script src="' + hashed['qtloader.js'] + '"></script>');
swap('{/*PACK-WEB-ASSETS*/}', JSON.stringify({ 'ticktimer.wasm': hashed['ticktimer.wasm'] }));
write('index.html', Buffer.from(html, 'utf8'), true);

// 4. The rest: the manifest (text, compressed) and the icons (PNG, not).
write('manifest.webmanifest', read(webDir, 'manifest.webmanifest'), true);
for (const icon of fs.readdirSync(path.join(webDir, 'icons')))
  if (icon.endsWith('.png'))
    fs.copyFileSync(path.join(webDir, 'icons', icon), path.join(outDir, 'icons', icon));

// 5. Say what was made, in the numbers the docs quote.
const mb = (n) => n === null ? '      -' : (n / 1048576).toFixed(2).padStart(7);
console.log('  file                              raw MB  gzip MB    br MB');
for (const [name, raw, gz, br] of rows)
  console.log('  ' + name.padEnd(32) + mb(raw) + '  ' + mb(gz) + '  ' + mb(br));
