#include "garage.h"
#include "settings.h"
#include "mail.h"
#include "ui_style.h"
#include "arena.h"
#include "emblem.h"
#include "net_relay.h"
#include "ai_pilot.h"
#include "ac1_workbench.h"
#include "raven_news.h"
#include "ui_motion.h"
#include "../../gen1/acr_gen1_arena.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <string.h>

#include "../../model/acr_model.h"
#include "../../render/acr_render.h"
#include "hangar_scene.h"
#include "sfx.h"

#ifndef ACR_GEN2
#define ACR_GEN2 0
#endif

/* ---- text (one table, so it can be translated later) ---- */

/* The game's main menu and its sub-menus (user, 2026-11-19): GARAGE,
 * SHOP, ARENA, MISSIONS, NETWORK, ROGUE ARENA, SYSTEM. GARAGE holds
 * ASSEMBLY, OPTIONAL PARTS, PERFORMANCE, CHANGE COLOR and AC TEST; SYSTEM holds SAVE, LOAD and SETTINGS (CONTROLS,
 * VIDEO, AUDIO, and UPDATES in the Android app). Entries for modes not built yet are shown dimmed. In a
 * Rogue Arena run the garage is assembly only: parts come from the prize
 * screen, so no shop and no AC TEST. */
enum {
    M_GARAGE, M_SHOP, M_ARENA, M_MISSIONS, M_NETWORK, M_ROGUE, M_SYSTEM,
    M_ASSEMBLY, M_OPTIONS, M_PERFORMANCE, M_COLOR, M_TEST, M_SAVE, M_LOAD, M_NEWGAME, M_SETTINGS, M_CONTROLS, M_VIDEO, M_AUDIO, M_UPDATES, M_REIMPORT, M_QUIT, M_BACK, M_EXIT_RUN,
    /* the hangar menu's own entries */
    M_EMBLEM, M_SPLIT, M_LAN, M_ONLINE, M_AR_PP, M_AR_MOA, M_AR_MOA_SUB, M_AR_COMM, M_AR_EX, M_MAIL,
    M_AI,   /* SETTINGS > TEST OPPONENT, Gen 2 builds only (was AI PILOTS: brain and style, removed 2026-12-03) */
    M_AUTOSAVE,   /* DATA > AUTO SAVE: ON / OFF (2026-12-01; g_settings.autosave) */
    M_VERSUS, M_DISCONNECT,   /* MULTIPLAYER while linked to a partner (multiplayer step 3) */
    M_JOIN_PARTNER,           /* ... while the partner's offer is open: READY on it */
    M_P2_SCREEN, M_P2_SOUND,  /* ... split screen: player 2's monitor, the sound split (step 5) */
    M_AI_PILOT,               /* GARAGE > AI PILOT (AI pilot training, 2026-12-03; ai_pilot.h) */
    M_AI_TRAINING,            /* SYSTEM > AI PILOT TRAINING: ON / OFF (once the player has answered) */
    M_SAVELOC,                /* DATA > SAVE LOCATION, Android only (2026-12-04; save_loc.h) */
    M_AR_AC1,                 /* ARENA > ARMORED CORE: AC1's Raven ranking, crossed out for now (docs/ARENA-AC1.md) */
    M_AR_MOA_HEAD,            /* ARENA > MASTER OF ARENA: a heading over its three arenas, not chosen */
    M_GRAPHICS,               /* SYSTEM > GRAPHICS: VISUALS and FIGHT INTRO (2026-12-07, one VISUALS row 2026-12-08, docs/GRAPHICS.md) */
    M_GEN2_TEST,              /* [Gen2] GARAGE > GEN 2 TEST, Gen 2 builds only (docs/GEN2-GATE.md) */
    M_GEN2_ARENA,             /* [Gen2] GARAGE > AC2 ARENA: Armored Core 2's ladder (arena.c), Gen 2 builds only */
    M_GEN2_GARAGE,            /* [Gen2] GARAGE > GEN 2 GARAGE: AC2's assembly and shop (gen2_garage.c), Gen 2 builds only */
    M_AR_ACR,                 /* ARENA > ACR ARENA: our own 49 ACs in seven classes (2026-12-15, docs/ACR-ARENA.md) */
    M_AR_ACR2,                /* ARENA > DEEP LEAGUE: our second 49 (2026-12-15) */
    M_TRAINING,               /* MISSION > TRAINING: the new-player training (2026-12-17, docs/TRAINING.md) */
    M_CAREER,                 /* MISSION > PILOT CAREER: lifetime record, sortie log, titles (2026-12-17, docs/CAREER.md) */
    M_CHALLENGES,             /* MISSION > CHALLENGES: daily and weekly challenges (2026-12-17, docs/CHALLENGES.md) */
    M_ACCESS,                 /* SYSTEM > ACCESSIBILITY: colour vision, text, aim assist (2026-12-17, docs/ACCESSIBILITY.md) */
    M_REPLAYS,                /* DATA > REPLAYS: saved fight replays (2026-12-17, docs/REPLAYS.md) */
    M_GEN2_MISSIONS,          /* [Gen2] MISSION > AC2 MISSIONS: AC2's story missions (gen2_missions.c), Gen 2 builds only */
    M_COUNT
};
static const char *const k_menu[M_COUNT] = {
    "GARAGE", "PARTS SHOP", "ARENA", "MISSION SELECT", "NETWORK", "ROGUE ARENA", "SYSTEM",
    "ASSEMBLY", "OPTIONAL PARTS", "PERFORMANCE", "PAINT", "AC TEST", "SAVE", "LOAD", "NEW GAME", "SETTINGS", "CONTROLS", "DISPLAY", "SOUND", "UPDATES", "RE-IMPORT DISC", "EXIT GAME", "BACK",
    "BACK TO THE ARENA",
    "EMBLEM", "SPLIT SCREEN", "NETWORK", "ONLINE", "PROJECT PHANTASMA", "MAIN ARENA", "SUB ARENA", "COMMUNITY ARENA", "EX ARENA", "MAIL",
    "TEST OPPONENT",
    "AUTO SAVE",
    "VERSUS", "DISCONNECT",
    "JOIN PARTNER",
    "SCREENS", "SOUND",
    "AI PILOT", "AI PILOT TRAINING",
    "SAVE LOCATION",
    "ARMORED CORE", "MASTER OF ARENA",
    "GRAPHICS",
    "GEN 2 TEST",
    "AC2 ARENA",
    "GEN 2 GARAGE",
    "ACR ARENA",
    "DEEP LEAGUE",
    "TRAINING",
    "PILOT CAREER",
    "CHALLENGES",
    "ACCESSIBILITY",
    "REPLAYS",
    "AC2 MISSIONS"
};
/* An entry's name as shown: AUTO SAVE carries its setting. */
static char g_pin_name[64];   /* garage_set_partner_pin: the MULTIPLAYER column's pinned row */
/* garage_set_split_outputs: split screen's P2 SCREEN / SOUND rows (name, two info lines) */
static int g_split_rows;
static char g_out_name[2][40], g_out_info[2][2][64];
static const char *menu_name(int id) {
    if (id == M_JOIN_PARTNER && g_pin_name[0]) return g_pin_name;
    if (id == M_P2_SCREEN && g_out_name[0][0]) return g_out_name[0];
    if (id == M_P2_SOUND && g_out_name[1][0]) return g_out_name[1];
    if (id == M_AUTOSAVE) return g_settings.autosave ? "AUTO SAVE: ON" : "AUTO SAVE: OFF";
    if (id == M_AI_TRAINING) return ai_pilot_state() == AIP_ON ? "AI PILOT TRAINING: ON" : "AI PILOT TRAINING: OFF";
    return k_menu[id];
}
/* Auto save off and the game has changes the save file doesn't (main.c). */
static int g_unsaved;
void garage_set_unsaved(int on) { g_unsaved = on; }
/* The hangar menu's details box: two lines for each entry. */
static const char *const k_menu_info[M_COUNT][2] = {
    [M_SHOP] = { "BUY AND SELL PARTS.", "" },
    [M_ROGUE] = { "ROGUE ARENA: A RUN OF FIGHTS,", "PARTS FROM EACH WIN." },
    [M_ASSEMBLY] = { "SWAP FRAME PARTS AND WEAPONS.", "A FITS THE PART, Y SHOWS SPECS." },
    [M_OPTIONS] = { "FIT OPTIONAL PARTS", "TO THE CORE'S SLOTS." },
    [M_PERFORMANCE] = { "THE AC'S PERFORMANCE CHART.", "" },
    [M_COLOR] = { "COLORS FOR EACH BODY PART.", "" },
    [M_TEST] = { "TRY THE AC IN A TEST FIGHT.", "" },
    [M_SAVE] = { "THE SAVE LIST: SAVE HERE.", "EXPORT A COPY TO SHARE." },
    [M_LOAD] = { "THE SAVE LIST: LOAD A SAVE.", "DROP A SAVE FILE TO IMPORT IT." },
    [M_NEWGAME] = { "START OVER: FRESH GARAGE, MISSIONS", "AND ARENA RANKS. PRESS A TWICE." },
    [M_CONTROLS] = { "CONTROLLER AND KEY LAYOUTS.", "" },
    [M_VIDEO] = { "RESOLUTION AND FILTERS.", "" },
    [M_AUDIO] = { "MUSIC, FIGHT AND MENU VOLUME.", "" },
    [M_GRAPHICS] = { "VISUALS: UPGRADED OR ORIGINAL.", "AND THE FIGHT INTRO." },
    [M_ACCESS] = { "COLOR VISION, TEXT SIZE", "AND AIM ASSIST." },
    [M_AI] = { "AC TEST'S OPPONENT:", "GEN 1 OR AN AC2 AC." },
    [M_GEN2_TEST] = { "GEN 2 TEST: YOUR AC AGAINST", "AN AC2 AC, FLOWN BY THE AI." },
    [M_GEN2_ARENA] = { "ARMORED CORE 2'S ARENA: CLIMB", "ITS RANKS FROM 50 WITH YOUR AC." },
    [M_GEN2_GARAGE] = { "BUILD AN AC2 AC FROM AC2'S PARTS,", "BY AC2'S RULES. ITS OWN SAVE." },
    [M_GEN2_MISSIONS] = { "ARMORED CORE 2'S STORY MISSIONS:", "BRIEFINGS AND MAPS (MORE TO COME)." },
    [M_UPDATES] = { "LOOK FOR A NEWER VERSION.", "" },
    [M_SAVELOC] = { "KEEP SAVES IN A FOLDER YOU PICK,", "E.G. ONE SYNCTHING SHARES." },
    [M_REIMPORT] = { "IMPORT A DISC AGAIN.", "SAVES ARE KEPT." },
    [M_QUIT] = { "CLOSE THE GAME.", "" },
    [M_EMBLEM] = { "THE MARK ON YOUR SHOULDER: SAMPLES,", "WON IN THE ARENA, OR YOUR OWN PNG." },
    [M_SPLIT] = { "TWO PLAYERS ON THIS PC.", "VERSUS OR CO-OP." },
    [M_LAN] = { "PLAY OVER LAN OR ONLINE.", "LOBBIES, HOST, OR JOIN BY IP / CODE." },
    [M_VERSUS] = { "FIGHT YOUR PARTNER.", "THEY PICK VERSUS TOO TO ACCEPT." },
    [M_DISCONNECT] = { "LEAVE YOUR PARTNER.", "BOTH PLAY ON ALONE." },
    [M_JOIN_PARTNER] = { "YOUR PARTNER IS WAITING.", "A: JOIN THEM AND START." },
    [M_ONLINE] = { "PLAY OVER THE INTERNET.", "OPEN LOBBIES OR BRIEFING CODES." },
    [M_AR_PP] = { "PROJECT PHANTASMA'S", "RANKING LADDER." },
    [M_AR_MOA] = { "MASTER OF ARENA'S", "MAIN RANKS." },
    [M_AR_MOA_SUB] = { "MASTER OF ARENA'S", "LOWER-TIER RANKED BOUTS." },
    [M_AR_COMM] = { "PLAYERS' SHARED BUILDS, FLOWN", "BY THE AI. NEW ONES EACH UPDATE." },
    [M_AR_ACR] = { "CALDER CITY'S PUBLIC LEAGUE: 49 ACS,", "7 CLASSES, EACH ON ITS OWN STAGE." },
    [M_AR_ACR2] = { "THE UNSANCTIONED LEAGUE: 49 MORE ACS,", "7 NEW CLASSES AND STAGES. BIGGER PURSES." },
    [M_AR_EX] = { "THE EX ARENAS:", "UNLOCKED CHALLENGERS." },
    [M_AR_AC1] = { "ARMORED CORE'S RAVEN RANKING.", "NOT PLAYABLE YET." },
    [M_MISSIONS] = { "CONTRACTS FROM RAVEN NET.", "" },
    [M_MAIL] = { "MESSAGES FROM RAVEN NET:", "UPDATES AND NEWS." },
    [M_TRAINING] = { "LEARN THE CONTROLS: MOVING, BOOST,", "ENERGY, LOCK-ON, WEAPONS. NO COST." },
    [M_REPLAYS] = { "SAVED FIGHT REPLAYS: WATCH THEM,", "OR EXPORT ONE TO SHARE." },
    [M_CHALLENGES] = { "A MISSION WITH A TWIST EACH DAY AND", "WEEK. BONUS PAY AND A LEADERBOARD." },
    [M_CAREER] = { "YOUR RECORD: WINS, KILLS, SORTIE LOG", "AND TITLES YOU HAVE EARNED." },
    [M_AUTOSAVE] = { "ON: THE GAME SAVES BY ITSELF.", "OFF: ONLY SAVE WRITES YOUR SAVE." },
    [M_AI_PILOT] = { "AN AI PILOT THAT FIGHTS LIKE YOU,", "TRAINED ON YOUR VERSUS AND ARENA FIGHTS." },
    [M_AI_TRAINING] = { "ON: YOUR VERSUS AND ARENA FIGHTS", "TRAIN YOUR AI PILOT (GARAGE > AI PILOT)." },
};
/* The hangar menu's columns, left to right; GARAGE is in focus at the start. */
enum { X_SYSTEM, X_DATA, X_VERSUS, X_ARENA, X_GARAGE, X_MISSION, X_COLS };
static const char *const k_col_name[X_COLS] = { "SYSTEM", "DATA", "MULTIPLAYER", "ARENA", "GARAGE", "MISSION" };
#define X_ROWS_MAX 10   /* [Gen2] 10: GARAGE in Gen 2 builds (GEN 2 GARAGE, GEN 2 TEST, AC2 ARENA, AI PILOT) */
/* Hub entries whose content isn't there yet are crossed out and do
 * nothing when pressed (user, 2026-11-27). */
static int g_linked;            /* garage_set_linked */
static int g_disconnect_armed;  /* DISCONNECT waits for its second A */
static int item_available(int id) {
    switch (id) {
    case M_SPLIT: return !g_linked;   /* not while a network partner is linked */
    case M_AR_PP: return arena_hub_available(0);
    case M_AR_MOA_SUB: return arena_hub_available(1);
    case M_AR_MOA: return arena_hub_available(2);
    case M_AR_COMM: return arena_hub_available(ARENA_ROW_COMMUNITY);
    case M_AR_ACR: return arena_hub_available(ARENA_ROW_ACR);
    case M_AR_ACR2: return arena_hub_available(ARENA_ROW_ACR2);
    case M_AR_EX: return arena_hub_available(ARENA_ROW_EX);
    case M_GEN2_ARENA: return arena_hub_available(ARENA_ROW_AC2);
    case M_AR_AC1: return ac1wb_on();   /* reference only, unless the AC1 workbench is on (ac1_workbench.h) */
    default: return 1;
    }
}

static const int k_col_items[X_COLS][X_ROWS_MAX + 1] = {   /* -1 ends a column */
#if ACR_GEN2   /* M_AI = TEST OPPONENT; Gen 1 builds have no AI settings (2026-12-03) */
    { M_UPDATES, M_CONTROLS, M_AUDIO, M_VIDEO, M_GRAPHICS, M_ACCESS, M_AI, M_REIMPORT, M_QUIT, -1 },
#else
    { M_UPDATES, M_CONTROLS, M_AUDIO, M_VIDEO, M_GRAPHICS, M_ACCESS, M_REIMPORT, M_QUIT, -1 },
#endif
#ifdef SDL_PLATFORM_ANDROID
    { M_SAVE, M_LOAD, M_AUTOSAVE, M_NEWGAME, M_SAVELOC, M_REPLAYS, -1 },
#else
    { M_SAVE, M_LOAD, M_AUTOSAVE, M_NEWGAME, M_REPLAYS, -1 },   /* REPLAYS last: older key scripts keep their rows */
#endif
    { M_SPLIT, M_LAN, -1 },   /* LAN + ONLINE merged: one NETWORK screen (2026-12-02) */
    /* owner, 2026-12-04: Community first, then the games in order, Master of Arena's three under its heading */
    { M_AR_COMM, M_AR_ACR, M_AR_ACR2, M_AR_AC1, M_AR_PP, M_AR_MOA_HEAD, M_AR_MOA, M_AR_MOA_SUB, M_AR_EX, M_ROGUE, -1 },
#if ACR_GEN2   /* [Gen2] GEN 2 TEST under AC TEST, Gen 2 builds only */
    { M_ASSEMBLY, M_COLOR, M_EMBLEM, M_SHOP, M_PERFORMANCE, M_TEST, M_GEN2_GARAGE, M_GEN2_TEST, M_GEN2_ARENA, -1 },
#else
    { M_ASSEMBLY, M_COLOR, M_EMBLEM, M_SHOP, M_PERFORMANCE, M_TEST, -1 },   /* optional parts: ASSEMBLY's tab */
#endif
#if ACR_GEN2   /* [Gen2] AC2 MISSIONS last, Gen 2 builds only */
    { M_MISSIONS, M_MAIL, M_TRAINING, M_CAREER, M_CHALLENGES, M_GEN2_MISSIONS, -1 },
#else
    { M_MISSIONS, M_MAIL, M_TRAINING, M_CAREER, M_CHALLENGES, -1 },   /* new rows go last: older key scripts keep their rows */
#endif
};
/* Linked to a network partner (main.c, multiplayer step 3): MULTIPLAYER's
 * NETWORK becomes VERSUS and DISCONNECT is added. */
static const int k_col_linked[] = { M_SPLIT, M_VERSUS, M_DISCONNECT, -1 };
/* (step 4: the partner's offer pinned at the top) */
static const int k_col_linked_offer[] = { M_JOIN_PARTNER, M_SPLIT, M_VERSUS, M_DISCONNECT, -1 };
/* (step 5: split screen on, the two hubs: player 2's screen and the sound split too) */
static const int k_col_split[] = { M_SPLIT, M_VERSUS, M_P2_SCREEN, M_P2_SOUND, M_DISCONNECT, -1 };
static const int k_col_split_offer[] = { M_JOIN_PARTNER, M_SPLIT, M_VERSUS, M_P2_SCREEN, M_P2_SOUND, M_DISCONNECT, -1 };
static int g_partner_offer;
void garage_set_partner_offer(int on) {
    if (on != g_partner_offer) g_disconnect_armed = 0;   /* the rows move: DISCONNECT asks again */
    g_partner_offer = on;
}
void garage_set_partner_pin(const char *name) { SDL_strlcpy(g_pin_name, name ? name : "", sizeof g_pin_name); }
void garage_set_linked(int on) { if (!on) g_disconnect_armed = 0; g_linked = on; }
void garage_set_split_outputs(int on, const char *screen_name, const char *screen_info0, const char *screen_info1,
                              const char *sound_name, const char *sound_info0, const char *sound_info1) {
    if (on != g_split_rows) g_disconnect_armed = 0;   /* the rows move */
    g_split_rows = on;
    const char *const v[2][3] = { { screen_name, screen_info0, screen_info1 }, { sound_name, sound_info0, sound_info1 } };
    for (int k = 0; k < 2; ++k) {
        SDL_strlcpy(g_out_name[k], v[k][0] ? v[k][0] : "", sizeof g_out_name[k]);
        SDL_strlcpy(g_out_info[k][0], v[k][1] ? v[k][1] : "", sizeof g_out_info[k][0]);
        SDL_strlcpy(g_out_info[k][1], v[k][2] ? v[k][2] : "", sizeof g_out_info[k][1]);
    }
}
/* AI pilot training (2026-12-03): GARAGE > AI PILOT unless the player said
 * NO THANKS; SYSTEM > AI PILOT TRAINING once they answered either way. */
static const int *col_with_ai(int col) {
    static int list[X_ROWS_MAX + 1];
    const int st = ai_pilot_state();
    const int add = col == X_GARAGE ? (st != AIP_DECLINED ? M_AI_PILOT : -1)
                  : col == X_SYSTEM ? (st != AIP_UNASKED ? M_AI_TRAINING : -1) : -1;
    if (add < 0) return k_col_items[col];
    int n = 0;
    for (; n < X_ROWS_MAX - 1 && k_col_items[col][n] >= 0; ++n) list[n] = k_col_items[col][n];
    if (col == X_SYSTEM && n && list[n - 1] == M_QUIT) { list[n - 1] = add; list[n++] = M_QUIT; }   /* EXIT GAME stays last */
    else list[n++] = add;
    list[n] = -1;
    return list;
}
static const int *col_list(int col) {
    if (col == X_GARAGE || col == X_SYSTEM) return col_with_ai(col);
    if (col != X_VERSUS || !g_linked) return k_col_items[col];
    if (g_split_rows) return g_partner_offer ? k_col_split_offer : k_col_split;
    return g_partner_offer ? k_col_linked_offer : k_col_linked;
}
static int col_items(int col) {
    const int *l = col_list(col);
    int n = 0;
    while (n < X_ROWS_MAX && l[n] >= 0) ++n;
    return n;
}
/* (The linked column changes length as offers come and go: a row past
 * its end is its last entry.) */
static int col_item(int col, int row) {
    const int n = col_items(col);
    return col_list(col)[row < n ? row : n - 1];
}
/* ARENA's tree (owner, 2026-12-04): a heading is shown, never chosen (the
 * cursor steps over it); entries under one are drawn indented. */
