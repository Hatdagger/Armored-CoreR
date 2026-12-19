// Checks the relay's rules with the storage in memory: node relay/test.mjs
import worker, { _TRAIT_RULES, _PHRASES, _emblemWireOk, _emblemCheck } from './worker.js';
import { localD1 } from './d1_local.mjs';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

const env = { DB: localD1(), ADMIN_KEY: 'owner-secret-1234567890' };
// Until the AI pilot section below, shared builds stand for the ones shared
// before step 4 of AI pilot training (kind NULL), which stay in the
// Community Arena: the moderation checks are about those (and entries).
let legacyUploads = true;
async function call(method, path, { body, key, ip = '1.1.1.1' } = {}) {
  const headers = { 'x-real-ip': ip };
  if (key) headers['x-acr-key'] = key;
  const r = await worker.fetch(new Request('http://relay' + path, { method, headers, body }), env);
  const out = { status: r.status, text: await r.text() };
  if (legacyUploads && method === 'POST' && path === '/v1/builds') await env.DB.prepare("UPDATE builds SET kind = NULL WHERE kind = 'share'").run();
  return out;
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

// Lobby names go through the word filter (they are shown to everyone).
r = await call('POST', '/v1/lobbies', { body: 'addr=9.9.9.9:7777\nname=F U C K\npilot=NICE\nmode=0\nstage=1\nbuild=1', ip: '9.9.9.9' });
{
  const mine = rows((await call('GET', '/v1/lobbies')).text).find((l) => l[0] === kv(r.text).id);
  ok(mine && mine[1] === 'AC' && mine[2] === 'NICE', 'a rude lobby name is replaced, a fine pilot name kept');
  await call('DELETE', '/v1/lobbies/' + kv(r.text).id, { key: kv(r.text).key });
}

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
ok(!(await call('GET', '/v1/builds/' + c1)).text.includes('0123456789abcdef'), 'a download never carries the uploader\'s player id');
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
// Live rankings (2026-12-16): the ranker's fights as BOUT lines; newest first, a pair once, builds in the list only.
let bj = (await adm('POST', 'ranks', { body: `${inList[0]} 1 1 0 0\n${inList[1]} 2 0 1 0\nBOUT ${inList[0]} ${inList[1]} 3 1 0\nBOUT ${inList[0]} ZZZZ-ZZZZ 3 0 0\nBOUT bad\n` })).j;
ok(bj.ok === 1 && bj.bouts === 2, 'bouts stored (bad lines skipped)');
let bl = (await call('GET', '/v1/community')).text;
ok(bl.includes(`#bout ${inList[0]} ${inList[1]} 3 1 0\n`) && !bl.includes('ZZZZ-ZZZZ'), 'bout lines for builds in the list');
ok(bl.indexOf('#bout') > bl.indexOf('#rank ') && bl.indexOf('#bout') < bl.indexOf('code='), 'bouts after the ranks, before the builds');
bj = (await adm('POST', 'ranks', { body: `${inList[0]} 2 1 1 0\n${inList[1]} 1 1 1 0\nBOUT ${inList[1]} ${inList[0]} 3 2 0\n` })).j;
bl = (await call('GET', '/v1/community')).text;
ok(bl.includes(`#bout ${inList[1]} ${inList[0]} 3 2 0\n`) && !bl.includes(`#bout ${inList[0]} ${inList[1]} 3 1 0`), 'a pair fought again: its newest fight only');
await adm('POST', 'ranks', { body: `${inList[0]} 1 1 1 0\n` });
ok((await call('GET', '/v1/community')).text.includes('#bout '), 'an upload with no fights keeps the bouts');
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

// ---- Community Arena entries (AI pilot training, docs/AI-PILOT.md) ----
// The fixture is what the game writes (tests/test_gen1_community.c checks it).
const entryText = readFileSync(new URL('./fixtures/arena-entry.txt', import.meta.url), 'utf8').replace(/\r\n/g, '\n');
await adm('POST', 'settings', { body: JSON.stringify({ approval: 0, report_limit: 3, words: (await adm('GET', 'settings')).j.default_words }) });
const withPlayer = (t, pl) => t.replace(/^player\s*=.*$/m, `player     = "${pl}"`);
const setNum = (t, k, v) => t.replace(new RegExp('^' + k + ' = -?\\d+$', 'm'), `${k} = ${v}`);
let ipN = 0;
const arena = (t) => call('POST', '/v1/arena', { body: t, ip: `60.0.${(ipN >> 8) & 255}.${ipN++ & 255}` });
// A player with older shared builds in the arena (shared before step 4)...
const oldShare = kv((await call('POST', '/v1/builds', { body: named('abcdefabcdefabcd', 501, 'OLD SHARED'), ip: '61.0.0.1' })).text).code;
ok((await listCodes()).includes(oldShare), 'shared build in the arena');
legacyUploads = false;   // from here on, uploads are as the relay makes them now
// Step 4: a build shared now never goes in the arena; its code imports.
r = await call('POST', '/v1/builds', { body: named('1212121212121212', 77, 'SHARED NOW'), ip: '61.0.0.9' });
const nowShare = kv(r.text).code;
ok(r.status === 200 && !(await listCodes()).includes(nowShare), 'a build shared now: not in the arena');
ok((await call('GET', '/v1/builds/' + nowShare)).status === 200, '... but its code imports');
ok((await adm('GET', 'builds/' + nowShare)).j.status === 'shared', 'the owner page shows it as CODE ONLY');
// An older shared build uploaded again leaves the arena (same code, still importable).
const oldTwo = kv((await (async () => { legacyUploads = true; const x = await call('POST', '/v1/builds', { body: named('3434343434343434', 5, 'OLD TWO'), ip: '61.0.0.10' }); legacyUploads = false; return x; })()).text).code;
ok((await listCodes()).includes(oldTwo), 'an older shared build: in the arena');
r = await call('POST', '/v1/builds', { body: named('3434343434343434', 5, 'OLD TWO B'), ip: '61.0.0.10' });
ok(kv(r.text).code === oldTwo && kv(r.text).replaced === '1' && !(await listCodes()).includes(oldTwo), 're-uploaded now: leaves the arena, same code');
ok((await call('GET', '/v1/builds/' + oldTwo)).text.includes('OLD TWO B'), '... and imports the new version');
// ...submits an AI pilot entry.
const ae = withPlayer(entryText, 'abcdefabcdefabcd');
r = await arena(ae);
ok(r.status === 200 && /^[A-HJ-NP-Z2-9]{4}-[A-HJ-NP-Z2-9]{4}$/.test(kv(r.text).code) && !kv(r.text).replaced, 'arena entry: new code');
const ac1 = kv(r.text).code;
let lc = await listCodes();
ok(lc.includes(ac1) && !lc.includes(oldShare), "the player's entry stands for them: their shared build leaves the arena");
ok((await call('GET', '/v1/builds/' + oldShare)).status === 200, '... but its share code still imports');
ok((await call('GET', '/v1/builds/' + ac1)).status === 404, 'an AI pilot entry has no share code');
let pubList = (await call('GET', '/v1/community')).text;
const myEntry = pubList.split('%%\n').find((e) => e.includes('code=' + ac1));
ok(myEntry && myEntry.includes('ACRARENA 1') && myEntry.includes('[pilot]') && myEntry.includes('ACRBUILD 1') && !/player\s*=/.test(myEntry), 'listed whole, no player id');
// One per player: a new entry replaces it (same code), even with another build.
r = await arena(setNum(setNum(ae, 'fights', 14), 'id        ', 777).replace('dist = 3300', 'dist = 3500'));
ok(kv(r.text).code === ac1 && kv(r.text).replaced === '1', 'one per player: replaced, same code');
pubList = (await call('GET', '/v1/community')).text;
ok(pubList.includes('fights = 14') && pubList.includes('dist = 3500') && !pubList.includes('fights = 12'), 'the new entry is served');
ok((await listCodes()).filter((c) => c === ac1).length === 1, 'listed once');
// Live rankings: which builds in the arena are a player's (their entry only, once they have one).
const mineOf = async (pl) => (await call('POST', '/v1/arena/mine', { body: `player=${pl}\n` })).text;
ok((await mineOf('abcdefabcdefabcd')) === `code=${ac1}\n`, "mine: the player's entry");
ok((await mineOf('3434343434343434')) === '', 'mine: a build that left the arena is not listed');
ok((await mineOf('5555555555555555')).startsWith('code='), 'mine: an older shared build still in the arena');
ok((await call('POST', '/v1/arena/mine', { body: 'player=xyz\n' })).status === 400, 'mine: a bad player id');
// Another player: their own entry. A player's shared upload doesn't replace their entry.
r = await arena(withPlayer(entryText, '9999aaaa9999aaaa'));
ok(r.status === 200 && kv(r.text).code !== ac1, 'another player: another entry');
r = await call('POST', '/v1/builds', { body: named('abcdefabcdefabcd', 42, 'SHARED LATER'), ip: '61.0.0.2' });
ok(r.status === 200 && kv(r.text).code !== ac1 && !(await listCodes()).includes(kv(r.text).code), 'a shared build after an entry: importable, not in the arena');
// Refusals.
r = await arena(setNum(ae, 'fights', 9));
ok(r.status === 403 && r.text.includes('not enough fights'), 'under 10 fights: refused');
ok((await arena(ae.replace(/^fights = .*\n/m, ''))).status === 400, 'no fight count: refused');
ok((await arena(ae.replace('ACRARENA 1', 'ACRARENA 2'))).status === 400, 'unknown entry format');
ok((await arena(ae.replace('pilot_format = 1', 'pilot_format = 2'))).status === 400, 'unknown pilot format');
ok((await arena(ae.replace('phrase_format = 1', 'phrase_format = 5'))).status === 400, 'unknown phrase format');
// The stages its pilot has fight data for (2026-12-05): optional, ids 0-99, each once, at most 32.
ok(ae.includes('stages = [27, 74]\n'), 'the fixture lists its stages');
ok((await arena(ae.replace(/^stages = .*\n/m, ''))).status === 200, 'no stages line (any stage): taken');
ok((await arena(ae.replace('stages = [27, 74]', 'stages = []'))).status === 200, 'an empty stages list: taken');
ok((await arena(ae.replace('stages = [27, 74]', 'stages = [27, 27]'))).status === 400, 'a stage twice: refused');
ok((await arena(ae.replace('stages = [27, 74]', 'stages = [27, 140]'))).status === 400, 'a stage id past 99: refused');
ok((await arena(ae.replace('stages = [27, 74]', 'stages = 27'))).status === 400, 'stages not a list: refused');
ok((await arena(ae.replace('stages = [27, 74]', 'stages = [' + Array.from({ length: 33 }, (_, i) => i).join(', ') + ']'))).status === 400, 'more than 32 stages: refused');
// The written profile (phrase_format 1): picks the pilot has earned, from the game's list.
const fmt0 = ae.replace('phrase_format = 1', 'phrase_format = 0');
ok((await arena(fmt0.replace('phrases = [7, 70]', 'phrases = []'))).status === 200, 'format 0 (from before the lists), no lines: taken');
ok((await arena(fmt0)).status === 400, 'format 0 with lines: refused');
const picks = (t, list) => t.replace('phrases = [7, 70]', `phrases = [${list}]`);
ok((await arena(ae)).status === 200, 'the game\'s own picks (long range, opens on the attack): taken');
ok((await arena(picks(ae, '7'))).status === 200, 'a style line alone: taken');
ok((await arena(picks(ae, '7, 73'))).status === 200, 'well-rounded: always allowed');
ok((await arena(picks(ae, ''))).status === 400, 'no lines at format 1: refused');
ok((await arena(picks(ae, '1, 70'))).status === 400, 'close range at 3300: refused');
ok((await arena(picks(ae, '7, 22'))).status === 400, 'quick reactions it hasn\'t (react_ms 220): refused');
ok((await arena(picks(ae, '70, 7'))).status === 400, 'a strength first: refused');
ok((await arena(picks(ae, '7, 70, 71'))).status === 400, 'a trait twice: refused');
ok((await arena(picks(ae, '7, 999'))).status === 400, 'a number not in the list: refused');
ok((await arena(picks(ae, '7, 70, 73, 74, 75'))).status === 400, 'five lines: refused');
ok((await arena(picks(setNum(setNum(ae, 'behind_push', 3000), 'band', 100), '9, 52, 55'))).status === 400, 'over 100 characters: refused');
// The blade: blade_on is the weapon_blade habit, and range is then dist_blade (2400 here).
const blader = setNum(ae, 'blade', 60).replace('weapon_hand = [', 'weapon_blade = [2, 0, 0, 60]   # part, distance, bias, fire\nweapon_hand = [');
ok((await arena(picks(blader, '13, 70'))).status === 200, 'blade specialist with a blade habit: taken');
ok((await arena(picks(setNum(ae, 'blade', 60), '13, 70'))).status === 400, '... without one: refused');
ok((await arena(picks(blader, '4, 19'))).status === 200, 'with a blade the range is dist_blade (mid range at 2400)');
ok((await arena(picks(blader, '7, 19'))).status === 400, '... so long range (dist 3300) is refused');
// The relay's phrase and trait tables are the game's (src/gen1/acr_gen1_profile.c).
const csrc = readFileSync(new URL('../src/gen1/acr_gen1_profile.c', import.meta.url), 'utf8');
const crules = [...csrc.matchAll(/RULE\((\d+), "(\w+)", (LE|GE|EQ), (-?\d+)\)/g)].map((m) => [+m[1], m[2], m[3], +m[4]]);
ok(crules.length === 26 && JSON.stringify(crules) === JSON.stringify(_TRAIT_RULES), "the relay's trait rules are the game's");
const cph = Object.fromEntries([...csrc.matchAll(/PH\((\d+), (\d+), (\d), "([^"]*)"\)/g)].map((m) => [m[1], [+m[2], +m[3], m[4].length]]));
ok(Object.keys(cph).length === 75 && JSON.stringify(cph) === JSON.stringify(_PHRASES), "the relay's phrase list is the game's")
ok((await arena(ae.replace(/^player.*\n/m, ''))).status === 400, 'no player id');
ok((await arena(ae.replace(/^react_ms = .*\n/m, ''))).status === 400, 'a pilot number missing');
ok((await arena(ae.replace('weapon_hand = [1, 2600, 12, 75]', 'weapon_hand = [1, 2600, 99, 75]'))).status === 400, 'weapon habit out of range');
ok((await arena(ae.slice(0, ae.indexOf('ACRBUILD')))).status === 400, 'no build');
ok((await arena('ACRARENA 1\n' + 'x'.repeat(9000))).status === 413, 'too big');
ok((await call('POST', '/v1/builds', { body: ae })).status === 400, 'an entry is not a shared build');
ok((await arena(ae.replace('PILOT AC', 'FUCK AC'))).status === 403, 'word filter on entries');
// Ghost pilots (2026-12-16): an entry's own emblem picture is kept apart, named in the list by its check.
{
  const pack = (side, colours, runs) => Uint8Array.from([0x45, 0x57, 1, side === 128 ? 1 : 0, 0, colours - 1,
    ...Array.from({ length: colours * 4 }, (_, i) => (i * 37) & 255), ...runs]);
  const runsOf = (n, idx) => { const o = []; for (let left = n; left > 0; left -= 128) o.push(Math.min(left, 128) - 1, idx); return o; };
  const good = pack(64, 2, [...runsOf(2048, 0), 130, 1, 0, 1, ...runsOf(2045, 1)]);
  ok(_emblemWireOk(good) && _emblemWireOk(good).side === 64, 'a whole 64 x 64 picture reads');
  ok(!_emblemWireOk(good.slice(0, -1)) && !_emblemWireOk(Uint8Array.from([...good, 0])), 'cut short or with bytes over: refused');
  ok(!_emblemWireOk(pack(64, 2, [...runsOf(4096, 2)])), 'an index past the palette: refused');
  ok(!_emblemWireOk(pack(64, 2, [...runsOf(4097, 0)])), 'more pixels than the picture: refused');
  ok(_emblemWireOk(pack(128, 1, runsOf(16384, 0))), 'a 128 x 128 picture reads');
  const b64 = Buffer.from(good).toString('base64');
  const chk = _emblemCheck(good).toString(16).padStart(8, '0');
  const withPic = (t, b) => t.replace('[pilot]\n', 'emblem_picture = "' + b + '"\n[pilot]\n');
  const ghost = withPlayer(entryText, '7777bbbb7777bbbb');
  r = await arena(withPic(ghost, b64));
  ok(r.status === 200, 'an entry with its emblem picture: taken');
  const gc = kv(r.text).code;
  let gl = (await call('GET', '/v1/community')).text.split('%%\n').find((e) => e.includes('code=' + gc));
  ok(gl && gl.includes('emblem_pic = "' + chk + '"\n[pilot]') && !gl.includes('emblem_picture') && !gl.includes(b64.slice(0, 20)),
    'listed with the picture\'s check, not the picture');
  r = await call('GET', '/v1/emblems/' + gc);
  ok(r.status === 200 && kv(r.text).emblem === b64, 'the picture by the entry\'s code');
  ok((await call('GET', '/v1/emblems/' + ac1)).status === 404, 'an entry without one: 404');
  ok((await arena(withPic(ghost, b64.slice(0, -4)))).status === 400, 'a cut picture: refused');
  ok((await arena(withPic(ghost, 'not*base64'))).status === 400, 'not base64: refused');
  ok((await arena(withPic(ghost, Buffer.from(new Uint8Array(30000)).toString('base64')))).status === 413, 'too big a picture: refused');
  ok((await arena(withPic(ghost, Buffer.from(new Uint8Array(25000)).toString('base64')))).status === 400, 'past 24 KB: refused');
  ok((await arena(ghost.replace('[pilot]\n', 'emblem_pic = "deadbeef"\n[pilot]\n'))).status === 200, 'a made-up check from a player: taken, but dropped');
  gl = (await call('GET', '/v1/community')).text.split('%%\n').find((e) => e.includes('code=' + gc));
  ok(gl && !gl.includes('emblem_pic') && (await call('GET', '/v1/emblems/' + gc)).status === 404, 'a new entry without a picture drops the old one');
  await arena(withPic(ghost, b64));
  ok((await call('GET', '/v1/emblems/' + gc)).status === 200, 'sent again: back');
  // The owner sees it and can remove the picture alone.
  let a = await adm('GET', 'builds/' + gc);
  ok(a.status === 200 && a.j.picture === b64, 'the admin page gets the picture');
  a = await adm('POST', 'builds/' + gc + '/nopicture');
  ok(a.status === 200 && (await call('GET', '/v1/emblems/' + gc)).status === 404, 'REMOVE PICTURE: gone');
  gl = (await call('GET', '/v1/community')).text.split('%%\n').find((e) => e.includes('code=' + gc));
  ok(gl && !gl.includes('emblem_pic'), '... and out of the list, the entry still in');
  await arena(withPic(ghost, b64));
  await adm('POST', 'builds/' + gc + '/hide');
  ok((await call('GET', '/v1/emblems/' + gc)).status === 404, 'a taken-down entry\'s picture: 404');
  await adm('POST', 'builds/' + gc + '/delete');
}
// Every pilot number's range is the game's (src/gen1/acr_gen1_pilot.c): one past each end refused, each end taken.
const cfields = [...readFileSync(new URL('../src/gen1/acr_gen1_pilot.c', import.meta.url), 'utf8')
  .matchAll(/F\((\w+), (-?\d+), (-?\d+)\)/g)].map((m) => [m[1], +m[2], +m[3]]);
ok(cfields.length === 59, "the game's 59 pilot numbers found");
let rangesOk = true;
for (const [k, lo, hi] of cfields) {
  const t = withPlayer(fmt0.replace('phrases = [7, 70]', 'phrases = []'), '5555bbbb5555bbbb');   // (no profile lines: they'd depend on the numbers)
  const s = async (v) => (await arena(setNum(t, k, v))).status;
  if (await s(lo - 1) !== 400 || await s(hi + 1) !== 400 || await s(lo) !== 200 || await s(hi) !== 200) { rangesOk = false; console.log('range differs:', k, lo, hi); }
}
ok(rangesOk, "the relay's pilot ranges are the game's");
// The owner's page: entries marked, rename / take down work as for builds.
a = (await adm('GET', 'builds/' + ac1)).j;
ok(a.kind === 'arena' && a.fights === 12, 'admin sees an AI PILOT entry and its fights (the profile checks above re-sent it with 12)');
r = await adm('POST', `builds/${ac1}/rename`, { body: JSON.stringify({ ac: 'CLEAN AC', pilot: 'CLEAN PILOT' }) });
ok(r.j.ok === 1 && (await call('GET', '/v1/community')).text.includes('CLEAN PILOT'), 'rename an entry');
r = await arena(ae);
ok(kv(r.text).code === ac1 && (await call('GET', '/v1/community')).text.includes('CLEAN PILOT'), "re-submit keeps the owner's names");
await adm('POST', `builds/${ac1}/hide`);
ok(!(await listCodes()).includes(ac1), 'owner takes an entry down');
r = await arena(ae);
ok(kv(r.text).code === ac1 && !(await listCodes()).includes(ac1), 'a re-submitted entry the owner took down stays down');
// The game's own reader still takes the list (shared builds and entries together).
ok((await call('GET', '/v1/community')).text.split('%%\n').every((e) => !e.trim() || e.includes('ACRBUILD 1')), 'every entry still carries its build for older games');

// Shared missions (docs/missions/SHARING.md): their own code, never a build, never in the arena.
const mis = (player, file, name) => `ACRMISSION 1\nplayer = "${player}"\nfile = "${file}"\n%%\nid = "x"\nname = "${name}"\nmap = 4\nplayer_spec = "not a player id"\n`;
r = await call('POST', '/v1/missions', { body: mis('abcdabcdabcdabcd', '1f2e', 'SAND RUN') });
ok(r.status === 200, 'upload a mission');
const mc = kv(r.text).code;
r = await call('GET', '/v1/missions/' + mc.toLowerCase());
ok(r.status === 200 && r.text.startsWith('ACRMISSION 1') && r.text.includes('name = "SAND RUN"'), 'download a mission');
ok(!r.text.includes('abcdabcdabcdabcd') && r.text.includes('player_spec'), "the player id is left out, the mission file isn't touched");
ok((await call('GET', '/v1/builds/' + mc)).status === 404, 'a mission is not a build');
ok(!(await call('GET', '/v1/community')).text.includes(mc), 'missions are not in the arena');
r = await call('POST', '/v1/missions', { body: mis('abcdabcdabcdabcd', '1f2e', 'SAND RUN 2') });
ok(kv(r.text).code === mc && kv(r.text).replaced === '1', 'same player + file: replaced, same code');
ok((await call('GET', '/v1/missions/' + mc)).text.includes('SAND RUN 2'), 'the newer mission is served');
r = await call('POST', '/v1/missions', { body: mis('abcdabcdabcdabcd', '9999', 'OTHER FILE') });
ok(kv(r.text).code !== mc, 'another file: a new code');
ok((await call('GET', '/v1/missions/' + c1)).status === 404, 'a build is not a mission');
ok((await call('POST', '/v1/missions', { body: 'ACRMISSION 1\nplayer = "abcdabcdabcdabcd"\nfile = "1"\nname = "X"\n' })).status === 400, 'no %% line');
ok((await call('POST', '/v1/missions', { body: 'ACRMISSION 1\n%%\nname = "X"\n' })).status === 400, 'no player');
ok((await call('POST', '/v1/missions', { body: mis('abcdabcdabcdabcd', '2', 'X') + '#'.repeat(33000) })).status === 413, 'mission too big');
ok((await call('POST', '/v1/missions', { body: mis('abcdabcdabcdabcd', '3', 'FUCK RUN') })).status === 403, 'word filter on missions');
ok((await call('POST', '/v1/missions/' + mc + '/report', { body: 'why=test\n' })).status === 200, 'report a mission');
a = (await adm('GET', 'builds/' + mc)).j;
ok(a.kind === 'mission' && a.ac === 'SAND RUN 2', 'the owner sees it as a mission, by name');
await adm('POST', `builds/${mc}/hide`);
ok((await call('GET', '/v1/missions/' + mc)).status === 404, 'owner takes a mission down');

// ---- the mission hub (2026-12-17): published missions to browse, rate and download in the game ----
const hubMis = (player, file, name, extra = '') => `ACRMISSION 1\nplayer = "${player}"\nfile = "${file}"\nlisted = 1\n%%\nname = "${name}"\nrequester = "Hub\tTester"\nmap = 2\nwin = "destroy targets"\n${extra}unit = ["2:1", 1, 0, 2, 3]\nunit = ["2:1", 1, 0, 2, 3]\npages = [\n  "Berserk MTs hold\\nthe plant.",\n  "page two",\n]\n`;
const hubRows = (t) => t.split('\n').filter((l) => l && !l.startsWith('#')).map((l) => l.split('\t'));
r = await call('POST', '/v1/missions', { body: hubMis('1111111111111111', 'a1', 'HUB ONE'), ip: '9.9.9.1' });
ok(r.status === 200 && kv(r.text).listed === '1', 'publish a mission to the hub');
const h1 = kv(r.text).code;
r = await call('POST', '/v1/missions', { body: hubMis('2222222222222222', 'a2', 'HUB TWO', 'kit_base = 4\n'), ip: '9.9.9.2' });
const h2 = kv(r.text).code;
await call('POST', '/v1/missions', { body: mis('3333333333333333', 'a3', 'CODE ONLY'), ip: '9.9.9.3' });
r = await call('GET', '/v1/missions');
let hub = hubRows(r.text);
ok(r.status === 200 && r.text.startsWith('#total 2\n#page 0\n'), 'only published missions are listed');
ok(hub[0][0] === h2 && hub[1][0] === h1, 'newest first');
ok(hub[1][1] === 'HUB ONE' && hub[1][2] === 'Hub Tester' && hub[1][3] === '2' && hub[1][4] === '0' && hub[0][4] === '1', 'name, requester (tabs cleaned), map, own map');
ok(hub[1][9] === '2' && hub[1][10] === 'destroy targets' && hub[1][11] === 'Berserk MTs hold the plant.', 'units, win, the first briefing page');
ok(hub.every((row) => row.length === 12), 'twelve fields a row');
const vote = (code, player, stars, ip = '9.9.8.1') => call('POST', `/v1/missions/${code}/rate`, { body: `player=${player}\nstars=${stars}\n`, ip });
r = await vote(h1, 'aaaa1111aaaa1111', 5);
ok(r.status === 200 && kv(r.text).stars === '50' && kv(r.text).votes === '1', 'rate a mission');
ok(kv((await vote(h1, 'aaaa1111aaaa1111', 3)).text).votes === '1', 'a second vote replaces the first');
ok((await vote(h1, '1111111111111111', 5)).status === 403, "can't rate your own mission");
ok((await vote(h1, 'aaaa1111aaaa1111', 6)).status === 400 && (await vote(h1, 'nothex', 4)).status === 400, 'bad votes refused');
await vote(h1, 'bbbb1111bbbb1111', 5);
await vote(h1, 'cccc1111cccc1111', 5);
ok((await vote(h1, 'dddd1111dddd1111', 5)).status === 429, 'three voters a home per mission');
ok((await vote(mc, 'aaaa1111aaaa1111', 4)).status === 404, 'only hub missions take votes');
r = await call('GET', '/v1/missions?sort=top');
ok(hubRows(r.text)[0][0] === h1 && hubRows(r.text)[0][5] === '43' && hubRows(r.text)[0][6] === '3', 'top rated: the rated one first, stars x10, votes');
await call('GET', '/v1/missions/' + h2, { ip: '9.9.7.1' });
await call('GET', '/v1/missions/' + h2, { ip: '9.9.7.1' });
await call('GET', '/v1/missions/' + h2, { ip: '9.9.7.2' });
r = await call('GET', '/v1/missions?sort=played');
ok(hubRows(r.text)[0][0] === h2 && hubRows(r.text)[0][7] === '2', 'most played: downloads counted once a home');
await call('POST', '/v1/missions', { body: mis('1111111111111111', 'a1', 'HUB ONE'), ip: '9.9.9.1' });
ok(!(await call('GET', '/v1/missions')).text.includes(h1), 'shared again without PUBLISH: off the hub, code kept');
await call('POST', '/v1/missions', { body: hubMis('1111111111111111', 'a1', 'HUB ONE'), ip: '9.9.9.1' });
a = (await adm('GET', 'builds/' + h1)).j;
ok(a.listed === 1 && a.kind === 'mission', 'the owner page shows it is in the hub');
await adm('POST', `builds/${h1}/hide`);
ok(!(await call('GET', '/v1/missions')).text.includes(h1), 'taken down: off the hub');
ok((await call('GET', '/v1/missions?page=99')).text.startsWith('#total 1\n#page 0\n'), 'a page past the end gives the last');

// ---- mission results and standings (factions, docs/FACTIONS.md) ----
const res = (o) => Object.entries(Object.assign({ player: '0123456789abcdef', mission: 'C12', cleared: 1,
  time_ms: 95000, ap_pct: 60, pilot: 'Hatdagger' }, o)).map(([k, v]) => `${k}=${v}`).join('\n');
ok((await call('POST', '/v1/results', { body: res({}), ip: '7.7.7.1' })).text === 'ok=1\n', 'a result');
ok((await call('POST', '/v1/results', { body: res({ player: 'aaaaaaaaaaaaaaaa', time_ms: 80000, pilot: 'Fast' }), ip: '7.7.7.2' })).status === 200, 'a faster one');
ok((await call('POST', '/v1/results', { body: res({ player: 'bbbbbbbbbbbbbbbb', cleared: 0, time_ms: 30000, ap_pct: 0 }), ip: '7.7.7.3' })).status === 200, 'a failure');
ok((await call('POST', '/v1/results', { body: res({ time_ms: 90000 }), ip: '7.7.7.1' })).status === 200, 'own better time');
ok((await call('POST', '/v1/results', { body: res({ mission: 'U-1234abcd' }) })).status === 400, 'player missions never count');
ok((await call('POST', '/v1/results', { body: res({ mission: 'MOA-03' }) })).status === 400, 'disc missions never count');
ok((await call('POST', '/v1/results', { body: res({ player: 'ffffffffffffffff', side: 'chrome', client: 'chrome', against: 'murakumo' }), ip: '7.7.7.4' })).status === 200, 'a 2026-12-12..16 game\'s side words are ignored');
ok((await call('POST', '/v1/results', { body: res({ time_ms: 200 }) })).status === 400, 'too fast to be real');
ok((await call('POST', '/v1/results', { body: res({ ap_pct: 0 }) })).status === 400, 'a clear with no AP left');
ok((await call('POST', '/v1/results', { body: res({ time_ms: 5000 }) })).status === 400, 'a clear in 5 s is not real');
ok((await call('POST', '/v1/results', { body: res({ player: 'nothex' }) })).status === 400, 'no player id');
for (let i = 0; i < 3; i++) await call('POST', '/v1/results', { body: res({}), ip: '7.7.7.1' });
ok((await call('POST', '/v1/results', { body: res({}), ip: '7.7.7.1' })).status === 429, 'five a mission a day');
r = await call('GET', '/v1/results/c12');
const st = r.text.trim().split('\n');
ok(st[0] === 'attempts 8' && st[1] === 'clears 7', 'attempts and clears');
ok(!st.some((l) => l.startsWith('side ')), 'no sides (factions removed)');
const best = st.filter((l) => l.startsWith('best '));
ok(best.length === 3 && best[0] === 'best 80000 - FAST' && best[1] === 'best 90000 - HATDAGGER', 'each player\'s best, fastest first');
ok((await call('GET', '/v1/results/U-1')).status === 404, 'no standings for player missions');

// ---- RAVEN NET news (docs/RAVEN-NEWS.md) ----
r = await call('GET', '/v1/news');
const nw = r.text.trim().split('\n');
ok(r.status === 200 && nw[0] === 'ravens 4' && nw[1].startsWith('flights '), 'news: ravens this week');
ok(nw.filter((l) => l.startsWith('clear ')).length >= 2 && nw.some((l) => / C12 80000 FAST$/.test(l)), 'news: recent clears with time and pilot');
ok(nw.includes('best C12 80000 FAST'), 'news: each mission\'s record');

ok((await call('GET', '/v1/war')).status === 404, 'no war board (factions removed)');

// ---- daily / weekly challenges (2026-12-17, docs/CHALLENGES.md) ----
{
  const ymd = (ms) => { const d = new Date(ms); return `${d.getUTCFullYear()}${String(d.getUTCMonth() + 1).padStart(2, '0')}${String(d.getUTCDate()).padStart(2, '0')}`; };
  const now = Date.now(), dayMs = 24 * 3600 * 1000;
  const monday = now - ((new Date(now).getUTCDay() + 6) % 7) * dayMs;
  const daily = `D${ymd(now)}-C12-5`, weekly = `W${ymd(monday)}-C3-12`;
  const run = (o) => Object.entries({ player: 'abcdefabcdefabcd', board: daily, cleared: 1, time_ms: 120000, ap_pct: 60, pilot: 'Hatdagger', ...o })
    .map(([k, v]) => `${k}=${v}`).join('\n');
  r = await call('POST', '/v1/challenge', { body: run({}), ip: '9.1.1.1' });
  ok(r.status === 200 && kv(r.text).rank === '1' && kv(r.text).of === '1', 'a challenge clear ranks #1 of 1');
  r = await call('POST', '/v1/challenge', { body: run({ player: '1111222233334444', time_ms: 90000, pilot: 'Quick' }), ip: '9.1.1.2' });
  ok(kv(r.text).rank === '1' && kv(r.text).of === '2', 'a faster clear takes #1');
  r = await call('POST', '/v1/challenge', { body: run({ player: '5555666677778888', cleared: 0, time_ms: 30000, ap_pct: 0 }), ip: '9.1.1.3' });
  ok(kv(r.text).rank === '0' && kv(r.text).of === '3', 'a failure counts as a player, no rank');
  r = await call('POST', '/v1/challenge', { body: run({ player: '9999aaaabbbbcccc', time_ms: 90000, ap_pct: 80, pilot: 'Tough' }), ip: '9.1.1.4' });
  ok(kv(r.text).rank === '1', 'same time, more AP left wins');
  ok((await call('POST', '/v1/challenge', { body: run({ board: weekly }), ip: '9.1.1.1' })).status === 200, 'this week\'s board');
  ok((await call('POST', '/v1/challenge', { body: run({ board: `D${ymd(now - 3 * dayMs)}-C12-5` }) })).status === 400, 'an old day is closed');
  ok((await call('POST', '/v1/challenge', { body: run({ board: `W${ymd(monday + dayMs)}-C3-12` }) })).status === 400, 'a week starts on a Monday');
  ok((await call('POST', '/v1/challenge', { body: run({ board: `D${ymd(now)}-MOA-03-1` }) })).status === 400, 'ACR missions only');
  ok((await call('POST', '/v1/challenge', { body: run({ time_ms: 4000 }) })).status === 400, 'a clear in 4 s is not real');
  ok((await call('POST', '/v1/challenge', { body: run({ player: 'nothex' }) })).status === 400, 'no player id');
  r = await call('GET', '/v1/challenge/' + daily.toLowerCase());
  const bl = r.text.trim().split('\n');
  ok(bl[0] === 'players 4' && bl[1] === 'clears 3', 'board counts');
  ok(bl[2] === 'best 90000 80 TOUGH' && bl[3] === 'best 90000 60 QUICK' && bl[4] === 'best 120000 60 HATDAGGER', 'board order');
  ok((await call('GET', '/v1/challenge/nonsense')).status === 404, 'no such board');
}

// Relay hardening (2026-12-19).
{
  // made-up player ids: a home posts as at most 4 players a day
  const resN = (i) => `player=${String(i).repeat(16).slice(0,16)}\nmission=C3\ncleared=1\ntime_ms=60000\nap_pct=50\npilot=X`;
  for (let i = 1; i <= 4; i++) ok((await call('POST', '/v1/results', { body: resN(i), ip: '44.4.4.4' })).status === 200, 'home player ' + i);
  ok((await call('POST', '/v1/results', { body: resN(5), ip: '44.4.4.4' })).status === 429, 'fifth made-up id refused');
  ok((await call('POST', '/v1/results', { body: resN(1), ip: '44.4.4.4' })).status === 200, 'a known id still welcome');
  // lobby address comes from the connection
  r = await call('POST', '/v1/lobbies', { body: 'addr=9.9.9.9:7000\nname=X\npilot=Y\nmode=0\nstage=1\nbuild=1', ip: '55.5.5.5' });
  ok(r.status === 200, 'lobby made');
  ok(rows((await call('GET', '/v1/lobbies', { ip: '66.6.6.6' })).text).some((x) => x[7] === '55.5.5.5:7000'), 'lobby addr from connection');
  // the owner-only build list goes through the wrong-key limiter
  for (let i = 0; i < 20; i++) await worker.fetch(new Request('http://relay/v1/builds', { headers: { 'x-real-ip': '77.7.7.7', 'x-acr-admin': 'wrong-key-wrong-key' } }), env);
  const lim = await worker.fetch(new Request('http://relay/v1/builds', { headers: { 'x-real-ip': '77.7.7.7', 'x-acr-admin': env.ADMIN_KEY } }), env);
  ok(lim.status === 429, 'admin key limiter on the build list');
}

console.log(`relay: all ${checks} checks pass`);
