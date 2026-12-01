/*
 * Armored-CoreR relay (Cloudflare Worker, one file, no build step).
 *
 * Two jobs, and neither carries a fight: matches always go straight from
 * one player's PC to the other's (peer to peer, net_link.c).
 *
 *  1. OPEN LOBBIES. A host that is waiting online lists itself here (its
 *     internet address, found with STUN / UPnP by the game). Anyone can read
 *     the list; joining one tells the host the joiner's internet address, so
 *     the host "punches" its router open for them at once (no read-back).
 *  2. SHARED BUILDS. A garage build uploaded as a small text file gets a
 *     short code (K7QX-M2PD) that anyone can download it with. Builds carry
 *     part numbers, colours and names only, never data from the discs.
 *
 * No accounts. Creating a lobby gives a secret key; only its holder can keep
 * the lobby alive, read who wants to join, or close it.
 *
 * Storage: one D1 database bound as DB (free plan is plenty). The tables are
 * made on first use.
 *
 * Answers are plain text for the game: "key=value" lines, or one tab-separated
 * line per item. Errors: HTTP 4xx/5xx with "error=<reason>".
 *
 * API (request bodies are "key=value" lines too):
 *   GET    /v1/lobbies                    open lobbies, newest first, one per line:
 *          id  name  pilot  mode  stage  build  data  addr
 *          (addr is the host's LAN address instead when you share its internet address)
 *   POST   /v1/lobbies                    body: addr lan name pilot mode stage build data
 *          -> id=<8 hex>  key=<secret>
 *   POST   /v1/lobbies/<id>/beat          header X-ACR-Key: still waiting (every 15 s; gone after 45 s)
 *   GET    /v1/lobbies/<id>/joins         header X-ACR-Key -> one line per joiner: addr  pilot
 *   DELETE /v1/lobbies/<id>               header X-ACR-Key: closed (the match started, or the host left)
 *   POST   /v1/lobbies/<id>/join          body: addr pilot -> addr=<host's address to send to>
 *   POST   /v1/builds                     body: the build file (text, at most 4 KB) -> code=K7QX-M2PD
 *          A build file is "ACRBUILD 1", `player = "<16 hex>"` (made once per save) and one
 *          [build] section with its `id` (docs/BUILDS.md). A newer upload with the same player
 *          and build id replaces the older one and keeps its code (answer has replaced=1):
 *          the Community Arena's duplicate rule.
 *   GET    /v1/builds/<code>              -> the build file (404 if unknown)
 *   GET    /v1/builds?latest=100          header X-ACR-Admin: the ADMIN_KEY secret (owner only):
 *          the newest uploads, newest first, each "code=..." then the file, separated by "%%" lines
 *          (for the Community Arena list, built at update time; one entry per player + build)
 */

const LOBBY_ALIVE_MS = 45 * 1000;     // a lobby without a beat for this long is not listed
const JOIN_ALIVE_MS = 60 * 1000;
const MAX_LIST = 50;
const MAX_LOBBIES_PER_IP = 3;          // a PC can't flood the list
const MAX_BUILD = 4096;
const MAX_BUILDS_PER_IP_DAY = 100;
const BUILD_KEEP_MS = 365 * 24 * 3600 * 1000;   // a build is kept a year after it was last fetched
const CODE_CHARS = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';  // no 0/O, 1/I

const SCHEMA = [
  `CREATE TABLE IF NOT EXISTS lobbies (id TEXT PRIMARY KEY, key_hash TEXT, ip TEXT, addr TEXT, lan TEXT,
     name TEXT, pilot TEXT, mode INTEGER, stage INTEGER, build INTEGER, data TEXT, created INTEGER, seen INTEGER)`,
  `CREATE TABLE IF NOT EXISTS joins (lobby TEXT, addr TEXT, pilot TEXT, at INTEGER)`,
  `CREATE TABLE IF NOT EXISTS builds (code TEXT PRIMARY KEY, body TEXT, ip TEXT, created INTEGER, fetched INTEGER,
     player_hash TEXT, build_id TEXT)`,
  `CREATE INDEX IF NOT EXISTS lobbies_seen ON lobbies (seen)`,
  `CREATE INDEX IF NOT EXISTS joins_lobby ON joins (lobby)`,
  `CREATE INDEX IF NOT EXISTS builds_ip ON builds (ip, created)`,
];
// Columns added after the first version (an older database gets them on first use).
const LATER_COLUMNS = ['ALTER TABLE builds ADD COLUMN player_hash TEXT', 'ALTER TABLE builds ADD COLUMN build_id TEXT'];
let schemaReady = false;
async function ensureSchema(db) {
  if (schemaReady) return;
  await db.batch(SCHEMA.map((s) => db.prepare(s)));
  for (const sql of LATER_COLUMNS) {
    try { await db.prepare(sql).run(); } catch (e) { /* already there */ }
  }
  await db.prepare('CREATE INDEX IF NOT EXISTS builds_owner ON builds (player_hash, build_id)').run();
  schemaReady = true;
}