static int is_heading(int id) { return id == M_AR_MOA_HEAD; }
static int indent_of(int id) {
    switch (id) {
    case M_AR_MOA_HEAD: case M_ROGUE: return 1;
    case M_AR_MOA: case M_AR_MOA_SUB: case M_AR_EX: return 2;
    default: return 0;
    }
}
/* Not built yet: shown, not chosen. */
static int menu_ready(int id) {
    (void)id;
    return 1;
}
static const int k_page_main[] = { M_GARAGE, M_SHOP, M_ARENA, M_MISSIONS, M_NETWORK, M_ROGUE, M_SYSTEM };
static const int k_page_garage[] = { M_ASSEMBLY, M_OPTIONS, M_PERFORMANCE, M_COLOR, M_TEST, M_BACK };
#ifdef SDL_PLATFORM_ANDROID
static const int k_page_system[] = { M_SAVE, M_LOAD, M_AUTOSAVE, M_NEWGAME, M_SAVELOC, M_SETTINGS, M_QUIT, M_BACK };
#else
static const int k_page_system[] = { M_SAVE, M_LOAD, M_AUTOSAVE, M_NEWGAME, M_SETTINGS, M_QUIT, M_BACK };
#endif
/* RE-IMPORT DISC: import a disc again over the old import (saves kept).
 * UPDATES on every platform with an updater (update.h): Android reads
 * android-stable, Windows / Linux (Steam Deck) desktop-stable, or the
 * -latest releases with UPDATE CHANNEL set to TEST (docs/UPDATES.md). */
#if ACR_GEN2
static const int k_page_settings[] = { M_UPDATES, M_CONTROLS, M_VIDEO, M_GRAPHICS, M_ACCESS, M_AUDIO, M_AI, M_REIMPORT, M_BACK };
#else
static const int k_page_settings[] = { M_UPDATES, M_CONTROLS, M_VIDEO, M_GRAPHICS, M_ACCESS, M_AUDIO, M_REIMPORT, M_BACK };
#endif
static const int k_page_rogue[] = { M_ASSEMBLY, M_EXIT_RUN };
static const char *const k_page_title[GARAGE_PAGES] = { "MAIN MENU", "GARAGE", "SYSTEM", "SETTINGS" };
static const int k_page_parent[GARAGE_PAGES] = { GARAGE_PAGE_MAIN, GARAGE_PAGE_MAIN, GARAGE_PAGE_MAIN, GARAGE_PAGE_SYSTEM };
static int menu_items(const garage_ui *ui, const int **ids) {
    if (ui->rogue) { *ids = k_page_rogue; return 2; }
    switch (ui->page) {
    case GARAGE_PAGE_GARAGE: *ids = k_page_garage; return 6;
    case GARAGE_PAGE_SYSTEM: *ids = k_page_system; return (int)SDL_arraysize(k_page_system);
    case GARAGE_PAGE_SETTINGS: *ids = k_page_settings; return (int)SDL_arraysize(k_page_settings);
    default: *ids = k_page_main; return 7;
    }
}
static int *menu_cursor(garage_ui *ui) {
    return ui->rogue ? &ui->menu : &ui->cursor[ui->page];
}
static void open_page(garage_ui *ui, int page) {
    ui->page = page;
    ui->cursor[page] = 0;
}

/* Assembly rows in Master of Arena's order; -1 is the optional parts row. */
static const int k_rows[] = {
    ACR_GEN1_SLOT_HEAD, ACR_GEN1_SLOT_CORE, ACR_GEN1_SLOT_ARMS, ACR_GEN1_SLOT_LEGS,
    ACR_GEN1_SLOT_GENERATOR, ACR_GEN1_SLOT_FCS, -1, ACR_GEN1_SLOT_BOOSTER,
    ACR_GEN1_SLOT_BACK_L, ACR_GEN1_SLOT_BACK_R, ACR_GEN1_SLOT_BLADE, ACR_GEN1_SLOT_HAND
};
#define ROWS 12
static const char *const k_row_name[ROWS] = {
    "HEAD", "CORE", "ARMS", "LEGS", "GENERATOR", "FCS", "OPTIONAL", "BOOSTER",
    "BACK WEAPON L", "BACK WEAPON R", "ARM WEAPON L", "ARM WEAPON R"
};
static const char *const k_cat_name[ACR_GEN1_CAT_COUNT] = {
    "CORE", "BOOSTER", "HEAD", "ARMS", "ARM WEAPON L", "ARM WEAPON R", "BACK WEAPON",
    "GENERATOR", "FCS", "LEGS", "OPTIONAL"
};
/* Shop tabs in the assembly order. */
static const int k_shop_cats[ACR_GEN1_CAT_COUNT] = {
    ACR_GEN1_CAT_HEAD, ACR_GEN1_CAT_CORE, ACR_GEN1_CAT_ARMS, ACR_GEN1_CAT_LEGS,
    ACR_GEN1_CAT_GENERATOR, ACR_GEN1_CAT_FCS, ACR_GEN1_CAT_OPTION, ACR_GEN1_CAT_BOOSTER,
    ACR_GEN1_CAT_BACK, ACR_GEN1_CAT_BLADE, ACR_GEN1_CAT_HAND
};

static const char *result_text(acr_gen1_result r) {
    switch (r) {
    case ACR_GEN1_OK: return "";
    case ACR_GEN1_NOT_IN_SHOP: return "THE SHOP DOES NOT SELL THIS PART.";
    case ACR_GEN1_NO_CREDITS: return "NOT ENOUGH CREDITS.";
    case ACR_GEN1_IN_DEBT: return "NO TRADING WHILE IN DEBT.";
    case ACR_GEN1_STOCK_FULL: return "YOU CAN'T HOLD MORE OF THIS PART.";
    case ACR_GEN1_NONE_SPARE: return "NO SPARE COPY: UNEQUIP IT FIRST.";
    case ACR_GEN1_ALREADY_FITTED: return "ALREADY EQUIPPED.";
    case ACR_GEN1_REQUIRED: return "THIS SLOT CAN'T BE LEFT EMPTY.";
    case ACR_GEN1_NOT_ALLOWED: return "CAN'T BE EQUIPPED WITH THE CURRENT PARTS.";
    case ACR_GEN1_NO_OPTION_SLOTS: return "NOT ENOUGH OPTION SLOTS IN THE CORE.";
    }
    return "";
}

static const char *slot_short(int s) {
    static const char *const n[ACR_GEN1_SLOT_COUNT] = {
        "CORE", "BOOSTER", "HEAD", "ARMS", "ARM WEAPON L", "ARM WEAPON R", "BACK WEAPON L",
        "BACK WEAPON R", "GENERATOR", "FCS", "LEGS" };
    return n[s];
}

static void say(garage_ui *ui, const char *text) {
    SDL_strlcpy(ui->message, text, sizeof ui->message);
    ui->message_ms = 2500;
}

void garage_init(garage_ui *ui) {
    memset(ui, 0, sizeof *ui);
    ui->xmb_col = X_GARAGE;
    ui->xmb_pos = (float)X_GARAGE;
}

/* The hangar menu is showing (not a Rogue Arena run's garage). */
static int hangar_menu(const garage_ui *ui) { return ui->screen == 0 && !ui->rogue; }

void garage_say(garage_ui *ui, const char *text) {
    say(ui, text);
}

/* ---- lists ---- */

#define LIST_MAX (ACR_GEN1_PART_MAX + 1)
#define LIST_ROWS 18

/* Assembly: what can go in the current row (NO_PART first for optional slots). */
static int assembly_list(const garage_ui *ui, const garage_data *d, int out[LIST_MAX]) {
    const int s = k_rows[ui->slot];
    int n = 0;
    const acr_gen1_category cat = s < 0 ? ACR_GEN1_CAT_OPTION : acr_gen1_slot_category((acr_gen1_slot)s);
    if (s >= 0 && (s == ACR_GEN1_SLOT_BOOSTER || s == ACR_GEN1_SLOT_BLADE || s == ACR_GEN1_SLOT_HAND ||
                   s == ACR_GEN1_SLOT_BACK_L || s == ACR_GEN1_SLOT_BACK_R))
        out[n++] = ACR_GEN1_NO_PART;
    for (int i = 0; i < ACR_GEN1_PART_MAX; ++i)
        if (d->hangar->owned[cat][i] && d->cat->part[cat][i].present) out[n++] = i;
    return n;
}

/* The shop's list, each entry cat * 256 + part number (user, 2026-11-28):
 * BUY is the chosen folder's stock with every part you already own left
 * out entirely; SELL is one list of every part you own, all folders, in
 * the assembly order. */
#define SHOP_MAX (ACR_GEN1_CAT_COUNT * ACR_GEN1_PART_MAX)
#define SHOP_ROWS 14
#define SHOP_CAT(e) ((e) >> 8)
#define SHOP_PART(e) ((e) & 0xff)
/* The shop's list order (X cycles it; owner's QoL pass, 2026-12-17):
 * the game's own order, by price either way, lightest first, by name, or
 * (BUY only) just what the credits pay for. Revert: docs/CHANGELOG.md. */
enum { SHOP_SORT_LIST, SHOP_SORT_CHEAP, SHOP_SORT_DEAR, SHOP_SORT_LIGHT, SHOP_SORT_NAME, SHOP_SORT_AFFORD, SHOP_SORT_COUNT };
static const char *const k_shop_sort_name[SHOP_SORT_COUNT] = {
    "LIST ORDER", "PRICE LOW", "PRICE HIGH", "LIGHTEST", "NAME A-Z", "CAN AFFORD" };
static const char *part_name(const garage_data *d, int cat, int index);
static const garage_data *g_sort_d;
static int g_sort_mode;
static int shop_cmp(const void *pa, const void *pb) {
    const int a = *(const int *)pa, b = *(const int *)pb;
    const acr_gen1_catalog_part *x = &g_sort_d->cat->part[SHOP_CAT(a)][SHOP_PART(a)];
    const acr_gen1_catalog_part *y = &g_sort_d->cat->part[SHOP_CAT(b)][SHOP_PART(b)];
    long k = 0;
    switch (g_sort_mode) {
    case SHOP_SORT_CHEAP: k = (long)x->price - (long)y->price; break;
    case SHOP_SORT_DEAR: k = (long)y->price - (long)x->price; break;
    case SHOP_SORT_LIGHT: k = (long)x->stats.weight - (long)y->stats.weight; break;
    case SHOP_SORT_NAME:
        k = SDL_strcasecmp(part_name(g_sort_d, SHOP_CAT(a), SHOP_PART(a)), part_name(g_sort_d, SHOP_CAT(b), SHOP_PART(b)));
        break;
    default: break;
    }
    if (k) return k < 0 ? -1 : 1;
    return a < b ? -1 : a > b;   /* ties keep the game's order */
}
/* The next sort for the tab (CAN AFFORD only when buying). */
static int shop_sort_next(const garage_ui *ui) {
    int m = (ui->shop_sort + 1) % SHOP_SORT_COUNT;
    if (ui->shop_sell && m == SHOP_SORT_AFFORD) m = SHOP_SORT_LIST;
    return m;
}
static int shop_list(const garage_ui *ui, const garage_data *d, int out[SHOP_MAX]) {
    int n = 0;
    for (int k = 0; k < ACR_GEN1_CAT_COUNT; ++k) {
        const int cat = k_shop_cats[k];
        if (!ui->shop_sell && k != ui->shop_cat) continue;
        for (int i = 0; i < ACR_GEN1_PART_MAX; ++i) {
            const acr_gen1_catalog_part *p = &d->cat->part[cat][i];
            if (!p->present) continue;
            const int owned = d->hangar->owned[cat][i] > 0;
            /* buying: still offered while under the part's cap (back weapons: 2) */
            const int room = d->hangar->owned[cat][i] < acr_gen1_own_cap(d->cat, (acr_gen1_category)cat, (unsigned)i);
            if (ui->shop_sell ? owned
                              : room && acr_gen1_shop_offers(d->hangar, d->cat, (acr_gen1_category)cat, (unsigned)i))
                out[n++] = cat * 256 + i;
        }
    }
    const int mode = ui->shop_sell && ui->shop_sort == SHOP_SORT_AFFORD ? SHOP_SORT_LIST : ui->shop_sort;
    if (mode == SHOP_SORT_AFFORD) {
        int m = 0;
        for (int k = 0; k < n; ++k)
            if ((int64_t)d->cat->part[SHOP_CAT(out[k])][SHOP_PART(out[k])].price <= (int64_t)d->hangar->credits) out[m++] = out[k];
        n = m;
    } else if (mode != SHOP_SORT_LIST && n > 1) {
        g_sort_d = d; g_sort_mode = mode;
        SDL_qsort(out, (size_t)n, sizeof out[0], shop_cmp);
    }
    return n;
}

/* The part fitted where a part of `cat` would go (the left shoulder for a
 * back unit, else the right if the left is empty); -1 for options or
 * nothing fitted. The shop sets its parts against it. */
static int cat_fitted(const garage_data *d, int cat) {
    if (cat == ACR_GEN1_CAT_OPTION) return -1;
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s)
        if ((int)acr_gen1_slot_category((acr_gen1_slot)s) == cat && d->hangar->fitted[s] != ACR_GEN1_NO_PART)
            return d->hangar->fitted[s];
    return -1;
}

static void move_cursor(int *cur, int *top, int n, int delta) {
    if (n <= 0) { *cur = *top = 0; return; }
    *cur = (*cur + delta + n) % n;
    if (*cur < *top) *top = *cur;
    if (*cur >= *top + SHOP_ROWS) *top = *cur - SHOP_ROWS + 1;
}

/* ASSEMBLE: start the slot's part list on the part fitted there (the
 * first optional part on the OPTIONAL row). */
static void assembly_open_slot(garage_ui *ui, const garage_data *d) {
    int list[LIST_MAX];
    const int n = assembly_list(ui, d, list);
    const int s = k_rows[ui->slot];
    ui->list = ui->list_top = 0;
    for (int i = 0; s >= 0 && i < n; ++i)
        if (list[i] == (int)d->hangar->fitted[s]) ui->list = i;
}

static void assembly_open(garage_ui *ui, const garage_data *d) {
    ui->screen = 1;
    ui->asm_tab = 0;
    if (k_rows[ui->slot] < 0) ui->slot = 0;   /* OPTIONAL is its own tab now */
    ui->slot_run = ui->slot;
    ui->slot_pos = (float)ui->slot;
    ui->list_open = 0;
    ui->bld_open = 0;
    assembly_open_slot(ui, d);
}

void garage_open_assembly(garage_ui *ui, const garage_data *d) { assembly_open(ui, d); }

/* OPTIONAL PARTS: the options owned, in option-bit order (as the game lists them). */
#define OPT_ROWS 5
#define OPT_LIST_ROWS 10   /* ASSEMBLY's OPTIONS tab */
static int option_list(const garage_data *d, int out[ACR_GEN1_OPTION_MAX]) {
    int n = 0;
    for (int b = 0; b < ACR_GEN1_OPTION_MAX; ++b)
        if (d->hangar->owned[ACR_GEN1_CAT_OPTION][b] && d->cat->part[ACR_GEN1_CAT_OPTION][b].present) out[n++] = b;
    return n;
}

/* Fits or takes off option `bit`, with the garage's messages. */
static garage_command toggle_option(garage_ui *ui, garage_data *d, int bit) {
    if (bit == (int)ACR_GEN1_OPTION_MODERN_BIT && !d->have_pad && !((d->hangar->options >> bit) & 1u)) {
        say(ui, "MODERN CONTROLS NEED A TWIN-STICK CONTROLLER.");
        return GC_NONE;
    }
    const uint16_t before = d->hangar->options;
    const acr_gen1_result r = acr_gen1_garage_option(d->hangar, d->cat, (unsigned)bit, !((before >> bit) & 1u));
    if (r != ACR_GEN1_OK) {
        if (r == ACR_GEN1_NO_OPTION_SLOTS && (before & ACR_GEN1_OPTION_MODERN)) say(ui, "SP-MODERN USES EVERY OPTION SLOT.");
        else say(ui, result_text(r));
        return GC_NONE;
    }
    if (before & (uint16_t)~d->hangar->options & (uint16_t)~ACR_GEN1_OPTION_MODERN)
        say(ui, "OTHER OPTIONAL PARTS UNEQUIPPED.");
    return GC_CHANGED;
}

/* CHANGE COLOR (AC1Recomp menus-screens.md §2l). Its menu: CHANGE PATTERN
 * (the 15 ready-made patterns: not built yet) and EDIT COLOR. The part
 * menu: GENERAL, HEAD, CORE, ARMS, LEGS, DEFAULT. The editor: up / down
 * pick R, G or B; left / right -1 / +1 (LB / RB: -2 / +2, the game's
 * L1 / R1 held); triangle / Tab the next colour; A keeps; B puts the part
 * back as it was (GENERAL: all four).
 * RANDOM (owner, 2026-12-01): the part menu's RANDOM row gives the whole AC a
 * new random scheme at once (press again for another); X / Square on a part
 * row randomizes that part (GENERAL: the whole AC); X / Square in the editor
 * randomizes the part being edited, and B still puts it back.
 * FROM EMBLEM (owner, 2026-12-01; the old Raven card builder's rule): the
 * worn emblem's 4 most used colours, most used first, as BASE, OPTIONAL,
 * DETAIL and JOINT on the whole AC (acr_gen1_paint_from_image). */
enum { PM_PATTERN, PM_EDIT, PM_COUNT };
static const char *const k_paint_menu[PM_COUNT] = { "CHANGE PATTERN", "EDIT COLOR" };
#define PAINT_PARTS 8   /* GENERAL, HEAD, CORE, ARMS, LEGS, RANDOM, FROM EMBLEM, DEFAULT */
#define PAINT_ROW_RANDOM (PAINT_PARTS - 3)
#define PAINT_ROW_EMBLEM (PAINT_PARTS - 2)
static const char *const k_paint_part[PAINT_PARTS] = { "GENERAL", "HEAD", "CORE", "ARMS", "LEGS", "RANDOM", "FROM EMBLEM",
                                                        "DEFAULT" };
static const int k_paint_part_id[PAINT_ROW_RANDOM] = {
    ACR_GEN1_PAINT_GENERAL, ACR_GEN1_PAINT_HEAD, ACR_GEN1_PAINT_CORE, ACR_GEN1_PAINT_ARMS, ACR_GEN1_PAINT_LEGS };
static const char *const k_colour_name[4] = { "BASE COLOR", "OPTIONAL COLOR", "DETAIL COLOR", "JOINT COLOR" };

static garage_command paint_input(garage_ui *ui, garage_data *d, garage_action a) {
    uint8_t (*paint)[4][3] = d->hangar->paint;
    if (ui->paint_step == 0) {
        if (a == GA_UP || a == GA_DOWN) ui->paint_menu = (ui->paint_menu + 1) % PM_COUNT;
        if (a == GA_CANCEL) ui->screen = 0;
        if (a != GA_OK) return GC_NONE;
        if (ui->paint_menu == PM_PATTERN) { say(ui, "NOT AVAILABLE YET."); return GC_NONE; }
        ui->paint_step = 1;
        ui->paint_part_cur = 0;
        return GC_NONE;
    }
    if (ui->paint_step == 1) {
        if (a == GA_UP) ui->paint_part_cur = (ui->paint_part_cur + PAINT_PARTS - 1) % PAINT_PARTS;
        if (a == GA_DOWN) ui->paint_part_cur = (ui->paint_part_cur + 1) % PAINT_PARTS;
        if (a == GA_CANCEL) ui->paint_step = 0;
        if ((a == GA_EXTRA && ui->paint_part_cur != PAINT_ROW_EMBLEM) ||
            (a == GA_OK && ui->paint_part_cur == PAINT_ROW_RANDOM)) {   /* RANDOM */
            const int whole = ui->paint_part_cur >= PAINT_ROW_RANDOM;
            acr_gen1_paint_random(paint, whole ? ACR_GEN1_PAINT_GENERAL : k_paint_part_id[ui->paint_part_cur],
                                  (uint32_t)SDL_rand_bits());
            say(ui, whole || ui->paint_part_cur == 0 ? "RANDOM COLORS: WHOLE AC." : "RANDOM COLORS.");
            return GC_CHANGED;
        }
        if (a != GA_OK) return GC_NONE;
        if (ui->paint_part_cur == PAINT_ROW_EMBLEM) {   /* FROM EMBLEM: at once */
            static uint8_t px[EMBLEM_SIZE * EMBLEM_SIZE * 4];
            if (!d->hangar->emblem[0]) { say(ui, "NO EMBLEM. PICK ONE IN GARAGE > EMBLEM."); return GC_NONE; }
            const int n = emblem_pixels(d->hangar->emblem, px);
            if (!n || !acr_gen1_paint_from_image(paint, px, n)) { say(ui, "CAN'T READ THE EMBLEM."); return GC_NONE; }
            say(ui, "EMBLEM COLORS.");
            return GC_CHANGED;
        }
        if (ui->paint_part_cur == PAINT_PARTS - 1) {   /* DEFAULT: at once, no question */
            if (!d->paint_default) return GC_NONE;
            acr_gen1_paint_fill(paint, d->paint_default);
            say(ui, "DEFAULT COLORS.");
            return GC_CHANGED;
        }
        memcpy(ui->paint_backup, paint, sizeof ui->paint_backup);
        ui->paint_step = 2;
        ui->paint_colour = ACR_GEN1_COLOUR_BASE;
        ui->paint_channel = 0;
        return GC_NONE;
    }
    const int part = k_paint_part_id[ui->paint_part_cur];
    if (a == GA_UP) ui->paint_channel = (ui->paint_channel + 2) % 3;
    if (a == GA_DOWN) ui->paint_channel = (ui->paint_channel + 1) % 3;
    if (a == GA_INFO) ui->paint_colour = (ui->paint_colour + 1) % 4;
    if (a == GA_EXTRA) acr_gen1_paint_random(paint, part, (uint32_t)SDL_rand_bits());   /* B still undoes it */
    int step = 0;
    if (a == GA_LEFT) step = -1;
    if (a == GA_RIGHT) step = 1;
    if (a == GA_PREV_TAB) step = -2;
    if (a == GA_NEXT_TAB) step = 2;
    if (step) {
        const int v = acr_gen1_paint_get((const uint8_t (*)[4][3])paint, part, ui->paint_colour, ui->paint_channel);
        acr_gen1_paint_set(paint, part, ui->paint_colour, ui->paint_channel, v + step);
    }
    if (a == GA_OK) { ui->paint_step = 1; return GC_CHANGED; }   /* keep */
    if (a == GA_CANCEL) {                                        /* put the part back */
        if (part == ACR_GEN1_PAINT_GENERAL) memcpy(paint, ui->paint_backup, sizeof ui->paint_backup);
        else memcpy(paint[part], ui->paint_backup[part], sizeof paint[part]);
        ui->paint_step = 1;
    }
    return GC_NONE;
}

/* ---- input ---- */

/* NEW GAME asks for a second A on it (any other press cancels). */
static int g_new_game_armed;

