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
 *     Missions from the mission builder are shared the same way (/v1/missions):
 *     text files of positions, names and map recipes, never data from the discs.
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
 *          and build id replaces the older one and keeps its code (answer has replaced=1).
 *          Since step 4 of AI pilot training (2026-12-03) a shared build is code only: it never
 *          goes in the Community Arena (kind 'share'). Builds shared before that (kind NULL) stay
 *          in it until their player submits an entry or uploads that build again, or the owner
 *          removes them.
 *   GET    /v1/builds/<code>              -> the build file (404 if unknown)
 *   GET    /v1/builds?latest=100          header X-ACR-Admin: the ADMIN_KEY secret (owner only):
 *          the newest uploads, newest first, each "code=..." then the file, separated by "%%" lines
 *          (for the Community Arena list, built at update time; one entry per player + build)
 *          Only builds the owner hasn't taken down (the same list as /v1/community).
 *   GET    /v1/community                  the Community Arena list as the game reads it when its entry is
 *          opened (anyone; no player lines): up to 100 entries, newest first, "code=" + file, "%%" between
 *          (AI pilot entries, and the shared builds from before step 4).
 *          Left out: hidden builds (by the owner, by reports, by a ban), names the word filter catches,
 *          and, while the owner has APPROVAL on, uploads not yet approved.
 *          Since the rankings (docs/RANKINGS.md), the list starts with comment lines the game reads:
 *          "#ranked <ISO time>" and one "#rank CODE RANK WINS LOSSES DRAWS" per ranked build in the list
 *          (older games skip every '#' line before the first entry).
 *   POST   /v1/builds/<code>/report       body: why=<short reason> -> ok=1 (one report per home per build;
 *          REPORT LIMIT different homes hide it until the owner looks)
 *   POST   /v1/missions                   body: a shared mission (docs/missions/SHARING.md), at most 32 KB:
 *          "ACRMISSION 1", `player = "<16 hex>"`, `file = "<hex>"` (a hash of its file name), a "%%"
 *          line, then the mission file -> code=K7QX-M2PD. The same player and file again replaces it
 *          and keeps its code (replaced=1). Missions are kind 'mission' in the builds table: never in
 *          the Community Arena, never served as a build. The word filter and bans apply as for builds.
 *   GET    /v1/missions/<code>            -> the shared mission as uploaded (404 if unknown or taken down)
 *   POST   /v1/missions/<code>/report     body: why=<short reason> -> ok=1 (as a build's report)
 *   MISSION HUB (2026-12-17, docs/missions/SHARING.md): a mission uploaded with `listed = 1` in its header
 *   (the builder's PUBLISH) is also listed for everyone to browse, rate and download in the game.
 *   GET    /v1/missions?sort=new|top|played&page=N   the listed missions, HUB_PAGE a page: "#total N" and
 *          "#page N" lines, then one tab-separated line each:
 *          code  name  requester  map  own_map(0/1)  stars_x10  votes  downloads  days_old  units  win  summary
 *          Left out: taken down, word filter hits, and (while the owner has APPROVAL on) ones not yet approved.
 *   POST   /v1/missions/<code>/rate       body: player=<16 hex> stars=1..5 -> ok=1 stars=<x10> votes=N
 *          One vote per player (a new one replaces it), not on your own mission, at most HUB_VOTERS_PER_HOME
 *          players of one home per mission and RATINGS_PER_IP_DAY votes a day from a home.
 *          GET /v1/missions/<code> counts a download once per home (the hub's MOST PLAYED).
 *   POST   /v1/arena/mine                 body: player=<16 hex> -> "code=K7QX-M2PD" a line: that player's builds
 *          in the Community Arena list (their AI pilot entry, or older shared builds), so the game can tell
 *          its player when the rankings move them (live rankings, 2026-12-16). Empty when none.
 *   POST   /v1/arena                      body: a Community Arena entry (AI pilot training, docs/AI-PILOT.md):
 *          "ACRARENA 1", the player id, the formats, the fight count, the picked profile lines, the
 *          trained pilot ([pilot]) and the build (ACRBUILD) -> code=K7QX-M2PD (replaced=1 for a new one
 *          from the same player). ONE PER PLAYER: a new entry replaces the player's old one and keeps
 *          its code (and its owner names). Refused: fewer than 10 fights (403 error=not enough fights),
 *          a format this relay doesn't know (400), a pilot number out of its range (400 error=pilot out
 *          of range), profile lines (phrase_format 1: phrase numbers from the game's list) that aren't a
 *          text the game would write for that pilot (400 error=bad profile lines: see PHRASES).
 *          Entries are their own kind: no share code (GET /v1/builds/<code> answers 404),
 *          and once a player has one, their older shared builds leave the arena list (they stay
 *          importable by code). Older shared builds stay in the arena until then or until the owner
 *          removes them.
 *          Ghost pilots (2026-12-16): an entry may carry `emblem_picture = "<base64>"` in its head, the
 *          player's own emblem picture packed as the game's src/net/acr_emblem_wire.h ("EW" 1, at most
 *          24 KB; checked whole: 400 error=bad emblem picture). It is kept apart from the entry (column
 *          emblem); the stored entry, and so the list, carries `emblem_pic = "<8 hex>"` (FNV-1a of the
 *          bytes, as acr_emblem_wire_check) in its place. A new entry without one drops the old picture.
 *   GET    /v1/emblems/<code>             -> emblem=<base64> for an entry in the Community Arena list
 *          (404 if it has no picture, or is taken down / waiting / filtered). The owner sees each
 *          picture on the admin page and can remove it alone (POST /v1/admin/builds/<code>/nopicture).
 *
 * MODERATION (the owner, docs/MODERATION.md):
 *   GET    /admin                         the owner's page (phone or PC): sign in with the ADMIN_KEY
 *   POST   /v1/results                    body: a mission result (the game's STANDINGS page):
 *          player=<16 hex> mission=<C12 | P4> cleared=0|1
 *          time_ms=<0 unknown, else 1000..3600000; a clear 10000 or more> ap_pct=<0..100> pilot=<name> -> ok=1
 *          Only missions shipped with the game count (P4, C<n>). At most RESULTS_PER_MISSION_DAY a
 *          player and mission a day, RESULTS_PER_IP_DAY a home; banned players' results are refused.
 *   GET    /v1/news                       RAVEN NET news for the hub (docs/RAVEN-NEWS.md): ravens N / flights N
 *          (7 days) / clear <age s> <mission> <time_ms> <pilot> (12 newest) / best <mission> <time_ms> <pilot>
 *   GET    /v1/results/<mission>          that mission's standings, "key value" lines:
 *          attempts N / clears N /
 *          best <time_ms> - <pilot> (each player's fastest clear, fastest first, at most 10; the "-"
 *          stands where the pilot's side was until factions were removed, 2026-12-16, so older
 *          games still read it)
 *   POST   /v1/challenge                  body: a daily / weekly challenge run (docs/CHALLENGES.md):
 *          player=<16 hex> board=<D20261217-C12-5 | W20261214-C3-12> cleared=0|1 time_ms=<10000..3600000
 *          for a clear, else 0..> ap_pct=<0..100> pilot=<name> -> ok=1 / rank=<N> / of=<players on the board>
 *          (rank 0: no clear yet). The board's day (D) must be today or yesterday (UTC), its week (W, a
 *          Monday) this week or last week; only ACR missions (C<n>). At most CHALLENGE_PER_BOARD_DAY runs a
 *          player and board a day; banned players are refused.
 *   GET    /v1/challenge/<board>          that board: players N / clears N / best <time_ms> <ap_pct> <pilot>
 *          (each player's best clear: fastest, then most AP left; at most 10)
 *   /v1/admin/...                         header X-ACR-Admin: the ADMIN_KEY; JSON answers (see admin routes)
 *   POST   /v1/admin/ranks                body: "CODE RANK WINS LOSSES DRAWS" a line ('#' comments) from the
 *          ACR Ranker (docs/RANKINGS.md); replaces the ranks -> {"ok":1,"count":N,"bouts":N}
 *          Live rankings (2026-12-16): "BOUT CODE_A CODE_B WINS_A WINS_B DRAWS" lines are fights the ranker
 *          fought on this run; they go in front of the ones kept (BOUTS_MAX, newest first, a pair once)
 *          and /v1/community lists them as "#bout" lines after the ranks.
 *   POST /v1/admin/builds/<code>/rename {"ac","pilot"}: the owner's names, kept over the player's re-uploads.
 *   Uploads whose names hit the word filter are refused (403 error=name not allowed); a banned
 *   player's uploads too (403 error=uploads blocked).
 */

const LOBBY_ALIVE_MS = 45 * 1000;     // a lobby without a beat for this long is not listed
const JOIN_ALIVE_MS = 60 * 1000;
const MAX_LIST = 50;
const MAX_LOBBIES_PER_IP = 3;          // a PC can't flood the list
const MAX_BUILD = 4096;
const MAX_ARENA_ENTRY = 8192;
const MAX_EMBLEM_WIRE = 24 * 1024;              // a packed emblem picture (ACR_EMBLEM_WIRE_MAX)
const MAX_ARENA_UPLOAD = MAX_ARENA_ENTRY + Math.ceil(MAX_EMBLEM_WIRE / 3) * 4 + 64;   // the entry + its emblem_picture line
const MAX_MISSION = 32768;                      // a shared mission: its file (kit_ lines, units, briefing), no disc data                   // build + pilot (about 2 KB in practice)
const ARENA_MIN_FIGHTS = 10;
const HUB_PAGE = 20;                            // mission hub: listed missions a page
const HUB_VOTERS_PER_HOME = 3;                  // players of one home who can rate one mission
const RATINGS_PER_IP_DAY = 200;
const ARENA_STAGES = 32;                        // an entry lists at most this many stages (ACR_GEN1_ARENA_STAGES)                    // AI pilot training: a pilot needs 10 recorded fights
const MAX_BUILDS_PER_IP_DAY = 100;
const BUILD_KEEP_MS = 365 * 24 * 3600 * 1000;   // a build is kept a year after it was last fetched
const MAX_REPORTS_PER_IP_DAY = 30;
const IP_BAN_MS = 30 * 24 * 3600 * 1000;       // a ban blocks the uploader's home this long (the player id for good)
const ADMIN_FAILS_PER_HOUR = 20;                // wrong owner keys from one home before it has to wait
const COMMUNITY_MAX = 100;
const RANKS_MAX = 1000;                         // lines kept from a ranks upload
const BOUTS_MAX = 30;                           // the ranker's latest fights kept (live rankings, 2026-12-16)
const BOUTS_LISTED = 12;                        // of those, listed in /v1/community (both builds in the list)
const RESULTS_PER_MISSION_DAY = 5;              // results a player can add for one mission a day (factions)
const RESULTS_PER_IP_DAY = 200;
const RESULT_MIN_CLEAR_MS = 10000;               // no mission of ours can be cleared faster (test aids' auto-wins are refused)
const RESULT_MISSION = /^(P4|C\d{1,3})$/;       // missions shipped with the game only (owner, 2026-12-12)
const CHALLENGE_BOARD = /^([DW])(\d{4})(\d{2})(\d{2})-C\d{1,3}-\d{1,3}$/;   // daily / weekly challenges (2026-12-17)
const CHALLENGE_PER_BOARD_DAY = 30;             // runs a player can add to one board a day
const PLAYERS_PER_HOME_DAY = 4;                 // player ids one home can post results/challenge runs as a day (made-up ids)
const LIST_CACHE_MS = 60 * 1000;                // list answers kept this long (cleared by any write to this relay copy)
const CODE_CHARS = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';  // no 0/O, 1/I

const SCHEMA = [
  `CREATE TABLE IF NOT EXISTS lobbies (id TEXT PRIMARY KEY, key_hash TEXT, ip TEXT, addr TEXT, lan TEXT,
     name TEXT, pilot TEXT, mode INTEGER, stage INTEGER, build INTEGER, data TEXT, created INTEGER, seen INTEGER)`,
  `CREATE TABLE IF NOT EXISTS joins (lobby TEXT, addr TEXT, pilot TEXT, at INTEGER)`,
  `CREATE TABLE IF NOT EXISTS builds (code TEXT PRIMARY KEY, body TEXT, ip TEXT, created INTEGER, fetched INTEGER,
     player_hash TEXT, build_id TEXT)`,
  `CREATE TABLE IF NOT EXISTS reports (code TEXT, ip TEXT, at INTEGER, why TEXT, UNIQUE (code, ip))`,
  `CREATE TABLE IF NOT EXISTS bans (id INTEGER PRIMARY KEY AUTOINCREMENT, player_hash TEXT, ip TEXT, at INTEGER,
     code TEXT, ac TEXT, pilot TEXT, note TEXT)`,
  `CREATE TABLE IF NOT EXISTS settings (k TEXT PRIMARY KEY, v TEXT)`,
  `CREATE TABLE IF NOT EXISTS results (id INTEGER PRIMARY KEY AUTOINCREMENT, mission TEXT, player_hash TEXT, ip TEXT,
     side TEXT, cleared INTEGER, time_ms INTEGER, ap_pct INTEGER, pilot TEXT, at INTEGER)`,
  `CREATE INDEX IF NOT EXISTS results_mission ON results (mission, at)`,
  `CREATE INDEX IF NOT EXISTS results_player ON results (player_hash, mission, at)`,
  `CREATE TABLE IF NOT EXISTS challenge_runs (id INTEGER PRIMARY KEY AUTOINCREMENT, board TEXT, player_hash TEXT, ip TEXT,
     cleared INTEGER, time_ms INTEGER, ap_pct INTEGER, pilot TEXT, at INTEGER)`,
  `CREATE INDEX IF NOT EXISTS challenge_board ON challenge_runs (board, cleared, time_ms)`,
  `CREATE INDEX IF NOT EXISTS challenge_player ON challenge_runs (player_hash, board, at)`,
  `CREATE TABLE IF NOT EXISTS admin_fails (ip TEXT, at INTEGER)`,
  // mission hub (2026-12-17): one vote per player and mission; one download counted per home
  `CREATE TABLE IF NOT EXISTS mission_ratings (code TEXT, player_hash TEXT, ip TEXT, stars INTEGER, at INTEGER,
     UNIQUE (code, player_hash))`,
  `CREATE TABLE IF NOT EXISTS mission_gets (code TEXT, ip TEXT, at INTEGER, UNIQUE (code, ip))`,
  `CREATE INDEX IF NOT EXISTS mission_ratings_ip ON mission_ratings (ip, at)`,
  `CREATE INDEX IF NOT EXISTS lobbies_seen ON lobbies (seen)`,
  `CREATE INDEX IF NOT EXISTS joins_lobby ON joins (lobby)`,
  `CREATE INDEX IF NOT EXISTS builds_ip ON builds (ip, created)`,
];
// Columns added after the first version (an older database gets them on first use).
const LATER_COLUMNS = ['ALTER TABLE builds ADD COLUMN player_hash TEXT', 'ALTER TABLE builds ADD COLUMN build_id TEXT',
  // moderation (2026-12-03): hidden 1 = taken down (why: owner / reports / ban); approved 1 = the owner said OK;
  // cleared = when the owner last cleared its reports (older reports no longer count)
  'ALTER TABLE builds ADD COLUMN hidden INTEGER DEFAULT 0', 'ALTER TABLE builds ADD COLUMN why TEXT',
  'ALTER TABLE builds ADD COLUMN approved INTEGER DEFAULT 0', 'ALTER TABLE builds ADD COLUMN cleared INTEGER DEFAULT 0',
  // renamed (2026-12-03): the owner's names for it, JSON {ac, pilot, was_ac, was_pilot}; kept over re-uploads
  'ALTER TABLE builds ADD COLUMN renamed TEXT',
  // kind (2026-12-03, AI pilot training): 'arena' = a Community Arena entry (one per player, no share
  // code); 'share' = a build shared since step 4 (code only, never in the arena); NULL = a build shared
  // before it (stays in the arena until its player submits an entry or re-uploads it, or the owner removes it)
  'ALTER TABLE builds ADD COLUMN kind TEXT',
  // factions (2026-12-12, removed 2026-12-16): old rows keep these columns; nothing reads them now
  'ALTER TABLE results ADD COLUMN client TEXT', 'ALTER TABLE results ADD COLUMN against TEXT',
  // ghost pilots (2026-12-16): an AI pilot entry's emblem picture, base64 of the packed bytes (NULL none)
  'ALTER TABLE builds ADD COLUMN emblem TEXT',
  // mission hub (2026-12-17): listed 1 = the sharer published it to the hub; downloads = homes that got it
  'ALTER TABLE builds ADD COLUMN listed INTEGER DEFAULT 0', 'ALTER TABLE builds ADD COLUMN downloads INTEGER DEFAULT 0'];
let schemaReady = false;
async function ensureSchema(db) {
  if (schemaReady) return;
  await db.batch(SCHEMA.map((s) => db.prepare(s)));
  for (const sql of LATER_COLUMNS) {
    try { await db.prepare(sql).run(); } catch (e) { /* already there */ }
  }
  await db.prepare('CREATE INDEX IF NOT EXISTS builds_owner ON builds (player_hash, build_id)').run();
  await db.prepare('CREATE INDEX IF NOT EXISTS builds_kind ON builds (player_hash, kind)').run();
  await db.prepare('CREATE INDEX IF NOT EXISTS builds_created ON builds (created)').run();
  await db.prepare('CREATE INDEX IF NOT EXISTS reports_code ON reports (code, at)').run();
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

// ---- moderation (docs/MODERATION.md) ----

/* The starting word list, used until the owner saves their own on the admin
 * page. One entry per line: a plain word matches a whole word of a name
 * ("cock" catches "COCK" but not "COCKPIT"); a word ending in * matches
 * anywhere, spaces and look-alike digits included ("fuck*" catches
 * "MOTHERFU CKER", "FVCK" no). Lines starting with # are notes. */
const DEFAULT_WORDS = `# whole words
cock
dick
penis
vagina
pussy
cum
rape
rapist
whore
slut
twat
fag
spic
chink
kike
heil
kkk
# anywhere in a name
fuck*
cunt*
nigger*
nigga*
faggot*
retard*
tranny*
bitch*
wank*
dildo*
porn*
hitler*`;

const LEET = { 0: 'o', 1: 'i', 2: 'z', 3: 'e', 4: 'a', 5: 's', 6: 'g', 7: 't', 8: 'b', 9: 'g', '@': 'a', $: 's', '!': 'i', '|': 'i', '+': 't' };
/* Lower case, look-alike digits read as letters, anything else a space. */
function normWords(s) {
  return String(s || '').toLowerCase().split('').map((c) => LEET[c] ?? c).join('').replace(/[^a-z]+/g, ' ').trim();
}
const dedupe = (s) => s.replace(/(.)\1+/g, '$1');          // "fuuuck" -> "fuck"
/* The word list -> [{ word, base, any }]. */
function parseWords(text) {
  const out = [];
  for (const line of String(text || '').split(/\r?\n/)) {
    const raw = line.trim();
    if (!raw || raw.startsWith('#')) continue;
    const any = raw.endsWith('*');
    const base = normWords(raw.replace(/\*+$/, '')).replace(/ /g, '');
    if (base) out.push({ word: raw, base, any });
  }
  return out;
}
/* The first list entry a name hits, or null. */
function wordHit(name, words) {
  const n = normWords(name);
  if (!n) return null;
  // "F U C K" -> one word: single letters next to each other are joined
  const tokens = [];
  for (const t of n.split(' ')) {
    if (t.length === 1 && tokens.length && tokens[tokens.length - 1].single) tokens[tokens.length - 1].t += t;
    else tokens.push({ t, single: t.length === 1 });
  }
  const sq = n.replace(/ /g, '');
  for (const w of words) {
    if (w.any) {
      if (sq.includes(w.base) || dedupe(sq).includes(dedupe(w.base))) return w.word;
    } else {
      if (sq === w.base || dedupe(sq) === dedupe(w.base)) return w.word;
      for (const { t } of tokens) if (t === w.base || dedupe(t) === dedupe(w.base)) return w.word;
    }
  }
  return null;
}
/* The text a build shows to players: every quoted value but the player id
 * (AC name, pilot name, emblem). */
function buildNames(body) {
  const o = {};
  const re = /^\s*([a-z_]+)\s*=\s*"([^"\n]*)"/gm;
  let m;
  while ((m = re.exec(body))) if (m[1] !== 'player') o[m[1]] = m[2];
  return o;
}
function filterHit(body, words) {
  const names = buildNames(body);
  for (const k of Object.keys(names)) {
    const w = wordHit(names[k], words);
    if (w) return { field: k, word: w };
  }
  return null;
}
/* ---- the mission hub (2026-12-17): what a listed mission shows in the game's list ---- */
const hubClean = (t, n) => String(t || '').replace(/\\n/g, ' ').replace(/\\"/g, '"').replace(/[\t\r\n\x00-\x1f]+/g, ' ')
  .replace(/ {2,}/g, ' ').trim().slice(0, n);
function hubFacts(file) {
  const q = (k) => { const m = new RegExp('^\\s*' + k + '\\s*=\\s*"((?:[^"\\\\\\n]|\\\\.)*)"', 'm').exec(file); return m ? m[1] : ''; };
  const map = /^\s*map\s*=\s*(-?\d{1,4})/m.exec(file);
  const pages = /^\s*pages\s*=\s*\[\s*"((?:[^"\\]|\\.)*)"/m.exec(file);
  return {
    name: hubClean(q('name'), 40) || 'MISSION', requester: hubClean(q('requester'), 24) || '-',
    map: map ? Number(map[1]) : -1, own: /^\s*kit_/m.test(file) ? 1 : 0,
    units: (file.match(/^\s*(unit|ac_unit)\s*=/gm) || []).length, win: hubClean(q('win'), 24) || '-',
    summary: hubClean(pages ? pages[1] : '', 200),
  };
}
const hubScore = (r) => (r.votes * r.avg + 3 * 3) / (r.votes + 3);   // a few 5s don't beat many 4s
async function hubList(db, sort, page) {
  const st = await getSettings(db);
  const words = parseWords(st.words);
  const rows = (await db.prepare("SELECT code, body, created, approved, downloads FROM builds WHERE kind = 'mission' AND listed = 1 AND hidden = 0 ORDER BY created DESC LIMIT 2000").all()).results || [];
  const votes = (await db.prepare('SELECT code, AVG(stars) AS avg, COUNT(*) AS n FROM mission_ratings GROUP BY code').all()).results || [];
  const vote = Object.fromEntries(votes.map((v) => [v.code, v]));
  const now = Date.now();
  const list = [];
  for (const r of rows) {
    if (st.approval && !r.approved && r.created >= st.approval_since) continue;
    const cut = r.body.indexOf('\n%%\n');
    const file = r.body.slice(cut + 4);
    if (filterHit(file, words)) continue;
    const v = vote[r.code];
    list.push({ code: r.code, created: r.created, downloads: r.downloads || 0, avg: v ? Number(v.avg) : 0, votes: v ? Number(v.n) : 0, f: hubFacts(file) });
  }
  if (sort === 'top') list.sort((a, b) => hubScore(b) - hubScore(a) || b.votes - a.votes || b.created - a.created);
  else if (sort === 'played') list.sort((a, b) => b.downloads - a.downloads || b.created - a.created);
  const pages = Math.max(1, Math.ceil(list.length / HUB_PAGE));
  const pg = Math.min(Math.max(0, page | 0), pages - 1);
  let out = `#total ${list.length}\n#page ${pg}\n`;
  for (const r of list.slice(pg * HUB_PAGE, (pg + 1) * HUB_PAGE)) {
    const f = r.f;
    out += [r.code, f.name, f.requester, f.map, f.own, Math.round(r.avg * 10), r.votes, r.downloads,
      Math.floor((now - r.created) / 86400000), f.units, f.win, f.summary].join('\t') + '\n';
  }
  return out;
}
const stripPlayer = (body) => body.split(/\r?\n/).filter((l) => !/^\s*player\s*=/.test(l)).join('\n');

/* The owner's settings (kept in D1; defaults until first saved). */
async function getSettings(db) {
  const rows = (await db.prepare('SELECT k, v FROM settings').all()).results || [];
  const o = Object.fromEntries(rows.map((r) => [r.k, r.v]));
  return {
    words: o.words ?? DEFAULT_WORDS,
    report_limit: cleanInt(o.report_limit, 1, 100) ?? 3,
    approval: o.approval === '1' ? 1 : 0,
    approval_since: Number(o.approval_since || 0),
    ranks: o.ranks || '',
    ranks_at: Number(o.ranks_at || 0),
    bouts: o.bouts || '',
  };
}
/* Whether a build (row) is on the Community Arena list now. */
function inArena(row, st, words) {
  if (row.hidden) return false;
  if (st.approval && !row.approved && row.created >= st.approval_since) return false;
  return !filterHit(row.body, words);
}
/* The ranks uploaded by the ACR Ranker: "CODE RANK WINS LOSSES DRAWS" lines
 * -> [{code, rank, wins, losses, draws}] (bad lines skipped). */
function parseRanks(t) {
  const out = [];
  for (const line of String(t || '').split('\n')) {
    const m = /^\s*([A-Za-z0-9]{4}-?[A-Za-z0-9]{4})\s+(\d{1,4})\s+(\d{1,4})\s+(\d{1,4})\s+(\d{1,4})\s*$/.exec(line);
    if (!m) continue;
    const code = normaliseCode(m[1]);
    if (!code) continue;
    out.push({ code, rank: +m[2], wins: +m[3], losses: +m[4], draws: +m[5] });
    if (out.length >= RANKS_MAX) break;
  }
  return out;
}

/* The ranker's fights (live rankings): "BOUT CODE_A CODE_B WA WB D" lines
 * (or "CODE_A CODE_B WA WB D" as kept) -> [{a, b, wa, wb, d}] (bad lines skipped). */
function parseBouts(t, prefixed) {
  const out = [];
  const re = prefixed
    ? /^\s*BOUT\s+([A-Za-z0-9]{4}-?[A-Za-z0-9]{4})\s+([A-Za-z0-9]{4}-?[A-Za-z0-9]{4})\s+(\d)\s+(\d)\s+(\d)\s*$/
    : /^\s*([A-Za-z0-9]{4}-?[A-Za-z0-9]{4})\s+([A-Za-z0-9]{4}-?[A-Za-z0-9]{4})\s+(\d)\s+(\d)\s+(\d)\s*$/;
  for (const line of String(t || '').split('\n')) {
    const m = re.exec(line);
    if (!m) continue;
    const a = normaliseCode(m[1]), b = normaliseCode(m[2]);
    if (!a || !b || a === b) continue;
    out.push({ a, b, wa: +m[3], wb: +m[4], d: +m[5] });
    if (out.length >= RANKS_MAX) break;
  }
  return out;
}
const boutLine = (x) => `${x.a} ${x.b} ${x.wa} ${x.wb} ${x.d}`;
/* New fights first, then the kept ones; a pair once (its newest fight). */
function mergeBouts(fresh, kept) {
  const out = [], seen = new Set();
  for (const x of fresh.concat(kept)) {
    const k = [x.a, x.b].sort().join(' ');
    if (seen.has(k)) continue;
    seen.add(k);
    out.push(x);
    if (out.length >= BOUTS_MAX) break;
  }
  return out;
}

/* ---- Community Arena entries (AI pilot training, docs/AI-PILOT.md) ----
 * The pilot's numbers and their ranges: the same as the game's
 * (src/gen1/acr_gen1_pilot.c k_fields; relay/test.mjs checks every one). */
const PILOT_FORMAT = 1;
const PILOT_FIELDS = [
  ['react_ms', 60, 700], ['react_spread', 0, 400], ['aim_err', 0, 300],
  ['dist', 300, 9000], ['dist_blade', 300, 9000], ['band', 50, 2000], ['lively', 0, 100],
  ['strafe_flip', 0, 100], ['strafe_ms', 200, 8000], ['strafe_spread', 0, 4000], ['strafe_right', 0, 100],
  ['dodge', 0, 100], ['dodge_ms', 50, 2000], ['dodge_spread', 0, 2000], ['dodge_hop', 0, 100],
  ['dash', 0, 100], ['dash_gap', 0, 6000], ['dash_ms', 50, 3000], ['dash_spread', 0, 3000],
  ['hop', 0, 100], ['hop_ms', 50, 3000], ['hop_spread', 0, 3000],
  ['chase_hop', 0, 100], ['chase_height', 0, 3000], ['chase_ms', 50, 3000], ['chase_spread', 0, 3000],
  ['reserve', 0, 90], ['reserve_blade', 0, 1], ['boost_floor', 0, 90],
  ['missile_bias', -50, 50], ['gun_bias', -50, 50], ['cannon_bias', -60, 40], ['stay_bonus', 0, 40],
  ['lock_wait', 0, 100], ['missile_locks', 0, 100], ['fire_missile', 0, 100], ['fire_gun', 0, 100], ['fire_rocket', 0, 100],
  ['plant_ms', 200, 6000], ['plant_spread', 0, 6000],
  ['blade', 0, 100], ['blade_reach', 200, 1500], ['blade_cone', 50, 1024], ['blade_wait', 0, 3000],
  ['hurt_ms', 0, 5000],
  ['missile_react_ms', 0, 3000], ['sight_ms', 0, 3000], ['waste', 0, 100], ['overdrain', 0, 100],
  ['ahead_push', -3000, 3000], ['behind_push', -3000, 3000],
  ['retreat_ap', 0, 90], ['retreat_dist', 0, 5000], ['cover', 0, 100],
  ['open_ms', 0, 5000], ['open_move', -1, 1], ['open_strafe', -1, 1], ['open_boost', 0, 1], ['open_hop', 0, 1],
];
// weapon habits: part 0..255, distance 0..9000, bias -50..50, fire 0..100
const PILOT_WEAPONS = ['weapon_arms', 'weapon_hand', 'weapon_back_l', 'weapon_back_r', 'weapon_blade'];
const WEAPON_RANGES = [[0, 255], [0, 9000], [-50, 50], [0, 100]];
const PHRASE_FORMATS = [0, 1];   // 0: no profile lines (from before the lists); 1: the game's phrase list 1

/* The written profile (step 4, docs/AI-PILOT.md): an entry's phrase_format 1
 * picks are phrase numbers from the game's list (src/gen1/acr_gen1_profile.c).
 * The relay keeps what it needs to check them: each phrase's trait, kind
 * (0 the style line, first; 1 a strength) and length, and each trait's rules
 * on the uploaded pilot's numbers (every rule must hold). relay/test.mjs
 * reads both tables from the C file and compares: KEEP IN STEP. Fields as
 * the pilot's, plus `range` (dist_blade with a weapon_blade habit, else dist)
 * and `blade_on` (1 with a weapon_blade habit). Trait 23 (well-rounded) has
 * no rules: always allowed. */
const PROFILE_CHARS = 100;    // the text's most characters (ACR_GEN1_PROFILE_CHARS)
const PROFILE_MAX = 4;        // most lines (ACR_GEN1_PROFILE_MAX)
const TRAIT_RULES = [
  [1, 'range', 'LE', 1300],
  [2, 'range', 'GE', 1301],
  [2, 'range', 'LE', 3199],
  [3, 'range', 'GE', 3200],
  [4, 'hop', 'GE', 15],
  [5, 'blade', 'GE', 45],
  [5, 'blade_on', 'EQ', 1],
  [6, 'react_ms', 'LE', 170],
  [7, 'aim_err', 'LE', 40],
  [8, 'dodge', 'GE', 55],
  [9, 'strafe_ms', 'LE', 1100],
  [10, 'lock_wait', 'GE', 100],
  [11, 'missile_locks', 'GE', 75],
  [12, 'fire_gun', 'GE', 80],
  [13, 'fire_missile', 'GE', 85],
  [14, 'ahead_push', 'LE', -400],
  [15, 'behind_push', 'LE', -400],
  [16, 'behind_push', 'GE', 400],
  [17, 'band', 'LE', 250],
  [18, 'dash', 'GE', 65],
  [19, 'reserve', 'GE', 40],
  [19, 'overdrain', 'LE', 10],
  [20, 'retreat_ap', 'GE', 1],
  [21, 'cover', 'GE', 20],
  [22, 'open_move', 'EQ', 1],
  [22, 'open_ms', 'GE', 1500],
];
const PHRASES = {
  1: [1, 0, 46], 2: [1, 0, 39], 3: [1, 0, 36], 4: [2, 0, 42], 5: [2, 0, 46], 6: [2, 0, 44],
  7: [3, 0, 46], 8: [3, 0, 35], 9: [3, 0, 49], 10: [4, 0, 44], 11: [4, 0, 45], 12: [4, 0, 48],
  13: [5, 0, 48], 14: [5, 0, 46], 15: [5, 0, 48], 16: [4, 1, 27], 17: [4, 1, 19], 18: [4, 1, 25],
  19: [5, 1, 31], 20: [5, 1, 27], 21: [5, 1, 29], 22: [6, 1, 21], 23: [6, 1, 24], 24: [6, 1, 21],
  25: [7, 1, 33], 26: [7, 1, 39], 27: [7, 1, 37], 28: [8, 1, 42], 29: [8, 1, 20], 30: [8, 1, 36],
  31: [9, 1, 33], 32: [9, 1, 36], 33: [9, 1, 38], 34: [10, 1, 37], 35: [10, 1, 36], 36: [10, 1, 27],
  37: [11, 1, 36], 38: [11, 1, 38], 39: [11, 1, 38], 40: [12, 1, 37], 41: [12, 1, 29], 42: [12, 1, 35],
  43: [13, 1, 26], 44: [13, 1, 31], 45: [13, 1, 33], 46: [14, 1, 24], 47: [14, 1, 41], 48: [14, 1, 33],
  49: [15, 1, 27], 50: [15, 1, 37], 51: [15, 1, 35], 52: [16, 1, 48], 53: [16, 1, 39], 54: [16, 1, 24],
  55: [17, 1, 42], 56: [17, 1, 37], 57: [17, 1, 40], 58: [18, 1, 26], 59: [18, 1, 32], 60: [18, 1, 34],
  61: [19, 1, 25], 62: [19, 1, 28], 63: [19, 1, 31], 64: [20, 1, 35], 65: [20, 1, 28], 66: [20, 1, 30],
  67: [21, 1, 24], 68: [21, 1, 27], 69: [21, 1, 34], 70: [22, 1, 33], 71: [22, 1, 32], 72: [22, 1, 28],
  73: [23, 1, 29], 74: [23, 1, 35], 75: [23, 1, 36],
};

/* Format 1 picks (`list`: the text inside "phrases = [...]") against the
 * entry's [pilot] text: 1 to 4 known numbers, the style line first and
 * strengths after it, no trait twice, at most 100 characters, and every
 * trait one this pilot has (the game's acr_gen1_profile_check, less the
 * box's word wrap, which only the game knows). */
function profileOk(list, pilot) {
  const nums = list.split(',').map((x) => x.trim());
  if (nums.length < 1 || nums.length > PROFILE_MAX || nums.some((x) => !/^\d{1,5}$/.test(x))) return false;
  const val = (k) => { const m = new RegExp('^\\s*' + k + '\\s*=\\s*(-?\\d{1,6})\\s*(#.*)?$', 'm').exec(pilot); return m ? Number(m[1]) : null; };
  const bladeOn = /^\s*weapon_blade\s*=\s*\[/m.test(pilot) ? 1 : 0;
  const field = (f) => f === 'blade_on' ? bladeOn : f === 'range' ? val(bladeOn ? 'dist_blade' : 'dist') : val(f);
  const holds = (t) => TRAIT_RULES.filter((r) => r[0] === t).every(([, f, op, v]) => {
    const x = field(f);
    return x !== null && (op === 'LE' ? x <= v : op === 'GE' ? x >= v : x === v);
  });
  const seen = new Set();
  let chars = -1;
  for (let i = 0; i < nums.length; i++) {
    const p = PHRASES[Number(nums[i])];
    if (!p || p[1] !== (i ? 1 : 0) || seen.has(p[0]) || !holds(p[0])) return false;
    seen.add(p[0]);
    chars += p[2] + 1;
  }
  return chars <= PROFILE_CHARS;
}

/* An entry's checks. -> { error, status } or { fights, buildId, playerId }. */
function checkArenaEntry(body) {
  const bad = (status, error) => ({ status, error });
  if (!/^ACRARENA 1\r?\n/.test(body)) return bad(400, 'not an arena entry');
  const b = body.indexOf('\nACRBUILD');
  const pi = body.indexOf('\n[pilot]');
  if (b < 0 || pi < 0 || pi > b) return bad(400, 'not an arena entry');
  const head = body.slice(0, pi), pilot = body.slice(pi + 9, b), build = body.slice(b + 1);
  const num = (t, k) => { const m = new RegExp('^\\s*' + k + '\\s*=\\s*(-?\\d{1,6})\\s*(#.*)?$', 'm').exec(t); return m ? Number(m[1]) : null; };
  const pm = /^\s*player\s*=\s*"?([0-9a-fA-F]{16})"?\s*$/m.exec(head);
  if (!pm) return bad(400, 'no player id');
  if (num(head, 'pilot_format') !== PILOT_FORMAT) return bad(400, 'unknown pilot format');
  const phraseFormat = num(head, 'phrase_format');
  if (!PHRASE_FORMATS.includes(phraseFormat)) return bad(400, 'unknown phrase format');
  const ph = /^\s*phrases\s*=\s*\[([^\]\n]*)\]/m.exec(head);
  if (!ph || (phraseFormat === 0 && ph[1].trim() !== '')) return bad(400, 'bad profile lines');
  if (phraseFormat === 1 && !profileOk(ph[1], pilot)) return bad(400, 'bad profile lines');
  // The stages the pilot has fight data for (2026-12-05, optional): a challenge
  // offers only these. Stage ids 0-99, each once, at most 32.
  const sm = /^\s*stages\s*=\s*(.*)$/m.exec(head);
  if (sm) {
    const st = /^\[([^\]\n]*)\]\s*$/.exec(sm[1].trim());
    if (!st) return bad(400, 'bad stages');
    const ids = st[1].trim() === '' ? [] : st[1].split(',').map((x) => x.trim());
    if (ids.length > ARENA_STAGES || ids.some((x) => !/^\d{1,2}$/.test(x)) || new Set(ids.map(Number)).size !== ids.length)
      return bad(400, 'bad stages');
  }
  const fights = num(head, 'fights');
  if (fights === null || fights < 0) return bad(400, 'no fight count');
  if (fights < ARENA_MIN_FIGHTS) return bad(403, 'not enough fights');
  if (num(pilot, 'format') !== PILOT_FORMAT) return bad(400, 'unknown pilot format');
  for (const [k, lo, hi] of PILOT_FIELDS) {
    const v = num(pilot, k);
    if (v === null || v < lo || v > hi) return bad(400, 'pilot out of range');
  }
  for (const k of PILOT_WEAPONS) {
    const m = new RegExp('^\\s*' + k + '\\s*=\\s*\\[([^\\]\\n]*)\\]', 'm').exec(pilot);
    if (!m) continue;
    const v = m[1].split(',').map((x) => x.trim());
    if (v.length !== 4 || v.some((x, i) => !/^-?\d{1,5}$/.test(x) || +x < WEAPON_RANGES[i][0] || +x > WEAPON_RANGES[i][1]))
      return bad(400, 'pilot out of range');
  }
  if (!/^ACRBUILD 1\r?\n/.test(build) || !/^\[build\]/m.test(build)) return bad(400, 'no build');
  const im = /^id\s*=\s*(\d{1,10})\s*$/m.exec(build);
  if (!im || !/^\s*parts\s*=\s*\[/m.test(build)) return bad(400, 'no build');
  return { fights, buildId: im[1], playerId: pm[1].toLowerCase() };
}

/* ---- ghost pilots' emblem pictures (2026-12-16) ----
 * The game's packed emblem (src/net/acr_emblem_wire.h): "EW", version 1,
 * side (0 = 64, 1 = 128), smooth (0/1), colours - 1, the RGBA palette, then
 * runs of palette indexes (c < 128: c + 1 copies of the next byte; c >= 128:
 * c - 127 single bytes). Unpacked here in full so only a whole, well-formed
 * picture is kept. -> { side, colours } or null. */
function emblemWireOk(b) {
  if (!b || b.length < 6 || b.length > MAX_EMBLEM_WIRE || b[0] !== 0x45 || b[1] !== 0x57 || b[2] !== 1 || b[3] > 1 || b[4] > 1) return null;
  const side = b[3] ? 128 : 64, colours = b[5] + 1;
  let i = 6 + colours * 4, px = 0;
  if (i > b.length) return null;
  while (px < side * side) {
    if (i >= b.length) return null;
    const c = b[i++];
    if (c < 128) {
      if (i >= b.length || b[i] >= colours) return null;
      i++; px += c + 1;
    } else {
      const n = c - 127;
      if (i + n > b.length) return null;
      for (let k = 0; k < n; k++) if (b[i + k] >= colours) return null;
      i += n; px += n;
    }
    if (px > side * side) return null;
  }
  return i === b.length ? { side, colours } : null;
}
function emblemCheck(b) {   // acr_emblem_wire_check: FNV-1a, never 0
  let h = 2166136261;
  for (const x of b) h = Math.imul(h ^ x, 16777619) >>> 0;
  return h || 1;
}
/* An entry's emblem_picture line, taken out: -> { body, b64, check } or
 * { error } (no line: b64 null). Only in the head (before [pilot]). */
function takeEmblem(body) {
  const pi = body.indexOf('\n[pilot]');
  const head = pi < 0 ? body : body.slice(0, pi + 1), tail = pi < 0 ? '' : body.slice(pi + 1);
  const re = /^emblem_picture[ \t]*=[ \t]*"?([^"\n]*)"?[ \t]*\n/m, listed = /^emblem_pic[ \t]*=.*\n/m;
  const m = re.exec(head);
  if (!m) return { body: head.replace(listed, '') + tail, b64: null, check: 0 };   // (only the relay names a picture)
  const b64 = m[1].trim();
  let bytes = null;
  if (/^[A-Za-z0-9+/]+={0,2}$/.test(b64) && b64.length % 4 === 0 && b64.length <= Math.ceil(MAX_EMBLEM_WIRE / 3) * 4) {
    try { bytes = Uint8Array.from(atob(b64), (c) => c.charCodeAt(0)); } catch (e) { bytes = null; }
  }
  if (!bytes || !emblemWireOk(bytes)) return { error: 'bad emblem picture' };
  const check = emblemCheck(bytes);
  const line = 'emblem_pic = "' + check.toString(16).padStart(8, '0') + '"\n';
  return { body: head.replace(listed, '').replace(re, line) + tail, b64, check };
}

