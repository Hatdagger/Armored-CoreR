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


// ---- moderation (docs/MODERATION.md) ----
const ADMIN = 'owner-secret-1234567890';
async function adm(method, path, { body, ip = '3.3.3.3', key = ADMIN } = {}) {
  const r = await worker.fetch(new Request('http://relay/v1/admin/' + path, { method, headers: { 'x-acr-admin': key, 'x-real-ip': ip }, body }), env);
  return { status: r.status, j: await r.json() };
}
const named = (player, id, ac, pilot = 'PILOT') => `ACRBUILD 1\nplayer     = "${player}"\n\n[build]\nid         = ${id}\nac_name    = "${ac}"\npilot_name = "${pilot}"\nemblem     = ""\nparts      = [0, -1, 0]\n`;
const listCodes = async () => (await call('GET', '/v1/community')).text.split('%%\n').filter(Boolean)
  .map((e) => kv(e.split('\n').filter((l) => !l.startsWith('#'))[0]).code);

// The admin page and the owner routes.
r = await worker.fetch(new Request('http://relay/admin'), env);
const page = await r.text();
ok(r.status === 200 && page.includes('COMMUNITY BUILDS') && !page.includes(ADMIN), 'admin page served, no key in it');
ok((await adm('GET', 'check', { key: 'wrong-key-wrong-key' })).status === 403, 'admin needs the key');
ok((await adm('GET', 'check')).j.ok === 1, 'admin key works');
for (let i = 0; i < 20; i++) await adm('GET', 'check', { key: 'guess' + i, ip: '66.6.6.6' });
ok((await adm('GET', 'check', { ip: '66.6.6.6' })).status === 429, 'too many wrong keys: the home waits');

// The word filter: uploads refused, look-alikes caught, innocent words left alone.
ok((await call('POST', '/v1/builds', { body: named('1111111111111111', 1, 'FUCK YOU') })).status === 403, 'filter: refused');
r = await call('POST', '/v1/builds', { body: named('1111111111111111', 1, 'B1TCH') });
ok(r.status === 403 && r.text.includes('name not allowed'), 'filter: look-alike digits');
ok((await call('POST', '/v1/builds', { body: named('1111111111111111', 1, 'OK', 'F U C K') })).status === 403, 'filter: spaced letters, pilot name');
ok((await call('POST', '/v1/builds', { body: named('1111111111111111', 1, 'COCKPIT ASSAULT') })).status === 200, 'filter: COCKPIT is fine');
ok((await adm('POST', 'test-name', { body: 'NIIIGGER' })).j.hit !== '', 'filter: repeated letters');
ok((await adm('POST', 'test-name', { body: 'SCORPION MK-3' })).j.hit === '', 'filter: normal name passes');

// The public list: no player lines; the update list is the same.
const pub = (await call('GET', '/v1/community')).text;
ok(pub.includes('COCKPIT ASSAULT') && !/player\s*=/.test(pub), 'community list: public, no player ids');
r = await worker.fetch(new Request('http://relay/v1/builds?latest=100', { headers: { 'x-acr-admin': ADMIN } }), env);
ok((await r.text()).includes('code='), 'owner list still works for the update build');

// Reports: one vote per home; 3 homes take it down.
r = await call('POST', '/v1/builds', { body: named('2222222222222222', 7, 'RUDE THING') });
const rude = kv(r.text).code;
ok((await listCodes()).includes(rude), 'new build listed');
ok((await call('POST', `/v1/builds/${rude}/report`, { body: 'why=offensive', ip: '10.0.0.1' })).status === 200, 'report');
await call('POST', `/v1/builds/${rude}/report`, { body: 'why=again', ip: '10.0.0.1' });
await call('POST', `/v1/builds/${rude}/report`, { ip: '10.0.0.2' });
ok((await listCodes()).includes(rude), 'two homes (one twice): still listed');
let a = (await adm('GET', 'builds?view=reported')).j;
ok(a.rows[0].code === rude && a.rows[0].reports === 2, 'admin sees 2 reports');
await call('POST', `/v1/builds/${rude}/report`, { ip: '10.0.0.3' });
ok(!(await listCodes()).includes(rude), 'third home: taken down');
ok((await call('GET', '/v1/builds/' + rude)).status === 404, 'taken down: share code stops working');
ok((await call('POST', `/v1/builds/${rude}/report`, { ip: '10.0.0.4' })).status === 404, 'no reports on a taken-down build');
a = (await adm('GET', 'builds/' + rude)).j;
ok(a.hidden === 1 && a.why === 'reports' && a.report_list.length === 3, 'admin details: reports and reasons');
// IT'S FINE: back, and the old reports don't count any more.
ok((await adm('POST', `builds/${rude}/show`)).j.ok === 1, 'put back');
ok((await listCodes()).includes(rude), 'back in the list');
await call('POST', `/v1/builds/${rude}/report`, { ip: '10.0.0.5' });
ok((await listCodes()).includes(rude), 'cleared reports no longer count');

