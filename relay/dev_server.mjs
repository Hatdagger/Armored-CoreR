// Runs the relay on this PC with the storage in memory, for testing:
//   node relay/dev_server.mjs 8787
// then point the game at it: ACR_RELAY=http://127.0.0.1:8787
// ADMIN_KEY=<16+ characters> in the environment opens the owner's list
// (GET /v1/builds?latest=100), as the secret does on Cloudflare.
// Each request's "internet address" is the caller's, or the X-Real-IP header
// if set (tests use that to pretend to be different homes).
import http from 'node:http';
import worker from './worker.js';
import { localD1 } from './d1_local.mjs';

const env = { DB: localD1(), ADMIN_KEY: process.env.ADMIN_KEY || '' };
const port = Number(process.argv[2] || 8787);
http.createServer(async (req, res) => {
  const chunks = [];
  for await (const c of req) chunks.push(c);
  const headers = new Headers();
  for (const [k, v] of Object.entries(req.headers)) headers.set(k, Array.isArray(v) ? v.join(',') : v);
  if (!headers.has('x-real-ip')) headers.set('x-real-ip', (req.socket.remoteAddress || '').replace(/^::ffff:/, ''));
  const body = chunks.length && req.method !== 'GET' && req.method !== 'HEAD' ? Buffer.concat(chunks) : undefined;
  const r = await worker.fetch(new Request('http://relay' + req.url, { method: req.method, headers, body }), env);
  if (process.env.RELAY_LOG) console.log(req.method, req.url, r.status);
  res.writeHead(r.status, Object.fromEntries(r.headers));
  res.end(Buffer.from(await r.arrayBuffer()));
}).listen(port, '127.0.0.1', () => console.log(`relay on http://127.0.0.1:${port}`));