/* Opens a menu entry. *err: it could not be opened (a message says why). */
static garage_command choose(garage_ui *ui, garage_data *d, int id, int *err) {
    *err = 0;
    if (id != M_NEWGAME) g_new_game_armed = 0;
    if (!menu_ready(id)) { say(ui, "NOT AVAILABLE YET."); *err = 1; return GC_NONE; }
    switch (id) {
        case M_GARAGE: open_page(ui, GARAGE_PAGE_GARAGE); return GC_NONE;
        case M_SYSTEM: open_page(ui, GARAGE_PAGE_SYSTEM); return GC_NONE;
        case M_SETTINGS: open_page(ui, GARAGE_PAGE_SETTINGS); return GC_NONE;
        case M_BACK: ui->page = k_page_parent[ui->page]; return GC_NONE;
        case M_ASSEMBLY: assembly_open(ui, d); return GC_NONE;
        case M_PERFORMANCE: {
            /* The game opens the page only on a complete AC (menu 0x80092BB4's caller). */
            acr_gen1_perf_build b;
            acr_gen1_garage_perf_build(d->hangar, d->cat, 0, &b);
            if (acr_gen1_perf_complete(&b)) ui->screen = 3;
            else { say(ui, "YOUR EQUIPMENT IS INCOMPLETE."); *err = 1; }
            return GC_NONE;
        }
        case M_OPTIONS: {
            int l[ACR_GEN1_OPTION_MAX];
            if (!option_list(d, l)) { say(ui, "NO OPTIONAL PARTS AVAILABLE."); *err = 1; return GC_NONE; }
            ui->screen = 4;
            ui->opt = ui->opt_top = 0;
            return GC_NONE;
        }
        case M_COLOR:
            /* The game needs a head, arms and legs to open it (§2l). */
            if (d->hangar->fitted[ACR_GEN1_SLOT_HEAD] == ACR_GEN1_NO_PART || d->hangar->fitted[ACR_GEN1_SLOT_ARMS] == ACR_GEN1_NO_PART ||
                d->hangar->fitted[ACR_GEN1_SLOT_LEGS] == ACR_GEN1_NO_PART) { say(ui, "YOUR EQUIPMENT IS INCOMPLETE."); *err = 1; return GC_NONE; }
            ui->screen = 5;
            ui->paint_step = 0;
            ui->paint_menu = 1;
            return GC_NONE;
        case M_SHOP: ui->screen = 2; ui->confirm = 0; ui->specs_open = 0; ui->shop = ui->shop_top = 0; return GC_NONE;
        case M_EMBLEM: ui->screen = 6; ui->em_cur = ui->em_top = ui->em_del = 0; return GC_NONE;
        case M_ROGUE: return GC_ROGUE;
        case M_ARENA: ui->arena_row = -1; return GC_ARENA;   /* the whole list */
        /* the hub's arena entries open their own arena (arena_open_at): Phantasma, MoA SUB-ARENA, MoA ladders, then the Ex Arenas list */
        case M_AR_PP: ui->arena_row = 0; return GC_ARENA;
        case M_AR_MOA_SUB: ui->arena_row = 1; return GC_ARENA;
        case M_AR_MOA: ui->arena_row = 2; return GC_ARENA;
        case M_AR_COMM: ui->arena_row = ARENA_ROW_COMMUNITY; return GC_ARENA;
        case M_AR_ACR: ui->arena_row = ARENA_ROW_ACR; return GC_ARENA;
        case M_AR_ACR2: ui->arena_row = ARENA_ROW_ACR2; return GC_ARENA;
        case M_AR_EX: ui->arena_row = ARENA_ROW_EX; return GC_ARENA;
        case M_GEN2_ARENA: ui->arena_row = ARENA_ROW_AC2; return GC_ARENA;   /* [Gen2] */
        case M_GEN2_GARAGE: return GC_GEN2_GARAGE;   /* [Gen2] B2 */
        case M_GEN2_MISSIONS: return GC_GEN2_MISSIONS;   /* [Gen2] AC2 story missions */
        case M_AR_AC1: return GC_AC1_WORKBENCH;   /* only reached when the workbench is on */
        case M_MISSIONS: return GC_MISSIONS;
        case M_MAIL: return GC_MAIL;
        case M_TRAINING: return GC_TRAINING;
        case M_REPLAYS: return GC_REPLAYS;
        case M_CHALLENGES: return GC_CHALLENGES;
        case M_CAREER: return GC_CAREER;
        case M_CONTROLS: return GC_CONTROLS;
        case M_VIDEO: return GC_VIDEO;
        case M_AUDIO: return GC_AUDIO;
        case M_GRAPHICS: return GC_GRAPHICS;
        case M_ACCESS: return GC_ACCESS;
        case M_AI: return GC_AI;
        case M_UPDATES: return GC_UPDATES;
        case M_SAVELOC: return GC_SAVELOC;
        case M_REIMPORT: return GC_REIMPORT;
        case M_SAVE: return GC_SAVE;
        case M_AI_PILOT: return GC_AI_PILOT;
        case M_AI_TRAINING: ai_pilot_settings_toggle(); return GC_NONE;   /* (its own file, saved at once) */
        case M_AUTOSAVE:   /* A flips it; main.c saves at once when it goes on */
            g_settings.autosave = !g_settings.autosave;
            settings_save();
            return GC_AUTOSAVE;
        case M_NEWGAME:
            if (!g_new_game_armed) { g_new_game_armed = 1; say(ui, "A AGAIN: NEW GAME. YOUR SAVE AND ARENA RANKS ARE REPLACED."); return GC_NONE; }
            g_new_game_armed = 0;
            return GC_NEWGAME;
        case M_LOAD: return GC_LOAD;
        case M_JOIN_PARTNER: return GC_NET_JOIN;
        case M_P2_SCREEN: return GC_SPLIT_SCREEN_NEXT;
        case M_P2_SOUND: return GC_SPLIT_SOUND_NEXT;
        case M_DISCONNECT:
            if (!g_disconnect_armed) { g_disconnect_armed = 1; say(ui, "A AGAIN: DISCONNECT FROM YOUR PARTNER."); return GC_NONE; }
            g_disconnect_armed = 0;
            return GC_NET_DISCONNECT;
        case M_QUIT: case M_EXIT_RUN: return GC_QUIT;
        default: break;
        }
    if (id == M_TEST || id == M_GEN2_TEST || id == M_NETWORK || id == M_SPLIT || id == M_LAN || id == M_ONLINE || id == M_VERSUS) {
        acr_gen1_fit_numbers n;
        const unsigned fail = acr_gen1_garage_check(d->hangar, d->cat, &n);
        if (!fail) return id == M_TEST ? GC_TEST : id == M_GEN2_TEST ? GC_GEN2_TEST : id == M_SPLIT ? GC_SPLIT : id == M_LAN ? GC_LAN : id == M_VERSUS ? GC_NET_VERSUS :
                           id == M_ONLINE ? GC_ONLINE : GC_NETWORK;
        say(ui, fail & ACR_GEN1_FAIL_MISSING_PART ? "AC EQUIPMENT INCOMPLETE." :
                fail & ACR_GEN1_FAIL_NO_BOOSTER ? "THESE LEGS NEED A BOOSTER." :
                fail & ACR_GEN1_FAIL_ENERGY ? "ENERGY OUTPUT TOO LOW." :
                fail & ACR_GEN1_FAIL_ARM_LOAD ? "ARM LOAD OVER THE CORE'S LIMIT." :
                fail & ACR_GEN1_FAIL_WEIGHT ? "TOO HEAVY FOR THESE LEGS." :
                "TOO MANY OPTIONAL PARTS FOR THIS CORE.");
        *err = 1;
    }
    return GC_NONE;
}

/* The hangar menu: Left / Right move the columns under the focus spot,
 * Up / Down the items under it; neither wraps. */
static garage_command xmb_input(garage_ui *ui, garage_data *d, garage_action a) {
    const int n = col_items(ui->xmb_col);
    if (ui->xmb_row >= n) ui->xmb_row = n - 1;
    const int col = ui->xmb_col, row = ui->xmb_row;
    if (a == GA_LEFT && col > 0) { --ui->xmb_col; ui->xmb_row = 0; ui->xmb_rpos = 0; }
    if (a == GA_RIGHT && col + 1 < X_COLS) { ++ui->xmb_col; ui->xmb_row = 0; ui->xmb_rpos = 0; }
    if (a == GA_UP && row > 0) {
        int r = row - 1;
        while (r > 0 && is_heading(col_item(col, r))) --r;
        if (!is_heading(col_item(col, r))) ui->xmb_row = r;
    }
    if (a == GA_DOWN && row + 1 < n) {
        int r = row + 1;
        while (r + 1 < n && is_heading(col_item(col, r))) ++r;
        if (!is_heading(col_item(col, r))) ui->xmb_row = r;
    }
    if (ui->xmb_col != col || ui->xmb_row != row) {
        ui->xmb_hold_ms = 0;   /* the details wait for a new 1.5 s hold */
        g_new_game_armed = 0;
        g_disconnect_armed = 0;
        sfx_ui(SFX_UI_CURSOR);
        return GC_NONE;
    }
    if (a != GA_OK) { g_new_game_armed = 0; g_disconnect_armed = 0; return GC_NONE; }
    if (!item_available(col_item(col, row))) return GC_NONE;   /* crossed out: nothing happens */
    int err = 0;
    const garage_command c = choose(ui, d, col_item(col, row), &err);
    sfx_ui(err ? SFX_UI_BACK : SFX_UI_OK);
    ui->xmb_hold_ms = 0;
    return c;
}

/* Fits the part the ASSEMBLY cursor is on; the garage's messages. */
static garage_command assembly_fit(garage_ui *ui, garage_data *d, int quiet_if_fitted) {
    int list[LIST_MAX];
    const int n = assembly_list(ui, d, list);
    if (n == 0) return GC_NONE;
    if (ui->list >= n) ui->list = n - 1;
    const int s = k_rows[ui->slot], index = list[ui->list];
    if (index == (int)d->hangar->fitted[s]) {
        if (!quiet_if_fitted) { say(ui, "ALREADY EQUIPPED."); sfx_ui(SFX_UI_BACK); }
        return GC_NONE;
    }
    uint32_t removed = 0;
    const acr_gen1_result r = acr_gen1_garage_fit(d->hangar, d->cat, (acr_gen1_slot)s, (unsigned)index, &removed);
    if (r != ACR_GEN1_OK) { say(ui, result_text(r)); sfx_ui(SFX_UI_BACK); return GC_NONE; }
    if (removed) {
        char text[96] = "UNEQUIPPED:";
        for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k)
            if (removed & (1u << k)) { SDL_strlcat(text, " ", sizeof text); SDL_strlcat(text, slot_short(k), sizeof text); }
        say(ui, text);
    }
    return GC_CHANGED;
}

/* GARAGE > ASSEMBLY, the original garage's navigation (user, 2026-11-28,
 * from a Project Phantasma recording): two tabs, L1 / R1 switch them.
 * PARTS: up / down change the slot (the box's arrows), left / right look
 * through the parts you own; A fits the one shown (with the equip sound);
 * Y opens the details window (numbers and the shop's text).
 * OPTIONS: the option parts as a check list, up / down choose, A fits or
 * takes off. */
static garage_command builds_input(garage_ui *ui, garage_data *d, garage_action a);
static void bld_open(garage_ui *ui, const garage_data *d);
static garage_command assembly_input(garage_ui *ui, garage_data *d, garage_action a) {
    if (ui->bld_open) return builds_input(ui, d, a);
    if (a == GA_EXTRA) {   /* BUILDS: the saved builds (docs/BUILDS.md) */
        if (d->builds && !ui->rogue) { bld_open(ui, d); sfx_ui(SFX_UI_OK); }
        return GC_NONE;
    }
    if (a == GA_START) {   /* Start / T: AC TEST straight from here, back here after (2026-12-17) */
        if (ui->rogue) return GC_NONE;
        int err = 0;
        ui->specs_open = 0;
        const garage_command c = choose(ui, d, M_TEST, &err);
        sfx_ui(c == GC_TEST ? SFX_UI_OK : SFX_UI_BACK);
        return c;
    }
    if (a == GA_PREV_TAB || a == GA_NEXT_TAB) {
        ui->asm_tab = !ui->asm_tab; ui->specs_open = 0; sfx_ui(SFX_UI_CURSOR);
        return GC_NONE;
    }
    if (a == GA_CANCEL && ui->specs_open) { ui->specs_open = 0; sfx_ui(SFX_UI_BACK); return GC_NONE; }
    if (a == GA_CANCEL) { ui->screen = 0; ui->specs_open = 0; ui->asm_tab = 0; sfx_ui(SFX_UI_BACK); return GC_NONE; }
    if (a == GA_INFO) { ui->specs_open = !ui->specs_open; sfx_ui(ui->specs_open ? SFX_UI_OK : SFX_UI_BACK); return GC_NONE; }
    if (ui->asm_tab) {   /* OPTIONS */
        int l[ACR_GEN1_OPTION_MAX];
        const int n = option_list(d, l);
        if (n == 0) return GC_NONE;
        if (a == GA_UP || a == GA_DOWN) {
            ui->opt = (ui->opt + (a == GA_UP ? n - 1 : 1)) % n;
            if (ui->opt < ui->opt_top) ui->opt_top = ui->opt;
            if (ui->opt >= ui->opt_top + OPT_LIST_ROWS) ui->opt_top = ui->opt - OPT_LIST_ROWS + 1;
            sfx_ui(SFX_UI_CURSOR);
            return GC_NONE;
        }
        if (ui->opt >= n) ui->opt = n - 1;
        if (a == GA_OK) {
            const garage_command c = toggle_option(ui, d, l[ui->opt]);
            sfx_ui(c == GC_CHANGED ? SFX_UI_EQUIP : SFX_UI_BACK);
            return c;
        }
        return GC_NONE;
    }
    if (a == GA_UP || a == GA_DOWN) {   /* the slot; the optional row lives on the OPTIONS tab */
        do {
            ui->slot_run += a == GA_UP ? -1 : 1;
            ui->slot = ((ui->slot_run % ROWS) + ROWS) % ROWS;
        } while (k_rows[ui->slot] < 0);
        assembly_open_slot(ui, d);
        sfx_ui(SFX_UI_CURSOR);
        return GC_NONE;
    }
    int list[LIST_MAX];
    const int n = assembly_list(ui, d, list);
    if ((a == GA_LEFT || a == GA_RIGHT) && n > 1) {
        ui->list = (ui->list + (a == GA_LEFT ? n - 1 : 1)) % n;
        ui->asm_dir = a == GA_LEFT ? -1 : 1;
        ui->asm_dir_ms = 0;
        sfx_ui(SFX_UI_CURSOR);
        return GC_NONE;   /* looking is not fitting (user, 2026-11-28): A fits */
    }
    if (a == GA_OK) {
        const garage_command c = assembly_fit(ui, d, 0);
        if (c == GC_CHANGED) { sfx_ui(SFX_UI_EQUIP); if (!ui->message_ms) say(ui, "EQUIPPED."); }
        else if (!ui->message_ms) sfx_ui(SFX_UI_BACK);
        return c;
    }
    return GC_NONE;
}

static garage_command emblem_input(garage_ui *ui, garage_data *d, garage_action a);
static void emblem_draw(garage_ui *ui, const garage_data *d, float hud_w, int elapsed_ms);
int garage_emblem_open(const garage_ui *ui) { return ui->screen == 6 && !ui->rogue; }
garage_command garage_emblem_add(garage_ui *ui, garage_data *d, const char *path);

garage_command garage_input(garage_ui *ui, garage_data *d, garage_action a) {
    if (a == GA_NONE) return GC_NONE;
    if (hangar_menu(ui)) return xmb_input(ui, d, a);
    if (ui->screen == 0) {   /* a Rogue Arena run's garage menu */
        const int *ids;
        const int items = menu_items(ui, &ids);
        int *cur = menu_cursor(ui);
        if (*cur >= items) *cur = 0;
        if (a == GA_UP) *cur = (*cur + items - 1) % items;
        if (a == GA_DOWN) *cur = (*cur + 1) % items;
        if (a == GA_CANCEL) { *cur = items - 1; g_new_game_armed = 0; return GC_NONE; }
        if (a != GA_OK) { g_new_game_armed = 0; return GC_NONE; }
        const int id = ids[*cur];
        int err = 0;
        switch (id) {
        case M_GARAGE: open_page(ui, GARAGE_PAGE_GARAGE); return GC_NONE;
        case M_SYSTEM: open_page(ui, GARAGE_PAGE_SYSTEM); return GC_NONE;
        case M_SETTINGS: open_page(ui, GARAGE_PAGE_SETTINGS); return GC_NONE;
        case M_BACK: ui->page = k_page_parent[ui->page]; return GC_NONE;
        default: return choose(ui, d, id, &err);
        }
    }

    if (ui->screen == 5) return paint_input(ui, d, a);
    if (ui->screen == 6) return emblem_input(ui, d, a);

    if (ui->screen == 4) {   /* OPTIONAL PARTS */
        int l[ACR_GEN1_OPTION_MAX];
        const int n = option_list(d, l);
        if (a == GA_CANCEL || n == 0) { ui->screen = 0; return GC_NONE; }
        if (a == GA_UP && ui->opt > 0) --ui->opt;          /* no wrap, as the game's list */
        if (a == GA_DOWN && ui->opt + 1 < n) ++ui->opt;
        if (ui->opt >= n) ui->opt = n - 1;
        if (ui->opt < ui->opt_top) ui->opt_top = ui->opt;
        if (ui->opt >= ui->opt_top + OPT_ROWS) ui->opt_top = ui->opt - OPT_ROWS + 1;
        if (a == GA_OK) return toggle_option(ui, d, l[ui->opt]);
        return GC_NONE;
    }

    if (ui->screen == 3) {   /* PERFORMANCE: a display page, closed by either button */
        if (a == GA_OK || a == GA_CANCEL) ui->screen = 0;
        return GC_NONE;
    }

    if (ui->screen == 1) return assembly_input(ui, d, a);

    /* shop */
    static int slist[SHOP_MAX];
    const int n = shop_list(ui, d, slist);
    if (ui->shop >= n) ui->shop = n ? n - 1 : 0;
    if (ui->confirm) {
        if (a == GA_CANCEL) { ui->confirm = 0; sfx_ui(SFX_UI_BACK); }
        if (a != GA_OK || n == 0) return GC_NONE;
        ui->confirm = 0;
        const acr_gen1_category cat = (acr_gen1_category)SHOP_CAT(slist[ui->shop]);
        const unsigned part = (unsigned)SHOP_PART(slist[ui->shop]);
        const acr_gen1_result r = ui->shop_sell ? acr_gen1_shop_sell(d->hangar, d->cat, cat, part)
                                                : acr_gen1_shop_buy(d->hangar, d->cat, cat, part);
        if (r != ACR_GEN1_OK) { say(ui, result_text(r)); sfx_ui(SFX_UI_BACK); return GC_NONE; }
        say(ui, ui->shop_sell ? "SOLD." : "BOUGHT.");
        sfx_ui(SFX_UI_EQUIP);
        /* the part leaves the list either way (bought: owned now) */
        move_cursor(&ui->shop, &ui->shop_top, shop_list(ui, d, slist), 0);
        return GC_CHANGED;
    }
    if (a == GA_INFO) { ui->specs_open = !ui->specs_open; sfx_ui(ui->specs_open ? SFX_UI_OK : SFX_UI_BACK); return GC_NONE; }
    if (a == GA_CANCEL && ui->specs_open) { ui->specs_open = 0; sfx_ui(SFX_UI_BACK); return GC_NONE; }
    if (a == GA_UP) { move_cursor(&ui->shop, &ui->shop_top, n, -1); sfx_ui(SFX_UI_CURSOR); }
    if (a == GA_DOWN) { move_cursor(&ui->shop, &ui->shop_top, n, 1); sfx_ui(SFX_UI_CURSOR); }
    if ((a == GA_LEFT || a == GA_RIGHT) && !ui->shop_sell) {   /* SELL has no folders */
        sfx_ui(SFX_UI_CURSOR);
        ui->shop_cat = (ui->shop_cat + (a == GA_LEFT ? ACR_GEN1_CAT_COUNT - 1 : 1)) % ACR_GEN1_CAT_COUNT;
        ui->shop = ui->shop_top = 0;
    }
    if (a == GA_PREV_TAB || a == GA_NEXT_TAB) {   /* L1 / R1: BUY and SELL tabs */
        ui->shop_sell = !ui->shop_sell; ui->shop = ui->shop_top = 0; sfx_ui(SFX_UI_CURSOR);
        if (ui->shop_sell && ui->shop_sort == SHOP_SORT_AFFORD) ui->shop_sort = SHOP_SORT_LIST;
    }
    if (a == GA_EXTRA) {   /* X: the list's order */
        ui->shop_sort = shop_sort_next(ui);
        ui->shop = ui->shop_top = 0;
        say(ui, k_shop_sort_name[ui->shop_sort]);
        sfx_ui(SFX_UI_CURSOR);
    }
    if (a == GA_CANCEL) { ui->screen = 0; sfx_ui(SFX_UI_BACK); }
    if (a == GA_OK && n > 0) { ui->confirm = 1; ui->specs_open = 0; sfx_ui(SFX_UI_OK); }
    return GC_NONE;
}

/* ---- drawing ---- */

#define PANEL_W 250.0f

void garage_view_rect(float hud_w, float *x, float *y, float *w, float *h) {
    *x = PANEL_W + 24;
    *y = 34;
    *w = hud_w - 2 * (PANEL_W + 24);
    *h = 400;
}

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define BAD UI_BAD
#define GOOD UI_GOOD

static void panel(float x, float y, float w, float h) {
    ui_panel(x, y, w, h);
}

/* Text wrapped to `cols` characters a line at spaces; returns the y after it. */
static float wrapped(float x, float y, const char *text, int cols, uint8_t r, uint8_t g, uint8_t b) {
    char line[96];
    while (*text) {
        while (*text == ' ') ++text;
        int n = (int)SDL_strlen(text);
        if (n > cols) {
            n = cols;
            while (n > 0 && text[n] != ' ') --n;
            if (n == 0) n = cols;
        }
        if (n > (int)sizeof line - 1) n = (int)sizeof line - 1;
        memcpy(line, text, (size_t)n);
        line[n] = 0;
        if (n) { acr_hud_text(x, y, line, r, g, b); y += 12; }
        text += n;
    }
    return y;
}

/* The disc's shop text for a part (MIS.T), or an option's description. */
static void part_text(const garage_data *d, int cat, int index, float x, float y) {
    if (!d->specs || index < 0 || index >= ACR_GEN1_PART_MAX || !d->specs->present[cat][index]) return;
    char all[3 * 76 + 4] = "";
    for (int k = 0; k < d->specs->text_n[cat][index]; ++k) {
        if (k) SDL_strlcat(all, " ", sizeof all);
        SDL_strlcat(all, d->specs->text[cat][index][k], sizeof all);
    }
    wrapped(x, y, all, 28, DIM);
}

