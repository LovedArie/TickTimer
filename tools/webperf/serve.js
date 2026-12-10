// static files from argv[2] on :8099, everything else proxied to ticktimer-server :8080
const http = require('http'), fs = require('fs'), path = require('path');
const root = process.argv[2];
const types = {'.html':'text/html','.js':'text/javascript','.wasm':'application/wasm','.png':'image/png','.webmanifest':'application/manifest+json'};
http.createServer((req, res) => {
  const u = new URL(req.url, 'http://x');
  let p = u.pathname === '/' ? '/index.html' : u.pathname;
  const f = path.join(root, p);
  if (req.method === 'GET' && f.startsWith(root) && fs.existsSync(f) && fs.statSync(f).isFile()) {
    res.writeHead(200, {'Content-Type': types[path.extname(f)] || 'application/octet-stream', 'Cache-Control': 'no-cache'});
    fs.createReadStream(f).pipe(res); return;
  }
  const pr = http.request({host:'127.0.0.1', port:8080, path:req.url, method:req.method, headers:req.headers}, r => { res.writeHead(r.statusCode, r.headers); r.pipe(res); });
  pr.on('error', e => { res.writeHead(502); res.end(String(e)); });
  req.pipe(pr);
}).listen(8099, '127.0.0.1');
