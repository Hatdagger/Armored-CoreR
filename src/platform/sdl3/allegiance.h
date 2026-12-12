/* ALLEGIANCE: the side the pilot swears to, picked over the main menu the
 * first time it opens on a save without one (owner, 2026-12-12;
 * docs/FACTIONS.md). Kept in the save's [missions] section
 * (acr_gen1_mission_record.allegiance).
 *
 * Test aids: ACR_ALLEGIANCE=murakumo|chrome|nest|independent picks that side
 * without the page (for a save without one); with a key script (ACR_KEYS)
 * and no ACR_ALLEGIANCE the page is skipped, so old scripts keep working;
 * ACR_ALLEGIANCE=ask shows it even then. */
#ifndef ALLEGIANCE_H
#define ALLEGIANCE_H

#include <stdint.h>
#include "garage.h"

/* The page is up (the hub takes no input while it is). */
int  allegiance_pending(void);
/* A menu action while the page is up; 1 if it took it. */
int  allegiance_input(garage_action a);
/* Over the hub, after it is drawn (nothing when not pending). */
void allegiance_draw(float hud_w, uint64_t now_ms);

#endif