static const char *part_name(const garage_data *d, int cat, int index) {
    if (index == ACR_GEN1_NO_PART) return "NO EQUIP";
    const char *n = d->names ? d->names[cat][index] : "";
    return n[0] ? n : "?";
}

/* What a slot row shows: a two-slot back unit (52 and up) fills both back
 * rows, as it sits on both shoulders. */
static unsigned shown_fitted(const garage_data *d, int s) {
    const unsigned v = d->hangar->fitted[s];
    if (v != ACR_GEN1_NO_PART || (s != ACR_GEN1_SLOT_BACK_L && s != ACR_GEN1_SLOT_BACK_R)) return v;
    const unsigned o = d->hangar->fitted[s == ACR_GEN1_SLOT_BACK_L ? ACR_GEN1_SLOT_BACK_R : ACR_GEN1_SLOT_BACK_L];
    return o != ACR_GEN1_NO_PART && o >= 52 ? o : v;
}

/* Price, weight and drain of a part, in the right-hand column. */
static void part_info(const garage_data *d, int cat, int index, float x, float y) {
    if (index == ACR_GEN1_NO_PART || index < 0) return;
    const acr_gen1_catalog_part *p = &d->cat->part[cat][index];
    char line[64];
    acr_hud_text(x, y, part_name(d, cat, index), HILITE);
    SDL_snprintf(line, sizeof line, "PRICE     %8u", (unsigned)p->price);
    acr_hud_text(x, y + 12, line, WHITE);
    if (cat == ACR_GEN1_CAT_OPTION) {
        if (index == (int)ACR_GEN1_OPTION_MODERN_BIT) {
            acr_hud_text(x, y + 24, "SLOTS          ALL", WHITE);
            acr_hud_text(x, y + 36, "MODERN CONTROLS:", DIM);
            acr_hud_text(x, y + 48, "TWIN STICKS, HARD LOCK", DIM);
            acr_hud_text(x, y + 60, "WEAKER FCS AND BLADE", DIM);
            return;
        }
        SDL_snprintf(line, sizeof line, "SLOTS     %8u", p->slots);
        acr_hud_text(x, y + 24, line, WHITE);
        part_text(d, cat, index, x, y + 44);
        return;
    }
    SDL_snprintf(line, sizeof line, "WEIGHT    %8u", p->stats.weight);
    acr_hud_text(x, y + 24, line, WHITE);
    SDL_snprintf(line, sizeof line, cat == ACR_GEN1_CAT_GENERATOR ? "OUTPUT    %8u" : "EN. DRAIN %8u",
                 p->stats.energy_drain);
    acr_hud_text(x, y + 36, line, WHITE);
    SDL_snprintf(line, sizeof line, "OWNED     %5u/%2u", d->hangar->owned[cat][index],
                 acr_gen1_fitted_copies(d->hangar, (acr_gen1_category)cat, (unsigned)index));
    acr_hud_text(x, y + 48, line, DIM);
    part_text(d, cat, index, x, y + 68);
}

/* The build's totals and what keeps it from a test. */
static void totals(const garage_data *d, float x, float y) {
    acr_gen1_fit_numbers n;
    const unsigned fail = acr_gen1_garage_check(d->hangar, d->cat, &n);
    acr_gen1_fit_build b;
    acr_gen1_garage_build(d->hangar, d->cat, &b);
    const acr_gen1_build *p = &b.parts;
    const long ap = (p->head.present ? p->head.stat_2c : 0) + (p->core.present ? p->core.stat_2c : 0) +
                    (p->arms.present ? p->arms.stat_2c : 0) + (p->legs.present ? p->legs.stat_2c : 0);
    char line[64];
    acr_hud_text(x, y, "AC STATUS", HILITE);
    SDL_snprintf(line, sizeof line, "AP        %8ld", ap);
    acr_hud_text(x, y + 14, line, WHITE);
    SDL_snprintf(line, sizeof line, "WEIGHT   %5u/%5u", (unsigned)n.carried_weight, p->legs.carry_limit);
    acr_hud_text(x, y + 26, line, fail & ACR_GEN1_FAIL_WEIGHT ? 255 : 220, fail & ACR_GEN1_FAIL_WEIGHT ? 90 : 230,
                 fail & ACR_GEN1_FAIL_WEIGHT ? 70 : 235);
    SDL_snprintf(line, sizeof line, "ARM LOAD %5u/%5u", (unsigned)n.arm_load, p->core.carry_limit);
    if (fail & ACR_GEN1_FAIL_ARM_LOAD) acr_hud_text(x, y + 38, line, BAD); else acr_hud_text(x, y + 38, line, WHITE);
    SDL_snprintf(line, sizeof line, "EN. SPARE %8ld", (long)n.energy_surplus);
    if (fail & ACR_GEN1_FAIL_ENERGY) acr_hud_text(x, y + 50, line, BAD); else acr_hud_text(x, y + 50, line, WHITE);
    SDL_snprintf(line, sizeof line, "OPTIONS     %2u/%2u", (unsigned)n.option_slots_used, b.core_option_slots);
    if (fail & ACR_GEN1_FAIL_OPTION_SLOTS) acr_hud_text(x, y + 62, line, BAD); else acr_hud_text(x, y + 62, line, WHITE);
    if (!fail) acr_hud_text(x, y + 80, "READY FOR SORTIE", GOOD);
    else {
        float ly = y + 80;
        if (fail & ACR_GEN1_FAIL_MISSING_PART) { acr_hud_text(x, ly, "PARTS MISSING", BAD); ly += 12; }
        if (fail & ACR_GEN1_FAIL_NO_BOOSTER) { acr_hud_text(x, ly, "NO BOOSTER", BAD); ly += 12; }
        if (fail & ACR_GEN1_FAIL_ENERGY) { acr_hud_text(x, ly, "ENERGY SHORT", BAD); ly += 12; }
        if (fail & ACR_GEN1_FAIL_ARM_LOAD) { acr_hud_text(x, ly, "ARMS OVERLOADED", BAD); ly += 12; }
        if (fail & ACR_GEN1_FAIL_WEIGHT) { acr_hud_text(x, ly, "OVERWEIGHT", BAD); ly += 12; }
        if (fail & ACR_GEN1_FAIL_OPTION_SLOTS) acr_hud_text(x, ly, "OPTION SLOTS FULL", BAD);
    }
}

/* OPTIONAL PARTS (Master of Arena's garage page, AC1Recomp menus-screens.md
 * §2j): the owned options, 5 rows at a time (fitted ones marked), the
 * highlighted one's type, the slots it needs and the core has free, its
 * description; its model turns in the middle (garage_option_model). */
static void options_page(const garage_ui *ui, const garage_data *d, float lx, float rx) {
    int l[ACR_GEN1_OPTION_MAX];
    const int n = option_list(d, l);
    char line[64];
    acr_hud_text(lx + 10, 46, "OPTIONAL PARTS", HILITE);
    for (int i = ui->opt_top; i < n && i < ui->opt_top + OPT_ROWS; ++i) {
        const float y = 72 + (float)(i - ui->opt_top) * 24;
        const int fitted = (d->hangar->options >> l[i]) & 1u, sel = i == ui->opt;
        if (sel) ui_select(lx + 4, y - 5, PANEL_W - 8, 18);
        SDL_snprintf(line, sizeof line, "%c %s", fitted ? '*' : ' ', part_name(d, ACR_GEN1_CAT_OPTION, l[i]));
        if (sel) acr_hud_text(lx + 14, y, line, HILITE);
        else if (fitted) acr_hud_text(lx + 14, y, line, GOOD);
        else acr_hud_text(lx + 14, y, line, WHITE);
    }
    if (ui->opt_top > 0) acr_hud_text(lx + PANEL_W - 20, 72, "^", DIM);
    if (ui->opt_top + OPT_ROWS < n) acr_hud_text(lx + PANEL_W - 20, 72 + (OPT_ROWS - 1) * 24, "v", DIM);
    if (n == 0) return;
    const int bit = l[ui->opt];
    const acr_gen1_catalog_part *p = &d->cat->part[ACR_GEN1_CAT_OPTION][bit];
    /* slots: the core's, less every fitted option's */
    const acr_gen1_catalog_part *core = d->hangar->fitted[ACR_GEN1_SLOT_CORE] < ACR_GEN1_PART_MAX
        ? &d->cat->part[ACR_GEN1_CAT_CORE][d->hangar->fitted[ACR_GEN1_SLOT_CORE]] : NULL;
    int used = 0;
    for (int b = 0; b < ACR_GEN1_OPTION_MAX; ++b)
        if (((d->hangar->options >> b) & 1u) && d->cat->part[ACR_GEN1_CAT_OPTION][b].present)
            used += b == (int)ACR_GEN1_OPTION_MODERN_BIT ? (core ? core->slots : 0) : d->cat->part[ACR_GEN1_CAT_OPTION][b].slots;
    const int free_slots = (core ? core->slots : 0) - used;
    float y = 72 + OPT_ROWS * 24 + 10;
    acr_hud_rect(lx + 8, y - 6, PANEL_W - 16, 1, 70, 90, 100, 255, 1);
    const char *type = d->specs && d->specs->type[ACR_GEN1_CAT_OPTION][bit][0] ? d->specs->type[ACR_GEN1_CAT_OPTION][bit]
                     : bit == (int)ACR_GEN1_OPTION_MODERN_BIT ? "MODERN CONTROLS" : "";
    acr_hud_text(lx + 10, y + 4, type, WHITE);
    if (bit == (int)ACR_GEN1_OPTION_MODERN_BIT) SDL_strlcpy(line, "ALL SLOTS REQUIRED", sizeof line);
    else SDL_snprintf(line, sizeof line, "%d SLOT%s REQUIRED", p->slots, p->slots == 1 ? "" : "S");
    acr_hud_text(lx + 10, y + 20, line, WHITE);
    SDL_snprintf(line, sizeof line, "%d SLOT%s AVAILABLE", free_slots, free_slots == 1 ? "" : "S");
    if (free_slots < 0) acr_hud_text(lx + 10, y + 32, line, BAD); else acr_hud_text(lx + 10, y + 32, line, WHITE);
    y += 56;
    if (bit == (int)ACR_GEN1_OPTION_MODERN_BIT)
        wrapped(lx + 10, y, "TWIN STICKS, HARD LOCK. WEAKER FCS AND BLADE.", 28, DIM);
    else part_text(d, ACR_GEN1_CAT_OPTION, bit, lx + 10, y);
    (void)rx;
}

static int pop_booted(const garage_ui *ui);
static void cand_box(const garage_ui *ui, float hud_w, float *x, float *y, float *w, float *h);
int garage_option_model(const garage_ui *ui, const garage_data *d, float hud_w,
                        float *x, float *y, float *w, float *h) {
    const int tab = ui->screen == 1 && ui->asm_tab;   /* ASSEMBLY's OPTIONS tab */
    if (ui->screen != 4 && !(tab && pop_booted(ui) && !ui->specs_open && !ui->bld_open)) return -1;
    int l[ACR_GEN1_OPTION_MAX];
    const int n = option_list(d, l);
    if (n == 0 || ui->opt >= n) return -1;
    if (tab) cand_box(ui, hud_w, x, y, w, h);
    else garage_view_rect(hud_w, x, y, w, h);
    return l[ui->opt];
}

/* A paint value (0..64) as the middle shade of the game's ramp (0..31 runs
 * from v down to 1, 32..64 from 31 down to v - 30: either way the middle is
 * about (v + 1) / 2), so the swatch looks like most of the painted part. */
static uint8_t shade8(uint8_t v) { const int m = (v + 1) / 2; return (uint8_t)((m > 31 ? 31 : m) * 255 / 31); }

static void paint_page(const garage_ui *ui, const garage_data *d, float lx) {
    const uint8_t (*paint)[4][3] = (const uint8_t (*)[4][3])d->hangar->paint;
    char line[64];
    acr_hud_text(lx + 10, 46, "CHANGE COLOR", HILITE);
    if (ui->paint_step == 0) {
        for (int i = 0; i < PM_COUNT; ++i) {
            const float y = 72 + i * 22.0f;
            const int sel = i == ui->paint_menu;
            if (sel) ui_select(lx + 4, y - 3, PANEL_W - 8, 14);
            if (i == PM_PATTERN) acr_hud_text(lx + 14, y, k_paint_menu[i], DIM);
            else if (sel) acr_hud_text(lx + 14, y, k_paint_menu[i], HILITE);
            else acr_hud_text(lx + 14, y, k_paint_menu[i], WHITE);
        }
        return;
    }
    if (ui->paint_step == 1) {
        acr_hud_text(lx + 10, 62, "EDIT COLOR", WHITE);
        for (int i = 0; i < PAINT_PARTS; ++i) {
            const float y = 86 + i * 22.0f;
            const int sel = i == ui->paint_part_cur;
            if (sel) ui_select(lx + 4, y - 3, PANEL_W - 8, 14);
            if (sel) acr_hud_text(lx + 14, y, k_paint_part[i], HILITE); else acr_hud_text(lx + 14, y, k_paint_part[i], WHITE);
            if (i < PAINT_ROW_RANDOM) {   /* the part's four colours */
                const int part = k_paint_part_id[i] == ACR_GEN1_PAINT_GENERAL ? ACR_GEN1_PAINT_CORE : k_paint_part_id[i];
                for (int c = 0; c < 4; ++c)
                    acr_hud_rect(lx + 130 + c * 26.0f, y - 2, 20, 11, shade8(paint[part][c][0]), shade8(paint[part][c][1]),
                                 shade8(paint[part][c][2]), 255, 1);
            }
        }
        return;
    }
    const int part = k_paint_part_id[ui->paint_part_cur];
    const int shown = part == ACR_GEN1_PAINT_GENERAL ? ACR_GEN1_PAINT_CORE : part;
    acr_hud_text(lx + 10, 66, k_paint_part[ui->paint_part_cur], WHITE);
    acr_hud_text(lx + 10, 82, k_colour_name[ui->paint_colour], HILITE);
    for (int c = 0; c < 4; ++c) {   /* the four colours, the one being edited framed */
        const float x = lx + 10 + c * 58.0f;
        acr_hud_rect(x, 100, 50, 24, shade8(paint[shown][c][0]), shade8(paint[shown][c][1]), shade8(paint[shown][c][2]), 255, 1);
        if (c == ui->paint_colour) acr_hud_rect(x - 2, 98, 54, 28, 255, 220, 120, 255, 0);
    }
    static const char *const k_rgb[3] = { "R", "G", "B" };
    static const uint8_t k_bar[3][3] = { { 220, 70, 60 }, { 80, 200, 90 }, { 80, 120, 230 } };
    for (int k = 0; k < 3; ++k) {
        const float y = 146 + k * 24.0f;
        const int sel = k == ui->paint_channel;
        const int v = paint[shown][ui->paint_colour][k];
        if (sel) ui_select(lx + 4, y - 5, PANEL_W - 8, 18);
        if (sel) acr_hud_text(lx + 12, y, k_rgb[k], HILITE); else acr_hud_text(lx + 12, y, k_rgb[k], WHITE);
        acr_hud_rect(lx + 30, y, 2.5f * ACR_GEN1_PAINT_MAX, 8, 30, 36, 42, 255, 1);
        acr_hud_rect(lx + 30, y, 2.5f * (float)v, 8, k_bar[k][0], k_bar[k][1], k_bar[k][2], 255, 1);
        SDL_snprintf(line, sizeof line, "%2d", v);
        if (sel) acr_hud_text(lx + 200, y, line, HILITE); else acr_hud_text(lx + 200, y, line, WHITE);
    }
    wrapped(lx + 10, 230, "LEFT/RIGHT: -1/+1  LB/RB: -2/+2  Y/TAB: NEXT COLOR  X/F: RANDOM  A: KEEP  B: CANCEL", 28, DIM);
}

/* PERFORMANCE (Master of Arena's garage page, AC1Recomp menus-screens.md
 * §2k): the AC's name, the rated rows with sub-items indented, OVERALL and
 * the GRADE on the left; AP, WEIGHT and PRICE on the right. */
static void performance_page(const garage_data *d, float lx, float rx) {
    acr_gen1_perf_build b;
    acr_gen1_perf o;
    acr_gen1_garage_perf_build(d->hangar, d->cat, 0, &b);
    acr_gen1_performance(&b, &o);
    const struct { const char *label; int sub; int32_t value; } rows[] = {
        { "OFFENSIVE POINT", 0, o.offensive }, { "DEFENSIVE POINT", 0, o.defensive },
        { "STABILITY", 0, o.stability }, { "MOBILITY", 0, o.mobility },
        { "MOVING SPEED", 1, o.moving_speed }, { "TURNING SPEED", 1, o.turning_speed },
        { "BOOST ABILITY", 1, o.boost_ability }, { "SUPPORT SYSTEM", 0, o.support },
        { "RADAR RANGE", 1, o.radar_range }, { "FCS PERFORMANCE", 1, o.fcs_performance },
    };
    char line[64];
    acr_hud_text(lx + 10, 46, d->hangar->ac_name[0] ? d->hangar->ac_name : "AC", HILITE);
    float y = 72;
    for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; ++i, y += 20) {
        acr_hud_text(lx + (rows[i].sub ? 24 : 10), y, rows[i].label, rows[i].sub ? 150 : 220,
                     rows[i].sub ? 165 : 230, rows[i].sub ? 175 : 235);
        SDL_snprintf(line, sizeof line, "%6ld", (long)rows[i].value);
        acr_hud_text(lx + 186, y, line, WHITE);
    }
    acr_hud_rect(lx + 8, y - 2, PANEL_W - 16, 1, 70, 90, 100, 255, 1);
    y += 8;
    acr_hud_text(lx + 10, y, "OVERALL", 220, 230, 235);
    SDL_snprintf(line, sizeof line, "%6ld", (long)o.overall);
    acr_hud_text(lx + 186, y, line, HILITE);
    y += 34;
    acr_hud_text(lx + 10, y, "GRADE", 220, 230, 235);
    static const uint8_t k_grade_rgb[5][3] = {
        { 255, 90, 70 }, { 220, 230, 235 }, { 120, 220, 150 }, { 120, 200, 255 }, { 255, 220, 120 } };
    const uint8_t *g = k_grade_rgb[o.grade];
    acr_hud_text(lx + 100, y, acr_gen1_grade_name(o.grade), g[0], g[1], g[2]);

    acr_hud_text(rx + 10, 46, "AC STATUS", HILITE);
    SDL_snprintf(line, sizeof line, "AP        %8ld", (long)o.ap);
    acr_hud_text(rx + 10, 72, line, WHITE);
    SDL_snprintf(line, sizeof line, "WEIGHT    %8ld", (long)o.weight);
    acr_hud_text(rx + 10, 92, line, WHITE);
    SDL_snprintf(line, sizeof line, "PRICE     %8ld", (long)o.price);
    acr_hud_text(rx + 10, 112, line, WHITE);
    acr_hud_text(rx + 10, 150, "GRADE BY OVERALL", DIM);
    static const char *const k_scale[] = {
        "25000+  SUPERFINE", "20000+  GREAT", "15000+  FINE", "10000+  OK", "BELOW   POOR" };
    for (int i = 0; i < 5; ++i) {
        const int lit = 4 - i == (int)o.grade;
        if (lit) acr_hud_text(rx + 18, 168 + i * 16, k_scale[i], HILITE);
        else acr_hud_text(rx + 18, 168 + i * 16, k_scale[i], DIM);
    }
}

/* ---- the hangar menu (mockup A) ---- */

/* Eases `pos` towards `to`: about 95% of the way in 0.25 s (the mockup's
 * 0.28 s ease-out slide). */
static void ease(float *pos, float to, int elapsed_ms) {
    float k = (float)elapsed_ms / 80.0f;
    if (k > 1.0f) k = 1.0f;
    *pos += (to - *pos) * k;
    if (*pos - to < 0.002f && to - *pos < 0.002f) *pos = to;
}

/* ---- menu flair (2026-12-17, VISUALS = UPGRADED): things that move on
 * the terminals. Thin lines in the CRT's own green, kept clear of the
 * text. ORIGINAL draws none of them. ---- */

/* The garage's part scanner over the part window (x, y, w, h): corner
 * brackets that breathe, a scan line running down with ticks at the sides. */
static void flair_scan(float x, float y, float w, float h, unsigned ms) {
    const float t = (float)ms / 1000.0f;
    const uint8_t a = (uint8_t)(130 + 90 * SDL_sinf(t * 2.2f));
    const float c = 10;
    for (int k = 0; k < 4; ++k) {
        const float px = k & 1 ? x + w : x, py = k & 2 ? y + h : y, dx = k & 1 ? -c : c, dy = k & 2 ? -c : c;
        acr_hud_line(px, py, px + dx, py, 0x8f, 0xff, 0xa8, a);
        acr_hud_line(px, py, px, py + dy, 0x8f, 0xff, 0xa8, a);
    }
    const float u = SDL_fmodf(t / 3.2f, 1.0f), sy = y + 2 + (h - 4) * u;
    acr_hud_rect(x + 1, sy, w - 2, 1, 0x8f, 0xff, 0xa8, 60, 1);
    acr_hud_rect(x + 1, sy - 6 > y ? sy - 6 : y, w - 2, sy - 6 > y ? 6 : sy - y, 0x8f, 0xff, 0xa8, 10, 1);
    acr_hud_rect(x + 1, sy - 1, 7, 3, 0xc8, 0xff, 0xd0, 220, 1);
    acr_hud_rect(x + w - 8, sy - 1, 7, 3, 0xc8, 0xff, 0xd0, 220, 1);
    for (int i = 1; i < 8; ++i) {   /* a ruler down the left side */
        const float ty = y + h * (float)i / 8.0f;
        acr_hud_line(x + 1, ty, x + (i == 4 ? 7 : 4), ty, 0x4f, 0xaf, 0x6e, 150);
    }
}

#define CRT_GREEN 0xc8, 0xff, 0xe6
/* ---- the status board's weapon readout (owner, 2026-12-24: "change it
 * to cycle through the user's weapons and display specs for it"). The
 * hangar's board on the right (hangar3d.c) has a blank screen; main.c
 * passes where it lands on the HUD grid each frame and the hub writes the
 * fitted weapons over it, one at a time, a few seconds each. Drawn only
 * while the room is (VISUALS = UPGRADED). Revert: docs/CHANGELOG.md,
 * 2026-12-24. ---- */
