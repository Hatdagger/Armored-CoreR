#!/usr/bin/env bash
# The Community Arena list for an update (docs/BUILDS.md): the relay's newest
# 100 uploads (one per player + build: the relay already replaced older
# copies), newest first, written to data/community/arena.txt before the game
# is built, so the list ships inside the update.
#
#   ACR_RELAY_ADMIN_KEY=... tools/community/fetch.sh [out-file]
#
# The key is the relay's ADMIN_KEY (a GitHub repository secret on CI, never
# in the repo or a chat). Each build's `player` line is dropped: the
# player id only matters to the relay, and in a public list it would let
# someone else replace that player's uploads. With no key, or if the relay
# can't be reached or answers something unexpected, the file is left as it
# is and the build goes on (exit 0).
set -u
out="${1:-data/community/arena.txt}"
relay="${ACR_RELAY_URL:-https://acr-relay.surreal64.workers.dev}"
key="${ACR_RELAY_ADMIN_KEY:-}"

if [ -z "$key" ]; then
    echo "community: no ACR_RELAY_ADMIN_KEY: keeping $out as it is"
    exit 0
fi

tmp="$(mktemp)"
trap 'rm -f "$tmp" "$tmp.out"' EXIT
code=$(curl -sS --max-time 30 -o "$tmp" -w '%{http_code}' -H "X-ACR-Admin: $key" "$relay/v1/builds?latest=100") || code=000
if [ "$code" != "200" ]; then
    echo "::warning title=Community Arena::the relay answered $code: the list was not refreshed"
    exit 0
fi
# An empty answer is a real (empty) list; anything else must start with a code.
if [ -s "$tmp" ] && ! head -c 5 "$tmp" | grep -q '^code='; then
    echo "::warning title=Community Arena::unexpected answer from the relay: the list was not refreshed"
    exit 0
fi

n=$(grep -c '^code=' "$tmp" || true)
{
    echo "# The Community Arena list (docs/BUILDS.md): the relay's newest uploads,"
    echo "# fetched $(date -u +%Y-%m-%dT%H:%MZ) for this build by tools/community/fetch.sh: $n entries."
    grep -v -E '^[[:space:]]*player[[:space:]]*=' "$tmp"
} > "$tmp.out"
mkdir -p "$(dirname "$out")"
mv "$tmp.out" "$out"
echo "community: $n entries written to $out"
