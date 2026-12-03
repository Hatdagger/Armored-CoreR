// Checks the relay's rules with the storage in memory: node relay/test.mjs
import worker from './worker.js';
import { localD1 } from './d1_local.mjs';
import assert from 'node:assert/strict';

const env = { DB: localD1(), ADMIN_KEY: 'owner-secret-1234567890' };
async function call(method, path, { body, key, ip = '1.1.1.1' } = {}) {
  const headers = { 'x-real-ip': ip };
  if (key) headers['x-acr-key'] = key;
  const r = await worker.fetch(new Request('http://relay' + path, { method, headers, body }), env);
  return { status: r.status, text: await r.text() };
}
const kv = (t) => Object.fromEntries(t.trim().split('\n').filter(Boolean).map((l) => [l.split('=')[0], l.slice(l.indexOf('=') + 1)]));
const rows = (t) => t.split('\n').filter(Boolean).map((l) => l.split('\t'));
let checks = 0;
const ok = (c, m) => { assert.ok(c, m); checks++; };

// A host lists a lobby.
const host = { addr: '81.2.3.4:7777', lan: '192.168.1.20:7777', name: 'Fudebaka!!', pilot: 'Hatdagger', mode: 0, stage: 27, build: 412, data: '1a2b3c4d' };
const body = Object.entries(host).map(([k, v]) => `${k}=${v}`).join('\n');
let r = await call('POST', '/v1/lobbies', { body, ip: '81.2.3.4' });
ok(r.status === 200, 'create lobby');
const { id, key } = kv(r.text);
ok(/^[0-9a-f]{8}$/.test(id) && key.length === 48, 'id and key');

// Someone else sees it, with the internet address; the host's own home sees the LAN one.
r = await call('GET', '/v1/lobbies', { ip: '5.6.7.8' });
let list = rows(r.text);
ok(list.length === 1 && list[0][0] === id, 'listed');
ok(list[0][1] === 'FUDEBAKA' && list[0][2] === 'HATDAGGER', 'names cleaned for the HUD');
ok(list[0][3] === '0' && list[0][4] === '27' && list[0][5] === '412' && list[0][6] === '1a2b3c4d', 'mode stage build data');
ok(list[0][7] === '81.2.3.4:7777', 'internet address for others');
r = await call('GET', '/v1/lobbies', { ip: '81.2.3.4' });
ok(rows(r.text)[0][7] === '192.168.1.20:7777', 'LAN address for the same home');

// Bad input refused.
ok((await call('POST', '/v1/lobbies', { body: 'addr=999.1.1.1:7777\nmode=0\nstage=0\nbuild=0' })).status === 400, 'bad address');
ok((await call('POST', '/v1/lobbies', { body: 'addr=1.1.1.1:7777\nmode=x' })).status === 400, 'bad fields');

// Joining tells the host; only the key reads the joins.
r = await call('POST', `/v1/lobbies/${id}/join`, { body: 'addr=5.6.7.8:50000\npilot=Bob', ip: '5.6.7.8' });
ok(r.status === 200 && kv(r.text).addr === '81.2.3.4:7777', 'join answers the host address');
ok((await call('GET', `/v1/lobbies/${id}/joins`)).status === 403, 'joins need the key');
ok((await call('GET', `/v1/lobbies/${id}/joins`, { key: 'nope' })).status === 403, 'wrong key');
r = await call('GET', `/v1/lobbies/${id}/joins`, { key });
ok(rows(r.text)[0][0] === '5.6.7.8:50000' && rows(r.text)[0][1] === 'BOB', 'host reads the joiner');
ok((await call('POST', `/v1/lobbies/${id}/join`, { body: 'addr=nonsense' })).status === 400, 'join needs an address');

