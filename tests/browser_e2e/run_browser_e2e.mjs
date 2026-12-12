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

  const reqPath = req.url === '/' ? '/index.html' : req.url.split('?')[0];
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
  '--virtual-time-budget=10000',
  url,
], { stdio: ['ignore', 'pipe', 'pipe'] });

let stderr = '';
chrome.stderr.on('data', (d) => { stderr += d.toString(); });

const timeout = setTimeout(() => {
  console.error('Timed out waiting for headless Chrome report.');
  console.error(stderr);
  chrome.kill('SIGKILL');
  server.close();
  process.exit(1);
}, 30000);

const report = await reportPromise;
clearTimeout(timeout);
chrome.kill('SIGKILL');
server.close();

console.log('Browser E2E Report:', JSON.stringify(report, null, 2));
if (!report.ok) {
  process.exit(1);
}