/* The players (hashes) with an AI pilot entry. */
async function enteredPlayers(db) {
  return new Set(((await db.prepare(
    "SELECT player_hash FROM builds WHERE kind = 'arena' AND player_hash IS NOT NULL").all()).results || []).map((x) => x.player_hash));
}

/* The Community Arena list: newest first, at most COMMUNITY_MAX; the ranks
 * of the builds in it first, as comment lines. AI pilot entries, and the
 * shared builds that were in it before step 4 of AI pilot training
 * (2026-12-03; kind NULL): a build shared since (kind 'share') is never in
 * it, and a player with an AI pilot entry has only that one (their older
 * shared builds stay importable by code). */
async function communityList(db, now) {
  const st = await getSettings(db);
  const words = parseWords(st.words);
  const rows = (await db.prepare(
    'SELECT code, body, created, approved, hidden, kind, player_hash FROM builds WHERE hidden = 0 ORDER BY created DESC, rowid DESC LIMIT 1000'
  ).all()).results || [];
  const entered = await enteredPlayers(db);
  const out = [], codes = new Set();
  for (const r of rows) {
    if (!inArena(r, st, words)) continue;
    if (r.kind === 'share' || r.kind === 'mission') continue;   // shared since step 4 (2026-12-03): importable by code, never in the arena
    if (r.kind !== 'arena' && r.player_hash && entered.has(r.player_hash)) continue;   // the player's AI pilot entry stands for them
    out.push('code=' + r.code + '\n' + stripPlayer(r.body).replace(/\n*$/, '\n'));
    codes.add(r.code);
    if (out.length >= COMMUNITY_MAX) break;
  }
  // Listed entries are in use: keep them from the year-unused clean-up (2026-12-19 relay hardening).
  if (now && codes.size) {
    const list = [...codes];
    await db.prepare(`UPDATE builds SET fetched = ? WHERE fetched < ? AND code IN (${list.map(() => '?').join(',')})`)
      .bind(now, now - 24 * 3600 * 1000, ...list).run();
  }
  let head = '';
  const ranks = parseRanks(st.ranks).filter((x) => codes.has(x.code));
  if (ranks.length) {
    head = '#ranked ' + new Date(st.ranks_at || 0).toISOString() + '\n' +
      ranks.map((x) => `#rank ${x.code} ${x.rank} ${x.wins} ${x.losses} ${x.draws}`).join('\n') + '\n';
    const bouts = parseBouts(st.bouts, false).filter((x) => codes.has(x.a) && codes.has(x.b)).slice(0, BOUTS_LISTED);
    if (bouts.length) head += bouts.map((x) => '#bout ' + boutLine(x)).join('\n') + '\n';
  }
  return head + out.join('%%\n');
}

