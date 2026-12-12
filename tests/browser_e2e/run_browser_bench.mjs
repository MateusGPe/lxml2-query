import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { spawn } from 'node:child_process';

const buildDir = path.resolve(process.argv[2] || 'build-browser-e2e');
const mimeTypes = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'application/javascript; charset=utf-8',
  '.wasm': 'application/wasm',
};

let reportResolve;
const reportPromise = new Promise((resolve) => {
  reportResolve = resolve;
});

const server = http.createServer((req, res) => {
  if (req.method === 'POST' && req.url === '/report') {
    let body = '';
    req.on('data', (chunk) => { body += chunk; });
    req.on('end', () => {
      res.writeHead(200);
      res.end('ok');
      reportResolve(JSON.parse(body));
    });
    return;
  }

  const reqPath = req.url === '/' ? '/bench_browser.html' : req.url.split('?')[0];
  const filePath = path.join(buildDir, path.basename(reqPath));
  if (!fs.existsSync(filePath)) {
    res.writeHead(404);
    res.end('Not found');
    return;
  }
  const ext = path.extname(filePath);
  res.writeHead(200, { 'Content-Type': mimeTypes[ext] || 'application/octet-stream' });
  fs.createReadStream(filePath).pipe(res);
});

await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
const { port } = server.address();
const url = `http://127.0.0.1:${port}/`;

const chrome = spawn('/usr/bin/google-chrome', [
  '--headless=new',
  '--no-sandbox',
  '--disable-gpu',
  '--disable-dev-shm-usage',
  url,
], { stdio: ['ignore', 'pipe', 'pipe'] });

let stderr = '';
chrome.stderr.on('data', (d) => { stderr += d.toString(); });

const timeout = setTimeout(() => {
  console.error('Timed out waiting for headless Chrome benchmark report.');
  console.error(stderr);
  chrome.kill('SIGKILL');
  server.close();
  process.exit(1);
}, 120000);

const report = await reportPromise;
clearTimeout(timeout);
chrome.kill('SIGKILL');
server.close();

if (!report.ok) {
  console.error('Benchmark failed:', report.error);
  process.exit(1);
}

console.log('\n=== Headless Chrome BROWSER Backend Benchmark (Median ms) ===');
console.log('| Metric | ' + report.sizes.map((s) => s.label).join(' | ') + ' |');
console.log('|---|' + report.sizes.map(() => '---:').join('|') + '|');

const rows = [
  ['attach + delete', (s) => `${s.attachMs.toFixed(3)} ms`],
  ['Warm CSS (lxq / native)', (s) => `${s.cssLxqMs.toFixed(3)} / ${s.cssNativeMs.toFixed(3)} ms`],
  ['Warm XPath elem (lxq / native)', (s) => `${s.xpLxqMs.toFixed(3)} / ${s.xpNativeMs.toFixed(3)} ms`],
  ['Warm XPath text (lxq / native)', (s) => `${s.xpTextLxqMs.toFixed(3)} / ${s.xpTextNativeMs.toFixed(3)} ms`],
  ['Warm multi-field extract (lxq / native)', (s) => `${s.extractLxqMs.toFixed(3)} / ${s.extractNativeMs.toFixed(3)} ms`],
  ['charData mut + syncIfStale + CSS', (s) => `${s.mutCharMs.toFixed(3)} ms`],
  ['attr mut + syncIfStale + CSS', (s) => `${s.mutAttrMs.toFixed(3)} ms`],
];

for (const [name, fmt] of rows) {
  console.log(`| ${name} | ` + report.sizes.map((s) => fmt(s)).join(' | ') + ' |');
}
console.log('\nRaw JSON:', JSON.stringify(report));