function text(body, status = 200) {
  return new Response(body, {
    status,
    headers: { 'content-type': 'text/plain; charset=utf-8', 'access-control-allow-origin': '*', 'cache-control': 'no-store' },
  });
}
const fail = (status, error) => text('error=' + error + '\n', status);

function randomHex(bytes) {
  const b = new Uint8Array(bytes);
  crypto.getRandomValues(b);
  return Array.from(b, (x) => x.toString(16).padStart(2, '0')).join('');
}
function randomCode() {
  const b = new Uint8Array(8);
  crypto.getRandomValues(b);
  let s = '';
  for (let i = 0; i < 8; i++) s += CODE_CHARS[b[i] % CODE_CHARS.length];
  return s.slice(0, 4) + '-' + s.slice(4);
}
async function sha256(t) {
  const d = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(t));
  return Array.from(new Uint8Array(d), (x) => x.toString(16).padStart(2, '0')).join('');
}

/* "key=value" lines -> object (later keys win). */
function parseLines(body) {
  const o = {};
  for (const line of body.split(/\r?\n/)) {
    const i = line.indexOf('=');
    if (i > 0) o[line.slice(0, i).trim().toLowerCase()] = line.slice(i + 1).trim();
  }
  return o;
}
/* Names as the HUD font shows them: upper case, a few signs, at most 20. */
function cleanName(s) {
  return String(s || '').toUpperCase().replace(/[^A-Z0-9 .'\-]/g, '').replace(/\s+/g, ' ').trim().slice(0, 20);
}
/* "1.2.3.4:5678", each part in range; else null. */
function cleanAddr(s) {
  const m = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3}):(\d{1,5})$/.exec(String(s || '').trim());
  if (!m) return null;
  const ip = m.slice(1, 5).map(Number), port = Number(m[5]);
  if (ip.some((x) => x > 255) || port < 1 || port > 65535) return null;
  return ip.join('.') + ':' + port;
}
const cleanInt = (s, lo, hi) => {
  const n = parseInt(s, 10);
  return Number.isFinite(n) && n >= lo && n <= hi ? n : null;
};
const cleanHex8 = (s) => (/^[0-9a-fA-F]{1,8}$/.test(String(s || '')) ? String(s).toLowerCase().padStart(8, '0') : '00000000');
function normaliseCode(s) {
  const c = decodeURIComponent(s).toUpperCase().replace(/[^A-Z0-9]/g, '');
  return c.length === 8 ? c.slice(0, 4) + '-' + c.slice(4) : null;
}

const clientIp = (request) => request.headers.get('cf-connecting-ip') || request.headers.get('x-real-ip') || '0.0.0.0';

async function ownLobby(db, request, id) {
  const key = request.headers.get('x-acr-key') || '';
  const row = await db.prepare('SELECT key_hash FROM lobbies WHERE id = ?').bind(id).first();
  if (!row) return 'gone';
  if (!key || (await sha256(key)) !== row.key_hash) return 'key';
  return 'ok';
}