async function isBanned(db, playerHash, ip, now) {
  const row = await db.prepare('SELECT 1 AS x FROM bans WHERE (player_hash IS NOT NULL AND player_hash = ?) OR (ip = ? AND at > ?) LIMIT 1')
    .bind(playerHash || '-', ip, now - IP_BAN_MS).first();
  return !!row;
}

/* A home that reports a build; enough different homes hide it. */
async function reportBuild(db, code, ip, why, now) {
  const row = await db.prepare('SELECT hidden, cleared FROM builds WHERE code = ?').bind(code).first();
  if (!row || row.hidden) return 'gone';
  const n = await db.prepare('SELECT COUNT(*) AS n FROM reports WHERE ip = ? AND at > ?').bind(ip, now - 24 * 3600 * 1000).first();
  if (n && n.n >= MAX_REPORTS_PER_IP_DAY) return 'busy';
  try {
    await db.prepare('INSERT INTO reports (code, ip, at, why) VALUES (?,?,?,?)').bind(code, ip, now, String(why || '').slice(0, 60)).run();
  } catch (e) { return 'ok'; }   // this home already reported it: no second vote
  const st = await getSettings(db);
  const c = await db.prepare('SELECT COUNT(*) AS n FROM reports WHERE code = ? AND at > ?').bind(code, row.cleared || 0).first();
  if (c && c.n >= st.report_limit)
    await db.prepare("UPDATE builds SET hidden = 1, why = 'reports' WHERE code = ? AND hidden = 0").bind(code).run();
  return 'ok';
}