// Beats keep it alive; delete closes it.
ok((await call('POST', `/v1/lobbies/${id}/beat`, { key })).status === 200, 'beat');
ok((await call('POST', `/v1/lobbies/${id}/beat`, { key: 'x' })).status === 403, 'beat needs the key');
ok((await call('DELETE', `/v1/lobbies/${id}`, { key: 'x' })).status === 403, 'delete needs the key');
ok((await call('DELETE', `/v1/lobbies/${id}`, { key })).status === 200, 'delete');
ok(rows((await call('GET', '/v1/lobbies')).text).length === 0, 'gone from the list');
ok((await call('POST', `/v1/lobbies/${id}/join`, { body: 'addr=5.6.7.8:1' })).status === 404, 'joining a closed lobby');
ok((await call('POST', `/v1/lobbies/${id}/beat`, { key })).status === 404, 'beat after close');

// A lobby without beats drops off the list after 45 s.
const realNow = Date.now;
r = await call('POST', '/v1/lobbies', { body, ip: '9.9.9.9' });
const old = kv(r.text);
Date.now = () => realNow() + 46000;
ok(rows((await call('GET', '/v1/lobbies')).text).length === 0, 'stale lobby not listed');
ok((await call('POST', `/v1/lobbies/${old.id}/join`, { body: 'addr=5.6.7.8:1' })).status === 404, 'stale lobby not joinable');
Date.now = realNow;

// One PC keeps at most 3 lobbies.
for (let i = 0; i < 5; i++) await call('POST', '/v1/lobbies', { body, ip: '7.7.7.7' });
ok(rows((await call('GET', '/v1/lobbies')).text).length === 4, 'at most 3 per PC (+1 other)');

// Builds.
r = await call('POST', '/v1/builds', { body: 'ACRBUILD 1\nname=TEST\nparts=1,2,3' });
ok(r.status === 200, 'upload a build');
const code = kv(r.text).code;
ok(/^[A-HJ-NP-Z2-9]{4}-[A-HJ-NP-Z2-9]{4}$/.test(code), 'build code');
r = await call('GET', '/v1/builds/' + code.toLowerCase().replace('-', ''));
ok(r.status === 200 && r.text.startsWith('ACRBUILD 1'), 'download, any case, dash optional');
ok((await call('GET', '/v1/builds/AAAA-AAAA')).status === 404, 'unknown code');
ok((await call('POST', '/v1/builds', { body: 'hello' })).status === 400, 'not a build');
ok((await call('POST', '/v1/builds', { body: 'ACRBUILD' + 'x'.repeat(5000) })).status === 413, 'too big');

// Re-uploads: same player + same build id replaces (same code); another player or build doesn't.
const share = (player, id, name) => `ACRBUILD 1\nplayer     = "${player}"\n\n[build]\nid         = ${id}\nac_name    = "${name}"\nparts      = [0]\n`;
r = await call('POST', '/v1/builds', { body: share('0123456789abcdef', 42, 'FIRST') });
const c1 = kv(r.text).code;
r = await call('POST', '/v1/builds', { body: share('0123456789abcdef', 42, 'SECOND'), ip: '2.2.2.2' });
ok(kv(r.text).code === c1 && kv(r.text).replaced === '1', 'same player + build: replaced, same code');
ok((await call('GET', '/v1/builds/' + c1)).text.includes('SECOND'), 'the newer copy is served');
r = await call('POST', '/v1/builds', { body: share('fedcba9876543210', 42, 'OTHER PLAYER') });
ok(kv(r.text).code !== c1 && !kv(r.text).replaced, 'another player: a new entry');
r = await call('POST', '/v1/builds', { body: share('0123456789abcdef', 43, 'OTHER BUILD') });
ok(kv(r.text).code !== c1, 'another build: a new entry');
// The owner's list: newest first, one entry per player + build.
ok((await call('GET', '/v1/builds?latest=10')).status === 403, 'list needs the admin key');
r = await worker.fetch(new Request('http://relay/v1/builds?latest=10', { headers: { 'x-acr-admin': 'owner-secret-1234567890' } }), env);
const entries = (await r.text()).split('%%\n');
ok(r.status === 200 && entries[0].includes('OTHER BUILD') && entries[1].includes('OTHER PLAYER') && entries[2].includes('SECOND'), 'newest first');
ok(entries.filter((e) => e.includes('FIRST')).length === 0, 'the replaced copy is gone');

console.log(`relay: all ${checks} checks pass`);
