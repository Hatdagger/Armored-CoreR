// A stand-in for Cloudflare D1 on this PC (node:sqlite, in memory), just
// enough of D1's API for worker.js: prepare().bind().first/all/run, batch.
import { DatabaseSync } from 'node:sqlite';

export function localD1() {
  const db = new DatabaseSync(':memory:');
  const stmt = (sql, args = []) => ({
    bind: (...a) => stmt(sql, a),
    async first() { const r = db.prepare(sql).get(...args); return r === undefined ? null : { ...r }; },
    async all() { return { results: db.prepare(sql).all(...args).map((r) => ({ ...r })) }; },
    async run() { const s = db.prepare(sql); if (/^\s*(SELECT)/i.test(sql)) s.all(...args); else s.run(...args); return { success: true }; },
  });
  return {
    prepare: (sql) => stmt(sql),
    async batch(list) { const out = []; for (const s of list) out.push(await s.run()); return out; },
  };
}