static float g_board[4];
static int g_board_set;
void garage_hub_board(float x0, float y0, float x1, float y1) {
    g_board[0] = x0; g_board[1] = y0; g_board[2] = x1; g_board[3] = y1;
    g_board_set = x1 - x0 > 40 && y1 - y0 > 30;
}

#define BOARD_WEAPONS 5
#define BOARD_EACH_MS 4500
/* The weapons fitted now: slot label, category and part, right arm first. */
static int hub_weapons(const garage_data *d, const char *label[], int cat[], int part[]) {
    static const struct { int slot; const char *label; } k_w[] = {
        { ACR_GEN1_SLOT_HAND, "R ARM" }, { ACR_GEN1_SLOT_BLADE, "L ARM" },
        { ACR_GEN1_SLOT_BACK_R, "R BACK" }, { ACR_GEN1_SLOT_BACK_L, "L BACK" },
        { ACR_GEN1_SLOT_ARMS, "ARMS" },
    };
    int n = 0, back_twin = -1;
    for (size_t i = 0; i < SDL_arraysize(k_w) && n < BOARD_WEAPONS; ++i) {
        const int c = (int)acr_gen1_slot_category((acr_gen1_slot)k_w[i].slot);
        const unsigned v = d->hangar->fitted[k_w[i].slot];
        if (v == ACR_GEN1_NO_PART || v >= ACR_GEN1_PART_MAX) continue;
        /* only parts that shoot or cut: not a back radar, only arms that are weapons */
        const int has = d->specs && d->specs->present[c][v];
        if (has ? d->specs->v[c][v][DS_ATTACK] == DEMO_SPEC_NONE : k_w[i].slot == ACR_GEN1_SLOT_ARMS) continue;
        if ((k_w[i].slot == ACR_GEN1_SLOT_BACK_L || k_w[i].slot == ACR_GEN1_SLOT_BACK_R) && v >= 52) {
            if (back_twin == (int)v) continue;   /* a two-slot back unit sits on both shoulders: once */
            back_twin = (int)v;
            label[n] = "BACK";
        } else label[n] = k_w[i].label;
        cat[n] = c;
        part[n++] = (int)v;
    }
    return n;
}

static void hub_board_draw(const garage_data *d, unsigned ms) {
    if (!g_board_set || !g_settings.visuals) { g_board_set = 0; return; }
    g_board_set = 0;
    const float pad = 5, x0 = g_board[0] + pad, y0 = g_board[1] + 4, x1 = g_board[2] - pad, y1 = g_board[3] - 3;
    const float w = x1 - x0;
    const char *label[BOARD_WEAPONS];
    int cat[BOARD_WEAPONS], part[BOARD_WEAPONS];
    const int n = hub_weapons(d, label, cat, part);
    if (!n) {
        acr_hud_text_size(x0, y0 + 2, "NO WEAPONS", 8, 0x7f, 0xc4, 0xa6, 255);
        acr_hud_text_size(x0, y0 + 14, "FITTED", 8, 0x7f, 0xc4, 0xa6, 255);
        return;
    }
    const int k = (int)((ms / BOARD_EACH_MS) % (unsigned)n);
    static ui_motion mo;
    const int at = ui_motion_ms(&mo, k * 64 + part[k] * 4096 + cat[k]);
    /* the header: which slot, and where in the round we are */
    char top[24];
    SDL_snprintf(top, sizeof top, "%d/%d", k + 1, n);
    acr_hud_text_size(x0, y0, label[k], 8, 0x4c, 0xc8, 0x56, 255);
    acr_hud_text_size(x1 - (float)SDL_strlen(top) * 8, y0, top, 8, 0x4c, 0xc8, 0x56, 255);
    /* the name, typed in, as big as fits */
    const char *name = part_name(d, cat[k], part[k]);
    float ns = 10;
    while (ns > 7 && (float)SDL_strlen(name) * ns > w) ns -= 1;
    ui_motion_text(x0, y0 + 12, name, ns, 0xd8, 0xff, 0xd8, at, 40);
    const float ly = y0 + 14 + ns;
    acr_hud_line(x0, ly, x1, ly, 0x2f, 0x8a, 0x38, 255);
    /* the numbers, counting up, then the ammo type */
    static const struct { const char *label; int key; } k_rows_w[] = {
        { "ATTACK", DS_ATTACK }, { "AMMO", DS_AMMO }, { "RANGE", DS_RANGE }, { "RELOAD", DS_RELOAD },
        { "EN/SHOT", DS_EPS }, { "LOCKS", DS_SALVO }, { "WEIGHT", DS_WEIGHT },
    };
    const float rh = 10, rs = 8;
    float y = ly + 4;
    const int has = d->specs && d->specs->present[cat[k]][part[k]];
    const int32_t *pv = has ? d->specs->v[cat[k]][part[k]] : NULL;
    int row = 0;
    char v[24];
    for (size_t r = 0; has && r < SDL_arraysize(k_rows_w) && y + rs <= y1; ++r) {
        const int32_t val = pv[k_rows_w[r].key];
        if (val == DEMO_SPEC_NONE || (k_rows_w[r].key == DS_EPS && val == 0) || (k_rows_w[r].key == DS_SALVO && val <= 1)) continue;
        SDL_snprintf(v, sizeof v, "%ld", ui_motion_count((long)val, at, 120 + row * 60, 420));
        acr_hud_text_size(x0, y, k_rows_w[r].label, rs, 0x4c, 0xc8, 0x56, 255);
        acr_hud_text_size(x1 - (float)SDL_strlen(v) * rs, y, v, rs, 0x7d, 0xff, 0x7d, 255);
        y += rh;
        ++row;
    }
    if (has && y + rs <= y1 && pv[DS_AMMO] != DEMO_SPEC_NONE && pv[DS_ATTACK] != DEMO_SPEC_NONE && pv[DS_AMMO_FLAGS] != DEMO_SPEC_NONE) {
        const char *word = pv[DS_AMMO_FLAGS] & 0x20 ? "ENERGY" : "SOLID";
        acr_hud_text_size(x0, y, "TYPE", rs, 0x4c, 0xc8, 0x56, 255);
        acr_hud_text_size(x1 - (float)SDL_strlen(word) * rs, y, word, rs, 0x7d, 0xff, 0x7d, 255);
    }
    /* how long until the next one: a thin bar along the bottom edge */
    const float f = (float)(ms % BOARD_EACH_MS) / (float)BOARD_EACH_MS;
    if (n > 1) acr_hud_line(x0, y1 + 1, x0 + w * f, y1 + 1, 0x2f, 0x8a, 0x38, 200);
}

static void xmb_draw(garage_ui *ui, const garage_data *d, float hud_w, int elapsed_ms) {
    const unsigned ms = (unsigned)ui->anim_ms;
    float cx, cy, cw, ch;
    hangar_console(hud_w, d->hangar->ac_name, (long)d->hangar->credits, &cx, &cy, &cw, &ch);
    hangar_crt_back(cx, cy, cw, ch);
    ease(&ui->xmb_pos, (float)ui->xmb_col, elapsed_ms);
    ease(&ui->xmb_rpos, (float)ui->xmb_row, elapsed_ms);
    ui->xmb_hold_ms += elapsed_ms;
    const float k = 480.0f / 720.0f;
    const float fx = cx + 330 * k;             /* the focus spot: about a third in */
    const float icon_y = cy + 58 * k, sub_y = cy + 136 * k;
    /* the focus column's faint glow */
    const uint8_t g0[4] = { 120, 255, 190, 0 }, g1[4] = { 120, 255, 190, 15 };
    {
        const float gx = fx - 10 * k, gw = 112 * k;
        acr_vtx q[12];
        const acr_vtx a0 = { gx, cy, 0, g0[0], g0[1], g0[2], g0[3], 0, 0 }, a1 = { gx + gw * 0.5f, cy, 0, g1[0], g1[1], g1[2], g1[3], 0, 0 };
        const acr_vtx a2 = { gx + gw, cy, 0, g0[0], g0[1], g0[2], g0[3], 0, 0 };
        acr_vtx b0 = a0, b1 = a1, b2 = a2;
        b0.y = b1.y = b2.y = cy + ch;
        q[0] = a0; q[1] = a1; q[2] = b1; q[3] = a0; q[4] = b1; q[5] = b0;
        q[6] = a1; q[7] = a2; q[8] = b2; q[9] = a1; q[10] = b2; q[11] = b1;
        acr_render_tris(q, 12, 0);
    }
    /* the columns: 104 px apart, sliding so the chosen one sits on the spot,
     * running off both edges of the screen (clipped to the CRT) */
    for (int i = 0; i < X_COLS; ++i) {
        const float x = fx + ((float)i - ui->xmb_pos) * 104 * k;
        const float w = 92 * k;
        if (x < cx || x + w > cx + cw) continue;   /* the CRT's edges cut them off */
        const int on = i == ui->xmb_col;
        const uint8_t r = on ? 0xc8 : 0x3f, g = on ? 0xff : 0x6f, b = on ? 0xe6 : 0x5e, a = on ? 255 : 191;
        const float isz = 34 * k;
        if (on) {
            const float br = g_settings.visuals ? 0.5f + 0.5f * SDL_sinf((float)ms * 0.004f) : 0.0f;   /* the chosen icon's glow breathes */
            hs_puff(x + w * 0.5f, icon_y + 4 + isz * 0.5f, isz * (0.9f + 0.25f * br), 120, 255, 190, (uint8_t)(40 + 30 * br));
        }
        hangar_icon(i, x + (w - isz) * 0.5f, icon_y + 4, isz, r, g, b, a);
        const float len = (float)SDL_strlen(k_col_name[i]);
        const float ts = len * 8.5f > 98 * k ? 98 * k / len : 8.5f, tw = len * ts;   /* long names (MULTIPLAYER) shrink to fit */
        if (x + w * 0.5f - tw * 0.5f >= cx && x + w * 0.5f + tw * 0.5f <= cx + cw)
            acr_hud_text_size(x + w * 0.5f - tw * 0.5f, icon_y + 8 + isz, k_col_name[i], ts, r, g, b, a);
    }
    /* the items under the focus spot: the chosen one just below the icon,
     * the ones already passed above it, dimmed */
    const int col = ui->xmb_col, n = col_items(col);
    for (int j = 0; j < n; ++j) {
        const float kk = (float)j - ui->xmb_rpos;
        /* below the icon from 0 on, above it from -1 down; in between it
         * slides straight from one spot to the other, both ways */
        const float above1 = icon_y - 6 * k - 28 * k;
        float y;
        if (kk >= 0) y = sub_y + kk * 34 * k;
        else if (kk <= -1) y = icon_y - 6 * k + kk * 28 * k;
        else y = above1 + (sub_y - above1) * (kk + 1);
        if (y < cy + 2 || y > cy + ch - 12) continue;
        const int on = j == ui->xmb_row;
        const int id = col_item(col, j);
        const float ts = on ? 12.5f : 10.0f;
        const uint8_t a = kk < -0.5f ? 90 : 255;
        const int avail = item_available(id);
        uint8_t r = on ? 0xc8 : 0x5f, g = on ? 0xff : 0x9d, b = on ? 0xe6 : 0x84;
        if (!avail) { r = on ? 0x8a : 0x48; g = on ? 0x96 : 0x52; b = on ? 0x92 : 0x50; }   /* greyed */
        if ((id == M_MAIL && mail_unread()) || (id == M_AI_PILOT && ai_pilot_glow())) {   /* unread mail / the AI pilot is ready: the entry glows amber, pulsing */
            const float pulse = 0.5f + 0.5f * SDL_sinf((float)SDL_GetTicks() * 0.006f);
            const float gx = fx + 10 * k + 22 * k + 8 - 6, gy = y - 4, gw = (float)SDL_strlen(menu_name(id)) * ts + 22 * k + 22;
            for (int ring = 3; ring >= 1; --ring)
                acr_hud_rect(gx - 22 * k - ring * 3, gy - ring * 3, gw + ring * 6, 22 * k + 8 + ring * 6,
                             255, 190, 60, (uint8_t)(a * (0.10f + 0.18f * pulse) / ring), 1);
            r = 255; g = (uint8_t)(200 + 40 * pulse); b = 90;
        }
        const float ind = (float)indent_of(id) * 14 * k;   /* the ARENA tree's levels */
        if (is_heading(id)) {   /* a heading: no icon, small and dim */
            acr_hud_text_size(fx + 10 * k + ind, y + (22 * k - 9.0f) * 0.5f, menu_name(id), 9.0f, 0x7f, 0xc4, 0xa6, a);
            continue;
        }
        hangar_icon(6 + j, fx + 10 * k + ind, y, 22 * k, r, g, b, a);
        const float tx = fx + 10 * k + ind + 22 * k + 8, ty = y + (22 * k - ts) * 0.5f;
        acr_hud_text_size(tx, ty, menu_name(id), ts, r, g, b, a);
        if (on && avail && g_settings.visuals) {   /* a glint running along the chosen item, and its underline */
            const float tw = (float)SDL_strlen(menu_name(id)) * ts;
            const float su = SDL_fmodf((float)ms / 2600.0f, 1.0f) * 1.6f - 0.3f;
            if (su > 0 && su < 1) acr_hud_rect(tx + tw * su - 5, ty - 1, 10, ts + 2, 0xc8, 0xff, 0xe6, 46, 1);
            const float grow = ui->xmb_hold_ms < 250 ? (float)ui->xmb_hold_ms / 250.0f : 1.0f;
            acr_hud_line(tx, ty + ts + 3, tx + tw * grow, ty + ts + 3, 0x7f, 0xe4, 0xb6, 200);
        }
        if (!avail) {   /* crossed out */
            const float tw = (float)SDL_strlen(menu_name(id)) * ts, my = ty + ts * 0.5f;
            acr_hud_line(tx - 2, my, tx + tw + 2, my, r, g, b, a);
            acr_hud_line(tx - 2, my + 1, tx + tw + 2, my + 1, r, g, b, a);
        }
    }
    /* the details box: after a 1.5 s hold, fading in over 0.3 s */
    if (ui->xmb_hold_ms > 1500 && n) {
        float f = (float)(ui->xmb_hold_ms - 1500) / 300.0f;
        if (f > 1.0f) f = 1.0f;
        const int id = col_item(col, ui->xmb_row);
        /* right of the item (long names push it along) */
        float bx = fx + 220 * k;
        const float label_end = fx + 10 * k + (float)indent_of(id) * 14 * k + 22 * k + 8 + (float)SDL_strlen(menu_name(id)) * 12.5f + 12;
        if (label_end > bx) bx = label_end;
        const float by = sub_y - 2 * k, bw = cx + cw - 8 - bx;
        if (bw > 120) {
            /* The two info lines, fitted to the box: up to 7 HUD units a
             * letter, but never under 6 (a 480p CRT can't show smaller,
             * 2026-12-17: next to a long name like COMMUNITY ARENA they had
             * shrunk to ~4 and were unreadable). A line that won't fit at 6
             * wraps at its spaces onto extra lines, and the box grows. */
            static const char *const k_wb_info[2] = { "AC1 WORKBENCH: BUILD AND PILOT", "THE 15 AC1 RAVENS (PRIVATE)." };
            char rows[6][64];
            float rsize[6];
            int nrows = 0;
            for (int l = 0; l < 2; ++l) {
                const char *t = id == M_P2_SCREEN || id == M_P2_SOUND ? g_out_info[id == M_P2_SOUND][l]
                              : id == M_AR_AC1 && ac1wb_on() ? k_wb_info[l] : k_menu_info[id][l];
                if (!t || !t[0]) continue;
                float ts = (bw - 20) / (float)SDL_strlen(t);
                if (ts > 7) ts = 7;
                if (ts >= 6 || nrows >= 5) {
                    SDL_strlcpy(rows[nrows], t, sizeof rows[nrows]);
                    rsize[nrows++] = ts < 6 ? 6 : ts;
                    continue;
                }
                const int fit = (int)((bw - 20) / 6.0f);   /* letters a row at size 6 */
                const char *p = t;
                while (*p && nrows < 6) {
                    while (*p == ' ') ++p;
                    int len = (int)SDL_strlen(p);
                    if (len > fit) {
                        int cut = fit;
                        while (cut > 0 && p[cut] != ' ') --cut;
                        len = cut > 0 ? cut : fit;
                    }
                    if (len > 63) len = 63;
                    SDL_memcpy(rows[nrows], p, (size_t)len);
                    rows[nrows][len] = 0;
                    rsize[nrows++] = 6;
                    p += len;
                }
            }
            float bh = 54 * k;
            if (21 + nrows * 10 + 6 > bh) bh = (float)(21 + nrows * 10 + 6);
            acr_hud_rect(bx, by, bw, bh, 10, 30, 24, (uint8_t)(178 * f), 1);
            acr_hud_line(bx, by, bx, by + bh, 0x2f, 0x6b, 0x54, (uint8_t)(255 * f));
            acr_hud_text_size(bx + 10, by + 8, menu_name(id), 8, 0x7f, 0xc4, 0xa6, (uint8_t)(255 * f));
            for (int l = 0; l < nrows; ++l)
                acr_hud_text_size(bx + 10, by + 21 + l * 10, rows[l], rsize[l], 0x7f, 0xc4, 0xa6, (uint8_t)(255 * f));
        }
    }
    hub_board_draw(d, ms);   /* the AC's weapons on the status board, behind the AC on the right */
    if (ui->message_ms > 0) {
        ui->message_ms -= elapsed_ms;
        acr_hud_text_size(cx + 10, cy + ch - 16, ui->message, 8, 0xff, 0xd2, 0x7a, 255);
    }
    /* Auto save off, and something changed since the last save: say so, top
     * right of the screen, so quitting doesn't lose it by surprise. */
    if (g_unsaved) acr_hud_text_size(cx + cw - 10 - 9 * 10.0f, cy + 6, "NOT SAVED", 10, 0xff, 0xd2, 0x7a, 255);
    hangar_crt_front(cx, cy, cw, ch, ms);
    raven_news_ticker(hud_w, SDL_GetTicks());   /* RAVEN NEWS across the top (raven_news.h) */
}

/* The slot row's part kind on the AC model, for the wireframe. Inner parts
 * light up where they sit: generator and optional parts in the core, the
 * FCS in the head, the blade on the arms. */
unsigned garage_wire_kinds(const garage_ui *ui) {
    if (ui->screen != 1) return 0;
    switch (k_rows[ui->slot]) {
    case ACR_GEN1_SLOT_HEAD: case ACR_GEN1_SLOT_FCS: return 1u << ACR_PART_HEAD;
    case ACR_GEN1_SLOT_CORE: case ACR_GEN1_SLOT_GENERATOR: case -1: return 1u << ACR_PART_CORE;
    case ACR_GEN1_SLOT_ARMS: case ACR_GEN1_SLOT_BLADE: return 1u << ACR_PART_ARMS;
    case ACR_GEN1_SLOT_LEGS: return 1u << ACR_PART_LEGS;
    case ACR_GEN1_SLOT_BOOSTER: return 1u << ACR_PART_BOOSTER;
    case ACR_GEN1_SLOT_BACK_L: return 1u << ACR_PART_BACK_LEFT;
    case ACR_GEN1_SLOT_BACK_R: return 1u << ACR_PART_BACK_RIGHT;
    case ACR_GEN1_SLOT_HAND: return 1u << ACR_PART_HAND;
    default: return 0;
    }
}

static int row_cat(int row) {
    const int s = k_rows[row];
    return s < 0 ? ACR_GEN1_CAT_OPTION : (int)acr_gen1_slot_category((acr_gen1_slot)s);
}

static const char *const k_cat_folder[ACR_GEN1_CAT_COUNT] = {
    "core", "booster", "head", "arms", "blade", "hand", "back", "generator", "fcs", "legs", "option"
};

/* PART SPECS rows: label, which way is better (1 more, -1 less, 0 neither), the number. */
static const struct { const char *label; int better; int key; } k_spec_rows[] = {
    { "WEIGHT", -1, DS_WEIGHT }, { "ENERGY DRAIN", -1, DS_DRAIN }, { "OUTPUT", 1, DS_OUTPUT }, { "AP", 1, DS_AP },
    { "SHELL DEFENSE", 1, DS_DEF_S }, { "ENERGY DEFENSE", 1, DS_DEF_E }, { "RADAR RANGE", 1, DS_RADAR_R },
    { "ARM LOAD", 1, DS_ARM_LOAD }, { "OPTION SLOTS", 1, DS_SLOTS }, { "LOAD", 1, DS_LOAD }, { "SPEED", 1, DS_SPEED },
    { "TURNING", 1, DS_TURN }, { "STABILITY", 1, DS_STAB }, { "BOOST POWER", 1, DS_POWER }, { "BOOST DRAIN", -1, DS_BOOST_D },
    { "CAPACITY", 1, DS_CAP }, { "RED ZONE", -1, DS_RED }, { "LOCK TARGETS", 1, DS_LOCKS }, { "ATTACK", 1, DS_ATTACK },
    { "AMMO", 1, DS_AMMO }, { "RANGE", 1, DS_RANGE }, { "RELOAD TIME", -1, DS_RELOAD }, { "ENERGY PER SHOT", -1, DS_EPS },
    { "MISSILE LOCKS", 1, DS_SALVO }, { "IMPACT", 1, DS_IMPACT },
};

/* PART SPECS' worded rows (the disc's labels; see parts_window). */
enum { WR_WEAPON_LOCK, WR_AMMO_TYPE, WR_LOCK_TYPE, WR_COMPUTER, WR_MAP, WR_PROVIDED, WR_RADAR_TYPE };
static const struct { const char *label; int key, kind; } k_word_rows[] = {
    { "WEAPON LOCK", DS_LOCK_CLASS, WR_WEAPON_LOCK }, { "AMMO TYPE", DS_AMMO_FLAGS, WR_AMMO_TYPE },
    { "LOCK TYPE", DS_AREA, WR_LOCK_TYPE },
    { "COMPUTER TYPE", DS_COMPUTER, WR_COMPUTER }, { "MAP TYPE", DS_MAP, WR_MAP },
    { "NOISE CANCELER", DS_NOISE, WR_PROVIDED }, { "BIO SENSOR", DS_BIO, WR_PROVIDED },
    { "RADAR FUNCTION", DS_RADAR, WR_PROVIDED }, { "RADAR TYPE", DS_RADAR_TYPE, WR_RADAR_TYPE },
};

