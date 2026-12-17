/* [Gen2] GARAGE > GEN 2 GARAGE (Phase B step B2, 2026-12-14): build, store
 * and load Armored Core 2 ACs from AC2's whole shop, by AC2's fitting
 * rules (src/gen2/acr_gen2_garage.h), with a shop and credits of its own.
 * Gen 2 builds only (ACR_GEN2).
 *
 * Kept apart from the Gen 1 garage: its save is gen2-garage.toml in the save
 * folder (acr_save_path; SAVE LOCATION moves it with the rest), never a Gen 1
 * save, and the Gen 1 NEW GAME / LOAD don't touch it. The AC it builds is written, as acr-import writes GEN 2 TEST's
 * ACs (ac.glb, gait.toml, build.toml), into gen2/garage-ac/ in this
 * device's folder (acr_pref_path): it is built again from the save and the
 * disc import whenever it's missing or out of date.
 *
 * Pages (L1 / R1): ASSEMBLY (slots; A opens the parts list, A fits),
 * OPTIONAL PARTS (A on / off), SHOP (LEFT / RIGHT the category, A buys,
 * X sells), EMBLEM (AC2's 40 preset emblems and the player's own
 * pictures; A puts it on the AC's left shoulder, 2026-12-17), AC DATA
 * (store and load four ACs, the test switch for every part, VERSUS AC, a new
 * Gen 2 garage). B leaves. The AC turns in 3D beside them. A new Gen 2
 * garage starts as AC2's new game does: its starting AC and 5,000 credits
 * (acr_gen2_garage_new). */
#ifndef GEN2_GARAGE_H
#define GEN2_GARAGE_H

#include "garage.h"
#include "../../render/acr_light.h"
#include "acr_gen2_garage.h"

/* Once at start-up (and after a re-import): where the disc import is. */
void gen2_garage_init(const char *import_dir);

typedef struct gen2_garage_ui {
    int page;                   /* 0 ASSEMBLY, 1 OPTIONAL PARTS, 2 SHOP, 3 EMBLEM, 4 AC DATA */
    int slot, list_open, list, list_top;
    int opt;
    int shop_cat, shop, shop_top;
    int data;
    int em_cur, em_top;         /* EMBLEM: the picked cell, the grid's first row */
    int confirm;                /* AC DATA: NEW GEN 2 GARAGE waits for its second A */
    char message[96];
    int message_bad;
} gen2_garage_ui;

/* Opens it: reads the shop and the save. 0 (and a message for the hub) if
 * the import has no AC2 shop: RE-IMPORT the Armored Core 2 disc. */
int  gen2_garage_open(gen2_garage_ui *ui, char *why, int why_size);
enum { GEN2G_STAY, GEN2G_LEAVE };
int  gen2_garage_input(gen2_garage_ui *ui, garage_action a);
/* Drawn in this order: the back (and the preview's panel), the AC in 3D
 * (its own view; the caller goes back to the HUD after it), the pages.
 * The AC: the one being built, turning, with the part in view tried on
 * (ASSEMBLY's list, the SHOP), built a moment after the part in view stops
 * changing, on a thread of its own, into gen2/garage-preview-0 / -1 in this
 * device's folder. Only on a wide (16:9) screen. */
void gen2_garage_draw_back(gen2_garage_ui *ui, float hud_w);
void gen2_garage_draw_ac(gen2_garage_ui *ui, int pw, int ph, float hud_w, const acr_lighting *light);
void gen2_garage_draw(gen2_garage_ui *ui, float hud_w);

/* The folder holding the player's Gen 2 AC (ac.glb, gait.toml, build.toml)
 * for GEN 2 TEST to fly (gen2_ac_load_dir): built from the Gen 2 save if it
 * is missing or out of date. NULL when there is no Gen 2 garage yet, its
 * AC can't be built (an import from before B2: re-import the AC2 disc).
 * While the AC doesn't pass AC2's check, the last AC that did stays there. */
const char *gen2_garage_active_dir(void);

/* A shop part's maker (shop.toml: 0 Zio, 1 Emeraude, 2 the third), -1 if
 * the part or the shop isn't there. The battle HUD's design goes by the
 * head's (battle_hud_gen2.c). */
int gen2_garage_part_maker(int f);
/* The shop's record of a part (NULL: not there), e.g. for its radar. */
const acr_gen2_shop_part *gen2_garage_part(int f);
/* [Gen2] B4, split screen: each player has their own Gen 2 garage. Player
 * 2's save is gen2-garage-p2.toml and their AC is built in gen2/garage-ac-p2/.
 * gen2_garage_use_player picks whose the screen and gen2_garage_active_dir
 * work on (main.c p2_swap: the frame's player); 0 player 1 (the standard). */
void gen2_garage_use_player(int player);
int  gen2_garage_player(void);
/* That player's AC folder (as gen2_garage_active_dir), whoever is in use. */
const char *gen2_garage_active_dir_of(int player);
/* 1 when that player flies their Gen 2 garage AC in split screen VERSUS (AC
 * DATA > VERSUS AC: GEN 2, the standard once they have a Gen 2 garage). */
int  gen2_garage_versus(int player);

/* [Gen2] Phase B step B3, the AC2 ARENA flown in your Gen 2 AC:
 * Its name (the AC as it stands in the garage; NULL with no Gen 2 garage yet:
 * the test AC flies). */
const char *gen2_garage_ac_name(void);
/* NULL if it may sortie (or there is no Gen 2 garage: the test AC flies),
 * else AC2's own reason ("LEG WEIGHT LIMIT EXCEEDED." ...): AC2 lets no AC
 * out of the garage that fails its check. */
const char *gen2_garage_sortie_check(void);
/* The credits (0 with no Gen 2 garage yet). */
long gen2_garage_credits(void);
/* Pays an arena prize into the Gen 2 garage (AC2's cap: 9,999,999) and saves
 * it; starts the Gen 2 garage if there is none yet. Returns what was added. */
long gen2_garage_pay(long credits);

/* [Gen2] B5, online versus (2026-12-17). The AC a player flies online: their
 * GEN 2 GARAGE AC when VERSUS AC says GEN 2 (as split screen), the parts
 * it was last built with and its name (1), else 0 (a Gen 1 AC). */
int gen2_garage_net_mine(int player, acr_gen2_garage_ac *out);
/* Builds an AC from its parts into gen2/net-ac-<who>/ (who 0-2; built again
 * only when the parts change), under one name on every PC so that the same
 * parts give the same files. NULL if it can't be built (no AC2 import). */
const char *gen2_garage_net_build(int who, const acr_gen2_garage_ac *ac);
/* A check of the built AC's build.toml and gait.toml (never 0): two PCs
 * with the same AC2 import build the same AC from the same parts. */
uint32_t gen2_garage_ac_check(const char *dir);

#endif