// Take down / put back / delete by the owner.
await adm('POST', `builds/${rude}/hide`);
ok(!(await listCodes()).includes(rude) && (await adm('GET', 'builds?view=hidden')).j.rows.some((b) => b.code === rude && b.why === 'owner'), 'owner takes down');
r = await call('POST', '/v1/builds', { body: named('2222222222222222', 7, 'RUDE THING 2') });
ok(kv(r.text).code === rude && !(await listCodes()).includes(rude), 're-upload of a taken-down build stays down');
await adm('POST', `builds/${rude}/delete`);
ok((await call('GET', '/v1/builds/' + rude)).status === 404 && (await adm('GET', 'builds/' + rude)).status === 404, 'deleted');

// Bans: all that player's builds go, their save and home can't upload.
const b1 = kv((await call('POST', '/v1/builds', { body: named('3333333333333333', 1, 'TROLL A'), ip: '20.0.0.1' })).text).code;
const b2 = kv((await call('POST', '/v1/builds', { body: named('3333333333333333', 2, 'TROLL B'), ip: '20.0.0.9' })).text).code;
ok((await adm('POST', `builds/${b1}/ban`)).j.ok === 1, 'ban');
const after = await listCodes();
ok(!after.includes(b1) && !after.includes(b2), 'ban takes down all their builds');
ok((await call('POST', '/v1/builds', { body: named('3333333333333333', 3, 'TROLL C'), ip: '20.0.0.50' })).status === 403, 'banned save refused');
r = await call('POST', '/v1/builds', { body: named('4444444444444444', 1, 'NEW SAVE'), ip: '20.0.0.1' });
ok(r.status === 403 && r.text.includes('uploads blocked'), 'banned home refused (new save)');
ok((await call('POST', '/v1/builds', { body: named('5555555555555555', 1, 'NEIGHBOUR'), ip: '20.0.0.2' })).status === 200, 'other homes fine');
const bans = (await adm('GET', 'bans')).j.rows;
ok(bans.length === 1 && bans[0].ac === 'TROLL A', 'ban listed');
await adm('POST', `bans/${bans[0].id}/lift`);
ok((await listCodes()).includes(b2) && (await call('POST', '/v1/builds', { body: named('3333333333333333', 4, 'BACK'), ip: '20.0.0.1' })).status === 200, 'lifted: builds back, uploads again');

// Settings: approval, report limit, own words (also leave out builds already up).
ok((await adm('POST', 'settings', { body: JSON.stringify({ report_limit: 0 }) })).status === 400, 'report limit checked');
await adm('POST', 'settings', { body: JSON.stringify({ approval: 1, report_limit: 1, words: 'troll\nzzz*' }) });
let s2 = (await adm('GET', 'settings')).j;
ok(s2.approval === 1 && s2.report_limit === 1 && s2.words.startsWith('troll'), 'settings saved');
ok(!(await listCodes()).includes(b2), 'new word: a build already up leaves the list');
ok((await adm('GET', 'builds?view=filtered')).j.rows.some((b) => b.code === b2 && b.filtered === 'troll'), 'shown as FILTERED');
ok((await call('POST', '/v1/builds', { body: named('1111111111111111', 1, 'FUCK') })).status === 200, 'own list replaces the starter list');
const fresh = kv((await call('POST', '/v1/builds', { body: named('6666666666666666', 1, 'FRESH'), ip: '30.0.0.1' })).text).code;
ok(!(await listCodes()).includes(fresh) && (await adm('GET', 'builds?view=waiting')).j.rows.some((b) => b.code === fresh), 'approval on: new upload waits');
ok((await listCodes()).length > 0, 'approval on: builds already up stay');
await adm('POST', `builds/${fresh}/approve`);
ok((await listCodes())[0] === fresh, 'approved: in the list');
// (a report in the same millisecond as the approval counts as older: wait a moment, or this check flips at random)
await new Promise((res) => setTimeout(res, 5));
await call('POST', `/v1/builds/${fresh}/report`, { ip: '40.0.0.1' });
ok(!(await listCodes()).includes(fresh), 'report limit 1: one report takes it down');
const stats = (await adm('GET', 'stats')).j;
ok(stats.total > 0 && stats.hidden >= 1 && stats.filtered >= 1 && typeof stats.arena === 'number', 'stats');

