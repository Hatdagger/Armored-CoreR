/* acr-mspec-check: reads every mission spec built into Armored-CoreR
 * (data/missions/) and lists, per mission, what the runner can't play yet
 * (acr_gen1_mspec.h "notes": unit kinds, conditions, actions, effects).
 * Exit code 1 if a spec doesn't read, or a "full" one needs something the
 * runner lacks (other than the cosmetic gaps listed in COSMETIC).
 *   acr-mspec-check [game]      game: moa (default) */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_mspec.h"

/* fx:solid_props: mission 2's eight things that pop when bumped (event points of classes 0x2C-0x2E).
 * fx:hull_smoke: mission 1's broken hull pieces: 41 ticks of small explosions, a large one, then smoke from six
 * points (the hook 0x800A6190 ...). The look only; the events that follow from a broken piece are played. The
 * large explosion's blast (attack 5,000, reach not decoded) is not: docs/missions/RUNNER.md.
 * (Drawn since 2026-12-02 night when the entry has "pieces", as ACR's copy does: then it isn't listed at all.
 * It stays in this list for a copy without them, which still plays, just without the look.) */
static const char *const COSMETIC[] = { "skip:cutscene hook", "fx:map_sprites", "fx:solid_props", "fx:hull_smoke" };

int main(int argc, char **argv) {
    const char *game = argc > 1 ? argv[1] : "moa";
    static acr_gen1_mspec s;
    int bad = 0, n = 0;
    for (int slot = 0; slot < 100; ++slot) {
        size_t len = 0;
        const char *text = acr_gen1_mspec_builtin(game, slot, &len);
        if (!text) continue;
        ++n;
        char err[128];
        if (!acr_gen1_mspec_parse(text, len, &s, err, sizeof err)) {
            printf("%s-m%02d  DOESN'T READ: %s\n", game, slot, err);
            bad = 1;
            continue;
        }
        /* A pickup is played as one more event: count it apart. */
        printf("%s-m%02d  %-24s %-7s %2d events", game, slot, s.name, s.full ? "full" : "outline", s.events - s.pickups);
        for (int k = 0; k < s.pickups; ++k) {
            if (s.pickup[k].part) printf("  {pickup: point %d gives part %d}", s.pickup[k].point, s.pickup[k].part);
            else printf("  {pickup: point %d}", s.pickup[k].point);
        }
        int blocking = 0;
        for (int k = 0; k < s.notes; ++k) {
            int cosmetic = 0;
            for (size_t c = 0; c < sizeof COSMETIC / sizeof COSMETIC[0]; ++c) cosmetic |= !strcmp(s.note[k], COSMETIC[c]);
            printf("  [%s%s]", s.note[k], cosmetic ? " (cosmetic)" : "");
            blocking += !cosmetic;
        }
        /* The enemy-AC player plays bipeds and four-legged ACs (legs class
         * 0-2, from the record in the player's import, which this check
         * can't see) without the blade or a biped's kneel: say so, so an
         * enemy-ac spec doesn't look done. */
        int eac = 0;
        for (int k = 0; k < s.units; ++k) eac |= s.unit[k].kind == ACR_GEN1_KIND_ENEMY_AC;
        if (eac) printf("  {enemy-ac: no blade, no kneel yet}");
        if (!s.notes) printf("  (nothing missing)");
        printf("\n");
        if (s.full && blocking) bad = 1;
    }
    if (!n) { printf("no specs for \"%s\"\n", game); return 1; }
    return bad;
}