/* ---- the CRT pop-ups: GARAGE > ASSEMBLY and the PARTS SHOP ----
 *
 * Project doc claude/crt-popup-menus.md (mockup "AC[R] CRT Shop & Assembly
 * v2", user-approved 2026-11-28): a window over the live 3D hangar in the
 * hangar console's style: grey bezel, a title strip RAVEN NET // PAGE with
 * the COAM on the right, a green CRT with scanlines, the button hints under
 * it. Inside: a header row, the list on the left, the details in the
 * middle, the 3D preview on the right (middle and right swapped from the
 * first samples), the description across the bottom. Text sized to read
 * on a 4:3 CRT (the HUD grid is 480 lines: nothing under 9 units). A
 * highlighted header or folder is a solid bright block with dark text and
 * a glow; the others are outlines. Opening plays the boot-up: a bright
 * line that opens into the screen, then the text fades in.
 * Revert: docs/CHANGELOG.md, 2026-11-28 (CRT pop-ups). */

#define POP_G 0x7d, 0xff, 0x7d          /* body text */
#define POP_GB 0xd8, 0xff, 0xd8         /* names, the chosen row */
#define POP_GD 0x4c, 0xc8, 0x56         /* labels */
#define POP_EDGE 0x2f, 0x8a, 0x38       /* pane edges */
#define POP_AMBER 0xff, 0xc8, 0x50      /* messages, "not fitted" */
#define POP_WORSE 0xff, 0x8a, 0x60
#define POP_BOOT_LINE 180               /* ms: the line opens across */
#define POP_BOOT_OPEN 320               /* ms: ... then into the screen */
#define POP_BOOT_TEXT 470               /* ms: the text has faded in */

typedef struct { float wx, wy, ww, wh, cx, cy, cw, ch; } pop_geo;
static void pop_geo_get(float hud_w, pop_geo *g) {
    g->ww = hud_w - 16 < 624 ? hud_w - 16 : 624;   /* a 4:3 window, also on a wide screen */
    g->wx = (hud_w - g->ww) * 0.5f;
    g->wy = 6;
    g->wh = 468;
    g->cx = g->wx + 10;
    g->cy = g->wy + 32;
    g->cw = g->ww - 20;
    g->ch = g->wh - 32 - 36;
}
/* The panes: header row, (shop) folder row, the three panes, the description. */
#define POP_PAD 10.0f
#define POP_GAP 8.0f
typedef struct { float top, bottom, lx, lw, mx, mw, rx, rw, desc; } pop_panes;
static void pop_panes_get(const pop_geo *g, int folders, pop_panes *p) {
    p->top = g->cy + (folders ? 70 : 44);
    p->bottom = g->cy + g->ch - 62;
    p->desc = p->bottom + 8;
    const float inner = g->cw - 2 * POP_PAD - 2 * POP_GAP;
    p->lx = g->cx + POP_PAD;
    p->lw = floorf(inner * 0.40f);
    p->mx = p->lx + p->lw + POP_GAP;
    p->mw = floorf(inner * 0.31f);
    p->rx = p->mx + p->mw + POP_GAP;
    p->rw = g->cx + g->cw - POP_PAD - p->rx;
}
static int pop_screen(const garage_ui *ui) { return ui->screen == 1 || ui->screen == 2; }
static int pop_booted(const garage_ui *ui) { return ui->pop_ms >= POP_BOOT_OPEN; }
static uint8_t g_pop_alpha = 255;   /* the text's fade-in */

static void ptext(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text_size(x, y, t, size, r, g, b, g_pop_alpha);
}
static void ptext_right(float x1, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    ptext(x1 - (float)SDL_strlen(t) * size, y, t, size, r, g, b);
}
static float ptext_w(const char *t, float size) { return (float)SDL_strlen(t) * size; }
static void pane(float x, float y, float w, float h) {
    acr_hud_rect(x, y, w, h, POP_EDGE, 255, 0);
    acr_hud_rect(x + 1, y + 1, w - 2, h - 2, POP_EDGE, 90, 0);
}
/* A header or folder tab; returns its width. The chosen one: solid bright
 * block, dark text, light border and a glow, a size up. */
static float tab_pad(float x, float y, const char *t, float size, float h, int on, float pad) {
    const float sz = on ? size + 1 : size;
    const float w = ptext_w(t, sz) + 2 * pad;
    if (on) {
        acr_hud_rect(x - 3, y - 3, w + 6, h + 6, POP_G, 60, 1);   /* glow */
        acr_hud_rect(x, y, w, h, POP_G, 255, 1);
        acr_hud_rect(x, y, w, h, POP_GB, 255, 0);
        acr_hud_rect(x + 1, y + 1, w - 2, h - 2, POP_GB, 255, 0);
        acr_hud_text_size(x + pad, y + (h - sz) * 0.5f, t, sz, 0x04, 0x1a, 0x07, g_pop_alpha);
    } else {
        acr_hud_rect(x, y, w, h, POP_EDGE, 255, 0);
        acr_hud_rect(x + 1, y + 1, w - 2, h - 2, POP_EDGE, 255, 0);
        ptext(x + pad, y + (h - sz) * 0.5f, t, sz, POP_GD);
    }
    return w;
}
static float tab(float x, float y, const char *t, float size, float h, int on) {
    return tab_pad(x, y, t, size, h, on, size + 4);
}
/* The chosen list row. */
static void row_focus(float x, float y, float w, float h) {
    acr_hud_rect(x, y, w, h, 0x1f, 0x6b, 0x26, 255, 1);
    acr_hud_rect(x, y, w, h, POP_G, 255, 0);
}
/* Text wrapped to the width at spaces, `lines` at most. */
static void pwrapped(float x, float y, float w, const char *text, float size, int lines, uint8_t r, uint8_t g, uint8_t b) {
    const int cols = (int)(w / size);
    char line[128];
    while (*text && lines-- > 0) {
        while (*text == ' ') ++text;
        int n = (int)SDL_strlen(text);
        if (n > cols) {
            n = cols;
            while (n > 0 && text[n] != ' ') --n;
            if (n == 0) n = cols;
        }
        if (n > (int)sizeof line - 1) n = (int)sizeof line - 1;
        memcpy(line, text, (size_t)n);
        line[n] = 0;
        ptext(x, y, line, size, r, g, b);
        y += size + 4;
        text += n;
    }
}
/* The disc's shop text for a part, across the bottom. */
static void pop_desc(const garage_data *d, int cat, int index, const pop_geo *g, const pop_panes *p) {
    acr_hud_line(g->cx + POP_PAD, p->bottom + 4, g->cx + g->cw - POP_PAD, p->bottom + 4, POP_EDGE, 255);
    if (index == ACR_GEN1_NO_PART) { ptext(p->lx, p->desc, "NOTHING FITTED IN THIS SLOT.", 10, POP_G); return; }
    if (index < 0 || !d->specs || index >= ACR_GEN1_PART_MAX || !d->specs->present[cat][index]) return;
    char all[3 * 76 + 4] = "";
    for (int k = 0; k < d->specs->text_n[cat][index]; ++k) {
        if (k) SDL_strlcat(all, " ", sizeof all);
        SDL_strlcat(all, d->specs->text[cat][index][k], sizeof all);
    }
    pwrapped(p->lx, p->desc, g->cw - 2 * POP_PAD, all, 10, 3, POP_G);
}
#include "garage_builds.inc"

/* The window behind the 3D models: dims the hangar, the bezel and the
 * dark tube (opening while it boots). */
static void pop_back(const garage_ui *ui, float hud_w) {
    pop_geo g;
    pop_geo_get(hud_w, &g);
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 150, 1);   /* the room dimmed behind */
    const uint8_t b0[4] = { 0xa8, 0xaa, 0xa6, 255 }, b1[4] = { 0x86, 0x88, 0x84, 255 };
    hs_quad(g.wx, g.wy, g.ww, g.wh, b0, b1);
    acr_hud_rect(g.wx, g.wy, g.ww, g.wh, 0x4d, 0x4f, 0x4b, 255, 0);
    acr_hud_rect(g.wx + 1, g.wy + 1, g.ww - 2, g.wh - 2, 0x5d, 0x5f, 0x5b, 255, 0);
    acr_hud_rect(g.cx - 4, g.cy - 4, g.cw + 8, g.ch + 8, 0x2a, 0x2c, 0x29, 255, 1);   /* the tube's rim */
    acr_hud_rect(g.cx, g.cy, g.cw, g.ch, 0x02, 0x0a, 0x03, 255, 1);
    const int ms = ui->pop_ms;
    if (ms < POP_BOOT_LINE) {   /* a bright line opening across the middle */
        const float t = (float)ms / POP_BOOT_LINE, w = g.cw * t;
        acr_hud_rect(g.cx + (g.cw - w) * 0.5f, g.cy + g.ch * 0.5f - 1, w, 2, POP_GB, 255, 1);
        return;
    }
    const float t = ms >= POP_BOOT_OPEN ? 1.0f : (float)(ms - POP_BOOT_LINE) / (POP_BOOT_OPEN - POP_BOOT_LINE);
    const float h = g.ch * t < 2 ? 2 : g.ch * t, y = g.cy + (g.ch - h) * 0.5f;
    acr_hud_rect(g.cx, y, g.cw, h, 0x04, 0x1a, 0x07, 255, 1);
    const uint8_t gl0[4] = { 60, 220, 90, 40 }, gl1[4] = { 60, 220, 90, 0 };   /* the inner glow at the edges */
    hs_quad(g.cx, y, g.cw, h < 16 ? h : 16, gl0, gl1);
    hs_quad(g.cx, y + h - (h < 16 ? h : 16), g.cw, h < 16 ? h : 16, gl1, gl0);
    if (t < 1) acr_hud_rect(g.cx, g.cy + g.ch * 0.5f - 1, g.cw, 2, POP_GB, (uint8_t)(255 * (1 - t)), 1);
}

/* Over everything: title strip, scanlines and the hints. */
static void pop_front(garage_ui *ui, float hud_w, const char *title, const char *right, const char *hint, int elapsed_ms) {
    pop_geo g;
    pop_geo_get(hud_w, &g);
    acr_hud_text_size(g.wx + 12, g.wy + 9, title, 13, 0x11, 0x12, 0x10, 255);
    if (right) acr_hud_text_size(g.wx + g.ww - 12 - ptext_w(right, 11), g.wy + 10, right, 11, 0x11, 0x12, 0x10, 255);
    if (g_settings.visuals && pop_screen(ui) && pop_booted(ui) && !ui->specs_open && !ui->bld_open) {   /* the part scanner */
        float sx, sy, sw, sh;
        cand_box(ui, hud_w, &sx, &sy, &sw, &sh);
        flair_scan(sx, sy, sw, sh, (unsigned)ui->anim_ms);
    }
    /* scanlines and the slow sweep */
    for (float y = g.cy + 1; y < g.cy + g.ch; y += 3) acr_hud_line(g.cx, y, g.cx + g.cw, y, 0, 0, 0, 70);
    const float u = (float)(ui->anim_ms % 4000) / 4000.0f, band = 30;
    const float by = g.cy - g.ch * 0.1f + g.ch * 1.2f * u;
    const float y0 = by < g.cy ? g.cy : by, y1 = by + band > g.cy + g.ch ? g.cy + g.ch : by + band;
    if (y1 > y0) acr_hud_rect(g.cx, y0, g.cw, y1 - y0, 120, 255, 150, 14, 1);
    /* the hints, or a message in their place for a moment */
    const float hy = g.cy + g.ch + 11;
    if (ui->message_ms > 0) {
        ui->message_ms -= elapsed_ms;
        acr_hud_text_size(hud_w * 0.5f - ptext_w(ui->message, 11) * 0.5f, hy, ui->message, 11, 0x7a, 0x20, 0x10, 255);
    } else acr_hud_text_size(hud_w * 0.5f - ptext_w(hint, 10) * 0.5f, hy + 1, hint, 10, 0x11, 0x12, 0x10, 255);
}

/* Boot clock: restarts whenever a pop-up screen opens. */
static void pop_clock(garage_ui *ui, int elapsed_ms) {
    if (ui->screen != ui->pop_screen) { ui->pop_screen = ui->screen; ui->pop_ms = 0; }
    else if (ui->pop_ms < 100000) ui->pop_ms += elapsed_ms;
    const int t = ui->pop_ms - POP_BOOT_OPEN, span = POP_BOOT_TEXT - POP_BOOT_OPEN;
    g_pop_alpha = t <= 0 ? 0 : t >= span ? 255 : (uint8_t)(255 * t / span);
}

/* The shop's folders, as short tabs (in k_shop_cats order). */
static const char *const k_folder_short[ACR_GEN1_CAT_COUNT] = {
    "HEAD", "CORE", "ARMS", "LEGS", "GEN", "FCS", "OPT", "BOOST", "BACK", "ARM L", "ARM R"
};

/* ASSEMBLY's boxes (the original garage's layout): the slot box on the
 * left (slot name bar, the part turning between the four arrows, its
 * numbers and name under it) and the AC box on the right (the AC, the
 * build's totals under it). */
typedef struct { float top, bottom, lx, lw, rx, rw, my0, my1; } asm_geo;
static void asm_geo_get(float hud_w, asm_geo *a) {
    pop_geo g;
    pop_geo_get(hud_w, &g);
    a->top = g.cy + 44;
    a->bottom = g.cy + g.ch - 62;
    const float inner = g.cw - 2 * POP_PAD - POP_GAP;
    a->lx = g.cx + POP_PAD;
    a->lw = floorf(inner * 0.46f);
    a->rx = a->lx + a->lw + POP_GAP;
    a->rw = g.cx + g.cw - POP_PAD - a->rx;
    a->my0 = a->top + 32;           /* the slot box's model area */
    a->my1 = a->bottom - 64;
}

static void shop_geo_get(float hud_w, asm_geo *a);
static void details_window(const garage_data *d, int cat, int index, int fitted, float hud_w);
static void cand_box(const garage_ui *ui, float hud_w, float *x, float *y, float *w, float *h) {
    if (ui->screen == 2) {
        asm_geo s;
        shop_geo_get(hud_w, &s);
        *x = s.rx + 6; *y = s.top + 22; *w = s.rw - 12; *h = s.my1 - s.top - 26;
        return;
    }
    asm_geo a;
    asm_geo_get(hud_w, &a);
    if (ui->asm_tab) { *x = a.rx + 6; *y = a.top + 8; *w = a.rw - 12; *h = a.bottom - a.top - 70; return; }
    *x = a.lx + 28; *y = a.my0 + 18; *w = a.lw - 56; *h = a.my1 - a.my0 - 36;
}

int garage_candidate_model(const garage_ui *ui, const garage_data *d, float hud_w, const char **kind, int *index,
                           float *x, float *y, float *w, float *h) {
    if (!pop_screen(ui) || !pop_booted(ui)) return 0;
    if (ui->screen == 2) {
        static int slist[SHOP_MAX];
        const int n = shop_list(ui, d, slist);
        if (n == 0 || ui->confirm || ui->specs_open) return 0;
        const int e = slist[ui->shop < n ? ui->shop : n - 1];
        *kind = k_cat_folder[SHOP_CAT(e)];
        *index = SHOP_PART(e);
    } else {
        if (ui->asm_tab || ui->specs_open || ui->bld_open) return 0;   /* OPTIONS: garage_option_model; the details or BUILDS window covers it */
        int list[LIST_MAX];
        const int n = assembly_list(ui, d, list);
        if (n == 0 || ui->list >= n || list[ui->list] == ACR_GEN1_NO_PART || list[ui->list] < 0) return 0;
        *kind = k_cat_folder[row_cat(ui->slot)];
        *index = list[ui->list];
    }
    cand_box(ui, hud_w, x, y, w, h);
    return 1;
}

/* 1: the hangar room behind (hangar menu); 0: the garage AC in the box;
 * 2: no AC (the shop, ASSEMBLY's OPTIONS tab or specs, a pop-up booting). */
int garage_view_rect_ui(const garage_ui *ui, float hud_w, float *x, float *y, float *w, float *h) {
    if (hangar_menu(ui)) { hangar_ac_rect(hud_w, x, y, w, h); return 1; }
    if (pop_screen(ui)) {
        asm_geo a;
        asm_geo_get(hud_w, &a);
        *x = a.rx + 2; *y = a.top + 2; *w = a.rw - 4; *h = a.bottom - a.top - 84;
        return ui->screen == 1 && pop_booted(ui) && !ui->asm_tab && !ui->specs_open && !ui->bld_open ? 0 : 2;
    }
    if (ui->screen == 5 || ui->screen == 6) {   /* PAINT, EMBLEM: the preview runs to the right edge (no AC STATUS panel) */
        *x = PANEL_W + 24; *y = 34; *w = hud_w - PANEL_W - 36; *h = 400;
        return 0;
    }
    garage_view_rect(hud_w, x, y, w, h);
    return 0;
}

int garage_paint_focus(const garage_ui *ui) {
    if (ui->screen != 5 || ui->paint_step != 2) return -1;
    const int part = k_paint_part_id[ui->paint_part_cur];
    return part == ACR_GEN1_PAINT_GENERAL ? -1 : part;
}

int garage_over_hangar(const garage_ui *ui) { return pop_screen(ui); }

void garage_draw_back(const garage_ui *ui, const garage_data *d, float hud_w) {
    (void)d;
    if (hangar_menu(ui)) return;   /* the room is 3D (hangar3d.c) */
    if (pop_screen(ui)) { pop_back(ui, hud_w); return; }
    ui_back(hud_w);   /* the other pages: the same glass (ui_style.c) */
}

static void coam_line(const garage_ui *ui, const garage_data *d, char *line, size_t size) {
    if (ui->rogue) SDL_snprintf(line, size, "BALANCE %ld P", (long)d->hangar->credits);
    else SDL_snprintf(line, size, "COAM %ld", (long)d->hangar->credits);
}

/* A filled triangle arrow: dir 0 up, 1 down, 2 left, 3 right. */
static void arrow(float cx, float cy, float r, int dir, int lit) {
    const uint8_t cr = lit ? 0xe8 : 0x4c, cg = lit ? 0xff : 0xc8, cb = lit ? 0xe8 : 0x56;
    for (float k = 0; k <= r; k += 0.5f) {
        const float half = k * 0.9f;
        switch (dir) {
        case 0: acr_hud_line(cx - half, cy - r * 0.5f + k, cx + half, cy - r * 0.5f + k, cr, cg, cb, g_pop_alpha); break;
        case 1: acr_hud_line(cx - half, cy + r * 0.5f - k, cx + half, cy + r * 0.5f - k, cr, cg, cb, g_pop_alpha); break;
        case 2: acr_hud_line(cx - r * 0.5f + k, cy - half, cx - r * 0.5f + k, cy + half, cr, cg, cb, g_pop_alpha); break;
        default: acr_hud_line(cx + r * 0.5f - k, cy - half, cx + r * 0.5f - k, cy + half, cr, cg, cb, g_pop_alpha); break;
        }
    }
}

/* A label and its number on one line, across `w`. */
static void stat_row(float x, float w, float y, const char *label, const char *value, int bad) {
    ptext(x, y, label, 10, POP_GD);
    if (bad) ptext_right(x + w, y, value, 10, POP_WORSE);
    else ptext_right(x + w, y, value, 10, POP_G);
}