// Rankings (docs/RANKINGS.md): the ACR Ranker uploads ranks; the list starts with them.
const inList = await listCodes();
ok((await call('GET', '/v1/community')).text.indexOf('#rank') < 0, 'no ranks yet: no rank lines');
ok((await adm('POST', 'ranks', { body: 'x', key: 'wrong-key-wrong-key' })).status === 403, 'ranks need the admin key');
const up = `# ACR Ranker\n${inList[0]} 1 5 0 1\n${inList[1].toLowerCase()} 2 3 2 1\nZZZZ-ZZZZ 3 0 6 0\nnonsense line\n`;
const rj = (await adm('POST', 'ranks', { body: up })).j;
ok(rj.ok === 1 && rj.count === 3, 'ranks stored (bad lines skipped)');
const withRanks = (await call('GET', '/v1/community')).text;
ok(withRanks.startsWith('#ranked '), 'list starts with the ranking time');
ok(withRanks.includes(`#rank ${inList[0]} 1 5 0 1\n`) && withRanks.includes(`#rank ${inList[1]} 2 3 2 1\n`), 'ranks of builds in the list');
ok(!withRanks.includes('ZZZZ-ZZZZ'), 'builds not in the list: no rank line');
ok((await listCodes()).join() === inList.join(), 'the builds are unchanged');
ok((await adm('GET', 'ranks')).j.ranks.length === 3, 'owner reads the ranks back');
await adm('POST', 'ranks', { body: '' });
ok(!(await call('GET', '/v1/community')).text.includes('#rank'), 'an empty upload clears them');


// Renaming by the owner: the list and the code get the new names; a re-upload keeps them.
const rn = kv((await call('POST', '/v1/builds', { body: named('7777777777777777', 9, 'SOMETHING RUDE', 'NAUGHTY'), ip: '50.0.0.1' })).text).code;
await adm('POST', `builds/${rn}/approve`);
ok((await adm('POST', `builds/${rn}/rename`, { body: JSON.stringify({ ac: '', pilot: 'x' }) })).status === 400, 'rename: empty refused');
r = await adm('POST', `builds/${rn}/rename`, { body: JSON.stringify({ ac: 'nice "name"<b>', pilot: 'pilot two' }) });
ok(r.j.ok === 1 && r.j.ac === 'NICE NAMEB' && r.j.pilot === 'PILOT TWO', 'rename: cleaned for the HUD');
let got = (await call('GET', '/v1/builds/' + rn)).text;
ok(got.includes('ac_name    = "NICE NAMEB"') && got.includes('pilot_name = "PILOT TWO"') && !got.includes('RUDE'), 'renamed file served');
ok((await call('GET', '/v1/community')).text.includes('NICE NAMEB'), 'renamed in the list');
a = (await adm('GET', 'builds/' + rn)).j;
ok(a.renamed && a.renamed.was_ac === 'SOMETHING RUDE' && a.renamed.was_pilot === 'NAUGHTY', 'admin sees the old names');
await adm('POST', `builds/${rn}/rename`, { body: JSON.stringify({ ac: 'THIRD', pilot: 'THIRD' }) });
ok((await adm('GET', 'builds/' + rn)).j.renamed.was_ac === 'SOMETHING RUDE', 'second rename keeps the original');
r = await call('POST', '/v1/builds', { body: named('7777777777777777', 9, 'RUDE AGAIN', 'NAUGHTY'), ip: '50.0.0.1' });
got = (await call('GET', '/v1/builds/' + rn)).text;
ok(kv(r.text).code === rn && got.includes('"THIRD"') && !got.includes('RUDE AGAIN'), "player's re-upload keeps the owner's names");

console.log(`relay: all ${checks} checks pass`);
