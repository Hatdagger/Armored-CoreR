/* The game's menus. The main menu is the hangar (user's design, project doc
 * claude/hangar-menu-and-garage-ui.md): the player's AC on its gantry and
 * an XMB-style menu on the console's CRT, columns SYSTEM, DATA, MULTIPLAYER,
 * ARENA, GARAGE, MISSION with their items under the one in focus.
 * GARAGE > ASSEMBLY: the slot list, the AC with the slot's part as a
 * pulsing red wireframe, the part you are looking at turning on the right
 * (A fits it), and a specs window on Y / Triangle. The shop and the other
 * garage pages keep Master of Arena's layout. A Rogue Arena run's garage
 * keeps its own small menu. Controller first; the keyboard mirrors it. */
#ifndef GARAGE_H
#define GARAGE_H

#include "demo_data.h"

typedef enum garage_action {
    GA_NONE, GA_UP, GA_DOWN, GA_LEFT, GA_RIGHT, GA_OK, GA_CANCEL, GA_PREV_TAB, GA_NEXT_TAB,
    GA_INFO,        /* Triangle / Tab: a part's specs (Rogue Arena's PART SPECS) */
    GA_EXTRA,       /* Square (Xbox X) / F: ASSEMBLY's saved BUILDS (docs/BUILDS.md) */
    GA_START        /* Start / T (garage only, main.c): ASSEMBLY's test fight, BUILDS' quick load */
} garage_action;

typedef enum garage_command {
    GC_NONE,
    GC_CHANGED,     /* the build or the stock changed: reload the AC and save */
    GC_TEST,        /* AC TEST with the current build (it passed the check) */
    GC_GEN2_TEST,   /* [Gen2] GARAGE > GEN 2 TEST: AC TEST against the Gen 2 test AC, AI flown (ACR_GEN2 builds) */
    GC_GEN2_GARAGE, /* [Gen2] GARAGE > GEN 2 GARAGE: AC2's assembly and shop (gen2_garage.h, ACR_GEN2 builds) */
    GC_GEN2_MISSIONS, /* [Gen2] MISSION > AC2 MISSIONS: AC2's story missions (gen2_missions.h, ACR_GEN2 builds) */
    GC_NETWORK,     /* the NETWORK screen (host or join a match; the build passed the check) */
    GC_SPLIT,       /* MULTIPLAYER > SPLIT SCREEN: two players on this PC */
    GC_LAN,         /* MULTIPLAYER > LAN: the NETWORK screen, local network / direct IP only */
    GC_ONLINE,      /* MULTIPLAYER > ONLINE: the NETWORK screen, internet (mission briefings) only */
    GC_ROGUE,       /* ROGUE ARENA */
    GC_ARENA,       /* ARENA: the ranked ladders (arena_row: which row to start on) */
    GC_MISSIONS,    /* MISSIONS: the mission list, briefings and sorties */
    GC_CONTROLS,    /* SYSTEM > SETTINGS > CONTROLS: the controller mapping page */
    GC_VIDEO,       /* SYSTEM > SETTINGS > VIDEO */
    GC_AUDIO,       /* SYSTEM > SETTINGS > AUDIO */
    GC_GRAPHICS,    /* SYSTEM > SETTINGS > GRAPHICS (2026-12-07) */
    GC_ACCESS,      /* SYSTEM > SETTINGS > ACCESSIBILITY (2026-12-17, docs/ACCESSIBILITY.md) */
    GC_AI,          /* SYSTEM > SETTINGS > AI PILOTS */
    GC_MAIL,        /* MISSION > MAIL: the inbox (mail.c) */
    GC_TRAINING,    /* MISSION > TRAINING: fly the new-player training (tutorial.h) */
    GC_REPLAYS,     /* DATA > REPLAYS: the saved fight replays (replay_list.h) */
    GC_CHALLENGES,  /* MISSION > CHALLENGES: the daily and weekly challenges (challenges.h) */
    GC_UPDATES,     /* SYSTEM > SETTINGS > UPDATES (Android APK / PC desktop-latest from GitHub) */
    GC_SAVELOC,     /* DATA > SAVE LOCATION (Android): where the progress is kept (save_loc.h) */
    GC_REIMPORT,    /* SYSTEM > SETTINGS > RE-IMPORT DISC: pick a disc, import it over the old one */
    GC_SAVE,        /* SYSTEM > SAVE */
    GC_LOAD,
    GC_NEWGAME,     /* SYSTEM > NEW GAME (confirmed): a fresh save, the starting AC and credits */        /* SYSTEM > LOAD: back to the saved garage */
    GC_AUTOSAVE,    /* DATA > AUTO SAVE was flipped (g_settings.autosave, already kept): save now if it went on */
    GC_EMBLEM_PICK, /* EMBLEM > YOURS > ADD: open the file picker for a PNG (garage_emblem_add) */
    GC_NET_VERSUS,  /* MULTIPLAYER > VERSUS while linked: offer versus, or accept the partner's (build passed the check) */
    GC_NET_JOIN,    /* MULTIPLAYER > JOIN PARTNER: READY on the partner's open offer */
    GC_NET_DISCONNECT, /* MULTIPLAYER > DISCONNECT (confirmed): close the link, both play on alone */
    GC_SPLIT_SCREEN_NEXT, /* MULTIPLAYER > SCREENS (split screen): player 2's next monitor choice */
    GC_SPLIT_SOUND_NEXT,  /* MULTIPLAYER > SOUND (split screen): the next sound split choice */
    GC_AI_PILOT,    /* GARAGE > AI PILOT: AI pilot training (ai_pilot.h) */
    GC_AC1_WORKBENCH, /* ARENA > ARMORED CORE with the AC1 workbench on (ac1_workbench.h) */
    GC_CAREER,      /* MISSION > PILOT CAREER (career.h) */
    GC_QUIT         /* SYSTEM > EXIT GAME (in a Rogue Arena run: back to its hub) */
} garage_command;

