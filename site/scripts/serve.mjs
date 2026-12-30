// A small server for looking at dist/ and for the browser tests: node scripts/serve.mjs dist 4173
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { extname, join, normalize, resolve } from 'node:path';

const [dir = 'dist', port = '4173'] = process.argv.slice(2);
const root = resolve(dir);
const types = {
  '.html': 'text/html; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.wasm': 'application/wasm',
  '.svg': 'image/svg+xml',
  '.png': 'image/png',
  '.woff2': 'font/woff2',
  '.txt': 'text/plain; charset=utf-8',
};

createServer(async (request, response) => {
  const path = normalize(decodeURIComponent(new URL(request.url, 'http://localhost').pathname));
  const file = join(root, path.endsWith('/') ? path + 'index.html' : path);
  const send = (status, body, type) => response.writeHead(status, { 'content-type': type }).end(body);
  try {
    send(200, await readFile(file), types[extname(file)] ?? 'application/octet-stream');
  } catch {
    send(404, await readFile(join(root, '404.html')).catch(() => 'Not found'), types['.html']);
  }
}).listen(Number(port), '127.0.0.1', () => console.log(`http://127.0.0.1:${port}`));