// ---- the owner's routes: /v1/admin/... (JSON) ----

const json = (o, status = 200) => new Response(JSON.stringify(o), {
  status, headers: { 'content-type': 'application/json; charset=utf-8', 'cache-control': 'no-store' },
});

/* The owner's key, with a limit on wrong guesses from one home. */
async function adminOk(db, request, env, ip, now) {
  const admin = env.ADMIN_KEY || '';
  const given = request.headers.get('x-acr-admin') || '';
  const fails = await db.prepare('SELECT COUNT(*) AS n FROM admin_fails WHERE ip = ? AND at > ?').bind(ip, now - 3600 * 1000).first();
  if (fails && fails.n >= ADMIN_FAILS_PER_HOUR) return 'wait';
  if (admin.length >= 16 && given.length === admin.length && (await sha256(given)) === (await sha256(admin))) return 'ok';
  await db.batch([
    db.prepare('DELETE FROM admin_fails WHERE at < ?').bind(now - 3600 * 1000),
    db.prepare('INSERT INTO admin_fails (ip, at) VALUES (?,?)').bind(ip, now),
  ]);
  return admin.length >= 16 ? 'key' : 'unset';
}

/* A name the owner types: as the game's HUD font shows it, at most 19. */
const ownerName = (s) => String(s || '').toUpperCase().replace(/[^A-Z0-9 .'\-]/g, '').replace(/\s+/g, ' ').trim().slice(0, 19);
/* The build file with `key = "value"` set (added after [build] if missing). */
function setName(body, key, value) {
  const re = new RegExp('^(\\s*' + key + '\\s*=\\s*)"[^"\\n]*"', 'm');
  if (re.test(body)) return body.replace(re, (m, a) => a + '"' + value + '"');
  return body.replace(/^\[build\][^\n]*\n/m, (m) => m + key.padEnd(10) + ' = "' + value + '"\n');
}
/* The owner's names put over a build file (a re-upload keeps them). */
function applyRename(body, renamed) {
  let r;
  try { r = renamed ? JSON.parse(renamed) : null; } catch (e) { r = null; }
  if (!r) return body;
  return setName(setName(body, 'ac_name', r.ac), 'pilot_name', r.pilot);
}

/* One build as the admin page shows it. */
function adminRow(r, st, words, reports, banned, entered) {
  const names = buildNames(r.body);
  const hit = filterHit(r.body, words);
  const pm = /^\s*parts\s*=\s*\[([^\]]*)\]/m.exec(r.body);
  let status = 'arena';
  if (r.hidden) status = 'hidden';
  else if (hit) status = 'filtered';
  else if (r.kind === 'share' || (r.kind !== 'arena' && entered && r.player_hash && entered.has(r.player_hash))) status = 'shared';   // code only
  else if (st.approval && !r.approved && r.created >= st.approval_since) status = 'waiting';
  const fm = /^\s*fights\s*=\s*(\d+)/m.exec(r.body);
  return {
    kind: r.kind === 'arena' ? 'arena' : r.kind === 'mission' ? 'mission' : 'share', fights: r.kind === 'arena' && fm ? Number(fm[1]) : 0,
    code: r.code, ac: names.ac_name || (r.kind === 'mission' ? names.name || 'MISSION' : ''), pilot: names.pilot_name || '', emblem: names.emblem || '',
    parts: pm ? pm[1].trim() : '', created: r.created, fetched: r.fetched, hidden: r.hidden ? 1 : 0, why: r.why || '',
    approved: r.approved ? 1 : 0, reports: reports || 0, filtered: hit ? hit.word : '', banned: banned ? 1 : 0, status,
    listed: r.listed ? 1 : 0, downloads: r.downloads || 0,   // mission hub (2026-12-17)
    picture: r.emblem || '',   // ghost pilots (2026-12-16): its emblem picture, base64 of the packed bytes
    renamed: (() => { try { const x = r.renamed ? JSON.parse(r.renamed) : null; return x ? { was_ac: x.was_ac, was_pilot: x.was_pilot } : null; } catch (e) { return null; } })(),
  };
}

async function handleAdmin(request, env, db, p, url, ip, now) {
  const who = await adminOk(db, request, env, ip, now);
  if (who === 'wait') return json({ error: 'too many wrong keys: wait an hour' }, 429);
  if (who === 'unset') return json({ error: 'the relay has no ADMIN_KEY secret yet' }, 403);
  if (who !== 'ok') return json({ error: 'wrong key' }, 403);
  const st = await getSettings(db);
  const words = parseWords(st.words);
  const route = p.slice(2).join('/');

  if (route === 'check' && request.method === 'GET') return json({ ok: 1 });

  // The ACR Ranker's standings (docs/RANKINGS.md): replaces the last upload.
  if (route === 'ranks' && request.method === 'POST') {
    const body = await request.text();
    if (body.length > 64 * 1024) return json({ error: 'too big' }, 413);
    const ranks = parseRanks(body);
    const keep = ranks.map((x) => `${x.code} ${x.rank} ${x.wins} ${x.losses} ${x.draws}`).join('\n');
    const put = (k, v) => db.prepare('INSERT INTO settings (k, v) VALUES (?, ?) ON CONFLICT (k) DO UPDATE SET v = excluded.v').bind(k, String(v));
    const fresh = parseBouts(body, true);
    const batch = [put('ranks', keep), put('ranks_at', now)];
    if (fresh.length) batch.push(put('bouts', mergeBouts(fresh, parseBouts(st.bouts, false)).map(boutLine).join('\n')));
    await db.batch(batch);
    return json({ ok: 1, count: ranks.length, bouts: fresh.length });
  }
  if (route === 'ranks' && request.method === 'GET') return json({ ranks: parseRanks(st.ranks), at: st.ranks_at });

  if (route === 'stats' && request.method === 'GET') {
    const rows = (await db.prepare('SELECT code, body, created, approved, hidden, cleared, kind, player_hash FROM builds').all()).results || [];
    const rep = await reportCounts(db);
    const entered = await enteredPlayers(db);
    const o = { total: rows.length, arena: 0, waiting: 0, filtered: 0, hidden: 0, shared: 0, reported: 0 };
    for (const r of rows) {
      const a = adminRow(r, st, words, rep[r.code], 0, entered);
      o[a.status === 'arena' ? 'arena' : a.status]++;
      if (a.reports && !r.hidden) o.reported++;
    }
    o.arena = Math.min(o.arena, COMMUNITY_MAX);
    o.bans = ((await db.prepare('SELECT COUNT(*) AS n FROM bans').first()) || {}).n || 0;
    return json(o);
  }

  if (route === 'builds' && request.method === 'GET') {
    const view = url.searchParams.get('view') || 'all';
    const q = (url.searchParams.get('q') || '').trim().toUpperCase();
    const limit = cleanInt(url.searchParams.get('limit') || '50', 1, 200) || 50;
    const offset = cleanInt(url.searchParams.get('offset') || '0', 0, 100000) || 0;
    let rows = (await db.prepare('SELECT code, body, created, fetched, approved, hidden, why, cleared, player_hash, renamed, kind, listed, downloads, emblem FROM builds ORDER BY created DESC, rowid DESC LIMIT 5000').all()).results || [];
    const rep = await reportCounts(db);
    const bannedPlayers = new Set(((await db.prepare('SELECT player_hash FROM bans WHERE player_hash IS NOT NULL').all()).results || []).map((b) => b.player_hash));
    const entered = await enteredPlayers(db);
    let list = rows.map((r) => adminRow(r, st, words, rep[r.code], r.player_hash && bannedPlayers.has(r.player_hash), entered));
    if (view === 'reported') list = list.filter((a) => a.reports > 0 && !a.hidden || a.why === 'reports').sort((a, b) => b.reports - a.reports);
    else if (view !== 'all') list = list.filter((a) => a.status === view);
    if (q) list = list.filter((a) => (a.code + ' ' + a.ac + ' ' + a.pilot + ' ' + a.emblem).toUpperCase().includes(q));
    return json({ total: list.length, rows: list.slice(offset, offset + limit) });
  }

  const bm = /^builds\/([A-Za-z0-9-]+)(?:\/([a-z]+))?$/.exec(route);
  if (bm) {
    const code = normaliseCode(bm[1]);
    const row = code && await db.prepare('SELECT code, body, created, fetched, approved, hidden, why, cleared, player_hash, ip, renamed, kind, listed, downloads, emblem FROM builds WHERE code = ?').bind(code).first();
    if (!row) return json({ error: 'no such build' }, 404);
    const action = bm[2] || '';
    if (!action && request.method === 'GET') {
      const reps = (await db.prepare('SELECT at, why FROM reports WHERE code = ? ORDER BY at DESC LIMIT 50').bind(code).all()).results || [];
      const rep = reps.filter((x) => x.at > (row.cleared || 0)).length;
      return json({ ...adminRow(row, st, words, rep, 0, await enteredPlayers(db)), body: stripPlayer(row.body), report_list: reps });
    }
    if (request.method !== 'POST') return json({ error: 'not found' }, 404);
    if (action === 'rename') {   // body: {"ac": "...", "pilot": "..."}
      let o;
      try { o = JSON.parse(await request.text()); } catch (e) { return json({ error: 'bad names' }, 400); }
      const ac = ownerName(o.ac), pilot = ownerName(o.pilot);
      if (!ac || !pilot) return json({ error: "names can't be empty (letters, digits, space . ' - only)" }, 400);
      const names = buildNames(row.body);
      let old = null;
      try { old = row.renamed ? JSON.parse(row.renamed) : null; } catch (e) { old = null; }
      const r = { ac, pilot, was_ac: old ? old.was_ac : names.ac_name || '', was_pilot: old ? old.was_pilot : names.pilot_name || '' };
      await db.prepare('UPDATE builds SET body = ?, renamed = ? WHERE code = ?').bind(applyRename(row.body, JSON.stringify(r)), JSON.stringify(r), code).run();
      return json({ ok: 1, ac, pilot, filtered: filterHit(applyRename(row.body, JSON.stringify(r)), words) ? 1 : 0 });
    }
    if (action === 'nopicture')   // its emblem picture only (ghost pilots, 2026-12-16): the entry stays
      await db.prepare('UPDATE builds SET emblem = NULL, body = ? WHERE code = ?').bind(row.body.replace(/^emblem_pic\s*=.*\n/m, ''), code).run();
    else if (action === 'hide') await db.prepare("UPDATE builds SET hidden = 1, why = 'owner' WHERE code = ?").bind(code).run();
    else if (action === 'show') await db.prepare('UPDATE builds SET hidden = 0, why = NULL, cleared = ? WHERE code = ?').bind(now, code).run();
    else if (action === 'approve') await db.prepare('UPDATE builds SET approved = 1, hidden = 0, why = NULL, cleared = ? WHERE code = ?').bind(now, code).run();
    else if (action === 'delete') await db.batch([
      db.prepare('DELETE FROM builds WHERE code = ?').bind(code),
      db.prepare('DELETE FROM reports WHERE code = ?').bind(code),
    ]);
    else if (action === 'ban') {
      const names = buildNames(row.body);
      const batch = [db.prepare('INSERT INTO bans (player_hash, ip, at, code, ac, pilot, note) VALUES (?,?,?,?,?,?,?)')
        .bind(row.player_hash || null, row.ip || null, now, code, names.ac_name || '', names.pilot_name || '', 'from the admin page')];
      if (row.player_hash) batch.push(db.prepare("UPDATE builds SET hidden = 1, why = 'ban' WHERE player_hash = ?").bind(row.player_hash));
      else batch.push(db.prepare("UPDATE builds SET hidden = 1, why = 'ban' WHERE code = ?").bind(code));
      await db.batch(batch);
    } else return json({ error: 'unknown action' }, 404);
    return json({ ok: 1 });
  }

  if (route === 'bans' && request.method === 'GET') {
    const rows = (await db.prepare('SELECT id, at, code, ac, pilot, ip FROM bans ORDER BY at DESC LIMIT 500').all()).results || [];
    return json({ rows: rows.map((b) => ({ id: b.id, at: b.at, code: b.code, ac: b.ac, pilot: b.pilot, home_blocked: b.ip && b.at > now - IP_BAN_MS ? 1 : 0 })) });
  }
  const lm = /^bans\/(\d+)\/lift$/.exec(route);
  if (lm && request.method === 'POST') {
    const b = await db.prepare('SELECT player_hash FROM bans WHERE id = ?').bind(Number(lm[1])).first();
    if (!b) return json({ error: 'no such ban' }, 404);
    const batch = [db.prepare('DELETE FROM bans WHERE id = ?').bind(Number(lm[1]))];
    if (b.player_hash) batch.push(db.prepare("UPDATE builds SET hidden = 0, why = NULL, cleared = ? WHERE player_hash = ? AND why = 'ban'").bind(now, b.player_hash));
    await db.batch(batch);
    return json({ ok: 1 });
  }

  if (route === 'settings' && request.method === 'GET') {
    return json({ words: st.words, report_limit: st.report_limit, approval: st.approval, default_words: DEFAULT_WORDS });
  }
  if (route === 'settings' && request.method === 'POST') {
    let o;
    try { o = JSON.parse(await request.text()); } catch (e) { return json({ error: 'bad settings' }, 400); }
    const batch = [];
    const put = (k, v) => batch.push(db.prepare('INSERT INTO settings (k, v) VALUES (?, ?) ON CONFLICT (k) DO UPDATE SET v = excluded.v').bind(k, String(v)));
    if (typeof o.words === 'string') put('words', o.words.slice(0, 20000));
    if (o.report_limit !== undefined) {
      const n = cleanInt(String(o.report_limit), 1, 100);
      if (n === null) return json({ error: 'report limit: 1 to 100' }, 400);
      put('report_limit', n);
    }
    if (o.approval !== undefined) {
      const on = o.approval ? 1 : 0;
      put('approval', on);
      if (on && !st.approval) put('approval_since', now);   // builds already there stay; new ones wait
    }
    if (batch.length) await db.batch(batch);
    return json({ ok: 1 });
  }
  if (route === 'test-name' && request.method === 'POST') {   // the page's "try a name" box
    const name = (await request.text()).slice(0, 100);
    return json({ hit: wordHit(name, words) || '' });
  }
  return json({ error: 'not found' }, 404);
}

/* Reports per build, counting only those after the owner last cleared it. */
async function reportCounts(db) {
  const rows = (await db.prepare(
    'SELECT r.code AS code, COUNT(*) AS n FROM reports r JOIN builds b ON b.code = r.code WHERE r.at > COALESCE(b.cleared, 0) GROUP BY r.code'
  ).all()).results || [];
  return Object.fromEntries(rows.map((r) => [r.code, r.n]));
}

const clientIp = (request) => request.headers.get('cf-connecting-ip') || request.headers.get('x-real-ip') || '0.0.0.0';

/* Made-up player ids (2026-12-19 relay hardening): a home may post as at
 * most PLAYERS_PER_HOME_DAY different players a day, so one PC can't fill a
 * leaderboard by inventing ids. Ids it already used today stay welcome. */
async function homePlayerOk(db, table, ip, playerHash, since) {
  const seen = await db.prepare(`SELECT 1 AS x FROM ${table} WHERE ip = ? AND player_hash = ? AND at > ? LIMIT 1`).bind(ip, playerHash, since).first();
  if (seen) return true;
  const n = await db.prepare(`SELECT COUNT(DISTINCT player_hash) AS n FROM ${table} WHERE ip = ? AND at > ?`).bind(ip, since).first();
  return !(n && n.n >= PLAYERS_PER_HOME_DAY);
}

/* A lobby address (2026-12-19 relay hardening): the public IP comes from the
 * connection, not the caller, so nobody can point players at someone else's
 * machine. The port stays the caller's (their STUN answer). Left as given when
 * the connection is not a public IPv4 address (IPv6 homes, local tests). */
function connAddr(addr, ip) {
  const m = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/.exec(ip || '');
  if (!m) return addr;
  const [a, b] = [Number(m[1]), Number(m[2])];
  if (a === 10 || a === 127 || a === 0 || (a === 192 && b === 168) || (a === 172 && b >= 16 && b <= 31) || (a === 100 && b >= 64 && b <= 127) || (a === 169 && b === 254)) return addr;
  return ip + addr.slice(addr.lastIndexOf(':'));
}

/* List answers kept for LIST_CACHE_MS (2026-12-19 relay hardening): the
 * Community Arena, mission hub and news lists scan up to 2,000 rows. Any
 * write request clears it, so a player sees their own change at once. */
const listCache = new Map();
async function cachedList(key, now, make) {
  const hit = listCache.get(key);
  if (hit && now - hit.at < LIST_CACHE_MS) return hit.text;
  const t = await make();
  if (listCache.size > 200) listCache.clear();
  listCache.set(key, { at: now, text: t });
  return t;
}

async function ownLobby(db, request, id) {
  const key = request.headers.get('x-acr-key') || '';
  const row = await db.prepare('SELECT key_hash FROM lobbies WHERE id = ?').bind(id).first();
  if (!row) return 'gone';
  if (!key || (await sha256(key)) !== row.key_hash) return 'key';
  return 'ok';
}

/* Mission results (factions stage 2). Sanity checks and limits first: the game
 * can be modified, so nothing here is trusted beyond what it can't hurt. */
async function handleResults(request, db, p, ip, now) {
  const day = now - 24 * 3600 * 1000;
  if (p.length === 2 && request.method === 'POST') {
    const body = await request.text();
    if (body.length > 1024) return fail(413, 'too big');
    const f = parseLines(body);
    if (!/^[0-9a-fA-F]{16}$/.test(f.player || '')) return fail(400, 'no player id');
    const mission = String(f.mission || '').toUpperCase();
    if (!RESULT_MISSION.test(mission)) return fail(400, 'mission not counted');
    // (a `side`, `client` or `against` from games of 2026-12-12..16 is ignored: factions were removed)
    if (f.cleared !== '0' && f.cleared !== '1') return fail(400, 'bad result');
    const int = (v, lo, hi) => /^\d{1,7}$/.test(v || '') && Number(v) >= lo && Number(v) <= hi ? Number(v) : null;
    const time = int(f.time_ms, 0, 3600000), ap = int(f.ap_pct, 0, 100);
    if (time === null || (time > 0 && time < 1000) || ap === null) return fail(400, 'bad numbers');
    if (f.cleared === '1' && ap === 0) return fail(400, 'bad numbers');   // a clear leaves the AC standing
    if (f.cleared === '1' && time > 0 && time < RESULT_MIN_CLEAR_MS) return fail(400, 'too fast');
    const playerHash = await sha256(f.player.toLowerCase());
    if (await isBanned(db, playerHash, ip, now)) return fail(403, 'results blocked');
    const a = await db.prepare('SELECT COUNT(*) AS n FROM results WHERE player_hash = ? AND mission = ? AND at > ?')
      .bind(playerHash, mission, day).first();
    if (a && a.n >= RESULTS_PER_MISSION_DAY) return fail(429, 'enough results today');
    const b = await db.prepare('SELECT COUNT(*) AS n FROM results WHERE ip = ? AND at > ?').bind(ip, day).first();
    if (b && b.n >= RESULTS_PER_IP_DAY) return fail(429, 'enough results today');
    if (!(await homePlayerOk(db, 'results', ip, playerHash, day))) return fail(429, 'too many players from this home today');
    let pilot = cleanName(f.pilot) || 'RAVEN';
    if (filterHit('pilot = "' + pilot + '"', parseWords((await getSettings(db)).words))) pilot = 'RAVEN';
    await db.prepare('INSERT INTO results (mission, player_hash, ip, cleared, time_ms, ap_pct, pilot, at) VALUES (?,?,?,?,?,?,?,?)')
      .bind(mission, playerHash, ip, Number(f.cleared), time, ap, pilot, now).run();
    return text('ok=1\n');
  }
  if (p.length === 3 && request.method === 'GET') {
    const mission = String(p[2] || '').toUpperCase();
    if (!RESULT_MISSION.test(mission)) return fail(404, 'mission not counted');
    const banned = 'player_hash NOT IN (SELECT player_hash FROM bans WHERE player_hash IS NOT NULL)';
    const all = await db.prepare(`SELECT COUNT(*) AS n, SUM(cleared) AS c FROM results WHERE mission = ? AND ${banned}`).bind(mission).first();
    const lines = ['attempts ' + (all ? all.n : 0), 'clears ' + (all ? all.c || 0 : 0)];
    const best = (await db.prepare(`SELECT player_hash, MIN(time_ms) AS t FROM results WHERE mission = ? AND cleared = 1 AND time_ms > 0
      AND ${banned} GROUP BY player_hash ORDER BY t ASC LIMIT 10`).bind(mission).all()).results || [];
    for (const r of best) {
      const row = await db.prepare('SELECT pilot FROM results WHERE mission = ? AND player_hash = ? AND cleared = 1 AND time_ms = ? ORDER BY at DESC LIMIT 1')
        .bind(mission, r.player_hash, r.t).first();
      lines.push(`best ${r.t} - ${row ? row.pilot : 'RAVEN'}`);
    }
    return text(lines.join('\n') + '\n');
  }
  return fail(404, 'not found');
}

/* Daily and weekly challenges (2026-12-17, docs/CHALLENGES.md). The game
 * picks the mission and twists from the day's key by itself; a board is that
 * pick's name. Only current boards take runs. */
function challengeBoardOpen(board, now) {
  const m = CHALLENGE_BOARD.exec(board);
  if (!m) return false;
  const at = Date.UTC(Number(m[2]), Number(m[3]) - 1, Number(m[4]));
  const d = new Date(at);
  if (d.getUTCFullYear() !== Number(m[2]) || d.getUTCMonth() !== Number(m[3]) - 1 || d.getUTCDate() !== Number(m[4])) return false;
  const day = 24 * 3600 * 1000;
  if (m[1] === 'D') return now >= at - day && now < at + 2 * day;          // today or yesterday (and a clock a day fast)
  return d.getUTCDay() === 1 && now >= at - day && now < at + 14 * day;   // this week or last week
}

async function challengeRank(db, board, playerHash) {
  const banned = 'player_hash NOT IN (SELECT player_hash FROM bans WHERE player_hash IS NOT NULL)';
  const best = (await db.prepare(`SELECT player_hash, MIN(time_ms * 1000 + (100 - ap_pct)) AS s FROM challenge_runs
    WHERE board = ? AND cleared = 1 AND ${banned} GROUP BY player_hash ORDER BY s ASC`).bind(board).all()).results || [];
  const players = await db.prepare(`SELECT COUNT(DISTINCT player_hash) AS n FROM challenge_runs WHERE board = ? AND ${banned}`).bind(board).first();
  const at = best.findIndex((r) => r.player_hash === playerHash);
  return { best, players: players ? players.n : 0, rank: at >= 0 ? at + 1 : 0 };
}

async function handleChallenge(request, db, p, ip, now) {
  if (p.length === 2 && request.method === 'POST') {
    const body = await request.text();
    if (body.length > 1024) return fail(413, 'too big');
    const f = parseLines(body);
    if (!/^[0-9a-fA-F]{16}$/.test(f.player || '')) return fail(400, 'no player id');
    const board = String(f.board || '').toUpperCase();
    if (!CHALLENGE_BOARD.test(board)) return fail(400, 'bad board');
    if (!challengeBoardOpen(board, now)) return fail(400, 'board closed');
    if (f.cleared !== '0' && f.cleared !== '1') return fail(400, 'bad result');
    const int = (v, lo, hi) => /^\d{1,7}$/.test(v || '') && Number(v) >= lo && Number(v) <= hi ? Number(v) : null;
    const time = int(f.time_ms, 0, 3600000), ap = int(f.ap_pct, 0, 100);
    if (time === null || ap === null) return fail(400, 'bad numbers');
    if (f.cleared === '1' && (ap === 0 || time < RESULT_MIN_CLEAR_MS)) return fail(400, 'bad numbers');
    const playerHash = await sha256(f.player.toLowerCase());
    if (await isBanned(db, playerHash, ip, now)) return fail(403, 'results blocked');
    const day = now - 24 * 3600 * 1000;
    const a = await db.prepare('SELECT COUNT(*) AS n FROM challenge_runs WHERE player_hash = ? AND board = ? AND at > ?')
      .bind(playerHash, board, day).first();
    if (a && a.n >= CHALLENGE_PER_BOARD_DAY) return fail(429, 'enough runs today');
    const b = await db.prepare('SELECT COUNT(*) AS n FROM challenge_runs WHERE ip = ? AND at > ?').bind(ip, day).first();
    if (b && b.n >= RESULTS_PER_IP_DAY) return fail(429, 'enough runs today');
    if (!(await homePlayerOk(db, 'challenge_runs', ip, playerHash, day))) return fail(429, 'too many players from this home today');
    let pilot = cleanName(f.pilot) || 'RAVEN';
    if (filterHit('pilot = "' + pilot + '"', parseWords((await getSettings(db)).words))) pilot = 'RAVEN';
    await db.prepare('INSERT INTO challenge_runs (board, player_hash, ip, cleared, time_ms, ap_pct, pilot, at) VALUES (?,?,?,?,?,?,?,?)')
      .bind(board, playerHash, ip, Number(f.cleared), f.cleared === '1' ? time : 0, ap, pilot, now).run();
    const r = await challengeRank(db, board, playerHash);
    return text(`ok=1\nrank=${r.rank}\nof=${r.players}\n`);
  }
  if (p.length === 3 && request.method === 'GET') {
    const board = String(p[2] || '').toUpperCase();
    if (!CHALLENGE_BOARD.test(board)) return fail(404, 'no such board');
    const r = await challengeRank(db, board, null);
    const lines = ['players ' + r.players, 'clears ' + r.best.length];
    for (const x of r.best.slice(0, 10)) {
      const row = await db.prepare(`SELECT time_ms, ap_pct, pilot FROM challenge_runs WHERE board = ? AND player_hash = ? AND cleared = 1
        ORDER BY time_ms * 1000 + (100 - ap_pct) ASC, at DESC LIMIT 1`).bind(board, x.player_hash).first();
      if (row) lines.push(`best ${row.time_ms} ${row.ap_pct} ${row.pilot}`);
    }
    return text(lines.join('\n') + '\n');
  }
  return fail(404, 'not found');
}

/* RAVEN NET news (docs/RAVEN-NEWS.md, 2026-12-17): what real players did
 * lately, for the hub's ticker and the RAVEN NEWS mail. "key value" lines:
 *   ravens N / flights N        players with a result, results, in the last 7 days
 *   clear <age s> <mission> <time_ms> <pilot>   the 12 newest timed clears (7 days), newest first
 *   best <mission> <time_ms> <pilot>            each counted mission's fastest clear ever
 * Banned players are left out; pilot names were cleaned and filtered when sent. */
async function newsFeed(db, now) {
  const week = now - 7 * 24 * 3600 * 1000;
  const banned = 'player_hash NOT IN (SELECT player_hash FROM bans WHERE player_hash IS NOT NULL)';
  const c = await db.prepare(`SELECT COUNT(DISTINCT player_hash) AS ravens, COUNT(*) AS flights FROM results WHERE at > ? AND ${banned}`)
    .bind(week).first();
  const lines = ['ravens ' + ((c && c.ravens) || 0), 'flights ' + ((c && c.flights) || 0)];
  const recent = (await db.prepare(`SELECT mission, time_ms, pilot, at FROM results WHERE cleared = 1 AND time_ms > 0 AND at > ?
    AND ${banned} ORDER BY at DESC LIMIT 12`).bind(week).all()).results || [];
  for (const r of recent) lines.push(`clear ${Math.max(0, Math.round((now - r.at) / 1000))} ${r.mission} ${r.time_ms} ${r.pilot || 'RAVEN'}`);
  const best = (await db.prepare(`SELECT mission, MIN(time_ms) AS t FROM results WHERE cleared = 1 AND time_ms > 0 AND ${banned}
    GROUP BY mission ORDER BY mission LIMIT 200`).all()).results || [];
  for (const b of best) {
    const row = await db.prepare(`SELECT pilot FROM results WHERE mission = ? AND cleared = 1 AND time_ms = ? AND ${banned} ORDER BY at ASC LIMIT 1`)
      .bind(b.mission, b.t).first();
    lines.push(`best ${b.mission} ${b.t} ${row ? row.pilot : 'RAVEN'}`);
  }
  return lines.join('\n') + '\n';
}

async function handle(request, env) {
  if (request.method === 'OPTIONS') {
    return new Response(null, { headers: {
      'access-control-allow-origin': '*',
      'access-control-allow-methods': 'GET, POST, DELETE',
      'access-control-allow-headers': 'content-type, x-acr-key, x-acr-admin' } });
  }
  const url = new URL(request.url);
  const p = url.pathname.split('/').filter(Boolean);
  if (p.length === 1 && p[0] === 'admin' && request.method === 'GET') {
    return new Response(ADMIN_PAGE, { headers: {
      'content-type': 'text/html; charset=utf-8', 'cache-control': 'no-store',
      'x-frame-options': 'DENY', 'referrer-policy': 'no-referrer',
      'content-security-policy': "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; img-src data:" } });
  }
  if (p[0] !== 'v1') return fail(404, 'not found');
  const db = env.DB;
  if (!db) return fail(500, 'relay error (no DB binding)');
  await ensureSchema(db);
  const now = Date.now();
  const ip = clientIp(request);
  if (request.method !== 'GET') listCache.clear();

  if (p[1] === 'admin') return handleAdmin(request, env, db, p, url, ip, now);

  // ---- the Community Arena list (the game reads it when the entry is opened) ----
  if (p[1] === 'community' && p.length === 2 && request.method === 'GET') return text(await cachedList('community', now, () => communityList(db, now)));
  // A ghost pilot's emblem picture (2026-12-16): only while its entry is in the arena list.
  if (p[1] === 'emblems' && p.length === 3 && request.method === 'GET') {
    const code = normaliseCode(p[2]);
    const row = code && await db.prepare("SELECT code, body, created, approved, hidden, kind, emblem FROM builds WHERE code = ? AND kind = 'arena'").bind(code).first();
    if (!row || !row.emblem) return fail(404, 'not found');
    const st = await getSettings(db);
    if (!inArena(row, st, parseWords(st.words))) return fail(404, 'not found');
    return new Response('emblem=' + row.emblem + '\n', { status: 200, headers: { 'content-type': 'text/plain; charset=utf-8',
      'access-control-allow-origin': '*', 'cache-control': 'public, max-age=3600' } });
  }

  // ---- mission results and standings ----
  if (p[1] === 'results') return handleResults(request, db, p, ip, now);
  if (p[1] === 'challenge') return handleChallenge(request, db, p, ip, now);   // daily / weekly challenges

  // ---- RAVEN NET news: real players' recent clears and records (docs/RAVEN-NEWS.md) ----
  if (p[1] === 'news' && p.length === 2 && request.method === 'GET') return text(await cachedList('news', now, () => newsFeed(db, now)));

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
      const given = cleanAddr(f.addr);
      if (!given) return fail(400, 'bad address');
      const addr = connAddr(given, ip);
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
      // Names every player sees in the lobby list: the word filter applies as for builds (2026-12-17 audit).
      const lobbyWords = parseWords((await getSettings(db)).words);
      const shown = (name, plain) => { const n = cleanName(name); return n && !wordHit(n, lobbyWords) ? n : plain; };
      await db.prepare(
        'INSERT INTO lobbies (id, key_hash, ip, addr, lan, name, pilot, mode, stage, build, data, created, seen) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)'
      ).bind(id, await sha256(key), ip, addr, lan, shown(f.name, 'AC'), shown(f.pilot, 'RAVEN'),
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
      const given = cleanAddr(f.addr);
      if (!given) return fail(400, 'bad address');
      const addr = connAddr(given, ip);
      const lobby = await db.prepare('SELECT ip, addr, lan FROM lobbies WHERE id = ? AND seen > ?').bind(id, now - LOBBY_ALIVE_MS).first();
      if (!lobby) return fail(404, 'no such lobby');
      const n = await db.prepare('SELECT COUNT(*) AS n FROM joins WHERE lobby = ? AND at > ?').bind(id, now - JOIN_ALIVE_MS).first();
      if (n && n.n >= 8) return fail(429, 'busy');
      const joiner = cleanName(f.pilot);   // (shown to the host: the word filter applies)
      await db.prepare('INSERT INTO joins (lobby, addr, pilot, at) VALUES (?,?,?,?)')
        .bind(id, addr, joiner && !wordHit(joiner, parseWords((await getSettings(db)).words)) ? joiner : 'RAVEN', now).run();
      return text('addr=' + (lobby.ip === ip && lobby.lan ? lobby.lan : lobby.addr) + '\n');
    }
    return fail(404, 'not found');
  }

  // ---- which builds in the Community Arena are this player's (live rankings) ----
  if (p[1] === 'arena' && p.length === 3 && p[2] === 'mine' && request.method === 'POST') {
    const f = parseLines(await request.text());
    const id = String(f.player || '').replace(/"/g, '').trim().toLowerCase();
    if (!/^[0-9a-f]{16}$/.test(id)) return fail(400, 'bad player');
    const playerHash = await sha256(id);
    const st = await getSettings(db);
    const words = parseWords(st.words);
    const rows = (await db.prepare(
      'SELECT code, body, created, approved, hidden, kind FROM builds WHERE player_hash = ? AND hidden = 0 ORDER BY created DESC LIMIT 50'
    ).bind(playerHash).all()).results || [];
    const hasEntry = rows.some((r) => r.kind === 'arena');
    const mine = rows.filter((r) => inArena(r, st, words) && r.kind !== 'share' && r.kind !== 'mission' &&
      (r.kind === 'arena' || !hasEntry));
    return text(mine.map((r) => 'code=' + r.code + '\n').join(''));
  }

  // ---- Community Arena entries (AI pilot training): one per player ----
  if (p[1] === 'arena' && p.length === 2 && request.method === 'POST') {
    const raw = (await request.text()).replace(/\r\n/g, '\n');
    if (!raw.length || raw.length > MAX_ARENA_UPLOAD) return fail(413, 'entry too big');
    const em = takeEmblem(raw);   // its emblem picture apart (ghost pilots, 2026-12-16)
    if (em.error) return fail(400, em.error);
    const body = em.body;
    if (!body.length || body.length > MAX_ARENA_ENTRY) return fail(413, 'entry too big');
    const chk = checkArenaEntry(body);
    if (chk.error) return fail(chk.status, chk.error);
    const n = await db.prepare('SELECT COUNT(*) AS n FROM builds WHERE ip = ? AND created > ?').bind(ip, now - 24 * 3600 * 1000).first();
    if (n && n.n >= MAX_BUILDS_PER_IP_DAY) return fail(429, 'too many builds today');
    const playerHash = await sha256(chk.playerId);
    if (await isBanned(db, playerHash, ip, now)) return fail(403, 'uploads blocked');
    const st = await getSettings(db);
    if (filterHit(body, parseWords(st.words))) return fail(403, 'name not allowed');
    const old = await db.prepare("SELECT code, renamed FROM builds WHERE player_hash = ? AND kind = 'arena'").bind(playerHash).first();
    if (old) {
      // (an entry the owner took down stays down; a changed one needs approving again; the owner's names stay)
      await db.prepare('UPDATE builds SET body = ?, ip = ?, created = ?, fetched = ?, approved = 0, build_id = ?, emblem = ? WHERE code = ?')
        .bind(applyRename(body, old.renamed), ip, now, now, chk.buildId, em.b64, old.code).run();
      return text('code=' + old.code + '\nreplaced=1\n');
    }
    for (let tries = 0; tries < 5; tries++) {
      const code = randomCode();
      if (await db.prepare('SELECT 1 AS x FROM builds WHERE code = ?').bind(code).first()) continue;
      await db.prepare("INSERT INTO builds (code, body, ip, created, fetched, player_hash, build_id, kind, emblem) VALUES (?,?,?,?,?,?,?,'arena',?)")
        .bind(code, body, ip, now, now, playerHash, chk.buildId, em.b64).run();
      return text('code=' + code + '\n');
    }
    return fail(500, 'relay error');
  }

  // ---- shared missions (the mission builder, docs/missions/SHARING.md) ----
  if (p[1] === 'missions') {
    if (p.length === 2 && request.method === 'POST') {
      const body = (await request.text()).replace(/\r\n/g, '\n');
      if (!body.length || body.length > MAX_MISSION) return fail(413, 'mission too big');
      const cut = body.indexOf('\n%%\n');
      if (!/^ACRMISSION 1\n/.test(body) || cut < 0) return fail(400, 'not a mission');
      const head = body.slice(0, cut), file = body.slice(cut + 4);
      if (!/^\s*name\s*=/m.test(file)) return fail(400, 'not a mission');
      if (/[\x00-\x08\x0b\x0c\x0e-\x1f]/.test(body)) return fail(400, 'not a mission');
      const pm = /^player\s*=\s*"?([0-9a-fA-F]{16})"?\s*$/m.exec(head);
      const fm = /^file\s*=\s*"?([0-9a-fA-F]{1,16})"?\s*$/m.exec(head);
      if (!pm || !fm) return fail(400, 'not a mission');
      const listed = /^listed\s*=\s*"?1"?\s*$/m.test(head) ? 1 : 0;   // PUBLISH: in the mission hub too
      const n = await db.prepare('SELECT COUNT(*) AS n FROM builds WHERE ip = ? AND created > ?').bind(ip, now - 24 * 3600 * 1000).first();
      if (n && n.n >= MAX_BUILDS_PER_IP_DAY) return fail(429, 'too many uploads today');
      await db.prepare('DELETE FROM builds WHERE fetched < ?').bind(now - BUILD_KEEP_MS).run();
      const playerHash = await sha256(pm[1].toLowerCase());
      const fileId = 'm:' + fm[1].toLowerCase();   // (never a build's number)
      if (await isBanned(db, playerHash, ip, now)) return fail(403, 'uploads blocked');
      const st = await getSettings(db);
      if (filterHit(file, parseWords(st.words))) return fail(403, 'name not allowed');
      const old = await db.prepare("SELECT code FROM builds WHERE player_hash = ? AND build_id = ? AND kind = 'mission'").bind(playerHash, fileId).first();
      if (old) {
        // (one the owner took down stays down)
        await db.prepare('UPDATE builds SET body = ?, ip = ?, created = ?, fetched = ?, approved = 0, listed = ? WHERE code = ?')
          .bind(body, ip, now, now, listed, old.code).run();
        return text('code=' + old.code + '\nreplaced=1\n' + (listed ? 'listed=1\n' : ''));
      }
      for (let tries = 0; tries < 5; tries++) {
        const code = randomCode();
        if (await db.prepare('SELECT 1 AS x FROM builds WHERE code = ?').bind(code).first()) continue;
        await db.prepare("INSERT INTO builds (code, body, ip, created, fetched, player_hash, build_id, kind, listed) VALUES (?,?,?,?,?,?,?,'mission',?)")
          .bind(code, body, ip, now, now, playerHash, fileId, listed).run();
        return text('code=' + code + '\n' + (listed ? 'listed=1\n' : ''));
      }
      return fail(500, 'relay error');
    }
    if (p.length === 2 && request.method === 'GET') {
      const sort = url.searchParams.get('sort') || 'new';
      const page = Number(url.searchParams.get('page') || 0);
      return text(await cachedList('hub ' + sort + ' ' + page, now, () => hubList(db, sort, page)));
    }
    if (p.length === 3 && request.method === 'GET') {
      const code = normaliseCode(p[2]);
      if (!code) return fail(404, 'no such mission');
      const row = await db.prepare('SELECT body, hidden, kind FROM builds WHERE code = ?').bind(code).first();
      if (!row || row.kind !== 'mission') return fail(404, 'no such mission');
      const cut = row.body.indexOf('\n%%\n');
      if (row.hidden || filterHit(row.body.slice(cut + 4), parseWords((await getSettings(db)).words))) return fail(404, 'removed');
      await db.prepare('UPDATE builds SET fetched = ? WHERE code = ?').bind(now, code).run();
      const got = await db.prepare('INSERT OR IGNORE INTO mission_gets (code, ip, at) VALUES (?,?,?)').bind(code, ip, now).run();
      if (got && got.meta && got.meta.changes) await db.prepare('UPDATE builds SET downloads = COALESCE(downloads, 0) + 1 WHERE code = ?').bind(code).run();
      return text(stripPlayer(row.body.slice(0, cut)) + row.body.slice(cut));   // (the player id only from the header)
    }
    if (p.length === 4 && p[3] === 'rate' && request.method === 'POST') {
      const code = normaliseCode(p[2]);
      const row = code && await db.prepare('SELECT kind, hidden, listed, player_hash FROM builds WHERE code = ?').bind(code).first();
      if (!row || row.kind !== 'mission' || row.hidden || !row.listed) return fail(404, 'no such mission');
      const f = parseLines(await request.text());
      const stars = Number(f.stars);
      if (!/^[0-9a-fA-F]{16}$/.test(String(f.player || '')) || !Number.isInteger(stars) || stars < 1 || stars > 5) return fail(400, 'bad vote');
      const playerHash = await sha256(String(f.player).toLowerCase());
      if (playerHash === row.player_hash) return fail(403, 'own mission');
      if (await isBanned(db, playerHash, ip, now)) return fail(403, 'votes blocked');
      const day = await db.prepare('SELECT COUNT(*) AS n FROM mission_ratings WHERE ip = ? AND at > ?').bind(ip, now - 24 * 3600 * 1000).first();
      if (day && day.n >= RATINGS_PER_IP_DAY) return fail(429, 'too many votes today');
      const mine = await db.prepare('SELECT 1 AS x FROM mission_ratings WHERE code = ? AND player_hash = ?').bind(code, playerHash).first();
      if (!mine) {
        const home = await db.prepare('SELECT COUNT(*) AS n FROM mission_ratings WHERE code = ? AND ip = ?').bind(code, ip).first();
        if (home && home.n >= HUB_VOTERS_PER_HOME) return fail(429, 'enough votes from this home');
        await db.prepare('INSERT INTO mission_ratings (code, player_hash, ip, stars, at) VALUES (?,?,?,?,?)').bind(code, playerHash, ip, stars, now).run();
      } else await db.prepare('UPDATE mission_ratings SET stars = ?, ip = ?, at = ? WHERE code = ? AND player_hash = ?').bind(stars, ip, now, code, playerHash).run();
      const v = await db.prepare('SELECT AVG(stars) AS avg, COUNT(*) AS n FROM mission_ratings WHERE code = ?').bind(code).first();
      return text(`ok=1\nstars=${Math.round(Number(v.avg) * 10)}\nvotes=${v.n}\n`);
    }
    if (p.length === 4 && p[3] === 'report' && request.method === 'POST') {
      const code = normaliseCode(p[2]);
      const row = code && await db.prepare('SELECT kind FROM builds WHERE code = ?').bind(code).first();
      if (!row || row.kind !== 'mission') return fail(404, 'no such mission');
      const f = parseLines(await request.text());
      const r = await reportBuild(db, code, ip, f.why, now);
      if (r === 'gone') return fail(404, 'no such mission');
      if (r === 'busy') return fail(429, 'too many reports today');
      return text('ok=1\n');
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
      if (await isBanned(db, playerHash, ip, now)) return fail(403, 'uploads blocked');
      const st = await getSettings(db);
      if (filterHit(body, parseWords(st.words))) return fail(403, 'name not allowed');
      if (playerHash && buildId) {
        const old = await db.prepare("SELECT code, renamed FROM builds WHERE player_hash = ? AND build_id = ? AND (kind IS NULL OR kind != 'arena')").bind(playerHash, buildId).first();
        if (old) {
          // (a build the owner took down stays down; a changed build needs approving again;
          // names the owner set stay)
          // (since step 4 a re-upload makes it a plain shared build: it leaves the arena, its code stays)
          await db.prepare("UPDATE builds SET body = ?, ip = ?, created = ?, fetched = ?, approved = 0, kind = 'share' WHERE code = ?")
            .bind(applyRename(body, old.renamed), ip, now, now, old.code).run();
          return text('code=' + old.code + '\nreplaced=1\n');
        }
      }
      for (let tries = 0; tries < 5; tries++) {
        const code = randomCode();
        const taken = await db.prepare('SELECT 1 AS x FROM builds WHERE code = ?').bind(code).first();
        if (taken) continue;
        await db.prepare("INSERT INTO builds (code, body, ip, created, fetched, player_hash, build_id, kind) VALUES (?,?,?,?,?,?,?,'share')")
          .bind(code, body, ip, now, now, playerHash, buildId).run();
        return text('code=' + code + '\n');
      }
      return fail(500, 'relay error');
    }
    if (p.length === 2 && request.method === 'GET') {
      // through the wrong-guess limiter like every other owner route (2026-12-19 relay hardening)
      const who = await adminOk(db, request, env, ip, now);
      if (who === 'wait') return fail(429, 'too many wrong keys, wait an hour');
      if (who !== 'ok') return fail(403, 'owner only');
      // the same list players get (taken-down builds left out), for the update build
      return text(await communityList(db));
    }
    if (p.length === 3 && request.method === 'GET') {
      const code = normaliseCode(p[2]);
      if (!code) return fail(404, 'no such build');
      const row = await db.prepare('SELECT body, hidden, kind FROM builds WHERE code = ?').bind(code).first();
      if (!row) return fail(404, 'no such build');
      if (row.kind === 'arena' || row.kind === 'mission') return fail(404, 'no such build');   // AI pilot entries have no share code; missions use /v1/missions
      if (row.hidden || filterHit(row.body, parseWords((await getSettings(db)).words))) return fail(404, 'removed');
      await db.prepare('UPDATE builds SET fetched = ? WHERE code = ?').bind(now, code).run();
      // Without the uploader's player id (2026-12-17 audit): the id is what lets a game replace that
      // player's build, Community Arena entry and votes, and a share code is handed to strangers.
      // The game never reads it from a download (acr_gen1_build_share_read).
      return text(stripPlayer(row.body));
    }
    if (p.length === 4 && p[3] === 'report' && request.method === 'POST') {
      const code = normaliseCode(p[2]);
      if (!code) return fail(404, 'no such build');
      const f = parseLines(await request.text());
      const r = await reportBuild(db, code, ip, f.why, now);
      if (r === 'gone') return fail(404, 'no such build');
      if (r === 'busy') return fail(429, 'too many reports today');
      return text('ok=1\n');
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
export { handle as _handle, TRAIT_RULES as _TRAIT_RULES, PHRASES as _PHRASES, emblemWireOk as _emblemWireOk, emblemCheck as _emblemCheck, takeEmblem as _takeEmblem };

/* The owner's page (GET /admin): phone or PC, nothing to install. The key is
 * typed once and kept in that browser only; it is never part of this page.
 * (No backticks or dollar-brace in it: it lives in a template string.) */
const ADMIN_PAGE = String.raw`<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="robots" content="noindex">
<title>ACR community builds</title>
<style>
:root{--bg:#0c1016;--panel:#151b24;--line:#263140;--text:#e6ebf0;--dim:#8a97a8;--amber:#f2b33d;--green:#5fd38a;--red:#ff6b5e;--blue:#6fb4ff}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
header{position:sticky;top:0;z-index:5;background:#0c1016ee;backdrop-filter:blur(6px);border-bottom:1px solid var(--line);padding:10px 14px 0}
h1{font-size:15px;letter-spacing:.12em;margin:0 0 8px;color:var(--amber)}h1 span{color:var(--dim);font-weight:400}
.stats{display:flex;gap:6px;flex-wrap:wrap;margin-bottom:8px}.stat{background:var(--panel);border:1px solid var(--line);border-radius:6px;padding:3px 8px;font-size:12px;color:var(--dim)}.stat b{color:var(--text)}
nav{display:flex;gap:4px;overflow-x:auto;scrollbar-width:none}nav::-webkit-scrollbar{display:none}
nav button{flex:none;background:none;border:0;border-bottom:3px solid transparent;color:var(--dim);padding:8px 10px;font:600 13px system-ui;letter-spacing:.05em;cursor:pointer}
nav button.on{color:var(--text);border-color:var(--amber)}nav .n{display:inline-block;min-width:18px;margin-left:4px;padding:0 5px;border-radius:9px;background:var(--red);color:#fff;font-size:11px}
main{max-width:760px;margin:0 auto;padding:12px 12px 80px}
input,textarea,select{width:100%;background:#0f141b;color:var(--text);border:1px solid var(--line);border-radius:8px;padding:10px;font:15px system-ui}
textarea{font:14px ui-monospace,Consolas,monospace;min-height:260px}
.btn{border:1px solid var(--line);background:#1c2430;color:var(--text);border-radius:8px;padding:9px 13px;font:600 13px system-ui;letter-spacing:.04em;cursor:pointer;min-height:40px}
.btn:active{transform:translateY(1px)}.btn.amber{background:var(--amber);color:#1a1200;border-color:var(--amber)}.btn.red{color:var(--red);border-color:#5a2b2b}.btn.green{color:var(--green);border-color:#24503a}
.card{background:var(--panel);border:1px solid var(--line);border-radius:10px;padding:12px;margin-bottom:10px}
.top{display:flex;justify-content:space-between;gap:8px;align-items:flex-start}
.ac{font:700 18px system-ui;letter-spacing:.04em;word-break:break-word}.pilot{color:var(--dim);font-size:13px}
.chip{flex:none;font:700 11px system-ui;letter-spacing:.08em;padding:3px 7px;border-radius:5px;border:1px solid}
.c-arena{color:var(--green);border-color:#24503a}.c-hidden{color:var(--red);border-color:#5a2b2b}.c-waiting{color:var(--blue);border-color:#284766}.c-filtered{color:var(--amber);border-color:#5c4718}.c-shared{color:var(--dim);border-color:#3a4452}
.meta{color:var(--dim);font-size:12px;margin:6px 0 10px;display:flex;flex-wrap:wrap;gap:4px 12px}.meta b{color:var(--text);font-family:ui-monospace,monospace}
.warn{color:var(--red);font-weight:700}.acts{display:flex;flex-wrap:wrap;gap:6px}
.empty{color:var(--dim);text-align:center;padding:40px 10px}
.row{display:flex;gap:8px;align-items:center}.row>*{flex:1}
label.sw{display:flex;gap:10px;align-items:center;cursor:pointer}label.sw input{width:22px;height:22px;flex:none}
.help{color:var(--dim);font-size:13px;margin:6px 0 12px}
#toast{position:fixed;left:50%;bottom:20px;transform:translateX(-50%);background:#222c3a;border:1px solid var(--line);padding:10px 16px;border-radius:8px;opacity:0;transition:opacity .2s;pointer-events:none;max-width:90vw}
#toast.on{opacity:1}
#login{max-width:380px;margin:12vh auto;padding:20px}
details{margin-top:8px;color:var(--dim);font-size:13px}pre{white-space:pre-wrap;word-break:break-all;font-size:12px;background:#0f141b;padding:8px;border-radius:6px;max-height:240px;overflow:auto}
.more{display:block;margin:6px auto 0}
</style></head><body>
<div id="login" hidden>
  <h1>ARMORED-CORER <span>· COMMUNITY BUILDS</span></h1>
  <p class="help">Type the relay's owner key (the ADMIN_KEY you set up for the Community Arena).</p>
  <input id="key" type="password" autocomplete="current-password" placeholder="Owner key">
  <label class="sw" style="margin:12px 0"><input id="remember" type="checkbox" checked> Remember on this device</label>
  <button class="btn amber" style="width:100%" id="signin">SIGN IN</button>
  <p id="loginmsg" class="warn"></p>
</div>
<div id="app" hidden>
<header><h1>ARMORED-CORER <span>· COMMUNITY BUILDS</span></h1><div class="stats" id="stats"></div><nav id="tabs"></nav></header>
<main id="main"></main>
</div>
<div id="toast"></div>
<script>
"use strict";
var KEY = localStorage.getItem("acrKey") || sessionStorage.getItem("acrKey") || "";
var VIEW = "reported", Q = "", STATS = {}, SETTINGS = null, SHOWN = 50;
var TABS = [["reported","REPORTED"],["arena","IN ARENA"],["waiting","WAITING"],["hidden","TAKEN DOWN"],["filtered","FILTERED"],["shared","CODE ONLY"],["all","ALL"],["bans","BANS"],["settings","SETTINGS"]];
function $(id){return document.getElementById(id)}
function el(tag, attrs, kids){var e=document.createElement(tag);attrs=attrs||{};for(var k in attrs){if(k==="text")e.textContent=attrs[k];else if(k==="cls")e.className=attrs[k];else if(k.slice(0,2)==="on")e.addEventListener(k.slice(2),attrs[k]);else e.setAttribute(k,attrs[k])}(kids||[]).forEach(function(c){if(c)e.appendChild(typeof c==="string"?document.createTextNode(c):c)});return e}
function toast(t){var x=$("toast");x.textContent=t;x.className="on";clearTimeout(toast.t);toast.t=setTimeout(function(){x.className=""},2200)}
function ago(ms){var s=(Date.now()-ms)/1000;if(s<90)return "just now";if(s<5400)return Math.round(s/60)+" min ago";if(s<129600)return Math.round(s/3600)+" h ago";return Math.round(s/86400)+" days ago"}
function api(method, path, body){
  return fetch("/v1/admin/"+path,{method:method,headers:{"x-acr-admin":KEY},body:body}).then(function(r){
    return r.json().catch(function(){return {error:"bad answer"}}).then(function(j){
      if(r.status===403&&j.error==="wrong key"){signOut("That key isn't right.");throw new Error("key")}
      if(!r.ok)throw new Error(j.error||("error "+r.status));return j})})}
function signOut(msg){localStorage.removeItem("acrKey");sessionStorage.removeItem("acrKey");KEY="";$("app").hidden=true;$("login").hidden=false;$("loginmsg").textContent=msg||""}
$("signin").onclick=function(){KEY=$("key").value.trim();if(!KEY)return;
  api("GET","check").then(function(){(($("remember").checked)?localStorage:sessionStorage).setItem("acrKey",KEY);start()}).catch(function(e){if(e.message!=="key")$("loginmsg").textContent=e.message})};
$("key").addEventListener("keydown",function(e){if(e.key==="Enter")$("signin").click()});
function start(){$("login").hidden=true;$("app").hidden=false;refresh()}
function refresh(){loadStats();show()}
function loadStats(){return api("GET","stats").then(function(s){STATS=s;
  var box=$("stats");box.textContent="";
  [["In arena",s.arena+" / 100"],["Uploads",s.total],["Taken down",s.hidden],["Bans",s.bans]].forEach(function(p){box.appendChild(el("span",{cls:"stat"},[p[0]+" ",el("b",{text:String(p[1])})]))});
  drawTabs()}).catch(function(e){if(e.message!=="key")toast(e.message)})}
function drawTabs(){var nav=$("tabs");nav.textContent="";TABS.forEach(function(t){
  var n=t[0]==="reported"?STATS.reported:t[0]==="waiting"?STATS.waiting:0;
  if(t[0]==="waiting"&&!STATS.waiting&&!(SETTINGS&&SETTINGS.approval))return;
  nav.appendChild(el("button",{cls:VIEW===t[0]?"on":"",onclick:function(){VIEW=t[0];SHOWN=50;drawTabs();show()}},[t[1],n?el("span",{cls:"n",text:String(n)}):null]))})}
var STATUS={arena:["IN ARENA","c-arena"],hidden:["TAKEN DOWN","c-hidden"],waiting:["WAITING FOR OK","c-waiting"],filtered:["FILTERED","c-filtered"],shared:["CODE ONLY","c-shared"]};
var WHY={owner:"by you",reports:"by player reports",ban:"uploader banned"};
function act(code, a, ask){if(ask&&!confirm(ask))return;api("POST","builds/"+encodeURIComponent(code)+"/"+a).then(function(){toast({hide:"Taken down",show:"Back in the arena",approve:"Approved",delete:"Deleted",ban:"Uploader banned",nopicture:"Picture removed"}[a]);refresh()}).catch(function(e){if(e.message!=="key")toast(e.message)})}
function picture(b64){try{var s=atob(b64),b=new Uint8Array(s.length);for(var i=0;i<s.length;i++)b[i]=s.charCodeAt(i);
  var side=b[3]?128:64,nc=b[5]+1,p=6+nc*4,cv=el("canvas",{width:String(side),height:String(side),title:"Emblem picture",style:"width:96px;height:96px;image-rendering:pixelated;background:repeating-conic-gradient(#333 0 25%,#222 0 50%) 0 0/16px 16px;border-radius:6px;flex:none"});
  var cx=cv.getContext("2d"),im=cx.createImageData(side,side),px=0;
  function put(k){var o=px*4;for(var c=0;c<4;c++)im.data[o+c]=b[6+k*4+c];px++}
  while(px<side*side&&p<b.length){var c=b[p++];if(c<128){var v=b[p++];for(var n=0;n<=c;n++)put(v)}else{for(var n2=0;n2<c-127;n2++)put(b[p++])}}
  cx.putImageData(im,0,0);return cv}catch(e){return null}}
function card(b){
  var st=STATUS[b.status]||["?",""];
  var meta=el("div",{cls:"meta"},[el("span",{},["Code ",el("b",{text:b.code})]),el("span",{text:"Uploaded "+ago(b.created)}),
    b.kind==="arena"?el("span",{text:"AI PILOT ("+b.fights+" fights)"}):null,
    b.kind==="mission"?el("span",{text:b.listed?"MISSION (IN THE HUB, "+b.downloads+" downloads)":"MISSION"}):null,
    b.emblem?el("span",{text:"Emblem "+b.emblem}):null,
    b.reports?el("span",{cls:"warn",text:b.reports+" report"+(b.reports>1?"s":"")}):null,
    b.hidden?el("span",{text:"Taken down "+(WHY[b.why]||"")}):null,
    b.filtered?el("span",{cls:"warn",text:"Word filter: "+b.filtered}):null,
    b.banned?el("span",{cls:"warn",text:"Uploader banned"}):null,
    b.renamed?el("span",{text:"Renamed by you (was "+(b.renamed.was_ac||"-")+" / "+(b.renamed.was_pilot||"-")+")"}):null]);
  var acts=el("div",{cls:"acts"});
  var name=(b.ac||"(no AC name)")+" / "+(b.pilot||"(no pilot)");
  var form=el("div",{hidden:"",style:"margin-top:10px"});
  acts.appendChild(el("button",{cls:"btn",text:"RENAME",onclick:function(){form.hidden=!form.hidden;if(!form.hidden)form.querySelector("input").focus()}}));
  (function(){
    var acIn=el("input",{maxlength:"19",placeholder:"AC name",value:b.ac}),piIn=el("input",{maxlength:"19",placeholder:"Pilot name",value:b.pilot,style:"margin-top:6px"});
    [acIn,piIn].forEach(function(i){i.addEventListener("input",function(){var p=i.selectionStart;i.value=i.value.toUpperCase();i.setSelectionRange(p,p)})});
    form.appendChild(el("p",{cls:"help",text:"Letters, digits, space and . ' - (19 at most). Players get the new names the next time they open COMMUNITY ARENA; a re-upload by the player keeps your names."}));
    form.appendChild(acIn);form.appendChild(piIn);
    form.appendChild(el("div",{cls:"acts",style:"margin-top:8px"},[
      el("button",{cls:"btn amber",text:"SAVE NAMES",onclick:function(){
        api("POST","builds/"+encodeURIComponent(b.code)+"/rename",JSON.stringify({ac:acIn.value,pilot:piIn.value})).then(function(r){
          toast(r.filtered?"Renamed, but the word filter still catches it":b.hidden?"Renamed. Press PUT BACK to return it":"Renamed");refresh()}).catch(function(e){if(e.message!=="key")toast(e.message)})}}),
      el("button",{cls:"btn",text:"CANCEL",onclick:function(){form.hidden=true}})]));
  })();
  if(b.status==="waiting")acts.appendChild(el("button",{cls:"btn green",text:"APPROVE",onclick:function(){act(b.code,"approve")}}));
  if(b.hidden)acts.appendChild(el("button",{cls:"btn green",text:b.why==="reports"?"KEEP IT (CLEAR REPORTS)":"PUT BACK",onclick:function(){act(b.code,"show")}}));
  else acts.appendChild(el("button",{cls:"btn",text:"TAKE DOWN",onclick:function(){act(b.code,"hide")}}));
  if(!b.hidden&&b.reports)acts.appendChild(el("button",{cls:"btn green",text:"IT'S FINE",onclick:function(){act(b.code,"show")}}));
  if(b.picture)acts.appendChild(el("button",{cls:"btn red",text:"REMOVE PICTURE",onclick:function(){act(b.code,"nopicture","Remove the emblem picture of "+name+"?\n\nThe AI pilot entry stays, without a picture, until its player submits again.")}}));
  if(!b.banned)acts.appendChild(el("button",{cls:"btn red",text:"BAN UPLOADER",onclick:function(){act(b.code,"ban","Ban whoever uploaded "+name+"?\n\nAll their builds are taken down and their save can't upload again (their home is blocked for 30 days).")}}));
  acts.appendChild(el("button",{cls:"btn red",text:"DELETE",onclick:function(){act(b.code,"delete","Delete "+name+" for good?\n\nIts share code stops working. (TAKE DOWN can be undone; this can't.)")}}));
  var det=el("details",{},[el("summary",{text:"Details"})]);
  det.addEventListener("toggle",function(){if(!det.open||det.dataset.ok)return;det.dataset.ok=1;
    api("GET","builds/"+encodeURIComponent(b.code)).then(function(d){
      if(d.report_list.length)det.appendChild(el("div",{},[el("b",{text:"Reports"}),el("ul",{},d.report_list.map(function(r){return el("li",{text:ago(r.at)+": "+(r.why||"(no reason)")})}))]));
      det.appendChild(el("div",{text:"Parts: "+(b.parts||"?")}));det.appendChild(el("pre",{text:d.body}))})});
  var pic=b.picture?picture(b.picture):null;
  return el("div",{cls:"card"},[el("div",{cls:"top"},[pic,el("div",{style:"flex:1"},[el("div",{cls:"ac",text:b.ac||"(no AC name)"}),el("div",{cls:"pilot",text:"Pilot "+(b.pilot||"-")}),pic?el("div",{cls:"pilot",text:"Their own emblem picture: shown to every player"}):null]),el("span",{cls:"chip "+st[1],text:st[0]})]),meta,acts,form,det]);
}
function show(){
  var m=$("main");m.textContent="";
  if(VIEW==="settings")return showSettings(m);
  if(VIEW==="bans")return showBans(m);
  var search=el("input",{type:"search",placeholder:"Search AC, pilot or code",value:Q});
  search.addEventListener("input",function(){Q=search.value;clearTimeout(show.t);show.t=setTimeout(function(){SHOWN=50;list(box)},300)});
  m.appendChild(search);var box=el("div",{style:"margin-top:10px"});m.appendChild(box);list(box);
}
function list(box){
  var view=VIEW==="reported"?"reported":VIEW;
  api("GET","builds?view="+view+"&q="+encodeURIComponent(Q)+"&limit="+SHOWN).then(function(r){
    box.textContent="";
    if(!r.rows.length){box.appendChild(el("div",{cls:"empty",text:{reported:"No reports. All quiet.",waiting:"Nothing waiting for your OK.",hidden:"Nothing taken down.",filtered:"No uploads caught by the word filter."}[VIEW]||"No builds."}));return}
    if(VIEW==="arena")box.appendChild(el("p",{cls:"help",text:"The newest 100 of these are the Community Arena list. Players get changes the next time they open COMMUNITY ARENA."}));
    if(VIEW==="shared")box.appendChild(el("p",{cls:"help",text:"Builds shared by code. They are never in the Community Arena (only AI pilot entries go in now), but players can still import them."}));
    r.rows.forEach(function(b){box.appendChild(card(b))});
    if(r.total>r.rows.length)box.appendChild(el("button",{cls:"btn more",text:"SHOW MORE ("+(r.total-r.rows.length)+")",onclick:function(){SHOWN+=50;list(box)}}));
  }).catch(function(e){if(e.message!=="key")toast(e.message)})}
function showBans(m){api("GET","bans").then(function(r){
  if(!r.rows.length){m.appendChild(el("div",{cls:"empty",text:"No bans."}));return}
  r.rows.forEach(function(b){m.appendChild(el("div",{cls:"card"},[el("div",{cls:"ac",text:(b.ac||"?")+" / "+(b.pilot||"?")}),
    el("div",{cls:"meta"},[el("span",{text:"Banned "+ago(b.at)}),el("span",{},["Build ",el("b",{text:b.code||"-"})]),b.home_blocked?el("span",{text:"Home blocked for now"}):null]),
    el("div",{cls:"acts"},[el("button",{cls:"btn green",text:"LIFT BAN",onclick:function(){if(!confirm("Lift this ban? Their builds come back to the arena."))return;api("POST","bans/"+b.id+"/lift").then(function(){toast("Ban lifted");refresh()})}})])]))})})}
function showSettings(m){api("GET","settings").then(function(s){SETTINGS=s;
  var appr=el("input",{type:"checkbox"});appr.checked=!!s.approval;
  var lim=el("input",{type:"number",min:"1",max:"100",value:String(s.report_limit)});
  var words=el("textarea",{});words.value=s.words;
  var tryName=el("input",{placeholder:"Try a name, e.g. B1TCH 2000"}),tryOut=el("div",{cls:"help"});
  tryName.addEventListener("input",function(){clearTimeout(tryName.t);tryName.t=setTimeout(function(){if(!tryName.value){tryOut.textContent="";return}
    api("POST","test-name",tryName.value).then(function(r){tryOut.textContent=r.hit?("Blocked by: "+r.hit+" (with the list as saved)"):"Allowed (with the list as saved)"})},300)});
  m.appendChild(el("div",{cls:"card"},[el("label",{cls:"sw"},[appr,el("b",{text:"New uploads wait for my OK"})]),
    el("p",{cls:"help",text:"On: a new or changed upload only joins the Community Arena after you press APPROVE (WAITING tab). Builds already in stay. Share codes still work between players."})]));
  m.appendChild(el("div",{cls:"card"},[el("b",{text:"Reports before a build is taken down"}),lim,
    el("p",{cls:"help",text:"That many different homes pressing REPORT takes a build down until you look at it (TAKEN DOWN tab)."})]));
  m.appendChild(el("div",{cls:"card"},[el("b",{text:"Word filter"}),
    el("p",{cls:"help",text:"Checked on AC name, pilot name and emblem when a build is uploaded (refused) and when the list is sent (left out). One per line. A plain word matches a whole word (cock catches COCK, not COCKPIT). End it with * to match anywhere, even inside words or split by spaces. Look-alike digits count (B1TCH = BITCH); repeated letters too. Lines starting with # are notes."}),
    words,el("div",{cls:"row",style:"margin-top:8px"},[el("button",{cls:"btn",text:"STARTER LIST",onclick:function(){if(confirm("Replace the box with the starter list? (Not saved until you press SAVE.)"))words.value=s.default_words}})]),
    el("div",{style:"margin-top:10px"},[tryName,tryOut])]));
  m.appendChild(el("button",{cls:"btn amber",style:"width:100%",text:"SAVE SETTINGS",onclick:function(){
    api("POST","settings",JSON.stringify({approval:appr.checked?1:0,report_limit:Number(lim.value),words:words.value})).then(function(){toast("Saved");loadStats()}).catch(function(e){if(e.message!=="key")toast(e.message)})}}));
  m.appendChild(el("button",{cls:"btn",style:"width:100%;margin-top:24px",text:"SIGN OUT ON THIS DEVICE",onclick:function(){signOut()}}));
}).catch(function(e){if(e.message!=="key")toast(e.message)})}
if(KEY){api("GET","check").then(function(){api("GET","settings").then(function(s){SETTINGS=s;start()})}).catch(function(e){if(e.message!=="key"){$("login").hidden=false;$("loginmsg").textContent=e.message}})}
else $("login").hidden=false;
</script></body></html>`;