static void assembly_parts_tab(garage_ui *ui, const garage_data *d, const asm_geo *a, int elapsed_ms) {
    char line[96], v[32];
    int list[LIST_MAX];
    const int n = assembly_list(ui, d, list);
    if (ui->list >= n) ui->list = n ? n - 1 : 0;
    const int cat = row_cat(ui->slot), s = k_rows[ui->slot];
    const int index = n ? list[ui->list] : ACR_GEN1_NO_PART;

    /* the slot box: the slot's name as the lit bar, the four arrows */
    pane(a->lx, a->top, a->lw, a->bottom - a->top);
    const float bx = a->lx + 3, bw = a->lw - 6;
    acr_hud_rect(bx, a->top + 3, bw, 24, POP_G, 255, 1);
    acr_hud_rect(bx, a->top + 3, bw, 24, POP_GB, 255, 0);
    acr_hud_text_size(bx + bw * 0.5f - ptext_w(k_row_name[ui->slot], 13) * 0.5f, a->top + 9, k_row_name[ui->slot], 13,
                      0x04, 0x1a, 0x07, g_pop_alpha);
    ui->asm_dir_ms += elapsed_ms;
    const int flash = ui->asm_dir_ms < 160;
    const float mcx = a->lx + a->lw * 0.5f, mcy = (a->my0 + a->my1) * 0.5f;
    arrow(mcx, a->my0 + 8, 12, 0, 0);
    arrow(mcx, a->my1 - 8, 12, 1, 0);
    if (n > 1) {
        arrow(a->lx + 14, mcy, 14, 2, flash && ui->asm_dir < 0);
        arrow(a->lx + a->lw - 14, mcy, 14, 3, flash && ui->asm_dir > 0);
    }
    if (n == 0) ptext(mcx - ptext_w("NO PARTS OWNED", 10) * 0.5f, mcy - 5, "NO PARTS OWNED", 10, POP_GD);
    else if (index == ACR_GEN1_NO_PART) ptext(mcx - ptext_w("NO EQUIP", 11) * 0.5f, mcy - 5, "NO EQUIP", 11, POP_G);
    acr_hud_line(a->lx + 6, a->my1 + 2, a->lx + a->lw - 6, a->my1 + 2, POP_EDGE, 255);

    /* the part's numbers and name */
    const float sx = a->lx + 10, sw = a->lw - 20;
    float y = a->my1 + 9;
    if (n && index != ACR_GEN1_NO_PART && index >= 0) {
        const acr_gen1_catalog_part *p = &d->cat->part[cat][index];
        /* set against the part fitted now: "1200 (+80)", orange when worse (2026-12-17) */
        const int fi = s >= 0 ? (int)d->hangar->fitted[s] : -1;
        const acr_gen1_catalog_part *f = fi >= 0 && fi != ACR_GEN1_NO_PART && fi != index ? &d->cat->part[cat][fi] : NULL;
        const long de = f ? (long)p->stats.energy_drain - (long)f->stats.energy_drain : 0;
        const long dw = f ? (long)p->stats.weight - (long)f->stats.weight : 0;
        const int gen = cat == ACR_GEN1_CAT_GENERATOR;
        if (de) SDL_snprintf(v, sizeof v, "%u (%+ld)", p->stats.energy_drain, de);
        else SDL_snprintf(v, sizeof v, "%u", p->stats.energy_drain);
        stat_row(sx, sw, y, gen ? "OUTPUT" : "EN. DRAIN", v, gen ? de < 0 : de > 0);
        if (dw) SDL_snprintf(v, sizeof v, "%u (%+ld)", p->stats.weight, dw);
        else SDL_snprintf(v, sizeof v, "%u", p->stats.weight);
        stat_row(sx, sw, y + 15, "WEIGHT", v, dw > 0);
    }
    y += 32;
    ptext(sx, y, "NAME", 10, POP_GD);
    ptext(sx + 52, y, n ? part_name(d, cat, index) : "-", 11, POP_GB);
    SDL_snprintf(line, sizeof line, "%d/%d", n ? ui->list + 1 : 0, n);
    ptext_right(sx + sw, y + 1, line, 9, POP_GD);
    if (n && s >= 0 && index != (int)d->hangar->fitted[s]) ptext(sx, a->top + 32, "NOT FITTED - A", 9, POP_AMBER);

    /* the AC box: the AC (main.c), or the part's specs (Y); the totals under it */
    pane(a->rx, a->top, a->rw, a->bottom - a->top);
    const float tx = a->rx + 10, tw = a->rw - 20;
    acr_hud_line(a->rx + 6, a->bottom - 80, a->rx + a->rw - 6, a->bottom - 80, POP_EDGE, 255);
    acr_gen1_fit_numbers fn;
    const unsigned fail = acr_gen1_garage_check(d->hangar, d->cat, &fn);
    acr_gen1_fit_build fb;
    acr_gen1_garage_build(d->hangar, d->cat, &fb);
    const acr_gen1_build *b = &fb.parts;
    const long ap = (b->head.present ? b->head.stat_2c : 0) + (b->core.present ? b->core.stat_2c : 0) +
                    (b->arms.present ? b->arms.stat_2c : 0) + (b->legs.present ? b->legs.stat_2c : 0);
    float ty = a->bottom - 73;
    /* Looking at a part that isn't fitted: the totals as they would be with
     * it on, and by how much they move (owner's QoL pass, 2026-12-17). */
    acr_gen1_fit_numbers pn = fn;
    unsigned pfail = fail;
    long pap = ap;
    unsigned plegs = b->legs.carry_limit, pcore = b->core.carry_limit;
    int preview = 0, cant = 0;
    if (n && s >= 0 && index != (int)d->hangar->fitted[s]) {
        acr_gen1_hangar h2 = *d->hangar;
        uint32_t removed = 0;
        const acr_gen1_result r = acr_gen1_garage_fit(&h2, d->cat, (acr_gen1_slot)s, (unsigned)index, &removed);
        if (r == ACR_GEN1_OK) {
            preview = 1;
            pfail = acr_gen1_garage_check(&h2, d->cat, &pn);
            acr_gen1_fit_build fb2;
            acr_gen1_garage_build(&h2, d->cat, &fb2);
            const acr_gen1_build *b2 = &fb2.parts;
            pap = (b2->head.present ? b2->head.stat_2c : 0) + (b2->core.present ? b2->core.stat_2c : 0) +
                  (b2->arms.present ? b2->arms.stat_2c : 0) + (b2->legs.present ? b2->legs.stat_2c : 0);
            plegs = b2->legs.carry_limit; pcore = b2->core.carry_limit;
        } else cant = (int)r;
    }
    const long den = (long)pn.energy_surplus - (long)fn.energy_surplus;
    const long dlg = (long)pn.carried_weight - (long)fn.carried_weight;
    const long dar = (long)pn.arm_load - (long)fn.arm_load;
    const long dap = pap - ap;
    if (preview && den) SDL_snprintf(v, sizeof v, "%ld (%+ld)", (long)pn.energy_surplus, den);
    else SDL_snprintf(v, sizeof v, "%ld", (long)pn.energy_surplus);
    stat_row(tx, tw, ty, "EN. SPARE", v, (pfail & ACR_GEN1_FAIL_ENERGY) != 0);
    if (preview && dlg) SDL_snprintf(v, sizeof v, "%u/%u (%+ld)", (unsigned)pn.carried_weight, plegs, dlg);
    else SDL_snprintf(v, sizeof v, "%u / %u", (unsigned)pn.carried_weight, plegs);
    stat_row(tx, tw, ty + 14, "LEGS LOAD", v, (pfail & ACR_GEN1_FAIL_WEIGHT) != 0);
    if (preview && dar) SDL_snprintf(v, sizeof v, "%u/%u (%+ld)", (unsigned)pn.arm_load, pcore, dar);
    else SDL_snprintf(v, sizeof v, "%u / %u", (unsigned)pn.arm_load, pcore);
    stat_row(tx, tw, ty + 28, "ARM LOAD", v, (pfail & ACR_GEN1_FAIL_ARM_LOAD) != 0);
    if (preview && dap) SDL_snprintf(v, sizeof v, "%ld (%+ld)", pap, dap);
    else SDL_snprintf(v, sizeof v, "%ld", pap);
    stat_row(tx, tw, ty + 42, "AP", v, preview && dap < 0);
    const char *pre = preview ? "IF EQUIPPED: " : "";
    if (cant) {
        ptext(tx, ty + 57, cant == ACR_GEN1_NOT_ALLOWED ? "CAN'T GO ON WITH THESE PARTS" :
                           cant == ACR_GEN1_NONE_SPARE ? "NO SPARE COPY: UNEQUIP IT FIRST" : "CAN'T EQUIP THIS", 9, POP_WORSE);
    } else if (!pfail) {
        SDL_snprintf(line, sizeof line, "%sREADY FOR SORTIE", pre);
        ptext(tx, ty + 57, line, preview ? 9 : 10, POP_GB);
    } else {
        SDL_snprintf(line, sizeof line, "%s%s", pre,
                     pfail & ACR_GEN1_FAIL_MISSING_PART ? "PARTS MISSING" :
                     pfail & ACR_GEN1_FAIL_NO_BOOSTER ? "NO BOOSTER" :
                     pfail & ACR_GEN1_FAIL_OPTION_SLOTS ? "OPTION SLOTS FULL" :
                     pfail & ACR_GEN1_FAIL_ENERGY ? "TOO LITTLE ENERGY" :
                     pfail & ACR_GEN1_FAIL_WEIGHT ? "TOO HEAVY" :
                     pfail & ACR_GEN1_FAIL_ARM_LOAD ? "ARMS OVERLOADED" : "CAN'T SORTIE");
        ptext(tx, ty + 57, line, preview ? 9 : 10, POP_WORSE);
    }
    if (!ui->rogue) ptext_right(a->rx + a->rw - 8, a->top + 6, "START/T: TEST FIGHT", 9, POP_GD);
}

static void assembly_options_tab(garage_ui *ui, const garage_data *d, const asm_geo *a) {
    char line[64];
    int l[ACR_GEN1_OPTION_MAX];
    const int n = option_list(d, l);
    if (ui->opt >= n) ui->opt = n ? n - 1 : 0;
    pane(a->lx, a->top, a->lw, a->bottom - a->top);
    const float rh = (a->bottom - a->top - 8) / OPT_LIST_ROWS;
    for (int i = ui->opt_top; i < n && i < ui->opt_top + OPT_LIST_ROWS; ++i) {
        const float y = a->top + 4 + (float)(i - ui->opt_top) * rh;
        const int sel = i == ui->opt, on = (d->hangar->options >> l[i]) & 1;
        if (sel) row_focus(a->lx + 3, y, a->lw - 6, rh - 2);
        /* the original's check box: filled when fitted */
        const float bs = 12, by = y + (rh - 2 - bs) * 0.5f;
        if (on) acr_hud_rect(a->lx + 10, by, bs, bs, POP_G, g_pop_alpha, 1);
        acr_hud_rect(a->lx + 10, by, bs, bs, POP_GB, g_pop_alpha, 0);
        ptext(a->lx + 32, y + (rh - 2 - 11) * 0.5f, part_name(d, ACR_GEN1_CAT_OPTION, l[i]), 11,
              sel || on ? 0xd8 : 0x4c, sel || on ? 0xff : 0xc8, sel || on ? 0xd8 : 0x56);
    }
    if (n == 0) ptext(a->lx + 10, a->top + 10, "NO OPTION PARTS OWNED", 10, POP_GD);
    if (n > OPT_LIST_ROWS) {
        if (ui->opt_top > 0) arrow(a->lx + a->lw - 14, a->top + 10, 8, 0, 0);
        if (ui->opt_top + OPT_LIST_ROWS < n) arrow(a->lx + a->lw - 14, a->bottom - 10, 8, 1, 0);
    }
    /* the model (main.c) and what it takes */
    pane(a->rx, a->top, a->rw, a->bottom - a->top);
    acr_hud_line(a->rx + 6, a->bottom - 58, a->rx + a->rw - 6, a->bottom - 58, POP_EDGE, 255);
    acr_gen1_fit_numbers fn;
    const unsigned fail = acr_gen1_garage_check(d->hangar, d->cat, &fn);
    acr_gen1_fit_build fb;
    acr_gen1_garage_build(d->hangar, d->cat, &fb);
    const float tx = a->rx + 10, tw = a->rw - 20, ty = a->bottom - 50;
    if (n) {
        const int bit = l[ui->opt];
        if (bit == (int)ACR_GEN1_OPTION_MODERN_BIT) ptext(tx, ty, "MODERN CONTROLS: ALL SLOTS", 10, POP_G);
        else {
            SDL_snprintf(line, sizeof line, "%u", d->cat->part[ACR_GEN1_CAT_OPTION][bit].slots);
            stat_row(tx, tw, ty, "SLOTS REQUIRED", line, 0);
        }
    }
    SDL_snprintf(line, sizeof line, "%u / %u", (unsigned)fn.option_slots_used, fb.core_option_slots);
    stat_row(tx, tw, ty + 15, "SLOTS USED", line, (fail & ACR_GEN1_FAIL_OPTION_SLOTS) != 0);
    ptext(tx, ty + 32, "A: FIT / TAKE OFF", 9, POP_GD);
}

static void assembly_draw(garage_ui *ui, const garage_data *d, float hud_w, int elapsed_ms) {
    char line[96], right[48];
    pop_geo g;
    asm_geo a;
    pop_geo_get(hud_w, &g);
    asm_geo_get(hud_w, &a);
    coam_line(ui, d, right, sizeof right);
    const char *hint = ui->bld_open ? builds_hint(ui)
                       : ui->specs_open ? "MOVE: FOLLOWS THE CURSOR  Y / B CLOSE"
                       : ui->asm_tab ? "UP/DOWN  A FIT / TAKE OFF  Y DETAILS  X BUILDS  L1/R1  B BACK"
                                     : "UP/DOWN SLOT  L/R PART  A EQUIP  Y DETAILS  X BUILDS  B BACK";
    if (pop_booted(ui)) {
        float tx = g.cx + POP_PAD;
        tx += tab(tx, g.cy + 10, "PARTS", 12, 26, !ui->asm_tab) + 10;
        tx += tab(tx, g.cy + 10, "OPTIONS", 12, 26, ui->asm_tab) + 10;
        ptext(tx, g.cy + 18, "L1/R1", 9, POP_GD);
        SDL_snprintf(line, sizeof line, "AC: %s", d->hangar->ac_name);
        ptext_right(g.cx + g.cw - POP_PAD, g.cy + 17, line, 10, POP_G);
        pop_panes p;   /* only for the description line's place */
        pop_panes_get(&g, 0, &p);
        if (ui->asm_tab) {
            assembly_options_tab(ui, d, &a);
            int l[ACR_GEN1_OPTION_MAX];
            const int n = option_list(d, l);
            if (n) pop_desc(d, ACR_GEN1_CAT_OPTION, l[ui->opt], &g, &p);
            if (n && ui->specs_open) details_window(d, ACR_GEN1_CAT_OPTION, l[ui->opt], -1, hud_w);
            else acr_hud_line(g.cx + POP_PAD, p.bottom + 4, g.cx + g.cw - POP_PAD, p.bottom + 4, POP_EDGE, 255);
        } else {
            assembly_parts_tab(ui, d, &a, elapsed_ms);
            int list[LIST_MAX];
            const int n = assembly_list(ui, d, list);
            const int idx = n ? list[ui->list] : ACR_GEN1_NO_PART, s = k_rows[ui->slot];
            pop_desc(d, row_cat(ui->slot), idx, &g, &p);
            if (ui->specs_open) details_window(d, row_cat(ui->slot), idx, s >= 0 ? (int)d->hangar->fitted[s] : -1, hud_w);
        }
    }
    if (ui->bld_open && pop_booted(ui) && d->builds) builds_draw(ui, d, hud_w);
    pop_front(ui, hud_w, ui->rogue ? "ROGUE GARAGE > ASSEMBLY"
                         : ui->bld_open ? "RAVEN NET // ASSEMBLY > BUILDS" : "RAVEN NET // GARAGE > ASSEMBLY",
              right, hint, elapsed_ms);
}

/* The details window (Y / Triangle), as the original shop's: NAME, TYPE,
 * PRICE and every number the part has, in two columns, with the shop's
 * description under them. In ASSEMBLY the numbers are set against the
 * part fitted in the slot (better bright, worse orange). Up / down / left /
 * right keep working under it, so it follows the cursor; Y or B closes it. */
static void details_window(const garage_data *d, int cat, int index, int fitted, float hud_w) {
    pop_geo g;
    pop_geo_get(hud_w, &g);
    const float x = g.cx + 18, y = g.cy + 16, w = g.cw - 36, h = g.ch - 32;
    acr_hud_rect(x, y, w, h, 0x02, 0x0e, 0x04, 205, 1);   /* a little see-through over the hangar */
    acr_hud_rect(x, y, w, h, POP_GB, 255, 0);
    acr_hud_rect(x + 2, y + 2, w - 4, h - 4, POP_G, 255, 0);
    char v[40];
    const float c0 = x + 16, colw = (w - 48) * 0.5f, c1 = c0 + colw + 16;
    if (index < 0 || index == ACR_GEN1_NO_PART) {
        ptext(c0, y + 16, "NOTHING FITTED IN THIS SLOT.", 11, POP_G);
        return;
    }
    ptext(c0, y + 12, "NAME", 10, POP_GD);
    ptext(c0 + 64, y + 11, part_name(d, cat, index), 13, POP_GB);
    ptext(c0, y + 30, "TYPE", 10, POP_GD);
    ptext(c0 + 64, y + 30, k_cat_name[cat], 10, POP_G);
    const int vs = fitted >= 0 && fitted != ACR_GEN1_NO_PART && fitted != index && fitted < ACR_GEN1_PART_MAX &&
                   d->specs && d->specs->present[cat][fitted];
    if (vs) {   /* what the numbers are set against (the +/- column) */
        char who[48];
        SDL_snprintf(who, sizeof who, "VS %s", part_name(d, cat, fitted));
        ptext_right(x + w - 12, y + 30, who, 10, POP_GD);
    } else if (fitted == index) ptext_right(x + w - 12, y + 30, "FITTED NOW", 10, POP_AMBER);
    acr_hud_line(x + 10, y + 46, x + w - 10, y + 46, POP_EDGE, 255);
    /* the numbers: PRICE first, then the spec rows, down the left column then the right */
    const float top = y + 54, rh = 15, desc_y = y + h - 60;
    const int per_col = (int)((desc_y - 8 - top) / rh);
    int k = 0;
    SDL_snprintf(v, sizeof v, "%u", (unsigned)d->cat->part[cat][index].price);
    ptext(c0, top, "PRICE", 10, POP_GD);
    ptext_right(c0 + colw - (vs ? 56 : 0), top, v, 10, POP_G);   /* in line with the compared numbers */
    ++k;
    const int has = d->specs && d->specs->present[cat][index];
    for (size_t r = 0; has && r < SDL_arraysize(k_spec_rows) && k < 2 * per_col; ++r) {
        const int32_t val = d->specs->v[cat][index][k_spec_rows[r].key];
        if (val == DEMO_SPEC_NONE) continue;
        const float cx = k < per_col ? c0 : c1, cy = top + (float)(k % per_col) * rh;
        uint8_t cr = 0x7d, cg = 0xff, cb = 0x7d;
        char dv[16] = "";
        if (vs) {
            const int32_t f = d->specs->v[cat][fitted][k_spec_rows[r].key];
            if (f != DEMO_SPEC_NONE && f != val && k_spec_rows[r].better) {
                if ((val > f) == (k_spec_rows[r].better > 0)) { cr = 0xe8; cg = 0xff; cb = 0xe8; }
                else { cr = 0xff; cg = 0x8a; cb = 0x60; }
            }
            if (f != DEMO_SPEC_NONE && f != val) SDL_snprintf(dv, sizeof dv, "%+ld", (long)val - (long)f);
        }
        SDL_snprintf(v, sizeof v, "%ld", (long)val);
        ptext(cx, cy, k_spec_rows[r].label, 10, POP_GD);
        /* compared: the number, then how far it moves (owner's QoL pass, 2026-12-17) */
        ptext_right(cx + colw - (vs ? 56 : 0), cy, v, 10, cr, cg, cb);
        if (dv[0]) ptext_right(cx + colw, cy + 1, dv, 9, cr, cg, cb);
        ++k;
    }
    /* The garage's worded fields, with the disc's own labels and words
     * (menu label tables 0x800D2988-0x800D29E8; community report,
     * 2026-12-03: weapons lacked WEAPON LOCK and AMMO TYPE, the FCS its
     * lock type, heads and back radars their computer / map / sensor /
     * radar fields). */
    for (size_t r = 0; has && r < SDL_arraysize(k_word_rows) && k < 2 * per_col; ++r) {
        const int32_t *pv = d->specs->v[cat][index];
        int32_t val = pv[k_word_rows[r].key];
        const char *word = NULL;
        switch (k_word_rows[r].kind) {
        case WR_WEAPON_LOCK: {   /* weapons only: by lock class */
            static const char *const k[5] = { "WIDE & SHALLOW", "STANDARD", "SPECIAL", "NARROW & DEEP", "NONE" };
            if (val != DEMO_SPEC_NONE && pv[DS_AMMO] != DEMO_SPEC_NONE && pv[DS_ATTACK] != DEMO_SPEC_NONE && val >= 0 && val < 5) word = k[val];
            break;
        }
        case WR_AMMO_TYPE:
            if (val != DEMO_SPEC_NONE && pv[DS_AMMO] != DEMO_SPEC_NONE && pv[DS_ATTACK] != DEMO_SPEC_NONE) word = val & 0x20 ? "ENERGY" : "SOLID";
            break;
        case WR_LOCK_TYPE: {
            static const char *const k[5] = { "STANDARD", "SIDEWAY", "LENGTHWAY", "WIDE & SHALLOW", "NARROW & DEEP" };
            if (val != DEMO_SPEC_NONE && val >= 0 && val < 5) word = k[val];
            break;
        }
        case WR_COMPUTER: {
            static const char *const k[3] = { "STANDARD", "DETAILED", "ROUGH" };
            if (val != DEMO_SPEC_NONE && val >= 0 && val < 3) word = k[val];
            break;
        }
        case WR_MAP: {
            static const char *const k[4] = { "AREA&PLACE NAME", "PLACE NAME DISP", "AREA MEMORY", "NO MEMORY" };
            if (val != DEMO_SPEC_NONE && val >= 0 && val < 4) word = k[val];
            break;
        }
        case WR_PROVIDED:
            if (val != DEMO_SPEC_NONE) word = val ? "PROVIDED" : "NONE";
            break;
        case WR_RADAR_TYPE: {   /* heads keep 0 (STANDARD) and have no field for it */
            static const char *const k[4] = { "STANDARD", "CIRCLE", "OCTAGON", "GRID" };
            if (val == DEMO_SPEC_NONE && cat == ACR_GEN1_CAT_HEAD && pv[DS_RADAR] != DEMO_SPEC_NONE && pv[DS_RADAR]) val = 0;
            if (val != DEMO_SPEC_NONE && pv[DS_RADAR] != DEMO_SPEC_NONE && pv[DS_RADAR] && (val & 15) < 4) word = k[val & 15];
            break;
        }
        }
        if (!word) continue;
        const float cx = k < per_col ? c0 : c1, cy = top + (float)(k % per_col) * rh;
        ptext(cx, cy, k_word_rows[r].label, 10, POP_GD);
        ptext_right(cx + colw, cy, word, 10, POP_G);
        ++k;
    }
    acr_hud_line(x + 10, desc_y - 6, x + w - 10, desc_y - 6, POP_EDGE, 255);
    if (d->specs && index < ACR_GEN1_PART_MAX && d->specs->present[cat][index]) {
        char all[3 * 76 + 4] = "";
        for (int t = 0; t < d->specs->text_n[cat][index]; ++t) {
            if (t) SDL_strlcat(all, " ", sizeof all);
            SDL_strlcat(all, d->specs->text[cat][index][t], sizeof all);
        }
        pwrapped(c0, desc_y, w - 32, all, 10, 3, POP_GB);
    }
    ptext_right(x + w - 12, y + 12, "Y / B CLOSE", 9, POP_GD);
}

/* The shop, laid out as the original's (user, 2026-11-28) with the tabs
 * kept: BUY / SELL tabs (L1 / R1) and the folder tabs (left / right) on
 * top, the part list with prices on the left, the part turning on the
 * right with its price and your credits under it, the shop's text across
 * the bottom. Y opens the details window. */
static void shop_geo_get(float hud_w, asm_geo *a) {
    pop_geo g;
    pop_geo_get(hud_w, &g);
    a->top = g.cy + 70;
    a->bottom = g.cy + g.ch - 62;
    const float inner = g.cw - 2 * POP_PAD - POP_GAP;
    a->lx = g.cx + POP_PAD;
    a->lw = floorf(inner * 0.54f);
    a->rx = a->lx + a->lw + POP_GAP;
    a->rw = g.cx + g.cw - POP_PAD - a->rx;
    a->my0 = a->top;
    a->my1 = a->bottom - 52;
}

