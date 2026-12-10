# The Armored-CoreR relay (open lobbies, shared builds)

A tiny web service on Cloudflare's free plan, the same kind as Carnage Heart ReComp's turn relay. It has two jobs:

- **Open lobbies.** A host waiting online is listed with its internet address; anyone can see the list
  (NETWORK > ONLINE > OPEN LOBBIES). Joining one tells the host the joiner's address, so the host's PC opens
  its router for them at once.
- **Shared builds.** GARAGE > ASSEMBLY > BUILDS: UPLOAD gives a short code (like `K7QX-M2PD`); anyone can IMPORT
  the build with it. Re-uploading the same build replaces the older copy (same player + same build id).
  The owner can list the newest uploads for the Community Arena (step 7).
- **Shared missions.** The mission builder's SHARE gives a code the same way; the game's MY MISSIONS folder fetches it
  (`/v1/missions`, docs/missions/SHARING.md). Missions never appear in the Community Arena.

**It never carries a match.** Fights still go straight from one player's PC to the other's (peer to peer), so
the relay adds no lag and sees no game data. Builds hold part numbers, colours and names only, never disc data.
No accounts: a lobby gets a secret key that only the host's game knows.

It is one file, `worker.js`. Storage is one Cloudflare **D1** database (D1 rather than KV because KV can take up
to a minute to show a change in other parts of the world, too slow for a live list).

## Setting it up (once, about 10 minutes, no programming)
On the same Cloudflare account as Carnage Heart's relay. Cloudflare moves its menus around now and then; if a name
below differs a little, look for the closest one.

1. Log in at [dash.cloudflare.com](https://dash.cloudflare.com).
2. **Storage**: in the left menu open *Storage & Databases* → *D1 SQL Database* → *Create database*. Name it
   `acr-relay`. No tables needed: the relay makes them itself.
3. **The relay**: open *Compute (Workers)* → *Workers & Pages* → *Create* → *Create Worker* (the "Hello World"
   one). Name it **`acr-relay`** and press *Deploy*.
4. Press *Edit code*, delete everything in `worker.js` there, paste the whole of this folder's `worker.js`, and
   press *Deploy*.
5. Connect the storage: on the worker's page open *Bindings* → *Add binding* → *D1 database*. Variable name
   **`DB`**, database `acr-relay`. Save (it redeploys).
6. The worker's page shows its address. With the name `acr-relay` on the same account it is
   `https://acr-relay.surreal64.workers.dev`, which is the address the game already has built in. Open
   `https://acr-relay.surreal64.workers.dev/v1/lobbies` in a browser: an empty page means it works (it lists
   lobbies there while someone hosts). `error=relay error (no DB binding)` means step 5 is missing, or the
   variable isn't called `DB`.

7. **Owner key (for the Community Arena list)**: on the worker's page open *Settings* → *Variables and Secrets* →
   *Add* → type *Secret*, name **`ADMIN_KEY`**, value: a long password of your own (16 characters or more). Only
   you need it: `GET /v1/builds?latest=100` with the header `X-ACR-Admin: <that password>` returns the newest
   uploads (one per player + build). Without the secret that list is simply closed.
   For the game's updates to carry the Community Arena, put the same value in the GitHub repository as the
   Actions secret **`ACR_RELAY_ADMIN_KEY`** (docs/BUILDS.md, "How the list gets into an update").

8. **Managing community builds**: open `https://acr-relay.surreal64.workers.dev/admin` on a phone or PC and sign in
   with the `ADMIN_KEY`. Take down, delete, ban, word filter, reports, approval: docs/MODERATION.md.
9. **Community rankings**: double-click `acr-ranker` in the game's folder; the first time it asks for the same
   `ADMIN_KEY` (copy it, then press A / Enter). It fights the builds and uploads the ranks: docs/RANKINGS.md.

## Updates without the dashboard (once, about 5 minutes)
After this, every change to `worker.js` on main goes live by itself (`.github/workflows/relay-deploy.yml`).
1. Cloudflare: top right *profile icon* → *My Profile* → *API Tokens* → *Create Token* → **Create Custom Token**.
   The page (as of December 2026) has *Policies* in three groups, Zone / Account / User, each with a pencil;
   inside, Read / Edit tick boxes. Give it a name (e.g. "ACR relay") and set:
   - **Account** policy: **Workers Scripts: Edit**, **D1: Edit**, **Account Settings: Read**;
   - **User** policy: **Memberships: Read**, **User Details: Read**;
   - no Zone policy (if one appears, e.g. from the "Edit Cloudflare Workers" template, delete it: it asks for a zone).
   Editing a policy can reset the form (name cleared): check the summary before *Create Token*. Copy the token
   (it's shown once).
2. Cloudflare: the **account ID** is the 32-character code after `dash.cloudflare.com/` in the address bar.
3. GitHub: the repository → *Settings* → *Secrets and variables* → *Actions* → *New repository secret*, twice:
   **`CLOUDFLARE_API_TOKEN`** (the token) and **`CLOUDFLARE_ACCOUNT_ID`** (the account ID; it's needed, without it
   the deploy stops with "Failed to automatically retrieve account IDs").
4. GitHub: *Actions* → *Relay deploy* → *Run workflow* (main). Green = the relay runs the newest `worker.js`.
   Missing *Workers Scripts: Edit* shows as "No access to the specified service".
The relay's `ADMIN_KEY` and its stored builds are kept; only the code is replaced.

If the worker ends up with another address, build the game with `-DACR_RELAY_URL=<address>` (CI: the same
in `.github/workflows/build.yml`), or set the `ACR_RELAY` switch to try it without a new build.

## Telling the game where the relay is
1. the `ACR_RELAY` environment switch (testing: `ACR_RELAY=http://127.0.0.1:8787`);
2. the address built in: `-DACR_RELAY_URL=...` (default `https://acr-relay.surreal64.workers.dev`;
   `-DACR_RELAY_URL=` builds a game without lobbies, which falls back to briefings only).

## The API
Described at the top of `worker.js`. Answers are plain text: `key=value` lines, or one tab-separated line per
lobby. Lobbies drop off the list 45 s after the host's last beat (the game beats every 15 s and closes its
lobby when the match starts or it stops waiting). A PC keeps at most 3 lobbies; a home gets 100 build uploads a
day; a build is kept a year after it was last downloaded.

## Testing without Cloudflare
- `node relay/test.mjs`: the relay's rules (listing, keys, joins, expiry, LAN address for the same home, builds).
- `node relay/dev_server.mjs 8787`: the relay on this PC with the storage in memory (`RELAY_LOG=1` prints each
  request); point the game at it with `ACR_RELAY=http://127.0.0.1:8787`.
- Both use `d1_local.mjs`, a stand-in for D1 on Node's built-in SQLite (Node 22.5 or newer).
- Two copies through the local relay, with a strict router on the host (`docs/NETPLAY.md#open-lobbies`).