async function handle(request, env) {
  if (request.method === 'OPTIONS') {
    return new Response(null, { headers: {
      'access-control-allow-origin': '*',
      'access-control-allow-methods': 'GET, POST, DELETE',
      'access-control-allow-headers': 'content-type, x-acr-key' } });
  }
  const url = new URL(request.url);
  const p = url.pathname.split('/').filter(Boolean);
  if (p[0] !== 'v1') return fail(404, 'not found');
  const db = env.DB;
  if (!db) return fail(500, 'relay error (no DB binding)');
  await ensureSchema(db);
  const now = Date.now();
  const ip = clientIp(request);

  // ---- lobbies ----
  if (p[1] === 'lobbies') {
    if (p.length === 2 && request.method === 'GET') {
      const rows = (await db.prepare(
        'SELECT id, ip, addr, lan, name, pilot, mode, stage, build, data FROM lobbies WHERE seen > ? ORDER BY created DESC LIMIT ?'
      ).bind(now - LOBBY_ALIVE_MS, MAX_LIST).all()).results || [];
      const lines = rows.map((r) => [r.id, r.name, r.pilot, r.mode, r.stage, r.build, r.data,
        r.ip === ip && r.lan ? r.lan : r.addr].join('\t'));
      return text(lines.join('\n') + (lines.length ? '\n' : ''));
    }
    if (p.length === 2 && request.method === 'POST') {
      const f = parseLines(await request.text());
      const addr = cleanAddr(f.addr);
      if (!addr) return fail(400, 'bad address');
      const lan = cleanAddr(f.lan) || '';
      const mode = cleanInt(f.mode, 0, 9), stage = cleanInt(f.stage, 0, 999), build = cleanInt(f.build, 0, 1e9);
      if (mode === null || stage === null || build === null) return fail(400, 'bad lobby');
      // Tidy up, then keep this PC to its last few lobbies.
      await db.batch([
        db.prepare('DELETE FROM lobbies WHERE seen < ?').bind(now - 4 * LOBBY_ALIVE_MS),
        db.prepare('DELETE FROM joins WHERE at < ?').bind(now - JOIN_ALIVE_MS),
        db.prepare('DELETE FROM lobbies WHERE ip = ? AND id NOT IN (SELECT id FROM lobbies WHERE ip = ? ORDER BY created DESC LIMIT ?)')
          .bind(ip, ip, MAX_LOBBIES_PER_IP - 1),
      ]);
      const id = randomHex(4), key = randomHex(24);
      await db.prepare(
        'INSERT INTO lobbies (id, key_hash, ip, addr, lan, name, pilot, mode, stage, build, data, created, seen) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)'
      ).bind(id, await sha256(key), ip, addr, lan, cleanName(f.name) || 'AC', cleanName(f.pilot) || 'RAVEN',
        mode, stage, build, cleanHex8(f.data), now, now).run();
      return text(`id=${id}\nkey=${key}\n`);
    }
    const id = (p[2] || '').toLowerCase();
    if (!/^[0-9a-f]{8}$/.test(id)) return fail(404, 'no such lobby');
    if (p.length === 3 && request.method === 'DELETE') {
      const own = await ownLobby(db, request, id);
      if (own === 'key') return fail(403, 'wrong key');
      await db.batch([db.prepare('DELETE FROM lobbies WHERE id = ?').bind(id), db.prepare('DELETE FROM joins WHERE lobby = ?').bind(id)]);
      return text('ok=1\n');
    }
    if (p.length === 4 && p[3] === 'beat' && request.method === 'POST') {
      const own = await ownLobby(db, request, id);
      if (own === 'gone') return fail(404, 'no such lobby');
      if (own === 'key') return fail(403, 'wrong key');
      await db.prepare('UPDATE lobbies SET seen = ? WHERE id = ?').bind(now, id).run();
      return text('ok=1\n');
    }
    if (p.length === 4 && p[3] === 'joins' && request.method === 'GET') {
      const own = await ownLobby(db, request, id);
      if (own === 'gone') return fail(404, 'no such lobby');
      if (own === 'key') return fail(403, 'wrong key');
      const rows = (await db.prepare('SELECT addr, pilot FROM joins WHERE lobby = ? AND at > ? ORDER BY at DESC LIMIT 8')
        .bind(id, now - JOIN_ALIVE_MS).all()).results || [];
      return text(rows.map((r) => r.addr + '\t' + r.pilot).join('\n') + (rows.length ? '\n' : ''));
    }
    if (p.length === 4 && p[3] === 'join' && request.method === 'POST') {
      const f = parseLines(await request.text());
      const addr = cleanAddr(f.addr);
      if (!addr) return fail(400, 'bad address');
      const lobby = await db.prepare('SELECT ip, addr, lan FROM lobbies WHERE id = ? AND seen > ?').bind(id, now - LOBBY_ALIVE_MS).first();
      if (!lobby) return fail(404, 'no such lobby');
      const n = await db.prepare('SELECT COUNT(*) AS n FROM joins WHERE lobby = ? AND at > ?').bind(id, now - JOIN_ALIVE_MS).first();
      if (n && n.n >= 8) return fail(429, 'busy');
      await db.prepare('INSERT INTO joins (lobby, addr, pilot, at) VALUES (?,?,?,?)').bind(id, addr, cleanName(f.pilot) || 'RAVEN', now).run();
      return text('addr=' + (lobby.ip === ip && lobby.lan ? lobby.lan : lobby.addr) + '\n');
    }
    return fail(404, 'not found');
  }

  // ---- shared builds ----
  if (p[1] === 'builds') {
    if (p.length === 2 && request.method === 'POST') {
      const body = await request.text();
      if (!body.length || body.length > MAX_BUILD) return fail(413, 'build too big');
      if (!body.startsWith('ACRBUILD')) return fail(400, 'not a build');
      const n = await db.prepare('SELECT COUNT(*) AS n FROM builds WHERE ip = ? AND created > ?').bind(ip, now - 24 * 3600 * 1000).first();
      if (n && n.n >= MAX_BUILDS_PER_IP_DAY) return fail(429, 'too many builds today');
      await db.prepare('DELETE FROM builds WHERE fetched < ?').bind(now - BUILD_KEEP_MS).run();
      // The same player re-sending the same build: replace it, keep its code.
      const pm = /^player\s*=\s*"?([0-9a-fA-F]{16})"?\s*$/m.exec(body);
      const im = /^id\s*=\s*(\d{1,10})\s*$/m.exec(body);
      const playerHash = pm ? await sha256(pm[1].toLowerCase()) : null;   // only a hash is kept
      const buildId = im ? im[1] : null;
      if (playerHash && buildId) {
        const old = await db.prepare('SELECT code FROM builds WHERE player_hash = ? AND build_id = ?').bind(playerHash, buildId).first();
        if (old) {
          await db.prepare('UPDATE builds SET body = ?, ip = ?, created = ?, fetched = ? WHERE code = ?').bind(body, ip, now, now, old.code).run();
          return text('code=' + old.code + '\nreplaced=1\n');
        }
      }
      for (let tries = 0; tries < 5; tries++) {
        const code = randomCode();
        const taken = await db.prepare('SELECT 1 AS x FROM builds WHERE code = ?').bind(code).first();
        if (taken) continue;
        await db.prepare('INSERT INTO builds (code, body, ip, created, fetched, player_hash, build_id) VALUES (?,?,?,?,?,?,?)')
          .bind(code, body, ip, now, now, playerHash, buildId).run();
        return text('code=' + code + '\n');
      }
      return fail(500, 'relay error');
    }
    if (p.length === 2 && request.method === 'GET') {
      const admin = env.ADMIN_KEY || '';
      if (admin.length < 16 || request.headers.get('x-acr-admin') !== admin) return fail(403, 'owner only');
      const latest = cleanInt(url.searchParams.get('latest') || '100', 1, 1000) || 100;
      const rows = (await db.prepare('SELECT code, body FROM builds ORDER BY created DESC, rowid DESC LIMIT ?').bind(latest).all()).results || [];
      return text(rows.map((r) => 'code=' + r.code + '\n' + r.body.replace(/\n*$/, '\n')).join('%%\n'));
    }
    if (p.length === 3 && request.method === 'GET') {
      const code = normaliseCode(p[2]);
      if (!code) return fail(404, 'no such build');
      const row = await db.prepare('SELECT body FROM builds WHERE code = ?').bind(code).first();
      if (!row) return fail(404, 'no such build');
      await db.prepare('UPDATE builds SET fetched = ? WHERE code = ?').bind(now, code).run();
      return text(row.body);
    }
    return fail(404, 'not found');
  }
  return fail(404, 'not found');
}

export default {
  async fetch(request, env) {
    try {
      return await handle(request, env);
    } catch (e) {
      return fail(500, 'relay error');
    }
  },
};
export { handle as _handle };