enum { GARAGE_PAGE_MAIN, GARAGE_PAGE_GARAGE, GARAGE_PAGE_SYSTEM, GARAGE_PAGE_SETTINGS, GARAGE_PAGES };

typedef struct garage_ui {
    int screen;                 /* 0 menu, 1 assembly, 2 shop */
    int page;                   /* which menu (GARAGE_PAGE_...) */
    int cursor[GARAGE_PAGES];   /* each menu's cursor */
    int menu;                   /* the Rogue Arena run's menu cursor */
    int slot;                   /* assembly: row of the slot list */
    int list_open, list, list_top;
    int shop_sell, shop_cat, shop, shop_top;
    int shop_sort;              /* shop: list order (X cycles: SHOP_SORT_*, garage.c) */
    int confirm;                /* shop: waiting for yes/no */
    char message[96];
    int message_ms;
    int rogue;                  /* a Rogue Arena run's garage: assembly only, P */
    int opt, opt_top;           /* OPTIONAL PARTS: cursor in the owned options, first row shown */
    /* CHANGE COLOR: 0 its menu, 1 the part menu, 2 the colour editor */
    int paint_step, paint_menu, paint_part_cur, paint_colour, paint_channel;
    uint8_t paint_backup[4][4][3];   /* the paint as the editor found it (○ puts it back) */
    /* The hangar menu: the column and item in focus, where the slides are
     * (eased towards them), how long the item has been held (its details
     * show after 1.5 s). */
    int xmb_col, xmb_row;
    float xmb_pos, xmb_rpos;
    int xmb_hold_ms;
    int arena_row;              /* GC_ARENA: -1 the whole list, else the hub entry (arena_open_at) */
    int specs_open;             /* ASSEMBLY: the AC box shows the part's specs instead (Y / Triangle) */
    int slot_run;               /* ASSEMBLY: the slot cursor without wrapping (slot = slot_run mod rows) */
    float slot_pos;             /* ASSEMBLY: where the slot list's slide is (eased towards slot_run) */
    int anim_ms;                /* a running clock for the menus' animations */
    int asm_tab;                /* ASSEMBLY: 0 PARTS, 1 OPTIONS (L1 / R1) */
    int asm_dir, asm_dir_ms;    /* ASSEMBLY: the last left / right press, for the arrow flash */
    int pop_screen, pop_ms;     /* the CRT pop-ups (ASSEMBLY, SHOP): which one is open, ms since it opened (boot-up) */
    /* EMBLEM (screen 6): tab 0 SAMPLES, 1 WON, 2 YOURS; cursor and
     * first row shown; a delete waiting for its second press. */
    int em_tab, em_cur, em_top, em_del;
    /* ASSEMBLY > BUILDS (X / Square, garage_builds.inc): open, which step
     * (list, a menu, the keyboard...), the folder shown (0 the main list),
     * list cursor and first row, the small menu's cursor, the build or
     * folder being worked on, a folder delete waiting for YES. */
    int bld_open, bld_step, bld_folder, bld_cur, bld_top, bld_act, bld_index, bld_delete_dir;
    /* the on-screen keyboard: what it names, the text, its length cap, the key in focus */
    int kb_target, kb_max, kb_x, kb_y;
    char kb_text[24];
    /* Sharing (UPLOAD / IMPORT through the relay, net_relay.h): the request
     * in flight, upload or import, its state (BSH_*), the code, a message,
     * and "an import landed: save on the next input". */
    void *share_req;
    int share_kind, share_state, share_dirty;
    char share_code[12], share_msg[96];
} garage_ui;