static void shop_draw(garage_ui *ui, const garage_data *d, float hud_w, int elapsed_ms) {
    char line[96], right[48];
    pop_geo g;
    asm_geo a;
    pop_geo_get(hud_w, &g);
    shop_geo_get(hud_w, &a);
    coam_line(ui, d, right, sizeof right);
    const char *hint = ui->confirm ? "A YES  B NO"
                       : ui->specs_open ? "UP/DOWN PART  Y / B CLOSE"
                       : ui->shop_sell ? "UP/DOWN PART  A SELL  Y DETAILS  L1/R1 BUY  B BACK"
                                       : "UP/DOWN  L/R FOLDER  A BUY  Y DETAILS  L1/R1 SELL  B BACK";
    if (pop_booted(ui)) {
        float tx = g.cx + POP_PAD;
        tx += tab(tx, g.cy + 10, "BUY", 12, 26, !ui->shop_sell) + 10;
        tx += tab(tx, g.cy + 10, "SELL", 12, 26, ui->shop_sell) + 10;
        ptext(tx, g.cy + 18, "L1/R1", 9, POP_GD);
        SDL_snprintf(line, sizeof line, "X SORT: %s", k_shop_sort_name[ui->shop_sort]);
        ptext_right(g.cx + g.cw - POP_PAD, g.cy + 17, line, 10, POP_G);
        tx = g.cx + POP_PAD;
        if (ui->shop_sell) tab(tx, g.cy + 44, "ALL OWNED PARTS", 9, 20, 1);
        else
            for (int k = 0; k < ACR_GEN1_CAT_COUNT; ++k)
                tx += tab_pad(tx, g.cy + 44, k_folder_short[k], 9, 20, k == ui->shop_cat, 5) + 4;   /* all 11 fit at 4:3 */

        static int slist[SHOP_MAX];
        const int n = shop_list(ui, d, slist);
        if (ui->shop >= n) ui->shop = n ? n - 1 : 0;
        pane(a.lx, a.top, a.lw, a.bottom - a.top);
        const float rh = (a.bottom - a.top - 8) / SHOP_ROWS;
        for (int i = ui->shop_top; i < n && i < ui->shop_top + SHOP_ROWS; ++i) {
            const float y = a.top + 4 + (float)(i - ui->shop_top) * rh;
            const int cat = SHOP_CAT(slist[i]), part = SHOP_PART(slist[i]);
            const uint32_t price = d->cat->part[cat][part].price;
            const int sel = i == ui->shop;
            if (sel) row_focus(a.lx + 3, y, a.lw - 6, rh - 1);
            ptext(a.lx + 8, y + (rh - 11) * 0.5f, part_name(d, cat, part), 11, sel ? 0xff : 0x7d, 0xff, sel ? 0xff : 0x7d);
            SDL_snprintf(line, sizeof line, "%u",
                         ui->shop_sell ? (unsigned)((uint64_t)price * d->cat->sell_percent / 100) : (unsigned)price);
            if (!ui->shop_sell && (int64_t)price > (int64_t)d->hangar->credits)   /* more than the credits: orange */
                ptext_right(a.lx + a.lw - 8, y + (rh - 11) * 0.5f, line, 11, POP_WORSE);
            else ptext_right(a.lx + a.lw - 8, y + (rh - 11) * 0.5f, line, 11, sel ? 0xff : 0x7d, 0xff, sel ? 0xff : 0x7d);
        }
        if (n > SHOP_ROWS) {
            if (ui->shop_top > 0) arrow(a.lx + a.lw - 12, a.top - 6, 8, 0, 0);
            if (ui->shop_top + SHOP_ROWS < n) arrow(a.lx + a.lw - 12, a.bottom + 6, 8, 1, 0);
        }
        if (n == 0) ptext(a.lx + 8, a.top + 8, ui->shop_sell ? "NOTHING TO SELL" : "NO STOCK IN THIS FOLDER", 10, POP_GD);

        /* the part (main.c turns it in cand_box), its price and the credits */
        pane(a.rx, a.top, a.rw, a.bottom - a.top);
        acr_hud_line(a.rx + 6, a.my1, a.rx + a.rw - 6, a.my1, POP_EDGE, 255);
        const float sx = a.rx + 10, sw = a.rw - 20;
        if (n) {
            const int cat = SHOP_CAT(slist[ui->shop]), part = SHOP_PART(slist[ui->shop]);
            const uint32_t pr = d->cat->part[cat][part].price;
            ptext(sx, a.top + 7, k_cat_name[cat], 9, POP_GD);
            const int now = cat_fitted(d, cat);   /* what the AC has there now (Y sets the numbers against it) */
            if (now >= 0 && now != part) {
                SDL_snprintf(line, sizeof line, "NOW: %s", part_name(d, cat, now));
                ptext(sx, a.top + 20, line, 9, POP_GD);
            } else if (now == part) ptext(sx, a.top + 20, "FITTED ON YOUR AC", 9, POP_AMBER);
            SDL_snprintf(line, sizeof line, "%u", ui->shop_sell ? (unsigned)((uint64_t)pr * d->cat->sell_percent / 100) : (unsigned)pr);
            stat_row(sx, sw, a.my1 + 9, ui->shop_sell ? "SELLS FOR" : "PRICE", line, 0);
            pop_panes p;
            pop_panes_get(&g, 1, &p);
            pop_desc(d, cat, part, &g, &p);
            if (ui->specs_open) details_window(d, cat, part, cat_fitted(d, cat), hud_w);
            if (ui->confirm) {
                const uint32_t price = ui->shop_sell ? (uint32_t)((uint64_t)pr * d->cat->sell_percent / 100) : pr;
                SDL_snprintf(line, sizeof line, "%s %s FOR %u COAM?", ui->shop_sell ? "SELL" : "BUY",
                             part_name(d, cat, part), (unsigned)price);
                const float w = ptext_w(line, 11) + 40, h = 64, x = g.cx + (g.cw - w) * 0.5f, y0 = g.cy + g.ch * 0.5f - h * 0.5f;
                acr_hud_rect(x, y0, w, h, 0x02, 0x10, 0x04, 245, 1);
                acr_hud_rect(x, y0, w, h, POP_GB, 255, 0);
                acr_hud_rect(x + 2, y0 + 2, w - 4, h - 4, POP_G, 255, 0);
                ptext(x + 20, y0 + 14, line, 11, POP_GB);
                ptext(x + w * 0.5f - ptext_w("A: YES   B: NO", 10) * 0.5f, y0 + 38, "A: YES   B: NO", 10, POP_G);
            }
        }
        SDL_snprintf(line, sizeof line, "%ld", (long)d->hangar->credits);
        stat_row(sx, sw, a.my1 + 25, ui->rogue ? "BALANCE" : "CREDITS", line, d->hangar->credits < 0);
    }
    pop_front(ui, hud_w, "RAVEN NET // PARTS SHOP", right, hint, elapsed_ms);
}

/* ---- EMBLEM (screen 6; user, 2026-11-29) ----
 * Three tabs of emblems in a 4-wide grid: the disc's 32 SAMPLES, the ones
 * WON by beating arena opponents (their DEFEATED mark), and YOURS
 * (imported PNGs). Cell 0 of every tab is NONE; YOURS' cell 1 is
 * ADD (the file picker; a PNG dropped on the window works too). A puts the
 * emblem on the AC, Y (twice) deletes one of your pictures. */
#define EM_COLS 4
#define EM_ROWS 5
#define EM_MAX  (2 + 10 * ACR_GEN1_ARENA_PLACES + 200)
static char g_em_ids[EM_MAX][EMBLEM_ID_MAX];
static const char *const k_em_tab[3] = { "SAMPLES", "WON", "YOURS" };

/* The tab's cells: ids in g_em_ids ("" = NONE, "+" = ADD). */
static int emblem_cells(int tab) {
    int n = 0;
    g_em_ids[n++][0] = 0;
    if (tab == 0) {
        for (int i = 0; i < EMBLEM_SAMPLES; ++i) SDL_snprintf(g_em_ids[n++], EMBLEM_ID_MAX, "s:%d", i);
    } else if (tab == 1) {
        for (int a = 0; a < ACR_GEN1_ARENA_COUNT; ++a)
            for (int r = 1; r < arena_places(a) && n < EM_MAX; ++r)
                if (arena_beaten(a, r) && emblem_arena(a, r)) SDL_snprintf(g_em_ids[n++], EMBLEM_ID_MAX, "a:%d:%d", a, r);
        if (n < EM_MAX) n += arena_season_emblems(&g_em_ids[n], EM_MAX - n);   /* arena seasons' (docs/SEASONS.md) */
    } else {
        SDL_strlcpy(g_em_ids[n++], "+", EMBLEM_ID_MAX);
        n += emblem_user_list(&g_em_ids[n], EM_MAX - n);
    }
    return n;
}


garage_command garage_emblem_add(garage_ui *ui, garage_data *d, const char *path) {
    char id[EMBLEM_ID_MAX], err[96];
    if (!emblem_import(path, id, sizeof id, err, sizeof err)) { say(ui, err); return GC_NONE; }
    SDL_strlcpy(d->hangar->emblem, id, sizeof d->hangar->emblem);
    ui->em_tab = 2;
    const int n = emblem_cells(2);
    for (int i = 0; i < n; ++i)
        if (!strcmp(g_em_ids[i], id)) ui->em_cur = i;
    say(ui, "EMBLEM IMPORTED.");
    sfx_ui(SFX_UI_OK);
    return GC_CHANGED;
}

static garage_command emblem_input(garage_ui *ui, garage_data *d, garage_action a) {
    int n = emblem_cells(ui->em_tab);
    if (a != GA_INFO) ui->em_del = 0;
    switch (a) {
    case GA_CANCEL: ui->screen = 0; sfx_ui(SFX_UI_BACK); return GC_NONE;
    case GA_PREV_TAB: case GA_NEXT_TAB:
        ui->em_tab = (ui->em_tab + (a == GA_NEXT_TAB ? 1 : 2)) % 3;
        ui->em_cur = ui->em_top = 0;
        sfx_ui(SFX_UI_CURSOR);
        return GC_NONE;
    case GA_LEFT: if (ui->em_cur > 0) --ui->em_cur; break;
    case GA_RIGHT: if (ui->em_cur + 1 < n) ++ui->em_cur; break;
    case GA_UP: if (ui->em_cur >= EM_COLS) ui->em_cur -= EM_COLS; break;
    case GA_DOWN: ui->em_cur = ui->em_cur + EM_COLS < n ? ui->em_cur + EM_COLS : n - 1; break;
    case GA_OK: {
        const char *id = g_em_ids[ui->em_cur];
        if (id[0] == '+') return GC_EMBLEM_PICK;
        SDL_strlcpy(d->hangar->emblem, id, sizeof d->hangar->emblem);
        say(ui, id[0] ? "EMBLEM SET." : "EMBLEM REMOVED.");
        sfx_ui(SFX_UI_OK);
        return GC_CHANGED;
    }
    case GA_INFO: {
        const char *id = g_em_ids[ui->em_cur];
        if (ui->em_tab != 2 || id[0] != 'u') return GC_NONE;
        if (!ui->em_del) { ui->em_del = 1; say(ui, "PRESS Y AGAIN TO DELETE THIS PICTURE."); return GC_NONE; }
        ui->em_del = 0;
        const int worn = !strcmp(d->hangar->emblem, id);
        emblem_user_delete(id);
        if (worn) d->hangar->emblem[0] = 0;
        n = emblem_cells(2);
        if (ui->em_cur >= n) ui->em_cur = n - 1;
        say(ui, "PICTURE DELETED.");
        return worn ? GC_CHANGED : GC_NONE;
    }
    default: return GC_NONE;
    }
    if (ui->em_cur < 0) ui->em_cur = 0;
    const int row = ui->em_cur / EM_COLS;
    if (row < ui->em_top) ui->em_top = row;
    if (row >= ui->em_top + EM_ROWS) ui->em_top = row - EM_ROWS + 1;
    sfx_ui(SFX_UI_CURSOR);
    return GC_NONE;
}

static void emblem_cell_draw(const char *id, float x, float y, float s, int sel, int worn) {
    acr_hud_rect(x, y, s, s, 18, 22, 26, 255, 1);
    if (id[0] == 0) acr_hud_text(x + s / 2 - 16, y + s / 2 - 4, "NONE", DIM);
    else if (id[0] == '+') { acr_hud_text_size(x + s / 2 - 8, y + s / 2 - 14, "+", 16, HILITE, 255); acr_hud_text(x + s / 2 - 12, y + s - 14, "ADD", DIM); }
    else {
        const uint32_t t = emblem_texture(id);
        if (t) acr_hud_sprite(t, EMBLEM_SIZE, EMBLEM_SIZE, 0, 0, EMBLEM_SIZE, EMBLEM_SIZE, x + 2, y + 2, s - 4, s - 4,
                              255, 255, 255, 255, ACR_HUD_ALPHA);
    }
    if (worn) acr_hud_rect(x + 1, y + 1, s - 2, s - 2, 120, 200, 120, 255, 0);
    if (sel) { acr_hud_rect(x - 1, y - 1, s + 2, s + 2, 255, 220, 120, 255, 0); acr_hud_rect(x - 2, y - 2, s + 4, s + 4, 255, 220, 120, 255, 0); }
}

static void emblem_draw(garage_ui *ui, const garage_data *d, float hud_w, int elapsed_ms) {
    const float lx = 16;
    char line[96];
    SDL_snprintf(line, sizeof line, "AC: %s   COAM %ld", d->hangar->ac_name, (long)d->hangar->credits);
    ui_header(hud_w, "GARAGE", "EMBLEM", line);
    panel(lx, 38, PANEL_W, 396);
    /* tabs */
    for (int t = 0; t < 3; ++t) {
        const float tx = lx + 6 + t * 80;
        if (t == ui->em_tab) ui_select(tx, 43, 76, 14);
        acr_hud_text(tx + 38 - (float)strlen(k_em_tab[t]) * 4, 46, k_em_tab[t], t == ui->em_tab ? 0xff : 0xb0,
                     t == ui->em_tab ? 0xec : 0xb4, t == ui->em_tab ? 0xc8 : 0xb8);
    }
    const int n = emblem_cells(ui->em_tab);
    if (ui->em_cur >= n) ui->em_cur = n - 1;
    const float cs = 54, gap = 6, gx = lx + (PANEL_W - (EM_COLS * cs + (EM_COLS - 1) * gap)) / 2, gy = 66;
    for (int i = ui->em_top * EM_COLS; i < n && i < (ui->em_top + EM_ROWS) * EM_COLS; ++i) {
        const int c = i % EM_COLS, r = i / EM_COLS - ui->em_top;
        emblem_cell_draw(g_em_ids[i], gx + c * (cs + gap), gy + r * (cs + gap), cs, i == ui->em_cur,
                         !strcmp(g_em_ids[i], d->hangar->emblem));
    }
    if (ui->em_top > 0) acr_hud_text(lx + PANEL_W - 18, gy - 8, "^", DIM);
    if ((ui->em_top + EM_ROWS) * EM_COLS < n) acr_hud_text(lx + PANEL_W - 18, gy + EM_ROWS * (cs + gap) - 2, "v", DIM);
    if (ui->em_tab == 1 && n == 1) {
        acr_hud_text(lx + 14, gy + cs + 16, "BEAT ARENA OPPONENTS TO", DIM);
        acr_hud_text(lx + 14, gy + cs + 28, "WIN THEIR EMBLEMS.", DIM);
    }
    if (ui->em_tab == 2) acr_hud_text(lx + 14, 400, "DROP A PNG HERE TO ADD IT.", DIM);
    /* the cell's emblem, bigger, in the AC view's top right corner (the AC wears it on the left shoulder) */
    const char *id = g_em_ids[ui->em_cur];
    const float ps = 112, px = hud_w - ps - 16, py = 44, rx = px - 4;
    acr_hud_rect(px, py, ps, ps, 18, 22, 26, 255, 1);
    if (id[0] && id[0] != '+') {
        const uint32_t t = emblem_texture(id);
        if (t) acr_hud_sprite(t, EMBLEM_SIZE, EMBLEM_SIZE, 0, 0, EMBLEM_SIZE, EMBLEM_SIZE, px, py, ps, ps, 255, 255, 255, 255,
                              ACR_HUD_ALPHA);
    }
    acr_hud_rect(px, py, ps, ps, 90, 100, 110, 255, 0);
    int a, r;
    if (!id[0]) SDL_snprintf(line, sizeof line, "NO EMBLEM");
    else if (id[0] == '+') SDL_snprintf(line, sizeof line, "IMPORT A PNG");
    else if (id[0] == 's') SDL_snprintf(line, sizeof line, "SAMPLE %d", SDL_atoi(id + 2) + 1);
    else if (id[0] == 'a' && SDL_sscanf(id + 2, "%d:%d", &a, &r) == 2) SDL_snprintf(line, sizeof line, "%s  RANK %d", acr_gen1_arena_name(a), r);
    else SDL_snprintf(line, sizeof line, "YOUR PICTURE");
    acr_hud_text(hud_w - 16 - (float)strlen(line) * 8, py + ps + 6, line, HILITE);
    if (!strcmp(id, d->hangar->emblem)) acr_hud_text(hud_w - 16 - 15 * 8, py + ps + 18, "ON YOUR AC NOW.", 120, 200, 120);
    (void)rx;
    if (ui->message_ms > 0) ui->message_ms -= elapsed_ms;
    ui_footer(hud_w, ui->em_tab == 2 ? "D-PAD CHOOSE   A USE   Y DELETE   LB/RB TAB   B BACK"
                                     : "D-PAD CHOOSE   A USE   LB/RB TAB   B BACK",
              ui->message_ms > 0 ? ui->message : NULL);
}

void garage_draw(garage_ui *ui, const garage_data *d, float hud_w, int elapsed_ms) {
    ui->anim_ms += elapsed_ms;
    if (hangar_menu(ui)) { xmb_draw(ui, d, hud_w, elapsed_ms); return; }
    pop_clock(ui, elapsed_ms);
    if (ui->screen == 1) { assembly_draw(ui, d, hud_w, elapsed_ms); return; }
    if (ui->screen == 2) { shop_draw(ui, d, hud_w, elapsed_ms); return; }
    if (ui->screen == 6) { emblem_draw(ui, d, hud_w, elapsed_ms); return; }
    char line[96];
    const float lx = 16, rx = hud_w - PANEL_W - 16;
    static const char *const k_title[] = { "GARAGE", "ASSEMBLY", "PARTS SHOP", "PERFORMANCE", "OPTIONAL PARTS", "PAINT" };
    if (ui->rogue) SDL_snprintf(line, sizeof line, "AC: %s   BALANCE %ld P", d->hangar->ac_name, (long)d->hangar->credits);
    else SDL_snprintf(line, sizeof line, "AC: %s   COAM %ld", d->hangar->ac_name, (long)d->hangar->credits);
    ui_header(hud_w, ui->rogue ? "ROGUE GARAGE" : "GARAGE",
              ui->screen == 0 ? (ui->rogue ? NULL : k_page_title[ui->page]) : k_title[ui->screen], line);

    panel(lx, 38, PANEL_W, 396);
    if (ui->screen != 5) panel(rx, 38, PANEL_W, 396);   /* PAINT: none, the preview runs to the edge */
    int list[LIST_MAX];

    if (ui->screen == 0) {
        const int *ids;
        const int items = menu_items(ui, &ids);
        const int cur = *menu_cursor(ui);
        for (int i = 0; i < items; ++i) {
            const char *name = menu_name(ids[i]);
            const int ready = menu_ready(ids[i]);
            if (i == cur) {
                ui_select(lx + 4, 48 + i * 22 - 3, PANEL_W - 8, 14);
                if (ready) acr_hud_text(lx + 12, 48 + i * 22, name, HILITE); else acr_hud_text(lx + 12, 48 + i * 22, name, DIM);
            } else if (ready) acr_hud_text(lx + 12, 48 + i * 22, name, WHITE);
            else acr_hud_text(lx + 12, 48 + i * 22, name, DIM);
        }
        totals(d, rx + 10, 46);
    } else if (ui->screen == 1) {
        for (int r = 0; r < ROWS; ++r) {
            const int s = k_rows[r];
            const float y = 46 + r * 26;
            const int sel = r == ui->slot;
            if (sel) acr_hud_rect(lx + 4, y - 3, PANEL_W - 8, 25, ui->list_open ? 40 : 60, ui->list_open ? 46 : 70, ui->list_open ? 30 : 40, 255, 1);
            acr_hud_text(lx + 10, y, k_row_name[r], DIM);
            if (s >= 0) {
                acr_hud_text(lx + 20, y + 11, part_name(d, acr_gen1_slot_category((acr_gen1_slot)s), shown_fitted(d, s)),
                             sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            } else {
                int count = 0;
                for (int b = 0; b < ACR_GEN1_OPTION_MAX; ++b) count += (d->hangar->options >> b) & 1;
                SDL_snprintf(line, sizeof line, "%d FITTED", count);
                acr_hud_text(lx + 20, y + 11, line, WHITE);
            }
        }
        if (ui->list_open) {
            /* the parts you own for this slot, over the AC view's left edge */
            const int s = k_rows[ui->slot];
            const int cat = s < 0 ? ACR_GEN1_CAT_OPTION : acr_gen1_slot_category((acr_gen1_slot)s);
            const int n = assembly_list(ui, d, list);
            const float px = lx + PANEL_W + 8;
            panel(px, 34, 230, 24 + LIST_ROWS * 12);
            acr_hud_text(px + 8, 40, k_row_name[ui->slot], HILITE);
            for (int i = ui->list_top; i < n && i < ui->list_top + LIST_ROWS; ++i) {
                const float y = 56 + (i - ui->list_top) * 12;
                const int fitted = s < 0 ? (list[i] < ACR_GEN1_OPTION_MAX && ((d->hangar->options >> list[i]) & 1))
                                         : list[i] == d->hangar->fitted[s];
                SDL_snprintf(line, sizeof line, "%c %s", fitted ? '*' : ' ', part_name(d, cat, list[i]));
                if (i == ui->list) ui_select(px + 4, y - 2, 222, 12);
                acr_hud_text(px + 8, y, line, i == ui->list ? 0xff : 0xe4, i == ui->list ? 0xec : 0xe0, i == ui->list ? 0xc8 : 0xd4);
            }
            if (n == 0) acr_hud_text(px + 8, 56, "NO PARTS OWNED", DIM);
            totals(d, rx + 10, 46);
            if (n) part_info(d, cat, list[ui->list], rx + 10, 200);
        } else {
            totals(d, rx + 10, 46);
        }
    } else if (ui->screen == 3) {
        performance_page(d, lx, rx);
    } else if (ui->screen == 4) {
        options_page(ui, d, lx, rx);
        totals(d, rx + 10, 46);
    } else if (ui->screen == 5) {
        paint_page(ui, d, lx);   /* no right-hand panel: the preview takes that room (owner, 2026-11-28) */
    }

    if (ui->message_ms > 0) ui->message_ms -= elapsed_ms;
    static const char *const k_hints[] = {
        "UP/DOWN CHOOSE   A SELECT   B BACK",
        "A EQUIP   B BACK   LEFT/RIGHT PAGE",
        "UP/DOWN PART   LEFT/RIGHT CATEGORY   LB/RB BUY OR SELL   A BUY/SELL   B BACK",
        "A/B BACK",
        "UP/DOWN CHOOSE   A FIT / REMOVE   B BACK",
        "UP/DOWN CHOOSE   A SELECT   B BACK" };
    const char *hint = k_hints[ui->screen];
    if (ui->screen == 5 && ui->paint_step == 1) hint = "UP/DOWN CHOOSE   A SELECT   X RANDOM   B BACK";
    if (ui->screen == 5 && ui->paint_step == 2) hint = "A KEEP   X RANDOM   B CANCEL";
    ui_footer(hud_w, hint, ui->message_ms > 0 ? ui->message : NULL);
}