typedef struct garage_data {
    acr_gen1_hangar *hangar;
    const acr_gen1_catalog *cat;
    char (*names)[ACR_GEN1_PART_MAX][24];
    int have_pad;          /* a controller is connected (SP-MODERN needs one) */
    const demo_part_specs *specs;   /* the disc's type names and shop texts (may be NULL) */
    const uint8_t (*paint_default)[3];   /* CHANGE COLOR's DEFAULT: the disc's 4 colours (may be NULL) */
    acr_gen1_builds *builds;   /* the save's saved builds (NULL: no BUILDS window, e.g. a Rogue Arena run) */
} garage_data;

void garage_init(garage_ui *ui);
/* The EMBLEM page is open (a dropped PNG goes to garage_emblem_add). */
int  garage_emblem_open(const garage_ui *ui);
/* A picked or dropped PNG: imports it (emblem.h), puts it on the AC and
 * opens YOURS on it. GC_CHANGED when it worked (save). */
garage_command garage_emblem_add(garage_ui *ui, garage_data *d, const char *path);
/* Shows a line of text under the menus for a moment (SAVED. and so on). */
void garage_say(garage_ui *ui, const char *text);
/* Auto save off and the game has changes the save doesn't: the hangar menu
 * shows NOT SAVED until it is saved (main.c sets this each frame). */
void garage_set_unsaved(int on);
/* The hangar's status board screen on the HUD grid this frame (main.c,
 * draw_hangar_ac): the hub shows the AC's weapons and their specs there,
 * one after another (owner, 2026-12-24). */
void garage_hub_board(float x0, float y0, float x1, float y1);
/* Linked to a network partner: MULTIPLAYER shows SPLIT SCREEN, VERSUS, DISCONNECT. */
void garage_set_linked(int on);
/* Split screen's two hubs (step 5): MULTIPLAYER adds SCREENS and SOUND (above DISCONNECT),
 * each row's name with its choice and two lines for the details box. */
void garage_set_split_outputs(int on, const char *screen_name, const char *screen_info0, const char *screen_info1,
                              const char *sound_name, const char *sound_info0, const char *sound_info1);
/* The partner has an offer open: MULTIPLAYER adds JOIN PARTNER (above VERSUS). */
void garage_set_partner_offer(int on);
/* The pinned row's name (e.g. "> PARTNER: VERSUS [READY]"); "" = JOIN PARTNER. */
void garage_set_partner_pin(const char *name);
/* Straight into GARAGE > ASSEMBLY (player 2's garage from SPLIT SCREEN). */
void garage_open_assembly(garage_ui *ui, const garage_data *d);
garage_command garage_input(garage_ui *ui, garage_data *d, garage_action a);

/* Draws the menus on the HUD grid (480 high, `hud_w` wide). The 3D AC is
 * drawn by the caller; garage_view_rect gives where, in HUD units. */
void garage_draw(garage_ui *ui, const garage_data *d, float hud_w, int elapsed_ms);
/* What goes behind the 3D models (the hangar, ASSEMBLY's panels): call
 * before drawing them, then garage_draw after. */
void garage_draw_back(const garage_ui *ui, const garage_data *d, float hud_w);
void garage_view_rect(float hud_w, float *x, float *y, float *w, float *h);
/* Where this screen's AC goes (HUD units); 1 = the hangar main menu (the
 * AC stands on its gantry, seen from the front). */
/* PAINT > EDIT COLOR on one part: that part (ACR_GEN1_PAINT_HEAD..LEGS) for the preview to
 * zoom on; -1 otherwise (the whole AC). */
int  garage_paint_focus(const garage_ui *ui);
int  garage_view_rect_ui(const garage_ui *ui, float hud_w, float *x, float *y, float *w, float *h);
/* The screen is a CRT pop-up (ASSEMBLY, PARTS SHOP): draw the hangar room
 * first, then garage_draw_back dims it and puts the window over it. */
int  garage_over_hangar(const garage_ui *ui);
/* ASSEMBLY: the AC's part kinds (bits 1 << ACR_PART_*) to draw as the
 * selected slot's wireframe; 0 elsewhere. */
unsigned garage_wire_kinds(const garage_ui *ui);
/* ASSEMBLY: the part being looked at, shown turning on the right: its
 * models/menu folder ("head", "back"...) and number, and the box (HUD
 * units). 0 when there is none (NO EQUIP, or another screen). */
int garage_candidate_model(const garage_ui *ui, const garage_data *d, float hud_w, const char **kind, int *index,
                           float *x, float *y, float *w, float *h);
/* OPTIONAL PARTS shows the highlighted option's own model turning in a box
 * (HUD units) instead of the AC: its option bit, or -1 when the page isn't open. */
int garage_option_model(const garage_ui *ui, const garage_data *d, float hud_w,
                        float *x, float *y, float *w, float *h);

#endif
