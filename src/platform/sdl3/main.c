/* PC shell (SDL3), test build: one Gen 1 AC in an empty arena.
 *
 * The AC's stats and walking animation come from the player's own
 * acr-import output (folder given on the command line, or "import" next to
 * the program). Movement runs at Gen 1's 22 steps a second; drawing is
 * smoothed between steps at the screen's own rate. ACs are drawn from the
 * import's models (pieces, skeleton, joint animations); an import without
 * models gets a stand-in made of boxes.
 *
 * It opens in the garage (assembly, parts shop, AC TEST); AC TEST is the
 * test arena with the garage's build. The garage is saved as a readable
 * file in the user's data folder (ACR_SAVE=path picks another file).
 *
 *   armored-corer [import folder | disc.cue] [--legs N] [--booster N]
 *                 [--core N] [--arms N] [--gen N] [--back N] [--hand N] (Master of Arena
 *                 indices: these skip the garage and go straight to the test)
 *                 [--test]     straight to the test with the starting AC
 *                 [--credits N] credits for a new save (default 0, as the game)
 *                 [--tick N]  steps a second (default 60 for now; 22 = Gen 1)
 *
 * Netplay, 1v1 with rollback (each PC uses its own garage build):
 *                 --host [PORT]        host a match as player 1 (port 7777)
 *                 --join ADDR[:PORT]   join the host as player 2
 *                 --host-online        host over the internet: shows a mission briefing
 *                 --join-brief "TEXT"  join over the internet with player 1's briefing
 *                 --readback "TEXT"    (host, testing) enter player 2's read-back at once
 *                 --guest-port N       (testing) the joiner's own UDP port
 *                 [--stage N]          host: stage number (27 Green Silo, 39 Ocean
 *                                      Platform, 0 the open test floor)
 *                 [--net-delay N]      host: input delay in steps (default 1)
 *                 [--net-lag MS] [--net-jitter MS] [--net-loss PCT]
 *                                      testing: fake a bad connection (each way)
 *
 * With no import yet it asks for the disc: drop the .cue or .bin on the
 * window (or on the program) and it imports it next to the program. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../core/acr_clock.h"
#include "pref_path.h"
#include "save_loc.h"
#include "split_android.h"
#include "../../core/acr_gen1.h"
#include "../../core/acr_pools.h"
#include "../../core/acr_stick.h"
#include "demo_data.h"
#include "../../gen1/acr_gen1_custom.h"
#include "../../gen1/acr_gen1_roster.h"
#include "../../gen1/acr_gen1_pose.h"
#include "../../gen1/acr_gen1_ai.h"
#include "../../gen1/acr_gen1_arena.h"
#include "demo_model.h"
#include "demo_stage.h"
#include "demo_units.h"
#include "gen2_ac.h"
#include "gen2_garage.h"
#include "gen2_missions.h"
#include "acr_gen2_mrules.h"
#include "acr_gen2_link.h"
#include "acr_gen2_vs.h"
#include "acr_gen2_ai_link.h"
#include "acr_gen2_ext.h"
#include "acr_gen2_body.h"
#include "acr_gen2_acfile.h"
#include "../../model/acr_aim.h"
#include "garage.h"
#include "rogue.h"
#include "acr_gen1_rogue_mod.h"
#include "arena.h"
#include "missions.h"
#include "wingmen.h"
#include "controls.h"
#include "aim_assist.h"
#include "settings.h"
#include "update.h"
#include "net_relay.h"
#include "ranker.h"
#include "../../net/acr_replay.h"
#include "../../net/acr_emblem_wire.h"
#include "mail.h"
#include "career.h"
#include "results.h"
#include "raven_news.h"
#include "ai_pilot.h"
#include "ac1_workbench.h"
#include "music.h"
#include "ambience.h"
#include "atmos.h"
#include "skylife.h"
#include "beacons.h"
#include "weather.h"
#include "battle_hud.h"
#include "fight_intro.h"
#include "fight_replay.h"   /* watching a fight again (docs/REPLAYS.md) */
#include "fight_cam.h"
#include "end_cam.h"
#include "photo_filter.h"
#include "mission_intro.h"
#include "hud_look.h"
#include "battle_warn.h"
#include "rumble.h"
#include "fx.h"
#include "sfx.h"
#include "rogue_sound.h"

/* HUD framing: the PS1's 4:3 layout in the middle (default) or spread to a
 * wide screen's edges (F9 / --hud-wide). */
static int g_hud_frame = BATTLE_HUD_FRAME_43;
static int g_hud_frame_arg;   /* --hud-wide given: it wins over SETTINGS > VIDEO */
#include "net_link.h"
#include "acr_invite.h"
#include "acr_msg.h"
#include "net_menu.h"
#include "partner_gate.h"
#include "stage_preview.h"
#include "save_list.h"
#include "ui_style.h"
#include "hangar3d.h"
#include "net_brief_ui.h"
#include "net_lobby.h"
#include "quick_match.h"
#include "../../net/acr_rollback.h"
#include "../../net/acr_hostrun.h"
#include "net_party.h"

/* Netplay (--host / --join): a 1v1 over the network with rollback
 * (src/net/acr_rollback.h). Each PC shows its own player full screen. */
static int g_net;                         /* 1 while in an online match */
static int g_net_cmd;                     /* --host (1) or --join (2) on the command line */
static int g_net_host;                    /* this PC hosts (player 1) */
static int g_net_port = NET_PORT_DEFAULT;
static const char *g_net_join;            /* the host's address */
static int g_net_delay = 1;               /* input delay in steps (host decides) */
static int g_net_lag, g_net_jitter, g_net_loss;   /* testing: fake bad connection */
static int g_test_boundary;               /* AC TEST: F8's test boundary in place of the stage's own boxes */
static int g_net_stage = -1;              /* host: --stage N (-1: ACR_STAGE or Green Silo) */
static int g_big, g_big_teams;            /* testing: --big N [--teams T]: N ACs (3-16) on T teams, all AI but you (2026-12-12) */
/* Big matches online (host-run, net_party.h, docs/BIG-MATCHES.md): up to 16
 * PCs, the AI in the empty seats. --party-host [port] / --party-join ADDR,
 * --party-acs N (ACs in the match, players + AI), --teams T, --stage N. */
static int g_party_cmd;                   /* 1 host, 2 join (command line) */
static const char *g_party_join;
static int g_party_port, g_party_acs = 16;
static char g_party_mission[NET_PARTY_MISSION];   /* host: --party-mission ID / NETWORK's MODE: a co-op mission ("" versus) */
static int g_party_vs;                             /* host: --party-versus / MODE's VS entries: that mission players against players */
static int g_party;                       /* 1 while in a big online match (with g_net) */
static int g_party_wings, g_party_side;   /* co-op: AI wingmen in empty seats (fighters players..side-1), the players' side */
static char g_party_wing_name[4][32];     /* "PILOT (AI)" */
static int g_net_coop;                    /* host: --coop N, co-op against N AI ACs (0 = VS) */
static int g_net_online;                  /* --host-online / --join-brief: over the internet with briefing codes */
static const char *g_net_brief;           /* --join-brief "TEXT": player 1's briefing */
static const char *g_net_lobby;           /* --join-lobby ID: an open lobby (net_lobby.h) */
static const char *g_net_readback;
static int g_net_guest_port;              /* --guest-port N: the guest's own port (testing) */        /* --readback "TEXT": host enters player 2's read-back (testing) */
static int g_part_args;                   /* parts were given on the command line */
#include "acr_import.h"
#include "disc_pick.h"
#include "emblem.h"
#include "title.h"
#include "stage_list.h"
#include "tutorial.h"
#include "replay_file.h"
#include "../../gen1/acr_gen1_eac.h"
#include "replay_list.h"
#include "challenges.h"
#include "../../render/acr_render.h"
#include "../../render/acr_light.h"

/* HUD grid of the view being drawn: 480 high, width set by its shape. */
static float g_vw = 640, g_vh = 480;
#define ARENA  20000          /* half width, world units */

/* ---------------- input ---------------- */

static SDL_Gamepad *open_first_gamepad(void) {
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    SDL_Gamepad *pad = (ids && count > 0) ? SDL_OpenGamepad(ids[0]) : NULL;
    SDL_free(ids);
    return pad;
}

/* Strafe with both sides held: the side pressed last wins, and letting it
 * go hands back to the side still held. Holding R1 and tapping L1 flips
 * the strafe for as long as L1 is down (the Gen 1 dodge players lean on,
 * strongest on light legs). One state per player slot. */
static int8_t g_strafe_last[2];
static int8_t strafe_pick(int slot, int left, int right) {
    int8_t *last = &g_strafe_last[slot & 1];
    static int prev_l[2], prev_r[2];
    const int s = slot & 1;
    if (left && !prev_l[s]) *last = -1;
    if (right && !prev_r[s]) *last = 1;
    prev_l[s] = left; prev_r[s] = right;
    if (left && right) return *last ? *last : 1;
    return (int8_t)(right - left);
}

static acr_gen1_input read_pads(SDL_Gamepad *pad, int keyboard, int slot);

/* MOUSE AIM (docs/KEYBOARD-MOUSE.md): set by a fight frame that wants the
 * mouse (player 1 flying, not paused, not SP-MODERN); the next frame's
 * controls_mouse_grab holds the pointer then, and gives it back otherwise. */
static int g_mouse_frame;

/* The keyboard player's mouse: it turns and tilts the view as Dual
 * Analog's right stick would (the same bytes, so replays and netplay keep
 * it), unless a key, the d-pad or a stick already turns / tilts. */
static void mouse_apply(acr_gen1_input *in) {
    static Uint64 last;
    const Uint64 now = SDL_GetTicksNS();
    const float dt = last ? (float)(now - last) / 1e9f : 1.0f / 60.0f;
    last = now;
    int8_t rx, ry;
    controls_mouse_take(dt, &rx, &ry);
    if (rx && !in->turn) { in->turn = (int8_t)(rx > 0 ? 1 : -1); in->stick_rx = rx; }
    if (ry && !in->look) { in->look = (int8_t)(ry > 0 ? 1 : -1); in->stick_ry = ry; }
}

static acr_gen1_input read_input(SDL_Gamepad *pad, int keyboard, int slot) {
    acr_gen1_input in = read_pads(pad, keyboard, slot);
    if (keyboard) mouse_apply(&in);
    return in;
}

/* [Gen2] B1: R3 is OVER BOOST for a player flying an AC2 AC (main.c
 * gen2_pilot_ob_button), so its click doesn't level the sight then.
 * B4: a bit per player (bit 0 player 1, bit 1 player 2: split screen). */
static int g_r3_overboost;

static acr_gen1_input read_pads(SDL_Gamepad *pad, int keyboard, int slot) {
    acr_gen1_input in = { 0 };
    int str_l = 0, str_r = 0;
    if (keyboard) {
    /* The keys as mapped on the CONTROLS page (controls.c). */
    in.move = (int8_t)(controls_key_held(CK_FORWARD) - controls_key_held(CK_BACKWARD));
    in.turn = (int8_t)(controls_key_held(CK_TURN_R) - controls_key_held(CK_TURN_L));
    str_l = controls_key_held(CK_STRAFE_L);
    str_r = controls_key_held(CK_STRAFE_R);
    in.boost = (uint8_t)controls_key_held(CK_BOOST);
    {
        const int up = controls_key_held(CK_LOOK_UP), down = controls_key_held(CK_LOOK_DOWN);
        in.look = (int8_t)(up && down ? 2 : up - down);
    }
    }
    if (pad && controls_dual_analog(slot)) {
        /* Dual Analog (docs/DUAL-ANALOG.md): the left stick walks and
         * strafes, the right stick turns and tilts the view, each by how
         * far it is pushed (the sim scales by the stick bytes). The
         * directions are the sticks' 8-way buttons; the d-pad and the
         * mapped strafe / tilt buttons still work, as a full push. */
        const acr_stick l = acr_stick_shape(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX),
                                            -SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY));
        const acr_stick r = acr_stick_shape(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX),
                                            -SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY));
        int lsx, lsy, rsx, rsy;
        acr_stick_dirs(l, &lsx, &lsy);
        acr_stick_dirs(r, &rsx, &rsy);
        in.stick_lx = l.x; in.stick_ly = l.y; in.stick_rx = r.x; in.stick_ry = r.y;
        if (lsy) in.move = (int8_t)lsy;
        if (rsx) in.turn = (int8_t)rsx;
        if (lsx < 0) str_l = 1;
        if (lsx > 0) str_r = 1;
        const int du = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP), dd = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        const int dl = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT), dr = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        if (du || dd) { in.move = (int8_t)(du ? 1 : -1); in.stick_ly = (int8_t)(du ? 127 : -127); }
        if (dl || dr) { in.turn = (int8_t)(dr ? 1 : -1); in.stick_rx = (int8_t)(dr ? 127 : -127); }
        const int bl = controls_held(pad, slot, CT_STRAFE_L), br = controls_held(pad, slot, CT_STRAFE_R);
        if (bl) str_l = 1;
        if (br) str_r = 1;
        if (controls_held(pad, slot, CT_BOOST)) in.boost = 1;
        const int lt = controls_held(pad, slot, CT_LOOK_UP), rt = controls_held(pad, slot, CT_LOOK_DOWN);
        /* R3 (owner, 2026-11-30): a click levels the sight. The sim levels
         * while look is 2 (as L2 + R2 on CLASSIC), so a click keeps it at 2
         * long enough to come level from the furthest tilt (751 / 170 a
         * tick, about a quarter second); tilting the view again ends it. */
        static Uint64 level_until[2];
        static int r3_was[2];
        const int r3 = !(g_r3_overboost >> (slot & 1) & 1) && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
        const Uint64 now_ = SDL_GetTicks();
        if (r3 && !r3_was[slot & 1]) level_until[slot & 1] = now_ + 400;
        r3_was[slot & 1] = r3;
        /* The click wins over the stick's own up / down (community report,
         * 2026-12-03: a stick is rarely dead centre while it is clicked, and
         * any push cancelled the levelling): held, or for its 400 ms, the
         * view comes level; the stick tilts it again after. The look
         * buttons still end it at once. */
        if (lt || rt) level_until[slot & 1] = 0;
        if (lt || rt) { in.look = (int8_t)(lt && rt ? 2 : lt - rt); in.stick_ry = (int8_t)(in.look == 1 ? 127 : in.look == -1 ? -127 : 0); }
        else if (r3 || now_ < level_until[slot & 1]) { in.look = 2; in.stick_ry = 0; }
        else if (rsy) in.look = (int8_t)rsy;
        in.strafe = strafe_pick(slot, str_l, str_r);
        /* A strafe button (or both held) is a full push its own way. */
        if (bl || br || (in.strafe && (!in.stick_lx || (in.stick_lx > 0) != (in.strafe > 0)))) in.stick_lx = (int8_t)(in.strafe * 127);
        /* Keyboard keys on player 1's pad count as full pushes too. */
        if (keyboard && in.move && !lsy && !du && !dd) in.stick_ly = (int8_t)(in.move * 127);
        if (keyboard && in.turn && !rsx && !dl && !dr) in.stick_rx = (int8_t)(in.turn * 127);
        return in;
    }
    if (pad) {
        const int lx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
        const int ly = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        const int rx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX);
        const int dead = 12000;
        if (ly < -dead || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)) in.move = 1;
        if (ly > dead || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)) in.move = -1;
        if (lx < -dead || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT)) in.turn = -1;
        if (lx > dead || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) in.turn = 1;
        /* The buttons as mapped on the CONTROLS page (controls.c). */
        if (controls_held(pad, slot, CT_STRAFE_L) || rx < -dead) str_l = 1;
        if (controls_held(pad, slot, CT_STRAFE_R) || rx > dead) str_r = 1;
        if (controls_held(pad, slot, CT_BOOST)) in.boost = 1;
        /* Tilt the view up / down (L2 / R2 as standard); both together: back to level. */
        const int lt = controls_held(pad, slot, CT_LOOK_UP);
        const int rt = controls_held(pad, slot, CT_LOOK_DOWN);
        if (lt || rt) in.look = (int8_t)(lt && rt ? 2 : lt - rt);
    }
    in.strafe = strafe_pick(slot, str_l, str_r);
    return in;
}

/* Modern controls (the SP-MODERN option): a twin-stick controller is
 * required, laid out after Armored Core VI's Type A, with Gen 1's weapons
 * (one selected at a time, switched with triangle):
 *   left stick   move and strafe        right stick  turn and tilt the view
 *   cross        jump; hold to rise while the boost toggle is on
 *   L1           boost toggle (the only ground boost) square  quick boost
 *   R2           fire the selected weapon            L2      blade
 *   triangle     switch weapon                       R3      hard lock
 *   d-pad down   view back to level
 * The keyboard does nothing for a modern pilot. Presses (circle, square,
 * R3, L2) come from the events / modern_poll, not from here. */
static acr_gen1_input read_modern(SDL_Gamepad *pad, int cruise) {
    acr_gen1_input in = { 0 };
    if (!pad) return in;
    const int dead = 12000;
    const int lx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), ly = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    const int rx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX), ry = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY);
    in.move = (int8_t)(ly < -dead ? 1 : ly > dead ? -1 : 0);
    in.strafe = (int8_t)(lx < -dead ? -1 : lx > dead ? 1 : 0);
    in.turn = (int8_t)(rx < -dead ? -1 : rx > dead ? 1 : 0);
    in.look = (int8_t)(ry < -dead ? 1 : ry > dead ? -1 : 0);
    if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)) in.look = 2;
    in.boost = (uint8_t)SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH);
    in.cruise = (uint8_t)(cruise != 0);
    return in;
}

/* ---------------- the 3D view ----------------
 * Scenes are built on the CPU each frame: faces lit like the PS1 (flat,
 * per face, acr_light.h), then drawn by the renderer with depth and fog. */

typedef struct vec3 { float x, y, z; } vec3;
static vec3 v3(float x, float y, float z) { vec3 v = { x, y, z }; return v; }

#define MAX_TRIS  (4096 * 3)
#define MAX_LINES (1024 * 2)
static acr_vtx g_tris[MAX_TRIS], g_lines[MAX_LINES];
static int g_tri_count, g_line_count;
static acr_lighting g_light;
/* The light the AC being drawn takes (draw_ac): g_light, or with
 * SETTINGS > GRAPHICS > AC LIGHTING on, the light of the stage's area
 * around it (demo_stage_light), as the disc's AC draw does. */
static acr_lighting g_ac_lit;
/* FLASH LIGHTS (2026-12-07): this view's flashes as points of light,
 * taken just before the fight's ACs are drawn (0 elsewhere). */
static fx_light g_flash[8];
static int g_flash_n;

static acr_vtx vtx(vec3 p, const uint8_t c[3]) {
    acr_vtx o = { p.x, p.y, p.z, c[0], c[1], c[2], 255, 0, 0 };
    return o;
}

static void line3(vec3 a, vec3 b, uint8_t r, uint8_t g, uint8_t bl) {
    if (g_line_count + 2 > MAX_LINES) return;
    const uint8_t c[3] = { r, g, bl };
    g_lines[g_line_count++] = vtx(a, c);
    g_lines[g_line_count++] = vtx(b, c);
}

/* A box turned by yaw about y; colour 0..1 like before. */
static void add_box(vec3 centre, float yaw, vec3 half, float cr, float cg, float cb) {
    const float s = sinf(yaw), co = cosf(yaw);
    vec3 corner[8];
    for (int i = 0; i < 8; ++i) {
        const float lx = (i & 1) ? half.x : -half.x, ly = (i & 2) ? half.y : -half.y,
                    lz = (i & 4) ? half.z : -half.z;
        /* local x right, z forward -> world (forward = (sin, cos), right = (cos, -sin)) */
        corner[i] = v3(centre.x + lx * co + lz * s, centre.y + ly, centre.z - lx * s + lz * co);
    }
    static const int quads[6][4] = { {0,1,3,2}, {4,6,7,5}, {0,4,5,1}, {2,3,7,6}, {0,2,6,4}, {1,5,7,3} };
    /* local normals: -z, +z, -y, +y, -x, +x */
    static const float normal[6][3] = { {0,0,-1}, {0,0,1}, {0,-1,0}, {0,1,0}, {-1,0,0}, {1,0,0} };
    const uint8_t base[3] = { (uint8_t)(cr * 255), (uint8_t)(cg * 255), (uint8_t)(cb * 255) };
    for (int f = 0; f < 6 && g_tri_count + 6 <= MAX_TRIS; ++f) {
        const float nx = normal[f][0] * co + normal[f][2] * s, ny = normal[f][1],
                    nz = -normal[f][0] * s + normal[f][2] * co;
        uint8_t c[3];
        acr_light_color(&g_light, (int32_t)(nx * 4096), (int32_t)(ny * 4096), (int32_t)(nz * 4096),
                        base[0], base[1], base[2], c);
        const int *q = quads[f];
        g_tris[g_tri_count++] = vtx(corner[q[0]], c);
        g_tris[g_tri_count++] = vtx(corner[q[1]], c);
        g_tris[g_tri_count++] = vtx(corner[q[2]], c);
        g_tris[g_tri_count++] = vtx(corner[q[0]], c);
        g_tris[g_tri_count++] = vtx(corner[q[2]], c);
        g_tris[g_tri_count++] = vtx(corner[q[3]], c);
    }
}

static void flush_scene(void) {
    if (g_line_count) acr_render_lines(g_lines, g_line_count);
    if (g_tri_count) acr_render_tris(g_tris, g_tri_count, 0);
    g_tri_count = g_line_count = 0;
}

/* Stand-in AC, about 700 units tall, facing +z locally. */
static void add_ac(vec3 p, float yaw, float crouch, int enemy) {
    const float s = sinf(yaw), co = cosf(yaw);
    #define AT(lx, ly, lz) v3(p.x + (lx) * co + (lz) * s, p.y + (ly), p.z - (lx) * s + (lz) * co)
    #define BODY  (enemy ? 0.55f : 0.62f), (enemy ? 0.35f : 0.66f), (enemy ? 0.35f : 0.70f)
    #define TRIM  (enemy ? 0.85f : 0.95f), (enemy ? 0.2f : 0.62f), (enemy ? 0.2f : 0.15f)
    #define DARK  0.30f, 0.33f, 0.36f
    const float leg_h = 340.0f - crouch;
    add_box(AT(-120, leg_h * 0.5f, 0), yaw, v3(55, leg_h * 0.5f, 70), DARK);
    add_box(AT(120, leg_h * 0.5f, 0), yaw, v3(55, leg_h * 0.5f, 70), DARK);
    add_box(AT(0, leg_h + 140, 0), yaw, v3(200, 140, 150), BODY);           /* core */
    add_box(AT(0, leg_h + 330, 40), yaw, v3(75, 50, 80), TRIM);             /* head */
    add_box(AT(-270, leg_h + 170, 30), yaw, v3(55, 110, 70), BODY);         /* arms */
    add_box(AT(270, leg_h + 170, 30), yaw, v3(55, 110, 70), BODY);
    add_box(AT(270, leg_h + 90, 190), yaw, v3(30, 30, 140), DARK);          /* rifle */
    add_box(AT(-110, leg_h + 300, -150), yaw, v3(60, 70, 60), TRIM);        /* back units */
    add_box(AT(110, leg_h + 300, -150), yaw, v3(60, 70, 60), TRIM);
    #undef AT
    #undef BODY
    #undef TRIM
    #undef DARK
}

/* Each player's model, reloaded when their build changes. Player 2 gets
 * its own colours (made-up numbers, 0..63 per channel) so the two differ. */
static demo_model g_model[ACR_GEN1_MAX_FIGHTERS];
static int g_model_parts[ACR_GEN1_MAX_FIGHTERS][SLOT_COUNT], g_model_set[ACR_GEN1_MAX_FIGHTERS];   /* -1 each: fighters_arrays_init */
static const uint8_t k_colours_p2[4][3] = { { 46, 12, 10 }, { 18, 18, 20 }, { 52, 44, 16 }, { 10, 10, 12 } };
/* Co-op's computer ACs (fighters 2 and 3): dark grey and red, made-up too. */
static const uint8_t k_colours_ai[4][3] = { { 22, 22, 24 }, { 40, 8, 8 }, { 34, 34, 36 }, { 8, 8, 10 } };

/* Aiming (acr_aim.h): each player's aim table and angles, set from the
 * battle before drawing, and the eased joints. */
static int g_aim_table[ACR_GEN1_MAX_FIGHTERS];   /* -1 each: fighters_arrays_init */
/* The per-fighter tables that start at -1 (they had { -1, -1, -1, -1 } with
 * four fighters; 16 since 2026-12-12). Called once at the start of main. */
static void fighters_arrays_init(void) {
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) g_model_set[k] = g_aim_table[k] = -1;
}
/* Where each AC's current weapon fires from, as drawn (see draw_aimed). */
static unsigned g_muzzle_parts[ACR_GEN1_MAX_FIGHTERS];
static struct { int ok; float p[3]; } g_muzzle[ACR_GEN1_MAX_FIGHTERS];
/* The current weapon's own barrels as drawn (acr_gen1_weapon.barrel): which
 * part they are on (mount, back_side; mount 255: none) and where. */
static struct { uint8_t mount, back_side; unsigned mask; float p[4][3]; } g_barrel[ACR_GEN1_MAX_FIGHTERS];
static int16_t g_aim[ACR_GEN1_MAX_FIGHTERS][3];
static struct { acr_aim_state st; Uint64 last_ns; int ok; } g_aiming[ACR_GEN1_MAX_FIGHTERS];

/* Rogue Arena paints both ACs (the run's colours, the opponent's own). */
static int g_paint_on[ACR_GEN1_MAX_FIGHTERS];
static uint8_t g_paint[ACR_GEN1_MAX_FIGHTERS][4][3], g_model_paint[ACR_GEN1_MAX_FIGHTERS][4][3];
static int g_model_paint_on[ACR_GEN1_MAX_FIGHTERS];
/* The player's own AC (fighter 0 when nothing else paints it): CHANGE
 * COLOR's per-part paint from the garage. */
static acr_gen1_hangar g_hangar;
static acr_gen1_builds g_builds;   /* the save's saved builds (GARAGE > ASSEMBLY > BUILDS, docs/BUILDS.md) */
static uint8_t g_model_hangar_paint[4][4][3];
static int g_model_hangar_painted;
static int g_hangar_fighter;   /* which fighter flies the garage's AC (online: your own player) */
/* The other ACs' shoulder emblems for the fight in hand (the fight's
 * emblem[]); the garage's AC always wears the hangar's (emblem.h). */
static uint32_t g_fight_emblem[ACR_GEN1_MAX_FIGHTERS];
/* Online, the other players' emblems as their own PCs sent them (2026-12-15,
 * user: "players can see each other's custom emblems"; acr_emblem_wire.h):
 * fighter k wears g_net_emblem[k] (0: bare) when bit k of g_net_emblem_on is
 * set. net_emblems_tick sets both every frame. */
static uint32_t g_net_emblem[ACR_GEN1_MAX_FIGHTERS];
static uint32_t g_net_emblem_on;

static char g_part_names[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX][24];   /* tentative; set at start, below */
/* XCL-01 cores: one centred booster (demo_model_single_booster). */
static int core_single_booster(const int parts[SLOT_COUNT]) {
    const int c = parts[SLOT_CORE];
    return c >= 0 && c < ACR_GEN1_PART_MAX && demo_core_single_booster(g_part_names[ACR_GEN1_CAT_CORE][c]);
}
/* Online: each player's own paint, sent over the link (net_link.h NET_PAINT),
 * so both PCs draw both ACs in their pilots' colours (2026-11-30: one showed
 * the default colours, the other the test ACs'). 1 = in use for that fighter. */
static int g_net_paint_on[ACR_GEN1_MAX_FIGHTERS];   /* (16: big matches, 2026-12-12) */
static uint8_t g_net_paint[ACR_GEN1_MAX_FIGHTERS][4][4][3];
static void refresh_model(int who, const char *dir, const int parts[SLOT_COUNT], int set) {
    if (g_net_paint_on[who]) {
        static uint8_t loaded[ACR_GEN1_MAX_FIGHTERS][4][4][3];
        static int loaded_set[ACR_GEN1_MAX_FIGHTERS] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
        _Static_assert(ACR_GEN1_MAX_FIGHTERS == 16, "one -1 a fighter above");
        if (g_model_set[who] == set && loaded_set[who] == set && !memcmp(g_model_parts[who], parts, sizeof g_model_parts[who]) &&
            !memcmp(loaded[who], g_net_paint[who], sizeof loaded[who]))
            return;
        g_aiming[who].ok = 0;
        demo_model_free(&g_model[who]);
        demo_model_load_paint(dir, set, parts, (const uint8_t (*)[4][3])g_net_paint[who], &g_model[who]);
        if (core_single_booster(parts)) demo_model_single_booster(&g_model[who]);
        memcpy(g_model_parts[who], parts, sizeof g_model_parts[who]);
        memcpy(loaded[who], g_net_paint[who], sizeof loaded[who]);
        ui_transition_busy(SDL_GetTicks());
        g_model_set[who] = set; loaded_set[who] = set;
        g_model_paint_on[who] = -1;   /* the offline path reloads after the match */
        uint8_t rgb[4][3];
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 3; ++k) rgb[i][k] = (uint8_t)(g_net_paint[who][0][i][k] > 63 ? 255 : g_net_paint[who][0][i][k] * 4);
        fx_set_chip_colours(who, (const uint8_t (*)[3])rgb, 4);
        return;
    }
    const int hangar_paint = who == g_hangar_fighter && !g_paint_on[who] && !g_part_args;
    if (g_model_set[who] == set && !memcmp(g_model_parts[who], parts, sizeof g_model_parts[who]) &&
        g_model_paint_on[who] == g_paint_on[who] && (!g_paint_on[who] || !memcmp(g_model_paint[who], g_paint[who], sizeof g_paint[who])) &&
        (who != g_hangar_fighter || (g_model_hangar_painted == hangar_paint &&
                      (!hangar_paint || !memcmp(g_model_hangar_paint, g_hangar.paint, sizeof g_model_hangar_paint)))))
        return;
    g_aiming[who].ok = 0;
    demo_model_free(&g_model[who]);
    g_model_paint_on[who] = g_paint_on[who];
    memcpy(g_model_paint[who], g_paint[who], sizeof g_paint[who]);
    if (who == g_hangar_fighter) { g_model_hangar_painted = hangar_paint; memcpy(g_model_hangar_paint, g_hangar.paint, sizeof g_model_hangar_paint); }
    if (hangar_paint) demo_model_load_paint(dir, set, parts, (const uint8_t (*)[4][3])g_hangar.paint, &g_model[who]);
    else demo_model_load(dir, set, parts, g_paint_on[who] ? (const uint8_t (*)[3])g_paint[who]
                                          : who >= 2 ? k_colours_ai : who ? k_colours_p2 : NULL, &g_model[who]);
    if (core_single_booster(parts)) demo_model_single_booster(&g_model[who]);
    memcpy(g_model_parts[who], parts, sizeof g_model_parts[who]);
    g_model_set[who] = set;
    ui_transition_busy(SDL_GetTicks());   /* the loading card waits for the models */
    {   /* the debris chips come off in the AC's paint (0..63 a channel) */
        const uint8_t (*c)[3] = hangar_paint ? (const uint8_t (*)[3])g_hangar.paint[0]
                              : g_paint_on[who] ? (const uint8_t (*)[3])g_paint[who]
                              : who >= 2 ? k_colours_ai : who ? k_colours_p2 : NULL;
        uint8_t rgb[4][3];
        for (int i = 0; c && i < 4; ++i)
            for (int k = 0; k < 3; ++k) rgb[i][k] = (uint8_t)(c[i][k] > 63 ? 255 : c[i][k] * 4);
        fx_set_chip_colours(who, (const uint8_t (*)[3])rgb, c ? 4 : 0);
    }
}

/* Which animation to show and how far into it. The sim runs the walking
 * animations (their root motion moves the AC) and the jump take-off; the
 * rest are poses the game picks over the movement (acr_gen1_pose: by
 * direction in the air, boosting and sliding; turning; landing; the blade
 * swing). Shown at the game's 22 ticks a second from when each began.
 * Firing has no body animation of its own: it plays on a second layer
 * over the aim (g_look's firing, acr_aim_layer). */
static int g_swinging[ACR_GEN1_MAX_FIGHTERS];      /* set from the battle before drawing */
static acr_gen1_input g_in[ACR_GEN1_MAX_FIGHTERS];   /* each AC's latest input, for the poses */
static struct { int shown; Uint64 since; } g_pose[ACR_GEN1_MAX_FIGHTERS];
/* More of each fighter's state the poses need (set with g_swinging):
 * - air_swing: the swing is an air slash (animation 47);
 * - stagger, hit_seq / hit_side / hit_air: the flinch (37-40, air 41-44);
 * - kneel_on, kneel_tick: the cannon stance, its frame time from the
 *   battle's stance clocks (acr_gen1_kneel_tick), kneel_anim 45 or 46;
 * - drive_walk, walk_rate: four-legged / caterpillar legs, and their speed
 *   over the top speed (their walking loop's pace follows it);
 * - wrecked: AP 0. The game stops the AC's state update then (VS
 *   0x800828BC skips to its end while +0x49 is not 255) and starts no
 *   animation: the wreck keeps the pose it was drawn in while it blows up.
 * - firing, layer_since, layer_hold: the firing layer (the recoil): 1 +
 *   the layer of the shot's post-shot hold (the weapon's hold - 7: detail
 *   +4, +1 in the right back slot), 0 none; the battle ticks since the
 *   shot, and the hold it started with (a bigger hold_left than last seen
 *   = a new shot). layer_frac: how far the drawn AC is into its tick. */
static struct {
    int air_swing, stagger, kneel_on, kneel_anim, drive_walk, wrecked;
    float kneel_tick, walk_rate;
    uint8_t hit_seq, hit_side, hit_air;
    int firing;
    uint16_t layer_since, layer_hold, layer_seen;
    float layer_frac;
} g_look[ACR_GEN1_MAX_FIGHTERS];
static struct { uint8_t seq; int anim; Uint64 since; int live; } g_hit[ACR_GEN1_MAX_FIGHTERS];
static struct { float phase; Uint64 last_ns; } g_walk[ACR_GEN1_MAX_FIGHTERS];

static unsigned anim_ticks(const demo_model *m, int a) {
    const acr_anim *an = &m->anims.anim[a];
    unsigned total = 0;
    for (int f = 0; f + 1 < an->frames; ++f) total += m->anims.frame[an->first_frame + f].hold ? m->anims.frame[an->first_frame + f].hold : 1;
    return total;
}

/* A pose this animation set lacks: the nearest one it has. */
static int pose_or_fallback(const demo_model *m, int want) {
    if (m->anims.anim[want].frames) return want;
    if (want >= ACR_GEN1_SHOW_RISE && want <= ACR_GEN1_SHOW_AIR_BR && m->anims.anim[ACR_GEN1_SHOW_AIR].frames)
        return ACR_GEN1_SHOW_AIR;
    if (want > ACR_GEN1_SHOW_BOOST_FWD && want <= ACR_GEN1_SHOW_BOOST_BR && m->anims.anim[ACR_GEN1_SHOW_BOOST_FWD].frames)
        return ACR_GEN1_SHOW_BOOST_FWD;
    return ACR_GEN1_ANIM_IDLE;
}

static int shown_anim(int who, const acr_gen1_ac *ac, const demo_model *m, float *tick, int *loop) {
    *tick = (float)ac->anim_frame;
    *loop = ac->anim != ACR_GEN1_ANIM_IDLE && ac->anim != ACR_GEN1_ANIM_JUMP;
    const acr_anim *jump = &m->anims.anim[ACR_GEN1_ANIM_JUMP];
    /* the swing plays out after the lunge */
    const int blade_left = g_pose[who].shown == ACR_GEN1_SHOW_BLADE &&
        (SDL_GetTicks() - g_pose[who].since) * 22 / 1000 < m->anims.anim[ACR_GEN1_SHOW_BLADE].ticks;
    int want = acr_gen1_pose_shown_legs(ac, g_in[who], g_swinging[who] || blade_left,
                                        jump->frames ? jump->ticks : 0, g_look[who].drive_walk);
    const Uint64 now_ns = SDL_GetTicksNS();
    /* Hit flinch: starts on each stunning hit, shows while the stun holds
     * the controls, and plays out while the AC just stands (the game keeps
     * the hit state until the animation ends; ours gives the controls back
     * with the stun, so anything else the AC does takes over). */
    if (g_look[who].hit_seq != g_hit[who].seq) {
        g_hit[who].seq = g_look[who].hit_seq;
        g_hit[who].anim = acr_gen1_hit_anim(g_look[who].hit_side, g_look[who].hit_air);
        g_hit[who].since = now_ns;
        g_hit[who].live = m->anims.anim[g_hit[who].anim].frames != 0;
    }
    if (g_hit[who].live) {
        const float ht = (float)(now_ns - g_hit[who].since) * 22.0f / 1e9f;
        const int air_hit = g_hit[who].anim >= ACR_GEN1_SHOW_AIR_HIT_FRONT;
        const int calm = want == ACR_GEN1_ANIM_IDLE || want == ACR_GEN1_SHOW_TURN;
        if (g_look[who].stagger || (!air_hit && calm && ht < (float)anim_ticks(m, g_hit[who].anim) + 1.0f)) {
            *loop = 0; *tick = ht;
            g_pose[who].shown = g_hit[who].anim; g_pose[who].since = g_hit[who].since / 1000000ull;
            return g_hit[who].anim;
        }
        g_hit[who].live = 0;
    }
    /* Cannon stance: the kneel down, held, and back up (played backwards),
     * timed by the battle's stance clocks so it ends when the stance does. */
    if (g_look[who].kneel_on && m->anims.anim[g_look[who].kneel_anim].frames) {
        *loop = 0; *tick = g_look[who].kneel_tick;
        g_pose[who].shown = g_look[who].kneel_anim;
        return g_look[who].kneel_anim;
    }
    /* Four legs / caterpillars have no ground-boost poses (48-55): boosting
     * along the ground keeps their walking pose. */
    if (g_look[who].drive_walk && want >= ACR_GEN1_SHOW_BOOST_FWD && want <= ACR_GEN1_SHOW_BOOST_BR &&
        !m->anims.anim[want].frames && ac->anim != ACR_GEN1_ANIM_JUMP && m->anims.anim[ac->anim].frames)
        want = ac->anim;
    /* Air slash: its own animation (47) when the set has it. */
    if (want == ACR_GEN1_SHOW_BLADE && g_look[who].air_swing && m->anims.anim[ACR_GEN1_SHOW_AIR_SLASH].frames)
        want = ACR_GEN1_SHOW_AIR_SLASH;
    if (want == ac->anim && g_look[who].drive_walk && ac->anim != ACR_GEN1_ANIM_IDLE && ac->anim != ACR_GEN1_ANIM_JUMP &&
        m->anims.anim[want].frames) {
        /* Four legs / caterpillars: no root motion, so the loop's pace
         * follows the AC's speed (a full-speed walk = the game's frame a
         * tick). Presentation only. */
        float dt = g_walk[who].last_ns ? (float)(now_ns - g_walk[who].last_ns) * 22.0f / 1e9f : 0.0f;
        if (dt > 4.0f) dt = 4.0f;
        if (g_pose[who].shown != want) g_walk[who].phase = 0.0f;
        g_walk[who].phase += dt * g_look[who].walk_rate;
        g_walk[who].last_ns = now_ns;
        const float total = (float)(anim_ticks(m, want) + 1u);
        g_walk[who].phase = fmodf(g_walk[who].phase, total);
        g_pose[who].shown = want;
        *tick = g_walk[who].phase;
        return want;
    }
    g_walk[who].last_ns = now_ns;
    if (want == ac->anim) {
        /* The sim's walking advances a frame each Gen 1 tick (22 a second)
         * at any step rate; draw the frame the shown position is in (plus
         * how far into it), so the legs match the ground. */
        g_pose[who].shown = want;
        float t = acr_gen1_walk_frame(ac);
        const acr_anim *a = &m->anims.anim[want];
        if (*loop && a->frames) {
            unsigned total = 0;
            for (int f = 0; f < a->frames; ++f) total += m->anims.frame[a->first_frame + f].hold ? m->anims.frame[a->first_frame + f].hold : 1;
            t = fmodf(t, (float)total);
        }
        *tick = t;
        return want;
    }
    *loop = 0;
    want = pose_or_fallback(m, want);
    if (g_pose[who].shown != want) { g_pose[who].shown = want; g_pose[who].since = SDL_GetTicks(); }
    *tick = (float)(SDL_GetTicksNS() - g_pose[who].since * 1000000ull) * 22.0f / 1e9f;
    return want;
}

/* Animation playback: 1 = smooth (poses ease into each other between the
 * game's ticks, and animation changes cross-fade as the game does:
 * acr_gen1_pose_fade_step, mostly 8 ticks), 0 = stepped poses, no fades.
 * Only what is drawn changes; the sim, root motion and hits keep the game's
 * ticks. F5 toggles. */
static int g_smooth_anim = 1;
static struct { int anim, ok; acr_pose drawn, from; Uint64 fade_ns; uint16_t fade_step; } g_blend[ACR_GEN1_MAX_FIGHTERS];

/* A weapon's own barrels on the posed model (acr_gen1_weapon.barrel): the
 * first point of pair n in the weapon piece's point list ("#tube" lines of
 * its piece file; the game's 0x8005A8D4), side x 2 + n. Side A: the hand
 * weapon, the left arm or the left of a two-slot back unit, a one-slot
 * unit's own; B: the right. Weapon arms keep theirs in the forearm
 * (pieces 0 / 4) or further down the arm (AW-R/4: 2 / 6). Returns a bit
 * for each one found. */
static unsigned weapon_barrels(const demo_model *m, const acr_pose *pose, int mount, int back_side, float out[4][3]) {
    if (!m->ok) return 0;
    int kind[2] = { -1, -1 };
    if (mount == ACR_GEN1_MOUNT_HAND) kind[0] = ACR_PART_HAND;
    else if (mount == ACR_GEN1_MOUNT_ARMS) kind[0] = kind[1] = ACR_PART_ARMS;
    else if (mount != ACR_GEN1_MOUNT_BACK) return 0;
    else if (back_side == 2) { kind[0] = ACR_PART_BACK_LEFT; kind[1] = ACR_PART_BACK_RIGHT; }
    else kind[0] = back_side == 1 ? ACR_PART_BACK_RIGHT : ACR_PART_BACK_LEFT;
    unsigned mask = 0;
    for (int sd = 0; sd < 2; ++sd) {
        if (kind[sd] < 0) continue;
        static const int k_arm_piece[4] = { 0, 2, 1, 3 };
        const int tries = mount == ACR_GEN1_MOUNT_ARMS ? 4 : 1;
        for (int q = 0; q < tries && !(mask & (3u << (sd * 2))); ++q) {
            const int piece = mount == ACR_GEN1_MOUNT_ARMS ? sd * 4 + k_arm_piece[q] : 0;
            for (int n = 0; n < 2; ++n) {
                float b[3], t[3];
                if (!demo_model_tube(m, pose, kind[sd], piece, n, ACR_GEN1_MODEL_SCALE, b, t)) break;
                if (!(fabsf(b[0]) < 600 && fabsf(b[2]) < 600 && b[1] > -100 && b[1] < 600)) break;
                SDL_memcpy(out[sd * 2 + n], b, sizeof b);
                mask |= 1u << (sd * 2 + n);
            }
        }
    }
    /* Side A is the left one (as fighter_tubes): swap if measured otherwise. */
    if ((mask & 1) && (mask & 4) && kind[0] == kind[1] && out[0][0] > out[2][0]) {
        for (int n = 0; n < 2; ++n)
            for (int c = 0; c < 3; ++c) { const float v = out[n][c]; out[n][c] = out[2 + n][c]; out[2 + n][c] = v; }
        mask = ((mask & 3) << 2) | ((mask >> 2) & 3);
    }
    return mask;
}

/* The aim over the animation (arms, waist, back units on the target), eased
 * at the game's 1/8 a tick, then the model. */
static char g_part_names[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX][24];   /* (set at start, below) */
static void draw_aimed(int who, const demo_model *m, acr_pose *pose, Uint64 now, float x, float y, float z,
                       float yaw) {
    if (!g_aiming[who].ok) { acr_aim_reset(&g_aiming[who].st); g_aiming[who].ok = 1; g_aiming[who].last_ns = now; }
    const float ticks = (float)(now - g_aiming[who].last_ns) / (float)ACR_GEN1_TICK_NS;
    g_aiming[who].last_ns = now;
    acr_aim_apply(&g_aiming[who].st, &m->skel, &m->anims, g_aim_table[who], g_aim[who], ticks, pose);
    /* The firing layer over the aim (2026-12-03): drawn one tick behind, as
     * the animations are (shown_anim), so the first key lands on the tick
     * after the shot. */
    {
        const int ly = g_look[who].firing - 1;
        float lt = (float)g_look[who].layer_since - 1.0f + g_look[who].layer_frac;
        if (lt < 0.0f) lt = 0.0f;
        acr_aim_layer(&g_aiming[who].st, &m->skel, &m->anims, ly, lt, pose);
    }
    /* The game fires from the weapon's joint (VS 0x80078888): take the
     * weapon's forward-most point as drawn, aim included. */
    const unsigned held_ = (1u << ACR_PART_HAND) | (1u << ACR_PART_ARMS);
    acr_pose stand_;
    if (g_muzzle_parts[who] && !(g_muzzle_parts[who] & ~held_)) acr_pose_play(&m->skel, &m->anims, 0, 0, &stand_);
    g_muzzle[who].ok = g_muzzle_parts[who] &&
                       (g_muzzle_parts[who] & ~held_
                            ? demo_model_part_tip(m, pose, g_muzzle_parts[who], ACR_GEN1_MODEL_SCALE, g_muzzle[who].p)
                            : demo_model_part_muzzle(m, &stand_, pose, g_muzzle_parts[who], ACR_GEN1_MODEL_SCALE, g_muzzle[who].p)) &&
                       fabsf(g_muzzle[who].p[0]) < 600 && fabsf(g_muzzle[who].p[2]) < 600 &&
                       g_muzzle[who].p[1] > -100 && g_muzzle[who].p[1] < 600;   /* else the stand-in */
    /* The weapon's own barrels (2026-12-03), where its piece file has them:
     * the first is the muzzle (the forward-most point of a right-shoulder
     * cannon came out on the left; paired weapons were mirrored from one
     * side by estimate). */
    g_barrel[who].mask = g_muzzle_parts[who] && g_barrel[who].mount != 255
                       ? weapon_barrels(m, pose, g_barrel[who].mount, g_barrel[who].back_side, g_barrel[who].p) : 0;
    if (g_barrel[who].mask & 1) { SDL_memcpy(g_muzzle[who].p, g_barrel[who].p[0], sizeof g_muzzle[who].p); g_muzzle[who].ok = 1; }
    if (SDL_getenv("ACR_DBG_MUZZLE") && who == 0) {   /* testing: the measured muzzle and barrels, twice a second */
        static Uint64 last_;
        if (SDL_GetTicks() - last_ >= 500) {
            last_ = SDL_GetTicks();
            SDL_Log("muzzle %d: %.0f %.0f %.0f, barrels %x", g_muzzle[who].ok, g_muzzle[who].p[0], g_muzzle[who].p[1], g_muzzle[who].p[2], g_barrel[who].mask);
            for (int k_ = 0; k_ < 4; ++k_)
                if (g_barrel[who].mask >> k_ & 1) SDL_Log("  barrel %d: %.0f %.0f %.0f", k_, g_barrel[who].p[k_][0], g_barrel[who].p[k_][1], g_barrel[who].p[k_][2]);
        }
    }
    {   /* where the booster's nozzles and the blade arm are, for the effects */
        const float fx_ = sinf(yaw), fz_ = cosf(yaw), rx_ = cosf(yaw), rz_ = -sinf(yaw);
#define TO_WORLD(o, l) do { (o)[0] = x + rx_ * (l)[0] + fx_ * (l)[2]; (o)[1] = y + (l)[1]; \
                            (o)[2] = z + rz_ * (l)[0] + fz_ * (l)[2]; } while (0)
        fx_rig rig;
        SDL_zero(rig);
        rig.back[0] = -fx_; rig.back[2] = -fz_;
        float mn[3], mx[3], nz[4][3];
        /* a flame on the back of each pod the booster model draws */
        const int nn = demo_model_part_nozzles(m, pose, 1u << ACR_PART_BOOSTER, ACR_GEN1_MODEL_SCALE, nz, 4);
        if (nn > 0) {
            rig.nozzles = nn;
            for (int q = 0; q < nn; ++q) { nz[q][2] += 2.0f; TO_WORLD(rig.nozzle[q], nz[q]); }
        } else if (demo_model_part_box(m, pose, 1u << ACR_PART_CORE, 0, ACR_GEN1_MODEL_SCALE, mn, mx)) {
            const float l0[3] = { (mn[0] + mx[0]) * 0.5f, mn[1] + (mx[1] - mn[1]) * 0.6f, mn[2] };
            rig.nozzles = 1;     /* no booster piece drawn: the core's back */
            TO_WORLD(rig.nozzle[0], l0);
        }
        float root[3], tip[3];
        /* the blade is on the left arm (model right is -x, so left is side -1) */
        if (demo_model_part_reach(m, pose, (1u << ACR_PART_ARMS) | (1u << ACR_PART_HAND), -1, ACR_GEN1_MODEL_SCALE,
                                  root, tip)) {
            rig.blade_ok = 1;
            TO_WORLD(rig.blade_root, root);
            TO_WORLD(rig.blade_tip, tip);
        }
#undef TO_WORLD
        {   /* the booster's flame and the blade's beam colours (placeholders) */
            const int bo = g_model_parts[who][SLOT_BOOSTER], bl = g_model_parts[who][SLOT_BLADE];
            fx_part_colour(bo >= 0 && bo < ACR_GEN1_PART_MAX ? g_part_names[ACR_GEN1_CAT_BOOSTER][bo] : NULL,
                           bl >= 0 && bl < ACR_GEN1_PART_MAX ? g_part_names[ACR_GEN1_CAT_BLADE][bl] : NULL,
                           rig.flame, rig.beam);
        }
        fx_set_rig(who, &rig);
    }
    demo_model_draw_pose(m, pose, x, y, z, yaw, ACR_GEN1_MODEL_SCALE, &g_ac_lit);
}

/* Missile launch tubes on fighter who's own model (2026-12-02): standing
 * (animation 0, tick 0) with the launcher's aim table settled, as the game
 * reads them off the drawn AC (VS 0x800815A4 -> 0x8005A8D4). Aim tables 1 /
 * 2 tip a selected one-slot launcher's mount 45 degrees forward (fixed), so
 * WM-SMSS24's back-leaning tube stands straight up and the others come
 * down toward level; the mount sits where these legs put it. Replaces the
 * part file's two-legged bind-pose tubes; kept to a grid (8 units, 8 /
 * 4096) so two kinds of machine land on the same numbers online. */
static void fighter_tubes(int who, acr_gen1_fighter *f) {
    const demo_model *m = &g_model[who];
    if (!m->ok) return;
    for (int w = 0; w < f->weapons && w < ACR_GEN1_MAX_WEAPONS; ++w) {
        acr_gen1_weapon *wp = &f->weapon[w];
        if (wp->kind != ACR_GEN1_MISSILE || wp->mount == ACR_GEN1_MOUNT_HAND) continue;
        acr_pose rest, pose;
        acr_pose_play(&m->skel, &m->anims, 0, 0, &rest);
        pose = rest;
        if (wp->aim_table != 255) {
            acr_aim_state st;
            const int16_t level[3] = { 0, 0, 0 };
            acr_aim_reset(&st);
            acr_aim_apply(&st, &m->skel, &m->anims, wp->aim_table, level, 0.0f, &pose);
            pose = rest;
            acr_aim_apply(&st, &m->skel, &m->anims, wp->aim_table, level, 1000.0f, &pose);
        }
        /* Side A / B: arms' forearms 0 / 4, back left / right piece 0 (A is
         * the shoulder worn on; a two-slot unit's A the left). Swapped when
         * the measured sides say otherwise (A is left unless back_side 1). */
        int kind[2], piece[2];
        if (wp->mount == ACR_GEN1_MOUNT_ARMS) { kind[0] = kind[1] = ACR_PART_ARMS; piece[0] = 0; piece[1] = 4; }
        else {
            kind[0] = wp->back_side == 1 ? ACR_PART_BACK_RIGHT : ACR_PART_BACK_LEFT;
            kind[1] = wp->back_side == 1 ? ACR_PART_BACK_LEFT : ACR_PART_BACK_RIGHT;
            piece[0] = piece[1] = 0;
        }
        const int want[2] = { wp->volley_a, wp->volley_b };
        int16_t got[2][3][5];
        int n_got[2] = { 0, 0 };
        float side_x[2] = { 0, 0 };
        for (int sd = 0; sd < 2; ++sd) {
            for (int n = 0; n < want[sd] && n < 3; ++n) {
                float b[3], t[3];
                if (!demo_model_tube(m, &pose, kind[sd], piece[sd], n, ACR_GEN1_MODEL_SCALE, b, t)) break;
                const float dr = t[0] - b[0], du = t[1] - b[1], da = t[2] - b[2];
                int16_t *o = got[sd][n];
                for (int c = 0; c < 3; ++c) o[c] = (int16_t)(SDL_lroundf(b[c] / 8.0f) * 8);
                o[3] = (int16_t)(SDL_lroundf(atan2f(du, sqrtf(dr * dr + da * da)) * 2048.0f / SDL_PI_F / 8.0f) * 8);
                o[4] = (int16_t)(SDL_lroundf(atan2f(dr, da) * 2048.0f / SDL_PI_F / 8.0f) * 8);
                side_x[sd] += b[0];
                n_got[sd] = n + 1;
            }
        }
        const int a_left = wp->mount == ACR_GEN1_MOUNT_ARMS || wp->back_side != 1;
        int swap = 0;
        if (n_got[0] && n_got[1] && n_got[0] >= want[1] && n_got[1] >= want[0])
            swap = a_left ? side_x[0] > side_x[1] : side_x[0] < side_x[1];
        for (int sd = 0; sd < 2; ++sd) {
            const int from = swap ? 1 - sd : sd;
            if (!want[sd]) continue;
            if (n_got[from] < want[sd]) { wp->tubes_posed = 0; goto next; }   /* keep the part file's */
        }
        for (int sd = 0; sd < 2; ++sd) {
            const int from = swap ? 1 - sd : sd;
            if (!want[sd]) continue;
            SDL_memcpy(wp->tube[sd], got[from], sizeof got[from]);
            wp->tubes[sd] = (uint8_t)want[sd];
        }
        wp->tubes_posed = 1;
    next:;
    }
}

/* The missile interceptor's muzzle on fighter who's own core (2026-12-02):
 * point 1 of the core's point list (VS 0x800829E4 -> 0x8005A8D4), standing
 * (animation 0, tick 0), to the tubes' 8-unit grid so both machines agree
 * online. XCH-01 and XXL-D0 have no such point (their list holds one): they
 * keep the stand-in. */
static void fighter_intercept(int who, acr_gen1_fighter *f) {
    f->intercept_at_ok = 0;
    const demo_model *m = &g_model[who];
    if (!m->ok) return;
    acr_pose pose;
    acr_pose_play(&m->skel, &m->anims, 0, 0, &pose);
    float p[3];
    if (!demo_model_intercept(m, &pose, ACR_GEN1_MODEL_SCALE, p)) return;
    for (int c = 0; c < 3; ++c) f->intercept_at[c] = (int16_t)(SDL_lroundf(p[c] / 8.0f) * 8);
    f->intercept_at_ok = 1;
}

/* The blade arm's hand on fighter who's standing model (animation 0, tick
 * 0): where its Human PLUS waves start (the disc starts them at the blade
 * line's base, ACG1PLUS mapping/blade.md 7). The same reach the beam's
 * effect uses (side -1: the left arm), to an 8-unit grid so two kinds of
 * machine land on the same numbers online. */
static void fighter_blade(int who, acr_gen1_fighter *f) {
    f->blade_at_ok = 0;
    const demo_model *m = &g_model[who];
    if (!m->ok) return;
    acr_pose pose;
    acr_pose_play(&m->skel, &m->anims, 0, 0, &pose);
    float root[3], tip[3];
    if (!demo_model_part_reach(m, &pose, (1u << ACR_PART_ARMS) | (1u << ACR_PART_HAND), -1, ACR_GEN1_MODEL_SCALE, root, tip))
        return;
    if (fabsf(tip[0]) >= 600 || fabsf(tip[2]) >= 600 || tip[1] <= -100 || tip[1] >= 600) return;
    for (int c = 0; c < 3; ++c) f->blade_at[c] = (int16_t)(SDL_lroundf(tip[c] / 8.0f) * 8);
    f->blade_at_ok = 1;
}

/* Online: every weapon's muzzle measured on fighter who's standing model
 * (animation 0, tick 0), into its weapon data, so the shots leave the gun on
 * both PCs alike (the drawn muzzle differs per PC and can't feed the match). */
static void net_weapon_muzzles(int who, demo_ac *d) {
    const demo_model *m = &g_model[who];
    for (int w = 0; w < d->weapons && w < ACR_GEN1_MAX_WEAPONS; ++w) {
        acr_gen1_weapon *wp = &d->weapon[w];
        wp->muzzle_ok = 0;
        if (!m->ok || wp->kind == ACR_GEN1_BLADE) continue;
        const unsigned kinds = wp->mount == ACR_GEN1_MOUNT_HAND ? 1u << ACR_PART_HAND
                             : wp->mount == ACR_GEN1_MOUNT_ARMS ? 1u << ACR_PART_ARMS
                             : (1u << ACR_PART_BACK_LEFT) | (1u << ACR_PART_BACK_RIGHT);
        acr_pose pose;
        acr_pose_play(&m->skel, &m->anims, 0, 0, &pose);
        float p[3];
        if (demo_model_part_tip(m, &pose, kinds, ACR_GEN1_MODEL_SCALE, p) && fabsf(p[0]) < 600 && fabsf(p[2]) < 600 &&
            p[1] > -100 && p[1] < 600) {
            /* To an 8-unit grid: the model maths is floating point, and two
             * kinds of machine (PC / Android) must land on the same number. */
            for (int c = 0; c < 3; ++c) wp->muzzle[c] = (int16_t)(SDL_lroundf(p[c] / 8.0f) * 8);
            wp->muzzle_ok = 1;
        }
        /* The weapon's own barrels (2026-12-03), with the weapon raised as
         * selected (its aim table, level; as fighter_tubes): the first is
         * the muzzle. To a 4-unit grid (WG-XW11's two are 12 apart). */
        wp->barrel_ok = 0;
        if (wp->aim_table != 255) {
            acr_aim_state st;
            const int16_t level[3] = { 0, 0, 0 };
            acr_pose rest = pose;
            acr_aim_reset(&st);
            acr_aim_apply(&st, &m->skel, &m->anims, wp->aim_table, level, 0.0f, &pose);
            pose = rest;
            acr_aim_apply(&st, &m->skel, &m->anims, wp->aim_table, level, 1000.0f, &pose);
        }
        float bp[4][3];
        const unsigned mask = weapon_barrels(m, &pose, wp->mount, wp->back_side, bp);
        for (int q = 0; q < 4; ++q) {
            if (!(mask >> q & 1)) continue;
            for (int c = 0; c < 3; ++c) wp->barrel[q][c] = (int16_t)(SDL_lroundf(bp[q][c] / 4.0f) * 4);
            wp->barrel_ok |= (uint8_t)(1u << q);
        }
        if (wp->barrel_ok & 1) { SDL_memcpy(wp->muzzle, wp->barrel[0], sizeof wp->muzzle); wp->muzzle_ok = 1; }
    }
}

/* Gen 2 proof of concept (gen2_ac.h): the opponent drawn as the Armored
 * Core 2 test AC. --gen2 or F10 / BACK+L3 in AC TEST. */
static gen2_ac *g_gen2;
static const char *g_import_dir;   /* (set below) */
static int g_gen2_on;   /* F10 / --gen2: flips the SETTINGS > AI PILOTS > TEST OPPONENT choice */
static int g_rogue_fight;   /* (defined below) */
/* The Gen 2 test AC is AC TEST's opponent only (not the Arena, Rogue Arena or missions). */
#ifndef ACR_GEN2
#define ACR_GEN2 0   /* release gate (CMake ACR_GEN2): Gen 2 test content hidden */
#endif
/* [Gen2] GARAGE > GEN 2 TEST (Gen 2 test menu, docs/GEN2-GATE.md): AC TEST
 * with the Gen 2 test AC on whatever SETTINGS > TEST OPPONENT says, flown by
 * the AI. g_gen2_menu_ai: the AI was switched on by it (off again after). */
static int g_gen2_menu, g_gen2_menu_ai;
/* [Gen2] An AC2 ARENA fight (arena.c, roadmap step 4): the arena's opponent
 * is an AC2 Raven, fought as GEN 2 TEST fights its opponent. */
static int g_gen2_arena;
static int g_split_vs;   /* (defined below: a split screen VERSUS fight) */
/* [Gen2] B4: never in a split screen VERSUS (its fighter 1 is player 2) */
#define GEN2_ON() (ACR_GEN2 && (((g_gen2_menu || (g_gen2_on ^ (g_settings.gen2_test != 0))) && !g_rogue_fight && !g_split_vs) || \
                                (g_gen2_arena && g_rogue_fight == 2)))
/* Gen 2 movement (acr_gen2_link.h): while the Gen 2 test AC is on, the
 * opponent moves by Armored Core 2's rules, 60 frames a second, whatever
 * the step rate; Gen 1 still runs its hits, AP and AI. */
static acr_gen2_link g_gen2_link;
static int g_gen2_link_ok, g_gen2_link_live, g_gen2_ob;
/* [Gen2] The opponent's AC2 build (roadmap step 2): its parts' numbers from
 * the import's build.toml (acr_gen2_acfile.h). Without one (an import from
 * before step 2) the test AC's built-in numbers stand in. */
static acr_gen2_acfile g_gen2_file;
static int g_gen2_file_ok;
/* [Gen2] An arena Raven's own computer pilot (roadmap step 3): its ai.toml,
 * ACR's AI builder's sliders made by acr-import from the Raven's AI tables
 * on the disc. GEN 2 TEST flies it in place of BALANCED. */
static acr_gen1_ai_profile g_gen2_ai;
static int g_gen2_ai_ok;
/* [Gen2] Feel pass: the Raven's own AC2 AI (acr_gen2_ai_link.h), from its
 * ac2-ai.bin, flies it where its ai.toml pilot would (AC2 ARENA, and GEN 2
 * TEST on BALANCED); ACR's own AI still flies every other preset. */
static acr_gen2_ai_pilot g_gen2_aip;
static int g_gen2_aip_ok;

static void gen2_link_ready(void) {
    if (g_gen2_link_ok) return;
    acr_gen2_gait gait = acr_gen2_test_gait;
    g_gen2_file_ok = 0;
    if ((g_gen2 = gen2_ac_load(g_import_dir)) != NULL) {
        gen2_ac_gait(g_gen2, &gait);
        g_gen2_file_ok = acr_gen2_acfile_parse(gen2_ac_build_text(g_gen2), &g_gen2_file);
        acr_gen1_ai_preset(&g_gen2_ai, ACR_GEN1_AI_BALANCED);   /* [Gen2] step 3: a Raven's own pilot */
        g_gen2_ai.preset = ACR_GEN1_AI_CUSTOM;
        g_gen2_ai_ok = gen2_ac_ai_text(g_gen2) && acr_gen1_ai_parse(&g_gen2_ai, gen2_ac_ai_text(g_gen2));
    }
    {   /* [Gen2] the Raven's own AC2 AI, when the import wrote its pilot data */
        size_t n_ = 0;
        const uint8_t *bin_ = gen2_ac_ai_bin(g_gen2, &n_);
        g_gen2_aip_ok = acr_gen2_ai_pilot_load(&g_gen2_aip, bin_, n_, 0x2c2u + (uint32_t)SDL_GetTicks());
        if (g_gen2_aip_ok) SDL_Log("gen 2: the opponent flies on AC2's own arena AI");
    }
    acr_gen2_link_init(&g_gen2_link, &acr_gen2_tuning_ac2, g_gen2_file_ok ? &g_gen2_file.build : &acr_gen2_test_build,
                       &gait);
    if (g_gen2_file_ok)
        SDL_Log("gen 2: opponent %s: %d weight, %.0f km/h ground boost, %d energy", g_gen2_file.name,
                (int)g_gen2_link.stats.weight, (double)(g_gen2_link.stats.dash_maxspd * 216.0f), (int)g_gen2_link.stats.boost_max);
    g_gen2_link_ok = 1;
}

/* [Gen2] GEN 2 TEST's opponent: SETTINGS > TEST OPPONENT > GEN 2 OPPONENT,
 * from the ACs the import assembled. Read afresh at each test fight. */
static void gen2_pick_opponent(void) {
    gen2_roster_load(g_import_dir);
    gen2_roster_select(g_settings.gen2_opponent);
    g_gen2 = gen2_ac_load(g_import_dir);
    g_gen2_link_ok = 0;
    g_gen2_link.synced = 0;
}

/* [Gen2] The Gen 2 opponent fights with its own build's weapons: its AC2
 * right-arm gun, laser blade and back units, which acr-import wrote as
 * Gen 1 parts. It carries nothing Gen 1: a slot its build leaves empty (or
 * an import from before those were written) stays empty. An import from
 * before step 2 keeps the copied Gen 1 parts. */
static void gen2_build_parts(const acr_gen2_acfile *file, const char *dir, int p[SLOT_COUNT]);
static void gen2_opponent_parts(const char *dir, int p[SLOT_COUNT]) {
    if (!GEN2_ON()) return;
    gen2_link_ready();
    if (!g_gen2_file_ok) return;
    gen2_build_parts(&g_gen2_file, dir, p);
}

/* [Gen2] An AC2 build's weapons as Gen 1 parts (the opponent's since step 2,
 * the player's since Phase B step B1). */
static void gen2_build_parts(const acr_gen2_acfile *file, const char *dir, int p[SLOT_COUNT]) {
    acr_gen1_weapon w_;
    fx_look lk_;
    /* [Gen2] step 3: an arena Raven may have no right-arm gun (weapon arms,
     * back weapons only): its hand stays empty, its other weapons still fit */
    if (file->hand_part >= 0 && !demo_part_weapon(dir, "hand", file->hand_part, &w_, &lk_)) {
        SDL_Log("gen 2: no hand part %d for %s (re-import the Armored Core 2 disc)", file->hand_part, file->name);
        return;
    }
    p[SLOT_HAND] = file->hand_part >= 0 ? file->hand_part : 255;
    static const struct { int slot; const char *cat; } k_more[3] = {
        { SLOT_BLADE, "blade" }, { SLOT_BACK_L, "back" }, { SLOT_BACK_R, "back" } };
    const int more[3] = { file->blade_part, file->back_l_part, file->back_r_part };
    for (int i = 0; i < 3; ++i)
        p[k_more[i].slot] = more[i] >= 0 && demo_part_weapon(dir, k_more[i].cat, more[i], &w_, &lk_) ? more[i] : 255;
    /* Weapon arms: the arms are its gun (Gen 1 arms 12 and up), no hand or
     * blade. Otherwise never a Gen 1 weapon arm copied from your AC. */
    if (file->arms_part >= 0 && demo_part_weapon(dir, "arms", file->arms_part, &w_, &lk_)) {
        p[SLOT_ARMS] = file->arms_part;
        p[SLOT_HAND] = p[SLOT_BLADE] = 255;
    } else if (p[SLOT_ARMS] >= 12) p[SLOT_ARMS] = 0;
}

/* The next screen change into the main menu is the end of a mission: the
 * hub opens with its own transition (ui_style.h, 3). */
static int g_hub_open_next;

/* [Gen 2] The opponent's own AP, defence, stability and heat (acr_gen2_body.h). */
static void gen2_fit_body(acr_gen1_fighter *f) {
    gen2_link_ready();
    acr_gen2_armour a = g_gen2_file_ok ? g_gen2_file.armour : acr_gen2_test_armour;
    a.total_weight = g_gen2_link.stats.weight;
    acr_gen2_body body;
    acr_gen2_body_compute(&a, &body);
    acr_gen2_body_fit(f, &body);
}

/* [Gen 2] Its own FCS on its own AC2 weapons: AC2's lock range, sight box,
 * missile lock time and most locks (acr_gen2_fcs.h). Gen 1 weapons, and an
 * import from before (no FCS lines), keep the Gen 1 FCS's. */
static void gen2_fit_fcs(acr_gen1_fighter *f, const demo_ac *d) {
    gen2_link_ready();
    if (!g_gen2_file_ok || !g_gen2_file.fcs.ok) return;
    for (int i = 0; i < f->weapons && i < d->weapons; ++i)
        acr_gen2_fcs_apply(&g_gen2_file.fcs, &d->gen2_lock[i], &f->weapon[i]);
}

/* [Gen2] Phase B step B1, the Gen 2 pilot: in GEN 2 TEST you fly an AC2 AC
 * yourself (SYSTEM > SETTINGS > TEST OPPONENT > GEN 2 PILOT; standard: the
 * test AC). Fighter 0 then works as the Gen 2 opponent does: it moves by
 * AC2's rules through its own link (acr_gen2_link.h), with AC2's button
 * layout (ACR's CLASSIC pad is AC2's own, SLUS_200.14 0x25c190) and R3 as
 * OVER BOOST (AC2's default too); its weapons, AP, hits, heat and FCS are its
 * AC2 build's; it is drawn as the AC2 model and the HUD is AC2-style
 * (battle_hud.h, gen2). Its own copy of everything, apart from the
 * opponent's (g_gen2_*), so a mirror match works. One player only, offline.
 * [Gen2] B4, split screen VERSUS: either player (fighter 0 or 1) flies their
 * own GEN 2 GARAGE AC, if their AC DATA > VERSUS AC says GEN 2: so g_g2p is
 * one per fighter (g_g2p[who]), every pilot function takes the fighter. */
typedef struct gen2_pilot_s {
    gen2_ac *model;
    acr_gen2_link link;
    acr_gen2_acfile file;
    int file_ok, link_ok, live, ob;
    int ext;                   /* [Gen2] the extension button pressed (acr_gen2_ext.h) */
    int on;                    /* this fight's fighter is a pilot (set as the fight starts) */
    int index;                 /* the roster entry flown (-1: none) */
    int head_maker;            /* its head's maker (shop.toml): AC2's HUD design, 0 Zio */
    float radar_range;         /* its radar (acr_gen2_radar): AC2 units, 0 none */
    int radar_scan;            /* frames between the radar's sweeps */
    int garage;                /* B4: the split screen player whose GEN 2 GARAGE AC it flies, + 1 (0: GEN 2 PILOT's pick) */
    const char *net_dir;       /* B5, online versus: the AC built from that player's parts (gen2_garage_net_build) */
} gen2_pilot_s;
static gen2_pilot_s g_g2p[2] = { { .index = -1 }, { .index = -1 } };
/* [Gen2] B5, online versus: the AC2 bodies run inside the rollback match
 * (acr_gen2_vs.h; g_g2p[k] keeps the model, build and a copy of the match's
 * link for drawing and the HUD). g_net_ob: our OVER BOOST, pressed since
 * the last step went out. */
static acr_gen2_vs_setup g_net_vs;
static int g_net_ob;
/* [Gen2] B3: also an AC2 ARENA fight (g_gen2_arena), flown in your GEN 2
 * GARAGE AC whatever GEN 2 PILOT picks, unless it says YOUR AC (arena.h
 * arena_set_gen2_pilot). */
#define GEN2_PILOT_ON() (ACR_GEN2 && g_settings.gen2_pilot > 0 && !g_net && \
                         ((g_gen2_menu && !g_rogue_fight) || (g_gen2_arena && g_rogue_fight == 2)))
#define GEN2_PILOT_GARAGE() (g_settings.gen2_pilot == SETTINGS_GEN2_PILOT_GARAGE || (g_gen2_arena && g_rogue_fight == 2))

/* [Gen2] Sync 2026-12-17: the shared effects' rig for an AC2 AC, from
 * where gen2_ac_draw put its booster and left arm. Main's HEAT HAZE (#373)
 * and the boost flames need a drawn rig (fx.c g_rig_ok), which only the
 * Gen 1 model draw set, so AC2 ACs boosted with no flame or shimmer. */
static void gen2_fx_rig(int who, const gen2_ac *g, float yaw) {
    fx_rig rig;
    SDL_zero(rig);
    float nz[2][3], root[3], tip[3];
    int nn = 0;
    const int got = gen2_ac_rig(g, nz, &nn, root, tip);
    if (!got) return;   /* not drawn yet: the stand-in spot */
    rig.back[0] = -sinf(yaw); rig.back[2] = -cosf(yaw);
    rig.nozzles = nn;
    SDL_memcpy(rig.nozzle, nz, sizeof nz);
    if (got == 2) {
        rig.blade_ok = 1;
        SDL_memcpy(rig.blade_root, root, sizeof root);
        SDL_memcpy(rig.blade_tip, tip, sizeof tip);
    }
    fx_part_colour(NULL, NULL, rig.flame, rig.beam);   /* the default orange / blue until AC2's are read */
    fx_set_rig(who, &rig);
}

/* The pilot's AC: GEN 2 PILOT's pick. GEN 2 GARAGE AC (the standard): the AC
 * built in GEN 2 GARAGE (B2, gen2_garage_active_dir, looked up once a fight:
 * it may build the AC), else the test AC; or a roster entry. B4: a split
 * screen player's own GEN 2 GARAGE AC (g_g2p[who].garage). */
static gen2_ac *gen2_pilot_model(int who) {
    gen2_pilot_s *const g = &g_g2p[who & 1];
    if (!g->garage && !g->net_dir && !GEN2_PILOT_ON()) return NULL;
    if (g->index < 0) {   /* a new fight: pick afresh */
        g->model = NULL;
        g->link_ok = 0;
        if (g->net_dir) {   /* B5: online, the player's AC as built on this PC */
            g->index = 0;
            g->model = gen2_ac_load_dir(g->net_dir);
            if (!g->model) SDL_Log("gen 2: online: the AC in %s can't be read: the test AC", g->net_dir);
        } else if (g->garage) {
            g->index = 0;
            const char *gd_ = gen2_garage_active_dir_of(g->garage - 1);
            if (gd_) g->model = gen2_ac_load_dir(gd_);
            if (!g->model) SDL_Log("gen 2: player %d has no GEN 2 GARAGE AC: the test AC", g->garage);
        } else {
            g->index = GEN2_PILOT_GARAGE() ? 0 : g_settings.gen2_pilot - 1;
            if (GEN2_PILOT_GARAGE()) {
                const char *gd_ = gen2_garage_active_dir();
                if (gd_) g->model = gen2_ac_load_dir(gd_);
                if (!g->model) SDL_Log("gen 2: no GEN 2 GARAGE AC: you fly the test AC");
            }
        }
    }
    if (!g->model) g->model = gen2_ac_load_pilot(g_import_dir, g->index);
    return g->model;
}

static void gen2_pilot_ready(int who) {
    gen2_pilot_s *const g = &g_g2p[who & 1];
    if (g->link_ok) return;
    acr_gen2_gait gait = acr_gen2_test_gait;
    g->file_ok = 0;
    gen2_ac *m = gen2_pilot_model(who);
    if (m) {
        gen2_ac_gait(m, &gait);
        g->file_ok = acr_gen2_acfile_parse(gen2_ac_build_text(m), &g->file);
    }
    /* The head's maker picks AC2's HUD design (battle_hud_gen2.c): build.toml's
     * "shop_head = <F id>" looked up in the shop. */
    g->head_maker = 0;
    {
        const char *bt = m ? gen2_ac_build_text(m) : NULL;
        int f[3] = { 0, 0, 0 };   /* shop_head, shop_back_l, shop_back_r */
        static const char *const k_key[3] = { "shop_head", "shop_back_l", "shop_back_r" };
        for (int i = 0; i < 3 && bt; ++i) {
            const char *hp = SDL_strstr(bt, k_key[i]);
            if (hp && (hp = SDL_strchr(hp, '=')) != NULL) f[i] = (int)SDL_strtol(hp + 1, NULL, 10);
        }
        const int mk = gen2_garage_part_maker(f[0]);
        if (mk > 0) g->head_maker = mk;
        /* Its radar (the head's, or a back radar unit's): AC2's radar screen. */
        acr_gen2_radar(gen2_garage_part(f[0]), gen2_garage_part(f[1]), gen2_garage_part(f[2]), &g->radar_range,
                       &g->radar_scan);
    }
    acr_gen2_link_init(&g->link, &acr_gen2_tuning_ac2, g->file_ok ? &g->file.build : &acr_gen2_test_build, &gait);
    if (g->file_ok)
        SDL_Log("gen 2: fighter %d flies %s: %d weight, %.0f km/h ground boost, %d energy", who, g->file.name,
                (int)g->link.stats.weight, (double)(g->link.stats.dash_maxspd * 216.0f), (int)g->link.stats.boost_max);
    g->link_ok = 1;
}

/* A fresh fight: the pilot's AC read again (a re-import, a new pick). */
static void gen2_pilot_pick(int who) {
    gen2_pilot_s *const g = &g_g2p[who & 1];
    g->index = -1;
    g->model = NULL;
    g->link_ok = 0;
    g->link.synced = 0;
    g->ob = 0;
}

/* Its weapons in place of your garage AC's (parts as gen2_opponent_parts). */
static void gen2_pilot_parts(int who, const char *dir, int p[SLOT_COUNT]) {
    if (!g_g2p[who & 1].garage && !g_g2p[who & 1].net_dir && !GEN2_PILOT_ON()) return;
    gen2_pilot_ready(who);
    if (g_g2p[who & 1].file_ok) gen2_build_parts(&g_g2p[who & 1].file, dir, p);
}

/* Its own AP, defence, stability, heat and FCS (as the opponent's). */
static void gen2_pilot_fit(int who, acr_gen1_fighter *f, const demo_ac *d) {
    gen2_pilot_s *const g = &g_g2p[who & 1];
    gen2_pilot_ready(who);
    acr_gen2_armour a = g->file_ok ? g->file.armour : acr_gen2_test_armour;
    a.total_weight = g->link.stats.weight;
    acr_gen2_body body;
    acr_gen2_body_compute(&a, &body);
    acr_gen2_body_fit(f, &body);
    if (g->file_ok && g->file.fcs.ok)
        for (int i = 0; i < f->weapons && i < d->weapons; ++i)
            acr_gen2_fcs_apply(&g->file.fcs, &d->gen2_lock[i], &f->weapon[i]);
}

/* [Gen2] B4: no pilots (a fight ended, or AC TEST went to two players). */
static void gen2_pilot_off(void) {
    for (int k = 0; k < 2; ++k) { g_g2p[k].on = g_g2p[k].live = 0; g_g2p[k].garage = 0; g_g2p[k].net_dir = NULL; }
    SDL_zero(g_net_vs);   /* B5 */
    g_net_ob = 0;
}

/* OVER BOOST's pad button: R3, as AC2 has it; with DUAL ANALOG (R3 levels
 * the sight there) L3. */
static int gen2_pilot_ob_button(int slot) {
    return controls_dual_analog(slot) ? SDL_GAMEPAD_BUTTON_LEFT_STICK : SDL_GAMEPAD_BUTTON_RIGHT_STICK;
}

/* [Gen2] EXTENSION's pad button (on / off, acr_gen2_ext.h): L3, as AC2 has
 * it; with DUAL ANALOG (L3 is OVER BOOST there, R3 levels the sight) Y. */
static int gen2_pilot_ext_button(int slot) {
    return controls_dual_analog(slot) ? SDL_GAMEPAD_BUTTON_NORTH : SDL_GAMEPAD_BUTTON_LEFT_STICK;
}

/* [Gen2] B5: the AC we fly in an online VERSUS: our GEN 2 GARAGE AC when its
 * AC DATA > VERSUS AC says GEN 2 (as split screen), built in gen2/net-ac-2
 * the way the other PC will build it; else none (on 0: our Gen 1 AC). */
static void net_gen2_mine(net_gen2 *g) {
    SDL_zerop(g);
    if (!ACR_GEN2) return;
    acr_gen2_garage_ac a;
    if (!gen2_garage_net_mine(0, &a)) return;
    const char *d = gen2_garage_net_build(2, &a);
    if (!d) return;
    g->on = 1;
    _Static_assert(NET_GEN2_SLOTS == ACR_GEN2_SLOTS, "net_gen2 slots");
    memcpy(g->slot, a.slot, sizeof g->slot);
    g->options = a.options;
    g->check = gen2_garage_ac_check(d);
    SDL_strlcpy(g->name, a.name[0] ? a.name : "GEN 2 AC", sizeof g->name);
}

static demo_stage g_stage;   /* (defined below) */
static int g_stage_on;      /* (same) */
static void draw_ac(int who, const acr_gen1_ac *ac, float x, float y, float z, float yaw, float crouch) {
    g_ac_lit = g_light;
    if (g_settings.ac_lighting && g_stage_on) {   /* AC LIGHTING: DISC (2026-12-07) */
        const float at[3] = { x, y + 200.0f, z };
        demo_stage_light(&g_stage, at, &g_ac_lit);
    }
    if (g_settings.shadows) {   /* SHADOWS: AC SHAPE (2026-12-07): as fx.c's round one, by height */
        int32_t fy = 0;                                   /* game y, down */
        const int floor_ok = !g_stage_on || acr_gen1_stage_floor(&g_stage.collision, (int32_t)x, (int32_t)z,
                                                                  (int32_t)-y - 8, &fy);
        const float h = (float)fy + y;                    /* height above the floor */
        if (floor_ok && h > -8.0f && h < 2500.0f) {
            const float t = h < 0 ? 0.0f : h / 2500.0f;
            demo_model_shadow_next(1, -(float)fy + 3.0f, (uint8_t)(140.0f * (1.0f - t)));
        }
    }
    if (g_flash_n > 0) {   /* FLASH LIGHTS: ON (2026-12-07) */
        const float at[3] = { x, y + 200.0f, z };
        fx_light_ac(&g_ac_lit, at, g_flash, g_flash_n);
    }
    gen2_ac *pilot_ = who >= 0 && who < 2 && g_g2p[who].on ? gen2_pilot_model(who) : NULL;
    if (pilot_) {   /* [Gen2] B1: you, as your AC2 AC (B4: either split screen player) */
        gen2_ac_follow(pilot_, g_g2p[who].live ? &g_g2p[who].link.ac : NULL);
        gen2_ac_shield(pilot_, g_g2p[who].live && g_g2p[who].link.ac.shield_up);   /* the left arm's guard pose */
        gen2_ac_draw(pilot_, x, y, z, yaw, ACR_GEN1_MODEL_SCALE, 0, &g_ac_lit);
        gen2_fx_rig(who, pilot_, yaw);
        demo_model_shadow_next(0, 0, 0);
        return;
    }
    if (who == 1 && GEN2_ON() && (g_gen2 = gen2_ac_load(g_import_dir)) != NULL) {
        gen2_ac_follow(g_gen2, g_gen2_link_live ? &g_gen2_link.ac : NULL);
        gen2_ac_shield(g_gen2, g_gen2_link_live && g_gen2_link.ac.shield_up);
        gen2_ac_draw(g_gen2, x, y, z, yaw, ACR_GEN1_MODEL_SCALE, 0, &g_ac_lit);
        gen2_fx_rig(who, g_gen2, yaw);
        demo_model_shadow_next(0, 0, 0);
        return;
    }
    float tick;
    int loop;
    g_model[who].emblem = who == g_hangar_fighter ? emblem_texture(g_hangar.emblem)
                        : g_net && (g_net_emblem_on >> who & 1) ? g_net_emblem[who] : g_fight_emblem[who];
    const demo_model *m = &g_model[who];
    if (!m->ok) { demo_model_shadow_next(0, 0, 0); add_ac(v3(x, y, z), yaw, crouch, who); return; }
    acr_pose pose;
    const Uint64 now = SDL_GetTicksNS();
    if (g_look[who].wrecked && g_blend[who].ok) {   /* the wreck keeps its last drawn pose */
        pose = g_blend[who].drawn;
        demo_model_draw_pose(m, &pose, x, y, z, yaw, ACR_GEN1_MODEL_SCALE, &g_ac_lit);
        return;
    }
    const int anim = shown_anim(who, ac, m, &tick, &loop);
    g_look[who].layer_frac = g_smooth_anim ? acr_gen1_tick_fraction(ac) : 1.0f;
    if (!g_smooth_anim) {
        g_blend[who].ok = 0;
        acr_pose_play(&m->skel, &m->anims, anim, (unsigned)tick, &pose);
        draw_aimed(who, m, &pose, now, x, y, z, yaw);
        return;
    }
    acr_pose_play_smooth(&m->skel, &m->anims, anim, tick, loop, &pose);
    if (g_blend[who].ok && g_blend[who].anim != anim) {
        /* The game freezes each joint where it was drawn and moves it to
         * the new animation a step a tick (pose routine 0x80059624). */
        g_blend[who].fade_step = acr_gen1_pose_fade_step_legs(g_blend[who].anim, anim, g_look[who].drive_walk);
        g_blend[who].from = g_blend[who].drawn;
        g_blend[who].fade_ns = g_blend[who].fade_step ? now : 0;
    }
    if (g_blend[who].ok && g_blend[who].fade_ns) {
        const float ticks = (float)(now - g_blend[who].fade_ns) / (float)ACR_GEN1_TICK_NS;
        const float t = acr_gen1_pose_fade_amount(g_blend[who].fade_step, ticks);
        if (t >= 1.0f) g_blend[who].fade_ns = 0;
        else acr_pose_mix(&m->skel, &g_blend[who].from, &pose, t, &pose);
    }
    g_blend[who].anim = anim; g_blend[who].drawn = pose; g_blend[who].ok = 1;
    draw_aimed(who, m, &pose, now, x, y, z, yaw);
}

/* World point -> HUD grid (hud_w x 480) through proj*view; 0 if behind. */
static int to_hud(const float proj[16], const float view[16], vec3 p, float hud_w, float *hx, float *hy) {
    float e[4], c[4];
    const float in[4] = { p.x, p.y, p.z, 1 };
    for (int r = 0; r < 4; ++r) e[r] = view[r] * in[0] + view[4 + r] * in[1] + view[8 + r] * in[2] + view[12 + r] * in[3];
    for (int r = 0; r < 4; ++r) c[r] = proj[r] * e[0] + proj[4 + r] * e[1] + proj[8 + r] * e[2] + proj[12 + r] * e[3];
    if (c[3] < 50.0f) return 0;
    *hx = (c[0] / c[3] * 0.5f + 0.5f) * hud_w;
    *hy = (0.5f - c[1] / c[3] * 0.5f) * 480.0f;
    return 1;
}

/* SDL hands GL functions back as function pointers; the renderer wants void *. */
static void *gl_proc(const char *name) {
    SDL_FunctionPointer f = SDL_GL_GetProcAddress(name);
    void *p;
    memcpy(&p, &f, sizeof p);
    return p;
}

/* ---------------- main ---------------- */

/* Index of the controller with this id in pads[], or `fallback`. */
/* Controllers 3 and 4 (pads[2], pads[3]): open only for a 3-4 player
 * Rogue Arena co-op fight on this PC, so they never stand in for players 1
 * and 2 anywhere else. */
static int pad_is_open(SDL_Gamepad *const pads[4], SDL_JoystickID id) {
    for (int k = 0; k < 4; ++k) if (pads[k] && SDL_GetGamepadID(pads[k]) == id) return 1;
    return 0;
}
static void pads_open_extra(SDL_Gamepad *pads[4]) {
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (int i = 0; ids && i < count; ++i) {
        if (pad_is_open(pads, ids[i])) continue;
        for (int k = 2; k < 4; ++k) if (!pads[k]) { pads[k] = SDL_OpenGamepad(ids[i]); break; }
    }
    SDL_free(ids);
}
/* How many controllers are connected (the 3-4 player Rogue Arena screens say so). */
static void pads_count_tell(void) {
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    SDL_free(ids);
    rogue_set_pads(count);
}
static void pads_close_extra(SDL_Gamepad *pads[4]) {
    for (int k = 2; k < 4; ++k) if (pads[k]) { SDL_CloseGamepad(pads[k]); pads[k] = NULL; }
}
/* An event from controller 3 or 4: its player's fighter (2, 3), else -1. */
static int extra_pad_of(SDL_Gamepad *const pads[4], SDL_JoystickID id) {
    for (int k = 2; k < 4; ++k) if (pads[k] && SDL_GetGamepadID(pads[k]) == id) return k;
    return -1;
}

static int player_of(SDL_Gamepad *const pads[2], SDL_JoystickID id, int fallback) {
    for (int k = 0; k < 2; ++k)
        if (pads[k] && SDL_GetGamepadID(pads[k]) == id) return k;
    return fallback;
}

/* Test: the target's start, ACR_DIST units ahead of player 1 (default
 * 5,000) and ACR_SIDE to their right, for measuring against the recomp. */
static int target_dist(void) { const char *e = SDL_getenv("ACR_DIST"); return e ? SDL_atoi(e) : 5000; }
static int target_side(void) { const char *e = SDL_getenv("ACR_SIDE"); return e ? SDL_atoi(e) : 0; }

static int g_direct_test = 0;   /* part arguments given: no garage */
/* The pause menu (offline fights, not --test): Start / Esc. The fight stands
 * still; RESUME or QUIT (a Rogue / arena / mission fight: giving up, a loss). */
static int g_paused = 0, g_pause_sel = 0;
static int g_moa_just_imported = 0;   /* this run imported Master of Arena: ask for Phantasma next */
static int g_reimport_picking = 0;    /* SETTINGS > RE-IMPORT DISC opened the file picker */
static int g_emblem_picking = 0;      /* EMBLEM > YOURS > ADD opened the file picker */
static int g_pp_picking = 0;          /* the ARENA screen opened the file picker for Phantasma */

/* The Project Phantasma disc's arena is in the import. */
static int phantasma_imported(const char *dir) {
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/arena/09-phantasma/01.toml", dir);
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}
static long g_new_credits = 80000;   /* a new game's credits (--credits N) */
static int g_tick_rate = 60;   /* test: steps a second; 22 = Gen 1's own pace */
static int g_landing_anim = 0; /* test: the old stand-in landing curve instead of the disc's (F3 / Back + R3) */
static const int k_tick_rates[] = { 22, 30, 45, 60 };

/* Starts the clock at the chosen rate. Faster than Gen 1, the game's rules
 * still run 22 times a second between steps, so every rate plays at the
 * game's pace; the extra steps only make the drawing smoother. */
static void set_rate(acr_clock *clock, acr_gen1_ac_def *def, int rate) {
    if (rate == 22 || rate <= 0) {
        acr_clock_init_ns(clock, ACR_GEN1_TICK_NS, 8);
        def->step_rate = def->gen1_rate = 0;
    } else {
        acr_clock_init(clock, (uint32_t)rate, 8);
        def->step_rate = (uint16_t)rate;
        def->gen1_rate = 22;
    }
}

/* Next part index in a slot that exists in the import (wraps around). */
static int next_part(const char *dir, int parts[SLOT_COUNT], int slot, demo_ac *data) {
    const int start = parts[slot];
    char err[256];
    for (int step = 1; step <= 40; ++step) {
        parts[slot] = (start + step) % 40;
        if (demo_load(dir, parts, data, err, sizeof err)) return 1;
    }
    parts[slot] = start;
    return demo_load(dir, parts, data, err, sizeof err);
}

/* Computer opponent (docs/AI.md): 0 = a target that stands still, else
 * the preset that flies it (ACR_GEN1_AI_*), or AI_FROM_FILE = the --ai-file
 * profile. (The library's ACR_GEN1_AI_CUSTOM is 0, the same as "still", so
 * the test build keeps its own number for the file: F4 used to stick on
 * the still target.) */
#define AI_FROM_FILE 100
#define AI_ROGUE 101                     /* the Rogue Arena opponent's own pilot */

/* The screen the game is on. 2-5 are the network screens (net_menu.c,
 * net_brief_ui.c): 2 the NETWORK menu, 3 a match's status, 4 its end,
 * 5 the mission-briefing editor. */
#define MODE_GARAGE     0
#define MODE_FIGHT      1
#define MODE_NET_FIRST  2
#define MODE_NET_LAST   5
#define MODE_ROGUE      10
#define MODE_CONTROLS   11
#define MODE_ARENA      12
#define MODE_MISSIONS   13
#define MODE_SETTINGS   14
#define MODE_UPDATE     15   /* SETTINGS > UPDATES (Android, Windows, Linux) */
#define MODE_TWO_GAP    16   /* two hubs: the frame between the hubs and a fight together (nothing shown) */
#define MODE_MAIL       30   /* MISSION > MAIL: the inbox (mail.c) */
#define MODE_AIPILOT    31   /* GARAGE > AI PILOT: AI pilot training (ai_pilot.c) */
#define MODE_SAVELOC    32   /* DATA > SAVE LOCATION, Android (save_loc.c) */
#define MODE_AC1WB      33   /* ARENA > ARMORED CORE: the AC1 workbench, when on (ac1_workbench.c) */
#define MODE_GEN2_GARAGE 34  /* [Gen2] GARAGE > GEN 2 GARAGE: AC2's assembly and shop (gen2_garage.c, B2) */
#define MODE_CAREER     35   /* MISSION > PILOT CAREER (career.c, docs/CAREER.md) */
#define MODE_GEN2_MISSIONS 41 /* [Gen2] MISSION > AC2 MISSIONS: AC2's story missions (gen2_missions.c) */
static int g_gen2_fly_stage = -1;        /* [Gen2] AC2 MISSIONS: the map GEN 2 TEST flies next (-1: its arena) */
#define MODE_SAVES      17   /* SYSTEM > SAVE / LOAD: the save list (and player 2's save pick) */
#define MODE_TITLE      37   /* the title screen (title.h): PRESS START; idle, the demo and the intro movie */
static int g_ai_mode = 0;
static int g_was_fight;                  /* the last frame drawn was the fight (menu A latch) */
static acr_gen1_ai_profile g_rogue_prof;
static int g_plus2 = 0;                  /* the opponent's Human PLUS level (Rogue Arena) */
static int g_plus_ai[ACR_GEN1_MAX_FIGHTERS - 2];   /* Human PLUS levels of fighters 2 and up (Rogue Arena co-op: 2, 3; [2] until 2026-12-12, read past its end in big fights) */
static int g_training_go = 0;            /* MISSION > TRAINING was picked: launch it next frame */
static int g_rogue_fight = 0;            /* a menu-run fight is on: 1 Rogue Arena, 2 the Arena, 3 a mission, 4 Rogue Arena co-op, 5 SPAR, 6 title films, 7 QUICK MATCH's AI fill-in */
/* The first fighter of team 1 in a fight of more than two (SETUP_FIGHTER):
 * 2 as co-op (players 0, 1 against the rest); 1 for a Rogue Arena solo
 * bonus round, the player against fighters 1 and 2 (2026-12-15). */
static int g_team1_from = 2;
/* Rogue Arena co-op with 3-4 players on this PC (2026-12-15): fighters 0 ..
 * g_rogue_local - 1 are the players (3 and 4 on controllers 3 and 4, the
 * four-way split screen); g_rogue_ffa: the final duel, everyone on their
 * own team. g_down_at: the order fighters went down (1 the first; 0 still
 * up), for the free-for-all's ranks. */
static int g_rogue_local = 2;
static int g_rogue_ffa;
static int g_down_at[ACR_GEN1_MAX_FIGHTERS], g_downs;
#define LOCAL_N() (g_rogue_fight == 4 && !g_net ? g_rogue_local : 2)
static int g_spar_go = 0;                /* GARAGE > AI PILOT > SPAR: FIGHT was pressed (ai_pilot.h) */
static int g_spar_back = MODE_AIPILOT;   /* where SPAR's fight goes back to: AI PILOT, or the AC1 workbench's TEST FIGHT */
/* The title screen's films (title.h, docs/TITLE.md): g_rogue_fight 6 is a
 * demo (g_title_movie 0) or the intro movie (1), two disc arena ACs both
 * flown by their own pilots, booked nowhere. */
static int g_title_go = 0;               /* 1: start a demo, 2: start the intro movie (next frame) */
static int g_title_movie = 0;            /* the film on now is the movie */
static int g_title_quit = 0;             /* a press during the film: back to the title */
static Uint64 g_title_film_ms = 0;       /* when the film started (after its loading card) */
static char g_title_name[2][48];         /* the two ACs' names, for the overlay */
static uint16_t g_title_opts[2];         /* their option parts */
static int g_ac1_picking = 0;            /* the AC1 workbench opened the file picker for the AC1 disc */
/* AC1 workbench (owner, 2026-12-04): Nine-Ball, Hustler One's AC, fires its
 * WG-XP2000 pulse rifle with WG-HG512's stun (impact 4) and a tick sooner
 * (refire wait 6 -> 5). Only that AC: the AI's Nine-Ball in the workbench's
 * TEST FIGHT, and player 1 flying as Hustler One (owner's choice: his fights
 * as him have it too). Offline only (both PCs would have to agree online).
 * Not Master of Arena's Nine-Ball, not the part for anyone else. Fighter k's
 * weapons are its own copies (SETUP_FIGHTER), so nothing else changes. */
#define AC1WB_NINE_BALL_IMPACT 4     /* WG-HG512's */
#define AC1WB_NINE_BALL_INTERVAL 5   /* the XP2000's own is 6 */
static void wb_nine_ball(int k, acr_gen1_fighter *f) {
    if (!ac1wb_on() || g_net) return;
    const int ai_ = k == 1 && g_rogue_fight == 5 && g_spar_back == MODE_AC1WB && ac1wb_test_raven() == 0;
    const int me_ = k == 0 && ac1wb_flying() == 0;
    if (!ai_ && !me_) return;
    for (int w = 0; w < f->weapons; ++w) {
        acr_gen1_weapon *wp = &f->weapon[w];
        if (SDL_strcmp(wp->name, "WG-XP2000")) continue;
        wp->impact = AC1WB_NINE_BALL_IMPACT;
        if (wp->interval > AC1WB_NINE_BALL_INTERVAL) wp->interval = AC1WB_NINE_BALL_INTERVAL;
        SDL_Log("ac1 workbench: Nine-Ball's WG-XP2000 (fighter %d): impact %d, refire wait %d", k, wp->impact, wp->interval);
    }
}
static int32_t g_round_start_ms = 120000; /* a round's length (the Arena's timer can change it) */
static int g_round_clock = 1;            /* 0 = no time limit (the Arena's NONE) */
static int g_fight_ms = 0;               /* the fight's live time (after READY), clock or not: challenge boards (docs/CHALLENGES.md) */
/* The pre-fight intro (GRAPHICS > FIGHT INTRO, fight_intro.h): the names
 * its card and plates show, by fighter; g_intro_arm makes the next
 * SETUP_FIGHTERS start the round that far before READY (offline; online
 * the match's rules.intro_ms). Testing: ACR_NO_INTRO=1 turns it off. */
static char g_intro_ac[ACR_GEN1_MAX_FIGHTERS][48], g_intro_pilot[ACR_GEN1_MAX_FIGHTERS][48];
static const char *g_intro_mode = "";
static int g_intro_arm;
/* A mission spec's fade (ACR_MSO_FADE_*): to or from white / black over
 * `ticks` mission ticks from `at`; a fade to a colour holds it until the
 * next fade. Drawn over the whole fight screen. */
static struct { int on, white, in; uint32_t ticks, at; } g_mfade;
static int g_intro_had[2];   /* this view's round started with the intro: READY eases the camera and fades the HUD in */
static float g_intro_eye[2][3], g_intro_look[2][3];   /* where the intro's camera stood last (READY eases from there) */
/* A mission file's squad intro (mission_intro.h) on the intro's clock: on,
 * where each squad AC and the player end up, whether the player was let
 * fall yet, and the intro's last moment (a skip respawns them all there). */
static struct {
    int on, squad, dropped, moved;
    uint16_t run;              /* the squad's facing on its run past */
    acr_gen1_mission_spot stop[3], own;
    acr_gen1_mission_spot far[3], end[3];   /* put out at the cut / on a skip, facing the player */
    float last_t;
} g_mintro;
/* A mission file's battle intro (mission_intro.h `intro = "battle"`): on, the
 * forces counted yet, the player put on its run yet, your start and the run's
 * start, the middle of each force, the plates' counts, the intro's last moment. */
static struct {
    int on, counted, ran;
    acr_gen1_mission_spot own, run_from;
    float foe[3], side[3];
    battle_intro_counts n;
    float last_t;
    /* the style (ACR_GEN1_INTRO_*, mission_intro.h "More camera intros"),
     * its length, when you're put on your run (or your start), your run's
     * length (0: you stand on your start); the lead enemy AC (unit, -1
     * none), where it stood at the count, its names and line */
    int style, total, run_len;
    float run_at;
    int rival, rival_tactic, rival_boss;
    float rival_at[3];
    const char *rival_ac, *rival_pilot, *rival_line;
    int recon_picked;
    float recon_turn;
} g_bintro;
/* Enemy AC pilots' radio lines in our missions (owner, 2026-12-14: "enemy
 * AC's in missions should get their own intros and voice lines"): the lead
 * opens, each says something when hurt past half and when it goes down,
 * one left standing answers a teammate's loss, and one taunts you once your
 * AP is low. AC units (`ac_unit`) and a mission's squad ACs. Lines from
 * missions_pilot_line, shown in the radio box as "PILOT: line"; at most one
 * every 3.5 s, a downed pilot's own line first. Index: unit u, or 64 + k
 * for squad fighter k. */
static struct {
    int opened, taunted, pending_lost;
    uint32_t next_ms, lost_at;
    uint8_t hurt[ACR_GEN1_MAX_UNITS + ACR_GEN1_MAX_FIGHTERS], down[ACR_GEN1_MAX_UNITS + ACR_GEN1_MAX_FIGHTERS];
    int32_t own_ap_max, ap_max[ACR_GEN1_MAX_FIGHTERS];
    uint8_t boss_phase[ACR_GEN1_MAX_UNITS];   /* a boss AC's phase last spoken for (2026-12-17) */
} g_voice;
/* A boss AC's lines when its mission file has none of its own (boss_lines). */
static const char *boss_default_line(int k) {
    static const char *const k_lines[4] = { "So you're the one they sent. Let's see what you've got.",
                                            "Not bad. Now I'm taking this seriously.",
                                            "Enough! All systems, full output!",
                                            "Impossible... beaten by..." };
    const char *own = missions_boss_line(k);
    return own ? own : k >= 0 && k < 4 ? k_lines[k] : NULL;
}
static void radio_say(const char *t);
static void voice_say(const char *pilot, const char *line, int force) {
    const uint32_t now = SDL_GetTicks();
    if (!line || (!force && now < g_voice.next_ms)) return;
    char t[160];
    SDL_snprintf(t, sizeof t, "%s: %s", pilot && pilot[0] ? pilot : "ENEMY AC", line);
    radio_say(t);
    g_voice.next_ms = now + 3500;
}
static int intro_wanted(void) { return g_settings.fight_intro && !SDL_getenv("ACR_NO_INTRO"); }
static void intro_name(int k, const char *ac, const char *pilot) {
    if (k < 0 || k >= ACR_GEN1_MAX_FIGHTERS) return;
    SDL_strlcpy(g_intro_ac[k], ac ? ac : "", sizeof g_intro_ac[k]);
    SDL_strlcpy(g_intro_pilot[k], pilot ? pilot : "", sizeof g_intro_pilot[k]);
}
/* A menu fight's "AC / PILOT" (rogue_fight.name). */
static void intro_name_pair(int k, const char *both) {
    char ac[48];
    SDL_strlcpy(ac, both ? both : "", sizeof ac);
    char *cut = SDL_strstr(ac, " / ");
    const char *pilot = cut ? cut + 3 : "";
    char pl[48];
    SDL_strlcpy(pl, pilot, sizeof pl);
    if (cut) *cut = 0;
    intro_name(k, ac, pl);
}
static void intro_clear_names(void) {
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) intro_name(k, "", "");
}
/* Team intro (owner, 2026-12-13: "If matches are larger than 1v1 we should
 * change how intros are done for each team"): with more than two ACs the
 * intro's close-ups are team shots. This view's team and the team it faces
 * (the one with an AC nearest this view's team): their middles, how far
 * they spread, the facing team's number, and how many teams there are. */
typedef struct intro_teams {
    float own[3], foe[3], own_r, foe_r, foe_yaw;
    int own_team, foe_team, teams, members[ACR_GEN1_MAX_TEAMS];
} intro_teams;
static void intro_team_find(const acr_gen1_battle *b, int view, intro_teams *it) {
    const int n = acr_gen1_battle_fighters(b);
    float sum[ACR_GEN1_MAX_TEAMS][3] = { { 0 } };
    SDL_zerop(it);
    for (int k = 0; k < n; ++k) {
        const int t = acr_gen1_battle_team(b, k);
        if (!it->members[t]++) ++it->teams;
        sum[t][0] += (float)b->f[k].ac.sx / 64.0f; sum[t][1] += -(float)b->f[k].ac.sy / 64.0f; sum[t][2] += (float)b->f[k].ac.sz / 64.0f;
    }
    it->own_team = acr_gen1_battle_team(b, view);
    for (int c = 0; c < 3; ++c) it->own[c] = sum[it->own_team][c] / (float)it->members[it->own_team];
    float best = -1.0f;
    it->foe_team = it->own_team == 0 ? 1 : 0;
    for (int k = 0; k < n; ++k) {   /* the facing team: its AC nearest our middle */
        const int t = acr_gen1_battle_team(b, k);
        if (t == it->own_team) continue;
        const float dx = (float)b->f[k].ac.sx / 64.0f - it->own[0], dz = (float)b->f[k].ac.sz / 64.0f - it->own[2];
        if (best < 0 || dx * dx + dz * dz < best) { best = dx * dx + dz * dz; it->foe_team = t; }
    }
    if (it->members[it->foe_team])
        for (int c = 0; c < 3; ++c) it->foe[c] = sum[it->foe_team][c] / (float)it->members[it->foe_team];
    for (int k = 0; k < n; ++k) {
        const int t = acr_gen1_battle_team(b, k);
        if (t != it->own_team && t != it->foe_team) continue;
        const float *m = t == it->own_team ? it->own : it->foe;
        const float dx = (float)b->f[k].ac.sx / 64.0f - m[0], dz = (float)b->f[k].ac.sz / 64.0f - m[2];
        const float r = SDL_sqrtf(dx * dx + dz * dz);
        if (t == it->own_team && r > it->own_r) it->own_r = r;
        if (t == it->foe_team && r > it->foe_r) it->foe_r = r;
    }
    if (it->members[it->own_team] < 2) it->own_r = 0;   /* one AC: its own close-up */
    if (it->members[it->foe_team] < 2) it->foe_r = 0;
    if (it->own_r > 0 && it->own_r < 200) it->own_r = 200;
    if (it->foe_r > 0 && it->foe_r < 200) it->foe_r = 200;
    it->foe_yaw = SDL_atan2f(it->own[0] - it->foe[0], it->own[2] - it->foe[2]);   /* the facing team looks our way */
}
/* "TEAM 2" and its pilots ("ACE, ZIO, AI, AI"), for the plates. */
static void intro_team_names(const acr_gen1_battle *b, int team, char *name, size_t name_size, char *list, size_t list_size) {
    SDL_snprintf(name, name_size, "TEAM %d", team + 1);
    list[0] = 0;
    int shown = 0, more = 0;
    for (int k = 0; k < acr_gen1_battle_fighters(b); ++k) {
        if (acr_gen1_battle_team(b, k) != team) continue;
        if (shown >= 6) { ++more; continue; }
        const char *who = g_intro_pilot[k][0] ? g_intro_pilot[k] : g_intro_ac[k][0] ? g_intro_ac[k] : "AI";
        if (shown++) SDL_strlcat(list, ", ", list_size);
        SDL_strlcat(list, who, list_size);
    }
    if (more) { char m[16]; SDL_snprintf(m, sizeof m, " +%d", more); SDL_strlcat(list, m, list_size); }
}
static acr_gen1_ai g_ai[ACR_GEN1_MAX_FIGHTERS];
static unsigned g_ai_round = 0;
#define MISSION_FADE_MS 1500   /* a mission's end: the fade to black after it is decided */
static Uint64 g_endcam_t0;   /* the fight ended then (end_cam.h), 0 while it runs */
static int g_endcam_ko;      /* ... with an AC down */
#define MISSION_END_MS  2600   /* ... and on to the debrief (black for the last 1.1 s) */
static int g_autopilot = 0;              /* player 1 flown by the AI too (AI against AI) */

/* Community rankings (docs/RANKINGS.md): --rank-fight A B or --rank-pairs
 * FILE fights Community Arena builds against each other, both flown by the
 * community pilot, on one stage, as fast as the PC can step them, and
 * prints one RANK line a fight on stdout. Each fight is best of
 * g_rank_rounds; the sides swap every round (A starts on side 1 in rounds
 * 1, 3, ...). Nothing is booked in the player's record. */
#define RANK_MAX_PAIRS 4096
static int g_rank = 0;
static int g_ranker = 0;                 /* --ranker: the ACR Ranker's window (ranker.h) */
static int g_rank_go = 0;                /* start the next round (or the next pair) */
static char (*g_rank_pair)[2][16];       /* [RANK_MAX_PAIRS] */
static int g_rank_pairs = 0, g_rank_at = 0;
static int g_rank_rounds = 5, g_rank_stage = 27;
static int g_rank_round = 0, g_rank_wins[2], g_rank_draws, g_rank_swap;
static int g_rank_ap[2];                 /* AP % at the end of the latest round, A and B */
static int g_rank_ap_sum[2];             /* AP % left summed over the pair's rounds (a tie-break) */
static long g_rank_steps;                /* steps run in this pair's fight */
static uint16_t g_rank_opts0;            /* fighter 0's options this round */
static acr_gen1_ai_profile g_rank_ai0;   /* fighter 0's pilot this round (fighter 1's is the arena fight's) */

static void rank_add_pair(const char *a, const char *b) {
    if (g_rank_pairs >= RANK_MAX_PAIRS || !a[0] || !b[0]) return;
    if (!g_rank_pair) g_rank_pair = calloc(RANK_MAX_PAIRS, sizeof *g_rank_pair);
    if (!g_rank_pair) return;
    SDL_strlcpy(g_rank_pair[g_rank_pairs][0], a, sizeof g_rank_pair[0][0]);
    SDL_strlcpy(g_rank_pair[g_rank_pairs][1], b, sizeof g_rank_pair[0][1]);
    ++g_rank_pairs;
}

/* A pairs file: "CODE CODE" a line; '#' starts a comment. */
static void rank_read_pairs(const char *path) {
    char *text = (char *)SDL_LoadFile(path, NULL);
    if (!text) { printf("RANK-ERROR can't read %s\n", path); fflush(stdout); return; }
    for (char *line = text; line && *line;) {
        char *end = strchr(line, '\n');
        if (end) *end = 0;
        char a[16] = "", b[16] = "";
        if (line[0] != '#' && sscanf(line, "%15s %15s", a, b) == 2) rank_add_pair(a, b);
        line = end ? end + 1 : NULL;
    }
    SDL_free(text);
}

/* Sets up this round of the current pair as the Arena's fight. 0: no pair
 * left (every code missing from the list is reported and skipped). */
static int rank_prepare_round(void) {
    while (g_rank_at < g_rank_pairs) {
        const char *a = g_rank_pair[g_rank_at][0], *b = g_rank_pair[g_rank_at][1];
        /* Fair whichever way round a pair is listed: the code that sorts
         * first takes side 1 in rounds 1, 3, ...; each pilot's random
         * numbers come from its own build's code (rank_seed). */
        g_rank_swap = (g_rank_round & 1) ^ (SDL_strcasecmp(a, b) > 0);
        if (arena_rank_prepare(g_rank_swap ? b : a, g_rank_swap ? a : b, g_rank_stage, &g_rank_opts0, &g_rank_ai0)) {
            return 1;
        }
        printf("RANK-ERROR %s %s not in the community list\n", a, b);
        fflush(stdout);
        ++g_rank_at;
        g_rank_round = 0;
    }
    return 0;
}

/* Fighter k's pilot's random numbers this round: from its build's code, so
 * a pair's fight doesn't depend on the order it is listed in or on what
 * ran before it. */
static uint32_t rank_seed(int k) {
    const char *code = g_rank_pair[g_rank_at][(k == 0) == !g_rank_swap ? 0 : 1];
    uint32_t h = 2166136261u;
    for (const char *c = code; *c; ++c) h = (h ^ (uint8_t)SDL_toupper(*c)) * 16777619u;
    return h + (uint32_t)g_rank_round * 0x9E3779B9u;
}

/* A round ended with `result` (1 or 2: that fighter won, 3 a draw).
 * 1: the pair goes on to another round. */
static int rank_round_over(int result, const acr_gen1_battle *b, int32_t time_left_ms, int32_t round_ms) {
    const int a_side = g_rank_swap ? 1 : 0;
    const int win = result == 3 || result == 0 ? -1 : (result - 1 == a_side ? 0 : 1);   /* 0 A, 1 B */
    if (win < 0) ++g_rank_draws; else ++g_rank_wins[win];
    for (int k = 0; k < 2; ++k) {
        const acr_gen1_fighter *f = &b->f[k == 0 ? a_side : 1 - a_side];
        g_rank_ap[k] = f->ap_max > 0 ? (int)((long)(f->ap > 0 ? f->ap : 0) * 100 / f->ap_max) : 0;
    }
    for (int k = 0; k < 2; ++k) {   /* the log: what each AC carried and fired */
        const acr_gen1_fighter *f = &b->f[k == 0 ? a_side : 1 - a_side];
        char line[160] = "";
        for (int w = 0; w < f->weapons && w < 8; ++w) {
            char one[32];
            SDL_snprintf(one, sizeof one, " %d/%d", (int)(f->weapon[w].ammo - f->ammo[w]), (int)f->weapon[w].ammo);
            SDL_strlcat(line, one, sizeof line);
        }
        SDL_Log("rankings: %s weapons %d, fired/ammo:%s", k ? "b" : "a", f->weapons, line);
    }
    g_rank_ap_sum[0] += g_rank_ap[0];
    g_rank_ap_sum[1] += g_rank_ap[1];
    printf("RANK-ROUND a=%s b=%s round=%d winner=%s ap=%d:%d time_ms=%d%s\n",
           g_rank_pair[g_rank_at][0], g_rank_pair[g_rank_at][1], g_rank_round + 1,
           win == 0 ? "a" : win == 1 ? "b" : "draw", g_rank_ap[0], g_rank_ap[1],
           (int)(round_ms - time_left_ms), time_left_ms <= 0 ? " time_up" : "");
    fflush(stdout);
    ++g_rank_round;
    const int need = g_rank_rounds / 2 + 1;
    if (g_rank_round < g_rank_rounds && g_rank_wins[0] < need && g_rank_wins[1] < need) return 1;
    printf("RANK a=%s b=%s wins=%d:%d draws=%d ap=%d:%d rounds=%d steps=%ld\n",
           g_rank_pair[g_rank_at][0], g_rank_pair[g_rank_at][1], g_rank_wins[0], g_rank_wins[1],
           g_rank_draws, g_rank_ap_sum[0], g_rank_ap_sum[1], g_rank_round, g_rank_steps);
    fflush(stdout);
    ++g_rank_at;
    g_rank_round = g_rank_wins[0] = g_rank_wins[1] = g_rank_draws = 0;
    g_rank_ap_sum[0] = g_rank_ap_sum[1] = 0;
    g_rank_steps = 0;
    return 0;
}
static acr_gen1_ai_profile g_ai_file_prof;
static int g_ai_file_ok = 0;

/* [Gen2] GEN 2 TEST against an arena Raven: its own pilot flies in
 * BALANCED's place (BACK+UP still steps through the presets). */
static int gen2_own_pilot(int mode) {
    if (!ACR_GEN2 || !g_gen2_menu || mode != ACR_GEN1_AI_BALANCED || !GEN2_ON()) return 0;
    gen2_link_ready();
    return g_gen2_ai_ok;
}

static int ai_preset_of(const char *s) {
    for (int k = 1; k < ACR_GEN1_AI_PRESETS; ++k)
        if (!SDL_strcasecmp(s, acr_gen1_ai_preset_name(k))) return k;
    const int n = atoi(s);
    return n >= 0 && n < ACR_GEN1_AI_PRESETS ? n : ACR_GEN1_AI_BALANCED;
}

/* The profile a mode flies: a preset, or the file's. */
static acr_gen1_ai_profile ai_profile(int mode) {
    acr_gen1_ai_profile p;
    if (gen2_own_pilot(mode)) return g_gen2_ai;   /* [Gen2] an arena Raven's own pilot */
    if (mode == AI_FROM_FILE && g_ai_file_ok) return g_ai_file_prof;
    if (mode == AI_ROGUE) return g_rogue_prof;
    acr_gen1_ai_preset(&p, mode > 0 && mode < ACR_GEN1_AI_PRESETS ? mode : ACR_GEN1_AI_BALANCED);
    return p;
}

static void load_ai_file(const char *path) {
    size_t size = 0;
    char *text = (char *)SDL_LoadFile(path, &size);
    if (!text) { SDL_Log("AI profile %s: can't read it", path); return; }
    acr_gen1_ai_preset(&g_ai_file_prof, ACR_GEN1_AI_BALANCED);
    g_ai_file_prof.preset = ACR_GEN1_AI_CUSTOM;
    g_ai_file_ok = acr_gen1_ai_parse(&g_ai_file_prof, text);
    if (g_ai_file_ok) g_ai_mode = AI_FROM_FILE;
    SDL_free(text);
}

static int parse_args(int argc, char **argv, const char **dir, int parts[SLOT_COUNT]) {
    /* Master of Arena's starting AC. */
    static const int k_default[SLOT_COUNT] = { 0, 0, 5, 1, 0, 1, 0, 40, 0, 0, 3 };
    memcpy(parts, k_default, sizeof k_default);
    for (int i = 1; i < argc; ++i) {
        int slot = -1;
        if (!strcmp(argv[i], "--legs")) slot = SLOT_LEGS;
        else if (!strcmp(argv[i], "--booster")) slot = SLOT_BOOSTER;
        else if (!strcmp(argv[i], "--core")) slot = SLOT_CORE;
        else if (!strcmp(argv[i], "--arms")) slot = SLOT_ARMS;
        else if (!strcmp(argv[i], "--gen")) slot = SLOT_GEN;
        else if (!strcmp(argv[i], "--head")) slot = SLOT_HEAD;   /* testing (e.g. a head with no radar) */
        else if (!strcmp(argv[i], "--back-r")) slot = SLOT_BACK_R;   /* testing: 255 = none */
        else if (!strcmp(argv[i], "--back")) slot = SLOT_BACK_L;
        else if (!strcmp(argv[i], "--hand")) slot = SLOT_HAND;   /* testing: the reference shots in docs/feel */
        if (!strcmp(argv[i], "--tick") && i + 1 < argc) { g_tick_rate = atoi(argv[++i]); continue; }
        if (!strcmp(argv[i], "--credits") && i + 1 < argc) { g_new_credits = atol(argv[++i]); continue; }
        if (!strcmp(argv[i], "--test")) { g_direct_test = 1; continue; }
        if (!strcmp(argv[i], "--gen2")) { g_gen2_on = 1; continue; }
        if (!strcmp(argv[i], "--hud-wide")) { g_hud_frame = BATTLE_HUD_FRAME_WIDE; g_hud_frame_arg = 1; continue; }
        if (!strcmp(argv[i], "--ai") && i + 1 < argc) { g_ai_mode = ai_preset_of(argv[++i]); if (!g_ai_mode) g_ai_mode = 1; continue; }
        if (!strcmp(argv[i], "--ai-file") && i + 1 < argc) { load_ai_file(argv[++i]); continue; }
        if (!strcmp(argv[i], "--ai-vs-ai")) { g_autopilot = 1; if (!g_ai_mode) g_ai_mode = 1; continue; }
        if (!strcmp(argv[i], "--rank-fight") && i + 2 < argc) { g_rank = 1; rank_add_pair(argv[i + 1], argv[i + 2]); i += 2; continue; }
        if (!strcmp(argv[i], "--rank-pairs") && i + 1 < argc) { g_rank = 1; rank_read_pairs(argv[++i]); continue; }
        if (!strcmp(argv[i], "--ranker")) { g_ranker = 1; continue; }
        if (!strcmp(argv[i], "--rank-rounds") && i + 1 < argc) { g_rank_rounds = atoi(argv[++i]); if (g_rank_rounds < 1) g_rank_rounds = 1; continue; }
        if (!strcmp(argv[i], "--rank-stage") && i + 1 < argc) { g_rank_stage = atoi(argv[++i]); continue; }
        if (!strcmp(argv[i], "--host")) {
            g_net_cmd = 1; g_direct_test = 1;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') g_net_port = atoi(argv[++i]);
            continue;
        }
        if (!strcmp(argv[i], "--join") && i + 1 < argc) { g_net_cmd = 2; g_net_join = argv[++i]; g_direct_test = 1; continue; }
        if (!strcmp(argv[i], "--host-online")) { g_net_cmd = 1; g_net_online = 1; g_direct_test = 1; continue; }
        if (!strcmp(argv[i], "--join-lobby") && i + 1 < argc) { g_net_cmd = 2; g_net_online = 1; g_net_lobby = argv[++i]; g_direct_test = 1; continue; }
        if (!strcmp(argv[i], "--join-brief") && i + 1 < argc) { g_net_cmd = 2; g_net_online = 1; g_net_brief = argv[++i]; g_direct_test = 1; continue; }
        if (!strcmp(argv[i], "--guest-port") && i + 1 < argc) { g_net_guest_port = atoi(argv[++i]); continue; }
        if (!strcmp(argv[i], "--readback") && i + 1 < argc) { g_net_readback = argv[++i]; continue; }
        if (!strcmp(argv[i], "--net-delay") && i + 1 < argc) { g_net_delay = atoi(argv[++i]); continue; }
        if (!strcmp(argv[i], "--coop") && i + 1 < argc) { g_net_coop = atoi(argv[++i]); continue; }
        if (!strcmp(argv[i], "--big") && i + 1 < argc) {   /* testing: a big fight straight away */
            const int n_ = atoi(argv[++i]);   /* (SDL_clamp reads its argument more than once) */
            g_big = SDL_clamp(n_, 3, ACR_GEN1_MAX_FIGHTERS);
            g_direct_test = 1;
            if (!g_ai_mode) g_ai_mode = 1;
            continue;
        }
        if (!strcmp(argv[i], "--party-host")) {
            g_party_cmd = 1; g_direct_test = 1;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') g_party_port = atoi(argv[++i]);
            continue;
        }
        if (!strcmp(argv[i], "--party-join") && i + 1 < argc) { g_party_cmd = 2; g_party_join = argv[++i]; g_direct_test = 1; continue; }
        if (!strcmp(argv[i], "--party-mission") && i + 1 < argc) { SDL_strlcpy(g_party_mission, argv[++i], sizeof g_party_mission); continue; }
        if (!strcmp(argv[i], "--party-versus")) { g_party_vs = 1; continue; }
        if (!strcmp(argv[i], "--party-acs") && i + 1 < argc) { const int n_ = atoi(argv[++i]); g_party_acs = SDL_clamp(n_, 2, ACR_GEN1_MAX_FIGHTERS); continue; }
        if (!strcmp(argv[i], "--teams") && i + 1 < argc) { const int t_ = atoi(argv[++i]); g_big_teams = SDL_clamp(t_, 2, ACR_GEN1_MAX_TEAMS); continue; }
        if (!strcmp(argv[i], "--rogue-coop")) { g_net_coop = NET_MODE_ROGUE; continue; }   /* host Rogue Arena co-op */
        if (!strcmp(argv[i], "--net-lag") && i + 1 < argc) { g_net_lag = atoi(argv[++i]); continue; }
        if (!strcmp(argv[i], "--net-jitter") && i + 1 < argc) { g_net_jitter = atoi(argv[++i]); continue; }
        if (!strcmp(argv[i], "--net-loss") && i + 1 < argc) { g_net_loss = atoi(argv[++i]); continue; }
        if (!strcmp(argv[i], "--stage") && i + 1 < argc) { g_net_stage = atoi(argv[++i]); continue; }
        if (slot >= 0 && i + 1 < argc) { parts[slot] = atoi(argv[++i]); g_direct_test = 1; g_part_args = 1; }
        else if (argv[i][0] != '-') *dir = argv[i];
    }
    return 1;
}

/* ---------------- garage ---------------- */

/* Test builds: a new game owns every part and the shop starts empty (it
 * stocks what you sell it). Off: as in the game, a new game owns only the
 * starting AC, the shop sells the parts, and you start with 80,000 C. */
static const int k_test_kit = 0;
static uint8_t g_paint_default[4][3];   /* the disc's default colours (models/colours.toml): CHANGE COLOR's DEFAULT */
/* Each player's optional parts (bit n = option n): player 1's from the
 * garage, player 2's a copy of them offline (the same build), each
 * player's own online. */
static uint16_t g_options[ACR_GEN1_MAX_FIGHTERS];   /* each fighter's option mask (online: as each player sent it) */
static int modern_of(int who) { return ACR_GEN1_MODERN_ENABLED && (g_options[who] & ACR_GEN1_OPTION_MODERN) != 0; }
static const char *g_import_dir = "";
/* The arena: Green Silo (stage 27) when the import has it; F7 cycles Green
 * Silo, Ocean Platform (39), mission map 11 (the four-pillar hall, the P4
 * Qualifier test), mission map 6 (the sea platform, with its units) and the
 * open test floor. ACR_STAGE=NN picks any stage
 * 0-40 to start on (0-19 are the mission maps); ACR_STAGE=open (or -1)
 * starts on the open floor. */
static demo_stage g_stage;

/* ---- The fight camera (docs/feel/camera.md). Disc values, VS FDAT 209 and
 * missions FDAT 207 alike: stat +0x36 camera distance 650 (eye at half of it),
 * +0x38 height 40, +0x3C smoothing shift 2; follow point = AC y - height +
 * height / 8 (186 up on a 212 body); look-at 650 / 8 ahead. ---- */
#define CAM_DIST_HALF   325.0f   /* 650 / 2 behind the follow point */
#define CAM_PIVOT       186.0f   /* follow point above the feet */
#define CAM_LOOK_AHEAD   82.0f   /* 650 / 8 (81.25; measured 82) */
#define CAM_FLOOR_GAP   100.0f   /* the eye box's half height (0x80087DCC: +-100) */
/* Steady trailing as on the disc: the eye moves a quarter of the way a Gen 1
 * tick, which trails a target moving v a tick by 3v; the look-at point half,
 * trailing by v. As a per-second rate that gives the same trailing at any
 * frame rate: 22 / 3 and 22 a second. */
#define CAM_EYE_RATE   (22.0f / 3.0f)
#define CAM_LOOK_RATE  22.0f

/* The eye's box pushed out of the stage (0x800758F0, up to 6 tries, mask 5):
 * `half` either side across, `up` above and below. Render coords (y up). */
static void cam_push_out(const acr_gen1_stage *st, float eye[3], int32_t half, int32_t up) {
    for (int i = 0; i < 6; ++i) {
        /* the box's bottom (the stage's y is down) `up` below the eye */
        const int32_t bottom[3] = { (int32_t)eye[0], (int32_t)-eye[1] + up, (int32_t)eye[2] };
        int32_t step[3] = { 0, 0, 0 };
        if (!acr_gen1_stage_try(st, bottom, step, half, 2 * up, ACR_GEN1_STAGE_AC_MASK)) break;
        if (!step[0] && !step[1] && !step[2]) break;
        eye[0] += (float)step[0]; eye[1] -= (float)step[1]; eye[2] += (float)step[2];
    }
}

/* The eye's spot kept on the AC's side of walls and ceilings (0x80087B90):
 * the line from the follow point to the spot stops at the first polygon
 * (0x80074FA4), then the eye's box (60 across, 100 up and down) is pushed
 * out. Render coords. */
/* How far from a toward b (render coords) the stage leaves clear: 0..1024 (1024 all the way). */
/* Tested both ways: a point inside a closed part of the stage (Ocean
 * Platform's deck block) only meets its faces from behind on the way out. */
static int32_t intro_clear(const acr_gen1_stage *st, const float a[3], const float b[3]) {
    const int32_t p[3] = { (int32_t)a[0], (int32_t)-a[1], (int32_t)a[2] }, q[3] = { (int32_t)b[0], (int32_t)-b[1], (int32_t)b[2] };
    int32_t t, u;
    const int32_t there = acr_gen1_stage_segment(st, p, q, &t) ? t : 1024;
    const int32_t back = acr_gen1_stage_segment(st, q, p, &u) ? 1024 - u : 1024;
    return there < back ? there : back;
}
/* Something of the stage over the point (a roof, a deck, or the point inside a block). */
static int intro_covered(const acr_gen1_stage *st, const float a[3]) {
    const float sky[3] = { a[0], a[1] + 20000.0f, a[2] };
    return intro_clear(st, a, sky) < 1024;
}
static void cam_clip(const acr_gen1_stage *st, const float follow[3], float eye[3]) {
    const int32_t a[3] = { (int32_t)follow[0], (int32_t)-follow[1], (int32_t)follow[2] },
                  b[3] = { (int32_t)eye[0], (int32_t)-eye[1], (int32_t)eye[2] };
    int32_t t;
    if (acr_gen1_stage_segment(st, a, b, &t)) {
        const float f = (float)t / 1024.0f;
        for (int c = 0; c < 3; ++c) eye[c] = follow[c] + (eye[c] - follow[c]) * f;
    }
    cam_push_out(st, eye, 60, 100);
}
static int g_stage_id = 27, g_stage_on = 0;
/* A fight's world, set before the fight looks at its stage. MAP SIDE (the
 * engine's x: where the ACs start and which way they face) changes what a
 * fight computes, not only how it looks; offline it is the player's. The AI
 * is always the original brain in each opponent's own style (the AI PILOTS
 * setting was removed 2026-12-03; fights that want the hard brain, e.g. the
 * community rankings, set it themselves afterwards). Online both PCs take the
 * standard MAP SIDE whatever each has set (2026-11-30: one PC on
 * OLD MIRROR, the other on AS ON DISC, same build and import: the ACs
 * started on opposite sides and the match was out of step at its first
 * check, step 60). */
static void fight_world(int online) {
    demo_stage_mirror = online ? 1 : g_settings.world_mirror;
    acr_gen1_ai_set_options(ACR_GEN1_BRAIN_ORIGINAL, ACR_GEN1_STYLE_NATIVE);
}
/* Stage `id` is the one loaded, the side this fight wants (a stage loaded
 * the other way round is loaded again). */
static int stage_ready(int id) { return g_stage.ok && g_stage_id == id && g_stage.mirror == demo_stage_mirror; }
/* The drawn stage's moving parts where the battle has them (after each step;
 * a replay, docs/REPLAYS.md, puts them where its own battle has them). */
static void stage_doors_follow(const acr_gen1_battle *b) {
    if (!g_stage_on || b->gim.stage != g_stage.id + 1) return;
    for (int i_ = 0; i_ < b->gim.doors; ++i_) demo_stage_place_area(&g_stage, b->gim.door[i_].area, b->gim.door[i_].offset);
    for (int i_ = 0; i_ < b->gim.breakables; ++i_) {
        demo_stage_place_area(&g_stage, b->gim.breakable[i_].area, b->gim.breakable[i_].offset);
        if (b->gim.breakable[i_].has_wreck)
            demo_stage_place_area(&g_stage, b->gim.breakable[i_].wreck_area, b->gim.breakable[i_].wreck_offset);
    }
    for (int i_ = 0; i_ < b->gim.lifts; ++i_) demo_stage_place_area(&g_stage, b->gim.lift[i_].area, b->gim.lift[i_].offset);
    for (int i_ = 0; i_ < b->gim.ships; ++i_) demo_stage_place_area(&g_stage, b->gim.ship[i_].area, b->gim.ship[i_].offset);
    if (b->gim.doors == 0 && b->gim.breakables == 0 && b->gim.lifts == 0 && b->gim.ships == 0)
        for (int i_ = 0; i_ < g_stage.drawn_moveds; ++i_) {
            const int32_t z_[3] = { 0, 0, 0 };
            demo_stage_place_area(&g_stage, g_stage.drawn_moved[i_].area, z_);
        }
}
/* Replays and photo mode (fight_replay.h, fight_cam.h): the live fight kept
 * aside while a replay is watched; where the fight's camera stood last
 * frame (photo mode starts there). */
static acr_gen1_battle g_live_keep;
static acr_gen1_ac g_live_prevs[ACR_GEN1_MAX_FIGHTERS];
static float g_fight_eye[3], g_fight_look[3] = { 0, 0, 1000 };
static Uint64 g_fcam_last_ns;
/* AC TEST's own stage (-1: the open floor). Menu fights (missions, the Arena,
 * Rogue Arena, netplay) load their own stage over g_stage; AC TEST goes back to
 * this one (2026-11-30: after a mission, AC TEST opened on the mission's map). */
static int g_test_stage = -1;
static int g_test_stage_gen1 = -1;   /* [Gen2] AC TEST's stage while GEN 2 TEST is on an AC2 arena */
/* On a mission map (0-19), its mission units where the map's objects stand
 * (drawn only: their mission code isn't read yet). Loaded when first drawn. */
static demo_units g_units = { .map = -1 };
/* Armored-CoreR missions: units borrowed from another map (P4's drones). */
static demo_units g_mission_units = { .map = -1 };
/* The fight's warnings (battle_warn.h): one per AC, run once a game tick;
 * the listening AC's beeps wait in g_warn_beeps for the sounds. */
static battle_warn g_warn[ACR_GEN1_MAX_FIGHTERS];
static unsigned g_warn_beeps, g_warn_beeps2;   /* (2: player 2's, split audio) */
/* A replay is being captured (arena and VS fights only; the HUD's REC).
 * Nothing records fights yet (docs/REPLAYS.md), so it stays 0 until the
 * recorder sets it. */
static int g_replay_capturing;

/* World units from (x, z) to the nearest side of the inner area box that
 * still holds it (the edge it loses at), for the area beep's rate; -1
 * when the stage has no boxes. */
static int area_edge(const acr_gen1_stage *st, int32_t x, int32_t y, int32_t z) {
    if (!st) return -1;
    int best = -1;
    for (unsigned i = 0; i < st->bounds && i < ACR_GEN1_STAGE_BOUNDS; ++i) {
        const acr_gen1_stage_bound *b = &st->bound[i];
        if (!(b->bit < 8 && ((1u << b->bit) & ACR_GEN1_AREA_INNER))) continue;
        if (x < b->lo[0] || x > b->hi[0] || y < b->lo[1] || y > b->hi[1] || z < b->lo[2] || z > b->hi[2]) continue;
        int d = (int)(x - b->lo[0]);
        if ((int)(b->hi[0] - x) < d) d = (int)(b->hi[0] - x);
        if ((int)(z - b->lo[2]) < d) d = (int)(z - b->lo[2]);
        if ((int)(b->hi[2] - z) < d) d = (int)(b->hi[2] - z);
        if (d > best) best = d;
    }
    return best;
}
/* A mission's radio line on screen (text only for now) and until when. */
static char g_radio[200];
static Uint64 g_radio_until;
static void radio_say(const char *t) {
    if (!t) return;
    SDL_strlcpy(g_radio, t, sizeof g_radio);
    g_radio_until = SDL_GetTicks() + 5000;
    SDL_Log("radio: %s", t);
}
/* An Armored-CoreR mission's start (acr_gen1_missions.h spots). */
static void spot_spawn(acr_gen1_ac *ac, const acr_gen1_ac_def *def, const acr_gen1_mission_spot *s) {
    acr_gen1_ac_spawn(ac, def, s->x * 64, s->z * 64, (uint16_t)(s->facing & 4095));
    ac->y = ac->py = ac->sy = s->y * 64;
}
/* A hired wingman (wingmen.h, docs/WINGMEN.md): its option parts, its radio
 * (said once each), and where it starts: beside the player's start (x, y, z
 * world units, ground level), 900 to the right and 300 back, else the left,
 * else behind, where no wall stands between and the floor is near the same
 * height; else 600 behind the start. */
static uint16_t g_wing_options;
static struct { int opened, hurt, down, kills; } g_wing_voice;
static void wing_spawn_at(acr_gen1_ac *ac, const acr_gen1_ac_def *def, int32_t px, int32_t py, int32_t pz, uint16_t yaw, int left) {
    yaw &= 4095;
    static const int32_t k_off[4][2] = { { 900, -300 }, { -900, -300 }, { 0, -900 }, { 0, -600 } };   /* right, forward */
    for (int i = 0; i < 4; ++i) {
        const int64_t r = (i < 2 && left ? -1 : 1) * k_off[i][0], f = k_off[i][1];   /* left: the left side first */
        const int32_t x = px + (int32_t)((r * acr_gen1_cos(yaw) + f * acr_gen1_sin(yaw)) / 4096);
        const int32_t z = pz + (int32_t)((-r * acr_gen1_sin(yaw) + f * acr_gen1_cos(yaw)) / 4096);
        int32_t y = py;
        if (g_stage_on && i < 3) {
            const int32_t a[3] = { px, py - 300, pz }, b[3] = { x, py - 300, z };
            int32_t t = 0, fy = 0;
            if (acr_gen1_stage_segment(&g_stage.collision, a, b, &t)) continue;   /* a wall in between */
            if (!acr_gen1_stage_floor(&g_stage.collision, x, z, py - 800, &fy) || fy - py > 600 || py - fy > 600) continue;
            y = fy;
        }
        spot_spawn(ac, def, &(acr_gen1_mission_spot){ x, y, z, yaw });
        return;
    }
}
static void wing_spawn(acr_gen1_ac *ac, const acr_gen1_ac_def *def, int32_t px, int32_t py, int32_t pz, uint16_t yaw) {
    wing_spawn_at(ac, def, px, py, pz, yaw, 0);
}
/* The wingman keeps up: with no enemy in the fight within 7,000 of it and
 * you more than 1,800 away, it turns to you and walks, boosting when more
 * than 4,000 away and the energy allows, instead of standing where it
 * started (owner's missions: most enemies come later, by the script). */
static void wing_regroup(const acr_gen1_battle *b, int w, int humans, acr_gen1_input *in) {
    const acr_gen1_fighter *f = &b->f[w], *p = &b->f[0];
    /* split screen: the nearest player still up (humans 2) */
    int64_t best = -1;
    for (int h = 0; h < humans; ++h) {
        if (b->f[h].ap <= 0) continue;
        const int64_t hx = (b->f[h].ac.x - f->ac.x) / 64, hz = (b->f[h].ac.z - f->ac.z) / 64;
        if (best < 0 || hx * hx + hz * hz < best) { best = hx * hx + hz * hz; p = &b->f[h]; }
    }
    if (f->ap <= 0 || p->ap <= 0 || f->swing) return;
    const int t = acr_gen1_battle_target_any(b, w);
    if (t >= 0 && t < ACR_GEN1_MAX_FIGHTERS && b->f[t].ap > 0) {
        const int64_t tx = (b->f[t].ac.x - f->ac.x) / 64, tz = (b->f[t].ac.z - f->ac.z) / 64;
        if (tx * tx + tz * tz < 7000LL * 7000LL) return;
    } else if (t >= ACR_GEN1_MAX_FIGHTERS && t - ACR_GEN1_MAX_FIGHTERS < b->units) {
        const acr_gen1_unit *u = &b->unit[t - ACR_GEN1_MAX_FIGHTERS];
        const int64_t tx = (u->x - f->ac.x) / 64, tz = (u->z - f->ac.z) / 64;
        if (u->active && !u->down && tx * tx + tz * tz < 7000LL * 7000LL) return;
    }
    const float dx = (float)((p->ac.x - f->ac.x) / 64), dz = (float)((p->ac.z - f->ac.z) / 64);
    const float d = SDL_sqrtf(dx * dx + dz * dz);
    if (d <= 1800.0f) return;
    const int want = (int)(SDL_atan2f(dx, dz) * (4096.0f / 6.2831853f)) & 4095;
    const int diff = ((want - (int)f->ac.yaw + 2048) & 4095) - 2048;
    in->turn = (int8_t)(diff > 60 ? 1 : diff < -60 ? -1 : 0);
    in->move = (int8_t)(diff > -700 && diff < 700 ? 1 : 0);
    in->strafe = 0;
    in->boost = (uint8_t)(d > 4000.0f && diff > -400 && diff < 400 && !f->ac.drained &&
                          f->ac.energy * 5 > (int32_t)f->def->stats.energy_capacity * 2);
}
/* Units of the other side the wingman (fighter w) brought down. */
static int wing_kills(const acr_gen1_battle *b, int w) {
    int n = 0;
    for (int u = 0; w >= 0 && u < b->units; ++u) {
        const acr_gen1_unit *q = &b->unit[u];
        n += q->down && !q->quiet && q->hit_by == w && (q->team & 1) != 0;
    }
    return n;
}

/* ---- [Gen2] AC2 MISSIONS: the mission's enemies and rules (acr_gen2_mrules.h) ----
 * The map's placements that the mission's rules name (units.toml) join the
 * fight as team 1. Their bodies are Master of Arena MTs for now (map 16's MT,
 * record 4, and heavy MT, record 5: the same stand-ins ACR's own missions use),
 * with AC2's own AP and places; AC2's MT models and behaviour code are not
 * decoded yet (docs/research/gen2-missions.md). */
#define G2MU_HOLDERS 2
static int g_gen2_mission_map = -1;              /* map flown from AC2 MISSIONS, -1 none */
static acr_gen2_mrun g_g2run;
static demo_units g_g2mu[G2MU_HOLDERS] = { { .map = -1 }, { .map = -1 } };
static int g_g2_unit[ACR_GEN2_MR_UNITS];         /* battle unit of placement k, -1 none */
/* AC2's own body of placement k (units/A<map>_<type>, acr-import's unit
 * models): holder g_g2_look_h[k]'s model g_g2_look[k], -1 none (the stand-in
 * MT is drawn). Drawn turned half a turn from the unit's facing: the
 * placement's facing is kept in the stand-in's convention (stage starts). */
static int g_g2_look[ACR_GEN2_MR_UNITS], g_g2_look_h[ACR_GEN2_MR_UNITS];
static char g_g2_radio[32][128];                 /* the map's radio lines (radio.txt) */
#define G2MU_MT_MAP 16
#define G2MU_MT_RECORD 4                         /* MoA map 16's MT */
#define G2MU_HEAVY_RECORD 5                      /* and its heavy MT (AC2 units with 4,000 AP or more) */

static int gen2_mission_now(void) {
    return ACR_GEN2 && g_gen2_mission_map >= 0 && g_stage_on &&
           g_stage_id == DEMO_STAGE_AC2_BASE + g_gen2_mission_map && acr_gen2_mrules_known(g_gen2_mission_map);
}

static void gen2_mission_radio_load(int map) {
    SDL_memset(g_g2_radio, 0, sizeof g_g2_radio);
    char p_[512];
    SDL_snprintf(p_, sizeof p_, "%s/gen2/ac2/missions/%d/radio.txt", g_import_dir, map);
    char *t_ = SDL_LoadFile(p_, NULL);
    if (!t_) return;
    for (char *l_ = t_; *l_;) {
        char *e_ = SDL_strchr(l_, '\n');
        if (e_) *e_ = 0;
        if (*l_ >= '0' && *l_ <= '9') {
            char *q_ = NULL;
            const long n_ = SDL_strtol(l_, &q_, 10);
            while (q_ && *q_ == ' ') ++q_;
            if (n_ >= 0 && n_ < 32 && q_) {
                /* " / " is the game's line break: one line here ("Nell: The gates ...") */
                char *o_ = g_g2_radio[n_];
                size_t w_ = 0;
                for (const char *c_ = q_; *c_ && w_ + 1 < sizeof g_g2_radio[n_]; ++c_) {
                    if (*c_ == '/' && (w_ == 0 || o_[w_ - 1] == ' ')) continue;   /* a break: a space */
                    if (*c_ == ' ' && (w_ == 0 || o_[w_ - 1] == ' ')) continue;
                    o_[w_++] = *c_;
                }
                while (w_ && o_[w_ - 1] == ' ') --w_;
                o_[w_] = 0;
            }
        }
        if (!e_) break;
        l_ = e_ + 1;
    }
    SDL_free(t_);
}

/* After demo_units_join (which cleared b's units): the mission's enemies.
 * Starts the rules afresh (every SETUP_FIGHTERS: a retry too). */
static void gen2_mission_join(acr_gen1_battle *b) {
    for (int k = 0; k < ACR_GEN2_MR_UNITS; ++k) g_g2_unit[k] = g_g2_look[k] = -1;
    for (int h = 0; h < G2MU_HOLDERS; ++h) g_g2mu[h].objects = 0;
    g_g2run.on = 0;
    if (!gen2_mission_now()) return;
    const int map = g_gen2_mission_map;
    acr_gen2_mrun_start(&g_g2run, map);
    char p_[512];
    SDL_snprintf(p_, sizeof p_, "%s/gen2/ac2/missions/%d/units.toml", g_import_dir, map);
    char *t_ = SDL_LoadFile(p_, NULL);
    if (!t_) { g_g2run.on = 0; SDL_Log("[Gen2] AC2 MISSIONS: no %s (re-import the AC2 disc)", p_); return; }
    /* units.toml: unit, type, kind, at = [x, y, z, facing], scale, ap, weapons */
    int32_t at_[ACR_GEN2_MR_UNITS][4], ap_[ACR_GEN2_MR_UNITS], type_[ACR_GEN2_MR_UNITS];
    SDL_memset(ap_, 0, sizeof ap_);
    SDL_memset(type_, 0, sizeof type_);
    int cur_ = -1;
    for (char *l_ = t_; *l_;) {
        char *e_ = SDL_strchr(l_, '\n');
        if (e_) *e_ = 0;
        if (!SDL_strncmp(l_, "unit = ", 7)) cur_ = SDL_atoi(l_ + 7);
        else if (cur_ >= 0 && cur_ < ACR_GEN2_MR_UNITS && !SDL_strncmp(l_, "ap = ", 5)) ap_[cur_] = SDL_atoi(l_ + 5);
        else if (cur_ >= 0 && cur_ < ACR_GEN2_MR_UNITS && !SDL_strncmp(l_, "type = ", 7)) type_[cur_] = SDL_atoi(l_ + 7);
        else if (cur_ >= 0 && cur_ < ACR_GEN2_MR_UNITS && !SDL_strncmp(l_, "at = [", 6)) {
            char *q_ = l_ + 6;
            for (int i = 0; i < 4; ++i) { at_[cur_][i] = (int32_t)SDL_strtol(q_, &q_, 10); while (*q_ == ',' || *q_ == ' ') ++q_; }
        }
        if (!e_) break;
        l_ = e_ + 1;
    }
    SDL_free(t_);
    gen2_mission_radio_load(map);
    int joined_ = 0;
    for (int h = 0; h < G2MU_HOLDERS; ++h) {
        acr_gen1_mission_spot spots_[DEMO_UNIT_OBJECTS];
        int who_[DEMO_UNIT_OBJECTS], n_ = 0;
        for (int k = 0; k < ACR_GEN2_MR_UNITS && n_ < DEMO_UNIT_OBJECTS; ++k) {
            if (!g_g2run.joins[k] || ap_[k] <= 0) continue;
            if ((ap_[k] >= 4000) != (h == 1)) continue;
            spots_[n_] = (acr_gen1_mission_spot){ at_[k][0], at_[k][1], at_[k][2], (uint16_t)at_[k][3] };
            who_[n_++] = k;
        }
        if (!n_) continue;
        const int from_ = b->units;
        demo_units_borrow(&g_g2mu[h], g_import_dir, G2MU_MT_MAP, h ? G2MU_HEAVY_RECORD : G2MU_MT_RECORD, spots_, n_, b,
                          g_stage_on ? &g_stage.collision : NULL);
        (void)from_;
        for (int j = 0; j < n_ && j < g_g2mu[h].objects; ++j) {
            const int u_ = g_g2mu[h].object[j].unit;
            if (u_ < 0 || u_ >= b->units) continue;
            const int k = who_[j];
            acr_gen1_unit *un_ = &b->unit[u_];
            g_g2_unit[k] = u_;
            un_->ap = un_->ap_max = ap_[k];   /* AC2's own AP (file 10's unit kind) */
            un_->team = 1;
            if (g_g2run.asleep[k]) un_->active = 0;   /* waits for its rule (Raven Test's leader) */
            char id_[16];
            SDL_snprintf(id_, sizeof id_, "A%03d_%02X", map, (unsigned)(type_[k] & 0xFF));
            const int look_ = demo_units_load_look(&g_g2mu[h], g_import_dir, id_);
            if (look_ >= 0) { g_g2_look[k] = look_; g_g2_look_h[k] = h; g_g2mu[h].object[j].model = -1; }
            ++joined_;
        }
    }
    SDL_Log("[Gen2] AC2 MISSIONS: %s, %d enemies joined", acr_gen2_mrules_name(map), joined_);
    if (!joined_) g_g2run.on = 0;   /* nothing to fight: the import has no MoA map 16 (or no floor) */
}

/* One step of the rules (each Gen 1 tick); returns 1 won, 2 lost, 0 on. */
static int gen2_mission_step(acr_gen1_battle *b) {
    if (!g_g2run.on) return 0;
    uint8_t there_[ACR_GEN2_MR_UNITS], down_[ACR_GEN2_MR_UNITS];
    for (int k = 0; k < ACR_GEN2_MR_UNITS; ++k) {
        const int u_ = g_g2_unit[k];
        there_[k] = (uint8_t)(u_ >= 0);
        down_[k] = (uint8_t)(u_ >= 0 && (b->unit[u_].ap <= 0 || b->unit[u_].down));
    }
    acr_gen2_mrun_step(&g_g2run, there_, down_, ACR_GEN2_MR_UNITS, b->f[0].ap <= 0);
    for (int k = 0; k < ACR_GEN2_MR_UNITS; ++k) {
        const int u_ = g_g2_unit[k];
        if (g_g2run.wake[k]) { g_g2run.wake[k] = 0; if (u_ >= 0) { b->unit[u_].active = 1; b->unit[u_].wait = 0; } }
        if (g_g2run.respawn[k]) {
            g_g2run.respawn[k] = 0;
            if (u_ < 0) continue;
            acr_gen1_unit *un_ = &b->unit[u_];
            un_->ap = un_->ap_max;
            un_->down = 0;
            un_->quiet = 0;
            un_->active = 1;
            un_->hit_by = -1;
            un_->x = un_->px = g_g2run.respawn_at[k][0] * 64;
            un_->y = un_->py = g_g2run.respawn_at[k][1] * 64;
            un_->z = un_->pz = g_g2run.respawn_at[k][2] * 64;
        }
    }
    /* the radio: one line at a time, each its 5 seconds */
    if (g_g2run.says && SDL_GetTicks() >= g_radio_until) {
        const int l_ = acr_gen2_mrun_next_line(&g_g2run);
        if (l_ >= 0 && l_ < 32 && g_g2_radio[l_][0]) radio_say(g_g2_radio[l_]);
    }
    return g_g2run.result;
}

static void gen2_mission_draw(const acr_gen1_battle *b, const acr_lighting *light) {
    if (!g_g2run.on && !gen2_mission_now()) return;
    const float tick_ = (float)SDL_GetTicksNS() / (float)ACR_GEN1_TICK_NS;
    for (int h = 0; h < G2MU_HOLDERS; ++h)
        if (g_g2mu[h].objects && b->units) demo_units_draw(&g_g2mu[h], b, tick_, light);
    /* AC2's own bodies, in AC2's own motions (acr-import's anims.txt: AC2
     * motion m = anim m): 0 standing, 2 walking forward while it moves */
    for (int k = 0; k < ACR_GEN2_MR_UNITS; ++k) {
        if (g_g2_look[k] < 0 || g_g2_unit[k] < 0 || g_g2_unit[k] >= b->units) continue;
        const acr_gen1_unit *un_ = &b->unit[g_g2_unit[k]];
        const int moving_ = un_->x != un_->px || un_->z != un_->pz;
        demo_units_draw_look(&g_g2mu[g_g2_look_h[k]], g_g2_look[k], un_, 2048, moving_ ? 2 : 0, tick_, light);
    }
}

/* Places fighter k's AC on the stage's start k (x, y down, z, facing). */
static void stage_spawn(acr_gen1_ac *ac, const acr_gen1_ac_def *def, int k) {
    const int32_t *st = g_stage.start[k];
    acr_gen1_ac_spawn(ac, def, st[0] * 64, st[2] * 64, (uint16_t)(st[3] & 4095));
    ac->y = ac->py = ac->sy = st[1] * 64;
}

/* Split screen co-op is on: arena and mission fights take player 2 along
 * (fighter 1, on player 1's side; the opponent moves to fighter 2). */
static int g_split_coop;
/* Split screen co-op's AI wingmen (2026-12-17, docs/WINGMEN.md "Split
 * screen"): the partner step's AI WINGMEN row (0..2: the empty seats of
 * four), kept between fights; this fight's wingmen are fighters
 * SPLIT_WING_FROM.. (after the opponent, fighter 2), an Arena fight's extra
 * copies of the opponent after them (one per wingman, as the co-op Arena
 * online). No fee, no record, no AI pilot training (co-op). */
#define SPLIT_WING_FROM 3
static int g_split_wings = PARTNER_WINGS_MAX;
static int g_split_wing_n;
static char g_split_wing_name[PARTNER_WINGS_MAX][32];   /* "PILOT (AI)" */
static char g_split_wing_ac[PARTNER_WINGS_MAX][32];
static acr_gen1_ai_profile g_split_wing_ai[PARTNER_WINGS_MAX];
/* The split hub's session: started from MULTIPLAYER > SPLIT SCREEN, its
 * menus lead back there. Either player can leave a fight on their own
 * (g_split_left); the other plays on. */
static int g_split_session;
/* Split screen on two monitors: player 2's view in a window of its own,
 * full screen on the hub's SCREEN pick, drawn with the same GL context.
 * `on` 0 closes it. ACR_SPLIT_SCREEN2=1 (testing, one monitor) opens it as
 * a 640x360 window instead. */
static SDL_Window *g_window2;
static SDL_DisplayID g_window2_on;
static SDL_Window *g_frame_window;   /* the window this frame is drawn in and shown on (player 2's for their solo fight) */
/* Testing: ACR_SHOT2=file.bmp, player 2's window as a picture (at ACR_SHOT_MS). */
static void shot2_maybe(int w, int h, Uint64 elapsed_ms) {
    const char *shot2 = SDL_getenv("ACR_SHOT2");
    if (!shot2 || w < 1 || h < 1 ||
        elapsed_ms + 100 < (Uint64)SDL_atoi(SDL_getenv("ACR_SHOT_MS") ? SDL_getenv("ACR_SHOT_MS") : "2000")) return;
    SDL_Surface *img = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    uint8_t *buf = img ? malloc((size_t)w * (size_t)h * 4) : NULL;
    if (buf) {
        acr_render_read(w, h, buf);
        for (int y = 0; y < h; ++y)   /* GL rows run bottom up */
            memcpy((uint8_t *)img->pixels + (size_t)y * (size_t)img->pitch, buf + (size_t)(h - 1 - y) * (size_t)w * 4, (size_t)w * 4);
        SDL_SaveBMP(img, shot2);
    }
    free(buf);
    if (img) SDL_DestroySurface(img);
}
/* Android (split_android.h): player 2's "window" is the tablet's video
 * out, drawn through its own EGL surface; g_window2 is then this tag, and
 * the GL calls below send it there. Elsewhere the tag is never used. */
static char g_ext_tag;
#define ACR_EXT_WIN ((SDL_Window *)&g_ext_tag)
static bool gl_current(SDL_Window *w, SDL_GLContext gl) {
    if (w == ACR_EXT_WIN) return split_android_ext_current() != 0;
    split_android_ext_leave();   /* (SDL thinks its window never stopped being current) */
    return SDL_GL_MakeCurrent(w, gl);
}
static bool gl_swap(SDL_Window *w) {
    acr_render_flush();   /* a 3D RESOLUTION picture still waiting to be stretched over its view */
    if (w == ACR_EXT_WIN) { split_android_ext_swap(); return true; }
    split_android_ext_leave();
    return SDL_GL_SwapWindow(w);
}
#define SDL_GL_MakeCurrent(w_, c_) gl_current((w_), (c_))

/* FRAME RATE (SYSTEM > SETTINGS > DISPLAY, 2026-12-07): at most 60 or 30
 * frames a second, called once a frame after the frame is shown. Only how
 * often the picture is drawn changes: the fight still steps 22 times a
 * second by the clock, so online play and the rules are untouched. Where
 * the screen's refresh is a whole multiple of the cap (60 on 120 Hz, 30 on
 * 60 Hz) the driver waits that many refreshes (smooth); a screen at or
 * under the cap needs nothing; otherwise a timer waits. ACR_FPS=N (a
 * testing aid: two copies on one slow machine, or a window without vsync)
 * wins over the setting. */
static void frame_pace(SDL_Window *win) {
    static int env_cap = -1, interval = 1, refused;
    static Uint64 frame_due;
    if (env_cap < 0) env_cap = SDL_getenv("ACR_FPS") ? SDL_atoi(SDL_getenv("ACR_FPS")) : 0;
    /* the ranker's fights run flat out: the setting is not for them */
    const int cap = env_cap > 0 ? env_cap : g_rank || g_ranker ? 0 : settings_frame_cap_fps(g_settings.frame_cap);
    int want = 1, timer = 0;
    if (cap > 0) {
        const SDL_DisplayMode *dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win));
        const float hz = dm ? dm->refresh_rate : 0.0f;
        if (hz <= 0.0f) timer = 1;
        else if (hz > (float)cap * 1.05f) {
            const int k = (int)(hz / (float)cap + 0.5f);
            if (k >= 2 && SDL_fabsf(hz / (float)k - (float)cap) <= (float)cap * 0.05f && !(refused & (1 << (k & 15)))) want = k;
            else timer = 1;
        }
    }
    if (want != interval) {
        if (SDL_GL_SetSwapInterval(want)) interval = want;
        else {   /* the driver won't wait more than one refresh: the timer does it */
            refused |= 1 << (want & 15);
            if (interval != 1) { SDL_GL_SetSwapInterval(1); interval = 1; }
            timer = cap > 0;
        }
    }
    if (!timer) { frame_due = 0; return; }
    const Uint64 now = SDL_GetTicksNS(), step = 1000000000ull / (Uint64)cap;
    /* each frame's slot follows the last one's, so a slow frame is made up
     * by the next (an average of `cap`); more than a frame behind, start over */
    if (!frame_due || now > frame_due + step) frame_due = now;
    else if (frame_due > now) SDL_DelayNS(frame_due - now);
    frame_due += step;
}
#define SDL_GL_SwapWindow(w_) gl_swap((w_))
static void p2_window(SDL_DisplayID on, SDL_Window *main_w, SDL_GLContext gl) {
#ifdef SDL_PLATFORM_ANDROID
    /* the video out: on is 1 when picked (split_outputs) */
    (void)main_w; (void)gl;
    split_android_ext_open(on != 0);
    const int ready_ = on && split_android_ext_ready();
    if (ready_ && !g_window2) { g_window2 = ACR_EXT_WIN; g_window2_on = on; }
    if (!ready_ && g_window2) { gl_current(main_w, gl); g_window2 = NULL; g_window2_on = 0; }
    return;
#endif
    if (g_window2 && g_window2_on != on) {
        SDL_GL_MakeCurrent(main_w, gl);
        SDL_DestroyWindow(g_window2);
        g_window2 = NULL; g_window2_on = 0;
    }
    if (!on || g_window2) return;
    const int test = SDL_getenv("ACR_SPLIT_SCREEN2") != NULL;
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Armored-CoreR - PLAYER 2");
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_X_NUMBER, test ? SDL_WINDOWPOS_UNDEFINED : (Sint64)SDL_WINDOWPOS_CENTERED_DISPLAY(on));
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_Y_NUMBER, test ? SDL_WINDOWPOS_UNDEFINED : (Sint64)SDL_WINDOWPOS_CENTERED_DISPLAY(on));
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, 640);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, 360);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_OPENGL_BOOLEAN, true);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, !test);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
    g_window2 = SDL_CreateWindowWithProperties(p);
    SDL_DestroyProperties(p);
    if (!g_window2) { SDL_Log("split screen: player 2's window could not open (%s)", SDL_GetError()); return; }
    g_window2_on = on;
    SDL_GL_MakeCurrent(main_w, gl);
    SDL_Log("split screen: player 2 on their own screen");
}

/* Split screen: where player 2 is shown and heard (MULTIPLAYER > SCREENS /
 * SOUND while the two hubs are on). The other monitors and the sound
 * outputs, by name and as SDL ids. SOUND splits the speakers (player 1
 * left, player 2 right, each mono), shares them, or gives player 2 their
 * own output. (These were the old split hub's rows; it is gone.) */
#define SPLIT_OUTS 6
enum { SPLIT_SOUND_SIDES, SPLIT_SOUND_SHARED, SPLIT_SOUND_DEVICE };
typedef struct split_out {
    int screens;                         /* other monitors listed */
    char screen_name[SPLIT_OUTS][48];
    int screen_pick;                     /* 0 one shared screen, k: player 2 on screen_name[k - 1] */
    int stack;                           /* one shared screen, stacked: player 1 on top, player 2 below
                                            (Android: the tablet turns upright) */
    int audio_outs;
    char audio_name[SPLIT_OUTS][48];
    int sound_pick;                      /* SPLIT_SOUND_... , or SPLIT_SOUND_DEVICE + k: player 2 on audio_name[k] */
} split_out;
static split_out g_split_out;
static SDL_DisplayID g_screen_id[SPLIT_OUTS];
static SDL_AudioDeviceID g_audio_id[SPLIT_OUTS];
static void split_outputs(split_out *m, SDL_Window *window) {
    const SDL_DisplayID here = SDL_GetDisplayForWindow(window);
    const SDL_DisplayID was_screen = m->screen_pick ? g_screen_id[m->screen_pick - 1] : 0;
    const SDL_AudioDeviceID was_audio = m->sound_pick >= SPLIT_SOUND_DEVICE ? g_audio_id[m->sound_pick - SPLIT_SOUND_DEVICE] : 0;
    int n = 0;
    m->screens = 0;
#ifdef SDL_PLATFORM_ANDROID
    /* SDL has one display there: the tablet's video out comes from Android
     * itself (split_android.h), as id 1 */
    (void)here;
    {
        char nm_[40];
        if (split_android_ext_name(nm_, (int)sizeof nm_)) {
            SDL_snprintf(m->screen_name[0], sizeof m->screen_name[0], "VIDEO OUT %s", nm_);
            g_screen_id[m->screens++] = 1;
        }
    }
    SDL_DisplayID *d = NULL;
#else
    SDL_DisplayID *d = SDL_GetDisplays(&n);
#endif
    for (int i = 0; d && i < n && m->screens < SPLIT_OUTS; ++i) {
        if (d[i] == here) continue;
        const char *nm = SDL_GetDisplayName(d[i]);
        char *o = m->screen_name[m->screens];
        SDL_snprintf(o, sizeof m->screen_name[0], "SCREEN %d %s", i + 1, nm ? nm : "");
        for (char *c = o; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
        g_screen_id[m->screens++] = d[i];
    }
    SDL_free(d);
    SDL_AudioDeviceID *a = SDL_GetAudioPlaybackDevices(&n);
    m->audio_outs = 0;
    for (int i = 0; a && i < n && m->audio_outs < SPLIT_OUTS; ++i) {
        const char *nm = SDL_GetAudioDeviceName(a[i]);
        char *o = m->audio_name[m->audio_outs];
        SDL_strlcpy(o, nm ? nm : "SOUND OUTPUT", sizeof m->audio_name[0]);
        for (char *c = o; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
        g_audio_id[m->audio_outs++] = a[i];
    }
    SDL_free(a);
    /* keep the picks on the same outputs if the lists moved */
    m->screen_pick = 0;
    for (int i = 0; i < m->screens; ++i) if (g_screen_id[i] == was_screen) m->screen_pick = i + 1;
    if (was_audio) {
        m->sound_pick = SPLIT_SOUND_SIDES;
        for (int i = 0; i < m->audio_outs; ++i) if (g_audio_id[i] == was_audio) m->sound_pick = SPLIT_SOUND_DEVICE + i;
    }
}
/* The two hubs' MULTIPLAYER > SCREENS and SOUND rows: the picks above. */
static void split_output_rows(const split_out *m) {
    char s0[64], u0[64];
    const char *sn, *un;
    if (m->screen_pick > 0) { sn = "SCREENS: TWO"; SDL_snprintf(s0, sizeof s0, "PLAYER 2 ON %s", m->screen_name[m->screen_pick - 1]); }
    else if (m->stack) { sn = "SCREENS: STACKED"; SDL_strlcpy(s0, "PLAYER 1 ON TOP, PLAYER 2 BELOW.", sizeof s0); }
    else { sn = "SCREENS: ONE"; SDL_strlcpy(s0, "BOTH PLAYERS SIDE BY SIDE.", sizeof s0); }
    if (m->sound_pick == SPLIT_SOUND_SIDES) { un = "SOUND: SPLIT"; SDL_strlcpy(u0, "FIGHTS: P1 LEFT SPEAKER, P2 RIGHT.", sizeof u0); }
    else if (m->sound_pick == SPLIT_SOUND_SHARED) { un = "SOUND: SHARED"; SDL_strlcpy(u0, "FIGHTS: PLAYER 1'S SOUND, STEREO.", sizeof u0); }
    else { un = "SOUND: P2 OWN"; SDL_snprintf(u0, sizeof u0, "P2 ON %s", m->audio_name[m->sound_pick - SPLIT_SOUND_DEVICE]); }
#ifdef SDL_PLATFORM_ANDROID
    const char *s1 = m->stack && !m->screen_pick ? "HOLD THE TABLET UPRIGHT." : "A: NEXT LAYOUT OR SCREEN.";
#else
    const char *s1 = "A: NEXT LAYOUT OR SCREEN.";
#endif
    garage_set_split_outputs(1, sn, s0, s1, un, u0, "A: NEXT CHOICE.");
}
static int g_split_vs;             /* a split screen VERSUS fight */
/* AC1 workbench (ac1_workbench.h): UNLIMITED EN and HUMAN PLUS for player
 * 1's AC only in offline fights nobody records (owner, 2026-12-04: no AI may
 * learn that energy never runs out). Not while flying as a Raven (ac1wb_*
 * say so), not online or in the rankings, and not in a fight the save's own
 * AI pilot learns from (Arena, split screen versus with its recording on). */
static int wb_extras_ok(void) {
    if (!ac1wb_on() || g_net || g_rank || g_autopilot) return 0;
    const int recordable_ = g_rogue_fight == 2 || (!g_rogue_fight && g_split_vs);
    if (recordable_ && ai_pilot_state() == AIP_ON) return 0;
    return 1;
}
static Uint64 g_split_vs_quit_at;  /* a player quit the versus fight (they lose): when */
/* Two hubs (step 5): player 2 picked the co-op fight, so it runs on their
 * frame with their save as the main one: fighter 0 is player 2's AC and
 * fighter 1 player 1's. Controls, panes (player 1 stays on the left) and
 * "player N left" map player -> fighter through this (player ^ flip). */
static int g_split_flip;
static int g_split_left[2];        /* this fighter's player has left the session (fighter index) */
static int g_fight_song_again;     /* a rematch: start a fight song again */
static int32_t g_split_quit_ap[2]; /* co-op: their AP when they quit (their repair bill) */
static char g_split_note[96];      /* a line over the fight ("PLAYER 2 LEFT") */
static Uint64 g_split_note_until;
static void split_note(const char *t) { SDL_strlcpy(g_split_note, t, sizeof g_split_note); g_split_note_until = SDL_GetTicks() + 3500; }
/* Rogue Arena variety (2026-12-16, acr_gen1_rogue_mod.h): the solo fight's
 * condition and rival kind (set at each Rogue Arena fight's start; read
 * while g_rogue_fight == 1), and its banner lines over the fight's start. */
static int g_rogue_cond, g_rogue_rival;
static char g_rogue_banner[2][64];
/* While a split fight is on: the one player still in, if the other left (-1: both in). */
static int split_only_view(void) {
    if (!g_split_session || g_split_left[0] == g_split_left[1]) return -1;
    return g_split_left[0] ? 1 : 0;
}

/* Co-op starts: each team at its side's start (the stage's starts 0 and
 * 1, or the open floor's), teammates 500 either side of it. */
/* Online mission co-op (multiplayer step 3): player 2 starts behind player 1, as split screen's does. */
static int g_coop_behind;
static void coop_spawn(acr_gen1_battle *b) {
    const int n = acr_gen1_battle_fighters(b);
    for (int team = 0; team < 2; ++team) {
        int32_t x, y = 0, z;
        uint16_t yaw;
        if (g_stage_on) { const int32_t *st = g_stage.start[team]; x = st[0]; y = st[1]; z = st[2]; yaw = (uint16_t)(st[3] & 4095); }
        else { x = 0; z = team ? 2500 : -2500; yaw = team ? 2048 : 0; }
        int members[ACR_GEN1_MAX_FIGHTERS], m = 0;
        for (int i = 0; i < n; ++i) if (acr_gen1_battle_team(b, i) == team) members[m++] = i;
        for (int k = 0; k < m; ++k) {
            /* along the start's right: (cos, -sin); 1000 apart (two: -500 and 500) */
            const int32_t side = (int32_t)(2 * k - (m - 1)) * 500;
            int32_t dx = (int32_t)((int64_t)side * acr_gen1_cos(yaw) / 4096),
                    dz = (int32_t)((int64_t)-side * acr_gen1_sin(yaw) / 4096);
            if ((g_split_coop || g_coop_behind) && team == 0) {
                /* Split screen co-op: player 1 on the real start, player 2
                 * 600 behind them (safe in a mission's corridors). */
                const int32_t back = -600 * k;
                dx = (int32_t)((int64_t)back * acr_gen1_sin(yaw) / 4096);
                dz = (int32_t)((int64_t)back * acr_gen1_cos(yaw) / 4096);
            }
            acr_gen1_fighter *f = &b->f[members[k]];
            acr_gen1_ac_spawn(&f->ac, f->def, (x + dx) * 64, (z + dz) * 64, yaw);
            f->ac.y = f->ac.py = f->ac.sy = y * 64;
        }
    }
}
/* A big fight (--big): fighter k on team k % teams (free-for-all when
 * teams = N), the teams spread evenly on a ring round the middle of the
 * stage (between its two starts) or of the open floor, facing in. Each
 * team stands together in a line across the ring, 700 apart (closer when a
 * line would reach the next team), so the team intro can show it in one
 * shot (2026-12-13; before, a team was spread over its share of the ring). */
static void big_spawn(acr_gen1_battle *b) {
    const int n = acr_gen1_battle_fighters(b);
    const int teams = g_rogue_ffa ? n : g_big_teams ? g_big_teams : 2;   /* (the co-op free-for-all: one each) */
    int32_t cx = 0, cy = 0, cz = 0, r = 3000;
    if (g_stage_on) {
        const int32_t *a = g_stage.start[0], *c = g_stage.start[1];
        cx = (a[0] + c[0]) / 2; cy = a[1]; cz = (a[2] + c[2]) / 2;
        const int64_t dx = a[0] - c[0], dz = a[2] - c[2];
        int64_t d = 0;
        while (d * d < dx * dx + dz * dz) d += 64;
        r = (int32_t)(d / 2 > 1500 ? d / 2 : 1500);
    }
    const int per = (n + teams - 1) / teams;   /* the most on a team */
    /* the gap between two teams' middles: 2 r sin(180 / teams) (a line may take half of it) */
    const int32_t chord = (int32_t)((int64_t)2 * r * acr_gen1_sin((uint16_t)(2048 / teams)) / 4096);
    int32_t gap = 700;
    if (per > 1 && chord / 2 / (per - 1) < gap) gap = chord / 2 / (per - 1);
    if (gap < 300) gap = 300;
    for (int i = 0; i < n; ++i) {
        const int t = i % teams, m = i / teams;
        const int count = (n - t + teams - 1) / teams;   /* on team t */
        b->f[i].team = (uint8_t)t;
        const uint16_t ang = (uint16_t)(t * 4096 / teams);
        const int32_t along = (int32_t)((2 * m - (count - 1)) * gap / 2);   /* across the ring */
        const int32_t sn = acr_gen1_sin(ang), cs = acr_gen1_cos(ang);
        const int32_t x = cx - (int32_t)((int64_t)r * sn / 4096) + (int32_t)((int64_t)along * cs / 4096);
        const int32_t z = cz - (int32_t)((int64_t)r * cs / 4096) - (int32_t)((int64_t)along * sn / 4096);
        acr_gen1_ac_spawn(&b->f[i].ac, b->f[i].def, x * 64, z * 64, ang);
        b->f[i].ac.y = b->f[i].ac.py = b->f[i].ac.sy = cy * 64;
    }
}
static acr_gen1_catalog g_catalog;
static char g_part_names[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX][24];

/* Which save g_hangar is: 0 player 1's, 1 player 2's (split screen). Each
 * player is on one save file from the save list (save_list.h): the game
 * saves into it by itself, and SYSTEM > SAVE / LOAD picks another. The
 * file each player was last on is remembered (current-save*.txt). ACR_SAVE
 * (tests) names player 1's file; player 2's is then beside it, -p2. */
static int g_save_slot;
static char g_cur_save[2][1200];
static void remember_path(int slot, char *out, size_t size) {
    char *pref = acr_save_path();
    SDL_snprintf(out, size, "%scurrent-save%s.txt", pref ? pref : "", slot ? "-p2" : "");
    SDL_free(pref);
}
static void save_remember(int slot) {
    if (SDL_getenv("ACR_SAVE")) return;
    char r[1300];
    remember_path(slot, r, sizeof r);
    acr_save_file(r, g_cur_save[slot], SDL_strlen(g_cur_save[slot]));
}
/* Picks each player's save file the first time it is needed. */
static void save_init(int slot) {
    if (g_cur_save[slot][0]) return;
    char *out = g_cur_save[slot];
    const size_t size = sizeof g_cur_save[slot];
    const char *env = SDL_getenv("ACR_SAVE");
    if (env && env[0]) {
        SDL_strlcpy(out, env, size);
        if (slot) {
            char *dot = SDL_strrchr(out, '.');
            if (dot && !SDL_strchr(dot, '/')) { char ext[16]; SDL_strlcpy(ext, dot, sizeof ext); *dot = 0; SDL_strlcat(out, "-p2", size); SDL_strlcat(out, ext, size); }
            else SDL_strlcat(out, "-p2", size);
        }
        return;
    }
    char r[1300];
    remember_path(slot, r, sizeof r);
    char *t = SDL_LoadFile(r, NULL);
    SDL_PathInfo info;
    if (t && t[0] && SDL_GetPathInfo(t, &info)) { SDL_strlcpy(out, t, size); SDL_free(t); return; }
    SDL_free(t);
    char dir[1200];
    save_list_dir(dir, sizeof dir);
    SDL_snprintf(out, size, "%s%s", dir, slot ? "player-2.acrsave" : "save-01.acrsave");
    if (!slot) {   /* the old single save (gen1-save.toml) becomes the first in the list */
        char *pref = acr_pref_path();
        char old[1300];
        SDL_snprintf(old, sizeof old, "%sgen1-save.toml", pref ? pref : "");
        SDL_free(pref);
        size_t n = 0;
        void *data = SDL_GetPathInfo(out, &info) ? NULL : SDL_LoadFile(old, &n);
        if (data) { acr_save_file(out, data, n); SDL_Log("save: moved the old save into the save list (%s)", out); }
        SDL_free(data);
    }
    save_remember(slot);
}
static void save_path(char *out, size_t size) {
    save_init(g_save_slot);
    SDL_strlcpy(out, g_cur_save[g_save_slot], size);
}
/* AI pilot training keeps its data per save (ai_pilot.h): the save in the
 * garage now, and save slot k's (0 player 1's, 1 player 2's). */
static const char *aip_current_save(void) { save_init(g_save_slot); return g_cur_save[g_save_slot]; }
static const char *aip_slot_save(int k) { k = k ? 1 : 0; save_init(k); return g_cur_save[k]; }
/* SUBMIT's player id: the save's own (GARAGE > ASSEMBLY > BUILDS shares
 * builds with it); a new one is saved with the save (docs/AI-PILOT.md). */
static char *aip_player_id(void) { return g_builds.player; }
static int hangar_autosave(void);
static void aip_player_changed(void) { hangar_autosave(); }

/* A save file: the garage, then [missions], then the arena ranks after this line. */
#define ARENA_MARK "\n# ---- arena ----\n"

/* A save from before Master of Arena's story, just read into
 * missions_record() (acr_gen1_moa_adopt, acr_gen1_missions.h): the story
 * starts at its beginning, or is finished if that save's game was
 * (moa_cleared in `arena_text`, the save's arena part; NULL none). Without
 * this, a save that had won Eliminate Fugitive on the old open list showed
 * MASTER OF ARENA crossed out for good. */
static void story_adopt_old_save(const char *arena_text) {
    const char *c_ = arena_text ? SDL_strstr(arena_text, "moa_cleared") : NULL;
    const char *e_ = c_ ? SDL_strchr(c_, '=') : NULL;
    const int cleared_ = e_ && SDL_atoi(e_ + 1) != 0;
    if (!acr_gen1_moa_adopt(missions_record(), cleared_)) return;
    SDL_Log(cleared_ ? "save: from before Master of Arena's story, its game finished: every mission stays listed"
                     : "save: from before Master of Arena's story: the story starts at its beginning "
                       "(earlier Master of Arena wins are kept as moa_before)");
    missions_story_adopted();
}

/* Loads the save, or starts a new one from the starting AC. */
static int g_start_parts[SLOT_COUNT];   /* the starting AC (a new game's build) */
static void hangar_fresh(void);
static void hangar_open(const int start[SLOT_COUNT]) {
    memcpy(g_start_parts, start, sizeof g_start_parts);
    char path[1200];
    save_path(path, sizeof path);
    /* The disc's default colours (CHANGE COLOR's DEFAULT, a new game's paint). */
    char cpath[1200];
    SDL_snprintf(cpath, sizeof cpath, "%s/models/colours.toml", g_import_dir);
    char *ct = SDL_LoadFile(cpath, NULL);
    const char *v = ct ? SDL_strstr(ct, "default") : NULL;
    if (v && (v = SDL_strchr(v, '[')) != NULL)
        for (int k = 0; k < 12; ++k) {
            char *end;
            const long x = SDL_strtol(v + 1, &end, 10);
            if (end == v + 1 || x < 0 || x > 63) break;
            g_paint_default[k / 3][k % 3] = (uint8_t)x;
            v = end;
            while (*v == ' ') ++v;
            if (*v != ',') break;
        }
    SDL_free(ct);
    char *text = SDL_LoadFile(path, NULL);
    char *arena_part = text ? SDL_strstr(text, ARENA_MARK) : NULL;
    if (arena_part) *arena_part = 0;
    const int ok = text && acr_gen1_save_read(&g_hangar, text);
    if (ok) acr_gen1_mission_record_read(missions_record(), text);   /* the save's [missions] */
    if (ok) story_adopt_old_save(arena_part ? arena_part + sizeof ARENA_MARK - 1 : NULL);
    if (ok) acr_gen1_builds_read(&g_builds, text);                    /* ... and its [build]s */
    SDL_free(text);   /* (the arena keeps its own arena.toml while playing) */
    if (ok) return;
    hangar_fresh();
}

/* A new game: the starting AC, the starting credits, the disc's paint. */
static void hangar_fresh(void) {
    ac1wb_forget();   /* NEW GAME while flying as an AC1 Raven: the new garage stays */
    const int *start = g_start_parts;
    uint8_t s[SLOT_COUNT];
    for (int i = 0; i < SLOT_COUNT; ++i) s[i] = (uint8_t)start[i];
    acr_gen1_hangar_new(&g_hangar, s, 0, (int32_t)g_new_credits);
    memset(&g_builds, 0, sizeof g_builds);   /* a new game has no saved builds */
    if (k_test_kit) acr_gen1_hangar_give_all(&g_hangar, &g_catalog);
    memcpy(g_hangar.colours, g_paint_default, sizeof g_hangar.colours);
    acr_gen1_paint_fill(g_hangar.paint, (const uint8_t (*)[3])g_paint_default);   /* CHANGE COLOR starts on the default */
    SDL_strlcpy(g_hangar.ac_name, "AC", sizeof g_hangar.ac_name);
    SDL_strlcpy(g_hangar.pilot_name, "RAVEN", sizeof g_hangar.pilot_name);
}

/* DATA > AUTO SAVE (2026-12-01, asked for by players; g_settings.autosave,
 * on as the standard). On: the game writes the save by itself after every
 * change (the garage, the shop, a mission's or arena fight's result), as it
 * always did. Off: those moments only mark the game as changed, the hangar
 * menu shows NOT SAVED, and nothing is written until DATA > SAVE (or NEW
 * GAME, which says it replaces the save, or turning AUTO SAVE back on).
 * Quitting or DATA > LOAD then goes back to the last save. Only player 1's
 * game: player 2's split-screen save has no SAVE screen of its own, so it
 * always saves by itself. The Rogue Arena run, the Community Arena record,
 * the settings and the controls are files of their own and are not
 * touched by this. docs/CHANGELOG.md, 2026-12-01. */
static int g_unsaved;   /* auto save off: player 1's game has changes its save file doesn't */
static int hangar_save(void);
static void hangar_touched(void) {
    if (!g_settings.autosave && g_save_slot == 0) g_unsaved = 1;
}
static int hangar_autosave(void) {
    if (g_settings.autosave || g_save_slot == 1) return hangar_save();
    g_unsaved = 1;
    return 0;
}

static int hangar_save(void) {
    char path[1200];
    static char text[131072];   /* the garage, its paint, the missions record and the saved builds (64 KB until the 2026-12-17 audit: 40 painted builds are 23 KB, the Arena record up to 32 KB) */
    save_path(path, sizeof path);
    /* AC1 workbench: flying as a Raven, the save keeps the player's own garage */
    const acr_gen1_hangar *real_ = g_save_slot == 0 ? ac1wb_real_hangar() : NULL;
    size_t n = acr_gen1_save_write(real_ ? real_ : &g_hangar, text, sizeof text);
    static char text_arena[32768];
    if (n < sizeof text) n += acr_gen1_mission_record_write(missions_record(), text + n, sizeof text - n);
    if (n < sizeof text) n += acr_gen1_builds_write(&g_builds, text + n, sizeof text - n);
    if (n + sizeof ARENA_MARK < sizeof text) {
        const size_t an = arena_write_text(text_arena, sizeof text_arena);
        if (an < sizeof text_arena && n + sizeof ARENA_MARK + an < sizeof text) {
            memcpy(text + n, ARENA_MARK, sizeof ARENA_MARK - 1); n += sizeof ARENA_MARK - 1;
            memcpy(text + n, text_arena, an); n += an;
        } else SDL_Log("save: the Arena record didn't fit (%u + %u bytes): this save is written without it", (unsigned)n, (unsigned)an);   /* (never seen; said aloud so it can't go unnoticed) */
    }
    const int ok = n < sizeof text && acr_save_file(path, text, n);
    if (ok && g_save_slot == 0) g_unsaved = 0;
    return ok;
}

/* A hidden part isn't in its mission when you own it or the shop offers it:
 * its point is removed as the mission loads (MoA mission 2 0x800A3228:
 * owned 0x80036FEC[part] or shop stock 0x800370EC[part] not 0). */
static void mission_hidden_parts(acr_gen1_battle *b) {
    const acr_gen1_mspec *spec_ = b->mission.run.on ? b->mission.spec : NULL;
    for (int k = 0; spec_ && k < spec_->pickups; ++k) {
        int cat_, ix_;
        if (!spec_->pickup[k].part || !acr_gen1_owned_part(spec_->pickup[k].part, &cat_, &ix_)) continue;
        const int owned_ = g_hangar.owned[cat_][ix_] != 0;
        if (!owned_ && !acr_gen1_shop_offers(&g_hangar, &g_catalog, (acr_gen1_category)cat_, (unsigned)ix_)) continue;
        acr_gen1_mspec_remove_point(b, spec_->pickup[k].point);
        SDL_Log("mission spec: the hidden part at point %d isn't here (%s)", spec_->pickup[k].point,
                owned_ ? "you own it" : "the shop offers it");
    }
}

/* SYSTEM > LOAD: the saved garage again, if there is one. */
static int hangar_load(void) {
    char path[1200];
    save_path(path, sizeof path);
    char *text = SDL_LoadFile(path, NULL);
    char *arena_part = text ? SDL_strstr(text, ARENA_MARK) : NULL;
    if (arena_part) *arena_part = 0;
    acr_gen1_hangar h;
    const int ok = text && acr_gen1_save_read(&h, text);
    if (ok) {
        ac1wb_forget();   /* LOAD while flying as an AC1 Raven: the loaded garage stays */
        memset(missions_record(), 0, sizeof *missions_record());
        acr_gen1_mission_record_read(missions_record(), text);
        acr_gen1_builds_read(&g_builds, text);
        if (arena_part) arena_read_text(arena_part + sizeof ARENA_MARK - 1);   /* the save's arena ranks */
        story_adopt_old_save(arena_part ? arena_part + sizeof ARENA_MARK - 1 : NULL);
        missions_mail_check();
    }
    SDL_free(text);
    if (ok) g_hangar = h;
    if (ok && g_save_slot == 0) g_unsaved = 0;
    if (ok && arena_late_prizes()) hangar_autosave();   /* Champion's SP-ABS_Re, owed by older builds */
    if (ok && arena_season_check()) hangar_autosave();  /* the loaded save's arena season (docs/SEASONS.md) */
    return ok;
}

/* Auto save off, at the game's start: the arena ranks come from the save
 * too. (The Arena keeps arena.toml up to date by itself while playing, and
 * starts from it; with auto save off that file can be ahead of the save,
 * e.g. a fight lost and the game closed without saving.) */
static void arena_from_save(void) {
    char path[1200];
    save_path(path, sizeof path);
    char *text = SDL_LoadFile(path, NULL);
    const char *arena_part = text ? SDL_strstr(text, ARENA_MARK) : NULL;
    if (arena_part) arena_read_text(arena_part + sizeof ARENA_MARK - 1);
    SDL_free(text);
}

static void hangar_parts(int parts[SLOT_COUNT]) {
    for (int i = 0; i < SLOT_COUNT; ++i) parts[i] = g_hangar.fitted[i];
}

/* Player 2's save (split screen): kept in g_hangar2 and swapped into
 * g_hangar while player 2 is in the garage, so the garage, its saving and
 * its checks work on it unchanged. */
static acr_gen1_hangar g_hangar2;
static acr_gen1_builds g_builds2;   /* player 2's saved builds, swapped like the garage */
static int g_hangar2_ok;
static void p2_swap(void) {
    const acr_gen1_hangar t = g_hangar;
    g_hangar = g_hangar2; g_hangar2 = t;
    static acr_gen1_builds tb;
    tb = g_builds; g_builds = g_builds2; g_builds2 = tb;
    g_save_slot ^= 1;
    if (ACR_GEN2) gen2_garage_use_player(g_save_slot);   /* [Gen2] B4: each player's own Gen 2 garage */
    missions_swap_record();   /* each save's own missions record and arena ladder */
    arena_swap_player();
}
/* Loads player 2's save the first time (a new game for them if none). */
static void p2_ensure(void) {
    if (g_hangar2_ok) return;
    p2_swap();
    memset(missions_record(), 0, sizeof *missions_record());   /* a save without them starts fresh */
    arena_reset_ladder();
    if (!hangar_load()) {
        hangar_fresh();
        SDL_strlcpy(g_hangar.pilot_name, "PLAYER 2", sizeof g_hangar.pilot_name);
        SDL_strlcpy(g_hangar.ac_name, "P2 AC", sizeof g_hangar.ac_name);
        hangar_save();
    }
    p2_swap();
    g_hangar2_ok = 1;
}
static void p2_parts(int parts[SLOT_COUNT]) {
    p2_ensure();
    for (int i = 0; i < SLOT_COUNT; ++i) parts[i] = g_hangar2.fitted[i];
}

/* Menu input from the controller: d-pad or stick, repeating while held. */
static garage_action pad_direction_at(SDL_Gamepad *pad, Uint64 now_ms, int slot) {
    static int helds[3];
    static Uint64 nexts[3];
    int *const held_ = &helds[slot];
    Uint64 *const next_ = &nexts[slot];
    int dir = 0;
    if (pad) {
        const int ax = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), ay = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP) || ay < -20000) dir = GA_UP;
        else if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN) || ay > 20000) dir = GA_DOWN;
        else if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || ax < -20000) dir = GA_LEFT;
        else if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || ax > 20000) dir = GA_RIGHT;
    }
    if (!dir) { *held_ = 0; return GA_NONE; }
    /* under a loading card: nothing, and a direction held through it needs a fresh press */
    if (ui_transition_input_blocked(now_ms)) { *held_ = dir; *next_ = now_ms + 380; return GA_NONE; }
    if (dir != *held_) { *held_ = dir; *next_ = now_ms + 380; return (garage_action)dir; }
    if (now_ms >= *next_) { *next_ = now_ms + 70; return (garage_action)dir; }
    return GA_NONE;
}
/* The slot pad_direction repeats in: 0, or 1 / 2 for player 1 / 2 while the
 * two hubs take turns (so one player's held direction doesn't reset the
 * other's repeat). */
static int g_pad_slot;
static garage_action pad_direction(SDL_Gamepad *pad, Uint64 now_ms) { return pad_direction_at(pad, now_ms, g_pad_slot); }

/* Split screen: player 2's controller (the second one, or the only one
 * when player 1 has the keyboard). */
static SDL_Gamepad *p2_pad(SDL_Gamepad *const pads[2]) { return pads[1] ? pads[1] : pads[0]; }
/* Split screen: which player a key or button belongs to (the keyboard
 * and controller 1 are player 1, unless controller 1 is the only one). */
static int split_player_of(SDL_Gamepad *const pads[2], const SDL_Event *e) {
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP)
        return pads[1] ? player_of(pads, e->gbutton.which, 0) == 1 : 1;
    return 0;
}

/* Menu keys and buttons: the arrows (and WASD, unless a menu action took
 * the key) move; OK, BACK, the tabs, INFO and EXTRA are as mapped on the
 * CONTROLS page's MENUS tab (controls_menu_key / _pad, 2026-12-17). */
static garage_action key_action(SDL_Scancode k) {
    const garage_action m = controls_menu_key((int)k);
    if (m != GA_NONE) return m;
    switch (k) {
    case SDL_SCANCODE_UP: case SDL_SCANCODE_W: return GA_UP;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_S: return GA_DOWN;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_A: return GA_LEFT;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_D: return GA_RIGHT;
    default: return GA_NONE;
    }
}

static garage_action button_action(int b) { return controls_menu_pad(b); }

/* The garage's part previews (ASSEMBLY, the shop, OPTIONAL PARTS): each
 * part framed to about 80% of its box (owner, 2026-11-30: they looked
 * small), from its real reach as it turns, not its bounding sphere. The
 * camera stands 4,000 back with a 30 degree lens; the part's near side
 * comes closer as it turns, so that is allowed for too. */
#define MENU_PART_PITCH 0.35f
#define MENU_PART_FILL 0.80f
static float menu_part_size(const demo_object *o, float aspect) {
    float hw, hh;
    demo_object_extent(o, MENU_PART_PITCH, &hw, &hh);
    if (hw < 1e-3f) hw = 1e-3f;
    if (hh < 1e-3f) hh = 1e-3f;
    const float d = 4000.0f, t = MENU_PART_FILL * tanf(15.0f * 3.14159265f / 180.0f);
    const float tall = t * d / (hh + t * hw), wide = t * aspect * d / (hw * (1.0f + t * aspect));
    return tall < wide ? tall : wide;
}

/* The paint a garage model of one body part takes (0 head, 1 core, 2 arms,
 * 3 legs), as the garage's AC is painted (refresh_model): Rogue Arena's run
 * colours, else CHANGE COLOR's for that part. NULL: the import's colours. */
static const uint8_t (*menu_part_paint(int part))[3] {
    if (g_paint_on[0]) return (const uint8_t (*)[3])g_paint[0];
    if (g_part_args || part < 0 || part > 3) return NULL;
    return (const uint8_t (*)[3])g_hangar.paint[part];
}

/* OPTIONAL PARTS: the highlighted option's own model turning in the middle
 * of the screen (models/menu/option/NN, loaded once each). */
static void draw_option_model(int bit, int ph, float hx, float hy, float hw, float hh, unsigned tick) {
    static demo_object objs[ACR_GEN1_OPTION_MAX];
    static uint8_t tried[ACR_GEN1_OPTION_MAX];
    if (bit < 0 || bit >= ACR_GEN1_OPTION_MAX) return;
    if (!tried[bit]) { tried[bit] = 1; demo_object_load(g_import_dir, "option", bit, &objs[bit]); }
    if (!objs[bit].ok) return;
    const float s = (float)ph / 480.0f;
    const int x = (int)(hx * s), y = (int)(hy * s), w = (int)(hw * s), h = (int)(hh * s);
    if (w < 8 || h < 8) return;
    float proj[16], viewm[16];
    acr_mat_perspective(proj, 30.0f * 3.14159265f / 180.0f, (float)w / (float)h, 50.0f, 40000.0f);
    /* y-down garage models: camera turned over, as draw_menu_part */
    const float eye[3] = { 0, 0, -4000.0f }, fwd[3] = { 0, 0, 1 }, up[3] = { 0, -1, 0 };
    acr_mat_look(viewm, eye, fwd, up);
    for (int k = 0; k < 4; ++k) viewm[4 * k] = -viewm[4 * k];
    acr_render_view3d(x, y, w, h, proj, viewm, NULL);
    demo_object_draw(&objs[bit], menu_part_size(&objs[bit], (float)w / (float)h), (float)tick * 0.02f, MENU_PART_PITCH, &g_light);
}

/* GARAGE > ASSEMBLY: the part being looked at, turning (solid, not a
 * wireframe: the user, 2026-11-27), from models/menu/<kind>/NN; each
 * model is loaded the first time it is shown and kept. */
static void draw_menu_part(const char *kind, int index, int ph, float hx, float hy, float hw, float hh, unsigned tick) {
    enum { KINDS = 11 };
    static const char *const k_kinds[KINDS] = {
        "core", "booster", "head", "arms", "blade", "hand", "back", "generator", "fcs", "legs", "option" };
    static demo_object *objs[KINDS][ACR_GEN1_PART_MAX];
    static uint8_t tried[KINDS][ACR_GEN1_PART_MAX];
    /* the paint each was last drawn in (owner, 2026-11-30: the previews in
     * the player's colours); repainted when CHANGE COLOR changes it */
    static uint8_t painted[KINDS][ACR_GEN1_PART_MAX][4][3];
    static uint8_t painted_on[KINDS][ACR_GEN1_PART_MAX];
    int k = 0;
    while (k < KINDS && strcmp(k_kinds[k], kind)) ++k;
    if (k == KINDS || index < 0 || index >= ACR_GEN1_PART_MAX) return;
    if (!tried[k][index]) {
        tried[k][index] = 1;
        objs[k][index] = (demo_object *)SDL_calloc(1, sizeof(demo_object));
        if (objs[k][index] && !demo_object_load(g_import_dir, kind, index, objs[k][index])) {
            SDL_free(objs[k][index]);
            objs[k][index] = NULL;
        }
    }
    demo_object *o = objs[k][index];
    if (!o || !o->ok) return;
    {   /* body parts (k_kinds order: core 0, head 2, arms 3, legs 9) wear the AC's paint */
        const int part = k == 2 ? 0 : k == 0 ? 1 : k == 3 ? 2 : k == 9 ? 3 : -1;
        const uint8_t (*want)[3] = part >= 0 ? menu_part_paint(part) : NULL;
        if (part >= 0 && (painted_on[k][index] != (want != NULL) ||
                          (want && memcmp(painted[k][index], want, sizeof painted[k][index])))) {
            demo_object_paint(o, g_import_dir, kind, index, want);   /* noted even if it fails: no retry every frame */
            painted_on[k][index] = want != NULL;
            if (want) memcpy(painted[k][index], want, sizeof painted[k][index]);
        }
    }
    const float s = (float)ph / 480.0f;
    const int x = (int)(hx * s), y = (int)(hy * s), w = (int)(hw * s), h = (int)(hh * s);
    if (w < 8 || h < 8) return;
    float proj[16], viewm[16];
    acr_mat_perspective(proj, 30.0f * 3.14159265f / 180.0f, (float)w / (float)h, 50.0f, 40000.0f);
    /* the disc's garage models have y down (PS1 space): turn the camera
     * over so the part stands the right way up */
    const float eye[3] = { 0, 0, -4000.0f }, fwd[3] = { 0, 0, 1 }, up[3] = { 0, -1, 0 };
    acr_mat_look(viewm, eye, fwd, up);
    for (int j = 0; j < 4; ++j) viewm[4 * j] = -viewm[4 * j];
    acr_render_view3d(x, y, w, h, proj, viewm, NULL);
    demo_object_draw(o, menu_part_size(o, (float)w / (float)h), (float)tick * 0.02f, MENU_PART_PITCH, &g_light);
}

/* A mission's hidden parts: the part itself lying on the ground at its
 * point, turning slowly, PICKUP_GROW x its real size so it is easy to see
 * (owner, 2026-12-02; the disc's own look isn't read). Garage models
 * (models/menu/<kind>/NN), loaded once each. */
#define PICKUP_GROW 1.3f
static void draw_pickups(const acr_gen1_battle *b) {
    enum { KINDS = 11, SLOTS = 8 };
    static const char *const k_kinds[KINDS] = {
        "core", "booster", "head", "arms", "blade", "hand", "back", "generator", "fcs", "legs", "option" };
    static demo_object objs[SLOTS];
    static int loaded_part[SLOTS];
    if (!b->mission.run.on || !b->mission.spec) return;
    for (int k = 0; k < b->mission.spec->pickups && k < SLOTS; ++k) {
        int16_t pos[3];
        const int part = acr_gen1_mspec_pickup_at(b, k, pos);
        int cat = 0, ix = 0;
        if (!part || !acr_gen1_owned_part(part, &cat, &ix) || cat < 0 || cat >= KINDS) continue;
        if (loaded_part[k] != part) {
            if (objs[k].ok) demo_object_free(&objs[k]);
            SDL_zero(objs[k]);
            loaded_part[k] = part;
            if (!demo_object_load(g_import_dir, k_kinds[cat], ix, &objs[k])) objs[k].ok = 0;
        }
        if (!objs[k].ok) continue;
        const float size = 2.0f * objs[k].radius * ACR_GEN1_MODEL_SCALE * PICKUP_GROW;
        const float spin = (float)SDL_GetTicks() * 0.0008f;
        demo_object_draw_at(&objs[k], size, spin, 0.0f, (float)ACR_GX(pos[0]), -(float)pos[1] + size * 0.5f,
                            (float)pos[2], &g_light);
    }
}

/* Our mission files' keys (`key` lines, mission builder): until picked up
 * (spec flag "key<n>"), a part model (option chip 00, the import's own)
 * spinning and bobbing at the spot, KEY_SIZE across, so it reads as an item
 * to fly into. */
#define KEY_SIZE 420.0f
static void draw_keys(const acr_gen1_battle *b) {
    static demo_object obj;
    static int tried;
    int32_t pos[ACR_GEN1_CUSTOM_KEYS][3];
    if (!b->mission.run.on || !b->mission.spec) return;
    const int n = missions_own_keys(pos, ACR_GEN1_CUSTOM_KEYS);
    if (!n) return;
    if (!tried) { tried = 1; if (!demo_object_load(g_import_dir, "option", 0, &obj)) obj.ok = 0; }
    if (!obj.ok) return;
    const float t = (float)SDL_GetTicks() * 0.001f;
    for (int k = 0; k < n; ++k) {
        char flag[8];
        SDL_snprintf(flag, sizeof flag, "key%d", k);
        if (acr_gen1_mspec_flag(b, flag)) continue;
        const float bob = 60.0f * sinf(t * 2.5f + (float)k);
        demo_object_draw_at(&obj, KEY_SIZE, t * 1.6f, 0.0f, (float)ACR_GX(pos[k][0]), -(float)pos[k][1] + KEY_SIZE + bob,
                            (float)pos[k][2], &g_light);
    }
}

/* The hangar main menu: the room in 3D around the player's own AC
 * (hangar3d.c), from a low camera looking up at it, the AC standing on
 * its gantry with a slight idle bob. Lens-shifted so the AC stands above
 * the console. */
static void draw_hangar_ac(int ph, float hud_w, unsigned ms) {
    const float s = (float)ph / 480.0f;
    const int w = (int)(hud_w * s), h = ph;
    float mn[3] = { -400, 0, -400 }, mx[3] = { 400, 1600, 400 };
    if (g_model[0].ok) demo_model_bounds(&g_model[0], 0, 0, mn, mx);
    const float height = mx[1] - mn[1] > 100 ? mx[1] - mn[1] : 1600;
    const float half_w = fmaxf(fabsf(mn[0]), fabsf(mx[0])) > 50 ? fmaxf(fabsf(mn[0]), fabsf(mx[0])) : 0.3f * height;
    float eye[3], target[3];
    hangar3d_view hv;
    hangar3d_life(g_settings.visuals);   /* VISUALS = ORIGINAL: the room as it was */
    hangar3d_camera(height, half_w, ms, eye, target, &hv);
    float proj[16], viewm[16];
    acr_mat_perspective(proj, 52.0f * 3.14159265f / 180.0f, (float)w / (float)h, 30.0f, 80000.0f);
    proj[9] = -0.36f;   /* lens shift: the AC sits in the top part of the screen, over the console */
    const float fwd[3] = { target[0] - eye[0], target[1] - eye[1], target[2] - eye[2] }, up[3] = { 0, 1, 0 };
    acr_mat_look(viewm, eye, fwd, up);
    for (int k = 0; k < 4; ++k) viewm[4 * k] = -viewm[4 * k];
    const acr_fog fog = { 1.6f * height, 9.0f * height, 12, 13, 16 };
    acr_render_view3d_scaled(0, 0, w, h, proj, viewm, &fog);   /* 3D RESOLUTION applies */
    hangar3d_solid(height, half_w, ms);
    const float bob = sinf((float)ms / 4000.0f * 6.2831853f) * height * 0.004f;
    g_model[0].emblem = emblem_texture(g_hangar.emblem);
    if (g_model[0].ok) demo_model_draw(&g_model[0], 0, 0, 0, bob, 0, 3.14159265f, 1.0f, &g_light);
    else { add_ac(v3(0, bob, 0), 3.14159265f, 0, 0); flush_scene(); }
    hangar3d_fx(height, half_w, ms, &hv);
    /* the status board's screen on the HUD grid, for the weapon readout
     * the hub draws over it (garage.c, 2026-12-24): the rectangle inside
     * its four projected corners */
    float bc[4][3];
    if (hangar3d_board(height, half_w, bc)) {
        float sx[4], sy[4];
        int ok = 1;
        for (int i = 0; i < 4; ++i) {
            float e[4], c[4];
            for (int r = 0; r < 4; ++r) e[r] = viewm[r] * bc[i][0] + viewm[4 + r] * bc[i][1] + viewm[8 + r] * bc[i][2] + viewm[12 + r];
            for (int r = 0; r < 4; ++r) c[r] = proj[r] * e[0] + proj[4 + r] * e[1] + proj[8 + r] * e[2] + proj[12 + r] * e[3];
            if (c[3] <= 1.0f) { ok = 0; break; }
            sx[i] = (c[0] / c[3] * 0.5f + 0.5f) * hud_w;
            sy[i] = (0.5f - c[1] / c[3] * 0.5f) * 480.0f;
        }
        if (ok) garage_hub_board(fmaxf(sx[0], sx[3]), fmaxf(sy[0], sy[1]), fminf(sx[1], sx[2]), fminf(sy[2], sy[3]));
    }
}

/* The garage's AC: turning slowly, standing, in the middle of the screen
 * (GARAGE > ASSEMBLY: the selected slot's part as a pulsing red wireframe). */
static void draw_garage_ac(const garage_ui *ui, int pw, int ph, float hud_w, unsigned tick) {
    float hx, hy, hw, hh;
    garage_view_rect_ui(ui, hud_w, &hx, &hy, &hw, &hh);
    const float s = (float)ph / 480.0f;
    const int x = (int)(hx * s), y = (int)(hy * s), w = (int)(hw * s), h = (int)(hh * s);
    if (w < 8 || h < 8) return;
    (void)pw;
    float proj[16], viewm[16];
    acr_mat_perspective(proj, 40.0f * 3.14159265f / 180.0f, (float)w / (float)h, 50.0f, 40000.0f);
    float eye[3] = { 0, 1000.0f, -2700.0f }, fwd[3] = { 0, -0.2f, 1 };
    const float up[3] = { 0, 1, 0 };
    if (garage_wire_kinds(ui) || ui->screen == 1) {
        /* ASSEMBLE: the whole AC, about 80% of the box's height */
        float mn[3] = { -400, 0, -400 }, mx[3] = { 400, 1600, 400 };
        if (g_model[0].ok) demo_model_bounds(&g_model[0], 0, 0, mn, mx);
        const float height = mx[1] - mn[1] > 100 ? mx[1] - mn[1] : 1600;
        const float span = height > (mx[0] - mn[0]) * 1.1f ? height : (mx[0] - mn[0]) * 1.1f;
        const float dist = span / (2.0f * tanf(20.0f * 3.14159265f / 180.0f) * 0.8f) + 600.0f;
        eye[1] = mn[1] + height * 0.62f;
        eye[2] = -dist;
        fwd[1] = -0.12f;
    } else if (ui->screen == 5) {
        /* PAINT (owner, 2026-11-28): the AC large in the wide box, closer still on the
         * part being coloured. The parts are framed by bands of the AC's height (the
         * models have no per-part boxes): head the top, core the chest, arms the
         * shoulders down to the hands (wider), legs the bottom half. Eased. */
        float mn[3] = { -400, 0, -400 }, mx[3] = { 400, 1600, 400 };
        if (g_model[0].ok) demo_model_bounds(&g_model[0], 0, 0, mn, mx);
        const float height = mx[1] - mn[1] > 100 ? mx[1] - mn[1] : 1600, width = mx[0] - mn[0] > 100 ? mx[0] - mn[0] : 800;
        static const float k_band[4][3] = {   /* centre, height span (fractions of the AC's height), width span (of its width) */
            [ACR_GEN1_PAINT_HEAD] = { 0.88f, 0.30f, 0.45f }, [ACR_GEN1_PAINT_CORE] = { 0.74f, 0.40f, 0.70f },
            [ACR_GEN1_PAINT_ARMS] = { 0.62f, 0.55f, 1.05f }, [ACR_GEN1_PAINT_LEGS] = { 0.28f, 0.62f, 0.95f } };
        const int focus = garage_paint_focus(ui);
        const float tc = focus >= 0 && focus < 4 ? k_band[focus][0] : 0.52f;
        const float th = focus >= 0 && focus < 4 ? k_band[focus][1] : 1.04f;
        const float tw = focus >= 0 && focus < 4 ? k_band[focus][2] : 1.10f;
        static float cc = 0.52f, ch = 1.04f, cw = 1.10f;
        static uint64_t last_ms;
        const uint64_t now_ms = SDL_GetTicks();
        float k = last_ms ? (float)(now_ms - last_ms) / 140.0f : 1.0f;
        if (k > 1.0f) k = 1.0f;
        last_ms = now_ms;
        cc += (tc - cc) * k; ch += (th - ch) * k; cw += (tw - cw) * k;
        const float tanh_ = tanf(20.0f * 3.14159265f / 180.0f), aspect = (float)w / (float)h;
        const float need_h = height * ch, need_w = width * cw / aspect;   /* fill ~92% of the box */
        const float span = need_h > need_w ? need_h : need_w;
        eye[1] = mn[1] + height * cc;
        eye[2] = -(span / (2.0f * tanh_ * 0.92f) + width * 0.5f);
        fwd[1] = 0.0f;
    }
    acr_mat_look(viewm, eye, fwd, up);
    for (int k = 0; k < 4; ++k) viewm[4 * k] = -viewm[4 * k];
    acr_render_view3d(x, y, w, h, proj, viewm, NULL);
    for (int g = -2000; g <= 2000; g += 500) {   /* the hangar floor */
        line3(v3((float)g, 0, -2000), v3((float)g, 0, 2000), 52, 70, 76);
        line3(v3(-2000, 0, (float)g), v3(2000, 0, (float)g), 52, 70, 76);
    }
    flush_scene();
    const float yaw = 3.14159265f + (float)tick * 0.004f;
    unsigned wire = garage_wire_kinds(ui);
    {   /* A two-slot back unit (52 and up) sits on both shoulders: both light
         * up on either back row (only the selected side did; 2026-12-03). */
        const unsigned both = (1u << ACR_PART_BACK_LEFT) | (1u << ACR_PART_BACK_RIGHT);
        const unsigned bl = g_hangar.fitted[ACR_GEN1_SLOT_BACK_L], br = g_hangar.fitted[ACR_GEN1_SLOT_BACK_R];
        if (wire && !(wire & ~both) && ((bl != ACR_GEN1_NO_PART && bl >= 52) || (br != ACR_GEN1_NO_PART && br >= 52))) wire = both;
    }
    if (wire) {   /* ~1.6 s pulse */
        const float p = 0.5f + 0.5f * sinf((float)tick * 16.0f / 1600.0f * 6.2831853f);
        demo_model_set_wire(wire, 255, (uint8_t)(70 + 40 * p), (uint8_t)(60 + 30 * p), (uint8_t)(115 + 140 * p));
    }
    g_model[0].emblem = emblem_texture(g_hangar.emblem);
    if (g_model[0].ok) {   /* MoA's garage pose: cannons on four legs / caterpillars lean 45 degrees */
        acr_pose pose;
        acr_pose_play(&g_model[0].skel, &g_model[0].anims, 0, tick, &pose);
        demo_model_garage_pose(&g_model[0], &pose);
        /* Test aid (2026-12-03): ACR_DBG_LAYER=<n>[:<tick>] plays firing
         * layer n (the recoil) on this AC with its aim table settled (0 the
         * hand weapon's, 3 / 4 the left / right back unit's), looping, or
         * held at <tick>; ACR_DBG_YAW=<degrees> holds the turntable. Side
         * views of the recoil without a fight. */
        float yaw_ = yaw;
        if (SDL_getenv("ACR_DBG_LAYER")) {
            static acr_aim_state dbg;
            static int dbg_ok;
            if (!dbg_ok) { acr_aim_reset(&dbg); dbg_ok = 1; }
            const char *e = SDL_getenv("ACR_DBG_LAYER"), *c = SDL_strchr(e, ':');
            const int ly = SDL_atoi(e) & 3;
            const int16_t level[3] = { 0, 0, 0 };
            acr_aim_apply(&dbg, &g_model[0].skel, &g_model[0].anims, ly == 0 ? 0 : 2 + ly, level, 1000.0f, &pose);
            const float len = 7.0f + (float)ly;   /* the game's length (VS 0x80054DE4) */
            float t = c ? (float)SDL_atof(c + 1) : SDL_fmodf((float)SDL_GetTicks() * 22.0f / 1000.0f, len + 10.0f);
            acr_aim_layer(&dbg, &g_model[0].skel, &g_model[0].anims, t < len ? ly : -1, t, &pose);
            if (SDL_getenv("ACR_DBG_YAW")) yaw_ = 3.14159265f + (float)SDL_atof(SDL_getenv("ACR_DBG_YAW")) * 3.14159265f / 180.0f;
        }
        demo_model_draw_pose(&g_model[0], &pose, 0, 0, 0, yaw_, 1.0f, &g_light);
    } else { add_ac(v3(0, 0, 0), yaw, 0, 0); flush_scene(); }
    demo_model_set_wire(0, 0, 0, 0, 0);
}

/* Rogue Arena's VS and victory screens (rogue_ac_drawer): an AC drawn into a
 * HUD box, standing and framed from the top of its head down `frac` of its
 * height, or on its back. The models are kept for the screens' ACs (the
 * last few builds asked for). */
#define PORTRAITS 10
static struct {
    int used;
    unsigned age;
    int parts[SLOT_COUNT];
    uint8_t colours[4][3];
    int painted;                 /* drawn with a whole CHANGE COLOR paint (paint below) */
    uint8_t paint[4][4][3];
    demo_model m;
    float mn[3], mx[3];
    int boxed;
} g_portrait[PORTRAITS];
/* Set around a rogue_draw_ac call: draw with this whole paint (each body part
 * its own colours) instead of `colours` on every part (a Community Arena build). */
static const uint8_t (*g_portrait_paint)[4][3];
static unsigned g_portrait_age;
static int g_screen_pw, g_screen_ph;

/* Arena profile pictures (owner, 2026-11-29): Master of Arena's pre-rendered
 * pilot portraits stand the AC still with the gun arm angled forward and
 * down instead of at the floor, seen from a low camera with a long lens.
 * g_portrait_profile = 1 while arena_draw_profile_ac draws.
 * The gun arm is bent by the game's own aim table 0 (the hand-weapon arm's
 * real joints, as in battle), aimed PROFILE_AIM_DOWN below level (4096ths
 * of a turn, + = down; docs/research/gen1-models.md "Aiming"). An earlier
 * try turned the drawn arm pieces themselves, which hang off joints of
 * their own, so the pieces came loose (owner's screenshots, 2026-11-29). */
#define PROFILE_AIM_DOWN 450   /* about 40 deg below level */
static int g_portrait_profile;

static void profile_pose(const demo_model *m, acr_pose *pose) {
    if (m->anims.aim[0].count == 0) return;   /* no hand-weapon arm table: leave the idle pose */
    acr_aim_state st;
    acr_aim_reset(&st);
    const int16_t aim[3] = { PROFILE_AIM_DOWN, 0, 0 };
    acr_aim_apply(&st, &m->skel, &m->anims, 0, aim, 0.0f, pose);
}

/* Rogue Arena's PREPARATION: the highlighted part, turning (as the garage shows it). */
static void draw_menu_part(const char *kind, int index, int ph, float hx, float hy, float hw, float hh, unsigned tick);
static void rogue_draw_part(int cat, int index, float x, float y, float w, float h) {
    static const char *const k_kinds[11] = { "core", "booster", "head", "arms", "blade", "hand", "back", "generator", "fcs", "legs", "option" };
    if (cat < 0 || cat >= 11 || g_screen_ph < 1) return;
    draw_menu_part(k_kinds[cat], index, g_screen_ph, x, y, w, h, (unsigned)(SDL_GetTicks() / 16));
    acr_render_hud(0, 0, g_screen_pw, g_screen_ph);   /* back to the HUD for the text after it */
}

/* [Gen2] An AC2 ARENA Raven's picture (parts: GEN2_FOE_MARK, roster index):
 * its AC2 AC standing, in rogue_draw_ac's camera. */
/* [Gen2] B3: your Gen 2 garage AC for the arena's pictures (GEN2_GARAGE_INDEX):
 * looked up at most once a second (gen2_garage_active_dir reads its files),
 * the test AC with no garage yet. */
static gen2_ac *gen2_garage_portrait(void) {
    static Uint64 at;
    static gen2_ac *g;
    const Uint64 now = SDL_GetTicks();
    if (!g || now - at > 1000) {
        at = now;
        const char *d_ = gen2_garage_active_dir();
        gen2_ac *m_ = d_ ? gen2_ac_load_dir(d_) : NULL;
        g = m_ ? m_ : gen2_ac_load_index(g_import_dir, 0);
    }
    return g;
}

static void gen2_draw_portrait(int index, float x, float y, float w, float h, float frac, float yaw, int lying,
                               float shade) {
    gen2_ac *g = !ACR_GEN2 ? NULL : index == GEN2_GARAGE_INDEX ? gen2_garage_portrait() : gen2_ac_load_index(g_import_dir, index);
    if (g && index == GEN2_GARAGE_INDEX) gen2_ac_follow(g, NULL);   /* (the fight's movement may still be on it) */
    float mn[3], mx[3];
    if (!g || g_screen_ph < 1 || !gen2_ac_bounds(g, mn, mx)) return;
    const float s = (float)g_screen_ph / 480.0f;
    const int px = (int)(x * s), py = (int)(y * s), pw = (int)(w * s), ph = (int)(h * s);
    if (pw < 4 || ph < 4) return;
    const float tall = mx[1] - mn[1], wide = mx[0] - mn[0] > mx[2] - mn[2] ? mx[0] - mn[0] : mx[2] - mn[2];
    const float fov = (g_portrait_profile ? 22.0f : 30.0f) * 3.14159265f / 180.0f, aspect = (float)pw / (float)ph;
    float proj[16], viewm[16], eye[3], fwd[3] = { 0, 0, 1 }, up[3] = { 0, 1, 0 };
    if (!lying) {
        const float shown = tall * (g_portrait_profile ? 1.02f : frac * 1.04f);
        const float cy = g_portrait_profile ? (mn[1] + mx[1]) * 0.5f : mx[1] + tall * 0.03f - shown * 0.5f;
        const float dist = shown * 0.5f / SDL_tanf(fov * 0.5f) + wide * (g_portrait_profile ? 0.25f : 0.5f);
        eye[0] = 0; eye[1] = cy; eye[2] = -dist;
    } else {
        const float across = tall * 1.06f / aspect;
        const float dist = (across > wide ? across : wide) * 0.5f / SDL_tanf(fov * 0.5f) + wide * 0.5f;
        eye[0] = 0; eye[1] = (mn[1] + mx[1]) * 0.5f; eye[2] = -dist;
        up[0] = 1; up[1] = 0;
    }
    acr_mat_perspective(proj, fov, aspect, 20.0f, 40000.0f);
    acr_mat_look(viewm, eye, fwd, up);
    for (int i = 0; i < 4; ++i) viewm[4 * i] = -viewm[4 * i];
    acr_render_view3d(px, py, pw, ph, proj, viewm, NULL);
    acr_lighting l = g_light;
    if (shade < 1.0f) {
        l.ambient_r = (uint8_t)(l.ambient_r * shade); l.ambient_g = (uint8_t)(l.ambient_g * shade); l.ambient_b = (uint8_t)(l.ambient_b * shade);
        for (int i = 0; i < l.count && i < 3; ++i) {
            l.light[i].r = (uint8_t)(l.light[i].r * shade); l.light[i].g = (uint8_t)(l.light[i].g * shade); l.light[i].b = (uint8_t)(l.light[i].b * shade);
        }
    }
    gen2_ac_draw(g, 0, 0, 0, 3.14159265f + yaw, 1.0f, 0, &l);
    acr_render_hud(0, 0, g_screen_pw, g_screen_ph);
}

static void rogue_draw_ac(const int parts[SLOT_COUNT], const uint8_t colours[4][3], float x, float y, float w, float h,
                          float frac, float yaw, int lying, float shade) {
    if (parts[0] == GEN2_FOE_MARK) {   /* [Gen2] an AC2 ARENA Raven */
        if (parts[1] >= 0 && parts[1] < 255) gen2_draw_portrait(parts[1], x, y, w, h, frac, yaw, lying, shade);
        return;
    }
    int k = -1, oldest = 0;
    for (int i = 0; i < PORTRAITS && k < 0; ++i)
        if (g_portrait[i].used && !memcmp(g_portrait[i].parts, parts, sizeof g_portrait[i].parts) &&
            !memcmp(g_portrait[i].colours, colours, sizeof g_portrait[i].colours) &&
            g_portrait[i].painted == (g_portrait_paint != NULL) &&
            (!g_portrait_paint || !memcmp(g_portrait[i].paint, g_portrait_paint, sizeof g_portrait[i].paint)))
            k = i;
    if (k < 0) {
        for (int i = 1; i < PORTRAITS; ++i)
            if (!g_portrait[i].used || (g_portrait[oldest].used && g_portrait[i].age < g_portrait[oldest].age)) oldest = i;
        k = oldest;
        if (g_portrait[k].used) demo_model_free(&g_portrait[k].m);
        memset(&g_portrait[k], 0, sizeof g_portrait[k]);
        g_portrait[k].used = 1;
        memcpy(g_portrait[k].parts, parts, sizeof g_portrait[k].parts);
        memcpy(g_portrait[k].colours, colours, sizeof g_portrait[k].colours);
        g_portrait[k].painted = g_portrait_paint != NULL;
        if (g_portrait_paint) memcpy(g_portrait[k].paint, g_portrait_paint, sizeof g_portrait[k].paint);
        const int set = demo_pick_model(g_import_dir, parts);
        const int ok = set >= 0 && (g_portrait_paint ? demo_model_load_paint(g_import_dir, set, parts, g_portrait_paint, &g_portrait[k].m)
                                                    : demo_model_load(g_import_dir, set, parts, colours, &g_portrait[k].m));
        if (ok && core_single_booster(parts)) demo_model_single_booster(&g_portrait[k].m);
        g_portrait[k].boxed = demo_model_bounds(&g_portrait[k].m, 0, 0, g_portrait[k].mn, g_portrait[k].mx);
    }
    g_portrait[k].age = ++g_portrait_age;
    if (!g_portrait[k].m.ok || !g_portrait[k].boxed || g_screen_ph < 1) return;
    const float s = (float)g_screen_ph / 480.0f;
    const int px = (int)(x * s), py = (int)(y * s), pw = (int)(w * s), ph = (int)(h * s);
    if (pw < 4 || ph < 4) return;
    const float *mn = g_portrait[k].mn, *mx = g_portrait[k].mx;
    const float tall = mx[1] - mn[1], wide = mx[0] - mn[0] > mx[2] - mn[2] ? mx[0] - mn[0] : mx[2] - mn[2];
    const float fov = (g_portrait_profile ? 22.0f : 30.0f) * 3.14159265f / 180.0f, aspect = (float)pw / (float)ph;
    float proj[16], viewm[16], eye[3], fwd[3] = { 0, 0, 1 }, up[3] = { 0, 1, 0 };
    if (g_portrait_profile && !lying) {
        /* the whole AC from about core height, looking up a little (~7 deg) */
        /* tight: the AC fills the box (owner, 2026-11-29) */
        const float shown = tall * 1.02f, cy = (mn[1] + mx[1]) * 0.5f;
        const float dist = shown * 0.5f / SDL_tanf(fov * 0.5f) + wide * 0.25f;
        const float drop = dist * 0.12f;
        eye[0] = 0; eye[1] = cy - drop; eye[2] = -dist;
        fwd[1] = drop / dist;
    } else if (!lying) {
        /* the top `frac` of it, a little room over the head */
        const float shown = tall * frac * 1.04f, cy = mx[1] + tall * 0.03f - shown * 0.5f;
        const float dist = shown * 0.5f / SDL_tanf(fov * 0.5f) + wide * 0.5f;
        eye[0] = 0; eye[1] = cy; eye[2] = -dist;
    } else {
        /* on its back: the view rolled a quarter turn, so it lies across the box */
        const float across = tall * 1.06f / aspect;
        const float dist = (across > wide ? across : wide) * 0.5f / SDL_tanf(fov * 0.5f) + wide * 0.5f;
        eye[0] = 0; eye[1] = (mn[1] + mx[1]) * 0.5f; eye[2] = -dist;
        up[0] = 1; up[1] = 0;
    }
    acr_mat_perspective(proj, fov, aspect, 20.0f, 40000.0f);
    acr_mat_look(viewm, eye, fwd, up);
    for (int i = 0; i < 4; ++i) viewm[4 * i] = -viewm[4 * i];
    acr_render_view3d(px, py, pw, ph, proj, viewm, NULL);
    acr_lighting l = g_light;
    if (shade < 1.0f) {
        l.ambient_r = (uint8_t)(l.ambient_r * shade); l.ambient_g = (uint8_t)(l.ambient_g * shade); l.ambient_b = (uint8_t)(l.ambient_b * shade);
        for (int i = 0; i < l.count && i < 3; ++i) {
            l.light[i].r = (uint8_t)(l.light[i].r * shade); l.light[i].g = (uint8_t)(l.light[i].g * shade); l.light[i].b = (uint8_t)(l.light[i].b * shade);
        }
    }
    if (g_portrait_profile) {
        acr_pose pose;
        acr_pose_play(&g_portrait[k].m.skel, &g_portrait[k].m.anims, 0, 0, &pose);
        profile_pose(&g_portrait[k].m, &pose);
        demo_model_draw_pose(&g_portrait[k].m, &pose, 0, 0, 0, 3.14159265f + yaw, 1.0f, &l);
    } else {
        demo_model_draw(&g_portrait[k].m, 0, 0, 0, 0, 0, 3.14159265f + yaw, 1.0f, &l);
    }
    acr_render_hud(0, 0, g_screen_pw, g_screen_ph);
}

/* The Arena's profile picture: rogue_draw_ac in the profile pose and camera. */
static void arena_draw_profile_ac(const int parts[SLOT_COUNT], const uint8_t colours[4][3], float x, float y, float w,
                                  float h, float frac, float yaw, int lying, float shade) {
    g_portrait_profile = 1;
    rogue_draw_ac(parts, colours, x, y, w, h, frac, yaw, lying, shade);
    g_portrait_profile = 0;
}
/* The same with a whole CHANGE COLOR paint (a Community Arena build's). */
static void arena_draw_profile_paint(const int parts[SLOT_COUNT], const uint8_t paint[4][4][3], float x, float y, float w,
                                     float h, float frac, float yaw, int lying, float shade) {
    g_portrait_paint = paint;
    arena_draw_profile_ac(parts, paint[ACR_GEN1_PAINT_CORE], x, y, w, h, frac, yaw, lying, shade);
    g_portrait_paint = NULL;
}

static int is_disc(const char *path) {
    const char *dot = strrchr(path, '.');
    return dot && (!SDL_strcasecmp(dot, ".cue") || !SDL_strcasecmp(dot, ".bin") || !SDL_strcasecmp(dot, ".iso"));
}

/* Shows a message (several lines), then presents. */
static void show_message(SDL_Window *w, const char *text) {
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(w, &pw, &ph);
    acr_render_begin(pw, ph, 18, 22, 28);
    acr_render_hud(0, 0, pw, ph);
    float y = 60;
    for (const char *p = text; *p; ) {
        const char *nl = strchr(p, '\n');
        const size_t n = nl ? (size_t)(nl - p) : strlen(p);
        char line[96];
        SDL_snprintf(line, sizeof line, "%.*s", (int)(n < 95 ? n : 95), p);
        acr_hud_text(24, y, line, 220, 230, 235);
        y += 14;
        p += n;
        if (*p) ++p;
    }
    SDL_GL_SwapWindow(w);
}

/* Shown on start when an update needs more from the disc import (the
 * import's own copy of the disc's files; the disc itself isn't needed). */
static void refresh_notice(void *window) {
    show_message((SDL_Window *)window,
                 "THIS UPDATE NEEDS MORE FROM YOUR DISC.\n\n"
                 "READING IT NOW...\n"
                 "THIS TAKES A MOMENT.\n\n"
                 "YOUR SAVES ARE KEPT.");
}

/* Imports a disc into dir, showing progress text. Either game's disc:
 * Project Phantasma's goes beside Master of Arena's (its arena is the main
 * Arena). Returns 0 failed, 1 Master of Arena, 2 Project Phantasma, 3
 * Armored Core (AC1: its Raven ranking only, for the AC1 workbench), 4
 * [Gen2] Armored Core 2: Another Age (its new parts beside AC2's). */
static int import_disc(SDL_Window *r, const char *disc, const char *dir, char *err, int err_size) {
    show_message(r, "IMPORTING YOUR DISC...\n\nTHIS TAKES A MOMENT.");
    acr_import_stats stats;
    char why[512] = "";
    if (!acr_import_disc(disc, dir, &stats, why, sizeof why)) {
        SDL_snprintf(err, err_size, "Could not import that disc:\n%s", why);
        return 0;
    }
    return stats.ac1 ? 3 : stats.phantasma ? 2 : stats.aa_parts ? 4 : 1;
}

/* The ARENA screen's "add the Project Phantasma disc": only that disc. */
static int add_phantasma(SDL_Window *r, const char *disc, const char *dir) {
    char err[600] = "";
    if (acr_disc_is_phantasma(disc) != 1) {
        SDL_Log("arena: %s is not a Project Phantasma disc", disc);
        arena_say("THAT IS NOT A PROJECT PHANTASMA DISC.");
        return 0;
    }
    if (import_disc(r, disc, dir, err, sizeof err) != 2) {
        SDL_Log("arena: %s", err);
        arena_say("THE DISC COULD NOT BE IMPORTED.");
        return 0;
    }
    arena_reload();
    arena_say("PROJECT PHANTASMA'S ARENA IS READY.");
    return 1;
}

/* Testing aid: ACR_KEYS="ok,down,ok,..." feeds the menus (garage, network,
 * Rogue Arena) one action a frame; "wait" lets half a second pass. */
static int g_script_who;   /* the player the last scripted action was for */
/* Split screen, two hubs (multiplayer step 5; docs/NETPLAY.md#two-hubs):
 * each player has the whole hub in their own pane of the window. The main
 * loop serves one player a frame, turn about: that player's screen state
 * and save are swapped in at the top of the frame (HUB2_SWITCH in main),
 * the frame runs as it does for one player, drawing into their pane. */
static int g_hubs2;              /* the session is on */
static int g_hub_side;           /* whose frame this is: 0 player 1, 1 player 2 */
static int g_script_only = -1;   /* script_action: only this player's actions now (-1: anyone's) */
/* This frame's pane (x, y, w, h in window pixels; w 0: none). While one is
 * on, the frame's code sees the pane as the window (window_size below). */
static int g_hub_pane[4];
static bool window_size(SDL_Window *w, int *pw, int *ph) {
    if (g_hub_pane[2] > 0) { if (pw) *pw = g_hub_pane[2]; if (ph) *ph = g_hub_pane[3]; return true; }
    if (w == ACR_EXT_WIN) return split_android_ext_size(pw, ph) != 0;   /* Android's video out */
    return SDL_GetWindowSizeInPixels(w, pw, ph);
}
/* Two hubs: the next message in a player's line (u32 length, bytes); 0 = none. */
static int hub2_in_pop(uint8_t *in, int *in_n, uint8_t *out, int cap) {
    if (*in_n < 4) return 0;
    uint32_t l;
    memcpy(&l, in, 4);
    const int n = (int)l;
    if (n <= 0 || 4 + n > *in_n) { *in_n = 0; return 0; }
    const int take = n <= cap ? n : 0;
    if (take) memcpy(out, in + 4, (size_t)n);
    memmove(in, in + 4 + n, (size_t)(*in_n - 4 - n));
    *in_n -= 4 + n;
    return take;
}
/* Split screen stacked, player 1 on top and player 2 below: picked under
 * MULTIPLAYER > SCREENS (ONE, STACKED), or any window taller than wide (a
 * tablet held upright, a portrait monitor). */
static int split_stacked(int ww, int wh) {
    return (g_split_out.stack && !g_split_out.screen_pick) || wh > ww;
}
/* Each player's pane: half the window's width, 4:3 or wider, centred.
 * Stacked: half its height, 4:3 at most as wide, the two panes meeting in
 * the middle (the spare room above and below, or at the sides). */
static void hub2_pane_rect(int side, int ww, int wh, int out[4]) {
    if (split_stacked(ww, wh)) {
        const int half = wh / 2;
        int h = ww * 3 / 4;
        if (h > half) h = half;
        int w = h * 4 / 3;
        if (w > ww) w = ww;
        out[0] = (ww - w) / 2; out[1] = side ? half : half - h; out[2] = w; out[3] = h;
        return;
    }
    const int w = ww / 2;
    int h = w * 3 / 4;
    if (h > wh) h = wh;
    out[0] = side * w; out[1] = (wh - h) / 2; out[2] = w; out[3] = h;
}
#define SDL_GetWindowSizeInPixels(w_, pw_, ph_) window_size((w_), (pw_), (ph_))
static garage_action script_action(void) {
    static const char *script;
    static int script_read;
    static Uint64 wait_until;
    if (!script_read) { script = SDL_getenv("ACR_KEYS"); script_read = 1; }
    if (!script || !*script || SDL_GetTicks() < wait_until) return GA_NONE;
    garage_action a = GA_NONE;
    static const char *const k_names[] = { "", "up", "down", "left", "right", "ok", "back", "lb", "rb", "info", "extra", "start" };
    if (g_script_only >= 0 && SDL_strncmp(script, "wait", 4) && (*script == '2') != g_script_only)
        return GA_NONE;   /* the other player's: on their frame */
    g_script_who = 0;
    if (*script == '2') { g_script_who = 1; ++script; }   /* "2ok": player 2's (split screen) */
    if (!SDL_strncmp(script, "wait", 4)) wait_until = SDL_GetTicks() + 500;
    else
        for (int k = 1; k < 12; ++k)
            if (!SDL_strncmp(script, k_names[k], SDL_strlen(k_names[k]))) { a = (garage_action)k; break; }
    script = SDL_strchr(script, ',');
    if (script) ++script;
    return a;
}

/* Opens the network link to host (join == NULL) or join a match with this
 * player's build. NULL with the reason in err. */
/* Desync report (2026-11-30): both PCs send what each part of the match
 * hashes to (acr_gen1_match_hash_sections) at the start of an online VS
 * match and for the first step found different, then name the parts that
 * differ on screen and in the log ("DIFFERENT: P2 AC STATS"). Only the
 * hashes travel, never game data. Menu message 'D': u32 step, then the
 * section hashes. */
typedef struct net_sect_report {
    int on;                                           /* an online VS match is running */
    uint32_t mine_at[2], theirs_at[2];                /* [0]: the start, [1]: the first different step (+1, 0 = none) */
    uint32_t mine[2][ACR_GEN1_HASH_SECTIONS], theirs[2][ACR_GEN1_HASH_SECTIONS];
    int compared[2];
    char text[2][120];                                /* what differs, for the screen */
} net_sect_report;
static net_sect_report g_sect;

static void net_sect_send(net_link *l, int slot, uint32_t step, const acr_gen1_match *m) {
    uint8_t b[2 + 4 + 4 * ACR_GEN1_HASH_SECTIONS];
    acr_gen1_match_hash_sections(m, g_sect.mine[slot]);
    g_sect.mine_at[slot] = step + 1;
    int n = 0;
    b[n++] = 'D'; b[n++] = (uint8_t)slot;
    for (int i = 0; i < 4; ++i) b[n++] = (uint8_t)(step >> (i * 8));
    for (int k = 0; k < ACR_GEN1_HASH_SECTIONS; ++k)
        for (int i = 0; i < 4; ++i) b[n++] = (uint8_t)(g_sect.mine[slot][k] >> (i * 8));
    if (!net_link_msg_send(l, b, n)) SDL_Log("netplay: desync report not sent (queue full)");
}

static void net_sect_compare(int slot) {
    if (g_sect.compared[slot] || !g_sect.mine_at[slot] || g_sect.mine_at[slot] != g_sect.theirs_at[slot]) return;
    g_sect.compared[slot] = 1;
    char *t = g_sect.text[slot];
    t[0] = 0;
    int shown = 0, total = 0;
    char all[600] = "";
    for (int k = 0; k < ACR_GEN1_HASH_SECTIONS; ++k) {
        if (g_sect.mine[slot][k] == g_sect.theirs[slot][k]) continue;
        char nm[32];
        acr_gen1_match_section_name(k, nm, sizeof nm);
        SDL_strlcat(all, total ? ", " : "", sizeof all);
        SDL_strlcat(all, nm, sizeof all);
        ++total;
        if (shown < 3) {
            SDL_strlcat(t, shown ? ", " : (slot ? "DIFFERENT: " : "AT START: "), 120);
            SDL_strlcat(t, nm, 120);
            ++shown;
        }
    }
    if (total > shown) { char more[16]; SDL_snprintf(more, sizeof more, " +%d", total - shown); SDL_strlcat(t, more, 120); }
    if (!total) SDL_strlcpy(t, slot ? "SAME HERE: DIFFERENT BETWEEN CHECKS" : "AT START: SAME", 120);
    SDL_Log("netplay: desync report, %s step %u: %s", slot ? "first different" : "start", g_sect.mine_at[slot] - 1,
            total ? all : "every part the same");
}

/* Online co-op from the hub (multiplayer step 3): the picker's fight, sent
 * whole as an 'F' menu message before its invite (both PCs run the same
 * build of the game: the build check). Arena: the players against two
 * copies of the picker's opponent; a mission: as split screen co-op. */
typedef struct hub_coop_setup {
    uint8_t kind;                        /* ACR_INVITE_ARENA / ACR_INVITE_MISSION */
    rogue_fight f;                       /* the picker's fight info: [1] the opponent */
    int32_t round_ms;                    /* the time limit (0 none) */
    int32_t arena, foe;                  /* the arena and the foe's id on the picker's ladder (-1: Community) */
    int32_t paid;                        /* an Arena fight that pays the picker (not their rematch): the partner's credits */
    int32_t variant;                     /* a mission's variant (1..3) */
    char mission[ACR_GEN1_MISSION_ID];   /* a mission's id */
} hub_coop_setup;

/* The partner left a hub-linked fight but kept the link ('Q' menu message,
 * multiplayer step 3): this side ends the fight and goes back to its hub. */
static int g_partner_quit_fight;

static void net_sect_read(net_link *l) {
    uint8_t b[2 + 4 + 4 * ACR_GEN1_HASH_SECTIONS + 16];
    int len;
    while ((len = net_link_msg_recv(l, b, sizeof b)) > 0) {
        if (len == 1 && b[0] == 'Q') { g_partner_quit_fight = 1; continue; }
        if (len != 2 + 4 + 4 * ACR_GEN1_HASH_SECTIONS || b[0] != 'D' || b[1] > 1) continue;
        const int slot = b[1];
        uint32_t step = 0;
        for (int i = 0; i < 4; ++i) step |= (uint32_t)b[2 + i] << (i * 8);
        for (int k = 0; k < ACR_GEN1_HASH_SECTIONS; ++k) {
            uint32_t v = 0;
            for (int i = 0; i < 4; ++i) v |= (uint32_t)b[6 + k * 4 + i] << (i * 8);
            g_sect.theirs[slot][k] = v;
        }
        g_sect.theirs_at[slot] = step + 1;
        net_sect_compare(slot);
    }
}

/* What the open link hosts (for its OPEN LOBBIES listing, net_lobby.h). */
static int g_open_mode, g_open_stage;
/* QUICK MATCH (quick_match.h): the kind of the online quick match under way
 * (QUICK_VS / QUICK_COOP; 0 none). Its link starts the match straight away
 * (no hubs). g_quick_go: start the AI fill-in fight next frame (the kind);
 * g_quick_fight: the AI fight on now (g_rogue_fight 7), g_quick_opts1 its
 * fighter 1's option parts. */
static int g_quick_net, g_quick_go, g_quick_fight;
static uint16_t g_quick_opts1;

/* NETWORK > HOST > SHOW ON LAN off (net_menu.host_lan). */
static int g_net_lan_hidden;
/* NETWORK > HOST > PUBLIC ONLINE LIST (net_menu.host_list). */
static int g_net_host_listed = 1;
static net_link *net_open(const char *dir, const char *join, int online, int stage, int delay, int coop_ai, int ai_preset,
                          const int parts[SLOT_COUNT], char *err, int err_size) {
    if (stage > 0 && !net_stage_check(dir, stage)) stage = 0;   /* not in this import: the open floor */
    g_open_mode = coop_ai;
    g_open_stage = stage;
    net_setup ns;
    SDL_zero(ns);
    ns.host = join == NULL;
    ns.port = g_net_port;
    ns.join = join;
    ns.import_dir = dir;
    for (int i = 0; i < SLOT_COUNT; ++i) ns.parts[i] = parts[i];
    ns.parts[SLOT_COUNT] = g_part_args ? 0 : g_hangar.options;   /* the option parts (SP-MODERN) */
    ns.ac_name = g_hangar.ac_name;
    memcpy(ns.paint, g_hangar.paint, sizeof ns.paint);
    ns.build = update_build_number();
    ns.stage = stage;
    ns.delay = delay < 0 ? 0 : delay > ACR_RB_MAX_DELAY ? ACR_RB_MAX_DELAY : delay;
    ns.rogue = coop_ai == NET_MODE_ROGUE;          /* Rogue Arena co-op: the host's run */
    ns.coop_ai = ns.rogue ? 0 : coop_ai;
    ns.pilot_name = g_hangar.pilot_name;
    ns.ai_preset = ai_preset > 0 && ai_preset < ACR_GEN1_AI_PRESETS ? ai_preset : ACR_GEN1_AI_BALANCED;
    ns.lag_ms = g_net_lag;
    ns.jitter_ms = g_net_jitter;
    ns.loss_pct = g_net_loss;
    ns.online = online;
    ns.guest_port = g_net_guest_port;
    ns.lan_hidden = g_net_lan_hidden;
    ns.intro = g_settings.fight_intro && !SDL_getenv("ACR_NO_INTRO");   /* GRAPHICS > FIGHT INTRO: the host's counts */
    g_net_host = ns.host;
    return net_link_open(&ns, err, err_size);
}

/* A big match's co-op Arena (2026-12-15): its id is "A<arena>.<rank>" (not a
 * mission id: those start with C). 1 = `id` is one; with `out`, 1 only when
 * this import has that opponent (then out's fighter 1 and *options are it). */
static int party_arena_foe(const char *id, rogue_fight *out, uint16_t *options) {
    if (!id || id[0] != 'A' || id[1] < '0' || id[1] > '9') return 0;
    if (!out) return 1;
    char *q_ = NULL;
    const long a_ = SDL_strtol(id + 1, &q_, 10);
    if (!q_ || *q_ != '.') return 0;
    const long r_ = SDL_strtol(q_ + 1, NULL, 10);
    uint16_t o_ = 0;
    if (!arena_coop_foe((int)a_, (int)r_, out, &o_)) return 0;
    if (options) *options = o_;
    return 1;
}

/* Our emblem, packed once each time it changes (emblem_wire_of). */
static uint8_t g_my_emblem_wire[ACR_EMBLEM_WIRE_MAX];
static int g_my_emblem_len;
static void my_emblem_wire(void) {
    static char packed[EMBLEM_ID_MAX] = "\x01";   /* (nothing packed yet) */
    if (!strcmp(packed, g_hangar.emblem)) return;
    SDL_strlcpy(packed, g_hangar.emblem, sizeof packed);
    g_my_emblem_len = g_hangar.emblem[0] ? emblem_wire_of(g_hangar.emblem, g_my_emblem_wire, (int)sizeof g_my_emblem_wire) : 0;
}

/* The players' emblems online, each frame (2026-12-15): ours goes over the
 * open link (again when it changes: net_link_set_emblem only sends a
 * different one); the other players' (their link's, or a big match's
 * seats') go on their ACs, unless GRAPHICS > PLAYERS' EMBLEMS is HIDE. */
static void net_emblems_tick(net_link *net, net_party *party, int local) {
    static struct { const void *owner, *data; int len, gen; uint32_t tex; } seen[ACR_GEN1_MAX_FIGHTERS];
    g_net_emblem_on = 0;
    if (!net && !party) return;
    my_emblem_wire();
    if (net) net_link_set_emblem(net, g_my_emblem_wire, g_my_emblem_len);
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) {
        const uint8_t *d = NULL;
        int n = 0, gen = 0;
        const void *owner = NULL;
        if (k == local) continue;
        if (g_party && party && k < net_party_players(party)) { n = net_party_emblem(party, k, &d); owner = party; }
        else if (!g_party && net && k == 1 - local) { n = net_link_peer_emblem(net, &d, &gen); owner = net; }
        else continue;
        if (!g_net) continue;
        if (seen[k].owner != owner || seen[k].data != d || seen[k].len != n || seen[k].gen != gen) {
            seen[k].owner = owner; seen[k].data = d; seen[k].len = n; seen[k].gen = gen;
            seen[k].tex = n > 0 ? emblem_wire_texture(d, n) : 0;
            if (n > 0) SDL_Log("netplay: player %d's emblem came (%d bytes)%s", k + 1, n, seen[k].tex ? "" : ", but it isn't a picture");
        }
        g_net_emblem[k] = g_settings.player_emblems ? seen[k].tex : 0;
        g_net_emblem_on |= 1u << k;
    }
}

/* A big match's link (net_party.h): host (join NULL) or join. */
static net_party *party_open(const char *dir, const char *join, int stage, const int parts[SLOT_COUNT], char *err, int err_size) {
    if (stage > 0 && !net_stage_check(dir, stage)) stage = 0;   /* not in this import: the open floor */
    net_party_setup ps;
    SDL_zero(ps);
    ps.host = join == NULL;
    ps.port = g_party_port;
    ps.join = join;
    ps.guest_port = g_net_guest_port;
    ps.import_dir = dir;
    ps.build = update_build_number();
    for (int i = 0; i < SLOT_COUNT; ++i) ps.parts[i] = parts[i];
    ps.parts[SLOT_COUNT] = g_part_args ? 0 : g_hangar.options;
    ps.ac_name = g_hangar.ac_name;
    ps.pilot_name = g_hangar.pilot_name;
    memcpy(ps.paint, g_hangar.paint, sizeof ps.paint);
    my_emblem_wire();   /* our emblem goes round the lobby (net_party.h) */
    ps.emblem = g_my_emblem_wire;
    ps.emblem_len = g_my_emblem_len;
    ps.mission = g_party_mission;
    ps.intro = intro_wanted();   /* the team intro (a versus match; the host's setting counts) */
    ps.versus = g_party_vs;
    if (ps.host && !g_party_vs && g_party_mission[0]) wingmen_favourites(NET_PARTY_WINGS, ps.wing);   /* the host's own AI wingmen */
    if (ps.host && party_arena_foe(g_party_mission, NULL, NULL)) {   /* co-op Arena: the stage picked, 2-4 players */
        rogue_fight f_;
        if (!party_arena_foe(g_party_mission, &f_, NULL)) {
            SDL_snprintf(err, (size_t)err_size, "NO ARENA OPPONENT %s IN THIS IMPORT.", g_party_mission);
            return NULL;
        }
        g_party_vs = 0;
        if (g_party_acs > NET_MENU_COOP_MAX) g_party_acs = NET_MENU_COOP_MAX;
    } else if (ps.host && g_party_mission[0]) {   /* a mission: its own map; at most 4 players (8 versus), no AI fill */
        if (missions_launch_variant(g_party_mission, 1) && missions_fight_info()) stage = missions_fight_info()->stage;
        else { SDL_snprintf(err, (size_t)err_size, "MISSION %s CAN'T BE FLOWN HERE.", g_party_mission); return NULL; }
        int32_t b_[4];
        if (g_party_vs && !missions_side_b_at(b_)) {
            SDL_snprintf(err, (size_t)err_size, "MISSION %s HAS NO SECOND SIDE (SIDE_B_AT).", g_party_mission);
            return NULL;
        }
        const int max_ = g_party_vs ? NET_MENU_VS_MAX : NET_MENU_COOP_MAX;
        if (g_party_acs > max_) g_party_acs = max_;
    }
    ps.stage = stage;
    ps.fighters = g_party_acs;
    ps.teams = g_big_teams ? g_big_teams : 2;
    ps.lag_ms = g_net_lag;
    ps.loss_pct = g_net_loss;
    g_net_host = ps.host;
    return net_party_open(&ps, err, err_size);
}

/* ---- Saved replays (replay_file.h, replay_list.h, docs/REPLAYS.md) ---- */
#define MODE_REPLAYS    36   /* DATA > REPLAYS: the saved replays (replay_list.c) */
/* Every screen needs its own number. On 2026-12-17 two merges both took 35
 * and the title screen drew PILOT CAREER (docs/CHANGELOG.md). Add new
 * screens to this check. */
_Static_assert(MODE_CAREER != MODE_TITLE && MODE_CAREER != MODE_REPLAYS && MODE_TITLE != MODE_REPLAYS &&
               MODE_GEN2_GARAGE != MODE_CAREER && MODE_SAVES != MODE_TWO_GAP,
               "two screens share a MODE_ number");
static replay_list g_rlist;
static int g_replay_go;          /* DATA > REPLAYS > WATCH: watch g_rlist.path */
static int g_replay_watching;    /* the fight on screen is a replay file's (leaves to DATA > REPLAYS) */
static demo_ac *g_rl_ac;         /* (main's ac_data, for putting pointers back) */
static int g_rl_stage_on, g_rl_moving;
static acr_gen1_stage *g_rl_stage;
/* A mission's replay: the mission as this PC sets it up (its units joined
 * into this battle, the same way and order as when it was flown), whose
 * pointers the file's battle gets back; g_replay_units draws its units. */
static acr_gen1_battle *g_rl_units;
static int g_replay_units;
static int g_replay_units_start;   /* units the mission set up, and those units as set up (a saved mission replay's template) */
static acr_gen1_unit *g_replay_unit0;
/* fr_link_fn: this PC's pointers into a battle read from a file. A mission
 * pointer the file has (fr_sanitize keeps "was set") comes from g_rl_units. */
static void replay_link(acr_gen1_battle *b) {
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) b->f[k].def = g_rl_ac ? &g_rl_ac[k].def : NULL;
    b->stage = g_rl_stage_on ? g_rl_stage : NULL;
    b->moving = g_rl_stage_on && g_rl_moving ? g_rl_stage : NULL;
    const acr_gen1_battle *m = g_replay_units ? g_rl_units : NULL;
    b->eac = m && b->eac ? m->eac : NULL;
    b->eac_w = m && b->eac_w ? m->eac_w : NULL;
    b->mission.spec = m && b->mission.spec ? m->mission.spec : NULL;
    b->mission.sections = m && b->mission.sections ? m->mission.sections : NULL;
    for (int u = 0; u < ACR_GEN1_MAX_UNITS; ++u) {
        acr_gen1_unit *un = &b->unit[u];
        un->motion = m && un->motion ? m->unit[u].motion : NULL;   /* (a unit's animations: set as it joined) */
        un->eac = m && un->eac ? acr_gen1_eac_find(b->eac, b->eacs, un->type) : NULL;
    }
}
/* Fighter k's paint as drawn (online paint, the garage's, a menu fight's, the defaults). */
static void replay_paint_of(int k, uint8_t out[4][4][3]) {
    if (g_net_paint_on[k]) memcpy(out, g_net_paint[k], sizeof g_net_paint[k]);
    else if (k == g_hangar_fighter && !g_paint_on[k] && !g_part_args) memcpy(out, g_hangar.paint, sizeof g_hangar.paint);
    else acr_gen1_paint_fill(out, g_paint_on[k] ? (const uint8_t (*)[3])g_paint[k]
                                  : k >= 2 ? k_colours_ai : k ? k_colours_p2 : (const uint8_t (*)[3])g_paint_default);
}
/* The replay viewer's START / F5: the fight kept as a file. `live` is the
 * fight itself (the viewer shows the replay's battle meanwhile). */
static int replay_save(const acr_gen1_battle *live, int *const pp[], const demo_ac ac[], const char *dir,
                       int follow, int result, char *msg, size_t msz) {
    if (fr_from_file()) { SDL_strlcpy(msg, "THIS REPLAY IS ALREADY SAVED.", msz); return 0; }
    /* mission units: from the map's own set-up (demo_units_join), not borrowed from another map */
    const int with_units = live->units > 0 || live->mission.spec || live->eac;
    if (with_units && (g_mission_units.objects || !g_stage_on || !acr_gen1_mission_map_ok(g_stage_id))) {
        SDL_strlcpy(msg, "THIS MISSION'S REPLAY CAN'T BE SAVED YET.", msz);
        return 0;
    }
    if (g_g2p[0].on || g_g2p[1].on || g_gen2_link_live || g_gen2_arena) { SDL_strlcpy(msg, "GEN 2 FIGHTS CAN'T BE SAVED YET.", msz); return 0; }
    const int n = acr_gen1_battle_fighters(live);
    if (n < 1 || n > RF_MAX_FIGHTERS || fr_steps() <= 0) { SDL_strlcpy(msg, "NOTHING TO SAVE.", msz); return 0; }
    demo_ac *fresh = malloc((size_t)n * sizeof *fresh);
    acr_gen1_battle *tmpl = malloc(sizeof *tmpl);
    static rf_info info;
    int ok = fresh && tmpl;
    const demo_ac *ptr[RF_MAX_FIGHTERS];
    const acr_gen1_ac_def *defs[RF_MAX_FIGHTERS], *base[RF_MAX_FIGHTERS];
    char e_[256];
    for (int k = 0; ok && k < n; ++k) {
        ok = demo_load(dir, pp[k], &fresh[k], e_, sizeof e_);
        ptr[k] = &fresh[k];
        defs[k] = &ac[k].def;
        base[k] = &fresh[k].def;
    }
    uint8_t *stream = NULL;
    size_t sn = 0;
    uint32_t units_check = 0;
    if (ok) {
        rf_template(tmpl, n, ptr);
        if (with_units) rf_template_units(tmpl, g_replay_unit0, g_replay_unit0 ? g_replay_units_start : 0);
        units_check = rf_units_check(tmpl);
        sn = fr_export(tmpl, &stream);
        ok = sn > 0;
    }
    char path[1400] = "";
    if (ok) {
        SDL_zero(info);
        info.version = RF_VERSION;
        const char *kind = g_intro_mode && g_intro_mode[0] ? g_intro_mode
                         : g_rogue_fight == 2 ? "ARENA MATCH" : g_rogue_fight == 1 || g_rogue_fight == 4 ? "ROGUE ARENA"
                         : g_rogue_fight == 5 ? "SPAR" : "VERSUS";
        SDL_strlcpy(info.kind, kind, sizeof info.kind);
        for (int k = 0; k < n; ++k) {
            rf_fighter *f = &info.f[k];
            const char *nm = g_intro_ac[k][0] ? g_intro_ac[k] : k == g_hangar_fighter ? g_hangar.ac_name : "";
            SDL_strlcpy(f->name, nm, sizeof f->name);
            SDL_strlcpy(f->pilot, g_intro_pilot[k][0] ? g_intro_pilot[k] : k == g_hangar_fighter ? g_hangar.pilot_name : "", sizeof f->pilot);
            for (char *c = f->name; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
            for (char *c = f->pilot; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
            if (!f->name[0]) SDL_snprintf(f->name, sizeof f->name, "AC %d", k + 1);
            memcpy(f->parts, pp[k], sizeof f->parts);
            f->on_stage = ac[k].def.stage != NULL;
            replay_paint_of(k, f->paint);
            f->painted = 1;
        }
        if (n > 2) SDL_snprintf(info.title, sizeof info.title, "%s: %s +%d", info.kind, info.f[0].name, n - 1);
        else SDL_snprintf(info.title, sizeof info.title, "%s: %s VS %s", info.kind, info.f[0].name, n > 1 ? info.f[1].name : "");
        for (char *c = info.title; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
        SDL_Time t = 0;
        SDL_DateTime dt;
        SDL_zero(dt);
        SDL_GetCurrentTime(&t);
        SDL_TimeToDateTime(t, &dt, true);
        SDL_snprintf(info.when, sizeof info.when, "%04d-%02d-%02d %02d:%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute);
        info.stage = live->stage && g_stage_on ? g_stage_id : 0;
        info.mirror = g_stage_on ? g_stage.mirror : demo_stage_mirror;
        info.moving = live->moving != NULL;
        info.fighters = n;
        info.follow = follow;
        info.steps = fr_steps() - fr_first();
        info.step_ms = live->step_ms ? live->step_ms : 16;
        info.result = result;
        info.units_map = -1;
        if (with_units) {   /* version 2: the mission (docs/REPLAYS.md "Mission replays") */
            info.units_map = g_stage_id;
            info.units = g_replay_units_start;
            info.units_check = units_check;
            if (g_rogue_fight == 3) {
                SDL_strlcpy(info.mission, missions_fly_id(), sizeof info.mission);
                info.variant = missions_variant();
                SDL_strlcpy(info.kind, "MISSION", sizeof info.kind);
                char nm_[48];
                SDL_strlcpy(nm_, missions_fly_name() ? missions_fly_name() : "", sizeof nm_);
                SDL_snprintf(info.title, sizeof info.title, "%s %s: %s", info.kind, info.mission, nm_);
                for (char *c = info.title; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
            }
        }
        char rdir[1200], word[64];
        replay_list_dir(rdir, sizeof rdir);
        rf_file_word(info.title, word, sizeof word);
        SDL_PathInfo pi;
        for (int k = 1; k < 50; ++k) {
            SDL_snprintf(path, sizeof path, k > 1 ? "%sACR-%04d%02d%02d-%02d%02d%02d-%s-%d.acrreplay" : "%sACR-%04d%02d%02d-%02d%02d%02d-%s.acrreplay",
                         rdir, dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second, word, k);
            if (!SDL_GetPathInfo(path, &pi)) break;
        }
        ok = rf_write(path, &info, defs, base, stream, sn);
    }
    SDL_Log("replays: %s %s (%u KB of steps, %d checks differed while writing)", ok ? "saved" : "couldn't save", path[0] ? path : "(nothing)",
            (unsigned)(sn / 1024), fr_export_mismatches());
    SDL_strlcpy(msg, ok ? "REPLAY SAVED: DATA > REPLAYS." : "THE REPLAY COULD NOT BE SAVED.", msz);
    free(stream);
    free(fresh);
    free(tmpl);
    return ok;
}

int main(int argc, char **argv) {
    fighters_arrays_init();
    void *block = malloc(ACR_POOLS_TOTAL_BYTES);
    acr_pools pools;
    if (!block || !acr_pools_init(&pools, block, ACR_POOLS_TOTAL_BYTES)) return 1;
    /* The updater's self-test: no window, before anything else (update.h). */
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--update-selftest")) {   /* and the relay's requests (net_relay.h) */
            const char *report = i + 1 < argc ? argv[i + 1] : NULL;
            const int up = update_selftest(report);
            char line[256];
            const int rl = relay_selftest(line, sizeof line);
            SDL_Log("%s", line);
            SDL_IOStream *f = report ? SDL_IOFromFile(report, "a") : NULL;
            if (f) { SDL_WriteIO(f, line, SDL_strlen(line)); SDL_CloseIO(f); }
            return up ? up : rl;
        }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;

    char default_dir[1024];
#ifdef SDL_PLATFORM_ANDROID
    /* Android: the import lives in the app's own storage, with the saves. */
    char *pref_dir = acr_pref_path();
    SDL_snprintf(default_dir, sizeof default_dir, "%simport", pref_dir ? pref_dir : "");
    SDL_free(pref_dir);
#else
    SDL_snprintf(default_dir, sizeof default_dir, "%simport", SDL_GetBasePath() ? SDL_GetBasePath() : "");
#endif
    const char *dir = default_dir;
    int parts[SLOT_COUNT];
    parse_args(argc, argv, &dir, parts);

    /* OpenGL 2.1 at the screen's own resolution, 4x anti-aliasing when the
     * driver offers it (the GLES build: OpenGL ES 3.0, else 2.0). */
#ifdef ACR_GLES
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
#endif
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
#ifdef SDL_PLATFORM_ANDROID
    SDL_WindowFlags wflags = SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#else
    SDL_WindowFlags wflags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif
    /* SETTINGS > VIDEO picks the window's size and fullscreen; ACR_WINDOW=WxH
     * wins over it (screenshots at other shapes). */
    settings_load();
    /* ANTI-ALIASING (2026-12-07): off asks for no multisampling at all; it
     * is chosen with the window, so a change applies from the next start */
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, g_settings.antialias ? 1 : 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, g_settings.antialias ? 4 : 0);
    acr_gen1_ai_set_options(ACR_GEN1_BRAIN_ORIGINAL, ACR_GEN1_STYLE_NATIVE);
    int win_w = 1280, win_h = 720;
    settings_window_size(g_settings.window, &win_w, &win_h);
    if (!g_hud_frame_arg) g_hud_frame = g_settings.hud_wide ? BATTLE_HUD_FRAME_WIDE : BATTLE_HUD_FRAME_43;
    g_smooth_anim = g_settings.smooth_anim;
    demo_stage_mirror = g_settings.world_mirror;
    hud_look_set_color(g_settings.hud_color);
    acr_hud_set_vision(g_settings.color_vision);          /* ACCESSIBILITY (docs/ACCESSIBILITY.md) */
    acr_hud_set_text_style(g_settings.text_style);
    const int window_env = SDL_getenv("ACR_WINDOW") != NULL;
    if (g_ranker) { win_w = 640; win_h = 480; }   /* the ACR Ranker: a small window of its own */
    if (window_env && SDL_sscanf(SDL_getenv("ACR_WINDOW"), "%dx%d", &win_w, &win_h) != 2) { win_w = 1280; win_h = 720; }
    /* The ACR Ranker's fight processes (docs/RANKINGS.md) run without showing a window. */
    if (SDL_getenv("ACR_HIDDEN")) wflags |= SDL_WINDOW_HIDDEN;
    SDL_Window *window = SDL_CreateWindow("Armored-CoreR test build", win_w, win_h, wflags);
    SDL_GLContext gl = window ? SDL_GL_CreateContext(window) : NULL;
    if (!gl) {
        if (window) SDL_DestroyWindow(window);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
        window = SDL_CreateWindow("Armored-CoreR test build", win_w, win_h, wflags);
        gl = window ? SDL_GL_CreateContext(window) : NULL;
    }
#ifdef ACR_GLES
    if (!gl) {
        if (window) SDL_DestroyWindow(window);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        window = SDL_CreateWindow("Armored-CoreR test build", win_w, win_h, wflags);
        gl = window ? SDL_GL_CreateContext(window) : NULL;
    }
#endif
    if (!gl || !acr_render_init(gl_proc)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Armored-CoreR",
#ifdef ACR_GLES
                                 "This device's graphics driver does not offer OpenGL ES 2.0.", window);
#else
                                 "This computer's graphics driver does not offer OpenGL 2.1.", window);
#endif
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    acr_render_set_scale(settings_render_height(g_settings.render_scale));   /* 3D RESOLUTION */
    if (g_settings.fullscreen && !window_env && !g_ranker && !g_rank) SDL_SetWindowFullscreen(window, true);
    acr_light_default(&g_light);
    SDL_Gamepad *pad = open_first_gamepad();

    /* A disc given on the command line (or dropped on the program) is
     * imported next to the program first. */
    static demo_ac ac_data[ACR_GEN1_MAX_FIGHTERS];   /* each AC's build; large, so off the stack */
    static int parts_ai[ACR_GEN1_MAX_FIGHTERS - 2][SLOT_COUNT];   /* the computer ACs' builds (fighters 2 and up; 2, 3 until 2026-12-12) */
    int parts2[SLOT_COUNT];
    char err[1024] = "";
    if (is_disc(dir)) {
        const char *disc = dir;
        dir = default_dir;
        import_disc(window, disc, dir, err, sizeof err);
    }
    /* No usable import yet: ask for the disc, which can be dropped on the window. */
    int loaded = err[0] ? 0 : demo_load(dir, parts, &ac_data[0], err, sizeof err);
    while (!loaded) {
        char text[1600];
        SDL_snprintf(text, sizeof text,
                     "ARMORED-CORER TEST BUILD\n\n"
#ifdef SDL_PLATFORM_ANDROID
                     "PRESS A (OR TAP THE SCREEN) TO CHOOSE YOUR\n"
                     "MASTER OF ARENA DISC IMAGE (THE .BIN FILE).\n"
                     "IT IS IMPORTED INTO THE APP (ABOUT 1 GB).\n\n"
                     "BACK: QUIT\n\n%s", err);
#else
                     "DROP YOUR MASTER OF ARENA DISC (.CUE OR .BIN)\n"
                     "ON THIS WINDOW TO IMPORT IT,\n"
                     "OR PRESS A / ENTER TO CHOOSE IT.\n\n"
                     "ESC / BACK: QUIT\n\n%s", err);
#endif
        show_message(window, text);
        SDL_Event e;
        if (!SDL_WaitEvent(&e)) continue;
        /* the system's file picker: A, Enter or a tap opens it */
        if (e.type == SDL_EVENT_GAMEPAD_ADDED && !pad) pad = SDL_OpenGamepad(e.gdevice.which);
        if ((e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) ||
            (e.type == SDL_EVENT_KEY_DOWN && (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_SPACE)) ||
            e.type == SDL_EVENT_FINGER_UP || (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.which != SDL_TOUCH_MOUSEID)) {
            disc_pick_open(window);
            continue;
        }
        char picked[2048];
        const int pick = disc_pick_poll(picked, sizeof picked);
        if (pick == 1) {
            disc_pick_file keep;
            char local[1200];
            err[0] = 0;
            if (disc_pick_local(picked, &keep, local, sizeof local, err, sizeof err)) {
                dir = default_dir;
                const int kind = import_disc(window, local, dir, err, sizeof err);
                if (kind == 2) SDL_snprintf(err, sizeof err, "PROJECT PHANTASMA IMPORTED (THE ARENA).\nNOW YOUR MASTER OF ARENA DISC, PLEASE.");
                else if (kind == 3) SDL_snprintf(err, sizeof err, "ARMORED CORE (AC1) IMPORTED (ITS RAVEN RANKING).\nNOW YOUR MASTER OF ARENA DISC, PLEASE.");
                else if (kind) { loaded = demo_load(dir, parts, &ac_data[0], err, sizeof err); g_moa_just_imported = loaded; }
                disc_pick_close(&keep);
            }
            continue;
        }
        if (e.type == SDL_EVENT_QUIT ||
            (e.type == SDL_EVENT_KEY_DOWN && (e.key.scancode == SDL_SCANCODE_ESCAPE || e.key.scancode == SDL_SCANCODE_AC_BACK)) ||
            (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK)) {
            SDL_Quit();
            return 0;
        }
        if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) {
            if (!is_disc(e.drop.data)) {
                SDL_snprintf(err, sizeof err, "That is not a .cue, .bin or .iso file.");
                continue;
            }
            dir = default_dir;
            err[0] = 0;
            const int kind = import_disc(window, e.drop.data, dir, err, sizeof err);
            if (kind == 2) SDL_snprintf(err, sizeof err, "PROJECT PHANTASMA IMPORTED (THE ARENA).\nNOW YOUR MASTER OF ARENA DISC, PLEASE.");
            else if (kind == 3) SDL_snprintf(err, sizeof err, "ARMORED CORE (AC1) IMPORTED (ITS RAVEN RANKING).\nNOW YOUR MASTER OF ARENA DISC, PLEASE.");
            else if (kind) { loaded = demo_load(dir, parts, &ac_data[0], err, sizeof err); g_moa_just_imported = loaded; }
        }
    }
    /* Just imported Master of Arena: Project Phantasma's disc is asked for
     * next (its arena is the main Arena); it can be skipped and added later
     * from the ARENA screen. */
    while (g_moa_just_imported && !phantasma_imported(dir)) {
        char text[1200];
        SDL_snprintf(text, sizeof text,
                     "MASTER OF ARENA IMPORTED.\n\n"
                     "NEXT, YOUR PROJECT PHANTASMA DISC (OPTIONAL):\n"
                     "ITS 49 + 1 ARENA IS THE MAIN ARENA.\n"
                     "MASTER OF ARENA'S LADDERS STAY AS EX ARENAS.\n\n"
#ifdef SDL_PLATFORM_ANDROID
                     "A (OR TAP): CHOOSE THE .BIN FILE    BACK: LATER\n\n%s", err);
#else
                     "DROP IT ON THIS WINDOW, OR A / ENTER TO CHOOSE IT.\n"
                     "ESC / B: LATER (ADD IT FROM THE ARENA SCREEN)\n\n%s", err);
#endif
        show_message(window, text);
        SDL_Event e;
        if (!SDL_WaitEvent(&e)) continue;
        if ((e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) ||
            (e.type == SDL_EVENT_KEY_DOWN && (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_SPACE)) ||
            e.type == SDL_EVENT_FINGER_UP || (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.which != SDL_TOUCH_MOUSEID)) {
            disc_pick_open(window);
            continue;
        }
        if (e.type == SDL_EVENT_QUIT ||
            (e.type == SDL_EVENT_KEY_DOWN && (e.key.scancode == SDL_SCANCODE_ESCAPE || e.key.scancode == SDL_SCANCODE_AC_BACK)) ||
            (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && (e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK || e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST)))
            break;
        char picked[2048], pp_path[1200] = "";
        disc_pick_file keep;
        int have_keep = 0;
        const int pick = disc_pick_poll(picked, sizeof picked);
        if (pick == 1) {
            err[0] = 0;
            if (disc_pick_local(picked, &keep, pp_path, sizeof pp_path, err, sizeof err)) have_keep = 1;
        } else if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) {
            SDL_strlcpy(pp_path, e.drop.data, sizeof pp_path);
        }
        if (pp_path[0]) {
            err[0] = 0;
            if (acr_disc_is_phantasma(pp_path) != 1) SDL_snprintf(err, sizeof err, "THAT IS NOT A PROJECT PHANTASMA DISC.");
            else if (import_disc(window, pp_path, dir, err, sizeof err) == 2) err[0] = 0;
        }
        if (have_keep) disc_pick_close(&keep);
    }
    /* The garage: the shop's catalogue from the import, and the save (or a
     * new game with the starting AC). */
    g_import_dir = dir;
    if (ACR_GEN2) gen2_garage_init(dir);   /* [Gen2] B2: the Gen 2 garage's shop and AC builder */
    if (ACR_GEN2) gen2_missions_init(dir);   /* [Gen2] AC2 MISSIONS' list */
    stage_preview_set_dir(dir);   /* the stage pickers' previews */
    vs_pick_set_dir(dir);
    emblem_init(dir);
    {
        const char *want = SDL_getenv("ACR_STAGE");
        if (want) g_stage_id = SDL_strcmp(want, "open") == 0 ? -1 : SDL_atoi(want);
        if (g_stage_id >= 0 && demo_stage_load(dir, g_stage_id, &g_stage)) g_stage_on = 1;
        g_test_stage = g_stage_on ? g_stage_id : -1;
    }
    demo_catalog(dir, &g_catalog, g_part_names);
    acr_gen1_catalog_add_own_parts(&g_catalog, g_part_names[ACR_GEN1_CAT_OPTION][ACR_GEN1_OPTION_MODERN_BIT]);
    if (k_test_kit)
        for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c)
            for (int i = 0; i < ACR_GEN1_PART_MAX; ++i) g_catalog.part[c][i].for_sale = 0;
    /* Arena prize parts are won, not bought (sold back, the shop stocks them). */
    for (int p = 0; p < ACR_GEN1_ARENA_PRIZES; ++p) {
        int pc, pi;
        if (acr_gen1_arena_prize_part(p, &pc, &pi)) g_catalog.part[pc][pi].for_sale = 0;
    }
    hangar_open(parts);
#if ACR_GEN1_MODERN_ENABLED
    /* SP-MODERN is there from the start, older saves included. */
    if (!g_hangar.owned[ACR_GEN1_CAT_OPTION][ACR_GEN1_OPTION_MODERN_BIT])
        g_hangar.owned[ACR_GEN1_CAT_OPTION][ACR_GEN1_OPTION_MODERN_BIT] = 1;
#else
    /* SP-MODERN shelved: a save that owns or fits it loses it (no refund: it was free). */
    g_hangar.owned[ACR_GEN1_CAT_OPTION][ACR_GEN1_OPTION_MODERN_BIT] = 0;
    g_hangar.options &= (uint16_t)~ACR_GEN1_OPTION_MODERN;
    g_hangar.stock[ACR_GEN1_CAT_OPTION][ACR_GEN1_OPTION_MODERN_BIT] = 0;
#endif
    g_options[0] = g_options[1] = g_part_args ? 0 : g_hangar.options;
    /* An update that needs more from the disc reads it here, on the first
     * start of the new build, by itself: the player sees a notice while it
     * works and gets a mail saying what was added (docs/UPDATES.md). */
    const int disc_refreshed = acr_import_refresh_notify(dir, refresh_notice, window);
    sfx_open(dir);                    /* the menus' clicks too */
    music_open(dir);                  /* the disc's songs, from the import (music.c) */
    ambience_open(dir);               /* the stage's own loop, e.g. Ocean Platform's water (ambience.c) */
    ambience_set_volume((float)g_settings.fx_volume / 10.0f);
    music_set_volume((float)g_settings.music_volume / 10.0f);
    menu_sound_polish();              /* the clicks' finish (rogue_sound.c) */
    mail_startup(update_build_number());   /* a new build: the update mail (no notice; MAIL glows) */
    ai_pilot_bind(aip_current_save, aip_slot_save, &g_catalog);
    ai_pilot_bind_player(aip_player_id, aip_player_changed);
    results_bind_player(aip_player_id, aip_player_changed);   /* mission results online (STANDINGS) */
    missions_bind_player(aip_player_id, aip_player_changed);  /* MISSION HUB ratings (docs/missions/SHARING.md) */
    challenges_bind_player(aip_player_id, aip_player_changed);   /* challenge leaderboards (docs/CHALLENGES.md) */
    ai_pilot_set_names(g_part_names, dir);   /* AI BUILD's and the report's part names, SPAR's stages */
    ac1wb_init(dir);                          /* the AC1 workbench: on only with its switch file (ac1_workbench.h) */
    ac1wb_bind(&g_hangar, &g_catalog);
    ac1wb_set_names(g_part_names);
    if (disc_refreshed) mail_disc_update(disc_refreshed);   /* what the disc gave this build */
    sfx_set_volume((float)g_settings.fx_volume / 10.0f, (float)g_settings.menu_volume / 10.0f);
    rogue_init(dir, &g_catalog, g_part_names);
    rogue_set_ac_drawer(rogue_draw_ac);
    rogue_set_part_drawer(rogue_draw_part);
    arena_init(dir, &g_hangar, &g_catalog, g_part_names);
    if (!g_settings.autosave) arena_from_save();   /* auto save off: the ranks as last saved */
    if (arena_late_prizes()) hangar_autosave();       /* Champion's SP-ABS_Re, owed by older builds */
    if (arena_season_check()) hangar_autosave();      /* arena seasons: a new month closes the last (docs/SEASONS.md) */
    arena_set_ac_drawer(rogue_draw_ac);
    arena_set_profile_drawer(arena_draw_profile_ac);
    arena_set_paint_drawer(arena_draw_profile_paint);
    mail_community_check(arena_mail_community());   /* once a day: new Community Arena builds, a thank-you mail */
    arena_comm_online(aip_player_id);               /* live rankings: a notice when the ranks moved, a fresh list in the background */
    missions_init(dir, &g_hangar, &g_catalog);
    if (missions_mail_check()) hangar_autosave();   /* Master of Arena's mail that is due (a new save: the first) */
    raven_news_init(g_hangar.pilot_name);            /* RAVEN NEWS: the hub's ticker, the day's digest, rivals (raven_news.h) */
    controls_load();
    controls_ui cui;
    controls_open(&cui);
    settings_ui sui;
    settings_open(&sui, 0);
    update_ui uui;
    save_loc_ui slui;
    SDL_zero(slui);
    mail_ui mui;
    SDL_zero(mui);
    career_ui crui;
    SDL_zero(crui);
    ai_pilot_ui aui;
    SDL_zero(aui);
    ac1wb_ui wbui;   /* the AC1 workbench (one hub only: refused in two hubs) */
    SDL_zero(wbui);
    gen2_garage_ui g2ui;   /* [Gen2] B2: the Gen 2 garage (one hub only, as the workbench) */
    SDL_zero(g2ui);
    gen2_missions_ui g2mui;   /* [Gen2] AC2 MISSIONS */
    SDL_zero(g2mui);
    memset(&uui, 0, sizeof uui);
    int mode = g_direct_test ? 1 : 0;   /* MODE_GARAGE, MODE_FIGHT, the network screens, MODE_ROGUE, MODE_CONTROLS */
    garage_ui gui;
    garage_init(&gui);
    static demo_part_specs specs;     /* the disc's type names and shop texts */
    demo_part_specs_load(dir, &specs);
    const garage_data gdata_main = { &g_hangar, &g_catalog, g_part_names, 0, &specs,
                                     (const uint8_t (*)[3])g_paint_default, &g_builds };
    garage_data gdata = gdata_main;
    if (!g_direct_test) {
        int fitted[SLOT_COUNT];
        hangar_parts(fitted);
        if (demo_load(dir, fitted, &ac_data[0], err, sizeof err)) memcpy(parts, fitted, sizeof fitted);
        else demo_load(dir, parts, &ac_data[0], err, sizeof err);
    }
    /* Netplay: the NETWORK screen (2), connecting (3) and why it failed (4);
     * --host / --join start at connecting. The match itself is built
     * once connected (see "the match starts" below). */
    static net_link *net = NULL;
    static net_match_info net_info;
    /* Multiplayer step 3 (docs/NETPLAY.md#partner-invites): after a NETWORK
     * connect each PC goes to its own hub and the link stays open; fights
     * start from a partner invite's LAUNCH (hub_launch: the next frame's
     * mode 3 builds the match from net_info, as a fresh connect did). */
    static int hub_linked = 0, hub_launch = 0;
    static acr_invite hub_inv;
    static uint32_t hub_seed_n = 0;
    static hub_coop_setup hub_mine, hub_theirs;      /* our offered fight / the partner's ('F') */
    static int hub_theirs_have = 0;
    /* Step 4: the VERSUS picker (stage, time limit, then the waiting box);
     * READY pressed on a pinned listing (arena / missions) this frame; the
     * versus time limit to use when the launched match starts (-1: none). */
    static vs_pick vpick;
    static vs_pick_result vpick_res = VP_NONE;
    static int hub_ready_req = 0;
    static int32_t hub_vs_round_ms = -1;
    static int hub_pbuild_have = 0;                  /* hub_pparts holds the partner's latest 'B' */
    static int hub_pparts[NET_PARTS];                /* the partner's build ('B', sent with an offer or a join) */
    static uint8_t hub_ppaint[NET_PAINT];
    static net_gen2 hub_pgen2;                       /* [Gen2] B5: the partner's Gen 2 AC (with their 'B') */
    static int hub_offered = 0;                      /* our arena / mission offer is open (the partner step waits) */
    static int hub_coop = 0;                         /* an online co-op fight is on: 2 the Arena, 3 a mission */
    static int hub_coop_go = 0, hub_coop_mine = 0;   /* launched: build it this frame; on our progress */
    static Uint64 hub_left_at = 0;                   /* the partner left the fight at */
    #define HUB_QUIET_MS 20000   /* nothing from the partner this long: gone */
    /* Our build to the partner ('B': the parts and option mask, then the paint). */
    #define HUB_SEND_BUILD() do {                                                    \
            uint8_t b_[1 + 4 * NET_PARTS + NET_PAINT + NET_GEN2_BYTES];              \
            int f_[SLOT_COUNT];                                                      \
            hangar_parts(f_);                                                        \
            b_[0] = 'B';                                                             \
            for (int i_ = 0; i_ < NET_PARTS; ++i_) {                                 \
                const uint32_t v_ = (uint32_t)(i_ < SLOT_COUNT ? f_[i_] : g_hangar.options); \
                for (int j_ = 0; j_ < 4; ++j_) b_[1 + i_ * 4 + j_] = (uint8_t)(v_ >> (j_ * 8)); \
            }                                                                        \
            memcpy(b_ + 1 + 4 * NET_PARTS, g_hangar.paint, NET_PAINT);               \
            int bn_ = 1 + 4 * NET_PARTS + NET_PAINT;                                 \
            if (ACR_GEN2) {   /* [Gen2] B5: our Gen 2 AC, at the end */              \
                net_gen2 g2_;                                                        \
                net_gen2_mine(&g2_);                                                 \
                bn_ += net_gen2_put(b_ + bn_, &g2_);                                 \
            }                                                                        \
            HUB_SEND(b_, bn_);                                                       \
        } while (0)
    /* We leave a fight the partner is still in: the match's goodbye (quick)
     * and a 'Q' menu message (sure to arrive). */
    #define HUB_TELL_LEFT() do {                                                     \
            if (!net) break;                                                         \
            uint8_t bye_[ACR_RB_PACKET_MAX];                                         \
            const int bn_ = acr_rb_write_bye(bye_, sizeof bye_);                     \
            for (int i_ = 0; i_ < 3 && bn_ > 0; ++i_) net_link_send(net, bye_, bn_, SDL_GetTicks()); \
            const uint8_t q_ = 'Q';                                                  \
            net_link_msg_send(net, &q_, 1);                                          \
        } while (0)
    /* (two hubs on one PC: straight into the other player's line) */
    #define HUB_SEND(buf_, n_) do {                                                  \
            const int hn2_ = (n_);                                                   \
            if (hn2_ > 0 && g_hubs2) {                                               \
                hub2_side *o_ = &hub2[!g_hub_side];                               \
                if (o_->in_n < 0) o_->in_n = 0;                                      \
                if (hn2_ <= ACR_MSG_MAX && o_->in_n + 4 + hn2_ <= (int)sizeof o_->in) { \
                    const uint32_t l_ = (uint32_t)hn2_;                              \
                    memcpy(o_->in + o_->in_n, &l_, 4);                               \
                    memcpy(o_->in + o_->in_n + 4, (buf_), (size_t)hn2_);             \
                    o_->in_n += 4 + hn2_;                                            \
                } else SDL_Log("split screen: a %d byte message did not fit the other player's line", hn2_); \
            } else if (hn2_ > 0 && net) net_link_msg_send(net, (buf_), hn2_);        \
        } while (0)
    /* A partner to invite: a linked PC, or the other hub on this one. */
    #define HUB_ON() ((hub_linked && net) || g_hubs2)
    #define HUB_DROP(text_) do {                                                     \
            if (net) net_link_close(net);                                            \
            net = NULL;                                                              \
            hub_linked = 0; hub_launch = 0;                                          \
            acr_invite_clear(&hub_inv);                                              \
            hub_offered = 0; hub_theirs_have = 0; hub_coop_go = 0;                   \
            hub_pbuild_have = 0; vpick.open = 0; hub_ready_req = 0;                  \
            garage_set_linked(0);                                                    \
            garage_set_partner_offer(0);                                             \
            garage_say(&gui, (text_));                                               \
            SDL_Log("netplay: hub link closed (%s)", (text_));                       \
        } while (0)
    /* Two hubs (step 5): the player whose frame it isn't waits here. */
    typedef struct hub2_side {
        int mode;
        garage_ui gui;
        garage_data gdata;
        controls_ui cui;
        settings_ui sui;
        update_ui uui;
        mail_ui mui;
        ai_pilot_ui aui;
        save_list slist;
        partner_gate pgate;
        vs_pick vpick;
        gen2_garage_ui g2ui;         /* [Gen2] B4: their own GEN 2 GARAGE screen */
        int parts[SLOT_COUNT];
        int shown_mode;              /* the screen-change fade's last screen */
        SDL_Event q[48];             /* their key and button presses, until their frame */
        int qn;
        /* their side of the partner invites (part 2: the same messages as
         * between PCs, handed straight to the other player's line) */
        acr_invite inv;
        hub_coop_setup mine, theirs;
        int theirs_have, offered;
        uint8_t in[ACR_MSG_MAX + 8192];   /* messages for them: u32 length, bytes (a whole fight, 'F', is big) */
        int in_n;
    } hub2_side;
    static hub2_side hub2[2];
    static demo_ac hub2_ac;          /* the waiting player's AC (ac_data[0] is the active one's) */
    static SDL_Gamepad *hub2_pads[2];   /* the real controllers while a player's view of them is in pads[] */
    static int hub2_view = 0;        /* pads[] holds a view */
    static int hub2_shown_mode = -1;
    static int hub2_end = 0;         /* DISCONNECT: the session ends at the next frame's top */
    static int hub2_go = 0, hub2_go_stage = 0, hub2_go_rules = 0;   /* a versus was launched: start it (player 1's frame) */
    static int hub2_vs_go = 0;       /* ... its split screen fight is built this frame (MODE_TWO_GAP) */
    static int hub2_together = 0;    /* an Arena fight / mission, partner said READY: the picker's side + 1 */
    /* Step 6: Rogue Arena co-op from the two hubs. The picker's side + 1 while
     * the run is on: its screens and fights take the whole window on the
     * picker's frames (their save, so their run files), both players'
     * controls, until it is left. */
    static int hub2_rogue = 0;
    static int hub_rogue_offer = 0, hub_rogue_cancel = 0;   /* this frame: CO-OP picked / B on its waiting box */
    /* Step 6 part 2: the same over a hub link. The run's online session
     * (rogue_coop_net.inc) is on, started from the invite's LAUNCH; the
     * picker is its player 1 whichever side of the link they are, so
     * net_info.local is the run's player while it lasts and the link's
     * side (hub_link_side) again after. rogue_net_over: the session ended
     * inside a fight; MODE_ROGUE's next frame takes both back to the hubs. */
    static int hub_rogue_net = 0, hub_link_side = 0, rogue_net_over = 0;
    static net_menu nmenu;
    static save_list slist;
    static net_finder *finder = NULL;
    static char net_status[1600];
    /* Over the internet (briefing codes): the editor is mode 5. */
    static brief_edit bedit;
    static int net_online;                    /* the open link uses briefing codes */
    static int bedit_host;                    /* the editor is player 1 entering a read-back */
    static int net_readback;                  /* player 1 has entered player 2's read-back */
    static Uint64 net_open_ms;                /* when the link opened */
    static char brief_msg[200];
    static Uint64 brief_msg_until;
    static char brief_join[64];
    static net_link *lobby_link;              /* the link whose lobby was listed (once per link) */
    static char lobby_name[NET_NAME + 1];     /* the lobby being joined, for the guest's screen */
    /* A big match (net_party.h): the link, the roster, the host-run session. */
    static net_party *party;
    static net_party_info pinfo;
    static acr_hr party_hr;
    static uint16_t party_dropped;            /* host: seats handed to the AI (left or silent) */
    _Static_assert(SLOT_COUNT + 1 == NET_PARTS, "the network sends every part slot and the options");
    net_menu_init(&nmenu);
    /* Big match co-op Arena (2026-12-15): first in MODE after VERSUS, when
     * the import has arena opponents (arena.h arena_coop_*). */
    nmenu.big_foes = arena_coop_count();
    if (nmenu.big_foes > 0) {
        const int k_ = nmenu.big_missions++;
        SDL_strlcpy(nmenu.big_mission_id[k_], NET_MENU_ARENA_ID, sizeof nmenu.big_mission_id[k_]);
        SDL_strlcpy(nmenu.big_mission_name[k_], "CO-OP ARENA", sizeof nmenu.big_mission_name[k_]);
        nmenu.big_mission_vs[k_] = 0;
    }
    /* Big match co-op: our own mission files (the same in every build, so
     * every PC has them; acr_gen1_custom.h). */
    for (int i = 0; i < acr_gen1_custom_count() && nmenu.big_missions < NET_MENU_MISSIONS; ++i) {
        static acr_gen1_custom c_;
        if (!acr_gen1_custom_get(i, &c_)) continue;
        const int k_ = nmenu.big_missions++;
        SDL_strlcpy(nmenu.big_mission_id[k_], c_.id, sizeof nmenu.big_mission_id[k_]);
        SDL_strlcpy(nmenu.big_mission_name[k_], c_.name, sizeof nmenu.big_mission_name[k_]);
        for (char *q_ = nmenu.big_mission_name[k_]; *q_; ++q_) *q_ = (char)SDL_toupper((unsigned char)*q_);
        nmenu.big_mission_vs[k_] = 0;
        if (c_.side_b_on && nmenu.big_missions < NET_MENU_MISSIONS) {   /* and as a versus mission (2026-12-13) */
            const int v_ = nmenu.big_missions++;
            SDL_strlcpy(nmenu.big_mission_id[v_], nmenu.big_mission_id[k_], sizeof nmenu.big_mission_id[v_]);
            SDL_strlcpy(nmenu.big_mission_name[v_], nmenu.big_mission_name[k_], sizeof nmenu.big_mission_name[v_]);
            nmenu.big_mission_vs[v_] = 1;
        }
    }
    if (g_net_cmd == 2 && g_net_brief) {
        acr_brief b;
        net_addr a;
        if (acr_brief_parse(g_net_brief, &b) && acr_brief_decode(&b, ACR_BRIEF_OFFER, a.ip, &a.port)) {
            SDL_snprintf(brief_join, sizeof brief_join, "%d.%d.%d.%d:%d", a.ip[0], a.ip[1], a.ip[2], a.ip[3], a.port);
            g_net_join = brief_join;
        } else {
            SDL_Log("netplay: --join-brief: that isn't a mission briefing");
            g_net_join = "";
        }
    }
    uint32_t start_lobby = 0;
    if (g_net_cmd == 2 && g_net_lobby) {
        /* --join-lobby ID: look the lobby up on the relay (waits up to 10 s). */
        g_net_join = "";
        start_lobby = (uint32_t)SDL_strtoul(g_net_lobby, NULL, 16);
        net_found lob[NET_MENU_LOBBIES];
        int n = 0, st = LOBBY_LOADING;
        const Uint64 until = SDL_GetTicks() + 10000;
        while (SDL_GetTicks() < until) {
            st = lobby_browse(SDL_GetTicks(), dir, update_build_number(), lob, NET_MENU_LOBBIES, &n);
            if (st != LOBBY_LOADING) break;
            SDL_Delay(50);
        }
        for (int i = 0; i < n; ++i)
            if (lob[i].id == start_lobby) { SDL_strlcpy(brief_join, lob[i].addr, sizeof brief_join); SDL_strlcpy(lobby_name, lob[i].name, sizeof lobby_name); }
        if (brief_join[0]) g_net_join = brief_join;
        else SDL_Log("netplay: --join-lobby: lobby %s isn't open (relay answer %d)", g_net_lobby, st);
    }
    if (g_net_cmd) {
        int own[SLOT_COUNT];
        memcpy(own, parts, sizeof own);
        if (!g_part_args) hangar_parts(own);
        const int stage = g_net_stage >= 0 ? g_net_stage : g_stage_id >= 0 ? g_stage_id : 27;
        net = net_open(dir, g_net_cmd == 2 ? g_net_join : NULL, g_net_online, stage, g_net_delay, g_net_coop,
                       g_ai_mode > 0 && g_ai_mode < ACR_GEN1_AI_PRESETS ? g_ai_mode : ACR_GEN1_AI_BALANCED, own,
                       net_status, sizeof net_status);
        mode = net ? 3 : 4;
        net_online = g_net_online;
        net_open_ms = SDL_GetTicks();
        if (net && start_lobby) lobby_join_begin(start_lobby);
        net_readback = 0;
        if (net && g_net_readback) {
            acr_brief b;
            net_addr a;
            if (acr_brief_parse(g_net_readback, &b) && acr_brief_decode(&b, ACR_BRIEF_REPLY, a.ip, &a.port)) {
                net_link_punch(net, &a);
                net_readback = 1;
            } else {
                SDL_Log("netplay: --readback: that isn't a read-back");
            }
        }
    }
    if (g_party_cmd) {
        int own[SLOT_COUNT];
        memcpy(own, parts, sizeof own);
        if (!g_part_args) hangar_parts(own);
        const int stage = g_net_stage >= 0 ? g_net_stage : g_stage_id >= 0 ? g_stage_id : 27;
        party = party_open(dir, g_party_cmd == 2 ? g_party_join : NULL, stage, own, net_status, sizeof net_status);
        mode = party ? 3 : 4;
        net_open_ms = SDL_GetTicks();
    }
    /* Player 2 starts with the same build; each player can change theirs. */
    memcpy(parts2, parts, sizeof parts2);
    demo_load(dir, parts2, &ac_data[1], err, sizeof err);
    int *pp[ACR_GEN1_MAX_FIGHTERS] = { parts, parts2 };
    for (int k = 2; k < ACR_GEN1_MAX_FIGHTERS; ++k) pp[k] = parts_ai[k - 2];
    acr_gen1_ac_def *def = &ac_data[0].def;
    acr_gen1_ac_def *def2 = &ac_data[1].def;

    acr_clock clock;
    set_rate(&clock, def, g_tick_rate);
    set_rate(&clock, def2, g_tick_rate);
    /* The fight: you (0) and a target AC (1) built the same way, standing
     * ahead and facing you. It does not move or shoot yet. */
    static acr_gen1_battle battle;
    memset(&battle, 0, sizeof battle);
    acr_gen1_ac *const P = &battle.f[0].ac;
    acr_gen1_ac *const T = &battle.f[1].ac;
    /* Fighter i_ from its demo_ac (parts loaded), at full AP; not placed. */
    #define SETUP_FIGHTER(i_) do {                                                        \
        acr_gen1_fighter *f_ = &battle.f[i_];                                         \
        demo_ac *d_ = &ac_data[i_];                                                   \
        memset(f_, 0, sizeof *f_);                                                    \
        f_->intercept_shot = -1; f_->swing_target = -1; f_->last_missile = -1;        \
        /* Human PLUS at full (level 9): energy rules of VS 0x80083560. */            \
        /* With SP-MODERN only the no-kneel benefit applies (level 0 here). */         \
        const int lvl_ = i_ == 0 ? 9 : i_ == 1 ? g_plus2 : g_plus_ai[i_ - 2];          \
        /* AC1 workbench: HUMAN PLUS for player 1 where nothing records */            \
        const int hp0_ = human_plus || (wb_extras_ok() && ac1wb_human_plus());          \
        if ((i_ == 0 ? hp0_ : lvl_) && !d_->plus_applied &&                           \
            acr_gen1_human_plus_level((unsigned)lvl_, i_ == 0 ? g_options[0] : 0)) {   \
            acr_gen1_human_plus_energy(&d_->def.stats, lvl_);                         \
            d_->plus_applied = 1;                                                     \
        }                                                                             \
        f_->def = &d_->def;                                                           \
        f_->ap = f_->ap_max = d_->ap;                                                 \
        f_->shell_factor = d_->shell_factor;                                          \
        f_->energy_factor = d_->energy_factor;                                        \
        f_->weapons = (uint8_t)(i_ == 0 || two_players || g_ai_mode ? d_->weapons : 0); \
        for (int w_ = 0; w_ < d_->weapons; ++w_) {                                    \
            f_->weapon[w_] = d_->weapon[w_];                                          \
            f_->ammo[w_] = d_->weapon[w_].ammo;                                       \
        }                                                                             \
        wb_nine_ball(i_, f_);   /* AC1 workbench: Nine-Ball's pulse rifle */            \
        fighter_tubes(i_, f_);                                                        \
        fighter_intercept(i_, f_);                                                    \
        fighter_blade(i_, f_);                                                        \
        f_->current = 0;                                                              \
        if (i_ == 0 && SDL_getenv("ACR_AP_PCT"))     /* testing: start at N% of AP */   \
            f_->ap = f_->ap_max * SDL_clamp(SDL_atoi(SDL_getenv("ACR_AP_PCT")), 1, 100) / 100; \
        if (i_ == 1 && SDL_getenv("ACR_AP_PCT2"))    /* testing: the opponent's (end_cam.h's kill shot) */ \
            f_->ap = f_->ap_max * SDL_clamp(SDL_atoi(SDL_getenv("ACR_AP_PCT2")), 1, 100) / 100; \
        if (i_ == 0 && SDL_getenv("ACR_WEAPON") &&    /* testing: start on weapon N */  \
            SDL_atoi(SDL_getenv("ACR_WEAPON")) < f_->weapons)                           \
            f_->current = (uint8_t)SDL_atoi(SDL_getenv("ACR_WEAPON"));                  \
        f_->legs = (uint8_t)(pp[i_][SLOT_LEGS] >= 27 ? ACR_GEN1_LEGS_TRACKS            \
                   : pp[i_][SLOT_LEGS] >= 21 ? ACR_GEN1_LEGS_FOUR : ACR_GEN1_LEGS_TWO); \
        f_->human_plus = (uint8_t)(i_ == 0 ? hp0_ : lvl_ > 0); f_->kneeling = 0;       \
        f_->stealth = d_->stealth; f_->noise_canceler = d_->noise_canceler;            \
        f_->jam_ticks = 0; f_->burst_left = 0;                                        \
        f_->team = (uint8_t)(g_rogue_ffa ? i_ : i_ >= g_team1_from);   /* co-op: the players against the AI ACs */ \
        f_->target = -1;                                                              \
        /* SP-MODERN: pilots only (the AI flies the original controls). */           \
        f_->modern = (uint8_t)((i_ < 2 || (g_party && i_ < pinfo.players)) && !(i_ == 0 && g_autopilot) && \
                               !(i_ == 1 && g_ai_mode && !g_net && !two_players) && modern_of(i_)); \
        d_->def.no_overdrain = (uint8_t)(i_ == 1 && g_rogue_fight == 2 && arena_fight_no_overdrain()); \
        d_->def.cruise_pct = (uint8_t)(f_->legs == ACR_GEN1_LEGS_TWO ? ACR_GEN1_CRUISE_PCT \
                                       : ACR_GEN1_CRUISE_HEAVY_PCT);                    \
        if (i_ == 1 && GEN2_ON() && !g_net) { gen2_fit_body(f_); gen2_fit_fcs(f_, d_); }   /* [Gen 2] its own AP, hits, FCS */ \
        if (i_ < 2 && g_g2p[i_].on) gen2_pilot_fit(i_, f_, d_);   /* [Gen2] B1: you fly an AC2 AC (B4: either player) */ \
    } while (0)
    #define SETUP_FIGHTERS() do {                                                         \
        battle.gim.stage = 0;   /* the map's moving parts read afresh, all shut (a retry kept the last fight's) */ \
        for (int i_ = 0; i_ < acr_gen1_battle_fighters(&battle); ++i_) SETUP_FIGHTER(i_); \
        battle.targeted = 0;                                                              \
        if (g_big || g_rogue_ffa) big_spawn(&battle);                                     \
        else if (battle.count > 2) coop_spawn(&battle);                                   \
        else if (g_stage_on) { stage_spawn(P, def, 0); stage_spawn(T, def2, 1); }         \
        else {                                                                            \
            acr_gen1_ac_spawn(P, def, 0, -2500 * 64, 0);                                  \
            acr_gen1_ac_spawn(T, def2, target_side() * 64, (target_dist() - 2500) * 64, 2048); \
        }                                                                                 \
        /* Mission maps: their units join the fight (team 1, with the target AC; \
         * map 12's friendly units team 0, with the player). */                 \
        demo_units_use_custom(g_rogue_fight == 3 && missions_custom() ? missions_fly_id() : NULL); \
        /* (our own big-match arenas 181, 182 are kitbash maps but no mission: plain fights) */ \
        demo_units_join(&g_units, g_import_dir, g_stage_on && !stage_list_own_arena(g_stage_id) &&                       \
                        (!g_rogue_fight || (g_rogue_fight == 3 && missions_solo()))       \
                        ? g_stage_id : -1, &battle,                                       \
                        g_stage_on ? &g_stage.collision : NULL);                          \
        if (ACR_GEN2) gen2_mission_join(&battle);   /* [Gen2] AC2 MISSIONS: its enemies */ \
        g_replay_units_start = battle.units;                                              \
        if (!g_replay_unit0) g_replay_unit0 = malloc(sizeof battle.unit);                 \
        if (g_replay_unit0) memcpy(g_replay_unit0, battle.unit, sizeof battle.unit);      \
        mission_hidden_parts(&battle);                                                    \
        /* A mission file's own start (`start_at`), and its drop from the sky  \
         * (`intro = "drop"`: owner, 2026-12-09, Fortress Breach: "If we can   \
         * use a drop ship deploy ... that could be a better approach"). The   \
         * AC starts DROP_HEIGHT above its start and falls once the fight runs; \
         * no drop ship is drawn (there is no model for one). */               \
        {                                                                                 \
            int32_t at_[4];                                                               \
            if (g_rogue_fight == 3 && missions_custom() && g_stage_on) {                  \
                /* the map's own out-of-area boxes, or the file's perimeter */         \
                SDL_memcpy(g_stage.collision.bound, g_stage.own_bound, sizeof g_stage.collision.bound); \
                g_stage.collision.bounds = g_stage.own_bounds;                            \
                battle.mission.own_area = missions_perimeter_apply(&g_stage.collision) > 0; \
            }                                                                             \
            if (g_rogue_fight == 3 && missions_custom() && missions_start_at(at_))        \
                spot_spawn(P, def, &(acr_gen1_mission_spot){ at_[0], at_[1], at_[2], (uint16_t)at_[3] }); \
            if (g_rogue_fight == 3 && missions_custom() && missions_drop_intro() && !SDL_getenv("ACR_PLAYER_AT")) { \
                P->y -= MISSION_INTRO_DROP_HEIGHT * 64;                                   \
                P->py = P->sy = P->y;                                                     \
            }                                                                             \
        }                                                                                 \
        /* Testing aid: ACR_PLAYER_AT="x,y,z" (engine x, y down, z) starts the      \
         * player there in a mission (to look at far units of a map). */          \
        if (g_rogue_fight == 3 && SDL_getenv("ACR_PLAYER_AT")) {                          \
            int xyz_[3] = { 0, 0, 0 };                                                    \
            char *q_ = (char *)SDL_getenv("ACR_PLAYER_AT");                               \
            for (int k_ = 0; k_ < 3; ++k_) { xyz_[k_] = (int)SDL_strtol(q_, &q_, 10); if (*q_ == ',') ++q_; } \
            spot_spawn(P, def, &(acr_gen1_mission_spot){ xyz_[0], xyz_[1], xyz_[2], (uint16_t)(SDL_getenv("ACR_PLAYER_FACING") ? SDL_atoi(SDL_getenv("ACR_PLAYER_FACING")) : 0) }); \
        }                                                                                 \
        /* A spec whose player starts on a lift (m1, rides_lift): placement 0, \
         * on the lift inside the hull; the skipped intro raises it (mspec). */ \
        if (g_stage_on && demo_units_spec() && demo_units_spec()->rides_lift >= 0 &&     \
            g_stage.record0_ok && battle.mission.run.on)                                  \
            spot_spawn(P, def, &(acr_gen1_mission_spot){ g_stage.record0[0], g_stage.record0[1], \
                                                         g_stage.record0[2], (uint16_t)g_stage.record0[3] }); \
        /* Armored-CoreR missions: the variant's rule, and P4 Alternate layout's          \
         * starts and drones (acr_gen1_missions.h). */                                    \
        g_mission_units.objects = 0;                                                      \
        if (g_rogue_fight == 3 && !missions_solo()) {                                     \
            acr_gen1_mission_start_own(&battle, missions_rule());                         \
            /* Testing aid: ACR_MISSION_FOE_HURT=1 starts the opponent below half  \
             * its AP (P4 Altered: the challenger comes at once). */              \
            if (SDL_getenv("ACR_MISSION_FOE_HURT")) battle.f[1].ap = battle.f[1].ap_max * 49 / 100; \
            if (missions_rule() == ACR_GEN1_OWN_P4_ALTERNATE && g_stage_on) {             \
                spot_spawn(P, def, &acr_gen1_p4_alt_start[0]);                            \
                spot_spawn(T, def2, &acr_gen1_p4_alt_start[1]);                           \
                demo_units_borrow(&g_mission_units, g_import_dir, ACR_GEN1_P4_DRONE_MAP,  \
                                  ACR_GEN1_P4_DRONE_RECORD, acr_gen1_p4_alt_drone, 2, &battle,\
                                  &g_stage.collision);                                    \
            }                                                                             \
        }                                                                                 \
        /* Testing aids: ACR_UNITS_DOWN=1 starts with the enemy units in the    \
         * fight destroyed, so a map's script moves on (map 6: the deck opens); \
         * ACR_FRIENDS_DOWN=1 the friendly ones (map 12: the mission fails). */ \
        for (int u_ = 0; u_ < battle.units; ++u_)                                         \
            if (battle.unit[u_].active &&                                                 \
                SDL_getenv(battle.unit[u_].team & 1 ? "ACR_UNITS_DOWN" : "ACR_FRIENDS_DOWN")) \
                battle.unit[u_].ap = 0, battle.unit[u_].down = 1;                         \
        acr_gen1_battle_retarget(&battle);                                                \
        memset(battle.shot, 0, sizeof battle.shot);                                       \
        fx_reset();                                                                       \
        sfx_reset();                                                                      \
        for (int w_ = 0; w_ < ACR_GEN1_MAX_FIGHTERS; ++w_) battle_warn_reset(&g_warn[w_]);    \
        g_warn_beeps = g_warn_beeps2 = 0;                                                 \
        round_ms = g_round_start_ms; round_over = 0; round_result = 0; ko_ms = 0;        \
        g_fight_ms = 0;                                                                   \
        live_ms = g_intro_arm ? -ACR_GEN1_INTRO_MS : 0;   /* the intro (fight_intro.h) */   \
        g_intro_arm = 0;                                                                  \
        fr_reset();   /* a new round: a new replay (docs/REPLAYS.md) */                   \
        for (int i_ = 0; i_ < (g_big ? acr_gen1_battle_fighters(&battle) : 2); ++i_) {    \
            const acr_gen1_ai_profile p_ = ai_profile(g_ai_mode);                         \
            acr_gen1_ai_init(&g_ai[i_], &p_, 0x1234u + (uint32_t)i_ * 977u + (uint32_t)(++g_ai_round) * 7919u); \
        }                                                                                 \
    } while (0)
    /* Netplay start: everything in the battle that SETUP_FIGHTERS doesn't
     * set is cleared, so both PCs start from the same state whatever each
     * played before (2026-11-30 instant desync: blasts,
     * the stage's doors / lifts and their state, shot serials were left over
     * from this PC's earlier fights). The stage's moving parts are read fresh,
     * all shut. */
    #define NET_CLEAN_START() do {                                                        \
        memset(battle.blast, 0, sizeof battle.blast);                                     \
        memset(battle.shot, 0, sizeof battle.shot);                                       \
        battle.shot_serial = 0;                                                           \
        battle.over = 0;                                                                  \
        SDL_zero(battle.modern);                                                          \
        SDL_zero(battle.gim);                                                             \
        battle.moving = g_stage_on ? &g_stage.collision : NULL;                           \
        if (g_stage_on) {                                                                 \
            acr_gen1_gimmicks_parse(g_stage.gimmicks ? g_stage.gimmicks : "", &battle.gim); \
            battle.gim.stage = (int16_t)(g_stage.id + 1);                                 \
            for (int i_ = 0; i_ < g_stage.collision.moveds; ++i_) {                       \
                const int32_t z_[3] = { 0, 0, 0 };                                        \
                acr_gen1_stage_place_area(&g_stage.collision, g_stage.collision.moved[i_].area, z_); \
            }                                                                             \
        }                                                                                 \
    } while (0)
    /* The warning beeps (energy, red zone, over-drain refill, AP, area), each
     * game tick; offline in the step loop, online once a frame for the ticks
     * the match moved on (2026-11-30: they were offline only). */
    #define WARN_TICKS(n_) do {\
                const int ear_ = g_net ? net_info.local : 0;                                                                        \
                for (int t_ = 0; t_ < (n_); ++t_)                                                                                   \
                    for (int k_ = 0; k_ < acr_gen1_battle_fighters(&battle) && k_ < ACR_GEN1_MAX_FIGHTERS; ++k_) {                  \
                        const acr_gen1_fighter *wf_ = &battle.f[k_];                                                                \
                        battle_warn_in wi_;                                                                                         \
                        SDL_zero(wi_);                                                                                              \
                        wi_.live = !round_over && wf_->ap > 0;                                                                      \
                        wi_.ap = wf_->ap;                                                                                           \
                        wi_.ap_max = wf_->ap_max;                                                                                   \
                        wi_.energy = wf_->ac.energy;                                                                                \
                        wi_.energy_max = ac_data[k_].def.stats.energy_capacity;                                                     \
                        wi_.red_zone = ac_data[k_].def.stats.red_zone;                                                              \
                        wi_.drained = wf_->ac.drained;                                                                              \
                        wi_.out_of_area = acr_gen1_battle_out_of_area(&battle, k_) == 1;                                            \
                        wi_.edge = wi_.out_of_area ? area_edge(battle.stage, wf_->ac.x / 64, wf_->ac.y / 64, wf_->ac.z / 64) : -1;  \
                        const unsigned bp_ = battle_warn_tick(&g_warn[k_], &wi_);                                                   \
                        if (k_ == ear_) g_warn_beeps |= bp_;                                                                        \
                        else if (k_ == 1 && two_players && !g_net) g_warn_beeps2 |= bp_;                                            \
                    }                                                                                                               \
    } while (0)
    int human_plus = 0, two_players = SDL_getenv("ACR_TWO") != NULL;
    if (SDL_getenv("ACR_AI")) g_ai_mode = ai_preset_of(SDL_getenv("ACR_AI"));
    #define ROUND_MS 120000   /* two minutes, like Master of Arena's VS mode */
    int32_t round_ms = ROUND_MS, ko_ms = 0;
    int32_t live_ms = 0;   /* since the round started: READY, then GO (acr_gen1_match.h) */
    int round_over = 0, round_result = 0;
    /* Testing aid: ACR_INTRO_TEST=1 starts the first fight (--test) with the
     * pre-fight intro, to look at it without the menus. */
    if (SDL_getenv("ACR_INTRO_TEST")) {
        g_intro_arm = 1;
        g_intro_mode = "AC TEST";
        intro_name(0, g_hangar.ac_name, g_hangar.pilot_name);
        intro_name(1, "TEST TARGET", "");
    }
    if (g_big) {   /* testing: --big N, every AC the same build as yours */
        battle.count = (uint8_t)g_big;
        for (int k = 2; k < g_big; ++k) {
            memcpy(parts_ai[k - 2], parts, sizeof parts_ai[k - 2]);
            demo_load(dir, parts_ai[k - 2], &ac_data[k], err, sizeof err);
        }
        SDL_Log("big fight: %d ACs on %d teams", g_big, g_big_teams ? g_big_teams : 2);
    }
    /* Testing aid: ACR_ROUND_MS=ms, the first fight's round that long (a quick TIME UP for replay tests). */
    if (SDL_getenv("ACR_ROUND_MS")) g_round_start_ms = SDL_atoi(SDL_getenv("ACR_ROUND_MS"));
    SETUP_FIGHTERS();
    /* Netplay: the match as set up is every round's start; the rollback
     * session runs it from here. */
    static acr_gen1_battle net_start;
    static acr_rb net_rb;
    static int net_rate_was = 60;             /* the step rate before an online Rogue Arena co-op fight */
    int net_skip_cool = 0, net_lost = 0;
    unsigned net_skips = 0;
    Uint64 net_wait_since = 0;                /* when the match started waiting for the other player */
    acr_gen1_ac prevs[ACR_GEN1_MAX_FIGHTERS] = { *P, *T, *P, *T };
    /* Watching the round again (docs/REPLAYS.md): the live fight is put
     * aside and the replay's battle drawn in its place until B. */
    #define REPLAY_OPEN() do {                                                              \
        if (fr_play_open()) {                                                                \
            memcpy(&g_live_keep, &battle, sizeof battle);                                    \
            memcpy(g_live_prevs, prevs, sizeof g_live_prevs);                                \
            fcam_replay_open(g_split_flip && two_players ? 1 : 0, acr_gen1_battle_fighters(&battle)); \
            fx_reset(); sfx_reset();                                                         \
            g_fcam_last_ns = 0;                                                              \
            SDL_Log("replay: watching %d steps (%u KB)", fr_steps() - fr_first(), (unsigned)(fr_bytes() / 1024)); \
        }                                                                                    \
    } while (0)
    #define REPLAY_CLOSE() do {                                                             \
        if (fr_playing() && fr_play_mismatches())                                            \
            SDL_Log("replay: %d checks played out differently", fr_play_mismatches());       \
        fr_play_close();                                                                     \
        fcam_close_all();                                                                    \
        memcpy(&battle, &g_live_keep, sizeof battle);                                        \
        memcpy(prevs, g_live_prevs, sizeof g_live_prevs);                                    \
        fx_reset(); sfx_reset();                                                             \
        stage_doors_follow(&battle);                                                         \
    } while (0)
    /* After a part change: new stats and weapons, same place in the arena. */
    #define REFRESH_FIGHTERS() do {                                                      \
        const acr_gen1_ac keep_p_ = *P, keep_t_ = *T;                                     \
        const int32_t ap_t_ = battle.f[1].ap;                                             \
        SETUP_FIGHTERS();                                                                 \
        *P = keep_p_; *T = keep_t_;                                                       \
        if (ap_t_ < battle.f[1].ap) battle.f[1].ap = ap_t_;                               \
        if (P->energy > def->stats.energy_capacity) P->energy = def->stats.energy_capacity; \
        if (T->energy > def2->stats.energy_capacity) T->energy = def2->stats.energy_capacity; \
    } while (0)
    int respawn_ms = 0;

    Uint64 last = SDL_GetTicksNS();
    const Uint64 start_ns = last;
    Uint64 give_up_until = 0;              /* Rogue Arena: a second Esc before this gives up */
    Uint64 rogue_over_at = 0;              /* Rogue Arena: when the round ended */
    /* (by fighter: players 3 and 4 of a Rogue Arena co-op on this PC are 2 and 3) */
    int running = 1, show_help = 0, back_held = 0, back_combo = 0, switch_pressed[4] = { 0, 0, 0, 0 }, blade_pressed[4] = { 0, 0, 0, 0 },
        target_pressed[4] = { 0, 0, 0, 0 };   /* switch target: Back/Select tap, X */
    /* Modern controls, per player slot here (0 = this PC's player online). */
    int cruise_on[4] = { 0, 0, 0, 0 }, quick_pressed[4] = { 0, 0, 0, 0 }, lock_pressed[4] = { 0, 0, 0, 0 }, l2_was[2] = { 0, 0 };
    SDL_Gamepad *pads[4] = { pad, NULL, NULL, NULL };   /* 2, 3: controllers 3 and 4 (pads_open_extra) */
    pads_count_tell();
    {   /* a second controller, if there is one */
        int count = 0;
        SDL_JoystickID *ids = SDL_GetGamepads(&count);
        for (int i = 0; ids && i < count && !pads[1]; ++i)
            if (!pads[0] || SDL_GetGamepadID(pads[0]) != ids[i]) pads[1] = SDL_OpenGamepad(ids[i]);
        SDL_free(ids);
    }
    if (g_ranker) {   /* the ACR Ranker (ranker.h): its own window and loop, then out */
        const int rc = ranker_run(window, dir, argv[0]);
        SDL_GL_DestroyContext(gl);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return rc;
    }
    if (g_rank) {   /* community rankings: straight to the first fight, no menus */
        printf("RANK-START builds=%d pairs=%d rounds=%d stage=%d rules=%d\n", arena_rank_count(), g_rank_pairs, g_rank_rounds,
               g_rank_stage, ACR_REPLAY_RULES);
        fflush(stdout);
        if (!arena_rank_count() || !g_rank_pairs) { printf("RANK-DONE\n"); fflush(stdout); running = 0; }
        mode = MODE_ARENA;
        g_rank_go = 1;
    }
    /* The title screen (title.h, docs/TITLE.md): at start, the intro movie
     * and then the title, unless a test or the command line starts somewhere
     * else. Key scripts (ACR_KEYS) start at the hub as before (ACR_TITLE=1
     * gives them the title too); ACR_NO_TITLE=1 skips it. */
    title_set_dir(dir);
    title_set_fights_ok(arena_coop_count() >= 2);
    if (mode == 0 && g_settings.title_screen && !g_direct_test && !g_rank && !g_split_session && !SDL_getenv("ACR_NO_TITLE") &&
        (!SDL_getenv("ACR_KEYS") || SDL_getenv("ACR_TITLE")) && !SDL_getenv("ACR_MISSION")) {
        mode = MODE_TITLE;
        title_open(SDL_GetTicks(), 0);
        if (g_settings.title_screen == 2 && arena_coop_count() >= 2 && !SDL_getenv("ACR_TITLE_NO_MOVIE")) g_title_go = 2;
        if (SDL_getenv("ACR_TITLE_DEMO")) g_title_go = 1;   /* testing: the demo straight away */
        SDL_Log("title: %s", g_title_go == 2 ? "the intro movie, then the title" : g_title_go ? "a demo" : "the title screen");
    }
    while (running) {
        net_emblems_tick(net, party, net_info.local);   /* the players' emblems online (2026-12-15) */
        /* Android: split screen stacked on one screen turns the tablet upright (split_android.h) */
        split_android_upright(g_hubs2 && g_split_out.stack && !g_split_out.screen_pick && !g_net);
        g_frame_window = window;
        /* out of the fight: player 2's screen closes (two hubs: it stays while P2 SCREEN picks it) */
        if (mode != 1 && g_window2 && !g_hubs2) p2_window(0, window, gl);
        if (!g_net) {      /* offline: player 2 is built like player 1 */
            g_options[0] = g_rank ? g_rank_opts0 : g_part_args ? 0 : g_hangar.options;   /* rankings: build A's (or B's) own */
            g_options[1] = g_rogue_fight == 3 ? (wingmen_slot() == 1 ? g_wing_options : missions_foe_options())   /* a mission's own opponent (or a hired wingman) */
                         : g_rogue_fight == 2 && arena_fight_options() >= 0 ? (uint16_t)arena_fight_options()   /* the arena opponent's own */
                         : g_rogue_fight == 5 ? ai_pilot_spar_options()   /* SPAR: the AI build's */
                         : g_rogue_fight == 6 ? g_title_opts[1]           /* the title's films: their own (title.h) */
                         : g_rogue_fight == 7 ? g_quick_opts1             /* QUICK MATCH's AI: its own */
                         : g_options[0];
            if (g_rogue_fight == 6) g_options[0] = g_title_opts[0];
        }
        SDL_Event e;
        garage_command gcmd = GC_NONE;
        int wb_result = AC1WB_STAY;   /* the AC1 workbench's answer this frame */
        /* A menu screen other than the hub has drawn its frame. With a partner
         * (a linked PC, or the other hub in split screen) the invites still have
         * to be served this frame: the link read, READY on a pinned listing
         * taken, a launch started. (Found 2026-12-02: these screens went
         * straight to `present`, so a picker waiting in ARENA / MISSIONS never
         * heard the partner's READY.) */
        int hub_drawn_ = 0;
        #define MENU_PRESENT() do { if (HUB_ON()) { hub_drawn_ = 1; goto hub_link; } goto present; } while (0)
        int to_garage = 0, rogue_done = 0, rogue_give_up = 0;
        int split_leave[2] = { 0, 0 }, split_vs_end = 0;
        rogue_command rcmd = RC_NONE;
        arena_command acmd = AC_NONE;
        missions_command mcmd = MC_NONE;
        partner_result pgr = PG_NONE;   /* split screen: the partner step's answer this frame */
        static partner_gate pgate;
        /* ---- Two hubs (step 5): this frame's player ---- */
        #define HUB2_KEEP(sd_) do {                                                  \
                hub2[sd_].mode = mode; hub2[sd_].gui = gui; hub2[sd_].gdata = gdata;  \
                hub2[sd_].cui = cui; hub2[sd_].sui = sui; hub2[sd_].uui = uui;        \
                hub2[sd_].mui = mui; hub2[sd_].aui = aui; hub2[sd_].slist = slist; hub2[sd_].pgate = pgate; \
                hub2[sd_].vpick = vpick; hub2[sd_].shown_mode = hub2_shown_mode;      \
                hub2[sd_].g2ui = g2ui;                                                \
                hub2[sd_].inv = hub_inv; hub2[sd_].mine = hub_mine;                   \
                hub2[sd_].theirs = hub_theirs; hub2[sd_].theirs_have = hub_theirs_have; \
                hub2[sd_].offered = hub_offered;                                      \
                memcpy(hub2[sd_].parts, parts, sizeof parts);                         \
            } while (0)
        #define HUB2_TAKE(sd_) do {                                                  \
                mode = hub2[sd_].mode; gui = hub2[sd_].gui; gdata = hub2[sd_].gdata;  \
                cui = hub2[sd_].cui; sui = hub2[sd_].sui; uui = hub2[sd_].uui;        \
                mui = hub2[sd_].mui; aui = hub2[sd_].aui; slist = hub2[sd_].slist; pgate = hub2[sd_].pgate; \
                vpick = hub2[sd_].vpick; hub2_shown_mode = hub2[sd_].shown_mode;      \
                g2ui = hub2[sd_].g2ui;                                                \
                hub_inv = hub2[sd_].inv; hub_mine = hub2[sd_].mine;                   \
                hub_theirs = hub2[sd_].theirs; hub_theirs_have = hub2[sd_].theirs_have; \
                hub_offered = hub2[sd_].offered;                                      \
                memcpy(parts, hub2[sd_].parts, sizeof parts);                         \
            } while (0)
        /* The other player's frame: their screens, their save (p2_swap: the
         * hangar, builds, missions record, arena ladder), their AC. */
        #define HUB2_SWITCH() do {                                                   \
                HUB2_KEEP(g_hub_side);                                                \
                g_hub_side ^= 1;                                                      \
                HUB2_TAKE(g_hub_side);                                                \
                p2_swap();                                                            \
                { static demo_ac t_; t_ = ac_data[0]; ac_data[0] = hub2_ac; hub2_ac = t_; } \
                arena_use_player(g_hub_side);                                         \
                missions_use_player(g_hub_side);                                      \
            } while (0)
        /* The partner's open offer, pinned at the top of its menu (step 4). Two
         * hubs: also at the top of each player's frame, before their input. */
        #define HUB_PINS() do {                                                      \
                const int k_ = HUB_ON() ? hub_inv.theirs.kind : ACR_INVITE_NONE;     \
                if (g_hubs2) garage_set_partner_offer(k_ != ACR_INVITE_NONE);        \
                arena_set_pin(k_ == ACR_INVITE_ARENA || k_ == ACR_INVITE_ROGUE ? hub_inv.theirs.label : ""); \
                missions_set_pin(k_ == ACR_INVITE_MISSION ? hub_inv.theirs.label : ""); \
                garage_set_partner_pin(k_ == ACR_INVITE_VERSUS ? "> JOIN: VERSUS" : k_ == ACR_INVITE_ARENA ? "> JOIN: ARENA" : \
                                       k_ == ACR_INVITE_ROGUE ? "> JOIN: ROGUE ARENA" : k_ == ACR_INVITE_MISSION ? "> JOIN: MISSION" : ""); \
            } while (0)
        if (hub2_view) { pads[0] = hub2_pads[0]; pads[1] = hub2_pads[1]; hub2_view = 0; }   /* the real controllers again */
        if (!g_hubs2) g_split_flip = 0;
        if (g_hubs2 && hub2_end) {   /* the session ends: one hub again, player 1's */
            if (g_hub_side == 1) HUB2_SWITCH();
            hub2_end = 0;
            g_split_flip = 0;
            g_hubs2 = 0;
            hub2_rogue = 0;
            rogue_set_partner(0);
            g_hub_pane[2] = 0;
            g_script_only = -1;
            g_pad_slot = 0;
            acr_invite_clear(&hub_inv);
            hub_offered = 0; hub_theirs_have = 0;
            vpick.open = 0; pgate.open = 0;
            garage_set_partner_offer(0);
            garage_set_partner_pin("");
            arena_set_pin(""); missions_set_pin("");
            acr_render_pane(0, 0, 0, 0, 0, 0);
            garage_set_linked(0);
            garage_set_split_outputs(0, NULL, NULL, NULL, NULL, NULL, NULL);
            p2_window(0, window, gl);
            mode = 0; gui.screen = 0;
            hangar_autosave();
            garage_say(&gui, "SPLIT SCREEN ENDED. PLAYING SOLO.");
        }
        if (g_hubs2) {
            /* One player a frame, turn about, while both are in the menus. A
             * fight (AC TEST, a solo fight) holds the frames for its player. */
            static int was_two_fight_;
            /* the Rogue Arena run together was left (LEAVE, or the picker left a fight) */
            if (hub2_rogue && mode != MODE_ROGUE && mode != MODE_FIGHT) hub2_rogue = 0;
            int two_fight_ = (mode == MODE_FIGHT && (g_split_vs || g_split_coop)) || hub2_rogue;
            if (was_two_fight_ && mode != MODE_FIGHT && !hub2_rogue) {   /* back from a fight together: each to their own hub screens */
                g_split_session = 0; g_split_coop = 0; g_split_vs = 0; g_split_flip = 0;
                g_split_left[0] = g_split_left[1] = 0;
            }
            was_two_fight_ = two_fight_;
            if (mode == MODE_TWO_GAP) { mode = 0; gui.screen = 0; }   /* the frame after a fight together: the hubs again */
            rogue_set_partner(!g_net);   /* ROGUE ARENA > CO-OP is offered to the partner */
            /* a READY that came as the picker left their ARENA / MISSIONS screen: dropped */
            if (hub2_together == g_hub_side + 1 && mode != MODE_ARENA && mode != MODE_MISSIONS) hub2_together = 0;
            if (hub2_go && mode != MODE_FIGHT) {
                /* A versus was launched: the split screen fight, built on player
                 * 1's frame (MODE_TWO_GAP, below). */
                if (g_hub_side == 1) HUB2_SWITCH();
                hub2_go = 0;
                vpick.open = 0; hub2[1].vpick.open = 0;
                pgate.open = 0; hub2[1].pgate.open = 0;
                acr_invite_clear(&hub_inv); acr_invite_clear(&hub2[1].inv);
                hub2[0].in_n = hub2[1].in_n = 0;
                hub_offered = 0; hub2[1].offered = 0;
                g_split_session = 1;
                g_split_left[0] = g_split_left[1] = 0;
                gui.screen = 0;
                hub2_vs_go = 1;
                mode = MODE_TWO_GAP;
                two_fight_ = 1;   /* this frame already: the whole window, both players' controls */
                was_two_fight_ = 1;
            } else if (mode != MODE_FIGHT && !hub2_rogue) HUB2_SWITCH();
            /* Presses wait in their player's line; everything else goes to this frame. */
            SDL_Event ev_;
            while (SDL_PollEvent(&ev_)) {
                if (ev_.type == SDL_EVENT_GAMEPAD_ADDED || ev_.type == SDL_EVENT_GAMEPAD_REMOVED) pads_count_tell();
                if (ev_.type == SDL_EVENT_GAMEPAD_ADDED) {
                    const int taken = (pads[0] && SDL_GetGamepadID(pads[0]) == ev_.gdevice.which) ||
                                      (pads[1] && SDL_GetGamepadID(pads[1]) == ev_.gdevice.which);
                    if (!taken && !pads[0]) pads[0] = SDL_OpenGamepad(ev_.gdevice.which);
                    else if (!taken && !pads[1]) pads[1] = SDL_OpenGamepad(ev_.gdevice.which);
                    continue;
                }
                if (ev_.type == SDL_EVENT_GAMEPAD_REMOVED) {
                    for (int k = 0; k < 4; ++k)
                        if (pads[k] && SDL_GetGamepadID(pads[k]) == ev_.gdevice.which) { SDL_CloseGamepad(pads[k]); pads[k] = NULL; }
                    continue;
                }
                const int press_ = ev_.type == SDL_EVENT_KEY_DOWN || ev_.type == SDL_EVENT_KEY_UP ||
                                   ev_.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || ev_.type == SDL_EVENT_GAMEPAD_BUTTON_UP ||
                                   ev_.type == SDL_EVENT_TEXT_INPUT;
                const int to_ = two_fight_ ? g_hub_side : press_ ? split_player_of(pads, &ev_) : g_hub_side;
                if (hub2[to_].qn < (int)SDL_arraysize(hub2[to_].q)) hub2[to_].q[hub2[to_].qn++] = ev_;
            }
            if (mode == MODE_FIGHT && !two_fight_) hub2[!g_hub_side].qn = 0;   /* the waiting player's presses: dropped */
            g_script_only = two_fight_ ? -1 : g_hub_side;
            g_pad_slot = two_fight_ ? 0 : 1 + g_hub_side;
            if (!two_fight_) {   /* this player's controller as the only one (player 1 alone on the keyboard: none) */
                hub2_pads[0] = pads[0]; hub2_pads[1] = pads[1];
                hub2_view = 1;
                SDL_Gamepad *mine_ = g_hub_side == 1 ? p2_pad(pads) : pads[1] ? pads[0] : NULL;
                pads[0] = mine_; pads[1] = NULL;
            }
            garage_set_linked(1);   /* MULTIPLAYER: VERSUS / DISCONNECT */
            HUB_PINS();
            {   /* MULTIPLAYER > P2 SCREEN / SOUND: the monitors and sound outputs, once a second */
                static Uint64 outs_at_;
                if (!outs_at_ || SDL_GetTicks() - outs_at_ > 1000) { outs_at_ = SDL_GetTicks(); split_outputs(&g_split_out, window); }
                split_output_rows(&g_split_out);
            }
            /* P2 SCREEN on another monitor: player 2's window stays open the whole
             * session (menus, their solo fights, fights together). ACR_SPLIT_SCREEN2=1:
             * a small window instead (testing, one monitor). */
            if (!g_net) {
                const int hub_win_ = g_split_out.screen_pick > 0 || SDL_getenv("ACR_SPLIT_SCREEN2") != NULL;
                p2_window(!hub_win_ ? 0 : g_split_out.screen_pick > 0 ? g_screen_id[g_split_out.screen_pick - 1] : 1, window, gl);
            }
            /* Each hub in its own half of the window, the window's own shape;
             * two screens: each hub fills its player's window. */
            int hw_ = 0, hh_ = 0;
            g_hub_pane[2] = 0;
            SDL_GetWindowSizeInPixels(window, &hw_, &hh_);
            /* A solo fight (AC TEST, a solo Arena fight or mission) on one screen
             * stays in its player's pane, the other pane keeping its hub's last
             * picture (owner, 2026-12-06: AC TEST took the whole screen). */
            if (!two_fight_ && (mode != MODE_FIGHT || !g_window2)) {
                if (g_window2) {
                    SDL_Window *const tw_ = g_hub_side ? g_window2 : window;
                    SDL_GL_MakeCurrent(tw_, gl);
                    SDL_GetWindowSizeInPixels(tw_, &hw_, &hh_);
                    g_hub_pane[0] = g_hub_pane[1] = 0; g_hub_pane[2] = hw_; g_hub_pane[3] = hh_;
                } else hub2_pane_rect(g_hub_side, hw_, hh_, g_hub_pane);
                acr_render_pane(1, g_hub_pane[0], g_hub_pane[1], g_hub_pane[2], g_hub_pane[3], hh_);
            } else acr_render_pane(0, 0, 0, 0, 0, 0);
        } else g_hub_pane[2] = 0;
        #define HUB2_POLL(e_) (g_hubs2 ? (hub2[g_hub_side & 1].qn > 0 ?                  \
                (*(e_) = hub2[g_hub_side & 1].q[0], --hub2[g_hub_side & 1].qn,               \
                 memmove(hub2[g_hub_side & 1].q, hub2[g_hub_side & 1].q + 1, sizeof(SDL_Event) * (size_t)hub2[g_hub_side & 1].qn), 1) : 0) \
                : SDL_PollEvent(e_))
        {   /* Testing aid: ACR_MISSION=MOA-05 (or P4) flies that mission straight away. */
            static int launch_tried;
            const char *lm_ = launch_tried ? NULL : SDL_getenv("ACR_MISSION");
            launch_tried = 1;
            if (lm_ && missions_launch(lm_)) { mode = MODE_MISSIONS; mcmd = MC_SORTIE; }
            /* MISSION > TRAINING (docs/TRAINING.md): straight into the training's sortie */
            if (g_training_go) {
                g_training_go = 0;
                if (missions_launch(MISSIONS_TRAINING_ID)) { mode = MODE_MISSIONS; mcmd = MC_SORTIE; }
                else garage_say(&gui, "THE TRAINING NEEDS MASTER OF ARENA IMPORTED.");
            }
        }
        save_list_command lcmd = SL_NONE;
        garage_action net_action = GA_NONE;   /* the network screens' input this frame */
        int net_action_keys = 0;
        int net_copy = 0, net_paste = 0;      /* copy / paste a briefing code this frame */
        #define RESULT_LOCK_MS 2000
        /* The result screen (WIN / LOSE / DRAW, MISSION ACCOMPLISHED...)
         * holds every press for its first 2 seconds, so a button still being
         * mashed in the fight (boost is A, the same as "go on") can't skip it
         * the moment it shows (the user, 2026-12-01). */
        static Uint64 result_since;
        if (mode == MODE_FIGHT && round_over) { if (!result_since) result_since = SDL_GetTicks(); }
        else result_since = 0;
        const int result_locked = result_since && SDL_GetTicks() - result_since < RESULT_LOCK_MS;
        controls_mouse_grab(window, g_mouse_frame);   /* MOUSE AIM: held while last frame was flying */
        g_mouse_frame = 0;
        while (HUB2_POLL(&e)) {
            if (e.type == SDL_EVENT_QUIT) running = 0;
            controls_mouse_event(&e);
            if (e.type == SDL_EVENT_GAMEPAD_ADDED || e.type == SDL_EVENT_GAMEPAD_REMOVED) pads_count_tell();
            if (e.type == SDL_EVENT_GAMEPAD_ADDED) {
                const int taken = pad_is_open(pads, e.gdevice.which);
                if (!taken && !pads[0]) pads[0] = SDL_OpenGamepad(e.gdevice.which);
                else if (!taken && !pads[1]) pads[1] = SDL_OpenGamepad(e.gdevice.which);
                else if (!taken && mode == MODE_FIGHT && g_rogue_fight == 4 && g_rogue_local > 2) pads_open_extra(pads);   /* controller 3 or 4 */
            }
            if (e.type == SDL_EVENT_GAMEPAD_REMOVED)
                for (int k = 0; k < 4; ++k)
                    if (pads[k] && SDL_GetGamepadID(pads[k]) == e.gdevice.which) { SDL_CloseGamepad(pads[k]); pads[k] = NULL; }
            /* The replay viewer and photo mode (fight_cam.h) take every press while up. */
            if (mode == MODE_FIGHT && fcam_hides_hud()) {
                int todo_ = FCAM_DO_NONE;
                if (fcam_event(&e, &todo_)) {
                    if (todo_ == FCAM_DO_EXIT_REPLAY) REPLAY_CLOSE();
                    if (todo_ == FCAM_DO_SAVE_REPLAY) {   /* START / F5: keep it as a file (replay_file.h) */
                        char m_[96];
                        if (replay_save(&g_live_keep, pp, ac_data, dir, g_split_flip && two_players ? 1 : 0,
                                        round_result, m_, sizeof m_)) sfx_ui(SFX_UI_OK);
                        else sfx_ui(SFX_UI_BACK);
                        fcam_note(m_);
                    }
                    continue;
                }
            }
            /* The round is over: Y / Tab watches it again (offline; not the rankings). */
            if (mode == MODE_FIGHT && round_over && !g_net && !g_party && !g_rank && g_rogue_fight != 6 && fr_steps() > 0 &&
                result_since && SDL_GetTicks() - result_since > 600 &&
                ((e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_NORTH) ||
                 (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_TAB))) {
                sfx_ui(SFX_UI_OK);
                REPLAY_OPEN();
                continue;
            }
            /* The loading card back to the hub (or into a fight) still up: the
             * menus behind it ignore presses until it has faded off. */
            if (mode != MODE_FIGHT && ui_transition_input_blocked(SDL_GetTicks()) &&
                (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                 e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_FINGER_DOWN ||
                 e.type == SDL_EVENT_TEXT_INPUT))
                continue;
            if (result_locked && (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                                  e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_FINGER_DOWN))
                continue;   /* the result screen's first 2 seconds: presses ignored */
            {   /* The title screen and its films (title.h): a button, key, click or tap */
                const int press_ = (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                                   (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID) ||
                                   e.type == SDL_EVENT_FINGER_DOWN;
                if (mode == MODE_TITLE) {
                    if (press_ && title_press(SDL_GetTicks()) == TITLE_GO_HUB) {
                        mode = 0; gui.screen = 0;
                        sfx_ui(SFX_UI_OK);
                        SDL_Log("title: START, to the hub");
                    }
                    continue;
                }
                if (mode == MODE_FIGHT && g_rogue_fight == 6) {   /* a demo or the movie: any press leaves it */
                    if (press_) g_title_quit = 1;
                    continue;
                }
            }
            if (mode == 0 && e.type == SDL_EVENT_DROP_FILE && e.drop.data && garage_emblem_open(&gui)) {
                if (garage_emblem_add(&gui, &gdata, e.drop.data) == GC_CHANGED) hangar_autosave();   /* a PNG dropped on EMBLEM */
                continue;
            }
            if (mode == MODE_SETTINGS) {   /* SETTINGS > VIDEO / AUDIO */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                if (settings_input(&sui, ga)) { mode = 0; gui.screen = 0; }
                continue;
            }
            if (mode == MODE_SAVES) {   /* the save list */
                if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) { save_list_import(&slist, e.drop.data); continue; }
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                const save_list_command lc = save_list_input(&slist, ga);
                if (lc != SL_NONE) lcmd = lc;
                continue;
            }
            if (mode == MODE_TWO_GAP) continue;   /* between the hubs and a fight together: presses dropped */
            if (mode == MODE_REPLAYS) {   /* DATA > REPLAYS */
                if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) { replay_list_import(&g_rlist, e.drop.data); continue; }
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                const replay_list_command rc_ = replay_list_input(&g_rlist, ga);
                if (rc_ == RL_BACK) mode = 0;
                else if (rc_ == RL_WATCH) g_replay_go = 1;
                continue;
            }
            if (mode == MODE_MAIL) {   /* MISSION > MAIL */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                if (mail_input(&mui, ga)) mode = 0;
                continue;
            }
            if (mode == MODE_CAREER) {   /* MISSION > PILOT CAREER */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                if (career_input(&crui, ga)) mode = 0;
                continue;
            }
            if (mode == MODE_GEN2_GARAGE) {   /* [Gen2] GARAGE > GEN 2 GARAGE */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                if (gen2_garage_input(&g2ui, ga) == GEN2G_LEAVE) mode = 0;
                continue;
            }
            if (mode == MODE_GEN2_MISSIONS) {   /* [Gen2] MISSION > AC2 MISSIONS */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                const int r_ = gen2_missions_input(&g2mui, ga);
                if (r_ == GEN2M_LEAVE) mode = 0;
                if (r_ == GEN2M_FLY) { mode = 0; g_gen2_fly_stage = gen2_missions_fly_stage(&g2mui); gcmd = GC_GEN2_TEST; }
                continue;
            }
            if (mode == MODE_AIPILOT) {   /* GARAGE > AI PILOT */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                const int ar_ = ai_pilot_input(&aui, ga);
                if (ar_ == AIP_LEAVE) mode = 0;
                else if (ar_ == AIP_SPAR_GO) { g_spar_go = 1; g_spar_back = MODE_AIPILOT; }
                continue;
            }
            if (mode == MODE_AC1WB) {   /* ARENA > ARMORED CORE: the AC1 workbench */
                if (wbui.editing) {   /* NOTES: the keyboard types */
                    if (e.type == SDL_EVENT_TEXT_INPUT) ac1wb_text(&wbui, e.text.text);
                    if (e.type == SDL_EVENT_KEY_DOWN) ac1wb_key(&wbui, e.key.scancode);
                    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ac1wb_input(&wbui, button_action(e.gbutton.button));
                    continue;
                }
                if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) {   /* the AC1 disc dropped on the window */
                    char why_[600] = "";
                    if (import_disc(window, e.drop.data, dir, why_, sizeof why_) == 3) { ac1wb_reload(); ac1wb_open(&wbui); ac1wb_say(&wbui, "AC1'S RAVEN RANKING IMPORTED."); }
                    else { SDL_Log("ac1 workbench: %s", why_[0] ? why_ : "not the AC1 disc"); ac1wb_say(&wbui, "THAT ISN'T THE ARMORED CORE (AC1) DISC."); }
                    last = SDL_GetTicksNS();
                    continue;
                }
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                wb_result = ac1wb_input(&wbui, ga);
                continue;
            }
            if (mode == MODE_SAVELOC) {   /* DATA > SAVE LOCATION */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                const int r_ = save_loc_input(&slui, ga);
                if (r_ == SAVE_LOC_LEAVE) { mode = 0; gui.screen = 0; }
                if (r_ == SAVE_LOC_QUIT) running = 0;
                continue;
            }
            if (mode == MODE_UPDATE) {   /* SETTINGS > UPDATES */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                if (update_input(&uui, ga)) { mode = 0; gui.screen = 0; }
                continue;
            }
            if (mode == MODE_CONTROLS) {   /* the CONTROLS page: a button to map, or the menu */
                if (controls_capture(&cui, &e)) continue;
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                if (controls_input(&cui, ga)) { mode = 0; gui.screen = 0; }
                continue;
            }
            /* Who answers the partner step. Two hubs: this frame's presses are
             * already its own player's (each hub's own controller is pads[0] then,
             * with no pads[1], so split_player_of would call every button player
             * 2's: A on WAIT FOR PARTNER launched a fight with no partner, B and
             * GO SOLO did nothing; owner, 2026-12-06, on a tablet). */
            #define PGATE_WHO(e_) (g_hubs2 ? 0 : split_player_of(pads, (e_)))
            if (mode == MODE_ARENA) {   /* the Arena's screens take all other input */
                if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && is_disc(e.drop.data)) {
                    add_phantasma(window, e.drop.data, dir);
                    last = SDL_GetTicksNS();
                    continue;
                }
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                if (pgate.open) {   /* split screen: each player answers the partner step */
                    const partner_result r_ = partner_gate_input(&pgate, PGATE_WHO(&e), ga);
                    if (r_ != PG_NONE) pgr = r_;
                    continue;
                }
                if (tips_input(ga)) continue;
                const arena_command ac = arena_input(ga);
                if (ac != AC_NONE) acmd = ac;
                continue;
            }
            if (mode == MODE_MISSIONS) {   /* the MISSIONS screens take all other input */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN && !pgate.open && missions_key((int)e.key.scancode)) continue;   /* typing a share code */
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                if (pgate.open) {
                    const partner_result r_ = partner_gate_input(&pgate, PGATE_WHO(&e), ga);
                    if (r_ != PG_NONE) pgr = r_;
                    continue;
                }
                if (tips_input(ga)) continue;
                const missions_command mc = missions_input(ga);
                if (mc != MC_NONE) mcmd = mc;
                continue;
            }
            if (mode == MODE_ROGUE) {   /* Rogue Arena's screens take all other input */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                const rogue_command rc = rogue_input(ga);
                if (rc != RC_NONE) rcmd = rc;
                continue;
            }
            if (mode == 1 && g_split_session && !g_net) {
                /* Split screen: Esc (the keyboard, player 1) or Back + Start
                 * on a controller, twice within 2 seconds, takes that player
                 * out; the other plays on. */
                static int split_back[2];
                static Uint64 split_arm[2];
                int leave_who = -1;
                if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_ESCAPE) leave_who = 0;
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
                    const int w = split_player_of(pads, &e);
                    const int down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
                    if (e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) split_back[w] = down;
                    if (down && e.gbutton.button == SDL_GAMEPAD_BUTTON_START && split_back[w]) { leave_who = w; back_combo = 1; }
                }
                if (leave_who >= 0) {
                    if (!g_split_left[leave_who ^ g_split_flip]) {   /* (by fighter) */
                        if (SDL_GetTicks() < split_arm[leave_who]) { split_arm[leave_who] = 0; split_leave[leave_who] = 1; }
                        else {
                            split_arm[leave_who] = SDL_GetTicks() + 2000;
                            split_note(leave_who ? "PLAYER 2: AGAIN TO LEAVE THE FIGHT" : "PLAYER 1: AGAIN TO LEAVE THE FIGHT");
                        }
                    }
                    continue;
                }
            }
            if (mode == 1 && !g_net && !g_direct_test && !g_rogue_fight && round_over &&
                ((e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_START && !back_held) ||
                 (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                  (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_KP_ENTER)))) {
                /* After a VS / split-screen round: START (or Enter) is the
                 * rematch the screen offers, on the same stage. Before this
                 * only the --test build's Start did it, so players were stuck
                 * on TIME UP (owner, 2026-12-01). Esc / Back + Start leave. */
                SETUP_FIGHTERS();
                prevs[0] = *P; prevs[1] = *T;
                g_paused = 0;
                g_fight_song_again = 1;
                sfx_ui(SFX_UI_OK);
                continue;
            }
            if (mode == 1 && !g_net && !g_direct_test) {
                const int esc = e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_ESCAPE;
                const int start = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_START && !back_held;
                if (g_paused) {
                    garage_action ga = GA_NONE;
                    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) ga = key_action(e.key.scancode);
                    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                        ga = button_action(e.gbutton.button);
                        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP) ga = GA_UP;
                        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) ga = GA_DOWN;
                    }
                    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) back_held = 0;
                    if (esc || start || ga == GA_CANCEL) { g_paused = 0; sfx_ui(SFX_UI_BACK); }
                    else if (ga == GA_UP || ga == GA_DOWN) { g_pause_sel = (g_pause_sel + (ga == GA_DOWN ? 1 : 2)) % 3; sfx_ui(SFX_UI_CURSOR); }
                    else if (ga == GA_OK && g_pause_sel == 1) {   /* PHOTO MODE: the fight stays paused */
                        sfx_ui(SFX_UI_OK);
                        fcam_photo_open(g_fight_eye, g_fight_look);
                        g_fcam_last_ns = 0;
                    } else if (ga == GA_OK) {
                        g_paused = 0;
                        sfx_ui(SFX_UI_OK);
                        if (g_pause_sel == 2) {
                            if (g_rogue_fight) { if (round_over) rogue_done = 1; else rogue_give_up = 1; }
                            else to_garage = 1;
                        }
                    }
                    continue;
                }
                if ((esc || start) && !round_over) {
                    g_paused = 1; g_pause_sel = 0;
                    sfx_ui(SFX_UI_OK);
                    continue;
                }
            }
            if (mode == 1 && g_rogue_fight) {
                /* A Rogue Arena fight: no test keys. Esc (twice) or Back +
                 * Start gives up, which counts as a loss; after the round,
                 * Enter / A goes on. */
                const int esc = e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_ESCAPE;
                const int pad_quit = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && back_held && e.gbutton.button == SDL_GAMEPAD_BUTTON_START;
                if (esc || pad_quit) {
                    if (round_over) rogue_done = 1;
                    else if (SDL_GetTicks() < give_up_until) rogue_give_up = 1;
                    else give_up_until = SDL_GetTicks() + 2000;
                    if (pad_quit) back_combo = 1;
                    continue;
                }
                if (round_over && ((e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_RETURN) ||
                                   (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && controls_menu_pad(e.gbutton.button) == GA_OK))) {
                    rogue_done = 1;
                    continue;
                }
                if (e.type == SDL_EVENT_KEY_DOWN) {
                    const SDL_Scancode k = e.key.scancode;
                    const int test_key = (k >= SDL_SCANCODE_F2 && k <= SDL_SCANCODE_F8 && k != SDL_SCANCODE_F5) || k == SDL_SCANCODE_F10 || k == SDL_SCANCODE_F11 || k == SDL_SCANCODE_F12 ||
                                         (k >= SDL_SCANCODE_2 && k <= SDL_SCANCODE_8 && k != SDL_SCANCODE_5) ||
                                         k == SDL_SCANCODE_R || k == SDL_SCANCODE_B || k == SDL_SCANCODE_G || k == SDL_SCANCODE_C ||
                                         k == SDL_SCANCODE_L || k == SDL_SCANCODE_H || k == SDL_SCANCODE_T;
                    if (test_key) continue;
                }
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    const int b = e.gbutton.button;
                    if (b == SDL_GAMEPAD_BUTTON_BACK) { back_held = 1; back_combo = 1; continue; }
                    if (back_held || b == SDL_GAMEPAD_BUTTON_START) continue;
                }
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) { back_held = 0; continue; }
            }
            if (mode >= MODE_NET_FIRST && mode <= MODE_NET_LAST) {   /* the network screens */
                garage_action ga = GA_NONE;
                int from_keys = 0;
                if (mode == 2 && e.type == SDL_EVENT_TEXT_INPUT) net_menu_text(&nmenu, e.text.text);
                if (mode == 5 && e.type == SDL_EVENT_TEXT_INPUT) brief_edit_text(&bedit, e.text.text, SDL_GetTicks());
                if (e.type == SDL_EVENT_KEY_DOWN) {
                    from_keys = 1;
                    const SDL_Scancode k = e.key.scancode;
                    const int ctrl = (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
                    if (k == SDL_SCANCODE_V && ctrl) net_paste = 1;
                    if (k == SDL_SCANCODE_C && (ctrl || mode == 3)) net_copy = 1;
                    if (mode == 5) {
                        /* the briefing editor: letters jump in the lists */
                        if (k == SDL_SCANCODE_UP) ga = GA_UP;
                        else if (k == SDL_SCANCODE_DOWN) ga = GA_DOWN;
                        else if (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_PAGEUP) ga = GA_PREV_TAB;
                        else if (k == SDL_SCANCODE_RIGHT || k == SDL_SCANCODE_PAGEDOWN) ga = GA_NEXT_TAB;
                        else if (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) ga = GA_OK;
                        else if (k == SDL_SCANCODE_ESCAPE || k == SDL_SCANCODE_BACKSPACE) ga = GA_CANCEL;
                    } else if (mode == 2 && net_menu_typing(&nmenu)) {
                        /* typing the address: letters are text, not moves */
                        if (k == SDL_SCANCODE_BACKSPACE) net_menu_text(&nmenu, "\b");
                        else if (k == SDL_SCANCODE_UP) ga = GA_UP;
                        else if (k == SDL_SCANCODE_DOWN) ga = GA_DOWN;
                        else if (k == SDL_SCANCODE_LEFT) ga = GA_LEFT;
                        else if (k == SDL_SCANCODE_RIGHT) ga = GA_RIGHT;
                        else if (k == SDL_SCANCODE_RETURN) ga = GA_OK;
                        else if (k == SDL_SCANCODE_ESCAPE) ga = GA_CANCEL;
                    } else {
                        ga = key_action(k);
                    }
                }
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    ga = button_action(e.gbutton.button);
                    if (e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) ga = GA_CANCEL;
                    if (e.gbutton.button == SDL_GAMEPAD_BUTTON_WEST && mode == 3) net_copy = 1;
                }
                if (ga != GA_NONE) net_action = ga, net_action_keys = from_keys;
                continue;
            }
            if (mode == 0) {   /* the garage takes all other input */
                garage_action ga = GA_NONE;
                if (e.type == SDL_EVENT_KEY_DOWN) ga = key_action(e.key.scancode);
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ga = button_action(e.gbutton.button);
                /* Start / T: the garage's own extra button (ASSEMBLY's test
                 * fight, BUILDS' quick load; docs/CHANGELOG.md 2026-12-17) */
                const int start_press = (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_T) ||
                                        (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_START);
                if (start_press && !vpick.open && gui.screen != 0) {
                    const garage_command c = garage_input(&gui, &gdata, GA_START);
                    if (c != GC_NONE) gcmd = c;
                    continue;
                }
                if (vpick.open) {   /* the VERSUS picker / waiting box takes the input */
                    const vs_pick_result r_ = vs_pick_input(&vpick, ga);
                    if (r_ != VP_NONE) vpick_res = r_;
                    continue;
                }
                if (mail_notice_input(ga)) continue;   /* NEW MAIL waits for A */
                if (tips_input(ga)) continue;          /* a first-time tip waits for A (tutorial.h) */
                const garage_command c = garage_input(&gui, &gdata, ga);
                if (c != GC_NONE) gcmd = c;
                continue;
            }
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE && (g_direct_test || g_net || round_over)) {
                if (g_direct_test) running = 0;
                else to_garage = 1;
            }
            if (!g_net && !g_direct_test) {
                /* Offline play: the gameplay controls only, as online. The
                 * test keys and Back + button combinations are only in the
                 * --test build (user, 2026-11-27: they came on by accident).
                 * Back + Start still leaves; Start / Esc pause (above). */
                /* Controllers 3 and 4 (a 3-4 player Rogue Arena co-op): their
                 * players' switch, blade and target, on players 1 and 2's
                 * CLASSIC / DUAL ANALOG layouts; nothing else. */
                {
                    const int xp_ = g_rogue_local > 2 ? extra_pad_of(pads, controls_event_pad(&e)) : -1;
                    if (xp_ >= 0) {
                        if (xp_ < g_rogue_local && !round_over) {
                            if (controls_pressed(&e, xp_ & 1, CT_SWITCH)) switch_pressed[xp_] = 1;
                            if (controls_pressed(&e, xp_ & 1, CT_BLADE)) blade_pressed[xp_] = 1;
                            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK)
                                target_pressed[xp_] = 1;
                        }
                        continue;
                    }
                }
                /* pl_: the player whose pad it is (their CONTROLS layout); who: their fighter */
                const int pl_ = !two_players ? 0 : pads[1] ? (player_of(pads, controls_event_pad(&e), 0) == 1) : 1;
                const int who = pl_ ^ g_split_flip, kb_ = g_split_flip;   /* the keyboard is player 1's */
                if (controls_key_pressed(&e, CK_SWITCH)) switch_pressed[kb_] = 1;
                if (controls_key_pressed(&e, CK_BLADE)) blade_pressed[kb_] = 1;
                if (controls_key_pressed(&e, CK_TARGET)) target_pressed[kb_] = 1;
                if (kb_ < 2 && g_g2p[kb_].on && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F12)
                    g_g2p[kb_].ob = 1;   /* [Gen2] B1: OVER BOOST on the keyboard (player 1's) */
                if (kb_ < 2 && g_g2p[kb_].on && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_Z)
                    g_g2p[kb_].ext = 1;  /* [Gen2] EXTENSION on the keyboard (player 1's) */
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    const int btn = e.gbutton.button;
                    if (btn == SDL_GAMEPAD_BUTTON_BACK) { back_held = 1; back_combo = 0; }
                    else if (back_held) {
                        back_combo = 1;
                        if (btn == SDL_GAMEPAD_BUTTON_START) to_garage = 1;
                    } else if (who < 2 && g_g2p[who].on && btn == gen2_pilot_ob_button(pl_)) {
                        g_g2p[who].ob = 1;   /* [Gen2] B1: OVER BOOST, AC2's R3 (B4: either player's) */
                    } else if (who < 2 && g_g2p[who].on && btn == gen2_pilot_ext_button(pl_)) {
                        g_g2p[who].ext = 1;  /* [Gen2] EXTENSION, AC2's L3 */
                    } else if (modern_of(who)) {   /* SP-MODERN: its own fixed layout */
                        if (btn == SDL_GAMEPAD_BUTTON_NORTH) switch_pressed[who] = 1;
                        if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) cruise_on[who] = !cruise_on[who];
                        if (btn == SDL_GAMEPAD_BUTTON_WEST) quick_pressed[who] = 1;
                        if (btn == SDL_GAMEPAD_BUTTON_RIGHT_STICK) lock_pressed[who] = 1;
                    }
                }
                if (!back_held && !modern_of(who)) {
                    if (controls_pressed(&e, pl_, CT_SWITCH)) switch_pressed[who] = 1;
                    if (controls_pressed(&e, pl_, CT_BLADE)) blade_pressed[who] = 1;
                }
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) {
                    if (!back_combo) target_pressed[who] = 1;   /* a tap on its own switches target */
                    back_held = 0;
                }
                continue;
            }
            if (g_net) {
                /* Online: the gameplay controls only (the keyboard's fixed
                 * keys and the mapped pad buttons), plus Esc / Back + Start
                 * to leave. Every test key (F1-F9, the number keys, the
                 * Back + button combinations) is off. */
                if (controls_key_pressed(&e, CK_SWITCH)) switch_pressed[0] = 1;
                if (controls_key_pressed(&e, CK_BLADE)) blade_pressed[0] = 1;
                if (controls_key_pressed(&e, CK_TARGET)) target_pressed[0] = 1;
                if (ACR_GEN2 && g_net_vs.on[net_info.local & 1] &&   /* [Gen2] B5: your AC2 AC's OVER BOOST (R3, or F12) */
                    ((e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && !back_held && e.gbutton.button == gen2_pilot_ob_button(0)) ||
                     (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F12)))
                    g_net_ob = 1;
                else if (modern_of(net_info.local)) {          /* SP-MODERN: its own fixed layout */
                    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && !back_held) {
                        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_NORTH) switch_pressed[0] = 1;
                        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) cruise_on[0] = !cruise_on[0];
                        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_WEST) quick_pressed[0] = 1;
                        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK) lock_pressed[0] = 1;
                    }
                } else {
                    if (controls_pressed(&e, 0, CT_SWITCH)) switch_pressed[0] = 1;
                    if (controls_pressed(&e, 0, CT_BLADE)) blade_pressed[0] = 1;
                }
                /* Back/Select: a tap switches target; Back + Start leaves. */
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) { back_held = 1; back_combo = 0; }
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_START && back_held) {
                    back_combo = 1;
                    if (g_direct_test) running = 0;
                    else to_garage = 1;
                }
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) {
                    if (!back_combo) target_pressed[0] = 1;
                    back_held = 0;
                }
                continue;
            }
            /* Number keys 1-8 work as F1-F8 (laptop F keys often do other
             * things without Fn). */
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode >= SDL_SCANCODE_1 && e.key.scancode <= SDL_SCANCODE_8)
                e.key.scancode = (SDL_Scancode)(SDL_SCANCODE_F1 + (e.key.scancode - SDL_SCANCODE_1));
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_F1) show_help = !show_help;
            /* F5 / F9 change the same settings as SETTINGS > VIDEO (and save them). */
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F5) {
                g_smooth_anim = !g_smooth_anim;
                g_settings.smooth_anim = g_smooth_anim;
                settings_save();
            }
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && (e.key.scancode == SDL_SCANCODE_F9 || e.key.scancode == SDL_SCANCODE_9)) {
                g_hud_frame = !g_hud_frame;
                g_settings.hud_wide = g_hud_frame == BATTLE_HUD_FRAME_WIDE;
                settings_save();
            }
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F3) g_landing_anim = !g_landing_anim;
            if ((e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F10) ||
                (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && back_held && e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK)) {
                g_gen2_on = !g_gen2_on;   /* Gen 2 opponent look (draw_ac) */
                if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) back_combo = 1;
            }
            if (g_g2p[0].on && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F12)
                g_g2p[0].ob = 1;    /* [Gen2] B1: you fly an AC2 AC: your overboost */
            else if (GEN2_ON() && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F12)
                g_gen2_ob = 1;   /* Gen 2 opponent: overboost (Gen 1 pilots have no button for it) */
            if (GEN2_ON() && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F11)
                gen2_ac_cycle_clip(g_gen2);   /* Gen 2: step through the AC2 motions (keyboard only: pad combos are full) */
            int cycle_ai = 0, toggle_autopilot = 0;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F4) cycle_ai = 1;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F6) toggle_autopilot = 1;
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && back_held && e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP) { cycle_ai = 1; back_combo = 1; }
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && back_held && e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) { toggle_autopilot = 1; back_combo = 1; }
            int toggle_bounds = 0;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F8) toggle_bounds = 1;
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && back_held && e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) { toggle_bounds = 1; back_combo = 1; }
            if (toggle_bounds && g_stage_on) {
                /* Test boundary: out-of-area boxes shrunk to just around the
                 * two starts (box 1 1,500 past them, box 2 500 wider on x and
                 * 500 narrower on z), so the warning and the loss can be
                 * tried on any stage, Green Silo too (it has no boxes of its
                 * own). Pressed again: back to the stage's own boxes. */
                acr_gen1_stage *cs = &g_stage.collision;
                if (g_test_boundary) {
                    g_test_boundary = 0;
                    SDL_memcpy(cs->bound, g_stage.own_bound, sizeof cs->bound);
                    cs->bounds = g_stage.own_bounds;
                } else {
                    g_test_boundary = 1;
                    const int32_t *a = g_stage.start[0], *c = g_stage.start[1];
                    const int32_t x0 = SDL_min(a[0], c[0]) - 1500, x1 = SDL_max(a[0], c[0]) + 1500;
                    const int32_t z0 = SDL_min(a[2], c[2]) - 1500, z1 = SDL_max(a[2], c[2]) + 1500;
                    const acr_gen1_stage_bound bd[3] = {
                        { { -30000, -30000, -30000 }, { 30000, 30000, 30000 }, 0 },
                        { { x0, -30000, z0 }, { x1, 30000, z1 }, 1 },
                        { { x0 - 500, -30000, z0 + 500 }, { x1 + 500, 30000, z1 - 500 }, 2 },
                    };
                    SDL_memcpy(cs->bound, bd, sizeof bd);
                    cs->bounds = 3;
                }
                SETUP_FIGHTERS(); prevs[0] = *P; prevs[1] = *T;
            }
            int toggle_stage = 0;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F7) toggle_stage = 1;
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && back_held && e.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT) { toggle_stage = 1; back_combo = 1; }
            if (toggle_stage) {
                /* Green Silo -> Ocean Platform -> mission map 11 (four-pillar
                 * hall) -> mission map 6 (sea platform, its units drawn) ->
                 * the open test floor -> Green Silo (ACR_STAGE's
                 * stage, if another, goes to the open floor next). A stage
                 * the import lacks is skipped. */
                static const int k_cycle1[] = { 27, 39, 11, 6 };
                /* [Gen2] GEN 2 TEST: Armored Core 2's eight arenas (AC2DATA.BIN 150-157) */
                static const int k_cycle2[] = { 1150, 1151, 1152, 1153, 1154, 1155, 1156, 1157 };
                const int gen2_cycle = ACR_GEN2 && g_gen2_menu;
                const int *k_cycle = gen2_cycle ? k_cycle2 : k_cycle1;
                const int CYCLE = gen2_cycle ? (int)SDL_arraysize(k_cycle2) : (int)SDL_arraysize(k_cycle1);
                int want_id = -1, at = CYCLE;
                if (!g_stage_on) { want_id = k_cycle[0]; at = 0; }
                else
                    for (int k = 0; k < CYCLE; ++k)
                        if (g_stage_id == k_cycle[k]) { at = k + 1; want_id = at < CYCLE ? k_cycle[at] : -1; }
                g_stage_on = 0;
                fight_world(0);
                while (want_id >= 0) {
                    if (stage_ready(want_id)) { g_stage_on = 1; break; }
                    demo_stage tmp;
                    if (demo_stage_load(dir, want_id, &tmp)) {
                        if (g_stage.ok) demo_stage_free(&g_stage);
                        g_stage = tmp; g_test_boundary = 0;
                        g_stage_id = want_id;
                        g_stage_on = 1;
                        break;
                    }
                    ++at;
                    want_id = at < CYCLE ? k_cycle[at] : -1;
                }
                def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
                if (!g_rogue_fight && !g_net) g_test_stage = g_stage_on ? g_stage_id : -1;   /* AC TEST's stage from now on */
                SETUP_FIGHTERS(); prevs[0] = *P; prevs[1] = *T;
            }
            if (cycle_ai) {
                /* still target -> BALANCED ... EVASIVE (-> the --ai-file profile) -> still */
                int next = g_ai_mode == AI_FROM_FILE ? 0 : g_ai_mode + 1;
                if (next >= ACR_GEN1_AI_PRESETS && next != AI_FROM_FILE) next = g_ai_file_ok ? AI_FROM_FILE : 0;
                g_ai_mode = next;
                if (!g_ai_mode) g_autopilot = 0;
                SETUP_FIGHTERS(); prevs[0] = *P; prevs[1] = *T;
            }
            if (toggle_autopilot) {
                g_autopilot = !g_autopilot;
                if (g_autopilot && !g_ai_mode) g_ai_mode = ACR_GEN1_AI_BALANCED;
                SETUP_FIGHTERS(); prevs[0] = *P; prevs[1] = *T;
            }
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_R) {
                SETUP_FIGHTERS(); prevs[0] = *P; prevs[1] = *T;
            }
            if (controls_key_pressed(&e, CK_SWITCH)) switch_pressed[0] = 1;
            if (controls_key_pressed(&e, CK_BLADE)) blade_pressed[0] = 1;
            int toggle_two = 0;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F2) toggle_two = 1;
            int cycle_rate = 0, cycle_slot = -1, toggle_plus = 0, cycle_who = 0, gen2_step = 0;
            /* The blade and the weapon switch, as mapped (CONTROLS page);
             * a trigger can be one too. Which player's controller? */
            if (!back_held && controls_event_pad(&e)) {
                /* which player's controller: their layout (CLASSIC / DUAL ANALOG) decides */
                const int who = !two_players ? 0 : pads[1] ? (player_of(pads, controls_event_pad(&e), 0) == 1) : 1;
                if (!modern_of(who)) {             /* SP-MODERN keeps its own layout */
                    if (controls_pressed(&e, who, CT_BLADE)) blade_pressed[who] = 1;
                    if (controls_pressed(&e, who, CT_SWITCH)) switch_pressed[who] = 1;
                }
            }
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                const int btn = e.gbutton.button;
                cycle_who = !two_players ? 0 : pads[1] ? (player_of(pads, e.gbutton.which, 0) == 1) : 1;
                if (btn == SDL_GAMEPAD_BUTTON_BACK) { back_held = 1; back_combo = 0; }
                if (btn == SDL_GAMEPAD_BUTTON_WEST && back_held) { cycle_slot = SLOT_BOOSTER; back_combo = 1; }
                if (btn == SDL_GAMEPAD_BUTTON_NORTH && back_held) { cycle_slot = SLOT_GEN; back_combo = 1; }
                if (btn == SDL_GAMEPAD_BUTTON_EAST && back_held) { cycle_slot = SLOT_BACK_L; back_combo = 1; }
                if (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER && back_held) { cycle_slot = SLOT_LEGS; back_combo = 1; }
                if (btn == SDL_GAMEPAD_BUTTON_SOUTH && back_held) { toggle_plus = 1; back_combo = 1; }
                if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && back_held) { toggle_two = 1; back_combo = 1; }
                if (btn == SDL_GAMEPAD_BUTTON_RIGHT_STICK && back_held) { g_landing_anim = !g_landing_anim; back_combo = 1; }
                /* [Gen2] GEN 2 TEST: BACK+RB / BACK+X = next / previous AC2 opponent
                 * (the arena's Ravens after the test builds; from the garage those
                 * combos change no parts there) */
                if (ACR_GEN2 && g_gen2_menu && !two_players && back_held &&
                    (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_WEST)) {
                    gen2_step = btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ? 1 : -1;
                    cycle_slot = -1;
                }
                const int pad_who = !two_players ? 0 : pads[1] ? (player_of(pads, e.gbutton.which, 0) == 1) : 1;
                if (pad_who == 0 && g_g2p[0].on && !back_held && btn == gen2_pilot_ob_button(0)) g_g2p[0].ob = 1;   /* [Gen2] B1 */
                else if (pad_who == 0 && g_g2p[0].on && !back_held && btn == gen2_pilot_ext_button(0)) g_g2p[0].ext = 1;   /* [Gen2] */
                else if (modern_of(pad_who) && !back_held) {   /* SP-MODERN: its own fixed layout */
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) cruise_on[pad_who] = !cruise_on[pad_who];   /* boost toggle */
                    if (btn == SDL_GAMEPAD_BUTTON_WEST) quick_pressed[pad_who] = 1;                  /* quick boost */
                    if (btn == SDL_GAMEPAD_BUTTON_RIGHT_STICK) lock_pressed[pad_who] = 1;            /* hard lock */
                    if (btn == SDL_GAMEPAD_BUTTON_NORTH) switch_pressed[pad_who] = 1;                /* switch weapon */
                }
                if (btn == SDL_GAMEPAD_BUTTON_START && back_held && !g_direct_test) { to_garage = 1; back_combo = 1; }
                else if (btn == SDL_GAMEPAD_BUTTON_START) { SETUP_FIGHTERS(); prevs[0] = *P; prevs[1] = *T; }
            }
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) {
                /* A tap on its own switches target (the step rate is on T). */
                if (!back_combo) target_pressed[!two_players ? 0 : pads[1] ? (player_of(pads, e.gbutton.which, 0) == 1) : 1] = 1;
                back_held = 0;
            }
            if (controls_key_pressed(&e, CK_TARGET)) target_pressed[0] = 1;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_T) cycle_rate = 1;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_B) cycle_slot = SLOT_BOOSTER;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_G) cycle_slot = SLOT_GEN;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_C) cycle_slot = SLOT_BACK_L;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_L) cycle_slot = SLOT_LEGS;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_H) toggle_plus = 1;
            if (toggle_plus) {
                human_plus = !human_plus;
                if (!human_plus && ac_data[0].plus_applied) demo_load(dir, parts, &ac_data[0], err, sizeof err);
                REFRESH_FIGHTERS();
                battle.f[0].human_plus = (uint8_t)human_plus;
            }
            if (toggle_two) {
                two_players = !two_players;
                if (two_players && g_g2p[0].on) {   /* [Gen2] B1: one player only: your own AC back */
                    gen2_pilot_off();
                    demo_load(dir, parts, &ac_data[0], err, sizeof err);
                }
                SETUP_FIGHTERS(); prevs[0] = *P; prevs[1] = *T;
            }
            if (e.type == SDL_EVENT_KEY_DOWN) cycle_who = 0;      /* the keyboard is player 1 */
            if (cycle_rate) {
                int idx = 0;
                const int n = (int)(sizeof k_tick_rates / sizeof k_tick_rates[0]);
                for (int i = 0; i < n; ++i) if (k_tick_rates[i] == g_tick_rate) idx = i;
                g_tick_rate = k_tick_rates[(idx + 1) % n];
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                last = SDL_GetTicksNS();
            }
            if (ACR_GEN2 && g_gen2_menu && !two_players && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                (e.key.scancode == SDL_SCANCODE_RIGHTBRACKET || e.key.scancode == SDL_SCANCODE_LEFTBRACKET))
                gen2_step = e.key.scancode == SDL_SCANCODE_RIGHTBRACKET ? 1 : -1;   /* [Gen2] ] / [ */
            if (gen2_step) {   /* [Gen2] GEN 2 TEST: the next AC2 opponent, a fresh round */
                gen2_roster_load(dir);
                const int n_ = gen2_roster_count() > 0 ? gen2_roster_count() : 1;
                g_settings.gen2_opponent = (g_settings.gen2_opponent + gen2_step + n_) % n_;
                settings_save();
                gen2_pick_opponent();
                memcpy(parts2, parts, sizeof parts2);
                gen2_opponent_parts(dir, parts2);
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                last = SDL_GetTicksNS();
                SETUP_FIGHTERS(); prevs[0] = *P; prevs[1] = *T;
            }
            /* From the garage, player 1's parts come from the garage only. */
            if (cycle_slot >= 0 && !(cycle_slot == SLOT_BOOSTER && pp[cycle_who][SLOT_LEGS] >= 27) &&
                (g_direct_test || cycle_who == 1)) {
                /* Each player changes their own build; alone, the target copies yours. */
                next_part(dir, pp[cycle_who], cycle_slot, &ac_data[cycle_who]);
                if (!two_players) {
                    memcpy(parts2, parts, sizeof parts2);
                    gen2_opponent_parts(dir, parts2);   /* [Gen2] its own AC2 weapon */
                    demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                }
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                last = SDL_GetTicksNS();
                REFRESH_FIGHTERS();
                prevs[0] = *P;
                prevs[1] = *T;
            }
        }
        {   /* Testing aid: ACR_SPLIT_LEAVE="2@3000" (player, ms into the fight) leaves for them. */
            static Uint64 fight_at;
            static int left_done;
            const char *sl = SDL_getenv("ACR_SPLIT_LEAVE");
            if (mode != 1 || !g_split_session) fight_at = 0;
            else if (sl) {
                if (!fight_at) { fight_at = SDL_GetTicks(); left_done = 0; }
                const char *at = SDL_strchr(sl, '@');
                if (!left_done && at && SDL_GetTicks() - fight_at > (Uint64)SDL_atoi(at + 1)) {
                    left_done = 1;
                    split_leave[sl[0] == '2'] = 1;
                }
            }
        }
        for (int w = 0; w < 2; ++w) {                        /* w: the player; f: their fighter */
            if (!split_leave[w] || mode != 1) continue;
            const int f = w ^ g_split_flip;
            g_split_left[f] = 1;
            const int other = 1 - f;
            SDL_Log("split screen: player %d left the fight", w + 1);
            if (g_split_left[other]) {                       /* both gone: the fight ends */
                if (g_rogue_fight) rogue_give_up = 1;        /* (a menu fight counts as given up) */
                else split_vs_end = 1;
            } else if (g_split_vs) {                         /* versus: quitting loses the round */
                g_split_left[f] = 0;
                if (!round_over) { round_over = 1; round_result = f ? 1 : 2; }
                g_split_vs_quit_at = SDL_GetTicks();
                split_note(w ? "PLAYER 2 QUIT. PLAYER 1 WINS." : "PLAYER 1 QUIT. PLAYER 2 WINS.");
            } else {                                         /* co-op: out of the fight, the partner goes on */
                g_split_quit_ap[f] = battle.f[f].ap;         /* (their bill is figured from this) */
                battle.f[f].ap = 0;
                split_note(w ? "PLAYER 2 LEFT. PLAYER 1 PLAYS ON." : "PLAYER 1 LEFT. PLAYER 2 PLAYS ON.");
            }
        }
        if (g_split_vs_quit_at && fcam_hides_hud()) g_split_vs_quit_at = SDL_GetTicks();   /* (watching the replay) */
        if (g_split_vs_quit_at && SDL_GetTicks() - g_split_vs_quit_at > 4000) {   /* the result shown: back to the hub */
            g_split_vs_quit_at = 0;
            split_vs_end = 1;
        }
        if (split_vs_end) {   /* versus over: each player back to their own hub (the next frame's top) */
            if (g_g2p[0].on) demo_load(dir, parts, &ac_data[0], err, sizeof err);   /* [Gen2] B4: player 1's own AC again */
            gen2_pilot_off();
            g_r3_overboost = 0;
            g_split_vs = 0;
            two_players = SDL_getenv("ACR_TWO") != NULL;
            g_ai_mode = 0; g_autopilot = 0;
            g_split_left[0] = g_split_left[1] = 0;
            mode = MODE_TWO_GAP;
        }
        {   /* Hub-linked: the partner left the fight. Their notice shows a moment, then back to the hub. */
            static Uint64 hub_left_at_;
            if (mode == 1 && g_net && hub_linked && !hub_coop && net_lost == 2) {
                if (!hub_left_at_) hub_left_at_ = SDL_GetTicks();
                if (SDL_GetTicks() - hub_left_at_ > 3000) to_garage = 1;
            } else hub_left_at_ = 0;
        }
        if (to_garage && g_party) {   /* leaving a big match: the link goes (the others' AI takes the seat) */
            uint8_t bye_[8];
            const int n_ = acr_hr_write_bye(&party_hr, bye_, sizeof bye_);
            for (int k = party_hr.local ? 0 : 1; k < (party_hr.local ? 1 : party_hr.players); ++k)
                net_party_send(party, k, bye_, n_, SDL_GetTicks());
            net_party_close(party);
            party = NULL;
            g_party = 0;
            g_big = 0; g_big_teams = 0;
        }
        if (to_garage && g_net) {
            /* Leaving an online match: back to your own build. Linked from the
             * hub (multiplayer step 3): back to your own hub, the link kept
             * unless the partner is gone; else offline as before. */
            const int partner_quit_ = g_partner_quit_fight;
            g_partner_quit_fight = 0;
            if (hub_linked && net && !net_link_peer_left(net) && net_link_quiet_ms(net, SDL_GetTicks()) < HUB_QUIET_MS) {
                /* Tell the partner we left: the match's goodbye packet (quick,
                 * may be lost) and a 'Q' menu message (sure to arrive). */
                if (!partner_quit_) HUB_TELL_LEFT();
                net_link_touch(net, SDL_GetTicks());
                acr_invite_clear(&hub_inv);
                if (partner_quit_ || net_lost == 2) garage_say(&gui, "PARTNER LEFT THE FIGHT.");
            } else if (hub_linked) {
                HUB_DROP("PARTNER DISCONNECTED.");
            } else {
                net_link_close(net);
                net = NULL;
            }
            g_net = 0; SDL_zeroa(g_net_paint_on);
            gen2_pilot_off();                           /* [Gen2] B5: no AC2 bodies after an online fight */
            g_r3_overboost = 0;
            g_hangar_fighter = 0;
            battle.count = 0;                           /* back to the 1v1 test arena */
            two_players = SDL_getenv("ACR_TWO") != NULL;
            hangar_parts(parts);
            demo_load(dir, parts, &ac_data[0], err, sizeof err);
            memcpy(parts2, parts, sizeof parts2);
            gen2_opponent_parts(dir, parts2);   /* [Gen2] its own AC2 weapon */
            demo_load(dir, parts2, &ac_data[1], err, sizeof err);
            set_rate(&clock, def, g_tick_rate);
            set_rate(&clock, def2, g_tick_rate);
            SETUP_FIGHTERS();
            prevs[0] = *P; prevs[1] = *T;
        }
        if (to_garage) {
            mode = 0; gui.screen = 0;
            if (g_gen2_menu_ai) g_ai_mode = 0;   /* [Gen2] leaving GEN 2 TEST: AC TEST as the settings say again */
            if (g_g2p[0].on) demo_load(dir, parts, &ac_data[0], err, sizeof err);   /* [Gen2] B1: your own AC again */
            g_gen2_menu = g_gen2_menu_ai = 0;
            gen2_pilot_off();
            g_r3_overboost = 0;
            g_gen2_mission_map = -1; g_g2run.on = 0;   /* [Gen2] AC2 MISSIONS over */
        }
        gdata.have_pad = pads[0] != NULL || pads[1] != NULL;
        /* ---- Rogue Arena (rogue.c): its screens, its fights ---- */
        /* Split screen co-op: player 2 (their own save's AC) joins as fighter
         * 1 on player 1's side; the opponent (fight info's fighter 1) moves
         * to fighter 2 and is flown by the AI. Starts beside player 1. */
        #define SPLIT_COOP_JOIN(fi) do {                                                         \
            memcpy(parts_ai[0], (fi)->parts[1], sizeof parts_ai[0]);                             \
            demo_load(dir, parts_ai[0], &ac_data[2], err, sizeof err);                           \
            g_plus_ai[0] = (fi)->plus[1]; g_plus2 = 0;                                           \
            g_paint_on[2] = 1; memcpy(g_paint[2], (fi)->colours[1], sizeof g_paint[2]);          \
            p2_parts(parts2);                                                                    \
            demo_load(dir, parts2, &ac_data[1], err, sizeof err);                                \
            g_paint_on[1] = 1; memcpy(g_paint[1], g_hangar2.colours, sizeof g_paint[1]);         \
            battle.count = 3; two_players = 1;                                                   \
            set_rate(&clock, &ac_data[2].def, g_tick_rate);                                      \
            ac_data[2].def.stage = g_stage_on ? &g_stage.collision : NULL;                       \
        } while (0)
        #define SPLIT_COOP_AI() do {                                                             \
            const acr_gen1_ai_profile p_ = ai_profile(g_ai_mode);                                \
            acr_gen1_ai_init(&g_ai[2], &p_, 0x9abcu + (uint32_t)(++g_ai_round) * 7919u);         \
        } while (0)
        /* Split screen co-op's AI wingmen (docs/WINGMEN.md "Split screen"):
         * after SPLIT_COOP_JOIN, g_split_wings ACR ARENA / DEEP LEAGUE Ravens
         * (a different pick each fight) as fighters SPLIT_WING_FROM.., each with
         * its league build, paint, options, emblem and Human PLUS; an Arena
         * fight (arena_ 1) adds a copy of the opponent for each after them. */
        #define SPLIT_COOP_WINGS_LOAD(arena_, fi) do {                                           \
            g_split_wing_n = 0;                                                                  \
            int n_ = SDL_getenv("ACR_SPLIT_WINGS") ? SDL_atoi(SDL_getenv("ACR_SPLIT_WINGS")) : g_split_wings; \
            n_ = SDL_clamp(n_, 0, PARTNER_WINGS_MAX);                                            \
            int wa_[PARTNER_WINGS_MAX], wd_[PARTNER_WINGS_MAX];                                  \
            const acr_gen1_rogue_foe *wf_[PARTNER_WINGS_MAX];                                    \
            const uint32_t seed_ = SDL_getenv("ACR_SPLIT_WING_SEED") ? (uint32_t)SDL_atoi(SDL_getenv("ACR_SPLIT_WING_SEED")) \
                                                                    : (uint32_t)SDL_GetTicks() * 2654435761u; \
            n_ = n_ ? wingmen_party_pick(seed_, n_, wa_, wd_, wf_) : 0;                          \
            for (int w_ = 0; w_ < n_; ++w_) {                                                    \
                const int k_ = SPLIT_WING_FROM + w_;                                             \
                for (int s_ = 0; s_ < SLOT_COUNT; ++s_) parts_ai[k_ - 2][s_] = wf_[w_]->parts[s_]; \
                demo_load(dir, parts_ai[k_ - 2], &ac_data[k_], err, sizeof err);                \
                g_plus_ai[k_ - 2] = wf_[w_]->ai.rebel;                                           \
                g_paint_on[k_] = 1; memcpy(g_paint[k_], wf_[w_]->colours, sizeof g_paint[k_]);   \
                g_options[k_] = wf_[w_]->options;                                                \
                g_fight_emblem[k_] = emblem_arena(wa_[w_], wd_[w_]);                             \
                g_split_wing_ai[w_] = wf_[w_]->ai;                                               \
                SDL_strlcpy(g_split_wing_ac[w_], wf_[w_]->ac, sizeof g_split_wing_ac[w_]);       \
                SDL_snprintf(g_split_wing_name[w_], sizeof g_split_wing_name[w_], "%s (AI)", wf_[w_]->pilot); \
                if ((arena_)) {   /* a copy of the opponent for this seat */                   \
                    const int c_ = SPLIT_WING_FROM + n_ + w_;                                    \
                    memcpy(parts_ai[c_ - 2], (fi)->parts[1], sizeof parts_ai[c_ - 2]);           \
                    demo_load(dir, parts_ai[c_ - 2], &ac_data[c_], err, sizeof err);            \
                    g_plus_ai[c_ - 2] = (fi)->plus[1];                                           \
                    g_paint_on[c_] = 1; memcpy(g_paint[c_], (fi)->colours[1], sizeof g_paint[c_]); \
                    g_fight_emblem[c_] = g_fight_emblem[1];                                      \
                }                                                                                \
            }                                                                                    \
            g_split_wing_n = n_;                                                                 \
            for (int k_ = SPLIT_WING_FROM; k_ < SPLIT_WING_FROM + n_ * ((arena_) ? 2 : 1); ++k_) { \
                set_rate(&clock, &ac_data[k_].def, g_tick_rate);                                 \
                ac_data[k_].def.stage = g_stage_on ? &g_stage.collision : NULL;                  \
            }                                                                                    \
            battle.count = (uint8_t)(SPLIT_WING_FROM + n_ * ((arena_) ? 2 : 1));                 \
            if (n_) SDL_Log("split screen co-op: %d AI wingm%s: %s%s%s%s", n_, n_ == 1 ? "an" : "en", \
                            g_split_wing_name[0], n_ > 1 ? ", " : "", n_ > 1 ? g_split_wing_name[1] : "", \
                            (arena_) ? " (and a copy of the opponent each)" : "");               \
        } while (0)
        /* ... after SETUP_FIGHTERS: their sides, their AI, beside player 1
         * (right, then left), their names on the intro plates. */
        #define SPLIT_COOP_WINGS_PLACE(arena_) do {                                              \
            const int n_ = g_split_wing_n;                                                       \
            for (int w_ = 0; w_ < n_ * ((arena_) ? 2 : 1); ++w_) {                               \
                const int k_ = SPLIT_WING_FROM + w_;                                             \
                battle.f[k_].team = (uint8_t)(w_ >= n_);                                         \
                if (w_ >= n_) {                                                                  \
                    const acr_gen1_ai_profile p_ = ai_profile(g_ai_mode);                        \
                    acr_gen1_ai_init(&g_ai[k_], &p_, 0x9abcu + (uint32_t)k_ * 977u + (uint32_t)(++g_ai_round) * 7919u); \
                }                                                                                \
            }                                                                                    \
            if ((arena_) && n_) coop_spawn(&battle);   /* the copies in a row at the second start */ \
            for (int w_ = 0; w_ < n_; ++w_) {                                                    \
                const int k_ = SPLIT_WING_FROM + w_;                                             \
                acr_gen1_fighter *f_ = &battle.f[k_];                                            \
                f_->sees_units = 1;   /* it fights the mission's units too */                   \
                const int32_t wy_ = P->y / 64 + (g_rogue_fight == 3 && missions_drop_intro() && !SDL_getenv("ACR_PLAYER_AT") \
                                                 ? MISSION_INTRO_DROP_HEIGHT : 0);   /* (player 1 falls from up there) */ \
                wing_spawn_at(&f_->ac, &ac_data[k_].def, P->x / 64, wy_, P->z / 64, P->yaw, w_ & 1); \
                acr_gen1_ai_init(&g_ai[k_], &g_split_wing_ai[w_], 0x3c3cu + (uint32_t)k_ * 131u + (uint32_t)(++g_ai_round) * 7919u); \
                intro_name(k_, g_split_wing_ac[w_], g_split_wing_name[w_]);                      \
                g_voice.ap_max[k_] = (int32_t)f_->ap;                                            \
            }                                                                                    \
            for (int w_ = n_; (arena_) && w_ < 2 * n_; ++w_) intro_name_pair(SPLIT_WING_FROM + w_, arena_fight_info()->name[1]); \
            for (int k_ = SPLIT_WING_FROM; k_ < acr_gen1_battle_fighters(&battle); ++k_) prevs[k_] = battle.f[k_].ac; \
            if (n_) acr_gen1_battle_retarget(&battle);                                           \
        } while (0)
        #define LOAD_PLAYER_BUILD(src_parts) do {                                                \
            int lpb_[SLOT_COUNT];                                                                \
            memcpy(lpb_, (src_parts), sizeof lpb_);                                              \
            if (demo_load(dir, lpb_, &ac_data[0], err, sizeof err)) memcpy(parts, lpb_, sizeof lpb_); \
        } while (0)
        if (g_rank && mode == 1 && round_over) {
            /* rankings: book the round at once, then the next round or pair */
            rank_round_over(round_result, &battle, round_ms, g_round_start_ms);
            g_rogue_fight = 0;
            SDL_zeroa(g_net_paint_on);
            mode = MODE_ARENA;
            g_rank_go = 1;
        }
        if (mode == 1 && g_rogue_fight && !g_party) {   /* (a big match's co-op mission: no sortie to settle; Esc leaves) */
            if (g_replay_watching && !fcam_hides_hud()) rogue_give_up = 1;   /* a replay file: done watching, back to DATA > REPLAYS */
            if (round_over && !rogue_over_at) rogue_over_at = SDL_GetTicks();
            if (fcam_hides_hud() && rogue_over_at) rogue_over_at = SDL_GetTicks();   /* watching the replay: the result waits */
            if (round_over && SDL_GetTicks() - rogue_over_at > (g_rogue_fight == 3 ? MISSION_END_MS : 4000)) rogue_done = 1;
            if (g_rogue_fight == 6 && script_action() == GA_OK) g_title_quit = 1;   /* key scripts (ACR_TITLE=1) */
            if (g_rogue_fight == 6 && !g_title_film_ms && !ui_transition_holding(SDL_GetTicks()))
                g_title_film_ms = SDL_GetTicks();   /* the film's clock starts once its loading card is down */
            if (g_rogue_fight == 6) {   /* the title's films (title.h): a press, the end of the film; the movie runs on past a KO */
                if (g_title_movie && round_over && !g_title_quit) rogue_done = 0;
                if (g_title_quit || (g_title_film_ms &&
                                     SDL_GetTicks() - g_title_film_ms > (Uint64)(g_title_movie ? TITLE_MOVIE_MS : TITLE_DEMO_MS)))
                    rogue_done = 1;
            }
            /* Testing aid: ACR_ROGUE_AUTOWIN=1 counts every menu fight (Rogue
             * Arena, Arena, missions) as won a moment after it starts
             * (headless screen tests); =lose as lost. ACR_AUTOEND_MS sets the
             * moment (default 1500). */
            static Uint64 autowin_at;
            if (!autowin_at) autowin_at = SDL_GetTicks();
            const char *auto_ = SDL_getenv("ACR_ROGUE_AUTOWIN");
            const Uint64 auto_ms_ = SDL_getenv("ACR_AUTOEND_MS") ? (Uint64)SDL_atoi(SDL_getenv("ACR_AUTOEND_MS")) : 1500;
            const int autowin = auto_ && SDL_GetTicks() - autowin_at > auto_ms_;
            /* Online co-op: the host ends the fight once every step of it is
             * confirmed (rollback can't change it any more) and sends the
             * result; the guest waits for that. Giving up, the other player
             * leaving or a lost connection abandons it (result 0). */
            const rogue_fight *onf = g_rogue_fight == 4 && g_net ? rogue_fight_info() : NULL;
            int net_res = -1, net_d0 = 0, net_d1 = 0;
            if (onf && onf->online) {
                const rogue_command tc = rogue_tick(SDL_GetTicks(), 1);
                {   /* Testing aid: ACR_NET_GIVE_UP="5000@2": the run's player 2 gives up 5 s into an online co-op fight. */
                    const char *gu_ = SDL_getenv("ACR_NET_GIVE_UP");
                    const char *who_ = gu_ ? SDL_strchr(gu_, '@') : NULL;
                    if (gu_ && SDL_GetTicks() - autowin_at > (Uint64)SDL_atoi(gu_) && (!who_ || SDL_atoi(who_ + 1) == onf->net_local + 1))
                        rogue_give_up = 1;
                }
                if (rogue_give_up || tc == RC_NET_CLOSE || net_lost == 2) net_res = 0;
                else if (onf->net_local == 0) {
                    const int sure = net_rb.cur.round_over && net_rb.remote_next >= net_rb.frame;
                    const char *dn = SDL_getenv("ACR_ROGUE_DOWN");
                    if (autowin) { net_res = 1; net_d0 = dn && SDL_strchr(dn, '1') != NULL; net_d1 = dn && SDL_strchr(dn, '2') != NULL; }
                    else if (sure && rogue_over_at && SDL_GetTicks() - rogue_over_at > 4000) {
                        net_res = net_rb.cur.result;
                        net_d0 = battle.f[0].ap <= 0;
                        net_d1 = battle.f[1].ap <= 0;
                    }
                } else if (rogue_coop_net_result(&net_res, &net_d0, &net_d1)) {
                    /* the host's word */
                } else net_res = -1;
                rogue_give_up = rogue_done = 0;
                if (net_res >= 0) {
                    autowin_at = 0;
                    SDL_Log("rogue co-op online: fight over, result %d (the run's player %d here, step %u): %u checks matched%s",
                            net_res, onf->net_local + 1, (unsigned)net_rb.frame, (unsigned)net_rb.checks_ok,
                            net_rb.desync_frame ? ", OUT OF STEP" : "");
                    {
                        const unsigned tr_[2] = { acr_gen1_boon_traits(battle.f[0].weapon, battle.f[0].weapons),
                                                  acr_gen1_boon_traits(battle.f[1].weapon, battle.f[1].weapons) };
                        rogue_bonus_traits(tr_, 2);
                    }
                    rogue_coop_fight_over(net_res, (net_d0 ? 1u : 0u) | (net_d1 ? 2u : 0u));
                    battle.count = 0;
                    SDL_zeroa(g_plus_ai);
                    two_players = SDL_getenv("ACR_TWO") != NULL;
                    g_paint_on[0] = g_paint_on[1] = g_paint_on[2] = g_paint_on[3] = 0;
                    g_rogue_fight = 0;
                    g_round_start_ms = ROUND_MS; g_round_clock = 1;
                    g_ai_mode = 0; g_autopilot = 0; g_plus2 = 0; human_plus = 0;
                    rogue_over_at = 0;
                    g_net = 0; SDL_zeroa(g_net_paint_on);                         /* the link stays open for the menus */
                    g_tick_rate = net_rate_was;
                    if (!rogue_coop_online() && hub_rogue_net) rogue_net_over = 1;   /* (from the hubs: the link stays) */
                    else if (!rogue_coop_online() && net) { net_link_close(net); net = NULL; }
                    mode = MODE_ROGUE;
                }
            }
            if (hub_coop && g_net) {
                /* Online co-op from the hub (multiplayer step 3): both PCs run the
                 * same match, so each settles once the end is confirmed (no
                 * step of it can change), on its own save with its own AC's
                 * AP and ammo. Giving up is a loss here and tells the partner;
                 * the partner leaving abandons the fight (nothing booked). */
                const int me_ = net_info.local;
                const int sure_ = net_rb.cur.round_over && net_rb.remote_next >= net_rb.frame;
                const int gone_ = !net || net_link_peer_left(net) || net_link_quiet_ms(net, SDL_GetTicks()) > HUB_QUIET_MS;
                int res_ = -1, booked_ = 1;
                if (autowin) res_ = SDL_strcmp(auto_, "lose") ? 1 : 2;
                else if (rogue_give_up) { res_ = 2; HUB_TELL_LEFT(); }
                else if (sure_ && rogue_over_at && SDL_GetTicks() - rogue_over_at > 4000) res_ = net_rb.cur.result == 1 ? 1 : 2;
                else if (net_lost == 2 || gone_) {
                    if (!hub_left_at) hub_left_at = SDL_GetTicks();
                    if (SDL_GetTicks() - hub_left_at > 3000) { res_ = 0; booked_ = 0; }
                }
                rogue_give_up = rogue_done = 0;
                if (res_ >= 0) {
                    autowin_at = 0;
                    const int arena_ = hub_coop == 2;
                    const hub_coop_setup *cs_ = hub_coop_mine ? &hub_mine : &hub_theirs;
                    career_fight_facts(battle.f[me_].ap, battle.f[me_].ap_max);
                    const int bonus_ = (battle.mission.flags & ACR_GEN1_MISSION_BONUS) != 0;
                    int to_ = 0;
                    char note_[96] = "";
                    if (!booked_) SDL_strlcpy(note_, "PARTNER LEFT: THE FIGHT DOESN'T COUNT.", sizeof note_);
                    else if (!arena_) {
                        missions_set_together(1);
                        missions_set_kills(acr_gen1_battle_fighter_kills(&battle, 0));
                        { int en_ = 0, dn_ = 0; acr_gen1_battle_enemy_tally(&battle, 0, &en_, &dn_);
                          missions_set_tally((int)(battle.tick_count / 22), en_, dn_); }   /* mission grades */
                        missions_set_time(g_round_clock ? (int)(g_round_start_ms - round_ms) : 0);
                        missions_set_fight_ms(g_fight_ms);
                        if (missions_fight_over(res_, battle.f[me_].ap, battle.f[me_].ap_max,
                                                acr_gen1_mission_ammo_cost(&battle.f[me_]), bonus_)) hangar_autosave();
                        hangar_touched();
                        to_ = MODE_MISSIONS;
                    } else if (hub_coop_mine) {
                        if (arena_fight_over(res_)) hangar_autosave();
                        hangar_touched();
                        to_ = MODE_ARENA;
                    } else {
                        arena_result_remote(&g_hangar, cs_->arena, cs_->foe, res_, cs_->paid, note_, sizeof note_);
                        hangar_autosave();
                        hangar_touched();
                    }
                    SDL_Log("netplay: hub: co-op %s %s", arena_ ? "arena" : "mission", !booked_ ? "abandoned" : res_ == 1 ? "won" : "lost");
                    battle.count = 0;
                    SDL_zeroa(g_plus_ai);
                    two_players = SDL_getenv("ACR_TWO") != NULL;
                    g_paint_on[0] = g_paint_on[1] = g_paint_on[2] = g_paint_on[3] = 0;
                    g_net = 0; SDL_zeroa(g_net_paint_on);
                    SDL_zero(g_fight_emblem);
                    g_rogue_fight = 0;
                    g_round_start_ms = ROUND_MS; g_round_clock = 1;
                    g_ai_mode = 0; g_autopilot = 0; g_plus2 = 0; human_plus = 0;
                    g_tick_rate = net_rate_was;
                    g_hangar_fighter = 0;
                    g_coop_behind = 0;
                    g_partner_quit_fight = 0;
                    hub_coop = 0;
                    hub_left_at = 0;
                    rogue_over_at = 0;
                    {
                        int f_[SLOT_COUNT];
                        hangar_parts(f_);
                        LOAD_PLAYER_BUILD(f_);
                        memcpy(parts2, f_, sizeof parts2);
                        demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                    }
                    if (gone_) HUB_DROP("PARTNER DISCONNECTED.");
                    else { net_link_touch(net, SDL_GetTicks()); acr_invite_clear(&hub_inv); garage_set_partner_offer(0); }
                    mode = to_;
                    if (mode == 0) gui.screen = 0;
                    if (note_[0]) garage_say(&gui, note_);
                }
            }
            if (!hub_coop && !(onf && onf->online) && (rogue_give_up || rogue_done || autowin)) {
                autowin_at = 0;
                const int res_ = autowin ? (SDL_strcmp(auto_, "lose") ? 1 : 2) : rogue_give_up || !round_over ? 2 : round_result;
                career_fight_facts(battle.f[0].ap, battle.f[0].ap_max);   /* the pilot career's AP left (career.h) */
                if (autowin) ai_pilot_fight_forced_end(res_);   /* testing (ACR_AIPILOT_TEST): the switch's result counts */
                const int was_arena_ = g_rogue_fight == 2, was_mission_ = g_rogue_fight == 3;
                /* Split screen co-op: each player's own result on their own
                 * save. A player who quit failed / lost; their bill is from
                 * their AP when they quit. */
                const int coop_ = (was_arena_ || was_mission_) && g_split_coop;
                const int res1_ = coop_ && g_split_left[0] ? 2 : res_;
                const int bonus_ = (battle.mission.flags & ACR_GEN1_MISSION_BONUS) != 0;
                if (coop_) {
                    const int res2_ = g_split_left[1] ? 2 : res_;
                    p2_ensure();
                    p2_swap();                                   /* player 2's save in g_hangar */
                    if (was_mission_)
                        missions_settle_other(&g_hangar, res2_, g_split_left[1] ? g_split_quit_ap[1] : battle.f[1].ap,
                                              battle.f[1].ap_max, acr_gen1_mission_ammo_cost(&battle.f[1]), bonus_);
                    else arena_result_other(&g_hangar, res2_);
                    hangar_autosave();                           /* (player 2's save always saves itself) */
                    p2_swap();
                    SDL_Log("split screen co-op: player %d %s", g_split_flip ? 1 : 2, res2_ == 1 ? "won" : "lost");   /* (the partner's save) */
                }
                if (was_mission_) {
                    /* The income and expense report: the player's AP and the
                     * rounds fired are what the bill is figured from. */
                    missions_set_together(coop_);
                    missions_set_kills(acr_gen1_battle_fighter_kills(&battle, 0));
                        { int en_ = 0, dn_ = 0; acr_gen1_battle_enemy_tally(&battle, 0, &en_, &dn_);
                          missions_set_tally((int)(battle.tick_count / 22), en_, dn_); }   /* mission grades */
                    missions_set_time(g_round_clock ? (int)(g_round_start_ms - round_ms) : 0);
                    missions_set_fight_ms(g_fight_ms);
                    const int wslot_ = wingmen_slot();
                    const int wkills_ = wing_kills(&battle, wslot_), wdown_ = wslot_ >= 0 && battle.f[wslot_].ap <= 0;
                    if (missions_fight_over(res1_, coop_ && g_split_left[0] ? g_split_quit_ap[0] : battle.f[0].ap, battle.f[0].ap_max,
                                            acr_gen1_mission_ammo_cost(&battle.f[0]), bonus_))
                        hangar_autosave();
                    wingmen_after(res1_ == 1, wkills_, wdown_);   /* the Raven's record with you (none flew: nothing) */
                    if (wslot_ >= 0) {
                        g_fight_emblem[wslot_] = 0; g_paint_on[wslot_] = 0;
                        if (wslot_ == 1) g_plus2 = 0; else g_plus_ai[wslot_ - 2] = 0;
                    }
                    hangar_touched();   /* auto save off: any result is a change */
                    if (!g_split_coop) battle.count = 0;   /* a solo MoA mission flew with count 1 */
                } else if (was_arena_) {
                    if (!g_net) g_net_paint_on[1] = 0;   /* a community build's paint (above) */
                    if (arena_fight_over(res1_)) hangar_autosave();
                    if (!g_split_coop && missions_arena_done(arena_moa_rank(), arena_take_first_moa_win())) hangar_autosave();   /* MoA chapters 14-20 */
                    hangar_touched();   /* auto save off: a loss changes the record too */
                }
                if ((was_arena_ || was_mission_) && g_split_coop) {   /* split screen co-op: back to two fighters */
                    battle.count = 0;
                    SDL_zeroa(g_plus_ai);
                    two_players = SDL_getenv("ACR_TWO") != NULL;
                    g_paint_on[2] = g_paint_on[3] = 0;
                    for (int k_ = SPLIT_WING_FROM; k_ < SPLIT_WING_FROM + 2 * PARTNER_WINGS_MAX; ++k_) {   /* the AI wingmen, the copies */
                        g_paint_on[k_] = 0; g_fight_emblem[k_] = 0; g_options[k_] = 0;
                    }
                    g_split_wing_n = 0;
                }
                else if (g_rogue_fight == 4) {
                    /* Co-op: who was destroyed decides the rejoin choice. */
                    /* ACR_ROGUE_DOWN=1 / 2 (testing, with ACR_ROGUE_AUTOWIN): that player counts as destroyed. */
                    const char *dn_ = SDL_getenv("ACR_ROGUE_DOWN");
                    const int hu_ = g_rogue_local;
                    unsigned tr_[ROGUE_PLAYERS_MAX], down_ = 0;
                    for (int p_ = 0; p_ < hu_; ++p_) {
                        tr_[p_] = acr_gen1_boon_traits(battle.f[p_].weapon, battle.f[p_].weapons);
                        const int d_ = autowin ? dn_ && SDL_strchr(dn_, '1' + p_) != NULL : battle.f[p_].ap <= 0;
                        if (d_) down_ |= 1u << p_;
                    }
                    rogue_bonus_traits(tr_, hu_);
                    if (g_rogue_ffa) {
                        /* the free-for-all: the one standing first, then the last down, ... */
                        uint8_t order_[ROGUE_PLAYERS_MAX] = { 0 };
                        int n_ = 0, standing_ = -1;
                        for (int p_ = 0; p_ < hu_; ++p_) if (battle.f[p_].ap > 0) standing_ = p_;
                        if (autowin) standing_ = 0;
                        if (standing_ >= 0) order_[n_++] = (uint8_t)standing_;
                        for (int seq_ = g_downs; seq_ >= 1; --seq_)                  /* the latest down first */
                            for (int p_ = 0; p_ < hu_; ++p_)
                                if (p_ != standing_ && g_down_at[p_] == seq_) order_[n_++] = (uint8_t)p_;
                        for (int p_ = 0; p_ < hu_ && n_ < hu_; ++p_) {             /* anyone not placed yet */
                            int dup_ = 0;
                            for (int j_ = 0; j_ < n_; ++j_) dup_ |= order_[j_] == p_;
                            if (!dup_) order_[n_++] = (uint8_t)p_;
                        }
                        SDL_Log("rogue arena co-op: free-for-all over, %s", standing_ >= 0 ? "a winner" : "a draw");
                        rogue_coop_ffa_over(order_, standing_ < 0);
                    } else rogue_coop_fight_over(res_, down_);
                    battle.count = 0;
                    SDL_zeroa(g_plus_ai);
                    two_players = SDL_getenv("ACR_TWO") != NULL;
                    for (int k_ = 2; k_ < ACR_GEN1_MAX_FIGHTERS; ++k_) g_paint_on[k_] = 0;
                    g_rogue_local = 2;
                    g_rogue_ffa = 0;
                    pads_close_extra(pads);
                } else if (g_rogue_fight == 7) {   /* QUICK MATCH's AI fill-in: nothing booked, back to NETWORK */
                    SDL_Log("quick match: AI fight over, result %d (nothing booked)", res_);
                    net_menu_say(&nmenu, quick_result_line(g_quick_fight, res_));
                    battle.count = 0;
                    for (int k_ = 1; k_ < ACR_GEN1_MAX_FIGHTERS; ++k_) g_paint_on[k_] = 0;
                } else if (g_rogue_fight == 6) {   /* the title's films: nothing booked, back to the title */
                    SDL_Log("title: the %s ended (%s)", g_title_movie ? "movie" : "demo", g_title_quit ? "a press" : "its end");
                } else if (g_rogue_fight == 5 && g_replay_watching) {   /* a replay file watched: nothing booked */
                    g_replay_watching = 0;
                    if (g_replay_units) {   /* a mission's: its units go, the mission as it was */
                        g_replay_units = 0;
                        missions_replay_done();
                        battle.units = 0;
                        battle.mission.spec = NULL;
                        battle.mission.sections = NULL;
                        battle.eac = NULL;
                        battle.eac_w = NULL;
                    }
                    SDL_zeroa(g_net_paint_on);
                    intro_clear_names();
                    battle.count = 0;
                    two_players = SDL_getenv("ACR_TWO") != NULL;
                    fight_world(0);   /* (the map side back to the setting) */
                    replay_list_refresh(&g_rlist);
                } else if (g_rogue_fight == 5) {   /* SPAR: a line on the SPAR page, nothing booked */
                    if (g_spar_back == MODE_AC1WB) ac1wb_test_over(&wbui, res_);   /* the AC1 workbench's TEST FIGHT */
                    else ai_pilot_spar_over(&aui, res_);
                    g_net_paint_on[1] = 0;
                } else {
                    {
                        const unsigned tr_[1] = { acr_gen1_boon_traits(battle.f[0].weapon, battle.f[0].weapons) };
                        rogue_bonus_traits(tr_, 1);
                    }
                    rogue_fight_over(res_);
                    if (battle.count) {   /* a solo bonus round flew 3 */
                        battle.count = 0;
                        SDL_zeroa(g_plus_ai);
                        g_paint_on[2] = 0;
                    }
                }
                g_team1_from = 2;
                const int was_spar_ = g_rogue_fight == 5, was_title_ = g_rogue_fight == 6, was_quick_ = g_rogue_fight == 7;
                g_quick_fight = 0;
                const int title_logo_up_ = was_title_ && g_title_movie && !g_title_quit;   /* the movie ran to its logo */
                g_rogue_fight = 0;
                g_title_movie = 0; g_title_quit = 0; g_title_film_ms = 0;
                g_gen2_arena = 0;   /* [Gen2] */
                if (g_g2p[0].on) {   /* [Gen2] B3: your own Gen 1 AC again */
                    demo_load(dir, parts, &ac_data[0], err, sizeof err);
                    gen2_pilot_off();
                    g_r3_overboost = 0;
                }
                g_round_start_ms = ROUND_MS; g_round_clock = 1;
                g_ai_mode = 0; g_autopilot = 0; g_plus2 = 0; human_plus = 0;
                g_paint_on[0] = g_paint_on[1] = 0;
                rogue_over_at = 0;
                mode = was_quick_ ? 2 : was_title_ ? MODE_TITLE : was_spar_ ? g_spar_back : was_mission_ ? MODE_MISSIONS : was_arena_ ? MODE_ARENA : MODE_ROGUE;
                if (was_title_) { title_open(SDL_GetTicks(), title_logo_up_); g_options[0] = g_options[1] = g_hangar.options; }
                if (g_split_session && g_split_left[0]) {
                    /* The picker left (the fight ran on their save): both back to their hubs. */
                    g_split_coop = 0;
                    g_split_left[0] = g_split_left[1] = 0;
                    mode = MODE_TWO_GAP;
                } else if (g_split_session && g_split_left[1]) {
                    g_split_coop = 0;                           /* the partner left: the picker went on alone */
                    g_split_left[1] = 0;
                }
                if (was_arena_ || was_mission_ || was_spar_ || was_title_ || was_quick_) {   /* the garage's own AC again (paint off) */
                    int f_[SLOT_COUNT];
                    hangar_parts(f_);
                    LOAD_PLAYER_BUILD(f_);
                }
            }
        }
        /* SETTINGS > RE-IMPORT DISC: the picked disc is imported over the old
         * import (files are overwritten, the saves live elsewhere and stay).
         * Everything was loaded from the old import at start, so the game
         * then closes and the next start loads the new one. */
        if (g_emblem_picking) {   /* EMBLEM > ADD: the picked PNG */
            char picked[2048];
            const int pick = disc_pick_poll(picked, sizeof picked);
            if (pick) g_emblem_picking = 0;
            if (pick == 1) {
                disc_pick_file keep;
                char local[1200], why[600] = "";
                if (disc_pick_local(picked, &keep, local, sizeof local, why, sizeof why)) {
                    if (garage_emblem_add(&gui, &gdata, local) == GC_CHANGED) hangar_autosave();
                    disc_pick_close(&keep);
                } else garage_say(&gui, "THE PICTURE COULD NOT BE OPENED.");
                last = SDL_GetTicksNS();
            }
        }
        if (g_reimport_picking) {
            char picked[2048];
            const int pick = disc_pick_poll(picked, sizeof picked);
            if (pick) g_reimport_picking = 0;
            if (pick == 1) {
                disc_pick_file keep;
                char local[1200], why[600] = "";
                if (disc_pick_local(picked, &keep, local, sizeof local, why, sizeof why)) {
                    const int kind = import_disc(window, local, dir, why, sizeof why);
                    disc_pick_close(&keep);
                    if (kind == 3) {   /* AC1: only its ranking, beside the rest (nothing to restart) */
                        ac1wb_reload();
                        garage_say(&gui, "ARMORED CORE (AC1)'S RAVEN RANKING IMPORTED.");
                    } else if (kind) {
                        show_message(window, kind == 2 ? "PROJECT PHANTASMA RE-IMPORTED.\n\nYOUR SAVES ARE KEPT.\n\nTHE GAME WILL NOW CLOSE: START IT AGAIN."
                                           : kind == 4 ? "ANOTHER AGE'S NEW PARTS IMPORTED.\n\nTHEY ARE IN THE GEN 2 GARAGE'S SHOP.\n\nTHE GAME WILL NOW CLOSE: START IT AGAIN."
                                                       : "MASTER OF ARENA RE-IMPORTED.\n\nYOUR SAVES ARE KEPT.\n\nTHE GAME WILL NOW CLOSE: START IT AGAIN.");
                        SDL_Delay(4000);
                        running = 0;
                    } else {
                        SDL_Log("re-import: %s", why);
                        garage_say(&gui, "THE DISC COULD NOT BE IMPORTED. THE OLD IMPORT IS STILL USED.");
                    }
                } else garage_say(&gui, "THE DISC COULD NOT BE OPENED.");
                last = SDL_GetTicksNS();
            }
        }
        if (mode == MODE_ARENA || mode == MODE_MISSIONS) {
            /* Split screen co-op: confirming a fight asks about player 2 first. */
            arena_partner_gate((g_split_session || HUB_ON()) && !g_net);
            arena_set_gen2_ok(!g_split_session && !HUB_ON() && !g_net && !g_hubs2);   /* [Gen2] AC2 ARENA: one player */
            arena_set_gen2_pilot(ACR_GEN2 && g_settings.gen2_pilot != 0);   /* [Gen2] B3: in your Gen 2 garage AC */
            missions_partner_gate((g_split_session || HUB_ON()) && !g_net);
            if (pgate.open && pgate.online) {
                /* Online: only this PC's player answers here; the partner's yes is their JOIN. */
                partner_result r_ = partner_gate_input(&pgate, 0, pad_direction(pads[0], SDL_GetTicks()));
                if (r_ == PG_NONE) r_ = partner_gate_input(&pgate, 0, script_action());
                if (r_ != PG_NONE) pgr = r_;
            } else if (pgate.open) {
                const Uint64 now_ = SDL_GetTicks();
                partner_result r_ = partner_gate_input(&pgate, 0, pad_direction_at(pads[1] ? pads[0] : NULL, now_, 1));
                if (r_ == PG_NONE) r_ = partner_gate_input(&pgate, 1, pad_direction_at(p2_pad(pads), now_, 2));
                if (r_ == PG_NONE) { const garage_action ds_ = script_action(); r_ = partner_gate_input(&pgate, g_script_who, ds_); }
                if (r_ != PG_NONE) pgr = r_;
            }
            if (hub2_together == g_hub_side + 1 && g_hubs2) {   /* two hubs: the partner said READY to our fight */
                hub2_together = 0;
                if (pgate.open) {
                    pgate.open = 0; pgr = PG_TOGETHER; g_split_session = 1;
                    g_split_flip = g_hub_side == 1;   /* player 2 picked: their frame, their save leads */
                }
            }
            if (pgate.open) g_split_wings = pgate.wings;
            if (pgr == PG_TOGETHER) {   /* player 2 in (a quick join if they sat out) */
                p2_ensure();
                g_split_left[1] = 0;
                g_split_coop = 1;
            }
            if (pgr == PG_SOLO) g_split_coop = 0;   /* player 2 sits this one out */
            /* Online: WAIT FOR PARTNER picked: our build, the fight, then the invite. */
            if (HUB_ON() && pgate.open && pgate.online && pgate.waiting && !hub_offered) {
                const int arena_ = mode == MODE_ARENA;
                SDL_zero(hub_mine);
                hub_mine.kind = (uint8_t)(arena_ ? ACR_INVITE_ARENA : ACR_INVITE_MISSION);
                hub_mine.f = arena_ ? *arena_fight_info() : *missions_fight_info();
                hub_mine.round_ms = arena_ ? arena_round_ms() : missions_round_ms();
                hub_mine.arena = -1;
                hub_mine.foe = arena_ ? arena_fight_foe(&hub_mine.arena) : -1;
                hub_mine.paid = arena_ ? arena_fight_paid() : 0;
                hub_mine.variant = arena_ ? 0 : missions_variant();
                if (!arena_) SDL_strlcpy(hub_mine.mission, missions_fly_id(), sizeof hub_mine.mission);
                HUB_SEND_BUILD();
                {
                    static uint8_t fm_[1 + sizeof(hub_coop_setup)];
                    fm_[0] = 'F';
                    memcpy(fm_ + 1, &hub_mine, sizeof hub_mine);
                    HUB_SEND(fm_, (int)sizeof fm_);
                }
                char label_[ACR_INVITE_LABEL];
                if (arena_) SDL_snprintf(label_, sizeof label_, "ARENA 2V2: %s", hub_mine.f.name[1]);
                else SDL_snprintf(label_, sizeof label_, "MISSION %s", hub_mine.mission);
                uint8_t out_[ACR_INVITE_MSG_MAX];
                HUB_SEND(out_, acr_invite_offer_send(&hub_inv, (acr_invite_kind)hub_mine.kind, 0, 0, label_, out_));
                hub_offered = 1;
                SDL_Log("netplay: hub: offered %s", label_);
            }
            if (hub_offered && !(pgate.open && pgate.waiting) && !hub_coop_go) {   /* stopped waiting (B) or went solo */
                uint8_t out_[ACR_INVITE_MSG_MAX];
                HUB_SEND(out_, acr_invite_cancel(&hub_inv, out_));
                hub_offered = 0;
            }
        }
        if (mode == MODE_ARENA) {
            garage_action d = pgate.open ? GA_NONE : pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE && !pgate.open) d = script_action();
            if (d != GA_NONE && !tips_input(d)) { const arena_command c = arena_input(d); if (c != AC_NONE) acmd = c; }
            if (acmd == AC_READY) hub_ready_req = 1;   /* the pinned listing (step 4): joined below */
            if (acmd == AC_PARTNER) {
                partner_gate_open(&pgate, HUB_ON() ? 1 : 0, hub_linked ? "ARENA FIGHT (2V2)" : "ARENA FIGHT");
                pgate.wings = g_split_wings;   /* split screen's AI WINGMEN row, as last set */
                pgate.online = HUB_ON();
                pgate.local = g_hubs2;
            }
            if (pgr == PG_TOGETHER || pgr == PG_SOLO) arena_go();
            if (acmd == AC_LEAVE) { mode = 0; gui.screen = 0; g_split_coop = 0; }
            if (acmd == AC_IMPORT_PP) { disc_pick_open(window); g_pp_picking = 1; }
            if (g_pp_picking) {
                char picked[2048];
                const int pick = disc_pick_poll(picked, sizeof picked);
                if (pick) g_pp_picking = 0;
                if (pick == 1) {
                    disc_pick_file keep;
                    char local[1200], why[512] = "";
                    if (disc_pick_local(picked, &keep, local, sizeof local, why, sizeof why)) {
                        add_phantasma(window, local, dir);
                        disc_pick_close(&keep);
                    } else arena_say("THE DISC COULD NOT BE OPENED.");
                    last = SDL_GetTicksNS();
                }
            }
            int rank_start_ = 0;
            if (g_rank_go) {   /* community rankings: the next round, or the next pair */
                g_rank_go = 0;
                if (rank_prepare_round()) rank_start_ = 1;
                else { printf("RANK-DONE\n"); fflush(stdout); running = 0; }
            }
            if (acmd == AC_FIGHT || arena_vs_due() || rank_start_) {
                /* After the VS screen: the garage's AC against the opponent,
                 * flown by its own pilot, on the stage and with the timer
                 * picked on the ARENA screen. */
                const rogue_fight *af = arena_fight_info();
                const int g2_ = ACR_GEN2 && !rank_start_ ? arena_fight_gen2() : -1;   /* [Gen2] an AC2 ARENA Raven */
                memcpy(g_fight_emblem, af->emblem, sizeof af->emblem);
                /* [Gen2] B3: fighter 0 marked as your Gen 2 garage AC: your Gen 1 build underneath (below) */
                const int g2p_ = ACR_GEN2 && g2_ >= 0 && af->parts[0][0] == GEN2_FOE_MARK;
                if (!g2p_) LOAD_PLAYER_BUILD(af->parts[0]);
                else {
                    int hp_[SLOT_COUNT];
                    hangar_parts(hp_);
                    LOAD_PLAYER_BUILD(hp_);
                }
                /* [Gen2] an AC2 Raven stands on your own Gen 1 build underneath, as in GEN 2 TEST */
                memcpy(parts2, g2p_ ? parts : af->parts[g2_ >= 0 ? 0 : 1], sizeof parts2);
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                /* the opponent's own colours; the player's AC keeps its CHANGE COLOR paint */
                g_paint_on[0] = 0;
                g_paint_on[1] = 1; memcpy(g_paint[1], af->colours[1], sizeof g_paint[1]);
                /* a Community Arena build: its whole paint (the online path's
                 * per-part colours; cleared when the fight ends). Split screen
                 * co-op moves fighter 1 to player 2, so not there. */
                if (!g_net) g_net_paint_on[1] = !g_split_coop && arena_fight_paint(g_net_paint[1]);
                g_rogue_prof = af->ai;
                g_ai_mode = AI_ROGUE; g_autopilot = 0; two_players = 0;
                human_plus = 0; g_plus2 = af->plus[1];
                fight_world(0);
                if (rank_start_) {
                    /* rankings: both ACs flown by the community pilot, whatever
                     * this PC's settings say, on the stage as the disc has it */
                    g_autopilot = 1;
                    demo_stage_mirror = 0;
                    acr_gen1_ai_set_options(ACR_GEN1_BRAIN_UTILITY, ACR_GEN1_STYLE_NATIVE);
                    g_net_paint_on[1] = 0;
                }
                if (!stage_ready(af->stage)) {
                    demo_stage tmp;
                    if (demo_stage_load(dir, af->stage, &tmp)) {
                        if (g_stage.ok) demo_stage_free(&g_stage);
                        g_stage = tmp; g_test_boundary = 0;
                        g_stage_id = af->stage;
                    }
                }
                g_stage_on = stage_ready(af->stage);
                def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
                const int32_t limit_ = rank_start_ ? ROUND_MS : arena_round_ms();   /* rankings: VS mode's two minutes */
                g_round_clock = limit_ > 0;
                g_round_start_ms = limit_ > 0 ? limit_ : ROUND_MS;
                g_rogue_fight = 2;
                g_gen2_arena = g2_ >= 0;
                if (g_gen2_arena) {
                    /* [Gen2] AC2 ARENA: the Raven moves, drains, overheats and takes
                     * hits as its AC2 self, fires its own AC2 weapons, and its own
                     * pilot (ai.toml, in af->ai) flies it */
                    gen2_roster_load(dir);
                    gen2_roster_select(g2_);
                    g_gen2 = gen2_ac_load(dir);
                    g_gen2_link_ok = 0;
                    g_gen2_link.synced = 0;
                    gen2_opponent_parts(dir, parts2);
                    demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                    g_paint_on[1] = 0;
                    SDL_Log("arena: AC2 ARENA fight against %s", gen2_roster_name(g2_));
                    /* [Gen2] B3: you fly your GEN 2 GARAGE AC (as GEN 2 TEST's GEN 2 PILOT):
                     * AC2's buttons, R3 OVER BOOST, its own weapons, AP and FCS, the AC2 HUD */
                    gen2_pilot_off();
                    gen2_pilot_pick(0);
                    g_g2p[0].on = g2p_ && GEN2_PILOT_ON();
                    if (g_g2p[0].on) {
                        int pp_[SLOT_COUNT];
                        memcpy(pp_, parts, sizeof pp_);
                        gen2_pilot_parts(0, dir, pp_);
                        demo_load(dir, pp_, &ac_data[0], err, sizeof err);
                        g_paint_on[0] = 0;
                        SDL_Log("arena: you fly your Gen 2 AC (%s)", g_g2p[0].file_ok ? g_g2p[0].file.name : "the test AC");
                    }
                }
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                if (g_split_coop) { SPLIT_COOP_JOIN(af); SPLIT_COOP_WINGS_LOAD(1, af); }
                /* the intro (not for the rankings' headless fights) */
                g_intro_arm = !rank_start_ && !g_rank && intro_wanted();
                g_intro_mode = arena_fight_kind() == 2 ? "GHOST MATCH" : "ARENA MATCH";   /* Community Arena: an AI ghost (2026-12-16) */
                intro_clear_names();
                for (int k_ = 0; k_ < 4; ++k_) intro_name_pair(k_, af->name[k_]);   /* rogue_fight holds 4 */
                if (rank_start_) {   /* rankings: the models now, and every muzzle from the standing model (as online) */
                    refresh_model(0, dir, parts, ac_data[0].model);
                    refresh_model(1, dir, parts2, ac_data[1].model);
                    net_weapon_muzzles(0, &ac_data[0]);
                    net_weapon_muzzles(1, &ac_data[1]);
                }
                SETUP_FIGHTERS();
                if (g_split_coop) { SPLIT_COOP_AI(); SPLIT_COOP_WINGS_PLACE(1); }
                for (int k_ = 0; rank_start_ && k_ < 2; ++k_) {   /* rankings: each pilot's own random numbers */
                    /* ... and each entry its own pilot (2026-12-03): a trained one,
                     * or the balanced hard brain as before (fighter 1's is the
                     * arena fight's, ai_profile(AI_ROGUE)) */
                    const acr_gen1_ai_profile p_ = k_ == 0 ? g_rank_ai0 : ai_profile(g_ai_mode);
                    acr_gen1_ai_init(&g_ai[k_], &p_, rank_seed(k_));
                }
                if (rank_start_) {   /* a clean start, as online play's: nothing left over from the last fight */
                    NET_CLEAN_START();
                    battle.rng = (rank_seed(0) ^ rank_seed(1)) | 1u;
                    battle.tick_phase = 0;
                    if (SDL_getenv("ACR_RANK_DEBUG")) {
                        static acr_gen1_match m_; SDL_zero(m_); m_.b = battle;
                        uint32_t h_[ACR_GEN1_HASH_SECTIONS]; acr_gen1_match_hash_sections(&m_, h_);
                        char t_[1024] = ""; for (int i_ = 0; i_ < ACR_GEN1_HASH_SECTIONS; ++i_) { char o_[16]; SDL_snprintf(o_, sizeof o_, " %08x", h_[i_]); SDL_strlcat(t_, o_, sizeof t_); }
                        SDL_Log("rank start hash:%s", t_);
                    }
                }
                prevs[0] = *P; prevs[1] = *T;
                last = SDL_GetTicksNS();
                rogue_over_at = give_up_until = 0;
                mode = 1;
            }
        }
        {   /* Testing aid: ACR_REPLAY_WATCH=file watches that replay file from the hub,
             * ACR_REPLAY_WATCH_AT ms after the start (default 6000), as DATA > REPLAYS > WATCH. */
            static int watch_auto_done;
            const char *rw_ = SDL_getenv("ACR_REPLAY_WATCH");
            if (rw_ && !watch_auto_done && mode == 0 &&
                (SDL_GetTicksNS() - start_ns) / 1000000 >= (Uint64)(SDL_getenv("ACR_REPLAY_WATCH_AT") ? SDL_atoi(SDL_getenv("ACR_REPLAY_WATCH_AT")) : 6000)) {
                watch_auto_done = 1;
                replay_list_open(&g_rlist);
                SDL_strlcpy(g_rlist.path, rw_, sizeof g_rlist.path);
                g_replay_go = 1;
            }
        }
        if (g_replay_go) {   /* DATA > REPLAYS > WATCH: the file's fight, then its replay at once */
            g_replay_go = 0;
            static rf_info ri_;
            void *blob_ = NULL;
            const uint8_t *defs_ = NULL, *st_ = NULL;
            size_t dn_ = 0, sn_ = 0;
            int ok_ = rf_read(g_rlist.path, &ri_, &blob_, &defs_, &dn_, &st_, &sn_);
            const char *why_ = "THIS REPLAY CAN'T BE READ.";
            const int n_ = ri_.fighters;
            if (ok_ && (n_ < 1 || n_ > ACR_GEN1_MAX_FIGHTERS)) ok_ = 0;
            for (int k_ = 0; ok_ && k_ < n_; ++k_) {   /* each AC from its parts, in this PC's import */
                int *dst_ = pp[k_];
                int keep_[SLOT_COUNT];
                memcpy(keep_, dst_, sizeof keep_);
                memcpy(dst_, ri_.f[k_].parts, sizeof keep_);
                if (!demo_load(dir, dst_, &ac_data[k_], err, sizeof err)) {
                    memcpy(dst_, keep_, sizeof keep_);
                    demo_load(dir, dst_, &ac_data[k_], err, sizeof err);
                    ok_ = 0;
                    why_ = "THIS REPLAY HAS PARTS YOUR DISC IMPORT DOESN'T.";
                }
            }
            if (ok_) {
                memset(g_fight_emblem, 0, sizeof g_fight_emblem);
                intro_clear_names();
                for (int k_ = 0; k_ < n_; ++k_) {
                    intro_name(k_, ri_.f[k_].name, ri_.f[k_].pilot);
                    g_paint_on[k_] = 0;
                    g_net_paint_on[k_] = ri_.f[k_].painted;
                    memcpy(g_net_paint[k_], ri_.f[k_].paint, sizeof g_net_paint[k_]);
                }
                g_ai_mode = 0; g_autopilot = 0; two_players = 0; human_plus = 0; g_plus2 = 0;
                fight_world(0);
                demo_stage_mirror = ri_.mirror;   /* the map side it was flown on */
                const int sid_ = ri_.units_map >= 0 ? ri_.units_map : ri_.stage;   /* (a mission's map can be 0) */
                const int want_ = ri_.units_map >= 0 || ri_.stage > 0;
                if (want_ && !stage_ready(sid_)) {
                    demo_stage tmp;
                    if (demo_stage_load(dir, sid_, &tmp)) {
                        if (g_stage.ok) demo_stage_free(&g_stage);
                        g_stage = tmp; g_test_boundary = 0;
                        g_stage_id = sid_;
                    }
                }
                g_stage_on = want_ && stage_ready(sid_);
                if (want_ && !g_stage_on) { ok_ = 0; why_ = "THIS REPLAY'S STAGE ISN'T IN YOUR DISC IMPORT."; }
            }
            if (ok_ && ri_.units_map >= 0) {   /* a mission's replay: the mission set up as flown, from this PC's import and mission files */
                if (!acr_gen1_mission_map_ok(ri_.units_map)) { ok_ = 0; why_ = "THIS REPLAY'S MISSION CAN'T BE SET UP."; }
                else if (ri_.mission[0] && !missions_replay_use(ri_.mission, ri_.variant)) { ok_ = 0; why_ = "THIS REPLAY'S MISSION ISN'T ON THIS PC."; }
                else {
                    if (!g_rl_units) g_rl_units = malloc(sizeof *g_rl_units);
                    const int custom_ = ri_.mission[0] && missions_custom();
                    /* the map's own out-of-area boxes, or the mission file's perimeter (as SETUP_FIGHTERS) */
                    SDL_memcpy(g_stage.collision.bound, g_stage.own_bound, sizeof g_stage.collision.bound);
                    g_stage.collision.bounds = g_stage.own_bounds;
                    if (custom_) missions_perimeter_apply(&g_stage.collision);
                    demo_units_use_custom(custom_ ? missions_fly_id() : NULL);
                    g_mission_units.objects = 0;
                    if (g_rl_units) {
                        memset(g_rl_units, 0, sizeof *g_rl_units);
                        g_rl_units->count = (uint8_t)n_;
                        demo_units_join(&g_units, g_import_dir, ri_.units_map, g_rl_units, &g_stage.collision);
                    }
                    if (!g_rl_units || g_rl_units->units != ri_.units) {
                        ok_ = 0;
                        why_ = "THIS REPLAY'S MISSION IS SET UP DIFFERENTLY HERE.";
                        SDL_Log("replays: the mission set up %d units here, the file %d", g_rl_units ? g_rl_units->units : -1, ri_.units);
                    } else g_replay_units = 1;
                }
                if (!ok_) { g_replay_units = 0; missions_replay_done(); }
            }
            if (ok_) {
                for (int k_ = 0; k_ < n_; ++k_) ac_data[k_].def.stage = g_stage_on && ri_.f[k_].on_stage ? &g_stage.collision : NULL;
                {   /* the clock as usual; the ACs' own rates come from the file (on their parts' figures as loaded) */
                    acr_gen1_ac_def rate_ = *def;
                    set_rate(&clock, &rate_, g_tick_rate);
                }
                g_rl_ac = ac_data;
                g_rl_stage_on = g_stage_on;
                g_rl_moving = ri_.moving;
                g_rl_stage = g_stage_on ? &g_stage.collision : NULL;
                acr_gen1_battle *tmpl_ = malloc(sizeof *tmpl_);
                const demo_ac *ptr_[ACR_GEN1_MAX_FIGHTERS];
                for (int k_ = 0; k_ < n_; ++k_) ptr_[k_] = &ac_data[k_];
                if (tmpl_) rf_template(tmpl_, n_, ptr_);
                if (tmpl_ && g_replay_units) {   /* a mission's: its units as this PC set them up */
                    rf_template_units(tmpl_, g_rl_units->unit, g_rl_units->units);
                    if (rf_units_check(tmpl_) != ri_.units_check) {
                        ok_ = 0;
                        why_ = "THIS REPLAY'S MISSION IS SET UP DIFFERENTLY HERE.";
                        SDL_Log("replays: the mission's units as set up here aren't the file's (check %08x, the file's %08x)",
                                (unsigned)rf_units_check(tmpl_), (unsigned)ri_.units_check);
                    }
                }
                for (int k_ = 0; k_ < n_; ++k_) rf_apply_def(defs_, dn_, k_, &ac_data[k_].def);   /* (after the template: it reads the parts alone) */
                memset(&battle, 0, sizeof battle);
                battle.count = (uint8_t)n_;
                battle.stage = g_rl_stage;
                battle.moving = g_rl_moving ? g_rl_stage : NULL;
                for (int k_ = 0; k_ < n_; ++k_) battle.f[k_].def = &ac_data[k_].def;
                ok_ = ok_ && tmpl_ && fr_import(st_, sn_, tmpl_, replay_link);
                free(tmpl_);
                if (ok_) {
                    g_round_clock = 0;
                    g_round_start_ms = ROUND_MS;
                    g_rogue_fight = 5;
                    g_spar_back = MODE_REPLAYS;
                    g_replay_watching = 1;
                    g_intro_arm = 0;
                    round_over = 1; round_result = 0; ko_ms = 0;
                    REPLAY_OPEN();
                    if (fr_playing()) {
                        memcpy(&battle, fr_play_battle(), sizeof battle);
                        fcam_test_set(-1, 0, ri_.follow);
                        if (SDL_getenv("ACR_REPLAY_WATCH")) {   /* (testing: ACR_REPLAY_SEEK / _CAM / _PAUSE as for ACR_REPLAY_AT) */
                            const char *sk_ = SDL_getenv("ACR_REPLAY_SEEK"), *cm_ = SDL_getenv("ACR_REPLAY_CAM");
                            if (sk_) fr_play_seek(fr_first() + SDL_atoi(sk_) / (ri_.step_ms ? ri_.step_ms : 16));
                            fcam_test_set(cm_ ? SDL_atoi(cm_) : -1, SDL_getenv("ACR_REPLAY_PAUSE") != NULL, ri_.follow);
                            if (sk_) { memcpy(&battle, fr_play_battle(), sizeof battle); for (int k_ = 0; k_ < ACR_GEN1_MAX_FIGHTERS; ++k_) prevs[k_] = *fr_play_prev(k_); }
                        }
                        for (int k_ = 0; k_ < ACR_GEN1_MAX_FIGHTERS; ++k_) prevs[k_] = *fr_play_prev(k_);
                        SDL_Log("replays: watching %s (%s, %d ACs, stage %d)", g_rlist.path, ri_.title, n_, ri_.stage);
                        last = SDL_GetTicksNS();
                        rogue_over_at = give_up_until = 0;
                        mode = 1;
                    } else ok_ = 0;
                }
                if (!ok_) {   /* back as it was */
                    g_replay_watching = 0;
                    g_replay_units = 0;
                    missions_replay_done();
                    g_rogue_fight = 0;
                    fr_reset();
                }
            }
            if (!ok_) {
                SDL_zeroa(g_net_paint_on);
                intro_clear_names();
                fight_world(0);
                int f_[SLOT_COUNT];
                hangar_parts(f_);
                LOAD_PLAYER_BUILD(f_);
                replay_list_say(&g_rlist, why_);
                SDL_Log("replays: couldn't watch %s: %s", g_rlist.path, why_);
            }
            SDL_free(blob_);
        }
        if (g_spar_go) {
            /* GARAGE > AI PILOT > SPAR (AI pilot training step 3, owner's
             * play-test): the garage's AC against the AI build flown by the
             * player's own fitted pilot, as the Arena starts a fight but
             * booked nowhere: g_rogue_fight 5 isn't recorded (ai_pilot.h),
             * has no ladder, record, Community Arena list or rankings, and
             * is offered only outside split screen / two hubs. */
            g_spar_go = 0;
            if (mode != g_spar_back) { /* left the page meanwhile */ }
            else if (g_hubs2 || g_split_session || g_net) {
                if (mode == MODE_AC1WB) ac1wb_say(&wbui, "TEST FIGHT: NOT IN A SPLIT SCREEN OR ONLINE SESSION.");
                else ai_pilot_say(&aui, "SPAR: NOT IN A SPLIT SCREEN OR ONLINE SESSION.");
            }
            else {
                const rogue_fight *sf = ai_pilot_spar_fight();
                memset(g_fight_emblem, 0, sizeof g_fight_emblem);
                LOAD_PLAYER_BUILD(sf->parts[0]);
                memcpy(parts2, sf->parts[1], sizeof parts2);
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                g_paint_on[0] = 0;   /* the player's AC keeps its CHANGE COLOR paint */
                g_paint_on[1] = 1; memcpy(g_paint[1], sf->colours[1], sizeof g_paint[1]);
                g_net_paint_on[1] = 1; ai_pilot_spar_paint(g_net_paint[1]);   /* ... and the AI build its own (cleared at the end) */
                g_rogue_prof = sf->ai;
                g_ai_mode = AI_ROGUE; g_autopilot = 0; two_players = 0;
                human_plus = 0; g_plus2 = 0;
                fight_world(0);
                if (!stage_ready(sf->stage)) {
                    demo_stage tmp;
                    if (demo_stage_load(dir, sf->stage, &tmp)) {
                        if (g_stage.ok) demo_stage_free(&g_stage);
                        g_stage = tmp; g_test_boundary = 0;
                        g_stage_id = sf->stage;
                    }
                }
                g_stage_on = stage_ready(sf->stage);
                def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
                g_round_clock = 0;   /* no time limit, as the Arena */
                g_round_start_ms = ROUND_MS;
                g_rogue_fight = 5;
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                SETUP_FIGHTERS();
                prevs[0] = *P; prevs[1] = *T;
                last = SDL_GetTicksNS();
                rogue_over_at = give_up_until = 0;
                mode = 1;
            }
        }
        if (g_quick_go) {
            /* QUICK MATCH's AI fill-in (quick_match.h): nobody came online in
             * time. VERSUS: the garage's AC against an AI ghost pilot (a
             * Community Arena player's build and trained AI when this PC has
             * the list, else an arena AC), CO-OP: with an AI wingman
             * (fighter 1, team 0) against 2 AI ACs, as online co-op. Two
             * minutes, as online. Every AI is labelled "(AI)". g_rogue_fight 7
             * is booked nowhere and never recorded for AI pilot training (the
             * recorder takes g_rogue_fight 0 or 2 only; co-op has 4 ACs). */
            const int qk_ = g_quick_go;
            g_quick_go = 0;
            rogue_fight qf_[3];
            uint16_t qo_[3] = { 0, 0, 0 };
            char qac_[3][48], qpilot_[3][48];
            SDL_zeroa(qf_);
            int got_ = 0, ghost_ = 0;
            if (qk_ == QUICK_VS && !SDL_getenv("ACR_QUICK_NO_GHOST") &&
                arena_quick_ghost((uint32_t)SDL_rand_bits(), &qf_[0], &qo_[0], qpilot_[0], sizeof qpilot_[0])) {
                SDL_strlcpy(qac_[0], qf_[0].name[1], sizeof qac_[0]);
                got_ = 1;
                ghost_ = 1;
            }
            const int need_ = qk_ == QUICK_COOP ? 3 : 1;
            const int n_ = arena_coop_count();
            int picked_[3] = { -1, -1, -1 };
            for (int try_ = 0; try_ < 32 && got_ < need_ && n_ >= need_; ++try_) {
                const int i_ = SDL_rand(n_);
                if (i_ == picked_[0] || i_ == picked_[1]) continue;
                int a_, r_;
                if (!arena_coop_at(i_, &a_, &r_, NULL, 0) || !arena_coop_foe(a_, r_, &qf_[got_], &qo_[got_])) continue;
                char both_[48];   /* "AC / PILOT" */
                SDL_strlcpy(both_, qf_[got_].name[1], sizeof both_);
                char *cut_ = SDL_strstr(both_, " / ");
                if (cut_) *cut_ = 0;
                SDL_strlcpy(qac_[got_], both_, sizeof qac_[got_]);
                SDL_snprintf(qpilot_[got_], sizeof qpilot_[got_], "%.24s (AI)", cut_ ? cut_ + 3 : "PILOT");
                if (qk_ == QUICK_COOP && got_ == 0)
                    SDL_snprintf(qpilot_[0], sizeof qpilot_[0], "WINGMAN %.16s (AI)", cut_ ? cut_ + 3 : "");
                picked_[got_++] = i_;
            }
            for (int k_ = 0; k_ < 3; ++k_)
                for (char *q_ = qpilot_[k_]; k_ < got_ && *q_; ++q_) *q_ = (char)SDL_toupper((unsigned char)*q_);
            int stages_[STAGE_LIST_FIGHT_N], sn_ = 0;
            for (int i_ = 0; i_ < STAGE_LIST_FIGHT_N; ++i_)
                if (stage_list_fight[i_] > 0 && stage_list_have(dir, stage_list_fight[i_])) stages_[sn_++] = stage_list_fight[i_];
            if (SDL_getenv("ACR_QUICK_STAGE")) { stages_[0] = SDL_atoi(SDL_getenv("ACR_QUICK_STAGE")); sn_ = 1; }   /* testing */
            if (got_ < need_ || !sn_) {
                SDL_Log("quick match: no AI to fill in (the import has too few arena ACs or stages)");
                net_menu_say(&nmenu, "QUICK MATCH: NOBODY CAME, AND THIS IMPORT HAS NO ARENA ACS FOR AN AI.");
            } else {
                const int stage_ = stages_[SDL_rand(sn_)];
                int hp_[SLOT_COUNT];
                hangar_parts(hp_);
                memset(g_fight_emblem, 0, sizeof g_fight_emblem);
                LOAD_PLAYER_BUILD(hp_);
                memcpy(parts2, qf_[0].parts[1], sizeof parts2);
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                g_paint_on[0] = 0;   /* the player's AC keeps its CHANGE COLOR paint */
                g_paint_on[1] = 1; memcpy(g_paint[1], qf_[0].colours[1], sizeof g_paint[1]);
                g_net_paint_on[1] = 0;
                g_quick_opts1 = qo_[0];
                g_rogue_prof = qf_[0].ai;
                g_ai_mode = AI_ROGUE; g_autopilot = 0; two_players = 0;
                human_plus = 0; g_plus2 = 0;
                SDL_zeroa(g_plus_ai);
                fight_world(0);
                if (!stage_ready(stage_)) {
                    demo_stage tmp;
                    if (demo_stage_load(dir, stage_, &tmp)) {
                        if (g_stage.ok) demo_stage_free(&g_stage);
                        g_stage = tmp; g_test_boundary = 0;
                        g_stage_id = stage_;
                    }
                }
                g_stage_on = stage_ready(stage_);
                def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
                g_round_clock = 1;   /* two minutes, as online */
                g_round_start_ms = ROUND_MS;
                g_rogue_fight = 7;
                g_quick_fight = qk_;
                g_team1_from = 2;
                battle.count = 0;
                if (qk_ == QUICK_COOP) {   /* you and the wingman (team 0) against fighters 2 and 3 */
                    battle.count = 4;
                    for (int k_ = 0; k_ < 2; ++k_) {
                        memcpy(parts_ai[k_], qf_[1 + k_].parts[1], sizeof parts_ai[k_]);
                        demo_load(dir, parts_ai[k_], &ac_data[2 + k_], err, sizeof err);
                        g_paint_on[2 + k_] = 1; memcpy(g_paint[2 + k_], qf_[1 + k_].colours[1], sizeof g_paint[2 + k_]);
                        set_rate(&clock, &ac_data[2 + k_].def, g_tick_rate);
                        ac_data[2 + k_].def.stage = g_stage_on ? &g_stage.collision : NULL;
                    }
                }
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                g_intro_arm = intro_wanted();
                g_intro_mode = qk_ == QUICK_COOP ? "QUICK CO-OP: AI WINGMAN" : ghost_ ? "QUICK MATCH: AI GHOST" : "QUICK MATCH: VS AI";
                intro_clear_names();
                intro_name(0, g_hangar.ac_name, g_hangar.pilot_name);
                for (int k_ = 0; k_ < need_; ++k_) intro_name(1 + k_, qac_[k_], qpilot_[k_]);
                SETUP_FIGHTERS();
                for (int k_ = 2; k_ < acr_gen1_battle_fighters(&battle); ++k_)
                    acr_gen1_ai_init(&g_ai[k_], &qf_[k_ - 1].ai, 0x1234u + (uint32_t)k_ * 977u + (uint32_t)(++g_ai_round) * 7919u);
                prevs[0] = *P; prevs[1] = *T;
                for (int k_ = 2; k_ < acr_gen1_battle_fighters(&battle); ++k_) prevs[k_] = battle.f[k_].ac;
                last = SDL_GetTicksNS();
                rogue_over_at = give_up_until = 0;
                SDL_Log("quick match: AI fill-in, %s: %s / %s%s%s on stage %d", qk_ == QUICK_COOP ? "co-op" : "versus",
                        qac_[0], qpilot_[0], qk_ == QUICK_COOP ? " with you against " : "",
                        qk_ == QUICK_COOP ? qac_[1] : "", stage_);
                mode = 1;
            }
        }
        if (mode == MODE_TITLE) {   /* the title screen (title.h): idle, a demo or the movie */
            if (pad_direction(pads[0], SDL_GetTicks()) != GA_NONE) title_poke(SDL_GetTicks());
            const garage_action ts_a_ = script_action();
            if (ts_a_ == GA_OK && title_press(SDL_GetTicks()) == TITLE_GO_HUB) {   /* key scripts (ACR_TITLE=1) */
                mode = 0; gui.screen = 0;
                SDL_Log("title: START, to the hub");
            }
            const title_command tc_ = title_tick(SDL_GetTicks());
            if (tc_ == TITLE_GO_DEMO) g_title_go = 1;
            if (tc_ == TITLE_GO_MOVIE) g_title_go = 2;
        }
        if (g_title_go) {
            /* A demo or the intro movie: two of the disc's arena opponents,
             * picked at random, on a random arena stage, each flown by its own
             * pilot with its own colours and option parts (g_autopilot: the
             * player's side flown by the AI too). g_rogue_fight 6 is booked
             * nowhere and goes back to the title. */
            const int film_ = g_title_go;
            g_title_go = 0;
            rogue_fight fa_, fb_;
            uint16_t oa_ = 0, ob_ = 0;
            int ok_ = 0;
            const int n_ = arena_coop_count();
            for (int try_ = 0; try_ < 8 && !ok_ && n_ >= 2; ++try_) {
                int ia_ = SDL_rand(n_), ib_ = SDL_rand(n_ - 1);
                if (ib_ >= ia_) ++ib_;
                int aa_, ra_, ab_, rb_;
                ok_ = arena_coop_at(ia_, &aa_, &ra_, NULL, 0) && arena_coop_at(ib_, &ab_, &rb_, NULL, 0) &&
                      arena_coop_foe(aa_, ra_, &fa_, &oa_) && arena_coop_foe(ab_, rb_, &fb_, &ob_);
            }
            int stages_[STAGE_LIST_FIGHT_N], sn_ = 0;
            for (int i_ = 0; i_ < STAGE_LIST_FIGHT_N; ++i_)
                if (stage_list_fight[i_] > 0 && stage_list_have(dir, stage_list_fight[i_])) stages_[sn_++] = stage_list_fight[i_];
            if (SDL_getenv("ACR_TITLE_STAGE")) { stages_[0] = SDL_atoi(SDL_getenv("ACR_TITLE_STAGE")); sn_ = 1; }   /* testing */
            if (!ok_ || !sn_) {
                SDL_Log("title: no %s (the import has too few arena opponents or stages)", film_ == 2 ? "movie" : "demo");
                if (mode != MODE_TITLE) { mode = MODE_TITLE; title_open(SDL_GetTicks(), 0); }
            } else {
                const int stage_ = stages_[SDL_rand(sn_)];
                memset(g_fight_emblem, 0, sizeof g_fight_emblem);
                LOAD_PLAYER_BUILD(fa_.parts[1]);
                memcpy(parts2, fb_.parts[1], sizeof parts2);
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                g_paint_on[0] = 1; memcpy(g_paint[0], fa_.colours[1], sizeof g_paint[0]);
                g_paint_on[1] = 1; memcpy(g_paint[1], fb_.colours[1], sizeof g_paint[1]);
                g_net_paint_on[0] = g_net_paint_on[1] = 0;
                SDL_strlcpy(g_title_name[0], fa_.name[1], sizeof g_title_name[0]);
                SDL_strlcpy(g_title_name[1], fb_.name[1], sizeof g_title_name[1]);
                for (int c_ = 0; c_ < 2; ++c_)
                    for (char *q_ = g_title_name[c_]; *q_; ++q_) *q_ = (char)SDL_toupper((unsigned char)*q_);
                g_title_opts[0] = oa_; g_title_opts[1] = ob_;
                g_options[0] = oa_; g_options[1] = ob_;
                g_rogue_prof = fb_.ai;
                g_ai_mode = AI_ROGUE; g_autopilot = 1; two_players = 0;
                human_plus = 0; g_plus2 = fb_.plus[1];
                fight_world(0);
                if (!stage_ready(stage_)) {
                    demo_stage tmp;
                    if (demo_stage_load(dir, stage_, &tmp)) {
                        if (g_stage.ok) demo_stage_free(&g_stage);
                        g_stage = tmp; g_test_boundary = 0;
                        g_stage_id = stage_;
                    }
                }
                g_stage_on = stage_ready(stage_);
                def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
                g_round_clock = 0;   /* no clock: the film ends itself */
                g_round_start_ms = ROUND_MS;
                g_rogue_fight = 6;
                g_title_movie = film_ == 2;
                g_title_quit = 0;
                g_title_film_ms = 0;   /* (set once the loading card is down) */
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                g_intro_arm = 0;   /* the films have their own shots */
                SETUP_FIGHTERS();
                {   /* fighter 0 flies on its own pilot too */
                    acr_gen1_ai_init(&g_ai[0], &fa_.ai, (uint32_t)SDL_rand_bits() | 1u);
                    acr_gen1_ai_init(&g_ai[1], &fb_.ai, (uint32_t)SDL_rand_bits() | 1u);
                }
                prevs[0] = *P; prevs[1] = *T;
                last = SDL_GetTicksNS();
                rogue_over_at = give_up_until = 0;
                SDL_Log("title: %s, %s VS %s on stage %d", g_title_movie ? "the intro movie" : "a demo", g_title_name[0], g_title_name[1],
                        stage_);
                mode = 1;
            }
        }
        if (mode == MODE_MISSIONS) {
            garage_action d = pgate.open ? GA_NONE : pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE && !pgate.open) d = script_action();
            if (d != GA_NONE && !tips_input(d)) { const missions_command c = missions_input(d); if (c != MC_NONE) mcmd = c; }
            if (mcmd == MC_READY) hub_ready_req = 1;
            if (mcmd == MC_PARTNER) {
                partner_gate_open(&pgate, HUB_ON() ? 1 : 0, "MISSION");
                pgate.wings = g_split_wings;   /* split screen's AI WINGMEN row, as last set */
                pgate.online = HUB_ON();
                pgate.local = g_hubs2;
                /* P4 Altered swaps its opponent mid-fight outside the match: not on rollback yet */
                if (pgate.online && !g_hubs2 && missions_rule() == ACR_GEN1_OWN_P4_ALTERED)   /* (two hubs: a local fight) */
                    SDL_strlcpy(pgate.blocked, "THIS VARIANT CAN'T BE FLOWN ONLINE YET.", sizeof pgate.blocked);
                /* A mission file's squad flies as fighters 1..3: no room for player 2 yet */
                if (missions_squad())
                    SDL_strlcpy(pgate.blocked, "THIS MISSION IS FLOWN ALONE FOR NOW.", sizeof pgate.blocked);
            }
            if (pgr == PG_TOGETHER || pgr == PG_SOLO) { missions_go(); mcmd = MC_SORTIE; }
            if (mcmd == MC_NONE && missions_take_home_now()) mcmd = MC_LEAVE;   /* a mission without a report: home */
            if (mcmd == MC_LEAVE) {
                mode = 0; gui.screen = 0; g_split_coop = 0;
                if (missions_take_home_open()) g_hub_open_next = 1;   /* after a mission: the hub's opening */
            }
            if (mcmd == MC_NONE && !g_split_coop && missions_take_chain()) mcmd = MC_SORTIE;   /* MoA: 18 won -> 19 */
            if (mcmd == MC_SORTIE) {
                /* The garage's AC on the mission map against the mission's
                 * opponent (P4: the Nest examiner, the user's card build,
                 * flown by the balanced AI), with the mission's time limit. */
                const rogue_fight *mf = missions_fight_info();
                memset(g_fight_emblem, 0, sizeof g_fight_emblem);
                LOAD_PLAYER_BUILD(mf->parts[0]);
                memcpy(parts2, mf->parts[1], sizeof parts2);
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                /* the mission's opponent keeps its own colours; the player's AC keeps its
                 * CHANGE COLOR paint (the arena does the same), not the 4-colour run paint */
                g_paint_on[0] = 0;
                g_paint_on[1] = 1; memcpy(g_paint[1], mf->colours[1], sizeof g_paint[1]);
                g_ai_mode = ACR_GEN1_AI_BALANCED; g_autopilot = 0; two_players = 0;
                human_plus = 0; g_plus2 = 0;
                fight_world(0);
                if (!stage_ready(mf->stage)) {
                    demo_stage tmp;
                    if (demo_stage_load(dir, mf->stage, &tmp)) {
                        if (g_stage.ok) demo_stage_free(&g_stage);
                        g_stage = tmp;
                        g_stage_id = mf->stage;
                    }
                }
                g_stage_on = stage_ready(mf->stage);
                def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
                const int32_t limit_ = missions_round_ms();
                g_round_clock = limit_ > 0;
                g_round_start_ms = limit_ > 0 ? limit_ : ROUND_MS;
                g_rogue_fight = 3;
                if (missions_training() && !g_split_coop) tutorial_start(); else tutorial_stop();
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                if (g_split_coop) { SPLIT_COOP_JOIN(mf); SPLIT_COOP_WINGS_LOAD(0, mf); }
                /* A mission file's squad (acr_gen1_custom.h): enemy ACs flown as
                 * fighters 1..3, each by its own AI preset, at its own spot.
                 * Not with split screen co-op yet (player 2 is fighter 1). */
                const int squad_ = g_split_coop ? 0 : missions_squad();
                for (int k = 2; k <= squad_; ++k) {
                    memcpy(parts_ai[k - 2], mf->parts[k], sizeof parts_ai[k - 2]);
                    demo_load(dir, parts_ai[k - 2], &ac_data[k], err, sizeof err);
                    g_plus_ai[k - 2] = 0;
                    set_rate(&clock, &ac_data[k].def, g_tick_rate);
                    ac_data[k].def.stage = g_stage_on ? &g_stage.collision : NULL;
                }
                for (int k = 1; k <= squad_; ++k) { g_paint_on[k] = 1; memcpy(g_paint[k], mf->colours[k], sizeof g_paint[k]); }
                /* A hired wingman (wingmen.h, docs/WINGMEN.md): an ACR ARENA / DEEP
                 * LEAGUE Raven on your side, the fighter after the squad, flown by
                 * its own sliders on our AI. Our own mission files, alone on this PC. */
                int wing_ = -1, wing_arena_ = 0, wing_d_ = 0;
                const acr_gen1_rogue_foe *wf_ = !g_split_coop && !g_net && !g_party && missions_custom() && missions_solo()
                                                ? wingmen_hired(&wing_arena_, &wing_d_) : NULL;
                SDL_zero(g_wing_voice);
                if (wf_ && 2 + squad_ <= ACR_GEN1_MAX_FIGHTERS) {
                    wing_ = 1 + squad_;
                    int *wp_ = wing_ == 1 ? parts2 : parts_ai[wing_ - 2];
                    for (int s_ = 0; s_ < SLOT_COUNT; ++s_) wp_[s_] = wf_->parts[s_];
                    demo_load(dir, wp_, &ac_data[wing_], err, sizeof err);
                    if (wing_ == 1) g_plus2 = wf_->ai.rebel; else g_plus_ai[wing_ - 2] = wf_->ai.rebel;
                    set_rate(&clock, &ac_data[wing_].def, g_tick_rate);
                    ac_data[wing_].def.stage = g_stage_on ? &g_stage.collision : NULL;
                    g_paint_on[wing_] = 1; memcpy(g_paint[wing_], wf_->colours, sizeof g_paint[wing_]);
                    g_options[wing_] = g_wing_options = wf_->options;
                    g_fight_emblem[wing_] = emblem_arena(wing_arena_, wing_d_);
                }
                wingmen_flying(wing_);
                /* A Master of Arena mission (2026-11-27): the player alone on
                 * the map (count 1), against its units, by its script. */
                const int solo_ = missions_solo();
                if (solo_ && !g_split_coop) { battle.count = (uint8_t)(1 + squad_ + (wing_ >= 0)); battle.f[0].team = 0; }
                SETUP_FIGHTERS();
                if (squad_) {
                    int sq_ap_ = 100, sq_dmg_ = 100;
                    missions_squad_scale(&sq_ap_, &sq_dmg_);
                    for (int k = 1; k <= squad_; ++k) {
                        battle.f[k].team = 1;
                        /* the mission file's toning down (owner, C2: "reduce their health by half and damage to half") */
                        battle.f[k].ap = battle.f[k].ap_max = (int32_t)((int64_t)battle.f[k].ap_max * sq_ap_ / 100);
                        if (SDL_getenv("ACR_SQUAD_AP")) battle.f[k].ap = SDL_atoi(SDL_getenv("ACR_SQUAD_AP"));   /* testing aid: squad AP at start */
                        if (battle.f[k].ap < 1) battle.f[k].ap = battle.f[k].ap_max = 1;
                        for (int w_ = 0; w_ < battle.f[k].weapons; ++w_) {
                            const int a_ = battle.f[k].weapon[w_].attack * sq_dmg_ / 100;
                            battle.f[k].weapon[w_].attack = (uint16_t)(a_ < 1 ? 1 : a_ > 65535 ? 65535 : a_);
                        }
                        int32_t at_[4];
                        if (missions_squad_spot(k - 1, at_))
                            spot_spawn(&battle.f[k].ac, &ac_data[k].def,
                                       &(acr_gen1_mission_spot){ at_[0], at_[1], at_[2], (uint16_t)at_[3] });
                        if (k == 1) acr_gen1_ai_init(&g_ai[1], &mf->ai, 0x5a5au + (uint32_t)(++g_ai_round) * 7919u);
                        else acr_gen1_ai_init(&g_ai[k], &mf->pair_ai[k - 2], 0x5a5au + (uint32_t)k * 977u + (uint32_t)(++g_ai_round) * 7919u);
                        prevs[k] = battle.f[k].ac;
                    }
                    acr_gen1_battle_retarget(&battle);
                    /* The squad intro (mission_intro.h): the squad starts a run back
                     * along its facing and boosts in; the player waits out of sight. */
                    g_mintro.on = 0;
                    if (missions_squad_intro() && intro_wanted()) {
                        g_mintro.on = 1; g_mintro.squad = squad_; g_mintro.dropped = 0; g_mintro.last_t = 0;
                        g_mintro.own = (acr_gen1_mission_spot){ P->x / 64, P->y / 64, P->z / 64, P->yaw };
                        /* The run comes in across their facing, from their left (map 15: not
                         * through the tank behind them), the formation turned with it: they
                         * arrive at their spots turned a quarter round the squad's middle,
                         * and the AI turns them to you after. */
                        const uint16_t f0_ = battle.f[1].ac.yaw;
                        g_mintro.run = (uint16_t)((f0_ + 1024) & 4095);
                        int64_t cx_ = 0, cz_ = 0;
                        for (int k = 1; k <= squad_; ++k) { cx_ += battle.f[k].ac.x / 64; cz_ += battle.f[k].ac.z / 64; }
                        cx_ /= squad_; cz_ /= squad_;
                        const int32_t s0_ = acr_gen1_sin(f0_), c0_ = acr_gen1_cos(f0_), s1_ = acr_gen1_sin(g_mintro.run), c1_ = acr_gen1_cos(g_mintro.run);
                        /* Phase B (owner, 2026-12-08: "when player takes control they should
                         * still be approaching from off field"): at the cut to the player's drop
                         * the squad is put out on a line toward the player, turned 40 degrees
                         * from the way to their spots toward the side they came from (map 15:
                         * clear of the tank north of the spots), still boosting. */
                        const int32_t ox_ = P->x / 64, oz_ = P->z / 64;
                        const float bx0_ = (float)(cx_ - ox_), bz0_ = (float)(cz_ - oz_);
                        const float bl_ = SDL_sqrtf(bx0_ * bx0_ + bz0_ * bz0_) > 1.0f ? SDL_sqrtf(bx0_ * bx0_ + bz0_ * bz0_) : 1.0f;
                        const float rs_ = (float)-s1_ / 4096.0f, rc_ = (float)-c1_ / 4096.0f;   /* toward where they came from */
                        const float side_ = (bx0_ * rc_ - bz0_ * rs_) > 0 ? -1.0f : 1.0f;      /* turn toward that side */
                        const float an_ = 0.70f * side_;
                        const float bx_ = (bx0_ * SDL_cosf(an_) + bz0_ * SDL_sinf(an_)) / bl_, bz_ = (-bx0_ * SDL_sinf(an_) + bz0_ * SDL_cosf(an_)) / bl_;
                        const uint16_t face_b_ = (uint16_t)((int)(SDL_atan2f(-bx_, -bz_) * (4096.0f / 6.2831853f)) & 4095);   /* toward the player */
                        const int32_t sb_ = acr_gen1_sin(face_b_), cb_ = acr_gen1_cos(face_b_);
                        for (int k = 1; k <= squad_; ++k) {
                            const acr_gen1_ac *a_ = &battle.f[k].ac;
                            const int64_t dx_ = a_->x / 64 - cx_, dz_ = a_->z / 64 - cz_;
                            const int64_t lr_ = (dx_ * c0_ - dz_ * s0_) / 4096, lf_ = (dx_ * s0_ + dz_ * c0_) / 4096;   /* right, forward */
                            acr_gen1_mission_spot st_ = { (int32_t)(cx_ + (lr_ * c1_ + lf_ * s1_) / 4096), a_->y / 64,
                                                          (int32_t)(cz_ + (-lr_ * s1_ + lf_ * c1_) / 4096), g_mintro.run };
                            g_mintro.stop[k - 1] = st_;
                            for (int w_ = 0; w_ < 2; ++w_) {   /* the formation turned to face the player */
                                const float dist_ = w_ ? (float)MISSION_INTRO_RUN_END : (float)MISSION_INTRO_RUN_B;
                                acr_gen1_mission_spot b_ = { (int32_t)((float)ox_ + bx_ * dist_ + (float)((lr_ * cb_ + lf_ * sb_) / 4096)), a_->y / 64,
                                                             (int32_t)((float)oz_ + bz_ * dist_ + (float)((-lr_ * sb_ + lf_ * cb_) / 4096)), face_b_ };
                                int32_t fy_;
                                if (g_stage_on && acr_gen1_stage_floor(&g_stage.collision, b_.x, b_.z, -30000, &fy_)) b_.y = fy_;   /* on the dunes */
                                if (w_) g_mintro.end[k - 1] = b_; else g_mintro.far[k - 1] = b_;
                            }
                            SDL_strlcpy(g_intro_ac[k], mf->name[k], sizeof g_intro_ac[k]);   /* "AC / PILOT" on the plate */
                            st_.x -= (int32_t)((int64_t)MISSION_INTRO_RUN_A * s1_ / 4096);
                            st_.z -= (int32_t)((int64_t)MISSION_INTRO_RUN_A * c1_ / 4096);
                            {   /* on the sand there: above it, held boost is a climb */
                                int32_t fy_;
                                if (g_stage_on && acr_gen1_stage_floor(&g_stage.collision, st_.x, st_.z, -30000, &fy_)) st_.y = fy_;
                            }
                            spot_spawn(&battle.f[k].ac, &ac_data[k].def, &st_);
                            prevs[k] = battle.f[k].ac;
                        }
                        g_mintro.moved = 0;
                        /* The player lands facing where they come from: the fight camera (and
                         * the last shot's ease into it) looks out at them closing in. */
                        g_mintro.own.facing = (uint16_t)((face_b_ + 2048) & 4095);
                        /* The intro is the start: the disc's start sequence (its freeze held
                         * the squad still for the first 1.6 s) doesn't run; the controls
                         * come at the intro's end (control_at, the mission clock's start). */
                        battle.mission.run.frozen = 0;
                        battle.mission.run.skip_start = 1;
                        battle.mission.run.control_at = -1;   /* given at the intro's end (also for a no_start spec) */
                        live_ms = -MISSION_INTRO_MS;
                    }
                    SDL_Log("missions: squad of %d enemy AC(s): %s, %s, %s", squad_, mf->name[1],
                            squad_ > 1 ? mf->name[2] : "-", squad_ > 2 ? mf->name[3] : "-");
                }
                /* The battle intro (mission_intro.h): the forces' AI runs through it;
                 * you are held out of sight, then boost in from behind your start. */
                SDL_zero(g_voice);
                g_voice.own_ap_max = (int32_t)battle.f[0].ap;
                for (int k_ = 1; k_ < ACR_GEN1_MAX_FIGHTERS; ++k_) g_voice.ap_max[k_] = (int32_t)battle.f[k_].ap;
                g_bintro.on = 0;
                if (!squad_ && !g_split_coop && missions_intro_style() && intro_wanted() && !missions_drop_intro()) {
                    SDL_zero(g_bintro);
                    g_bintro.on = 1;
                    g_bintro.rival = -1;
                    g_bintro.style = missions_intro_style();
                    g_bintro.total = mission_intro_style_ms(g_bintro.style);
                    g_bintro.own = (acr_gen1_mission_spot){ P->x / 64, P->y / 64, P->z / 64, P->yaw };
                    const uint16_t f_ = (uint16_t)(P->yaw & 4095);
                    switch (g_bintro.style) {
                    case ACR_GEN1_INTRO_RECON: g_bintro.run_len = 0; g_bintro.run_at = RECON_INTRO_FEED_MS; break;
                    case ACR_GEN1_INTRO_RIVAL: g_bintro.run_len = BATTLE_INTRO_RUN; g_bintro.run_at = RIVAL_INTRO_FACE_MS; break;
                    case ACR_GEN1_INTRO_INSERT: {
                        /* as long as the way behind your start is clear, up to 9,000;
                         * timed to reach your start about as the intro ends */
                        int32_t len_ = INSERT_INTRO_RUN_MAX;
                        if (g_stage_on) {
                            const int32_t a_[3] = { g_bintro.own.x, g_bintro.own.y - 150, g_bintro.own.z };
                            const int32_t b_[3] = { a_[0] - (int32_t)((int64_t)(len_ + 400) * acr_gen1_sin(f_) / 4096), a_[1],
                                                    a_[2] - (int32_t)((int64_t)(len_ + 400) * acr_gen1_cos(f_) / 4096) };
                            int32_t t_ = 0;
                            if (acr_gen1_stage_segment(&g_stage.collision, a_, b_, &t_)) len_ = (int32_t)((int64_t)(len_ + 400) * t_ / 1024) - 400;
                            for (; len_ > 0; len_ -= 500) {   /* ground there, not above your start (some starts are in the air) */
                                int32_t fy_;
                                const int32_t x_ = g_bintro.own.x - (int32_t)((int64_t)len_ * acr_gen1_sin(f_) / 4096);
                                const int32_t z_ = g_bintro.own.z - (int32_t)((int64_t)len_ * acr_gen1_cos(f_) / 4096);
                                if (acr_gen1_stage_floor(&g_stage.collision, x_, z_, g_bintro.own.y - 600, &fy_)) break;
                            }
                        }
                        if (len_ < 1200) len_ = 0;
                        g_bintro.run_len = len_;
                        g_bintro.run_at = len_ ? (float)INSERT_INTRO_MS - 700.0f - (float)len_ / INTRO_BOOST_SPEED : INSERT_INTRO_WIDE_MS;
                        if (g_bintro.run_at < 0.0f) g_bintro.run_at = 0.0f;
                        break;
                    }
                    default: g_bintro.run_len = BATTLE_INTRO_RUN; g_bintro.run_at = BATTLE_INTRO_OWN_MS; break;
                    }
                    g_bintro.run_from = g_bintro.own;
                    g_bintro.run_from.x -= (int32_t)((int64_t)g_bintro.run_len * acr_gen1_sin(f_) / 4096);
                    g_bintro.run_from.z -= (int32_t)((int64_t)g_bintro.run_len * acr_gen1_cos(f_) / 4096);
                    if (g_bintro.run_len) {
                        int32_t fy_;
                        if (g_stage_on && acr_gen1_stage_floor(&g_stage.collision, g_bintro.run_from.x, g_bintro.run_from.z,
                                                               g_bintro.style == ACR_GEN1_INTRO_BATTLE ? -30000 : g_bintro.own.y - 600, &fy_))
                            g_bintro.run_from.y = fy_;   /* on the ground there */
                    }
                    battle.mission.run.frozen = 0;
                    battle.mission.run.skip_start = 1;   /* the intro is the start: control at its end */
                    battle.mission.run.control_at = -1;   /* given at the intro's end (also for a no_start spec) */
                    live_ms = -g_bintro.total;
                    SDL_Log("missions: intro style %d, %d ms, run %d from %.0f ms", g_bintro.style, g_bintro.total, g_bintro.run_len,
                            (double)g_bintro.run_at);
                }
                if (g_split_coop) {
                    battle.mission.foe = 2;
                    if (missions_rule() == ACR_GEN1_OWN_P4_ALTERNATE && g_stage_on) {
                        /* P4 Alternate's own starts: the opponent on its spot, player 2 beside player 1 */
                        spot_spawn(&battle.f[2].ac, &ac_data[2].def, &acr_gen1_p4_alt_start[1]);
                        acr_gen1_mission_spot beside = acr_gen1_p4_alt_start[0];
                        const uint16_t yaw_ = (uint16_t)(beside.facing & 4095);
                        beside.x += (int32_t)((int64_t)-600 * acr_gen1_sin(yaw_) / 4096);   /* 600 behind player 1 */
                        beside.z += (int32_t)((int64_t)-600 * acr_gen1_cos(yaw_) / 4096);
                        spot_spawn(T, def2, &beside);
                    }
                    if (SDL_getenv("ACR_MISSION_FOE_HURT")) { battle.f[1].ap = battle.f[1].ap_max; battle.f[2].ap = battle.f[2].ap_max * 49 / 100; }
                    acr_gen1_battle_retarget(&battle);
                    SPLIT_COOP_AI();
                    SPLIT_COOP_WINGS_PLACE(0);
                }
                if (solo_ && !squad_ && wing_ != 1) {
                    /* No opponent AC: fighter 1 (split co-op: the opponent's
                     * fighter 2) is put out of the fight, far under the map. */
                    const int gone_ = g_split_coop ? 2 : 1;
                    battle.f[gone_].ap = 0;
                    battle.f[gone_].ac.y = battle.f[gone_].ac.py = battle.f[gone_].ac.sy = 200000 * 64;
                    acr_gen1_battle_retarget(&battle);
                }
                if (wing_ >= 0) {   /* the wingman: on your side, beside your start, flying */
                    acr_gen1_fighter *wfi_ = &battle.f[wing_];
                    wfi_->team = 0;
                    wfi_->sees_units = 1;   /* it fights the mission's units too (acr_gen1_ai_look) */
                    int32_t wy_ = P->y / 64;
                    if (missions_drop_intro() && !SDL_getenv("ACR_PLAYER_AT")) wy_ += MISSION_INTRO_DROP_HEIGHT;   /* (you fall from up there) */
                    if (g_bintro.on) wing_spawn(&wfi_->ac, &ac_data[wing_].def, g_bintro.own.x, g_bintro.own.y, g_bintro.own.z, g_bintro.own.facing);
                    else if (g_mintro.on) wing_spawn(&wfi_->ac, &ac_data[wing_].def, g_mintro.own.x, g_mintro.own.y, g_mintro.own.z, g_mintro.own.facing);
                    else wing_spawn(&wfi_->ac, &ac_data[wing_].def, P->x / 64, wy_, P->z / 64, P->yaw);
                    acr_gen1_ai_init(&g_ai[wing_], &wf_->ai, 0x3c3cu + (uint32_t)wing_ * 131u + (uint32_t)(++g_ai_round) * 7919u);
                    prevs[wing_] = wfi_->ac;
                    intro_name(wing_, wf_->ac, wf_->pilot);
                    g_voice.ap_max[wing_] = (int32_t)wfi_->ap;
                    acr_gen1_battle_retarget(&battle);
                    SDL_Log("missions: wingman %s / %s flies as fighter %d (%d AP)", wf_->pilot, wf_->ac, wing_, (int)wfi_->ap);
                }
                prevs[0] = *P; prevs[1] = *T;
                g_radio_until = 0;
                radio_say(missions_radio(0));
                SDL_Log("missions: sortie, variant %d (%s)", missions_variant(),
                        acr_gen1_mission_variant_name(missions_variant()));
                last = SDL_GetTicksNS();
                rogue_over_at = give_up_until = 0;
                mode = 1;
            }
        }
        if (mode == MODE_ROGUE) {
            /* Online co-op: messages, the connection, the fight's countdown. */
            /* A hub link partner (step 6 part 2): CO-OP on the SOLO / CO-OP screen offers the run to them. */
            if (!g_hubs2) rogue_set_partner(hub_linked && net && !rogue_coop_online());
            const rogue_command tc = rogue_tick(SDL_GetTicks(), 0);
            const int net_over_ = tc == RC_NET_CLOSE || rogue_net_over;
            const int hub_over_ = net_over_ && hub_rogue_net;
            rogue_net_over = 0;
            if (hub_over_) { g_net = 0; SDL_zeroa(g_net_paint_on); net_info.local = hub_link_side; }
            else if (tc == RC_NET_CLOSE) { if (net) net_link_close(net); net = NULL; g_net = 0; SDL_zeroa(g_net_paint_on); }
            else if (tc != RC_NONE && rcmd == RC_NONE) rcmd = tc;
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            if (d != GA_NONE && !hub_over_) { const rogue_command c = rogue_input(d); if (c != RC_NONE) rcmd = c; }
            if (hub_over_) {
                /* The run together is over (either player left it, or a fight
                 * was left): both back to their own hubs, the link kept unless
                 * the partner is gone. */
                hub_rogue_net = 0;
                acr_invite_clear(&hub_inv);
                SDL_Log("netplay: hub: Rogue Arena co-op over (%s)", rogue_coop_net_why());
                if (net && !net_link_peer_left(net) && net_link_quiet_ms(net, SDL_GetTicks()) < HUB_QUIET_MS) {
                    net_link_touch(net, SDL_GetTicks());
                    garage_say(&gui, rogue_coop_net_why());
                } else HUB_DROP("PARTNER DISCONNECTED.");
                rcmd = RC_LEAVE;
            }
            if (rcmd == RC_NETWORK) {          /* co-op's PLAY ONLINE: NETWORK with ROGUE ARENA CO-OP picked */
                mode = 0; gui.screen = 0;
                nmenu.coop_ai = NET_MODE_ROGUE;
                nmenu.row = 0;
                gcmd = GC_NETWORK;
            }
            if (rcmd == RC_COOP_OFFER) hub_rogue_offer = 1;     /* (sent below, with the other invites) */
            if (rcmd == RC_COOP_CANCEL) hub_rogue_cancel = 1;
            if (rcmd == RC_LEAVE) {            /* back to the main garage and its AC */
                mode = hub2_rogue ? MODE_TWO_GAP : 0;   /* (a run together: both back to their hubs) */
                gui.screen = 0; gui.rogue = 0; gdata = gdata_main;
                int f_[SLOT_COUNT];
                hangar_parts(f_);
                LOAD_PLAYER_BUILD(f_);
                g_paint_on[0] = 0;
            }
            if (rcmd == RC_GARAGE) {           /* the run's garage: assembly only */
                mode = 0; gui.screen = 0; gui.menu = 0; gui.rogue = 1; gdata = rogue_garage_data();
                int f_[SLOT_COUNT];
                if (rogue_player_ac(f_, g_paint[0])) { g_paint_on[0] = 1; LOAD_PLAYER_BUILD(f_); }
                garage_open_assembly(&gui, &gdata);   /* straight into ASSEMBLY (user, 2026-12-02) */
            }
            if (rcmd == RC_FIGHT || rogue_vs_due()) {
                /* The run's AC against the next opponent, flown by its own
                 * pilot (its AI sliders and Human PLUS), on the stage picked
                 * at the hub; two minutes, as in the arena. */
                const rogue_fight *rf = rogue_fight_info();
                memcpy(g_fight_emblem, rf->emblem, sizeof rf->emblem);
                LOAD_PLAYER_BUILD(rf->parts[0]);
                memcpy(parts2, rf->parts[1], sizeof parts2);
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                for (int k = 0; k < 2; ++k) { g_paint_on[k] = 1; memcpy(g_paint[k], rf->colours[k], sizeof g_paint[k]); }
                g_rogue_prof = rf->ai;
                g_ai_mode = AI_ROGUE; g_autopilot = 0; two_players = 0;
                human_plus = rf->plus[0] > 0; g_plus2 = rf->plus[1];
                fight_world(rf->online);   /* online co-op: the standard world on both PCs */
                if (!stage_ready(rf->stage)) {
                    demo_stage tmp;
                    if (demo_stage_load(dir, rf->stage, &tmp)) {
                        if (g_stage.ok) demo_stage_free(&g_stage);
                        g_stage = tmp; g_test_boundary = 0;
                        g_stage_id = rf->stage;
                    }
                }
                g_stage_on = stage_ready(rf->stage);
                def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                /* No time limit: a fight goes on until one side is down
                 * (user, 2026-11-25; solo too). */
                g_round_clock = 0;
                g_team1_from = 2;
                if (rf->humans != 2 && rf->fighters == 3) {
                    /* A solo bonus round (2026-12-15): the player against
                     * fighters 1 (g_rogue_prof) and 2 (pair_ai[0]). */
                    battle.count = 3;
                    g_team1_from = 1;
                    memcpy(parts_ai[0], rf->parts[2], sizeof parts_ai[0]);
                    demo_load(dir, parts_ai[0], &ac_data[2], err, sizeof err);
                    g_plus_ai[0] = rf->plus[2];
                    g_paint_on[2] = 1; memcpy(g_paint[2], rf->colours[2], sizeof g_paint[2]);
                    set_rate(&clock, &ac_data[2].def, g_tick_rate);
                    ac_data[2].def.stage = g_stage_on ? &g_stage.collision : NULL;
                }
                if (rf->humans >= 2) {
                    /* Co-op on this PC: player 1 (fighter 0) and player 2
                     * (fighter 1, the second controller) on a split screen,
                     * against the pair (fighters 2, 3) flown by their own
                     * pilots; or the final duel, player against player.
                     * 3-4 players (2026-12-15): players 3 and 4 are fighters
                     * 2 and 3 (controllers 3 and 4, a four-way split), the
                     * rung's opponents after them; their duel a free-for-all. */
                    g_rogue_local = rf->online ? 2 : rf->humans;
                    g_rogue_ffa = rf->humans > 2 && rf->fighters == rf->humans;
                    g_team1_from = rf->humans;
                    battle.count = (uint8_t)(rf->fighters > 2 ? rf->fighters : 0);   /* 4 a pair, 5 a bonus round */
                    for (int k = 0; k < rf->fighters - 2; ++k) {
                        memcpy(parts_ai[k], rf->parts[2 + k], sizeof parts_ai[k]);
                        demo_load(dir, parts_ai[k], &ac_data[2 + k], err, sizeof err);
                        g_plus_ai[k] = rf->plus[2 + k];
                    }
                    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) g_paint_on[k] = 0;
                    for (int k = 0; k < ROGUE_FIGHT_MAX; ++k) {   /* rogue_fight holds 5 */
                        g_paint_on[k] = k < (rf->fighters > 2 ? rf->fighters : 2);
                        memcpy(g_paint[k], rf->colours[k], sizeof g_paint[k]);
                    }
                    g_ai_mode = 0;
                    two_players = 1;
                    for (int k = 2; k < acr_gen1_battle_fighters(&battle); ++k) {
                        set_rate(&clock, &ac_data[k].def, g_tick_rate);
                        ac_data[k].def.stage = g_stage_on ? &g_stage.collision : NULL;
                    }
                }
                /* Bonus round upgrades (acr_gen1_boon.h): the AC's energy and
                 * booster once on its fresh def; its weapons after each
                 * SETUP_FIGHTERS (which copies them afresh). */
                for (int p_ = 0; p_ < (rf->humans >= 2 ? rf->humans : 1); ++p_) acr_gen1_boon_def(&ac_data[p_].def, rf->boons[p_]);
                /* Variety (2026-12-16): a solo ladder fight's condition holds
                 * for every AC; an elite / champion rival has more AP. */
                g_rogue_cond = rf->humans >= 2 ? 0 : rf->cond;
                g_rogue_rival = rf->humans >= 2 ? 0 : rf->rival;
                g_rogue_banner[0][0] = g_rogue_banner[1][0] = 0;
                if (g_rogue_rival == ACR_GEN1_RIVAL_CHAMPION) SDL_strlcpy(g_rogue_banner[0], "THE CHAMPION", sizeof g_rogue_banner[0]);
                else if (g_rogue_rival) SDL_snprintf(g_rogue_banner[0], sizeof g_rogue_banner[0], "ELITE RIVAL  +%d P", ACR_GEN1_ROGUE_ELITE_P);
                if (g_rogue_cond)
                    SDL_snprintf(g_rogue_banner[g_rogue_banner[0][0] ? 1 : 0], sizeof g_rogue_banner[0], "%s: %s",
                                 acr_gen1_rogue_cond_name(g_rogue_cond), acr_gen1_rogue_cond_about(g_rogue_cond));
                if (g_rogue_cond) for (int k_ = 0; k_ < (rf->fighters > 2 ? rf->fighters : 2); ++k_) acr_gen1_rogue_cond_def(&ac_data[k_].def, g_rogue_cond);
                #define ROGUE_BOONS() do {                                                     \
                    for (int p_ = 0; p_ < (rf->humans >= 2 ? rf->humans : 1); ++p_) {          \
                        acr_gen1_fighter *bf_ = &battle.f[p_];                                \
                        for (int w_ = 0; w_ < bf_->weapons; ++w_) {                            \
                            acr_gen1_boon_weapon(&bf_->weapon[w_], rf->boons[p_]);            \
                            bf_->ammo[w_] = bf_->weapon[w_].ammo;                              \
                        }                                                                     \
                        bf_->blade_wave = rf->boons[p_][ACR_GEN1_BOON_BLADE_WAVE] > 0;         \
                    }                                                                         \
                    for (int k_ = 0; k_ < acr_gen1_battle_fighters(&battle); ++k_) {           \
                        acr_gen1_fighter *bf_ = &battle.f[k_];                                \
                        for (int w_ = 0; w_ < bf_->weapons; ++w_) {                            \
                            acr_gen1_rogue_cond_weapon(&bf_->weapon[w_], g_rogue_cond);       \
                            bf_->ammo[w_] = bf_->weapon[w_].ammo;                              \
                        }                                                                     \
                        const int pct_ = acr_gen1_rogue_ap_pct(g_rogue_cond, g_rogue_rival, k_ == 1); \
                        if (pct_ != 100) {                                                    \
                            bf_->ap = bf_->ap_max = (int32_t)((int64_t)bf_->ap_max * pct_ / 100); \
                            if (bf_->ap < 1) bf_->ap = bf_->ap_max = 1;                        \
                        }                                                                     \
                    }                                                                         \
                } while (0)
                SETUP_FIGHTERS();
                ROGUE_BOONS();
                if (rf->bonus) SDL_Log("rogue arena: bonus round %d, %d ACs", rf->bonus, acr_gen1_battle_fighters(&battle));
                for (int k = 2; k < acr_gen1_battle_fighters(&battle); ++k)
                    acr_gen1_ai_init(&g_ai[k], &rf->pair_ai[k - 2], 0x1234u + (uint32_t)k * 977u + (uint32_t)(++g_ai_round) * 7919u);
                if (rf->humans >= 2 && rf->online && net) {
                    /* Online co-op: both PCs build this same fight from the
                     * host's run and run it on rollback (as NETWORK does);
                     * the pair's pilots fly inside the match on both. */
                    net_rate_was = g_tick_rate;
                    g_tick_rate = 60;
                    g_landing_anim = 0;
                    show_help = 0;
                    g_options[0] = g_options[1] = 0;   /* the same on both PCs */
                    for (int k = 0; k < acr_gen1_battle_fighters(&battle); ++k) {
                        set_rate(&clock, &ac_data[k].def, g_tick_rate);
                        ac_data[k].def.stage = g_stage_on ? &g_stage.collision : NULL;
                        ac_data[k].def.landing_guess = 0;
                    }
                    battle.stage = g_stage_on ? &g_stage.collision : NULL;
                    battle.step_ms = (uint16_t)(1000 / g_tick_rate);
                    battle.step_rate = def->step_rate;
                    battle.gen1_rate = def->gen1_rate;
                    SETUP_FIGHTERS();
                    ROGUE_BOONS();
                    NET_CLEAN_START();
                    net_start = battle;
                    net_start.rng = rf->net_seed;
                    net_start.tick_phase = 0;
                    acr_gen1_match_rules rules;
                    SDL_zero(rules);
                    rules.round_ms = 0;                /* no time limit */
                    rules.next_round_ms = 0;           /* one round */
                    rules.arena_half = g_stage_on ? 0 : ARENA;
                    rules.ai_half = g_stage_on ? g_stage.half : ARENA;
                    rules.ai_seed = rf->net_seed;
                    for (int k = 2; k < battle.count; ++k) {
                        rules.ai_mask |= (uint16_t)(1u << k);
                        rules.ai[k] = rf->pair_ai[k - 2];
                    }
                    acr_rb_init(&net_rb, rf->net_local, rf->net_delay, &net_start, &rules);
                    g_sect.on = 0;   /* Rogue Arena co-op reads its own menu messages */
                    battle = net_rb.cur.b;
                    net_info.local = rf->net_local;
                    net_info.delay = rf->net_delay;
                    net_skip_cool = 0; net_lost = 0; net_skips = 0; net_wait_since = 0;
                    switch_pressed[0] = switch_pressed[1] = blade_pressed[0] = blade_pressed[1] = 0;
                    target_pressed[0] = target_pressed[1] = 0;
                    back_held = 0;
                    g_net = 1;
                    net_link_touch(net, SDL_GetTicks());
                }
                prevs[0] = *P; prevs[1] = *T;
                for (int k = 2; k < acr_gen1_battle_fighters(&battle); ++k) prevs[k] = battle.f[k].ac;
                last = SDL_GetTicksNS();
                g_rogue_fight = rf->humans >= 2 ? 4 : 1;
                rogue_over_at = give_up_until = 0;
                SDL_zeroa(g_down_at); g_downs = 0;
                if (g_rogue_local > 2) {   /* players 3 and 4: controllers 3 and 4 */
                    pads_open_extra(pads);
                    SDL_Log("rogue arena co-op: %d players on this PC, %d ACs%s", g_rogue_local,
                            acr_gen1_battle_fighters(&battle), g_rogue_ffa ? " (free-for-all)" : "");
                }
                mode = 1;
            }
        }
        if (mode == MODE_CONTROLS) {
            if (!cui.waiting) {
                garage_action d = pad_direction(pads[0], SDL_GetTicks());
                if (d == GA_NONE) d = script_action();
                if (controls_input(&cui, d)) { mode = 0; gui.screen = 0; }
            }
        }
        if (mode == MODE_SETTINGS) {
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            if (settings_input(&sui, d)) mode = 0;
            if (sui.apply) {   /* put the changed settings into effect */
                sui.apply = 0;
                if (!window_env) {
                    SDL_SetWindowFullscreen(window, g_settings.fullscreen != 0);
                    if (!g_settings.fullscreen) {
                        int ww, wh;
                        settings_window_size(g_settings.window, &ww, &wh);
                        SDL_SetWindowSize(window, ww, wh);
                    }
                }
                acr_gen1_ai_set_options(ACR_GEN1_BRAIN_ORIGINAL, ACR_GEN1_STYLE_NATIVE);
                g_hud_frame = g_settings.hud_wide ? BATTLE_HUD_FRAME_WIDE : BATTLE_HUD_FRAME_43;
                g_smooth_anim = g_settings.smooth_anim;
                demo_stage_mirror = g_settings.world_mirror;
                hud_look_set_color(g_settings.hud_color);
                acr_hud_set_vision(g_settings.color_vision);
                acr_hud_set_text_style(g_settings.text_style);
                acr_render_set_scale(settings_render_height(g_settings.render_scale));
                sfx_set_volume((float)g_settings.fx_volume / 10.0f, (float)g_settings.menu_volume / 10.0f);
                ambience_set_volume((float)g_settings.fx_volume / 10.0f);
                music_set_volume((float)g_settings.music_volume / 10.0f);
                if (sui.page == 1) sfx_ui(SFX_UI_CURSOR);   /* hear the new menu volume */
            }
        }
        if (mode == MODE_SAVES) {
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            if (d != GA_NONE) { const save_list_command lc = save_list_input(&slist, d); if (lc != SL_NONE) lcmd = lc; }
            if (lcmd == SL_BACK) { mode = 0; gui.screen = 0; }
            const int sv_ = g_save_slot;   /* whose save: player 2's in their own hub (two hubs) */
            if (g_hubs2 && (lcmd == SL_SAVE || lcmd == SL_LOAD) && !SDL_strcmp(slist.path, g_cur_save[1 - sv_])) {
                save_list_say(&slist, "THAT IS THE OTHER PLAYER'S SAVE. PICK ANOTHER.");
                lcmd = SL_NONE;
            }
            if (lcmd == SL_SAVE) {             /* this game into that file; the game is on it from now */
                SDL_strlcpy(g_cur_save[sv_], slist.path, sizeof g_cur_save[sv_]);
                save_remember(sv_);
                const int ok_ = hangar_save();
                SDL_strlcpy(slist.current, slist.path, sizeof slist.current);
                save_list_refresh(&slist);
                save_list_say(&slist, ok_ ? "SAVED." : "COULD NOT SAVE.");
            }
            if (lcmd == SL_LOAD) {
                char was[1200];
                SDL_strlcpy(was, g_cur_save[sv_], sizeof was);
                SDL_strlcpy(g_cur_save[sv_], slist.path, sizeof g_cur_save[sv_]);
                if (hangar_load()) {
                    save_remember(sv_);
                    g_options[0] = g_options[1] = g_hangar.options;
                    int fitted[SLOT_COUNT];
                    hangar_parts(fitted);
                    if (demo_load(dir, fitted, &ac_data[0], err, sizeof err)) memcpy(parts, fitted, sizeof fitted);
                    garage_say(&gui, "LOADED.");
                    mode = 0; gui.screen = 0;
                } else {
                    SDL_strlcpy(g_cur_save[sv_], was, sizeof g_cur_save[sv_]);
                    save_list_say(&slist, "THIS SAVE CAN'T BE READ.");
                }
            }
            if (mode == MODE_SAVES) {
                static Uint64 saves_last_ms;
                const Uint64 now_ms = SDL_GetTicks();
                const int elapsed = saves_last_ms ? (int)(now_ms - saves_last_ms) : 0;
                saves_last_ms = now_ms;
                int pw = 0, ph = 0;
                SDL_GetWindowSizeInPixels(window, &pw, &ph);
                if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
                acr_render_begin(pw, ph, 18, 22, 28);
                save_list_draw(&slist, acr_render_hud(0, 0, pw, ph), elapsed);
                goto present;
            }
        }
        if (mode == MODE_TWO_GAP) {   /* two hubs: between the hubs and a fight together */
            if (hub2_vs_go && g_hubs2) {   /* a launched versus: its split screen fight, player 1's AC against player 2's */
                hub2_vs_go = 0;
                const int want_id = hub2_go_stage;   /* 27 Green Silo, 39 Ocean Platform, 0 open floor */
                g_stage_on = 0;
                fight_world(0);
                if (want_id > 0) {
                    if (stage_ready(want_id)) g_stage_on = 1;
                    else {
                        demo_stage tmp;
                        if (demo_stage_load(dir, want_id, &tmp)) {
                            if (g_stage.ok) demo_stage_free(&g_stage);
                            g_stage = tmp; g_test_boundary = 0; g_stage_id = want_id; g_stage_on = 1;
                        }
                    }
                }
                def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
                p2_parts(parts2);   /* player 2's own AC */
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                g_paint_on[1] = 1; memcpy(g_paint[1], g_hangar2.colours, sizeof g_paint[1]);
                g_ai_mode = 0; g_autopilot = 0; g_rogue_fight = 0;
                two_players = 1;
                g_split_vs = 1;
                if (ACR_GEN2) {   /* [Gen2] B4: a player whose GEN 2 GARAGE says VERSUS AC: GEN 2 flies that AC2 AC */
                    gen2_pilot_off();
                    for (int k_ = 0; k_ < 2; ++k_) {   /* (built on player 1's frame: fighter k_ is player k_ + 1) */
                        if (!gen2_garage_versus(k_)) continue;
                        gen2_pilot_pick(k_);
                        g_g2p[k_].garage = k_ + 1;
                        g_g2p[k_].on = 1;
                        int pp_[SLOT_COUNT];
                        memcpy(pp_, k_ ? parts2 : parts, sizeof pp_);
                        gen2_pilot_parts(k_, dir, pp_);
                        demo_load(dir, pp_, &ac_data[k_], err, sizeof err);
                        SDL_Log("split screen versus: player %d flies a Gen 2 AC (%s)", k_ + 1,
                                g_g2p[k_].file_ok ? g_g2p[k_].file.name : "the test AC");
                    }
                }
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                g_intro_arm = intro_wanted();   /* the intro (fight_intro.h) */
                g_intro_mode = "VERSUS";
                intro_clear_names();
                intro_name(0, g_g2p[0].on && g_g2p[0].file_ok ? g_g2p[0].file.name : g_hangar.ac_name, g_hangar.pilot_name);
                intro_name(1, g_g2p[1].on && g_g2p[1].file_ok ? g_g2p[1].file.name : g_hangar2.ac_name, g_hangar2.pilot_name);
                SETUP_FIGHTERS();
                prevs[0] = *P; prevs[1] = *T;
                last = SDL_GetTicksNS();
                {   /* the VERSUS picker's time limit */
                    const int32_t ms_ = vs_rules_round_ms(hub2_go_rules);
                    g_round_clock = ms_ > 0;
                    g_round_start_ms = ms_ > 0 ? ms_ : ROUND_MS;
                }
                mode = 1;
            } else if (!g_hubs2) { hub2_vs_go = 0; mode = 0; gui.screen = 0; }
            else {   /* a fight together just ended: one empty frame, then each hub in its pane */
                int pw = 0, ph = 0;
                SDL_GetWindowSizeInPixels(window, &pw, &ph);
                if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
                acr_render_begin(pw, ph, 8, 10, 14);
                MENU_PRESENT();
            }
        }
        if (mode == MODE_UPDATE) {
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            if (update_input(&uui, d)) mode = 0;
        }
        if (mode == MODE_SAVELOC) {
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            const int r_ = save_loc_input(&slui, d);
            if (r_ == SAVE_LOC_LEAVE) mode = 0;
            if (r_ == SAVE_LOC_QUIT) running = 0;
        }
        if (mode == MODE_MAIL) {
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            if (mail_input(&mui, d)) mode = 0;
        }
        if (mode == MODE_REPLAYS) {   /* DATA > REPLAYS (replay_list.h) */
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            const replay_list_command rc_ = replay_list_input(&g_rlist, d);
            if (rc_ == RL_BACK) mode = 0;
            else if (rc_ == RL_WATCH) g_replay_go = 1;
        }
        if (mode == MODE_CAREER) {
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            if (career_input(&crui, d)) mode = 0;
        }
        if (mode == MODE_GEN2_GARAGE) {   /* [Gen2] B2 */
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            if (gen2_garage_input(&g2ui, d) == GEN2G_LEAVE) mode = 0;
        }
        if (mode == MODE_GEN2_MISSIONS) {   /* [Gen2] AC2 MISSIONS */
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            const int r_ = gen2_missions_input(&g2mui, d);
            if (r_ == GEN2M_LEAVE) mode = 0;
            if (r_ == GEN2M_FLY) { mode = 0; g_gen2_fly_stage = gen2_missions_fly_stage(&g2mui); gcmd = GC_GEN2_TEST; }
        }
        if (mode == MODE_AIPILOT) {
            garage_action d = pad_direction(pads[0], SDL_GetTicks());
            if (d == GA_NONE) d = script_action();
            const int ar_ = ai_pilot_input(&aui, d);
            if (ar_ == AIP_LEAVE) mode = 0;
            else if (ar_ == AIP_SPAR_GO) { g_spar_go = 1; g_spar_back = MODE_AIPILOT; }
        }
        if (mode == MODE_AC1WB) {   /* the AC1 workbench (ac1_workbench.h) */
            if (wb_result == AC1WB_STAY && !wbui.editing) {
                garage_action d = pad_direction(pads[0], SDL_GetTicks());
                if (d == GA_NONE) d = script_action();
                wb_result = ac1wb_input(&wbui, d);
            }
            if (wb_result == AC1WB_LEAVE) { mode = 0; gui.screen = 0; }
            else if (wb_result == AC1WB_TEST_GO) { g_spar_go = 1; g_spar_back = MODE_AC1WB; }
            else if (wb_result == AC1WB_IMPORT) { disc_pick_open(window); g_ac1_picking = 1; }
            else if (wb_result == AC1WB_CHANGED) {   /* FLY AS / STOP: the garage's AC changed */
                int fitted[SLOT_COUNT];
                hangar_parts(fitted);
                if (demo_load(dir, fitted, &ac_data[0], err, sizeof err)) memcpy(parts, fitted, sizeof fitted);
                hangar_autosave();   /* (the save keeps the player's own garage: hangar_save) */
            }
            if (g_ac1_picking) {
                char picked[2048];
                const int pick = disc_pick_poll(picked, sizeof picked);
                if (pick) g_ac1_picking = 0;
                if (pick == 1) {
                    disc_pick_file keep;
                    char local[1200], why[600] = "";
                    if (disc_pick_local(picked, &keep, local, sizeof local, why, sizeof why)) {
                        const int kind = import_disc(window, local, dir, why, sizeof why);
                        disc_pick_close(&keep);
                        if (kind == 3) { ac1wb_reload(); ac1wb_open(&wbui); ac1wb_say(&wbui, "AC1'S RAVEN RANKING IMPORTED."); }
                        else { SDL_Log("ac1 workbench: %s", why[0] ? why : "not the AC1 disc"); ac1wb_say(&wbui, "THAT ISN'T THE ARMORED CORE (AC1) DISC."); }
                    } else ac1wb_say(&wbui, "THE DISC COULD NOT BE OPENED.");
                    last = SDL_GetTicksNS();
                }
            }
        }
        if (missions_take_save()) hangar_autosave();   /* MoA: a mail read or arrived, the end of the game */
        results_poll();                                  /* mission results waiting for the relay */
        challenges_poll();                               /* challenge runs and leaderboards (docs/CHALLENGES.md) */
        raven_news_poll();                               /* RAVEN NEWS: the relay's news, then the day's mail */
        arena_comm_idle();                               /* the Community Arena list and rankings in the background */
        if (mode == MODE_REPLAYS && !g_replay_go) {
            static Uint64 rl_last_ms;
            const Uint64 now_ms = SDL_GetTicks();
            const int elapsed = rl_last_ms ? (int)(now_ms - rl_last_ms) : 0;
            rl_last_ms = now_ms;
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            replay_list_draw(&g_rlist, acr_render_hud(0, 0, pw, ph), elapsed);
            MENU_PRESENT();
        }
        {   /* arena seasons (docs/SEASONS.md): a new month while the game is open closes the season, in the garage only */
            static Uint64 season_at;
            if (mode == 0 && !g_split_coop && SDL_GetTicks() - season_at > 60000u) {
                season_at = SDL_GetTicks();
                if (arena_season_check()) hangar_autosave();
            }
        }
        if (mode == MODE_MAIL) {
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            g_screen_pw = pw; g_screen_ph = ph;   /* the Community Arena thread's AC pictures */
            mail_draw(&mui, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_CAREER) {
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            career_draw(&crui, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_GEN2_GARAGE) {   /* [Gen2] B2 */
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            const float g2w = acr_render_hud(0, 0, pw, ph);
            gen2_garage_draw_back(&g2ui, g2w);
            gen2_garage_draw_ac(&g2ui, pw, ph, g2w, &g_light);   /* the AC in 3D */
            gen2_garage_draw(&g2ui, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_GEN2_MISSIONS) {   /* [Gen2] AC2 MISSIONS */
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            gen2_missions_draw(&g2mui, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_AIPILOT) {
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            ai_pilot_draw(&aui, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_AC1WB) {
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            ac1wb_draw(&wbui, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_UPDATE) {
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            update_draw(&uui, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_SAVELOC) {
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            save_loc_draw(&slui, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_TITLE) {   /* the title screen (title.h) */
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 0, 0, 0);
            title_draw(acr_render_hud(0, 0, pw, ph), pw, ph, SDL_GetTicks());
            MENU_PRESENT();
        }
        if (mode == MODE_SETTINGS) {
            static Uint64 settings_last_ms;
            const Uint64 now_ms = SDL_GetTicks();
            const int elapsed = settings_last_ms ? (int)(now_ms - settings_last_ms) : 0;
            settings_last_ms = now_ms;
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            settings_draw(&sui, acr_render_hud(0, 0, pw, ph), elapsed);
            MENU_PRESENT();
        }
        if (mode == MODE_CONTROLS) {
            static Uint64 controls_last_ms;
            const Uint64 now_ms = SDL_GetTicks();
            const int elapsed = controls_last_ms ? (int)(now_ms - controls_last_ms) : 0;
            controls_last_ms = now_ms;
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            controls_set_pads(pads[0], pads[1]);   /* INPUT DISPLAY shows these */
            controls_draw(&cui, acr_render_hud(0, 0, pw, ph), elapsed);
            MENU_PRESENT();
        }
        if (mode == MODE_ARENA) {
            static Uint64 arena_last_ms;
            const Uint64 now_ms = SDL_GetTicks();
            const int elapsed = arena_last_ms ? (int)(now_ms - arena_last_ms) : 0;
            arena_last_ms = now_ms;
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 8, 10, 14);
            g_screen_pw = pw; g_screen_ph = ph;
            stage_preview_set_screen(pw, ph);
            arena_draw(acr_render_hud(0, 0, pw, ph), elapsed);
            if (!pgate.open && !g_hubs2) { tips_want(TIP_ARENA); tips_draw(acr_render_hud(0, 0, pw, ph)); }
            partner_gate_draw(&pgate, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_MISSIONS) {
            static Uint64 missions_last_ms;
            const Uint64 now_ms = SDL_GetTicks();
            const int elapsed = missions_last_ms ? (int)(now_ms - missions_last_ms) : 0;
            missions_last_ms = now_ms;
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 8, 10, 14);
            g_screen_pw = pw; g_screen_ph = ph;
            stage_preview_set_screen(pw, ph);
            missions_draw(acr_render_hud(0, 0, pw, ph), elapsed);
            if (!pgate.open && !g_hubs2 && mcmd != MC_SORTIE) { tips_want(TIP_MISSIONS); tips_draw(acr_render_hud(0, 0, pw, ph)); }
            partner_gate_draw(&pgate, acr_render_hud(0, 0, pw, ph));
            MENU_PRESENT();
        }
        if (mode == MODE_ROGUE) {
            static Uint64 rogue_last_ms;
            const Uint64 now_ms = SDL_GetTicks();
            const int elapsed = rogue_last_ms ? (int)(now_ms - rogue_last_ms) : 0;
            rogue_last_ms = now_ms;
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 8, 10, 14);
            g_screen_pw = pw; g_screen_ph = ph;
            stage_preview_set_screen(pw, ph);
            rogue_draw(acr_render_hud(0, 0, pw, ph), elapsed);
            MENU_PRESENT();
        }
        if (mode == 0) {
            garage_action dir_action = pad_direction(pads[0], SDL_GetTicks());
            if (dir_action == GA_NONE) dir_action = script_action();
            if (dir_action != GA_NONE && vpick.open) {
                const vs_pick_result r_ = vs_pick_input(&vpick, dir_action);
                if (r_ != VP_NONE) vpick_res = r_;
            } else if (dir_action != GA_NONE && !mail_notice_input(dir_action) && !tips_input(dir_action)) {
                const garage_command c = garage_input(&gui, &gdata, dir_action);
                if (c != GC_NONE) gcmd = c;
            }
            if (gui.rogue) {                   /* the Rogue Arena run's garage */
                if (gcmd == GC_CHANGED) {
                    int f_[SLOT_COUNT];
                    rogue_player_ac(f_, g_paint[0]);
                    LOAD_PLAYER_BUILD(f_);
                }
                /* B out of ASSEMBLY goes straight back to Rogue Arena (no garage menu in between). */
                if (gcmd == GC_QUIT || gui.screen == 0) { rogue_garage_done(); gui.rogue = 0; gdata = gdata_main; mode = MODE_ROGUE; }
                gcmd = GC_NONE;
            }
            if (gcmd == GC_ROGUE && g_hubs2 && (hub2[!g_hub_side].mode == MODE_ROGUE || hub2[!g_hub_side].gui.rogue)) {
                garage_say(&gui, "THE OTHER PLAYER IS IN THE ROGUE ARENA. ONE RUN AT A TIME.");   /* one run's state for now */
                gcmd = GC_NONE;
            }
            if (gcmd == GC_ROGUE) { { char sp_[1200]; save_path(sp_, sizeof sp_); rogue_set_save(sp_); } rogue_open(g_hangar.pilot_name, g_hangar.ac_name); mode = MODE_ROGUE; }
            if (gcmd == GC_ARENA) {
                arena_open_at(gui.arena_row); mode = MODE_ARENA;
                if (arena_take_import()) { disc_pick_open(window); g_pp_picking = 1; }   /* hub PP ARENA, no disc yet */
            }
            if (gcmd == GC_MISSIONS) { missions_open(); mode = MODE_MISSIONS; }
            if (gcmd == GC_CHALLENGES) {   /* daily / weekly challenges (challenges.h): flown alone */
                if (g_hubs2 || HUB_ON() || g_net) garage_say(&gui, "CHALLENGES ARE FLOWN ALONE. LEAVE THE LINK FIRST.");
                else { missions_open_challenges(); mode = MODE_MISSIONS; }
            }
            if (gcmd == GC_TRAINING) {   /* the new-player training (tutorial.h): flown alone */
                if (g_hubs2 || HUB_ON() || g_net) garage_say(&gui, "THE TRAINING IS FLOWN ALONE. LEAVE THE LINK FIRST.");
                else g_training_go = 1;
            }
            if (gcmd == GC_MAIL) { missions_mail_check(); mail_open(&mui); mode = MODE_MAIL; }
            if (gcmd == GC_REPLAYS) { replay_list_open(&g_rlist); mode = MODE_REPLAYS; }
            if (gcmd == GC_CAREER) { career_open(&crui, g_hangar.pilot_name); mode = MODE_CAREER; }
            if (gcmd == GC_AI_PILOT) { ai_pilot_open(&aui, &g_hangar); mode = MODE_AIPILOT; }
            if (gcmd == GC_GEN2_GARAGE) {   /* [Gen2] B2: on this PC only (its own save); B4: each of two hubs its own */
                char why_[200];
                if (!ACR_GEN2) {}
                else if ((!g_hubs2 && (g_split_session || g_save_slot != 0)) || g_net || hub_linked)
                    garage_say(&gui, "THE GEN 2 GARAGE: NOT IN A SPLIT SCREEN OR ONLINE SESSION YET.");
                else if (!gen2_garage_open(&g2ui, why_, sizeof why_)) garage_say(&gui, why_);
                else mode = MODE_GEN2_GARAGE;
            }
            if (gcmd == GC_GEN2_MISSIONS) {   /* [Gen2] AC2's story missions: one player, on this PC only */
                char why_[200];
                if (!ACR_GEN2) {}
                else if (g_hubs2 || g_split_session || g_net || g_save_slot != 0)
                    garage_say(&gui, "AC2 MISSIONS: NOT IN A SPLIT SCREEN OR ONLINE SESSION YET.");
                else if (!gen2_missions_open(&g2mui, why_, sizeof why_)) garage_say(&gui, why_);
                else mode = MODE_GEN2_MISSIONS;
            }
            if (gcmd == GC_AC1_WORKBENCH) {   /* the AC1 workbench: one player, on this PC only */
                if (g_hubs2 || g_split_session || g_net || g_save_slot != 0)
                    garage_say(&gui, "THE AC1 WORKBENCH: NOT IN A SPLIT SCREEN OR ONLINE SESSION.");
                else { ac1wb_open(&wbui); mode = MODE_AC1WB; }
            }
            if (gcmd == GC_CONTROLS) { controls_open(&cui); mode = MODE_CONTROLS; }
            if (gcmd == GC_VIDEO || gcmd == GC_AUDIO || gcmd == GC_AI || gcmd == GC_GRAPHICS || gcmd == GC_ACCESS) {
                if (ACR_GEN2 && gcmd == GC_AI) gen2_roster_load(dir);   /* [Gen2] GEN 2 OPPONENT's names */
                settings_open(&sui, gcmd == GC_ACCESS ? SETTINGS_PAGE_ACCESS : gcmd == GC_GRAPHICS ? SETTINGS_PAGE_GRAPHICS : gcmd == GC_AI ? SETTINGS_PAGE_AI : gcmd == GC_AUDIO);
                mode = MODE_SETTINGS;
            }
            if (gcmd == GC_UPDATES && update_supported()) { update_open(&uui); mode = MODE_UPDATE; }
            if (gcmd == GC_SAVELOC && save_loc_supported()) { save_loc_open(&slui); mode = MODE_SAVELOC; }
            if (gcmd == GC_REIMPORT) { disc_pick_open(window); g_reimport_picking = 1; }
            if (gcmd == GC_EMBLEM_PICK) { disc_pick_open(window); g_emblem_picking = 1; }
            if (gcmd == GC_QUIT) running = 0;
            if (gcmd == GC_GEN2_TEST || gcmd == GC_TEST) {   /* [Gen2] a new test fight: the last GEN 2 TEST's AI goes */
                if (g_gen2_menu_ai) g_ai_mode = 0;
                g_gen2_menu = g_gen2_menu_ai = 0;
                if (g_test_stage >= 1000) g_test_stage = g_test_stage_gen1;   /* [Gen2] AC TEST: back on its own stage */
            }
            if (gcmd == GC_GEN2_TEST) {   /* [Gen2] GEN 2 TEST: AC TEST below, Gen 2 test AC forced on, AI flown */
                char p_[1200];
                SDL_snprintf(p_, sizeof p_, "%s/gen2/ac2/test-ac/ac.glb", dir);
                if (!ACR_GEN2 || !SDL_GetPathInfo(p_, NULL)) {
                    garage_say(&gui, "NO GEN 2 DATA: IMPORT THE ARMORED CORE 2 DISC (SYSTEM > RE-IMPORT DISC).");
                    gcmd = GC_NONE;
                } else {
                    g_gen2_menu = 1;
                    if (!g_ai_mode) { g_ai_mode = ACR_GEN1_AI_BALANCED; g_gen2_menu_ai = 1; }
                    /* [Gen2] on Armored Core 2's first arena (BACK+LEFT / F7: the next);
                     * an import from before the AC2 stages: AC TEST's own stage */
                    /* [Gen2] AC2 MISSIONS: the mission's map in place of the arena */
                    const int st_ = g_gen2_fly_stage >= DEMO_STAGE_AC2_BASE ? g_gen2_fly_stage : 1150;
                    g_gen2_mission_map = g_gen2_fly_stage >= DEMO_STAGE_AC2_BASE ? g_gen2_fly_stage - DEMO_STAGE_AC2_BASE : -1;
                    g_gen2_fly_stage = -1;
                    SDL_snprintf(p_, sizeof p_, "%s/gen2/ac2/stages/%d/stage.toml", dir, st_ - DEMO_STAGE_AC2_BASE);
                    if (SDL_GetPathInfo(p_, NULL)) {
                        g_test_stage_gen1 = g_test_stage;
                        g_test_stage = st_;
                    } else
                        garage_say(&gui, "NO AC2 ARENAS IN THIS IMPORT: RE-IMPORT THE ARMORED CORE 2 DISC FOR THEM.");
                    gcmd = GC_TEST;
                }
            }
            {   /* testing: ACR_NET_MENU=1 opens MULTIPLAYER > NETWORK at once */
                static int net_menu_once_;
                if (!net_menu_once_ && SDL_getenv("ACR_NET_MENU")) { net_menu_once_ = 1; gcmd = GC_NETWORK; }
            }
            if (gcmd == GC_SPLIT || gcmd == GC_LAN || gcmd == GC_ONLINE || gcmd == GC_NETWORK || gcmd == GC_TEST)
                memset(g_fight_emblem, 0, sizeof g_fight_emblem);   /* only the Arena's / Rogue Arena's opponents wear one */
            if (gcmd == GC_SPLIT) {
                /* Two hubs (step 5): player 2's save and AC, their hub on the
                 * first screen; from the next frame the players take turns. */
                gcmd = GC_NONE;
                p2_ensure();
                HUB2_KEEP(0);
                hub2[1] = hub2[0];
                garage_init(&hub2[1].gui);
                hub2[1].gdata = gdata_main;
                SDL_zero(hub2[1].pgate); SDL_zero(hub2[1].vpick);
                hub2[1].mode = 0;
                hub2[0].qn = hub2[1].qn = 0;
                hub2[0].shown_mode = hub2[1].shown_mode = -1;
                p2_parts(hub2[1].parts);
                hub2_ac = ac_data[0];
                {
                    char e2_[160];
                    if (!demo_load(dir, hub2[1].parts, &hub2_ac, e2_, sizeof e2_)) hub2_ac = ac_data[0];
                }
                g_hub_side = 0;
                g_hubs2 = 1;
                hub2_end = 0;
                hub2_go = hub2_vs_go = hub2_together = 0;
                SDL_zero(g_split_out);   /* one screen, split sound, until picked under MULTIPLAYER */
                acr_invite_init(&hub_inv, 0);
                acr_invite_init(&hub2[1].inv, 1);
                hub_offered = 0; hub_theirs_have = 0;
                hub2[1].offered = hub2[1].theirs_have = 0;
                hub2[0].in_n = hub2[1].in_n = 0;
                vpick.open = 0;
                hub2_shown_mode = -1;
                garage_say(&gui, g_split_out.screen_pick > 0 ? "SPLIT SCREEN: PLAYER 2'S HUB IS ON THEIR SCREEN."
                                                       : "SPLIT SCREEN: PLAYER 2'S HUB IS ON THE RIGHT.");
            }
            {   /* testing: ACR_QUICK=vs|coop opens NETWORK from the hub once (its QUICK MATCH is pressed there) */
                static int quick_hub_done_;
                if (SDL_getenv("ACR_QUICK") && !quick_hub_done_ && mode == 0 && gcmd == GC_NONE) { quick_hub_done_ = 1; gcmd = GC_ONLINE; }
            }
            if (gcmd == GC_LAN || gcmd == GC_ONLINE || gcmd == GC_NETWORK) {
                /* LAN and ONLINE are one NETWORK screen now (tabs: LOBBIES / HOST / JOIN). */
                if (gcmd == GC_ONLINE || gcmd == GC_LAN) { nmenu.tab = NET_TAB_LOBBIES; nmenu.row = 0; }
                nmenu.kind = NET_KIND_ALL;
                gcmd = GC_NETWORK;
            }
            if (gcmd == GC_NETWORK) {
                mode = 2;
                nmenu.message_ms = 0;
                for (int i = 0; i < NET_MENU_STAGES; ++i) {
                    const int id = net_menu_stage_at(i);
                    nmenu.stage_ok[i] = id == 0 || net_stage_check(dir, id) != 0;
                }
                if (!nmenu.stage_ok[nmenu.stage_pick]) nmenu.stage_pick = NET_MENU_STAGES - 1;   /* the open floor */
                SDL_StartTextInput(window);
            }
            if (gcmd == GC_SAVE || gcmd == GC_LOAD) {   /* the save list */
                save_init(g_save_slot);   /* (two hubs: player 2's own save in their hub) */
                save_list_open(&slist, gcmd == GC_SAVE ? SL_MODE_SAVE : SL_MODE_LOAD, g_cur_save[g_save_slot]);
                mode = MODE_SAVES;
                gcmd = GC_NONE;
            }
            if (gcmd == GC_NEWGAME) {
                hangar_fresh();
                memset(missions_record(), 0, sizeof *missions_record());
                missions_mail_check();   /* Master of Arena's first mail (chapter 0) */
                g_options[0] = g_options[1] = g_hangar.options;
                arena_new_game();
                int fitted[SLOT_COUNT];
                hangar_parts(fitted);
                if (demo_load(dir, fitted, &ac_data[0], err, sizeof err)) memcpy(parts, fitted, sizeof fitted);
                garage_say(&gui, hangar_save() ? "NEW GAME STARTED. SAVED." : "NEW GAME STARTED (COULD NOT SAVE).");
            }
            if (gcmd == GC_LOAD) {
                if (hangar_load()) {
                    int fitted[SLOT_COUNT];
                    hangar_parts(fitted);
                    if (demo_load(dir, fitted, &ac_data[0], err, sizeof err)) memcpy(parts, fitted, sizeof fitted);
                    garage_say(&gui, "LOADED.");
                } else garage_say(&gui, "NO SAVE TO LOAD.");
            }
            if (gcmd == GC_CHANGED || gcmd == GC_TEST) {
                int fitted[SLOT_COUNT];
                hangar_parts(fitted);
                if (demo_load(dir, fitted, &ac_data[0], err, sizeof err)) memcpy(parts, fitted, sizeof fitted);
                hangar_autosave();
            }
            if (gcmd == GC_AUTOSAVE) {   /* DATA > AUTO SAVE, just flipped: going on saves at once */
                if (!g_settings.autosave) garage_say(&gui, "AUTO SAVE OFF. ONLY DATA > SAVE SAVES NOW.");
                else garage_say(&gui, hangar_save() ? "AUTO SAVE ON. GAME SAVED." : "AUTO SAVE ON (COULD NOT SAVE).");
            }
            if (gcmd == GC_TEST) {   /* AC TEST: the test arena, the target built like you */
                mode = 1;
                /* AC TEST's own stage, not the last menu fight's (a mission's map
                 * would bring its units and script along). */
                g_stage_on = 0;
                fight_world(0);
                if (g_test_stage >= 0) {
                    if (stage_ready(g_test_stage)) g_stage_on = 1;
                    else {
                        demo_stage tmp;
                        if (demo_stage_load(dir, g_test_stage, &tmp)) {
                            if (g_stage.ok) demo_stage_free(&g_stage);
                            g_stage = tmp; g_test_boundary = 0; g_stage_id = g_test_stage; g_stage_on = 1;
                        }
                    }
                }
                def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
                battle.count = 0;   /* 1v1 (a solo MoA mission flew with count 1) */
                /* [Gen2] AC2 MISSIONS: you alone against the mission's units (no opponent AC) */
                if (gen2_mission_now()) { battle.count = 1; battle.f[0].team = 0; if (g_gen2_menu_ai) g_ai_mode = 0, g_gen2_menu_ai = 0; }
                /* [Gen 2] TEST OPPONENT: GEN 2 TEST AC, AI: the computer pilot flies it
                 * (else AC TEST's target stands still until BACK+UP / F4). */
                if (ACR_GEN2 && g_settings.gen2_test == 2 && !g_ai_mode && !gen2_mission_now()) g_ai_mode = ACR_GEN1_AI_BALANCED;
                if (ACR_GEN2) gen2_pick_opponent();   /* [Gen2] SETTINGS > TEST OPPONENT > GEN 2 OPPONENT */
                if (ACR_GEN2) {   /* [Gen2] B1: GEN 2 PILOT: you fly an AC2 AC, its own weapons */
                    gen2_pilot_off();
                    gen2_pilot_pick(0);
                    g_g2p[0].on = GEN2_PILOT_ON() && !two_players;
                    if (g_g2p[0].on) {
                        int pp_[SLOT_COUNT];
                        memcpy(pp_, parts, sizeof pp_);
                        gen2_pilot_parts(0, dir, pp_);
                        demo_load(dir, pp_, &ac_data[0], err, sizeof err);
                    }
                }
                memcpy(parts2, parts, sizeof parts2);
                gen2_opponent_parts(dir, parts2);     /* [Gen2] its own AC2 weapon */
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                set_rate(&clock, def, g_tick_rate);
                set_rate(&clock, def2, g_tick_rate);
                SETUP_FIGHTERS();
                prevs[0] = *P; prevs[1] = *T;
                last = SDL_GetTicksNS();
            }
        }
        /* ---- Linked to a network partner, each in their own hub (step 3) ---- */
    hub_link:;   /* (the other menu screens come here after drawing: MENU_PRESENT) */
        if (hub_linked && gcmd == GC_NET_DISCONNECT) HUB_DROP("DISCONNECTED.");
        if (g_hubs2 && gcmd == GC_NET_DISCONNECT) hub2_end = 1;   /* split screen: one hub again (next frame's top) */
        if (g_hubs2 && (gcmd == GC_SPLIT_SCREEN_NEXT || gcmd == GC_SPLIT_SOUND_NEXT)) {   /* MULTIPLAYER > P2 SCREEN / SOUND */
            split_out *const so_ = &g_split_out;
            split_outputs(so_, window);
            if (gcmd == GC_SPLIT_SOUND_NEXT) so_->sound_pick = (so_->sound_pick + 1) % (SPLIT_SOUND_DEVICE + so_->audio_outs);
            /* ONE (side by side) -> ONE, STACKED -> each other screen -> ONE */
            else if (!so_->screen_pick && !so_->stack) so_->stack = 1;
            else if (!so_->screen_pick) { so_->stack = 0; so_->screen_pick = so_->screens ? 1 : 0; }
            else so_->screen_pick = (so_->screen_pick + 1) % (so_->screens + 1);
            split_output_rows(so_);
        }

        HUB_PINS();   /* step 4: the partner's open offer, pinned at the top of its menu */
        /* Step 4: READY on a pinned listing (ARENA / MISSIONS), or JOIN, the
         * hub's pinned MULTIPLAYER row (READY on whatever the partner has open). */
        #define HUB_SAY(t_) do { if (mode == MODE_ARENA) arena_say(t_); else if (mode == MODE_MISSIONS) missions_say(t_); \
                                 else garage_say(&gui, (t_)); } while (0)
        if (SDL_getenv("ACR_HUB_LOG") && gcmd != GC_NONE) SDL_Log("hub: side %d command %d (theirs %d, mine %d, mode %d)", g_hub_side, gcmd, hub_inv.theirs.kind, hub_inv.mine.kind, mode);
        if (HUB_ON() && gcmd == GC_NET_JOIN) {
            const int k_ = hub_inv.theirs.kind;
            if (k_ == ACR_INVITE_NONE) garage_say(&gui, "YOUR PARTNER HAS NOTHING OPEN.");
            else if (k_ == ACR_INVITE_VERSUS) gcmd = GC_NET_VERSUS;   /* the same as VERSUS: accepts theirs */
            /* owner, 2026-12-06: one JOIN at the top of MULTIPLAYER starts it;
             * no going into ARENA / MISSIONS for the pinned listing (still there) */
            else if (k_ == ACR_INVITE_ARENA || k_ == ACR_INVITE_ROGUE || k_ == ACR_INVITE_MISSION) hub_ready_req = 1;
            else garage_say(&gui, "THAT CAN'T BE JOINED YET.");
        }
        if (HUB_ON() && hub_ready_req) {
            hub_ready_req = 0;
            uint8_t out_[ACR_INVITE_MSG_MAX];
            const int k_ = hub_inv.theirs.kind;
            if (k_ == ACR_INVITE_ROGUE) {   /* their Rogue Arena run: nothing of ours is needed */
                HUB_SEND(out_, acr_invite_cancel(&hub_inv, out_));
                HUB_SEND(out_, acr_invite_ready(&hub_inv, out_));
                hub_offered = 0;
                pgate.open = 0;
                HUB_SAY("READY. STARTING...");
            }
            else if (k_ != ACR_INVITE_ARENA && k_ != ACR_INVITE_MISSION) HUB_SAY("YOUR PARTNER HAS NOTHING OPEN.");
            else if (!hub_theirs_have || hub_theirs.kind != k_) HUB_SAY("WAITING FOR THE FIGHT'S DETAILS...");
            else if (k_ == ACR_INVITE_MISSION && !missions_launch_variant(hub_theirs.mission, hub_theirs.variant))
                HUB_SAY("THAT MISSION ISN'T IN YOUR IMPORT.");
            else {
                acr_gen1_fit_numbers n_;
                if (acr_gen1_garage_check(&g_hangar, &g_catalog, &n_)) HUB_SAY("YOUR AC CAN'T SORTIE: FIX IT IN THE GARAGE.");
                else {
                    HUB_SEND_BUILD();
                    HUB_SEND(out_, acr_invite_cancel(&hub_inv, out_));
                    HUB_SEND(out_, acr_invite_ready(&hub_inv, out_));
                    hub_offered = 0;
                    pgate.open = 0;   /* our own offer (if any) went */
                    HUB_SAY("READY. STARTING...");
                }
            }
        }
        hub_ready_req = 0;
        if (HUB_ON() && gcmd == GC_NET_VERSUS) {
            uint8_t out_[ACR_INVITE_MSG_MAX];
            if (hub_inv.theirs.kind == ACR_INVITE_VERSUS) {
                /* the partner's versus is open: accept it (ours, if any, goes) */
                HUB_SEND_BUILD();   /* each fights with their current AC */
                HUB_SEND(out_, acr_invite_cancel(&hub_inv, out_));
                HUB_SEND(out_, acr_invite_ready(&hub_inv, out_));
                vpick.open = 0;
                if (SDL_getenv("ACR_HUB_LOG")) SDL_Log("hub: side %d readies the versus", g_hub_side);
                garage_say(&gui, "READY. STARTING VERSUS...");
            } else vs_pick_open(&vpick, nmenu.stage_pick);   /* stage and time limit first */
        }
        if (HUB_ON() && vpick_res == VP_OFFER) {
            uint8_t out_[ACR_INVITE_MSG_MAX];
            char label_[ACR_INVITE_LABEL];
            const int st_ = net_menu_stage_at(vpick.stage);
            SDL_snprintf(label_, sizeof label_, "VERSUS: %s", net_menu_stage_name(st_));
            HUB_SEND_BUILD();
            HUB_SEND(out_, acr_invite_offer_send(&hub_inv, ACR_INVITE_VERSUS, (uint32_t)st_, (uint32_t)vpick.rules, label_, out_));
            SDL_Log("netplay: hub: offered %s, rules %d (side %d)", label_, vpick.rules, g_hub_side);
        }
        if (HUB_ON() && vpick_res == VP_CANCEL && hub_inv.mine.kind == ACR_INVITE_VERSUS) {
            uint8_t out_[ACR_INVITE_MSG_MAX];
            HUB_SEND(out_, acr_invite_cancel(&hub_inv, out_));
            garage_say(&gui, "VERSUS OFFER WITHDRAWN.");
        }
        vpick_res = VP_NONE;
        if (!HUB_ON()) vpick.open = 0;
        if (HUB_ON() && hub_rogue_offer) {   /* ROGUE ARENA > CO-OP: offered, pinned at the top of their ARENA */
            uint8_t out_[ACR_INVITE_MSG_MAX];
            HUB_SEND(out_, acr_invite_offer_send(&hub_inv, ACR_INVITE_ROGUE, 0, 0, "ROGUE ARENA CO-OP", out_));
            SDL_Log("netplay: hub: offered ROGUE ARENA CO-OP (side %d)", g_hub_side);
        }
        if (HUB_ON() && hub_rogue_cancel && hub_inv.mine.kind == ACR_INVITE_ROGUE) {
            uint8_t out_[ACR_INVITE_MSG_MAX];
            HUB_SEND(out_, acr_invite_cancel(&hub_inv, out_));
        }
        if (hub_inv.mine.kind == ACR_INVITE_ROGUE && mode != MODE_ROGUE) {   /* (left some other way: the offer goes) */
            uint8_t out_[ACR_INVITE_MSG_MAX];
            HUB_SEND(out_, acr_invite_cancel(&hub_inv, out_));
            rogue_partner_wait(0);
        }
        hub_rogue_offer = hub_rogue_cancel = 0;
        /* (also during a solo fight while linked: the partner must keep hearing from us) */
        /* (two hubs on one PC: the same messages, from this player's line) */
        #define HUB_RECV(buf_, cap_) (g_hubs2 ? hub2_in_pop(hub2[g_hub_side & 1].in, &hub2[g_hub_side & 1].in_n, (buf_), (cap_)) \
                                              : net ? net_link_msg_recv(net, (buf_), (cap_)) : 0)
        /* (not while a Rogue Arena run together is on: its own messages, read by rogue_tick) */
        if ((hub_linked && net && !hub_launch && !rogue_coop_online() && (mode != MODE_FIGHT || !g_net)) || (g_hubs2 && mode != MODE_FIGHT)) {
            const Uint64 hub_now_ = SDL_GetTicks();
            if (net && !g_hubs2) net_link_service(net, hub_now_, 0);
            static uint8_t hub_msg_[ACR_MSG_MAX];
            int hn_;
            while ((net || g_hubs2) && (hn_ = HUB_RECV(hub_msg_, (int)sizeof hub_msg_)) > 0) {
                if ((hn_ == 1 && hub_msg_[0] == 'Q') || hub_msg_[0] == 'D') continue;   /* late from a fight we both left */
                if (hub_msg_[0] == 'B' && (hn_ == 1 + 4 * NET_PARTS + NET_PAINT ||
                                           hn_ == 1 + 4 * NET_PARTS + NET_PAINT + NET_GEN2_BYTES)) {   /* the partner's build */
                    SDL_zero(hub_pgen2);   /* [Gen2] B5: their Gen 2 AC, when sent */
                    if (ACR_GEN2 && hn_ > 1 + 4 * NET_PARTS + NET_PAINT) net_gen2_get(hub_msg_ + 1 + 4 * NET_PARTS + NET_PAINT, &hub_pgen2);
                    for (int i_ = 0; i_ < NET_PARTS; ++i_) {
                        uint32_t v_ = 0;
                        for (int j_ = 0; j_ < 4; ++j_) v_ |= (uint32_t)hub_msg_[1 + i_ * 4 + j_] << (j_ * 8);
                        hub_pparts[i_] = (int)v_;
                    }
                    memcpy(hub_ppaint, hub_msg_ + 1 + 4 * NET_PARTS, NET_PAINT);
                    hub_pbuild_have = 1;
                    continue;
                }
                if (hub_msg_[0] == 'F' && hn_ == 1 + (int)sizeof(hub_coop_setup)) {   /* the partner's offered fight */
                    memcpy(&hub_theirs, hub_msg_ + 1, sizeof hub_theirs);
                    hub_theirs_have = 1;
                    continue;
                }
                if (hub_msg_[0] != ACR_INVITE_TAG) {   /* other menu messages: nothing uses them in the hub yet */
                    SDL_Log("netplay: hub: message '%c' (%d bytes) not for the hub, dropped", hub_msg_[0], hn_);
                    continue;
                }
                uint8_t out_[ACR_INVITE_MSG_MAX];
                int on_ = 0;
                const uint32_t seed_ = (uint32_t)SDL_GetTicksNS() ^ (0x9e3779b9u * ++hub_seed_n);
                const acr_invite_event ev_ = acr_invite_recv(&hub_inv, hub_msg_, hn_, seed_, out_, &on_);
                if (SDL_getenv("ACR_HUB_LOG")) SDL_Log("hub: side %d got '%c%c' -> event %d, answer %d", g_hub_side, hub_msg_[0], hub_msg_[1], ev_, on_);
                HUB_SEND(out_, on_);   /* the picker's LAUNCH */
                if (ev_ == ACR_INVITE_EV_OFFER) {   /* step 4: a notice on any screen; READY is on the pinned listing */
                    const int k_ = hub_inv.theirs.kind;
                    partner_notice(k_ == ACR_INVITE_VERSUS ? "PARTNER OFFERS VERSUS: JOIN IN MULTIPLAYER" :
                                   k_ != ACR_INVITE_NONE ? "PARTNER WAITS: JOIN IN MULTIPLAYER" : "PARTNER WAITS");
                    if (k_ == ACR_INVITE_VERSUS && hub_inv.mine.kind == ACR_INVITE_VERSUS)
                        garage_say(&gui, "PARTNER WANTS VERSUS TOO: B, THEN READY ON THEIRS.");
                }
                if (ev_ == ACR_INVITE_EV_GONE) partner_notice("PARTNER CANCELLED.");
                garage_set_partner_offer(hub_inv.theirs.kind != ACR_INVITE_NONE);
                if (ev_ == ACR_INVITE_EV_LAUNCH && g_hubs2) {
                    /* Two hubs: the fight is the split screen one. Versus: built on
                     * player 1's next frame. Player 1's Arena fight / mission: the
                     * partner step's "together", there. */
                    if (hub_inv.launch.kind == ACR_INVITE_VERSUS) {
                        hub2_go = 1; hub2_go_stage = (int)hub_inv.launch.id; hub2_go_rules = (int)hub_inv.launch.arg;
                    } else if (hub_inv.launch.kind == ACR_INVITE_ROGUE) {
                        if (hub_inv.launch_mine && mode == MODE_ROGUE) {
                            /* The picker's frame, their save in place: the run's co-op
                             * screens, player 1 of the run = the picker (fighter 0). */
                            rogue_partner_wait(0);
                            rogue_open_coop(g_hangar.pilot_name, g_hangar.ac_name);
                            hub2_rogue = g_hub_side + 1;
                            g_split_session = 1;
                            g_split_flip = g_hub_side == 1;
                            g_split_left[0] = g_split_left[1] = 0;
                        }
                    } else if (hub_inv.launch_mine) hub2_together = g_hub_side + 1;   /* on the picker's next frame */
                    vpick.open = 0;
                    hub_offered = 0;
                    SDL_Log("split screen: %s launched (player %d's)", hub_inv.launch.label,
                            (hub_inv.launch_mine ? g_hub_side : 1 - g_hub_side) + 1);
                    acr_invite_clear(&hub_inv);
                    break;
                }
                if (ev_ == ACR_INVITE_EV_LAUNCH && hub_inv.launch.kind == ACR_INVITE_ROGUE) {
                    /* Rogue Arena co-op over the link (step 6 part 2): the run's
                     * online session on both PCs, the picker keeping the run as
                     * its player 1; the link stays main.c's (hub_rogue_net). */
                    const int mine_ = hub_inv.launch_mine;
                    acr_invite_clear(&hub_inv);
                    garage_set_partner_offer(0);
                    hub_offered = 0; pgate.open = 0; vpick.open = 0;
                    rogue_partner_wait(0);
                    if (mine_ && mode != MODE_ROGUE) {   /* we had left the screen as their READY came */
                        rogue_coop_net_tell_left(net);
                        break;
                    }
                    if (!mine_) {
                        { char sp_[1200]; save_path(sp_, sizeof sp_); rogue_set_save(sp_); } rogue_open(g_hangar.pilot_name, g_hangar.ac_name);
                        mode = MODE_ROGUE; gui.screen = 0;
                    }
                    rogue_set_partner(0);
                    hub_link_side = net_info.local;
                    rogue_coop_hub_begin(net, &net_info, mine_);
                    hub_rogue_net = 1;
                    rogue_net_over = 0;
                    net_link_touch(net, SDL_GetTicks());
                    SDL_Log("netplay: hub: ROGUE ARENA CO-OP launched (%s), you are the run's player %d",
                            mine_ ? "our offer" : "partner's", mine_ ? 1 : 2);
                    break;
                }
                if (ev_ == ACR_INVITE_EV_LAUNCH &&
                    (hub_inv.launch.kind == ACR_INVITE_ARENA || hub_inv.launch.kind == ACR_INVITE_MISSION)) {
                    /* Arena / mission co-op: built below, from the picker's fight */
                    hub_coop_mine = hub_inv.launch_mine;
                    hub_coop_go = hub_inv.launch.kind;
                    net_info.seed = hub_inv.launch_seed;
                    if (hub_coop_mine) { pgate.open = 0; hub_offered = 0; }
                    SDL_Log("netplay: hub: %s launched (%s), seed %08x", hub_inv.launch.label,
                            hub_coop_mine ? "our offer" : "partner's", (unsigned)net_info.seed);
                    break;
                }
                if (ev_ == ACR_INVITE_EV_LAUNCH) {
                    if (hub_inv.launch.kind == ACR_INVITE_VERSUS) {
                        /* the fight's setup comes from the LAUNCH, not the handshake */
                        net_info.stage = (int)hub_inv.launch.id;
                        net_info.seed = hub_inv.launch_seed;
                        hub_vs_round_ms = vs_rules_round_ms((int)hub_inv.launch.arg);
                        vpick.open = 0;
                        /* each with their current AC (sent as 'B' with the offer / ready),
                         * not the builds from when the link opened */
                        if (hub_pbuild_have) {
                            int f_[SLOT_COUNT];
                            hangar_parts(f_);
                            const int me_ = net_info.local;
                            for (int i_ = 0; i_ < NET_PARTS; ++i_) {
                                net_info.parts[me_][i_] = i_ < SLOT_COUNT ? f_[i_] : g_hangar.options;
                                net_info.parts[1 - me_][i_] = hub_pparts[i_];
                            }
                            memcpy(net_info.paint[me_], g_hangar.paint, NET_PAINT);
                            memcpy(net_info.paint[1 - me_], hub_ppaint, NET_PAINT);
                        }
                        /* [Gen2] B5: each player's Gen 2 AC, if they fly one */
                        SDL_zero(net_info.gen2);
                        if (ACR_GEN2) {
                            net_gen2_mine(&net_info.gen2[net_info.local]);
                            if (hub_pbuild_have) net_info.gen2[1 - net_info.local] = hub_pgen2;
                        }
                        net_info.coop_ai = 0;
                        net_info.rogue = 0;
                        SDL_Log("netplay: hub: versus launched (%s offer), stage %d, seed %08x",
                                hub_inv.launch_mine ? "our" : "partner's", net_info.stage, (unsigned)net_info.seed);
                        hub_launch = 1;
                        mode = 3;
                        break;
                    }
                    SDL_Log("netplay: hub: launch of kind %d not handled yet", hub_inv.launch.kind);
                }
            }
            if (net && hub_coop_go) {
                /* Online co-op (multiplayer step 3): both PCs build the same fight
                 * from the picker's info and run it on rollback. Fighter 0 the
                 * host's AC, 1 the guest's; the Arena: two copies of the
                 * opponent (2, 3); a mission: its opponent (2), as split screen. */
                const hub_coop_setup *cs_ = hub_coop_mine ? &hub_mine : &hub_theirs;
                const int arena_ = cs_->kind == ACR_INVITE_ARENA, me_ = net_info.local;
                if (!arena_ && !hub_coop_mine) missions_launch_variant(cs_->mission, cs_->variant);   /* M.fly = the picker's */
                if (!arena_ && hub_coop_mine) missions_go();
                int mine_[NET_PARTS];
                {
                    int f_[SLOT_COUNT];
                    hangar_parts(f_);
                    for (int i_ = 0; i_ < SLOT_COUNT; ++i_) mine_[i_] = f_[i_];
                    mine_[SLOT_COUNT] = g_hangar.options;
                }
                const int *hp_ = me_ == 0 ? mine_ : hub_pparts, *gp_ = me_ == 0 ? hub_pparts : mine_;
                for (int i_ = 0; i_ < SLOT_COUNT; ++i_) { parts[i_] = hp_[i_]; parts2[i_] = gp_[i_]; }
                g_options[0] = (uint16_t)hp_[SLOT_COUNT];
                g_options[1] = (uint16_t)gp_[SLOT_COUNT];
                demo_load(dir, parts, &ac_data[0], err, sizeof err);
                demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                memcpy(g_net_paint[0], me_ == 0 ? (const uint8_t *)g_hangar.paint : hub_ppaint, NET_PAINT);
                memcpy(g_net_paint[1], me_ == 0 ? hub_ppaint : (const uint8_t *)g_hangar.paint, NET_PAINT);
                g_net_paint_on[0] = g_net_paint_on[1] = 1;
                const rogue_fight *sf_ = &cs_->f;
                const int foes_ = arena_ ? 2 : 1;
                SDL_zero(g_fight_emblem);
                for (int k_ = 0; k_ < foes_; ++k_) {
                    memcpy(parts_ai[k_], sf_->parts[1], sizeof parts_ai[k_]);
                    demo_load(dir, parts_ai[k_], &ac_data[2 + k_], err, sizeof err);
                    g_plus_ai[k_] = sf_->plus[1];
                    g_paint_on[2 + k_] = 1;
                    memcpy(g_paint[2 + k_], sf_->colours[1], sizeof g_paint[2 + k_]);
                    g_fight_emblem[2 + k_] = sf_->emblem[1];
                }
                g_paint_on[0] = g_paint_on[1] = 0;
                g_rogue_prof = sf_->ai;
                g_ai_mode = 0; g_autopilot = 0; two_players = 1;
                human_plus = 0; g_plus2 = 0; g_landing_anim = 0; show_help = 0;
                g_split_coop = 0;
                fight_world(1);
                if (sf_->stage > 0 && !stage_ready(sf_->stage)) {
                    demo_stage tmp;
                    if (demo_stage_load(dir, sf_->stage, &tmp)) {
                        if (g_stage.ok) demo_stage_free(&g_stage);
                        g_stage = tmp; g_test_boundary = 0;
                        g_stage_id = sf_->stage;
                    }
                }
                g_stage_on = sf_->stage > 0 && stage_ready(sf_->stage);
                g_rogue_fight = arena_ ? 2 : 3;
                net_rate_was = g_tick_rate;
                g_tick_rate = 60;
                g_round_clock = cs_->round_ms > 0;
                g_round_start_ms = cs_->round_ms > 0 ? cs_->round_ms : ROUND_MS;
                g_coop_behind = !arena_;
                battle.count = (uint8_t)(2 + foes_);
                for (int k_ = 0; k_ < battle.count; ++k_) {
                    set_rate(&clock, &ac_data[k_].def, g_tick_rate);
                    ac_data[k_].def.stage = g_stage_on ? &g_stage.collision : NULL;
                    ac_data[k_].def.landing_guess = 0;
                }
                battle.stage = g_stage_on ? &g_stage.collision : NULL;
                battle.step_ms = (uint16_t)(1000 / g_tick_rate);
                battle.step_rate = def->step_rate;
                battle.gen1_rate = def->gen1_rate;
                SETUP_FIGHTERS();
                const int solo_ = !arena_ && missions_solo();
                if (!arena_) {
                    battle.mission.foe = 2;
                    if (missions_rule() == ACR_GEN1_OWN_P4_ALTERNATE && g_stage_on) {
                        /* P4 Alternate's own starts: the opponent on its spot, player 2 beside player 1 */
                        spot_spawn(&battle.f[2].ac, &ac_data[2].def, &acr_gen1_p4_alt_start[1]);
                        acr_gen1_mission_spot beside = acr_gen1_p4_alt_start[0];
                        const uint16_t yaw_ = (uint16_t)(beside.facing & 4095);
                        beside.x += (int32_t)((int64_t)-600 * acr_gen1_sin(yaw_) / 4096);
                        beside.z += (int32_t)((int64_t)-600 * acr_gen1_cos(yaw_) / 4096);
                        spot_spawn(T, def2, &beside);
                    }
                    if (solo_) {   /* a Master of Arena mission: no opponent AC (fighter 2 out, far under the map) */
                        battle.f[2].ap = 0;
                        battle.f[2].ac.y = battle.f[2].ac.py = battle.f[2].ac.sy = 200000 * 64;
                    }
                }
                acr_gen1_battle_retarget(&battle);
                NET_CLEAN_START();
                net_start = battle;
                net_start.rng = net_info.seed;
                net_start.tick_phase = 0;
                acr_gen1_match_rules rules;
                SDL_zero(rules);
                rules.round_ms = g_round_clock ? g_round_start_ms : 0;
                rules.next_round_ms = 0;              /* one round */
                rules.arena_half = g_stage_on ? 0 : ARENA;
                rules.ai_half = g_stage_on ? g_stage.half : ARENA;
                rules.ai_seed = net_info.seed;
                if (arena_ && net_info.intro) {   /* the intro: Arena fights, the host's FIGHT INTRO */
                    rules.intro_ms = ACR_GEN1_INTRO_MS;
                    g_intro_mode = "ARENA MATCH";
                    intro_clear_names();
                    for (int k_ = 0; k_ < 2; ++k_) intro_name(k_, net_info.name[k_], net_info.pilot[k_]);
                    for (int k_ = 2; k_ < battle.count; ++k_) intro_name_pair(k_, sf_->name[1]);
                }
                for (int k_ = 2; k_ < battle.count; ++k_) {
                    if (solo_ && k_ == 2) continue;
                    rules.ai_mask |= (uint16_t)(1u << k_);
                    rules.ai[k_] = ai_profile(arena_ ? AI_ROGUE : ACR_GEN1_AI_BALANCED);
                }
                acr_rb_init(&net_rb, me_, net_info.delay, &net_start, &rules);
                SDL_zero(g_sect);
                g_sect.on = 1;
                net_sect_send(net, 0, 0, &net_rb.cur);
                battle = net_rb.cur.b;
                refresh_model(0, dir, parts, ac_data[0].model);
                refresh_model(1, dir, parts2, ac_data[1].model);
                net_weapon_muzzles(0, &ac_data[0]);
                net_weapon_muzzles(1, &ac_data[1]);
                for (int k_ = 0; k_ < ACR_GEN1_MAX_FIGHTERS; ++k_) prevs[k_] = battle.f[k_].ac;
                net_skip_cool = 0; net_lost = 0; net_skips = 0; net_wait_since = 0;
                switch_pressed[0] = switch_pressed[1] = blade_pressed[0] = blade_pressed[1] = 0;
                target_pressed[0] = target_pressed[1] = 0;
                back_held = 0;
                g_partner_quit_fight = 0;
                g_net = 1;
                g_hangar_fighter = me_;
                hub_coop = g_rogue_fight;
                hub_coop_go = 0;
                hub_left_at = 0;
                if (!arena_) { g_radio_until = 0; radio_say(missions_radio(0)); }
                SDL_Log("netplay: hub: online co-op %s, you are player %d, stage %d", arena_ ? "ARENA 2V2" : cs_->mission,
                        me_ + 1, sf_->stage);
                rogue_over_at = give_up_until = 0;
                mode = 1;
                last = SDL_GetTicksNS();
                net_link_touch(net, SDL_GetTicks());
                continue;
            }
            if (net && !hub_launch && (net_link_peer_left(net) || net_link_quiet_ms(net, hub_now_) > HUB_QUIET_MS)) {
                HUB_DROP("PARTNER DISCONNECTED.");
                if (mode >= MODE_NET_FIRST && mode <= MODE_NET_LAST) mode = 0;
            }
        }
        if (hub_drawn_) goto present;
        /* A lobby lives only while its link waits for player 2 (net_lobby.h). */
        if ((lobby_hosting() || lobby_joining()) && !(net && net_online && (mode == 3 || mode == 5))) {
            lobby_host_end();
            lobby_join_end();
        }
        /* QUICK MATCH (quick_match.h): host our own quick lobby (a random
         * stage this import has; not on the LAN list: LAN players would go to
         * the hubs), or the AI fill-in when the link can't open. */
        #define QUICK_HOST_OPEN() do {                                                       \
            int own_[SLOT_COUNT], st_[NET_MENU_STAGES], sn_ = 0;                             \
            hangar_parts(own_);                                                              \
            for (int i_ = 0; i_ < NET_MENU_STAGES; ++i_)                                     \
                if (nmenu.stage_ok[i_] && net_menu_stage_at(i_) > 0) st_[sn_++] = net_menu_stage_at(i_); \
            net_status[0] = 0;                                                               \
            net_online = 1;                                                                  \
            g_net_lan_hidden = 1;                                                            \
            g_net_host_listed = 1;                                                           \
            net = net_open(dir, NULL, 1, sn_ ? st_[SDL_rand(sn_)] : 0, nmenu.delay,           \
                           quick_kind() == QUICK_COOP ? 2 : 0, ACR_GEN1_AI_BALANCED, own_, net_status, sizeof net_status); \
            net_open_ms = now_ms;                                                            \
            net_readback = 0;                                                                \
            brief_msg[0] = 0;                                                                \
            if (net) { mode = 3; SDL_Log("quick match: no one waiting, hosting a quick lobby"); } \
            else { g_quick_go = quick_kind(); quick_end(); g_quick_net = 0; mode = 2; }       \
        } while (0)
        if (mode >= MODE_NET_FIRST && mode <= MODE_NET_LAST) {
            const Uint64 now_ms = SDL_GetTicks();
            static Uint64 net_last_ms;
            /* (a gap, such as a fight in between, isn't screen time: a message said on return stays up) */
            const int elapsed = net_last_ms && now_ms - net_last_ms < 250 ? (int)(now_ms - net_last_ms) : 0;
            net_last_ms = now_ms;
            if (net_action == GA_NONE && (mode == 2 || mode == 5)) net_action = pad_direction(pads[0], now_ms);   /* menu + briefing editor */
            if (net_action == GA_NONE) net_action = script_action();
            if (mode == 2) {
                if (!finder) finder = net_finder_open(dir, update_build_number());
                nmenu.found_n = net_finder_poll(finder, now_ms, nmenu.found, NET_MENU_FOUND);
                nmenu.lobby_state = lobby_browse(now_ms, dir, update_build_number(), nmenu.lobbies, NET_MENU_LOBBIES, &nmenu.lobby_n);
                net_menu_merge(&nmenu);
                char join_to[256];
                net_menu_command c = NM_NONE;
                if (quick_step() == QS_LOOK) {   /* QUICK MATCH looking: only B / Esc */
                    if (net_action == GA_CANCEL) { quick_end(); g_quick_net = 0; net_menu_say(&nmenu, "QUICK MATCH CANCELLED."); }
                } else c = net_menu_input(&nmenu, net_action, net_action_keys, join_to, sizeof join_to);
                {   /* testing: ACR_QUICK=vs|coop presses QUICK MATCH once the screen is up */
                    static int quick_env_done_;
                    const char *qe_ = SDL_getenv("ACR_QUICK");
                    if (qe_ && !quick_env_done_ && c == NM_NONE) {
                        quick_env_done_ = 1;
                        nmenu.quick = SDL_strcmp(qe_, "coop") ? QUICK_VS : QUICK_COOP;
                        c = NM_QUICK;
                    }
                }
                if (c == NM_QUICK) { quick_begin(nmenu.quick, now_ms); g_quick_net = nmenu.quick; }
                if (quick_step() == QS_LOOK) {
                    net_found qp_;
                    const quick_action qa_ = quick_look(now_ms, nmenu.lobby_state, nmenu.lobbies, nmenu.lobby_n, &qp_);
                    if (qa_ == QA_JOIN) {   /* someone is waiting: as picking their lobby */
                        SDL_strlcpy(join_to, qp_.addr, sizeof join_to);
                        nmenu.join_lobby = qp_.id;
                        nmenu.quick = qp_.quick;
                        c = NM_JOIN_LOBBY;
                        quick_set_step(QS_JOIN, now_ms);
                        SDL_Log("quick match: joining %s's quick lobby %08x", qp_.name, (unsigned)qp_.id);
                    }
                    if (qa_ == QA_HOST) { quick_set_step(QS_HOST, now_ms); QUICK_HOST_OPEN(); }
                    if (qa_ == QA_AI) { g_quick_go = quick_kind(); quick_end(); g_quick_net = 0; }
                }
                if (c == NM_BACK) { mode = 0; gui.screen = 0; SDL_StopTextInput(window); }
                if (c == NM_JOIN_BRIEF) {
                    brief_edit_start(&bedit, ACR_BRIEF_OFFER);
                    bedit_host = 0;
                    mode = 5;
                }
                if (c == NM_JOIN_LOBBY) {
                    /* An open lobby: straight to the host's address, as a briefing
                     * would; the relay tells the host ours so it lets us in. */
                    int own[SLOT_COUNT];
                    hangar_parts(own);
                    for (int i = 0; i < nmenu.lobby_n; ++i)
                        if (nmenu.lobbies[i].id == nmenu.join_lobby) SDL_strlcpy(lobby_name, nmenu.lobbies[i].name, sizeof lobby_name);
                    SDL_strlcpy(brief_join, join_to, sizeof brief_join);
                    net_status[0] = 0;
                    net_online = 1;
                    g_quick_net = nmenu.quick;   /* a quick lobby: the match starts straight away (no hubs) */
                    net = net_open(dir, brief_join, 1, 0, 0, 0, 0, own, net_status, sizeof net_status);
                    net_open_ms = now_ms;
                    brief_msg[0] = 0;
                    if (net) lobby_join_begin(nmenu.join_lobby);
                    SDL_Log("netplay: joining lobby %08x at %s", (unsigned)nmenu.join_lobby, brief_join);
                    if (!net && quick_step()) { g_quick_go = quick_kind(); quick_end(); g_quick_net = 0; mode = 2; }
                    mode = net ? 3 : 4;
                }
                if (c == NM_PARTY_HOST || c == NM_PARTY_JOIN) {   /* a big match (net_party.h) */
                    int own[SLOT_COUNT];
                    hangar_parts(own);
                    net_status[0] = 0;
                    g_party_acs = nmenu.big_acs;
                    g_big_teams = nmenu.big_teams;
                    SDL_strlcpy(g_party_mission, nmenu.big_mode ? nmenu.big_mission_id[nmenu.big_mode - 1] : "", sizeof g_party_mission);
                    if (net_menu_big_arena(&nmenu)) {   /* co-op Arena: "A<arena>.<rank>" names the opponent on every PC */
                        int fa_ = 0, fr_ = 0;
                        arena_coop_at(nmenu.big_foe, &fa_, &fr_, NULL, 0);
                        SDL_snprintf(g_party_mission, sizeof g_party_mission, "A%d.%d", fa_, fr_);
                    }
                    g_party_vs = nmenu.big_mode && nmenu.big_mission_vs[nmenu.big_mode - 1];
                    party = party_open(dir, c == NM_PARTY_JOIN ? join_to : NULL, net_menu_stage(&nmenu), own, net_status,
                                       sizeof net_status);
                    net_open_ms = now_ms;
                    mode = party ? 3 : 4;
                }
                if (c == NM_HOST || c == NM_JOIN || c == NM_HOST_ONLINE) {
                    int own[SLOT_COUNT];
                    hangar_parts(own);
                    net_status[0] = 0;
                    net_online = c == NM_HOST_ONLINE;
                    g_net_lan_hidden = c != NM_JOIN && !nmenu.host_lan;
                    g_net_host_listed = nmenu.host_list;
                    /* No game type is picked on this screen any more (each player picks in
                     * their own hub once connected); the link still opens as versus on
                     * the default stage until the hub-over-network step lands. */
                    net = net_open(dir, c == NM_JOIN ? join_to : NULL, net_online, net_menu_stage(&nmenu), nmenu.delay,
                                   0, nmenu.ai_preset, own, net_status, sizeof net_status);
                    net_open_ms = now_ms;
                    net_readback = 0;
                    brief_msg[0] = 0;
                    mode = net ? 3 : 4;
                }
            } else if (mode == 5) {
                /* Entering a briefing (player 2) or a read-back (player 1). */
                net_addr to;
                const brief_result r = brief_edit_input(&bedit, net_action, &to);
                if (net_paste || r == BE_PASTE) {
                    char *clip = SDL_GetClipboardText();
                    brief_edit_paste(&bedit, clip);
                    SDL_free(clip);
                }
                if (r == BE_CANCEL) mode = bedit_host ? 3 : 2;
                if (r == BE_DONE && bedit_host) {
                    net_link_punch(net, &to);
                    net_readback = 1;
                    mode = 3;
                } else if (r == BE_DONE) {
                    int own[SLOT_COUNT];
                    hangar_parts(own);
                    SDL_snprintf(brief_join, sizeof brief_join, "%d.%d.%d.%d:%d", to.ip[0], to.ip[1], to.ip[2], to.ip[3], to.port);
                    net_status[0] = 0;
                    net_online = 1;
                    net = net_open(dir, brief_join, 1, 0, 0, 0, 0, own, net_status, sizeof net_status);
                    net_open_ms = now_ms;
                    brief_msg[0] = 0;
                    mode = net ? 3 : 4;
                }
            }
            if (net && net_online && (mode == 3 || (mode == 5 && bedit_host))) {
                /* OPEN LOBBIES: the host lists itself once its internet address is
                 * known and lets each joiner in; a lobby joiner tells the host. */
                net_addr me;
                const int stun = net_link_public(net, &me);
                if (g_net_host && g_net_host_listed && stun == 1 && lobby_link != net) {
                    lobby_host_info li;
                    SDL_zero(li);
                    li.pub = me;
                    char lan[48];
                    net_local_address(lan, sizeof lan);
                    if (lan[0]) SDL_snprintf(li.lan, sizeof li.lan, "%s:%d", lan, g_net_port);
                    li.name = g_hangar.ac_name;
                    li.pilot = g_hangar.pilot_name;
                    li.mode = g_quick_net ? QUICK_LOBBY_MODE(g_quick_net) : g_open_mode;   /* a quick lobby: 4 / 5 */
                    li.stage = g_open_stage;
                    li.build = update_build_number();
                    li.import_dir = dir;
                    lobby_host_begin(&li);
                    lobby_link = net;
                }
                if (g_net_host && lobby_hosting()) {
                    net_addr who;
                    char pilot[NET_NAME + 1];
                    if (lobby_host_poll(now_ms, &who, pilot, sizeof pilot)) {
                        SDL_Log("netplay: lobby joiner %s at %d.%d.%d.%d:%d: opening the way", pilot,
                                who.ip[0], who.ip[1], who.ip[2], who.ip[3], who.port);
                        net_link_punch(net, &who);
                    }
                }
                if (!g_net_host && lobby_joining()) lobby_join_poll(stun == 1 ? &me : NULL, g_hangar.pilot_name);
            }
            if (mode == 3 && net && quick_step() == QS_HOST) {
                /* QUICK MATCH hosting: another quick host of our kind with a smaller
                 * lobby id is joined (two pressed at once); the wait over: the AI. */
                nmenu.lobby_state = lobby_browse(now_ms, dir, update_build_number(), nmenu.lobbies, NET_MENU_LOBBIES, &nmenu.lobby_n);
                net_found qp_;
                const quick_action qa_ = quick_host_tick(now_ms, lobby_host_id(), nmenu.lobbies, nmenu.lobby_n, &qp_);
                if (qa_ != QA_NONE) { lobby_host_end(); net_link_close(net); net = NULL; mode = 2; }
                if (qa_ == QA_AI) { SDL_Log("quick match: nobody came, an AI steps in"); g_quick_go = quick_kind(); quick_end(); g_quick_net = 0; }
                if (qa_ == QA_JOIN) {
                    int own_[SLOT_COUNT];
                    hangar_parts(own_);
                    SDL_strlcpy(lobby_name, qp_.name, sizeof lobby_name);
                    SDL_strlcpy(brief_join, qp_.addr, sizeof brief_join);
                    net_status[0] = 0;
                    net_online = 1;
                    net = net_open(dir, brief_join, 1, 0, 0, 0, 0, own_, net_status, sizeof net_status);
                    net_open_ms = now_ms;
                    quick_set_step(QS_JOIN, now_ms);
                    SDL_Log("quick match: another quick host (%08x) was first: joining it", (unsigned)qp_.id);
                    if (net) { lobby_join_begin(qp_.id); mode = 3; }
                    else { g_quick_go = quick_kind(); quick_end(); g_quick_net = 0; }
                }
            } else if (mode == 3 && net && quick_step() == QS_JOIN) {
                const quick_action qa_ = quick_join_tick(now_ms, lobby_join_state() < 0);
                if (qa_ != QA_NONE) { lobby_join_end(); net_link_close(net); net = NULL; mode = 2; }
                if (qa_ == QA_AI) { SDL_Log("quick match: the join didn't work in time, an AI steps in"); g_quick_go = quick_kind(); quick_end(); g_quick_net = 0; }
                if (qa_ == QA_HOST) { SDL_Log("quick match: that lobby didn't answer, hosting instead"); quick_set_step(QS_HOST, now_ms); QUICK_HOST_OPEN(); }
            }
            if (mode == 3 && net && net_online) {
                /* Copying a code, and player 1 opening the read-back editor. */
                net_addr me;
                const int stun = net_link_public(net, &me);
                if (net_copy) {
                    if (stun == 1 && (g_net_host || now_ms - net_open_ms >= BRIEF_TRY_MS + BRIEF_URGENT_MS)) {
                        char text[300];
                        brief_copy_text(&me, g_net_host ? ACR_BRIEF_OFFER : ACR_BRIEF_REPLY, text, sizeof text);
                        SDL_SetClipboardText(text);
                        SDL_Log("netplay: copied \"%s\"", text);
                        SDL_strlcpy(brief_msg, "COPIED TO THE CLIPBOARD.", sizeof brief_msg);
                    } else {
                        SDL_strlcpy(brief_msg, "NOTHING TO COPY YET.", sizeof brief_msg);
                    }
                    brief_msg_until = now_ms + 3000;
                }
                if (g_net_host && stun == 1 && net_action == GA_OK) {
                    brief_edit_start(&bedit, ACR_BRIEF_REPLY);
                    bedit_host = 1;
                    mode = 5;
                    net_action = GA_NONE;
                }
                if (now_ms > brief_msg_until) brief_msg[0] = 0;
                static net_link *logged;              /* the code is logged once per link (for support) */
                if (stun == 1 && logged != net && (g_net_host || now_ms - net_open_ms >= BRIEF_TRY_MS)) {
                    char text[300];
                    brief_copy_text(&me, g_net_host ? ACR_BRIEF_OFFER : ACR_BRIEF_REPLY, text, sizeof text);
                    SDL_Log("netplay: %s", text);
                    logged = net;
                }
            }
            if (mode == 5 && bedit_host && net) {
                /* Player 1 keeps answering while typing the read-back: player 2
                 * may get through on their own. */
                const int st = net_link_connect(net, now_ms, &net_info, net_status, sizeof net_status);
                if (st != NET_CONNECTING) mode = 3;     /* the mode 3 branch below takes it from here next frame */
            } else if (mode == 3 && party) {
                /* A big match's lobby (net_party.h). The host starts it with A;
                 * testing: ACR_PARTY_START=N starts it once N players are in. */
                const int auto_ = SDL_getenv("ACR_PARTY_START") ? SDL_atoi(SDL_getenv("ACR_PARTY_START")) : 0;
                const int go_ = g_net_host && (net_action == GA_OK || (auto_ >= 2 && net_party_players(party) >= auto_));
                const int st = net_action == GA_CANCEL ? NET_FAILED
                             : net_party_lobby(party, now_ms, go_, &pinfo, net_status, sizeof net_status);
                if (st == NET_FAILED) {
                    if (net_action == GA_CANCEL) SDL_strlcpy(net_status, "LEFT THE BIG MATCH.", sizeof net_status);
                    else SDL_snprintf(net_status, sizeof net_status, "%s", net_party_error(party));
                    SDL_Log("party: %s", net_status);
                    net_party_close(party);
                    party = NULL;
                    if (g_direct_test && net_action == GA_CANCEL) running = 0;
                    mode = net_action == GA_CANCEL ? 2 : 4;
                } else if (st == NET_STARTED) {
                    /* The big match starts: every PC builds the same one from
                     * the roster. Seat k flies fighter k (0 the host); the AI
                     * fills the seats after the players with copies of their
                     * builds in turn. Teams: fighter k on team k % teams
                     * (big_spawn). No AI pilot training here (only 1v1 counts). */
                    const int np_ = pinfo.players;
                    /* A co-op mission (pinfo.mission): the players together against
                     * the mission's map, units and squad (enemy ACs, fighters np_..). */
                    /* A co-op Arena (2026-12-15, "A<arena>.<rank>"): the players (team 0)
                     * against as many copies of that arena opponent (team 1, fighters
                     * np_..), each flown by its own pilot. */
                    static rogue_fight af_;
                    uint16_t ao_ = 0;
                    const int ar_ = party_arena_foe(pinfo.mission, &af_, &ao_);
                    if (party_arena_foe(pinfo.mission, NULL, NULL) && !ar_)
                        SDL_Log("party: arena opponent %s isn't in this import: a versus match instead", pinfo.mission);
                    const int mis_ = !ar_ && !party_arena_foe(pinfo.mission, NULL, NULL) && pinfo.mission[0] &&
                                     missions_launch_variant(pinfo.mission, 1) && missions_solo();
                    if (pinfo.mission[0] && !mis_ && !ar_) SDL_Log("party: mission %s can't be flown here: a versus match instead", pinfo.mission);
                    const rogue_fight *mf_ = mis_ ? missions_fight_info() : NULL;
                    const int sq_ = mis_ ? missions_squad() : 0;
                    /* AI wingmen (2026-12-17, docs/WINGMEN.md "Co-op seats"): in a co-op
                     * mission or co-op Arena, the seats the host set (PLAYERS) that no one
                     * took are flown by named ACR ARENA / DEEP LEAGUE Ravens on the
                     * players' side, fighters np_..nt_-1 (the squad / copies after them).
                     * Every PC picks the same ones from the seed (no local switch: it
                     * would split the PCs). None wanted: set PLAYERS to who comes. */
                    int nw_ = ar_ || (mis_ && !pinfo.versus) ? pinfo.fighters - np_ : 0;
                    if (nw_ < 0) nw_ = 0;
                    if (nw_ > NET_MENU_COOP_MAX - np_) nw_ = NET_MENU_COOP_MAX - np_ > 0 ? NET_MENU_COOP_MAX - np_ : 0;
                    int wa_[NET_MENU_COOP_MAX], wd_[NET_MENU_COOP_MAX];
                    const acr_gen1_rogue_foe *wf_[NET_MENU_COOP_MAX];
                    if (nw_) {
                        /* the host's own picks first (its favourites, sent with the match:
                         * wingmen_favourites), then Ravens from the seed, nobody twice */
                        int sa_[NET_MENU_COOP_MAX + NET_PARTY_WINGS], sd_[NET_MENU_COOP_MAX + NET_PARTY_WINGS], got_ = 0, own_ = 0;
                        const acr_gen1_rogue_foe *sf_[NET_MENU_COOP_MAX + NET_PARTY_WINGS];
                        for (int i = 0; i < NET_PARTY_WINGS && got_ < nw_; ++i) {
                            const acr_gen1_rogue_foe *f_ = pinfo.wing[i][0] ? arena_acr_ac(pinfo.wing[i][0], pinfo.wing[i][1], NULL, 0, NULL, 0) : NULL;
                            int dup_ = !f_;
                            for (int q = 0; q < got_; ++q) dup_ |= wa_[q] == pinfo.wing[i][0] && wd_[q] == pinfo.wing[i][1];
                            if (dup_) continue;
                            wa_[got_] = pinfo.wing[i][0]; wd_[got_] = pinfo.wing[i][1]; wf_[got_] = f_; ++got_; ++own_;
                        }
                        const int ns_ = got_ < nw_ ? wingmen_party_pick(pinfo.seed, nw_ + own_, sa_, sd_, sf_) : 0;
                        for (int i = 0; i < ns_ && got_ < nw_; ++i) {
                            int dup_ = 0;
                            for (int q = 0; q < got_; ++q) dup_ |= wa_[q] == sa_[i] && wd_[q] == sd_[i];
                            if (dup_) continue;
                            wa_[got_] = sa_[i]; wd_[got_] = sd_[i]; wf_[got_] = sf_[i]; ++got_;
                        }
                        nw_ = got_;
                        if (own_) SDL_Log("party: %d of the AI wingmen are the host's own picks", own_);
                    }
                    if (mis_ && np_ + nw_ + sq_ > ACR_GEN1_MAX_FIGHTERS) nw_ = ACR_GEN1_MAX_FIGHTERS - np_ - sq_;
                    const int nt_ = np_ + nw_;   /* the players' side */
                    g_party_wings = nw_; g_party_side = nt_;
                    for (int k = 0; k < nw_; ++k) SDL_snprintf(g_party_wing_name[k], sizeof g_party_wing_name[k], "%s (AI)", wf_[k]->pilot);
                    if (nw_) SDL_Log("party: %d AI wingm%s in the empty seats: %s%s%s%s%s", nw_, nw_ == 1 ? "an" : "en", wf_[0]->pilot,
                                     nw_ > 1 ? ", " : "", nw_ > 1 ? wf_[1]->pilot : "", nw_ > 2 ? ", " : "", nw_ > 2 ? wf_[2]->pilot : "");
                    const int nf_ = mis_ ? nt_ + sq_ : ar_ ? 2 * nt_ : pinfo.fighters;
                    if (mis_) pinfo.stage = mf_->stage;
                    SDL_Log("party: match started, you are player %d of %d (%d ACs, %d teams), stage %d%s%s", pinfo.local + 1, np_, nf_,
                            pinfo.teams, pinfo.stage, ar_ ? ", co-op arena against " : !mis_ ? "" : pinfo.versus ? ", versus mission " : ", co-op mission ",
                            ar_ ? af_.name[1] : mis_ ? pinfo.mission : "");
                    SDL_zeroa(g_paint_on);
                    SDL_zero(g_fight_emblem);
                    for (int k = 0; k < nf_; ++k) {
                        int *dst_ = k == 0 ? parts : k == 1 ? parts2 : parts_ai[k - 2];
                        if (k >= np_ && k < nt_) {   /* an AI wingman: its own league build, paint, options, emblem */
                            const acr_gen1_rogue_foe *w_ = wf_[k - np_];
                            for (int i = 0; i < SLOT_COUNT; ++i) dst_[i] = w_->parts[i];
                            g_options[k] = w_->options;
                            demo_load(dir, dst_, &ac_data[k], err, sizeof err);
                            g_net_paint_on[k] = 0;
                            g_paint_on[k] = 1;
                            memcpy(g_paint[k], w_->colours, sizeof g_paint[k]);
                            g_fight_emblem[k] = emblem_arena(wa_[k - np_], wd_[k - np_]);
                            continue;
                        }
                        if (mis_ && k >= nt_) {   /* the mission's squad AC k - nt_ + 1, in its own colours */
                            const int j_ = k - nt_ + 1;
                            for (int i = 0; i < SLOT_COUNT; ++i) dst_[i] = mf_->parts[j_][i];
                            g_options[k] = missions_foe_options();
                            demo_load(dir, dst_, &ac_data[k], err, sizeof err);
                            g_net_paint_on[k] = 0;
                            g_paint_on[k] = 1;
                            memcpy(g_paint[k], mf_->colours[j_], sizeof g_paint[k]);
                            continue;
                        }
                        if (ar_ && k >= nt_) {   /* a copy of the arena opponent, in its own colours */
                            for (int i = 0; i < SLOT_COUNT; ++i) dst_[i] = af_.parts[1][i];
                            g_options[k] = ao_;
                            demo_load(dir, dst_, &ac_data[k], err, sizeof err);
                            g_net_paint_on[k] = 0;
                            g_paint_on[k] = 1;
                            memcpy(g_paint[k], af_.colours[1], sizeof g_paint[k]);
                            continue;
                        }
                        const int src_ = k < np_ ? k : (k - np_) % np_;
                        for (int i = 0; i < SLOT_COUNT; ++i) dst_[i] = pinfo.parts[src_][i];
                        g_options[k] = k < np_ ? (uint16_t)pinfo.parts[k][SLOT_COUNT] : 0;
                        demo_load(dir, dst_, &ac_data[k], err, sizeof err);
                        memcpy(g_net_paint[k], pinfo.paint[src_], NET_PAINT);
                        g_net_paint_on[k] = k < np_;   /* the AI's: the game's own AI colours */
                    }
                    battle.count = (uint8_t)nf_;
                    g_big = mis_ || ar_ ? 0 : nf_;   /* (a mission places its own; the co-op Arena: coop_spawn) */
                    g_big_teams = pinfo.teams;
                    fight_world(1);
                    if (pinfo.stage > 0 && !stage_ready(pinfo.stage)) {
                        demo_stage tmp;
                        if (demo_stage_load(dir, pinfo.stage, &tmp)) {
                            if (g_stage.ok) demo_stage_free(&g_stage);
                            g_stage = tmp; g_test_boundary = 0;
                            g_stage_id = pinfo.stage;
                        }
                    }
                    g_stage_on = pinfo.stage > 0 && stage_ready(pinfo.stage);
                    g_tick_rate = 60;
                    g_ai_mode = 0; g_autopilot = 0; human_plus = 0;
                    g_rogue_fight = mis_ ? 3 : 0;
                    g_plus2 = 0; SDL_zeroa(g_plus_ai);
                    for (int k = nt_; ar_ && k < nf_; ++k) {   /* the arena opponent's Human PLUS on every copy */
                        if (k == 1) g_plus2 = af_.plus[1];
                        else if (k >= 2) g_plus_ai[k - 2] = af_.plus[1];
                    }
                    for (int k = np_; k < nt_; ++k) g_plus_ai[k - 2] = wf_[k - np_]->ai.rebel;   /* each wingman's own Human PLUS (k >= 2) */
                    g_landing_anim = 0; show_help = 0;
                    g_round_clock = !ar_; g_round_start_ms = ROUND_MS;   /* (no clock in the Arena) */
                    if (mis_) {
                        const int32_t limit_ = missions_round_ms();
                        g_round_clock = limit_ > 0;
                        g_round_start_ms = limit_ > 0 ? limit_ : ROUND_MS;
                        g_mintro.on = 0;   /* no squad intro online */
                        g_bintro.on = 0;   /* nor the battle intro */
                    }
                    two_players = 1;
                    g_net = 1;
                    g_party = 1;
                    party_dropped = 0;
                    g_hangar_fighter = pinfo.local;
                    SDL_zero(net_info);
                    net_info.local = pinfo.local;
                    net_info.seed = pinfo.seed;
                    for (int k = 0; k < 2; ++k) {
                        SDL_strlcpy(net_info.name[k], pinfo.name[k], sizeof net_info.name[k]);
                        SDL_strlcpy(net_info.pilot[k], pinfo.pilot[k], sizeof net_info.pilot[k]);
                    }
                    for (int k = 0; k < nf_; ++k) {
                        set_rate(&clock, &ac_data[k].def, g_tick_rate);
                        ac_data[k].def.stage = g_stage_on ? &g_stage.collision : NULL;
                        ac_data[k].def.landing_guess = 0;
                        refresh_model(k, dir, pp[k], ac_data[k].model);
                        net_weapon_muzzles(k, &ac_data[k]);   /* fed into the match: every PC measures every AC alike */
                    }
                    battle.stage = g_stage_on ? &g_stage.collision : NULL;
                    battle.step_ms = (uint16_t)(1000 / g_tick_rate);
                    battle.step_rate = def->step_rate;
                    battle.gen1_rate = def->gen1_rate;
                    SETUP_FIGHTERS();
                    if (mis_) {
                        /* the players on the mission's start (player 1 there, the others
                         * in a row beside them), the squad on its own spots, toned down
                         * as the mission file says */
                        /* A versus mission (pinfo.versus, 2026-12-13): seat k on side
                         * k % 2; side 1 (team 1, with the mission's enemies) starts at
                         * the file's side_b_at, in its own row. */
                        const acr_gen1_ac p0_ = battle.f[0].ac;
                        int32_t b_at_[4] = { 0, 0, 0, 0 };
                        const int vs_ = pinfo.versus && missions_side_b_at(b_at_);
                        for (int k = 1; k < nt_; ++k) {   /* (the wingmen in the row after the players) */
                            const int side_b_ = vs_ && (k & 1);
                            const int j_ = vs_ ? k / 2 : k;   /* place in its side's row (0: on the start) */
                            const int32_t ax_ = side_b_ ? b_at_[0] : p0_.x / 64, ay_ = side_b_ ? b_at_[1] : p0_.y / 64;
                            const int32_t az_ = side_b_ ? b_at_[2] : p0_.z / 64;
                            const uint16_t yaw_ = side_b_ ? (uint16_t)(b_at_[3] & 4095) : p0_.yaw;
                            const int32_t side_ = (j_ & 1 ? 1 : -1) * ((j_ + 1) / 2) * 700;
                            acr_gen1_mission_spot sp_ = { ax_ + (int32_t)((int64_t)side_ * acr_gen1_cos(yaw_) / 4096), ay_,
                                                          az_ - (int32_t)((int64_t)side_ * acr_gen1_sin(yaw_) / 4096), yaw_ };
                            int32_t fy_;
                            if (g_stage_on && acr_gen1_stage_floor(&g_stage.collision, sp_.x, sp_.z, sp_.y - 2000, &fy_)) sp_.y = fy_;
                            spot_spawn(&battle.f[k].ac, &ac_data[k].def, &sp_);
                        }
                        int sq_ap_ = 100, sq_dmg_ = 100;
                        missions_squad_scale(&sq_ap_, &sq_dmg_);
                        for (int k = 0; k < nf_; ++k) {
                            battle.f[k].team = (uint8_t)(k >= nt_ || (vs_ && (k & 1)));
                            if (k < nt_) continue;
                            acr_gen1_fighter *f_ = &battle.f[k];
                            f_->ap = f_->ap_max = (int32_t)((int64_t)f_->ap_max * sq_ap_ / 100);
                            if (f_->ap < 1) f_->ap = f_->ap_max = 1;
                            for (int w_ = 0; w_ < f_->weapons; ++w_) {
                                const int a_ = f_->weapon[w_].attack * sq_dmg_ / 100;
                                f_->weapon[w_].attack = (uint16_t)(a_ < 1 ? 1 : a_ > 65535 ? 65535 : a_);
                            }
                            int32_t at_[4];
                            if (missions_squad_spot(k - nt_, at_))
                                spot_spawn(&f_->ac, &ac_data[k].def, &(acr_gen1_mission_spot){ at_[0], at_[1], at_[2], (uint16_t)at_[3] });
                        }
                        battle.mission.foe = (uint8_t)(sq_ ? nt_ : 0);
                        acr_gen1_battle_retarget(&battle);
                    }
                    if (ar_) {   /* the players at the stage's first start, the copies at its second, in rows */
                        for (int k = 0; k < nf_; ++k) battle.f[k].team = (uint8_t)(k >= nt_);
                        coop_spawn(&battle);
                        acr_gen1_battle_retarget(&battle);
                    }
                    for (int k = np_; k < nt_; ++k) battle.f[k].sees_units = 1;   /* wingmen fight the mission's units too */
                    NET_CLEAN_START();
                    if (SDL_getenv("ACR_NET_TEST_DESYNC")) battle.f[1].ap -= 7;   /* testing: see the desync notice */
                    net_start = battle;
                    net_start.rng = pinfo.seed;
                    net_start.tick_phase = 0;
                    acr_gen1_match_rules rules;
                    SDL_zero(rules);
                    rules.round_ms = mis_ ? (g_round_clock ? g_round_start_ms : 0) : ar_ ? 0 : ROUND_MS;
                    rules.next_round_ms = mis_ ? 0 : 5000;   /* a mission is flown once */
                    rules.arena_half = g_stage_on ? 0 : ARENA;
                    rules.ai_half = g_stage_on ? g_stage.half : ARENA;
                    rules.ai_seed = pinfo.seed;
                    rules.human_mask = (uint16_t)((1u << np_) - 1u);
                    if (!mis_ && pinfo.intro) {   /* the team intro: the host's FIGHT INTRO, the first round */
                        rules.intro_ms = ACR_GEN1_INTRO_MS;
                        g_intro_mode = ar_ ? "CO-OP ARENA" : "BIG MATCH";
                        intro_clear_names();
                        for (int k = 0; k < nf_; ++k)
                            if (k < np_) intro_name(k, pinfo.name[k], pinfo.pilot[k]);
                            else if (k < nt_) intro_name(k, wf_[k - np_]->ac, g_party_wing_name[k - np_]);
                            else if (ar_) intro_name_pair(k, af_.name[1]);
                            else { char ai_[12]; SDL_snprintf(ai_, sizeof ai_, "AI %d", k + 1); intro_name(k, "AI", ai_); }
                    }
                    for (int k = 0; k < nf_; ++k) {
                        acr_gen1_ai_preset(&rules.ai[k], ACR_GEN1_AI_BALANCED);   /* who flies a player who leaves too */
                        if (mis_ && k >= nt_) rules.ai[k] = k == nt_ ? mf_->ai : mf_->pair_ai[k - nt_ - 1];   /* the squad's own AI */
                        if (ar_ && k >= nt_) rules.ai[k] = af_.ai;   /* every copy: the opponent's own pilot */
                        if (k >= np_ && k < nt_) {   /* a wingman: its own sliders; it keeps up with the players */
                            rules.ai[k] = wf_[k - np_]->ai;
                            rules.follow_mask |= (uint16_t)(1u << k);
                        }
                        if (k >= np_) rules.ai_mask |= (uint16_t)(1u << k);
                    }
                    acr_hr_init(&party_hr, np_, pinfo.local, &net_start, &rules);
                    for (int k = 1; k < np_; ++k)
                        if (pinfo.missing >> k & 1) { acr_hr_drop(&party_hr, k); party_dropped |= (uint16_t)(1u << k); }
                    battle = party_hr.cur.b;
                    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) prevs[k] = battle.f[k].ac;
                    switch_pressed[0] = switch_pressed[1] = blade_pressed[0] = blade_pressed[1] = 0;
                    target_pressed[0] = target_pressed[1] = 0;
                    back_held = 0;
                    net_lost = 0;
                    SDL_StopTextInput(window);
                    mode = 1;
                    last = SDL_GetTicksNS();
                    net_party_touch(party, SDL_GetTicks());   /* the stage load took a while */
                    continue;
                }
            } else if (mode == 3) {
                if (net_action == GA_CANCEL && !hub_launch) {
                    lobby_host_end();
                    lobby_join_end();
                    net_link_close(net);
                    net = NULL;
                    if (quick_step()) net_menu_say(&nmenu, "QUICK MATCH CANCELLED.");
                    quick_end(); g_quick_net = 0;
                    if (g_direct_test) running = 0;
                    mode = 2;
                } else {
                    const int st = hub_launch ? NET_STARTED : net_link_connect(net, now_ms, &net_info, net_status, sizeof net_status);
                    if (st == NET_STARTED) { lobby_host_end(); lobby_join_end(); quick_end(); }   /* off the list: the match is on */
                    if (st == NET_FAILED && quick_step()) {   /* QUICK MATCH: the AI steps in instead */
                        SDL_Log("quick match: %s: an AI steps in", net_link_error(net));
                        lobby_host_end();
                        lobby_join_end();
                        net_link_close(net);
                        net = NULL;
                        g_quick_go = quick_kind(); quick_end(); g_quick_net = 0;
                        mode = 2;
                    } else if (st == NET_FAILED) {
                        SDL_Log("netplay: %s", net_link_error(net));
                        SDL_snprintf(net_status, sizeof net_status, "%s", net_link_error(net));
                        lobby_host_end();
                        lobby_join_end();
                        net_link_close(net);
                        net = NULL;
                        mode = 4;
                    } else if (st == NET_STARTED && net_info.rogue) {
                        /* Rogue Arena co-op: its screens take over and the link
                         * stays open between fights (rogue_coop_net.inc). */
                        SDL_Log("netplay: Rogue Arena co-op, you are player %d (%s and %s)", net_info.local + 1,
                                net_info.pilot[0], net_info.pilot[1]);
                        net_finder_close(finder);
                        finder = NULL;
                        SDL_StopTextInput(window);
                        { char sp_[1200]; save_path(sp_, sizeof sp_); rogue_set_save(sp_); } rogue_open(g_hangar.pilot_name, g_hangar.ac_name);
                        rogue_coop_online_begin(net, &net_info);
                        mode = MODE_ROGUE;
                        net_link_touch(net, SDL_GetTicks());
                        continue;
                    } else if (st == NET_STARTED && !hub_launch && !g_quick_net) {
                        /* Connected (multiplayer step 3): each player to their own
                         * hub, the link kept open; fights start from invites. */
                        SDL_Log("netplay: linked, you are player %d (%s and %s): to the hub", net_info.local + 1,
                                net_info.pilot[0], net_info.pilot[1]);
                        net_finder_close(finder);
                        finder = NULL;
                        SDL_StopTextInput(window);
                        hub_linked = 1;
                        acr_invite_init(&hub_inv, net_info.local);
                        garage_set_linked(1);
                        mode = 0; gui.screen = 0;
                        {
                            char t_[96];
                            SDL_snprintf(t_, sizeof t_, "LINKED WITH %s. MULTIPLAYER > VERSUS TO FIGHT.",
                                         net_info.pilot[1 - net_info.local][0] ? net_info.pilot[1 - net_info.local] : "PARTNER");
                            garage_say(&gui, t_);
                        }
                        net_link_touch(net, SDL_GetTicks());
                        continue;
                    } else if (st == NET_STARTED) {
                        hub_launch = 0;
                        const int quick_ = g_quick_net;   /* QUICK MATCH online: the direct match, labelled so */
                        g_quick_net = 0;
                        if (quick_) SDL_Log("quick match: found a pilot online, %s", net_info.coop_ai ? "co-op" : "versus");
                        g_partner_quit_fight = 0;
                        /* The match starts: both PCs build the same one. Player 1
                         * is the host's garage build, player 2 the guest's, on the
                         * host's stage. */
                        SDL_Log("netplay: match started, you are player %d (%s vs %s), stage %d, input delay %d",
                                net_info.local + 1, net_info.name[0], net_info.name[1], net_info.stage, net_info.delay);
                        for (int i = 0; i < SLOT_COUNT; ++i) { parts[i] = net_info.parts[0][i]; parts2[i] = net_info.parts[1][i]; }
                        g_options[0] = (uint16_t)net_info.parts[0][SLOT_COUNT];
                        g_options[1] = (uint16_t)net_info.parts[1][SLOT_COUNT];
                        /* [Gen2] B5: a player whose VERSUS AC is GEN 2 flies their
                         * Gen 2 garage AC, built on this PC from their parts; its
                         * AC2 body runs inside the match (acr_gen2_vs.h). */
                        gen2_pilot_off();
                        int gen2_bad_ = 0;
                        if (ACR_GEN2 && net_info.coop_ai == 0) {
                            for (int k_ = 0; k_ < 2; ++k_) {
                                const net_gen2 *ng_ = &net_info.gen2[k_];
                                if (!ng_->on) continue;
                                acr_gen2_garage_ac ga_;
                                SDL_zero(ga_);
                                memcpy(ga_.slot, ng_->slot, sizeof ga_.slot);
                                ga_.options = ng_->options;
                                const char *gd_ = gen2_garage_net_build(k_ == net_info.local ? 2 : k_, &ga_);
                                const uint32_t ck_ = gen2_garage_ac_check(gd_);
                                if (!gd_ || ck_ != ng_->check) {
                                    SDL_Log("netplay: player %d's Gen 2 AC builds differently here (check %08x, theirs %08x)",
                                            k_ + 1, (unsigned)ck_, (unsigned)ng_->check);
                                    gen2_bad_ = 1;
                                    break;
                                }
                                if (ng_->name[0]) SDL_strlcpy(net_info.name[k_], ng_->name, sizeof net_info.name[k_]);   /* its Gen 2 name */
                                gen2_pilot_pick(k_);
                                g_g2p[k_].net_dir = gd_;
                                g_g2p[k_].on = 1;
                                gen2_pilot_parts(k_, dir, k_ ? parts2 : parts);   /* its AC2 weapons */
                                g_net_vs.on[k_] = 1;
                                g_net_vs.build[k_] = g_g2p[k_].file_ok ? g_g2p[k_].file.build : acr_gen2_test_build;
                                g_net_vs.gait[k_] = g_g2p[k_].link.gait;
                                SDL_Log("netplay: player %d flies a Gen 2 AC (%s)", k_ + 1,
                                        g_g2p[k_].file_ok ? g_g2p[k_].file.name : "the test AC");
                            }
                        }
                        if (gen2_bad_) {   /* the AC2 imports differ: no fight (both PCs must run the same one) */
                            gen2_pilot_off();
                            HUB_TELL_LEFT();
                            mode = 0; gui.screen = 0;
                            garage_say(&gui, "THE TWO PCS BUILD DIFFERENT GEN 2 ACS. IMPORT THE SAME ARMORED CORE 2 DISC ON BOTH.");
                            continue;
                        }
                        acr_gen2_vs_init(&g_net_vs);
                        demo_load(dir, parts, &ac_data[0], err, sizeof err);
                        demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                        /* Co-op: the computer ACs fly copies of the players'
                         * builds (the first P1's, the second P2's), so both PCs
                         * have them already. */
                        const int coop = net_info.coop_ai > 0;
                        battle.count = (uint8_t)(coop ? 2 + net_info.coop_ai : 0);
                        for (int k = 0; k < net_info.coop_ai && k < 2; ++k) {
                            memcpy(parts_ai[k], k ? parts2 : parts, sizeof parts_ai[k]);
                            demo_load(dir, parts_ai[k], &ac_data[2 + k], err, sizeof err);
                        }
                        if (coop) SDL_Log("netplay: co-op against %d AI (%s)", net_info.coop_ai, acr_gen1_ai_preset_name(net_info.ai_preset));
                        fight_world(1);            /* the standard map side and AI on both PCs, whatever each has in SETTINGS */
                        if (net_info.stage > 0 && !stage_ready(net_info.stage)) {
                            demo_stage tmp;
                            if (demo_stage_load(dir, net_info.stage, &tmp)) {
                                if (g_stage.ok) demo_stage_free(&g_stage);
                                g_stage = tmp; g_test_boundary = 0;
                                g_stage_id = net_info.stage;
                            }
                        }
                        g_stage_on = net_info.stage > 0 && stage_ready(net_info.stage);
                        g_tick_rate = 60;          /* netplay always runs 60 steps a second */
                        g_ai_mode = 0;
                        g_autopilot = 0;
                        human_plus = 0;
                        g_rogue_fight = 0;         /* left over from an Arena fight / mission: would add its mission rule on this PC only */
                        if (hub_vs_round_ms >= 0) {   /* the VERSUS picker's time limit (step 4) */
                            g_round_clock = hub_vs_round_ms > 0;
                            g_round_start_ms = hub_vs_round_ms > 0 ? hub_vs_round_ms : ROUND_MS;
                            hub_vs_round_ms = -1;
                        }
                        g_plus2 = 0;               /* left over from Rogue Arena: would give P2 Human PLUS on this PC only */
                        SDL_zeroa(g_plus_ai);   /* the same for the co-op AI ACs */
                        g_landing_anim = 0;        /* a local test toggle: both PCs must run the same rules */
                        show_help = 0;             /* test readouts off: no test keys online */
                        two_players = 1;
                        g_net = 1;
                        g_hangar_fighter = net_info.local;
                        /* Both ACs in their pilots' own paint (sent with the parts). */
                        for (int k = 0; k < 2; ++k) {
                            _Static_assert(sizeof g_net_paint[0] == NET_PAINT, "paint size");
                            memcpy(g_net_paint[k], net_info.paint[k], NET_PAINT);
                            g_net_paint_on[k] = 1;
                        }
                        for (int k = 0; k < acr_gen1_battle_fighters(&battle); ++k) {
                            set_rate(&clock, &ac_data[k].def, g_tick_rate);
                            /* Everything the fight reads is fixed before the first snapshot. */
                            ac_data[k].def.stage = g_stage_on ? &g_stage.collision : NULL;
                            ac_data[k].def.landing_guess = (uint8_t)g_landing_anim;
                        }
                        refresh_model(0, dir, parts, ac_data[0].model);
                        refresh_model(1, dir, parts2, ac_data[1].model);
                        net_weapon_muzzles(0, &ac_data[0]);
                        net_weapon_muzzles(1, &ac_data[1]);
                        battle.stage = g_stage_on ? &g_stage.collision : NULL;
                        battle.step_ms = (uint16_t)(1000 / g_tick_rate);
                        battle.step_rate = def->step_rate;
                        battle.gen1_rate = def->gen1_rate;
                        SETUP_FIGHTERS();
                        NET_CLEAN_START();
                        /* Testing aid: ACR_NET_TEST_DESYNC=1 on one copy starts player 2
                         * 7 AP short there, to see the desync screen and its report. */
                        if (SDL_getenv("ACR_NET_TEST_DESYNC")) battle.f[1].ap -= 7;
                        net_start = battle;
                        net_start.rng = net_info.seed;
                        net_start.tick_phase = 0;  /* left over from earlier play, different on each PC */
                        acr_gen1_match_rules rules;
                        SDL_zero(rules);
                        rules.round_ms = ROUND_MS;
                        rules.next_round_ms = 5000;
                        rules.arena_half = g_stage_on ? 0 : ARENA;
                        if (net_info.intro) {   /* the intro: the host's FIGHT INTRO, the first round */
                            rules.intro_ms = ACR_GEN1_INTRO_MS;
                            g_intro_mode = quick_ ? (coop ? "QUICK CO-OP" : "QUICK MATCH") : coop ? "ONLINE CO-OP" : "ONLINE VERSUS";
                            intro_clear_names();
                            for (int k_ = 0; k_ < 2; ++k_) intro_name(k_, net_info.name[k_], net_info.pilot[k_]);
                        }
                        if (coop) {
                            rules.ai_half = g_stage_on ? g_stage.half : ARENA;
                            rules.ai_seed = net_info.seed;
                            for (int k = 2; k < battle.count; ++k) {
                                rules.ai_mask |= (uint16_t)(1u << k);
                                acr_gen1_ai_preset(&rules.ai[k], net_info.ai_preset);
                            }
                        }
                        if (ACR_GEN2 && acr_gen2_vs_any(&g_net_vs)) rules.ext = &g_net_vs.ext;   /* [Gen2] B5: the AC2 bodies */
                        acr_rb_init(&net_rb, net_info.local, net_info.delay, &net_start, &rules);
                        SDL_zero(g_sect);
                        g_sect.on = 1;
                        net_sect_send(net, 0, 0, &net_rb.cur);   /* the start, part by part */
                        battle = net_rb.cur.b;
                        for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) prevs[k] = battle.f[k].ac;
                        net_skip_cool = 0; net_lost = 0; net_skips = 0; net_wait_since = 0;
                        switch_pressed[0] = switch_pressed[1] = blade_pressed[0] = blade_pressed[1] = 0;
                        target_pressed[0] = target_pressed[1] = 0;
                        back_held = 0;
                        net_finder_close(finder);
                        finder = NULL;
                        SDL_StopTextInput(window);
                        mode = 1;
                        last = SDL_GetTicksNS();
                        net_link_touch(net, SDL_GetTicks());   /* the stage load took a while */
                        continue;
                    }
                }
            } else if (mode == 4) {
                if (net_action == GA_OK || net_action == GA_CANCEL) {
                    if (g_direct_test) running = 0;
                    mode = 2;
                }
            }
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            const float hud_w = acr_render_hud(0, 0, pw, ph);
            if (mode == 2 && quick_step() == QS_LOOK) {
                char text[600];
                quick_text(text, sizeof text, now_ms, "", "");
                net_menu_draw_status(hud_w, "QUICK MATCH", text);
            } else if (mode == 2) {
                nmenu.build = update_build_number();
                if (net_menu_big_arena(&nmenu))   /* the co-op Arena's opponent, by name */
                    arena_coop_at(nmenu.big_foe, NULL, NULL, nmenu.big_foe_label, sizeof nmenu.big_foe_label);
                net_menu_draw(&nmenu, hud_w, elapsed);
            }
            else if (mode == 5) brief_edit_draw(&bedit, hud_w, elapsed);
            else if (mode == 3 && net && net_online) {
                net_addr me;
                const int stun = net_link_public(net, &me);
                char lobby_line[120];
                int lobby_good = 0;
                lobby_host_line(lobby_line, sizeof lobby_line, &lobby_good);
                if (quick_step() == QS_HOST || quick_step() == QS_JOIN) {
                    char text[800];
                    quick_text(text, sizeof text, now_ms, quick_step() == QS_HOST ? lobby_line : net_status,
                               quick_step() == QS_JOIN ? (lobby_name[0] ? lobby_name : "A PILOT") : "");
                    net_menu_draw_status(hud_w, "QUICK MATCH", text);
                }
                else if (g_net_host) brief_draw_host(hud_w, stun, &me, net_readback, (int)((now_ms - net_open_ms) / 1000), brief_msg,
                                                net_link_router(net, NULL), lobby_line, lobby_good);
                else if (lobby_joining()) {
                    char text[1800];
                    const int js = lobby_join_state();
                    SDL_snprintf(text, sizeof text, "JOINING %s'S LOBBY...  %d S\n\n%s\n\n%s\n\nB / ESC: CANCEL",
                                 lobby_name[0] ? lobby_name : "THE HOST", (int)((now_ms - net_open_ms) / 1000),
                                 js < 0 ? "THAT LOBBY HAS CLOSED. PRESS B AND PICK ANOTHER."
                                 : js > 0 ? "THE HOST KNOWS YOU'RE COMING: THEIR PC IS OPENING THE WAY."
                                 : stun < 0 ? "COULD NOT FIND YOUR INTERNET ADDRESS: NO ANSWER FROM THE NETWORK."
                                 : "TELLING THE HOST YOU'RE COMING...",
                                 net_status);
                    net_menu_draw_status(hud_w, "OPEN LOBBIES", text);
                }
                else brief_draw_guest(hud_w, stun, &me, now_ms - net_open_ms, brief_msg);
            }
            else if (mode == 3 && party) net_menu_draw_status(hud_w, "BIG MATCH", net_status);
            else if (mode == 3) net_menu_draw_status(hud_w, "NETWORK MATCH", net_status);
            else {
                char text[1800];
                SDL_snprintf(text, sizeof text, "%s\n\nA / ENTER: BACK", net_status);
                net_menu_draw_status(hud_w, "COULD NOT START THE MATCH", text);
            }
            goto present;
        }
        if (mode == 0) {
            static Uint64 garage_last_ms;
            const Uint64 now_ms = SDL_GetTicks();
            const int elapsed = garage_last_ms ? (int)(now_ms - garage_last_ms) : 0;
            garage_last_ms = now_ms;
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
            acr_render_begin(pw, ph, 18, 22, 28);
            refresh_model(0, dir, parts, ac_data[0].model);
            {
                const float hud_w_ = 480.0f * (float)pw / (float)ph;
                float ox, oy, ow, oh;
                if (garage_over_hangar(&gui)) draw_hangar_ac(ph, hud_w_, (unsigned)now_ms);   /* the room behind the CRT pop-up */
                garage_draw_back(&gui, &gdata, acr_render_hud(0, 0, pw, ph));   /* the dimmed room and the pop-up's window */
                const int obit = garage_option_model(&gui, &gdata, hud_w_, &ox, &oy, &ow, &oh);
                float hx_, hy_, hw_, hh_;
                const char *ckind = NULL;
                int cindex = 0;
                if (obit >= 0) draw_option_model(obit, ph, ox, oy, ow, oh, (unsigned)(now_ms / 16));
                else {
                    const int vr = garage_view_rect_ui(&gui, hud_w_, &hx_, &hy_, &hw_, &hh_);
                    if (vr == 1) draw_hangar_ac(ph, hud_w_, (unsigned)now_ms);
                    else if (vr == 0) draw_garage_ac(&gui, pw, ph, hud_w_, (unsigned)(now_ms / 16));
                }
                if (garage_candidate_model(&gui, &gdata, hud_w_, &ckind, &cindex, &ox, &oy, &ow, &oh))
                    draw_menu_part(ckind, cindex, ph, ox, oy, ow, oh, (unsigned)(now_ms / 16));
            }
            garage_set_unsaved(!g_settings.autosave && g_unsaved && !gui.rogue);
            garage_draw(&gui, &gdata, acr_render_hud(0, 0, pw, ph), elapsed);
            if (mail_notice_pending()) mail_notice_draw(acr_render_hud(0, 0, pw, ph), SDL_GetTicks());   /* NEW MAIL over the hub */
            else if (!gui.rogue && !g_hubs2 && !vpick.open) {   /* first-time tips (tutorial.h) */
                if (gui.screen == 0) { tips_want(TIP_HUB); if (missions_training_done()) tips_want(TIP_AFTER_TRAINING); }
                else if (gui.screen == 1) tips_want(TIP_ASSEMBLY);
                else if (gui.screen == 2) tips_want(TIP_SHOP);
                tips_draw(acr_render_hud(0, 0, pw, ph));
            }
            goto present;
        }
        /* A screen above (the garage's hub, the net screens) can switch to a
         * menu whose drawing came earlier in this loop. Without this the
         * frame fell through to the fight: the last stage or the test arena
         * showed for a frame, the fight stepped with the menu's A held and
         * the AC boosted (sound and all). Go round again; the new screen
         * draws next frame. */
        if (mode != MODE_FIGHT) { g_was_fight = 0; continue; }
        /* Who uses what: one player gets the keyboard and the first controller;
         * with two players, player 2 takes the second controller (or the only
         * one, leaving player 1 the keyboard). */
        SDL_Gamepad *ctl[2] = { pads[0], NULL };
        if (two_players && !g_net) {
            if (pads[1]) ctl[1] = pads[1];
            else { ctl[1] = pads[0]; ctl[0] = NULL; }
        }
        /* Player 2 leads (g_split_flip): from here ctl[] is by fighter, so
         * fighter 0 gets player 2's controller; the keyboard and each
         * CONTROLS layout stay with their player (fl_: fighter 0's player). */
        const int fl_ = g_split_flip && two_players && !g_net;
        if (fl_) { SDL_Gamepad *const t_ = ctl[0]; ctl[0] = ctl[1]; ctl[1] = t_; }
        acr_gen1_input in2[ACR_GEN1_MAX_FIGHTERS];
        SDL_zeroa(in2);
        /* Online this PC's player is slot 0 here, whichever player it is. */
        const int mod[2] = { g_net ? modern_of(net_info.local) : modern_of(0), !g_net && modern_of(1) };
        if (!g_paused && !round_over && !mod[fl_]) g_mouse_frame = 1;   /* the keyboard player's mouse aims */
        in2[0] = mod[0] ? read_modern(ctl[0], cruise_on[0]) : read_input(ctl[0], !fl_, fl_);
        in2[1] = !two_players ? (acr_gen1_input){ 0 } : mod[1] ? read_modern(ctl[1], cruise_on[1]) : read_input(ctl[1], fl_, !fl_);
        /* players 3 and 4 (a 3-4 player Rogue Arena co-op): controllers 3 and
         * 4, CLASSIC controls on players 1 and 2's layouts */
        for (int k = 2; k < LOCAL_N(); ++k) in2[k] = pads[k] ? read_input(pads[k], 0, k & 1) : (acr_gen1_input){ 0 };
        for (int k = 0; k < 2; ++k) {
            if (!mod[k]) { cruise_on[k] = 0; quick_pressed[k] = lock_pressed[k] = 0; continue; }
            /* Running dry switches the boost toggle off (press circle again after). */
            if (battle.f[g_net ? net_info.local : k].ac.drained) cruise_on[k] = 0;
            in2[k].cruise = (uint8_t)cruise_on[k];
            in2[k].quick = (uint8_t)quick_pressed[k];
            /* L2: the blade, on the press. */
            const int l2 = ctl[k] && SDL_GetGamepadAxis(ctl[k], SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 8000;
            if (l2 && !l2_was[k] && !back_held) blade_pressed[k] = 1;
            l2_was[k] = l2;
        }
        /* Testing aid: ACR_HOLD="move,turn,strafe,boost[,fire[,blade_ms[,look[,switch_ms...]]]]" holds those
         * (fire 2 = pressed and let go every 0.4 s, for missiles and semi-auto cannons)
         * inputs (and presses the blade once, blade_ms after start; weapon
         * switch once at each switch_ms, up to 4, colon-separated);
         * ACR_HOLD_FOR=3000 lets them all go 3 s after the fight's first
         * frame, or, in a mission played from its spec, 3 s after the player
         * gets the controls (walk a little, then stand: "stand on the deck");
         * ACR_SHOT=file.bmp ACR_SHOT_MS=2000 saves a picture and quits. */
        const char *hold = SDL_getenv("ACR_HOLD");
        int hold_fire = 0;
        {
            static Uint64 hold_since;
            const char *for_ = SDL_getenv("ACR_HOLD_FOR");
            if (!hold_since || (battle.mission.run.on && battle.mission.run.control_at < 0)) hold_since = SDL_GetTicks();
            if (hold && for_ && SDL_GetTicks() - hold_since >= (Uint64)SDL_atoi(for_)) hold = NULL;
            /* Testing aid: ACR_UNITS_DOWN_AT=5000: 5 s after the fight's first
             * frame (a spec mission: after the player gets the controls) every
             * enemy unit then in the fight is destroyed, once.
             * For units a mission's script makes after the start, which
             * ACR_UNITS_DOWN=1 misses (mission 1's three guns).
             * ACR_UNITS_DOWN_WAITING=1 takes the ones still waiting for their
             * map section too (a far target of one of our own missions). */
            static int down_done;
            const char *at_ = SDL_getenv("ACR_UNITS_DOWN_AT");
            if (at_ && !down_done && SDL_GetTicks() - hold_since >= (Uint64)SDL_atoi(at_)) {
                down_done = 1;
                int n_ = 0;
                const int waiting_ = SDL_getenv("ACR_UNITS_DOWN_WAITING") != NULL;
                for (int u_ = 0; u_ < battle.units; ++u_)
                    if ((battle.unit[u_].active || waiting_) && !battle.unit[u_].down && (battle.unit[u_].team & 1)) {
                        battle.unit[u_].ap = 0; battle.unit[u_].down = 1; ++n_;
                    }
                for (int k_ = 1; k_ < acr_gen1_battle_fighters(&battle); ++k_)   /* and a mission's squad ACs */
                    if (g_rogue_fight == 3 && acr_gen1_battle_team(&battle, k_) == 1 && battle.f[k_].ap > 0) { battle.f[k_].ap = 0; ++n_; }
                SDL_Log("test: %d enemy units destroyed (ACR_UNITS_DOWN_AT)", n_);
            }
            /* Testing aid: ACR_KILL_AT="6000" or "6000,1": that long in (counted the
             * same way) fighter 0 (or the one named) loses all its AP, to
             * watch an AC's end (the blast, the wreck's fire). */
            static int kill_done;
            const char *ka_ = SDL_getenv("ACR_KILL_AT");
            if (ka_ && !kill_done && SDL_GetTicks() - hold_since >= (Uint64)SDL_atoi(ka_)) {
                kill_done = 1;
                const char *kc_ = SDL_strchr(ka_, ',');
                const int kk_ = kc_ ? SDL_atoi(kc_ + 1) : 0;
                if (kk_ >= 0 && kk_ < acr_gen1_battle_fighters(&battle)) battle.f[kk_].ap = 0;
            }
            /* Testing aid: ACR_UNITS_DOWN_EVERY=4000: every 4 s the enemy units
             * then in the fight (made, not waiting) are destroyed as by the
             * player's hand (their last hit the player's), so our mission
             * files' waves come in turn and kill_pay counts them. */
            static Uint64 down_next;
            const char *ev_ = SDL_getenv("ACR_UNITS_DOWN_EVERY");
            if (ev_ && SDL_atoi(ev_) > 0) {
                if (!down_next || down_next < hold_since) down_next = hold_since + (Uint64)SDL_atoi(ev_);
                if (SDL_GetTicks() >= down_next) {
                    down_next = SDL_GetTicks() + (Uint64)SDL_atoi(ev_);
                    int n_ = 0;
                    for (int u_ = 0; u_ < battle.units; ++u_)
                        if (battle.unit[u_].active && !battle.unit[u_].down && (battle.unit[u_].team & 1)) {
                            battle.unit[u_].ap = 0; battle.unit[u_].down = 1; battle.unit[u_].hit_by = 0; ++n_;
                        }
                    if (n_) SDL_Log("test: %d enemy units destroyed (ACR_UNITS_DOWN_EVERY)", n_);
                }
            }
            /* Testing aid: ACR_UNITS_HURT_EVERY=66 (ticks): every 66 fight ticks
             * each enemy unit in the fight loses ACR_UNITS_HURT_PCT (default 10)
             * percent of its AP by the player's hand, so the unit tactics
             * (falling back, calls for help) can be measured with no one at
             * the controls (2026-12-17, docs/MISSIONS.md "Testing aids"). */
            static uint32_t hurt_last;
            const char *hu_ = SDL_getenv("ACR_UNITS_HURT_EVERY");
            if (hu_ && SDL_atoi(hu_) > 0 && battle.tick_count >= hurt_last + (uint32_t)SDL_atoi(hu_)) {
                const int pct_ = SDL_getenv("ACR_UNITS_HURT_PCT") ? SDL_atoi(SDL_getenv("ACR_UNITS_HURT_PCT")) : 10;
                hurt_last = battle.tick_count;
                for (int u_ = 0; u_ < battle.units; ++u_) {
                    acr_gen1_unit *hu2_ = &battle.unit[u_];
                    if (!hu2_->active || hu2_->down || hu2_->ap <= 0 || !(hu2_->team & 1)) continue;
                    hu2_->ap -= (int32_t)((int64_t)hu2_->ap_max * pct_ / 100) + 1;
                    hu2_->hit_by = 0;
                    if (hu2_->ap <= 0) { hu2_->ap = 0; hu2_->down = (uint8_t)!hu2_->keep; }
                }
            }
            /* Testing aid: ACR_BREAK_AREA="5000:56": 5 s in (counted the same way)
             * the breakable on game area 56 takes a hit of all its points, through
             * the game's own hit path, so what follows a break can be watched
             * (mission 1: the submarine's hull, its explosions and smoke). */
            static int break_done;
            const char *br_ = SDL_getenv("ACR_BREAK_AREA");
            const char *ba_ = br_ ? SDL_strchr(br_, ':') : NULL;
            if (ba_ && !break_done && SDL_GetTicks() - hold_since >= (Uint64)SDL_atoi(br_)) {
                break_done = 1;
                const int bi_ = acr_gen1_breakable_find(&battle.gim, SDL_atoi(ba_ + 1));
                if (bi_ >= 0) {
                    const acr_gen1_breakable *k_ = &battle.gim.breakable[bi_];
                    const int32_t at2_[3] = { k_->centre[0] + k_->offset[0], k_->centre[1] + k_->offset[1], k_->centre[2] + k_->offset[2] };
                    const int hit_ = acr_gen1_gimmicks_hit(&battle.gim, at2_, 10, k_->hp);
                    SDL_Log("test: game area %d's breakable %s (ACR_BREAK_AREA)", SDL_atoi(ba_ + 1), hit_ ? "hit with all its points" : "not hit");
                } else SDL_Log("test: no breakable on game area %d (ACR_BREAK_AREA)", SDL_atoi(ba_ + 1));
            }
        }
        if (hold) {
            int v[7] = { 0, 0, 0, 0, 0, -1, 0 }, sw[4] = { -1, -1, -1, -1 };
            static int blade_done, sw_done;
            SDL_sscanf(hold, "%d,%d,%d,%d,%d,%d,%d,%d:%d:%d:%d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6],
                       &sw[0], &sw[1], &sw[2], &sw[3]);
            /* (player 1's: fighter 1 while player 2 leads a split screen co-op) */
            if (sw_done < 4 && sw[sw_done] >= 0 && SDL_GetTicks() >= (Uint64)sw[sw_done]) { switch_pressed[fl_] = 1; ++sw_done; }
            in2[fl_].look = (int8_t)v[6];
            if (v[5] >= 0 && !blade_done && SDL_GetTicks() >= (Uint64)v[5]) { blade_pressed[fl_] = 1; blade_done = 1; }
            /* ACR_HOLD_MOVE_AT=8000: move, turn and strafe only from 8 s after start (rise first, then fly) */
            const char *mv_at_ = SDL_getenv("ACR_HOLD_MOVE_AT");
            if (mv_at_ && SDL_GetTicks() < (Uint64)SDL_atoi(mv_at_)) v[0] = v[1] = v[2] = 0;
            /* ACR_HOLD_BOOST_AT=4000: the booster only from 4 s after start (walk first: a ground boost) */
            const char *bo_at_ = SDL_getenv("ACR_HOLD_BOOST_AT");
            if (bo_at_ && SDL_GetTicks() < (Uint64)SDL_atoi(bo_at_)) v[3] = 0;
            in2[fl_].move = (int8_t)v[0]; in2[fl_].turn = (int8_t)v[1]; in2[fl_].strafe = (int8_t)v[2];
            in2[fl_].boost = (uint8_t)v[3];
            hold_fire = v[4] == 2 ? (int)((SDL_GetTicks() / 400) & 1) : v[4];   /* 2: press and release, 0.4 s each */
        }
        acr_gen1_actions act[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        act[0].fire = (uint8_t)((!fl_ && hold_fire) || (!fl_ && !mod[0] && controls_key_held(CK_FIRE)) ||
                                (ctl[0] && !back_held && (mod[0] ? SDL_GetGamepadAxis(ctl[0], SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 8000
                                                                 : controls_held(ctl[0], fl_, CT_FIRE))));
        if (two_players)
            act[1].fire = (uint8_t)((fl_ && hold_fire) || (fl_ && !mod[1] && controls_key_held(CK_FIRE)) ||
                                    (ctl[1] && !back_held && (mod[1] ? SDL_GetGamepadAxis(ctl[1], SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 8000
                                                                     : controls_held(ctl[1], !fl_, CT_FIRE))));
        for (int k = 2; k < LOCAL_N(); ++k) act[k].fire = (uint8_t)(pads[k] && controls_held(pads[k], k & 1, CT_FIRE));

        /* Coming in from a menu, the A that picked the fight may still be
         * down: boost and fire wait until each is let go once. */
        {
            static int latch[4];
            if (!g_was_fight) latch[0] = latch[1] = latch[2] = latch[3] = SDL_getenv("ACR_HOLD") ? 0 : 1;   /* testing: ACR_HOLD's boost and fire count at once */
            g_was_fight = 1;
            for (int k = 0; k < LOCAL_N(); ++k) {
                if (!latch[k]) continue;
                if (!in2[k].boost && !act[k].fire) latch[k] = 0;
                else in2[k].boost = act[k].fire = 0;
            }
        }
        /* A quick release of the booster between two steps still counts. */
        static int boost_released[4];
        for (int k = 0; k < LOCAL_N(); ++k) {
            if (!in2[k].boost) boost_released[k] = 1;
            in2[k].boost_tapped = (uint8_t)(in2[k].boost && boost_released[k]);
        }
        if (g_paused && mode == 1) {
            /* Paused: the controls do nothing to the fight (the poses read
             * them too); the left stick moves the menu's cursor. */
            for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) { SDL_zero(in2[k]); SDL_zero(act[k]); }
            for (int k = 0; k < 4; ++k)
                switch_pressed[k] = blade_pressed[k] = target_pressed[k] = lock_pressed[k] = quick_pressed[k] = 0;
            static int pause_stick;
            const int ay = ctl[fl_] ? SDL_GetGamepadAxis(ctl[fl_], SDL_GAMEPAD_AXIS_LEFTY) : 0;   /* player 1's */
            const int dir = ay < -20000 ? -1 : ay > 20000 ? 1 : 0;
            if (dir && dir != pause_stick && !fcam_photo_on()) { g_pause_sel = (g_pause_sel + (dir > 0 ? 1 : 2)) % 3; sfx_ui(SFX_UI_CURSOR); }
            pause_stick = dir;
        }
        /* AIM ASSIST (SYSTEM > ACCESSIBILITY, 2026-12-17; aim_assist.h): a pull
         * toward the target written into the pads' turn / tilt, before the
         * input is stored or sent. Never online (g_net), never when two people
         * fight each other on this PC, never while AI pilot training records
         * the fight; computer-flown fighters overwrite their input after. */
        if (g_settings.aim_assist && !g_net && !g_paused && !round_over &&
            !(two_players && acr_gen1_battle_team(&battle, 0) != acr_gen1_battle_team(&battle, 1))) {
            for (int k = 0; k < LOCAL_N() && k < acr_gen1_battle_fighters(&battle); ++k) {
                if ((k < 2 && mod[k]) || ai_pilot_recording(k) || battle.f[k].ap <= 0) continue;
                int32_t dy_, dp_, bw_, bh_;
                if (acr_gen1_battle_aim_info(&battle, k, &dy_, &dp_, &bw_, &bh_)) {
                    const int pulled_ = aim_assist_apply(g_settings.aim_assist, dy_, dp_, bw_, bh_, &in2[k].turn,
                                                         &in2[k].stick_rx, &in2[k].look, &in2[k].stick_ry);
                    /* Testing aid: ACR_AIM_LOG=1 logs the target's angles and the pull twice a second. */
                    static Uint64 aim_log_next_;
                    if (SDL_getenv("ACR_AIM_LOG") && SDL_GetTicks() >= aim_log_next_) {
                        aim_log_next_ = SDL_GetTicks() + 500;
                        SDL_Log("aim assist: fighter %d yaw %d pitch %d box %dx%d pull %d (rx %d ry %d)", k, (int)dy_, (int)dp_,
                                (int)bw_, (int)bh_, pulled_, in2[k].stick_rx, in2[k].stick_ry);
                    }
                }
            }
        }
        g_in[0] = in2[0];
        g_in[1] = in2[1];
        for (int k = 2; k < LOCAL_N(); ++k) g_in[k] = in2[k];

        const Uint64 now = SDL_GetTicksNS();
        /* paused, or the loading card still up (ui_style.c; not online, where the
         * other PC keeps time): the fight stands still */
        /* The end of a fight (end_cam.h): since when (real time), and whether an
         * AC went down (a knock-out, not a clock or the area's edge). */
        if (!round_over || mode != MODE_FIGHT) { g_endcam_t0 = 0; g_endcam_ko = 0; }
        else if (!g_endcam_t0) {
            g_endcam_t0 = SDL_GetTicks();
            for (int k_ = 0; k_ < acr_gen1_battle_fighters(&battle); ++k_) g_endcam_ko |= battle.f[k_].ap <= 0;
        }
        /* ... the last kill in slow motion: fewer steps of the same fight, so not
         * online (the other PC keeps time), the rankings' runs or the title's films. */
        const int end_slow_ = g_endcam_t0 && g_endcam_ko && !g_net && !g_party && !g_rank && g_rogue_fight != 6 &&
                              end_cam_on(g_settings.visuals) && SDL_GetTicks() - g_endcam_t0 < ECAM_SLOW_MS;
        uint32_t ticks = g_paused || fcam_replay_on() || (!g_net && ui_transition_holding(SDL_GetTicks())) ? 0
                       : acr_clock_advance(&clock, end_slow_ ? (now - last) * ECAM_SLOW_NUM / ECAM_SLOW_DEN : now - last);
        /* rankings: as many steps a frame as the PC can run (the round ends the batch) */
        if (g_rank && mode == 1) ticks = 4000;
        last = now;
        battle.step_ms = (uint16_t)(1000 / (g_tick_rate > 0 ? g_tick_rate : 22));
        battle.step_rate = def->step_rate;
        battle.gen1_rate = def->gen1_rate;
        if (mode == 1 && g_rogue_fight == 3 && tutorial_on() && !round_over)   /* the training's lessons (game time) */
            tutorial_frame(&battle, 0, (int)(ticks * battle.step_ms));
        else if (tutorial_on() && (mode != 1 || g_rogue_fight != 3)) tutorial_stop();
        def->landing_guess = def2->landing_guess = (uint8_t)g_landing_anim;
        if (g_party) {
            /* A big match (host-run, acr_hostrun.h): the host runs it at its
             * own pace; guests run ahead on their own controls from the
             * host's last pads. Lost / left players: the AI flies them. */
            const Uint64 now_ms = SDL_GetTicks();
            uint8_t pkt[ACR_HR_PACKET_MAX];
            int len, from_ = 0;
            while ((len = net_party_recv(party, pkt, sizeof pkt, &from_, now_ms)) > 0) {
                /* host: a guest's packets (pads, goodbye) speak for its own seat only (byte 4) */
                if (!party_hr.local && len >= 5 && pkt[4] != from_) continue;
                const int r_ = acr_hr_read(&party_hr, pkt, len);
                if (r_ == 2 && party_hr.local && (party_hr.gone & 1)) net_lost = 2;   /* the host left */
                if (r_ == 2 && !party_hr.local) party_dropped |= (uint16_t)(1u << from_);
            }
            if (!party_hr.local) {   /* host: a guest silent for 5 s is flown by the AI */
                for (int k = 1; k < party_hr.players; ++k)
                    if (!(party_dropped >> k & 1) && net_party_quiet_ms(party, k, now_ms) > 5000) {
                        SDL_Log("party: player %d went quiet, the AI flies them", k + 1);
                        acr_hr_drop(&party_hr, k);
                        party_dropped |= (uint16_t)(1u << k);
                    }
            } else if (net_lost != 2) {
                net_lost = net_party_quiet_ms(party, 0, now_ms) > 10000;   /* shown as lost; goes on if the host comes back */
            }
            const int me = party_hr.local;
            acr_gen1_ac before[ACR_GEN1_MAX_FIGHTERS];
            for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) before[k] = battle.f[k].ac;
            /* the guest's clock: a step more or less now and then, so its
             * pads reach the host just before the host runs their step */
            const int adj_ = ticks ? acr_hr_adjust(&party_hr) : 0;
            if (adj_ < 0) --ticks;
            else if (adj_ > 0) ++ticks;
            int ran = 0;
            for (uint32_t i = 0; i < ticks && net_lost != 2; ++i) {
                acr_gen1_actions a = act[0];
                a.next_weapon = (uint8_t)switch_pressed[0];
                a.blade = (uint8_t)blade_pressed[0];
                a.switch_target = (uint8_t)target_pressed[0];
                a.hard_lock = (uint8_t)lock_pressed[0];
                in2[0].quick = (uint8_t)quick_pressed[0];
                if (!acr_hr_tick(&party_hr, acr_rb_pack(&in2[0], &a))) break;   /* too far past the host's pads */
                ++ran;
                switch_pressed[0] = blade_pressed[0] = target_pressed[0] = lock_pressed[0] = quick_pressed[0] = 0;
                in2[0].boost_tapped = 0;
                boost_released[0] = !in2[0].boost;
            }
            if (net_lost != 2) {
                if (!me) {
                    for (int k = 1; k < party_hr.players; ++k) {
                        const int n = acr_hr_write(&party_hr, k, pkt, sizeof pkt);
                        if (n) net_party_send(party, k, pkt, n, now_ms);
                    }
                } else {
                    const int n = acr_hr_write(&party_hr, 0, pkt, sizeof pkt);
                    if (n) net_party_send(party, 0, pkt, n, now_ms);
                }
            }
            battle = party_hr.cur.b;
            if (ran) for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) prevs[k] = before[k];
            round_ms = party_hr.cur.round_ms;
            round_over = party_hr.cur.round_over;
            {   /* the game ticks the match moved on this frame, for the warning beeps */
                static uint32_t warn_frame_, warn_phase_;
                if (party_hr.frame < warn_frame_) warn_frame_ = 0, warn_phase_ = 0;   /* a new match */
                int gt_ = 0;
                for (; warn_frame_ < party_hr.frame; ++warn_frame_) {
                    warn_phase_ += battle.gen1_rate ? battle.gen1_rate : 1;
                    while (warn_phase_ >= (battle.step_rate ? battle.step_rate : 1)) { warn_phase_ -= battle.step_rate ? battle.step_rate : 1; ++gt_; }
                }
                if (gt_ > 4) gt_ = 4;
                WARN_TICKS(gt_);
            }
            live_ms = party_hr.cur.live_ms;
            round_result = party_hr.cur.result;
            if (party_hr.frame > 0) {   /* the poses follow the controls the match used (the host's last we have) */
                acr_rb_pad pads_[ACR_HR_PLAYERS];
                uint16_t ai_ = 0;
                const uint32_t c_ = acr_hr_confirmed(&party_hr);
                const uint32_t f_ = party_hr.frame - 1 < c_ ? party_hr.frame - 1 : c_ ? c_ - 1 : 0;
                acr_gen1_actions unused;
                if (acr_hr_pads(&party_hr, f_, pads_, &ai_))
                    for (int k = 0; k < party_hr.players; ++k)
                        if (!(ai_ >> k & 1)) acr_rb_unpack(pads_[k], &g_in[k], &unused);
                if (me) acr_rb_unpack(party_hr.own[(party_hr.frame - 1) % ACR_HR_RING], &g_in[me], &unused);
                for (int k = 0; k < acr_gen1_battle_fighters(&battle); ++k)
                    if (k >= party_hr.players || (ai_ >> k & 1)) g_in[k] = party_hr.cur.shown_in[k];
            }
        } else
        if (g_net) {
            /* Online: rollback runs the match (acr_rb_tick: our controls now,
             * the other player's as they arrive, going back to fix guesses). */
            const Uint64 now_ms = SDL_GetTicks();
            uint8_t pkt[ACR_RB_PACKET_MAX];
            int len;
            while ((len = net_link_recv(net, pkt, sizeof pkt, now_ms)) > 0)
                if (acr_rb_read(&net_rb, pkt, len) == 2) net_lost = 2;    /* they left */
            /* Nothing heard for 10 s: shown as lost, but the match goes on if they come back. */
            net_lost = net_lost == 2 ? 2 : net_link_quiet_ms(net, now_ms) > 10000;
            const int me = net_info.local;
            acr_gen1_ac before[ACR_GEN1_MAX_FIGHTERS];
            for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) before[k] = battle.f[k].ac;
            int ran = 0;
            for (uint32_t i = 0; i < ticks && !net_lost; ++i) {
                /* The PC that runs ahead skips a step now and then. */
                if (net_skip_cool > 0) --net_skip_cool;
                else if (acr_rb_should_wait(&net_rb)) { net_skip_cool = 10; ++net_skips; continue; }
                acr_gen1_actions a = act[0];
                a.next_weapon = (uint8_t)switch_pressed[0];
                a.blade = (uint8_t)blade_pressed[0];
                a.switch_target = (uint8_t)target_pressed[0];
                a.hard_lock = (uint8_t)lock_pressed[0];
                in2[0].quick = (uint8_t)quick_pressed[0];
                in2[0].overboost = (uint8_t)g_net_ob;   /* [Gen2] B5 */
                if (!acr_rb_tick(&net_rb, acr_rb_pack(&in2[0], &a))) {   /* waiting for them */
                    if (!net_wait_since) net_wait_since = now_ms;
                    break;
                }
                net_wait_since = 0;
                ++ran;
                switch_pressed[0] = blade_pressed[0] = target_pressed[0] = lock_pressed[0] = quick_pressed[0] = 0;
                g_net_ob = 0;
                in2[0].overboost = 0;
                in2[0].boost_tapped = 0;
                boost_released[0] = !in2[0].boost;
            }
            acr_rb_settle(&net_rb);
            if (g_sect.on) {
                net_sect_read(net);
                if (g_partner_quit_fight) net_lost = 2;
                const uint32_t d = acr_rb_desync(&net_rb);
                if (d && !g_sect.mine_at[1]) {   /* the step found different, if it is still kept */
                    const uint32_t c = d - 1;
                    if (c == net_rb.frame) net_sect_send(net, 1, c, &net_rb.cur);
                    else if (net_rb.frame - c < ACR_RB_RING) net_sect_send(net, 1, c, &net_rb.saved[c % ACR_RB_RING]);
                    else { g_sect.mine_at[1] = 1; SDL_strlcpy(g_sect.text[1], "STEP NO LONGER KEPT", sizeof g_sect.text[1]); }
                    net_sect_compare(1);
                }
            }
            if (!net_lost) {
                const int n = acr_rb_write(&net_rb, pkt, sizeof pkt);
                if (n) net_link_send(net, pkt, n, now_ms);
            }
            /* Menu messages go out here too (fight = 1: sending only): the
             * desync report's. Until 2026-11-30 nothing sent them during a
             * NETWORK match, so the report never reached the other PC and
             * the desync screen never named what differed. */
            net_link_service(net, now_ms, 1);
            battle = net_rb.cur.b;
            if (ran) for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) prevs[k] = before[k];
            if (ACR_GEN2) {   /* [Gen2] B5: the AC2 bodies as the match has them, for drawing and the HUD; R3 is OVER BOOST */
                const acr_gen2_vs_state *vs_ = acr_gen2_vs_of(&net_rb.cur);
                g_r3_overboost = 0;
                for (int k = 0; k < 2; ++k) {
                    if (!vs_ || !g_net_vs.on[k] || !g_g2p[k].on) continue;
                    g_g2p[k].link = vs_->link[k];
                    g_g2p[k].link_ok = 1;
                    g_g2p[k].live = vs_->live[k];
                }
                if (vs_ && g_net_vs.on[me & 1] && gen2_pilot_ob_button(0) == SDL_GAMEPAD_BUTTON_RIGHT_STICK) g_r3_overboost = 1;
            }
            round_ms = net_rb.cur.round_ms;
            round_over = net_rb.cur.round_over;
            {   /* the game ticks the match moved on this frame, for the warning beeps */
                static uint32_t warn_frame_, warn_phase_;
                if (net_rb.frame < warn_frame_) warn_frame_ = 0, warn_phase_ = 0;   /* a new match */
                int gt_ = 0;
                for (; warn_frame_ < net_rb.frame; ++warn_frame_) {
                    warn_phase_ += battle.gen1_rate ? battle.gen1_rate : 1;
                    while (warn_phase_ >= (battle.step_rate ? battle.step_rate : 1)) { warn_phase_ -= battle.step_rate ? battle.step_rate : 1; ++gt_; }
                }
                if (gt_ > 4) gt_ = 4;   /* after a stall: don't fire a burst of beeps */
                WARN_TICKS(gt_);
            }
            live_ms = net_rb.cur.live_ms;
            round_result = net_rb.cur.result;
            if (net_rb.frame > 0) {     /* the poses follow the controls the match used */
                const uint32_t f = net_rb.frame - 1;
                acr_gen1_actions unused;
                acr_rb_unpack(net_rb.pad[me][f % ACR_RB_RING], &g_in[me], &unused);
                {   /* AI pilot training: your own controls, once a frame (online
                     * the match steps under rollback; this is the latest step) */
                    static uint32_t aip_frame_;
                    if (net_rb.frame < aip_frame_) aip_frame_ = 0;   /* a new match */
                    const uint32_t ran_ = net_rb.frame - aip_frame_;
                    aip_frame_ = net_rb.frame;
                    if (ran_ && ai_pilot_recording(me)) {
                        static acr_gen1_input ain_[ACR_GEN1_MAX_FIGHTERS];
                        static acr_gen1_actions aact_[ACR_GEN1_MAX_FIGHTERS];
                        SDL_zero(ain_); SDL_zero(aact_);
                        ain_[me] = g_in[me]; aact_[me] = unused;
                        ai_pilot_fight_step(&battle, ain_, aact_, (int)(ran_ > 8 ? 8 : ran_) * battle.step_ms,
                                            !round_over && live_ms >= ACR_GEN1_READY_MS, g_stage_on ? g_stage.half : ARENA);
                    }
                }
                acr_rb_unpack(net_rb.used[f % ACR_RB_RING], &g_in[1 - me], &unused);
                for (int k = 2; k < acr_gen1_battle_fighters(&battle); ++k) g_in[k] = net_rb.cur.shown_in[k];
            }
        } else
        for (uint32_t i = 0; i < ticks; ++i) {
            prevs[0] = *P;
            prevs[1] = *T;
            for (int k = 2; k < acr_gen1_battle_fighters(&battle); ++k) prevs[k] = battle.f[k].ac;
            /* Two players: a two-minute round, decided as the VS engine
             * does: a knock-out settles 12 ticks after it (both down is a
             * draw); at time up the higher AP wins, equal AP is a draw. */
            /* The intro (fight_intro.h): either player's A (or blade / weapon
             * switch) jumps to READY, as acr_gen1_match_step does online. */
            if (!round_over && live_ms < 0 && live_ms >= -ACR_GEN1_INTRO_MS + ACR_GEN1_INTRO_SKIP_MS)
                for (int k = 0; k < 2; ++k)
                    if ((k == 0 || two_players) && (in2[k].boost_tapped || blade_pressed[k] || switch_pressed[k])) live_ms = 0;
            /* Testing aid: ACR_INTRO_AT=ms holds the intro at that moment (pictures of one
             * shot); past ACR_GEN1_INTRO_MS it holds READY that far in (its camera ease). */
            if (!round_over && live_ms < ACR_GEN1_READY_MS && SDL_getenv("ACR_INTRO_AT"))
                live_ms = -ACR_GEN1_INTRO_MS + SDL_atoi(SDL_getenv("ACR_INTRO_AT")) - battle.step_ms;
            const int ready_ = !round_over && live_ms < ACR_GEN1_READY_MS;   /* READY (and the intro): no controls, no clock */
            if (!round_over && live_ms < ACR_GEN1_READY_MS + ACR_GEN1_GO_MS) live_ms += battle.step_ms;
            if (!round_over && !ready_) g_fight_ms += battle.step_ms;   /* live time, clock or not (challenge boards) */
            if (round_over || ready_) {
                /* Round over: the game keeps running with every pilot's
                 * controls let go (AI included), so the ACs drop to the
                 * ground where they are. READY at the start: the same. */
            } else if (ACR_GEN2 && g_g2run.on) {
                /* [Gen2] AC2 MISSIONS: the mission's own rules settle it (no clock) */
                const int res = gen2_mission_step(&battle);
                if (!res) ko_ms = 0;
                if (res && (ko_ms += battle.step_ms) >= (res == 1 ? 3000 : 12 * 1000 / 22)) {
                    round_over = 1;
                    round_result = res;
                    /* success: the mission's reward into the Gen 2 garage (AC2's +0x28) */
                    if (res == 1) {
                        const long rw_ = gen2_missions_reward(g_g2run.map);
                        if (rw_ > 0) {
                            char pay_[96];
                            SDL_snprintf(pay_, sizeof pay_, "MISSION ACCOMPLISHED. %ld C PAID INTO YOUR GEN 2 GARAGE.",
                                         gen2_garage_pay(rw_));
                            g_radio_until = 0;
                            radio_say(pay_);
                        }
                    }
                    break;
                }
            } else if (two_players || g_ai_mode) {
                if (g_round_clock) round_ms -= battle.step_ms;
                if (round_ms < 0) round_ms = 0;
                const int res = acr_gen1_battle_result(&battle, round_ms <= 0);
                if (!res) ko_ms = 0;      /* back in the area before it settled */
                if (res && (round_ms <= 0 || (ko_ms += battle.step_ms) >= 12 * 1000 / 22)) {
                    round_over = 1;
                    round_result = res;
                    break;
                }
            } else if (battle.units) {
                /* A mission map in AC TEST: no clock; won once every enemy
                 * target (the target AC and the units in the fight) is
                 * down, lost when the player is down or out of the area. */
                const int res = acr_gen1_battle_result(&battle, 0);
                if (!res) ko_ms = 0;
                if (res && (ko_ms += battle.step_ms) >= 12 * 1000 / 22) {
                    round_over = 1;
                    round_result = res;
                    break;
                }
            } else if (g_stage_on && acr_gen1_stage_has_area_rule(&g_stage.collision)) {
                /* Against the still target there is no clock, but leaving
                 * the area (outside both inner boxes) still loses. */
                const int o0 = acr_gen1_battle_out_of_area(&battle, 0) == 2,
                          o1 = acr_gen1_battle_out_of_area(&battle, 1) == 2;
                const int res = o0 || o1 ? (o0 && o1 ? 3 : o0 ? 2 : 1) : 0;
                if (!res) ko_ms = 0;
                if (res && (ko_ms += battle.step_ms) >= 12 * 1000 / 22) {
                    round_over = 1;
                    round_result = res;
                    break;
                }
            }
            for (int k = 0; k < LOCAL_N(); ++k) {
                act[k].next_weapon = (uint8_t)switch_pressed[k]; switch_pressed[k] = 0;
                act[k].blade = (uint8_t)blade_pressed[k]; blade_pressed[k] = 0;
                act[k].switch_target = (uint8_t)target_pressed[k]; target_pressed[k] = 0;
                act[k].hard_lock = (uint8_t)lock_pressed[k]; lock_pressed[k] = 0;
                in2[k].quick = (uint8_t)quick_pressed[k]; quick_pressed[k] = 0;
            }
            /* The computer pilot presses its buttons like a pad, each step. */
            for (int k = 0; k < 2; ++k) {
                const int by_ai = g_ai_mode && ((k == 1 && !two_players) || (k == 0 && g_autopilot)) &&
                                  k < acr_gen1_battle_fighters(&battle);   /* a solo mission has no fighter 1 */
                if (!by_ai || live_ms < 0) continue;   /* (not during the intro: its opening starts at READY, as before) */
                acr_gen1_ai_step(&g_ai[k], &battle, k, g_stage_on ? g_stage.half : ARENA, &in2[k], &act[k]);
                g_in[k] = in2[k];
            }
            /* Rogue Arena co-op on this PC: the pair flies itself (after the players: 2-4 of them). */
            for (int k = LOCAL_N(); (g_rogue_fight == 4 || g_split_coop || g_big || (g_rogue_fight == 3 && missions_squad()) ||
                             (g_rogue_fight == 1 && battle.count > 2) || g_rogue_fight == 7) && live_ms >= 0 &&
                            k < acr_gen1_battle_fighters(&battle); ++k) {
                acr_gen1_ai_step(&g_ai[k], &battle, k, g_stage_on ? g_stage.half : ARENA, &in2[k], &act[k]);
                g_in[k] = in2[k];
            }
            /* A hired wingman with nobody near to fight comes after you (wingmen.h). */
            if (g_rogue_fight == 3 && live_ms >= 0 && wingmen_slot() >= 0 && wingmen_slot() < acr_gen1_battle_fighters(&battle)) {
                wing_regroup(&battle, wingmen_slot(), 1, &in2[wingmen_slot()]);
                g_in[wingmen_slot()] = in2[wingmen_slot()];
                static uint32_t wing_log_at_;
                if (SDL_getenv("ACR_WING_LOG") && SDL_GetTicks() >= wing_log_at_) {   /* testing aid: where it is */
                    wing_log_at_ = SDL_GetTicks() + 2000;
                    const acr_gen1_fighter *w_ = &battle.f[wingmen_slot()];
                    SDL_Log("wingman: at %d,%d,%d (you %d,%d,%d) AP %d target %d move %d turn %d boost %d fire %d",
                            (int)(w_->ac.x / 64), (int)(w_->ac.y / 64), (int)(w_->ac.z / 64), (int)(P->x / 64), (int)(P->y / 64),
                            (int)(P->z / 64), (int)w_->ap, acr_gen1_battle_target_any(&battle, wingmen_slot()),
                            in2[wingmen_slot()].move, in2[wingmen_slot()].turn, in2[wingmen_slot()].boost, act[wingmen_slot()].fire);
                }
            }
            /* Split screen co-op's AI wingmen keep up with the nearest player (a mission's quiet stretches). */
            for (int k = SPLIT_WING_FROM; g_split_coop && g_rogue_fight == 3 && live_ms >= 0 && k < SPLIT_WING_FROM + g_split_wing_n &&
                                          k < acr_gen1_battle_fighters(&battle); ++k) {
                wing_regroup(&battle, k, 2, &in2[k]);
                g_in[k] = in2[k];
            }
            /* A mission's ending (owner, 2026-12-08): from the request (the
             * radio's "Battle over. Combat system disengaged.", COM 153, or
             * the failure line) every pilot's controls are let go while the
             * stage runs on, the guns lowered (below), then the fade. */
            /* (and after: the result is set when end_ticks runs out, the
             * round over some 12 ticks later; in between the gun came up
             * again and dropped, owner 2026-12-10) */
            const int mission_ending_ = g_rogue_fight == 3 && (battle.mission.end_ticks || battle.mission.result);
            if (round_over || ready_ || mission_ending_) {
                SDL_memset(in2, 0, sizeof in2);
                SDL_memset(act, 0, sizeof act);
                SDL_memset(g_in, 0, sizeof g_in);
            }
            /* The arena's floors and walls (the defs are reloaded on part changes). */
            def->stage = def2->stage = battle.stage = g_stage_on ? &g_stage.collision : NULL;
            /* The mission map's doors: read into the battle when it starts (a
             * new battle has none), so rollback snapshots carry them. */
            battle.moving = g_stage_on ? &g_stage.collision : NULL;
            if (g_stage_on && battle.gim.stage != g_stage.id + 1) {
                acr_gen1_gimmicks_parse(g_stage.gimmicks ? g_stage.gimmicks : "", &battle.gim);
                battle.gim.stage = (int16_t)(g_stage.id + 1);
                for (int i_ = 0; i_ < g_stage.collision.moveds; ++i_) {   /* all shut again */
                    const int32_t z_[3] = { 0, 0, 0 };
                    acr_gen1_stage_place_area(&g_stage.collision, g_stage.collision.moved[i_].area, z_);
                }
            }
            battle.over = (uint8_t)round_over;    /* decided: hits after this don't count */
            {   /* the game ticks this step runs (as acr_gen1_battle_step counts them) */
                const int wticks = battle.step_rate && battle.gen1_rate
                    ? (int)((battle.tick_phase + battle.gen1_rate) / battle.step_rate) : 1;
                /* Gen 2 opponent: its pilot's controls go to the AC2 body, and
                 * the Gen 1 rules get none (nothing to move or drain). */
                acr_gen2_input gen2_in;
                g_gen2_link_live = GEN2_ON() && !g_net && battle.f[1].ap > 0 && acr_gen1_battle_fighters(&battle) > 1;
                /* [Gen2] AC2's own AI flies the Raven (feel pass), in place of ACR's */
                int gen2_aip_on_ = 0, gen2_ext_ = 0;
                if (g_gen2_link_live) {
                    gen2_link_ready();
                    gen2_aip_on_ = g_gen2_aip_ok && g_ai_mode && !two_players &&
                                   (g_gen2_arena || (g_gen2_menu && g_ai_mode == ACR_GEN1_AI_BALANCED));
                    if (gen2_aip_on_ && live_ms >= 0 && !(round_over || ready_ || mission_ending_)) {
                        int ob_ = 0;
                        acr_gen2_ai_pilot_step(&g_gen2_aip, &battle, 1, &g_gen2_link, g_tick_rate > 0 ? g_tick_rate : 22,
                                               &in2[1], &act[1], &ob_);
                        in2[1].quick = 0;
                        in2[1].crouch = 0;
                        g_in[1] = in2[1];
                        g_gen2_ob = ob_;
                        gen2_ext_ = g_gen2_aip.ext_press;   /* [Gen2] its extension (AC2's L3) */
                    }
                    /* [Gen2] the AI flies fighter 1: it overboosts by itself */
                    if (!gen2_aip_on_ && g_ai_mode && !two_players && !g_gen2_ob && battle.f[1].target <= 0) {
                        const float dx_ = (float)(battle.f[0].ac.x - battle.f[1].ac.x),
                                    dz_ = (float)(battle.f[0].ac.z - battle.f[1].ac.z);
                        g_gen2_ob = acr_gen2_link_ai_overboost(&g_gen2_link, sqrtf(dx_ * dx_ + dz_ * dz_) / ACR_GEN2_SIM_PER_UNIT,
                                                               in2[1].move > 0);
                    }
                    gen2_in = acr_gen2_link_input(&in2[1], g_gen2_ob);
                    gen2_in.extension = (uint8_t)gen2_ext_;
                    g_gen2_ob = 0;
                    in2[1].move = in2[1].turn = in2[1].strafe = 0;
                    in2[1].boost = in2[1].boost_tapped = in2[1].cruise = 0;
                } else g_gen2_link.synced = 0;   /* back on: start from where Gen 1 left it */
                /* [Gen2] B1: you fly an AC2 AC: your controls go to its AC2 body,
                 * R3 (pressed this step) to its overboost (gen2_pilot_*) */
                acr_gen2_input g2p_in_[2];
                int g2p_look_[2] = { 0, 0 };   /* [Gen2] B6: the view tilt, by AC2's rules (acr_gen2_link_look) */
                SDL_zero(g2p_in_);
                g_r3_overboost = 0;
                for (int k_ = 0; k_ < 2; ++k_) {   /* B4: either split screen player may fly one */
                    gen2_pilot_s *const gp_ = &g_g2p[k_];
                    gp_->live = gp_->on && (k_ == 0 ? !two_players : g_split_vs) && !g_net && battle.f[k_].ap > 0 &&
                                k_ < acr_gen1_battle_fighters(&battle);
                    const int pl_ = two_players ? k_ ^ g_split_flip : 0;   /* the player at its controls */
                    if (gp_->on && gen2_pilot_ob_button(pl_) == SDL_GAMEPAD_BUTTON_RIGHT_STICK) g_r3_overboost |= 1 << pl_;
                    if (gp_->live) {
                        gen2_pilot_ready(k_);
                        if (k_ == 0 && g_autopilot && g_ai_mode && !gp_->ob && acr_gen1_battle_fighters(&battle) > 1) {   /* the autopilot's */
                            const float dx_ = (float)(battle.f[1].ac.x - battle.f[0].ac.x),
                                        dz_ = (float)(battle.f[1].ac.z - battle.f[0].ac.z);
                            gp_->ob = acr_gen2_link_ai_overboost(&gp_->link, sqrtf(dx_ * dx_ + dz_ * dz_) / ACR_GEN2_SIM_PER_UNIT,
                                                                 in2[0].move > 0);
                        }
                        g2p_in_[k_] = acr_gen2_link_input(&in2[k_], gp_->ob);
                        g2p_in_[k_].extension = (uint8_t)gp_->ext;   /* [Gen2] its extension (L3) */
                        g2p_look_[k_] = in2[k_].look;
                        in2[k_].look = 0;
                        in2[k_].move = in2[k_].turn = in2[k_].strafe = 0;
                        in2[k_].boost = in2[k_].boost_tapped = in2[k_].cruise = 0;
                    } else gp_->link.synced = 0;
                    gp_->ob = gp_->ext = 0;
                }
                /* AI pilot training: what the player saw and pressed (ai_pilot.h) */
                ai_pilot_fight_step(&battle, in2, act, battle.step_ms, !(round_over || ready_), g_stage_on ? g_stage.half : ARENA);
                /* [Gen2] the blade: a swing starts by AC2's rules (energy, the
                 * wait after a lunge, the state) or not at all; the AC2 body
                 * then does the wind-up and the lunge, the battle the hit. */
                /* [Gen2] a shield's arm: the same button raises and lowers it
                 * (no blade then); the AI's by ACR's own rule (acr_gen2_link.h) */
                int gen2_shield_press_ = g_gen2_link_live && g_gen2_link.stats.shield_drain && act[1].blade;
                if (g_gen2_link_live && g_gen2_link.stats.shield_drain && g_ai_mode && !two_players && !gen2_aip_on_) {
                    const float dx_ = (float)(battle.f[0].ac.x - battle.f[1].ac.x),
                                dz_ = (float)(battle.f[0].ac.z - battle.f[1].ac.z);
                    gen2_shield_press_ = acr_gen2_link_ai_shield(&g_gen2_link, sqrtf(dx_ * dx_ + dz_ * dz_) / ACR_GEN2_SIM_PER_UNIT);
                }
                if (g_gen2_link_live && act[1].blade && !acr_gen2_link_blade_ready(&g_gen2_link)) act[1].blade = 0;
                const uint16_t gen2_swing0_ = battle.f[1].swing;
                /* [Gen2] B1: your blade and shield, by the same AC2 rules */
                int g2p_shield_press_[2];
                uint16_t g2p_swing0_[2];
                for (int k_ = 0; k_ < 2; ++k_) {
                    const gen2_pilot_s *const gp_ = &g_g2p[k_];
                    g2p_shield_press_[k_] = gp_->live && gp_->link.stats.shield_drain && act[k_].blade;
                    if (gp_->live && act[k_].blade && !acr_gen2_link_blade_ready(&gp_->link)) act[k_].blade = 0;
                    g2p_swing0_[k_] = battle.f[k_].swing;
                }
                /* A mission file's squad intro (mission_intro.h): the squad boosts in on
                 * held inputs, the player is held out of sight, then let fall; at the
                 * end (or a skip) everyone is put on their own spot. */
                if (g_mintro.on) {
                    if (!round_over && live_ms < 0) {
                        const float t_ = (float)(live_ms + MISSION_INTRO_MS);
                        g_mintro.last_t = t_;
                        for (int k = 1; k <= g_mintro.squad; ++k) {   /* boosting the whole intro, never running dry */
                            in2[k].move = 1; in2[k].boost = 1;
                            if (battle.f[k].def) { battle.f[k].ac.energy = battle.f[k].def->stats.energy_capacity; battle.f[k].ac.drained = 0; }
                            if (t_ >= MISSION_INTRO_DROP_MS && !g_mintro.moved)   /* the cut: out on the line toward the player */
                                spot_spawn(&battle.f[k].ac, &ac_data[k].def, &g_mintro.far[k - 1]);
                            if (t_ >= MISSION_INTRO_DROP_MS && t_ < MISSION_INTRO_DROP_MS + 150.0f)
                                in2[k].boost = 0;   /* let go a moment: a boost needs a fresh press after the re-place */
                        }
                        if (t_ >= MISSION_INTRO_DROP_MS) g_mintro.moved = 1;
                        if (t_ < MISSION_INTRO_DROP_MS) {   /* out of sight, far over its start */
                            P->x = P->px = P->sx = g_mintro.own.x * 64;
                            P->z = P->pz = P->sz = g_mintro.own.z * 64;
                            P->y = P->py = P->sy = (g_mintro.own.y - 40000) * 64;
                            P->vx = P->vy = P->vz = 0;
                        } else if (!g_mintro.dropped) {
                            acr_gen1_mission_spot up_ = g_mintro.own;
                            up_.y -= MISSION_INTRO_DROP_HEIGHT;
                            spot_spawn(P, def, &up_);
                            g_mintro.dropped = 1;
                        }
                    } else {
                        if (g_mintro.last_t < (float)MISSION_INTRO_MS - 200.0f) {   /* skipped: as the intro would end */
                            spot_spawn(P, def, &g_mintro.own);
                            for (int k = 1; k <= g_mintro.squad; ++k) spot_spawn(&battle.f[k].ac, &ac_data[k].def, &g_mintro.end[k - 1]);
                        }
                        g_mintro.on = 0;
                        /* No READY / GO (the arena's): the controls now (owner, 2026-12-08). */
                        if (!round_over) live_ms = ACR_GEN1_READY_MS + ACR_GEN1_GO_MS;
                        if (battle.mission.run.control_at < 0) battle.mission.run.control_at = (int32_t)battle.mission.run.tick;
                    }
                }
                /* The battle intro (mission_intro.h): count the forces once they're
                 * in; hold the player out of sight, then put it behind its start
                 * ground boosting in; at the end (or a skip) the controls. */
                if (g_bintro.on) {
                    if (!round_over && live_ms < 0) {
                        const float t_ = (float)(live_ms + g_bintro.total);
                        g_bintro.last_t = t_;
                        if (!g_bintro.counted && t_ >= 150.0f) {
                            battle_intro_counts *n_ = &g_bintro.n;
                            float fs_[3] = { 0, 0, 0 }, os_[3] = { (float)g_bintro.own.x, (float)-g_bintro.own.y, (float)g_bintro.own.z };
                            int fn_ = 0, on_ = 1;
                            for (int u_ = 0; u_ < battle.units; ++u_) {
                                const acr_gen1_unit *q_ = &battle.unit[u_];
                                if (q_->down || q_->ap <= 0) continue;
                                if (!q_->active) { if (q_->team != 0) ++n_->foe_later; continue; }
                                const int air_ = q_->o_cls == ACR_GEN1_OURS_FLYER || q_->o_cls == ACR_GEN1_OURS_HOVER ||
                                                 q_->o_cls == ACR_GEN1_OURS_GLIDER;
                                const float w_[3] = { q_->x / 64.0f, -q_->y / 64.0f, q_->z / 64.0f };
                                if (q_->team == 0) {
                                    if (q_->acu) ++n_->own_ac; else if (air_) ++n_->own_air; else ++n_->own_mt;
                                    for (int j_ = 0; j_ < 3; ++j_) os_[j_] += w_[j_];
                                    ++on_;
                                } else {
                                    if (q_->acu) ++n_->foe_ac; else if (air_) ++n_->foe_air; else ++n_->foe_mt;
                                    for (int j_ = 0; j_ < 3; ++j_) fs_[j_] += w_[j_];
                                    ++fn_;
                                }
                            }
                            for (int j_ = 0; j_ < 3; ++j_) {
                                g_bintro.side[j_] = os_[j_] / (float)on_;
                                g_bintro.foe[j_] = fn_ ? fs_[j_] / (float)fn_ : g_bintro.side[j_];
                            }
                            if (!fn_) {   /* nobody out there yet: look 8,000 ahead of your start */
                                const float yw_ = (float)g_bintro.own.facing * (6.2831853f / 4096.0f);
                                g_bintro.foe[0] += SDL_sinf(yw_) * 8000.0f; g_bintro.foe[2] += SDL_cosf(yw_) * 8000.0f;
                            }
                            /* the lead enemy AC (the rival intro's close-up): the first enemy AC unit */
                            for (int u_ = 0; u_ < battle.units && g_bintro.rival < 0; ++u_) {
                                const acr_gen1_unit *q_ = &battle.unit[u_];
                                if (q_->acu && q_->team != 0 && q_->active && !q_->down &&
                                    missions_acu_names(q_->record, &g_bintro.rival_ac, &g_bintro.rival_pilot, &g_bintro.rival_tactic)) {
                                    g_bintro.rival = u_;
                                    g_bintro.rival_at[0] = q_->x / 64.0f; g_bintro.rival_at[1] = -q_->y / 64.0f; g_bintro.rival_at[2] = q_->z / 64.0f;
                                    g_bintro.rival_line = missions_pilot_line(g_bintro.rival_tactic, MISSIONS_PILOT_OPEN, (unsigned)u_ * 7u + (unsigned)q_->record);
                                    g_bintro.rival_boss = q_->a_boss != 0;   /* a boss AC: its own opening line */
                                    if (q_->a_boss && missions_boss_line(0)) g_bintro.rival_line = missions_boss_line(0);
                                }
                            }
                            g_bintro.counted = 1;
                            SDL_Log("missions: battle intro: enemy %d AC, %d MT, %d air (%d later); allied %d AC, %d MT, %d air",
                                    n_->foe_ac, n_->foe_mt, n_->foe_air, n_->foe_later, n_->own_ac, n_->own_mt, n_->own_air);
                        }
                        if (t_ < g_bintro.run_at) {   /* out of sight, far over its start */
                            P->x = P->px = P->sx = g_bintro.own.x * 64;
                            P->z = P->pz = P->sz = g_bintro.own.z * 64;
                            P->y = P->py = P->sy = (g_bintro.own.y - 40000) * 64;
                            P->vx = P->vy = P->vz = 0;
                        } else {
                            if (!g_bintro.ran) { spot_spawn(P, def, &g_bintro.run_from); g_bintro.ran = 1; }
                            in2[0].move = g_bintro.run_len ? 1 : 0;   /* (recon: you stand on your start) */
                            in2[0].boost = g_bintro.run_len && t_ >= g_bintro.run_at + 150.0f;   /* a fresh press after the re-place */
                            P->energy = def->stats.energy_capacity; P->drained = 0;
                        }
                    } else {
                        if (g_bintro.last_t < (float)g_bintro.total - 200.0f) spot_spawn(P, def, &g_bintro.own);   /* skipped */
                        g_bintro.on = 0;
                        if (!round_over) live_ms = ACR_GEN1_READY_MS + ACR_GEN1_GO_MS;
                        if (battle.mission.run.control_at < 0) battle.mission.run.control_at = (int32_t)battle.mission.run.tick;
                    }
                }
                /* A hired wingman's lines (wingmen.h), once you have the controls. */
                if (g_rogue_fight == 3 && wingmen_slot() >= 0 && wingmen_slot() < acr_gen1_battle_fighters(&battle) && !round_over &&
                    live_ms >= 0 && !g_bintro.on && !g_mintro.on) {
                    const int w_ = wingmen_slot();
                    const unsigned ws_ = (unsigned)battle.mission.run.tick / 89u + (unsigned)w_;
                    if (!g_wing_voice.opened && live_ms > 800) { g_wing_voice.opened = 1; voice_say(wingmen_pilot(), wingmen_line(0, ws_), 1); }
                    if (battle.f[w_].ap <= 0) {
                        if (!g_wing_voice.down) { g_wing_voice.down = 1; voice_say(wingmen_pilot(), wingmen_line(2, ws_), 1); }
                    } else {
                        if (!g_wing_voice.hurt && (int64_t)battle.f[w_].ap * 3 < (int64_t)battle.f[w_].ap_max) {
                            g_wing_voice.hurt = 1;
                            voice_say(wingmen_pilot(), wingmen_line(1, ws_), 0);
                        }
                        const int wk_ = wing_kills(&battle, w_);
                        if (wk_ > g_wing_voice.kills) { g_wing_voice.kills = wk_; voice_say(wingmen_pilot(), wingmen_line(3, ws_), 0); }
                    }
                }
                /* Enemy AC pilots' lines (g_voice above), once you have the controls. */
                if (battle.mission.spec && battle.mission.spec->ours && !round_over && live_ms >= 0 && !g_bintro.on) {
                    const uint32_t now_ = SDL_GetTicks();
                    int na_ = 0;   /* enemy ACs still standing */
                    /* the enemy ACs: who, tactic, standing */
                    for (int i_ = 0; i_ < battle.units + ACR_GEN1_MAX_FIGHTERS; ++i_) {
                        const char *pl_ = NULL, *ac_ = NULL;
                        int tac_ = 0, down_ = 0, hurt_ = 0;
                        if (i_ < battle.units) {
                            const acr_gen1_unit *q_ = &battle.unit[i_];
                            if (!q_->acu || q_->team == 0 || (!q_->active && !q_->down)) continue;
                            if (!missions_acu_names(q_->record, &ac_, &pl_, &tac_)) continue;
                            down_ = q_->down || q_->ap <= 0;
                            hurt_ = q_->ap * 2 < q_->ap_max;
                            if (q_->a_boss) {   /* a boss AC (2026-12-17): its own lines, by phase; no "hurt" line */
                                if (down_) {
                                    if (!g_voice.down[i_]) {
                                        g_voice.down[i_] = 1;
                                        voice_say(pl_, boss_default_line(3), 1);
                                    }
                                    continue;
                                }
                                ++na_;
                                if (!g_voice.opened && live_ms > 1500) {
                                    g_voice.opened = 1;
                                    if (g_bintro.style != ACR_GEN1_INTRO_RIVAL) voice_say(pl_, boss_default_line(0), 1);
                                }
                                if (q_->a_phase > 1 && q_->a_phase > g_voice.boss_phase[i_]) {
                                    g_voice.boss_phase[i_] = q_->a_phase;
                                    voice_say(pl_, boss_default_line(q_->a_phase - 1), 1);
                                    SDL_Log("missions: boss %s phase %d (AP %d of %d)", ac_ ? ac_ : "?", q_->a_phase, (int)q_->ap,
                                            (int)q_->ap_max);
                                    if (q_->a_phase == 3 && missions_boss_music() >= 0) {
                                        SDL_Log("missions: boss song %d", missions_boss_music());
                                        music_play(missions_boss_music());
                                    }
                                }
                                continue;
                            }
                        } else {
                            const int k_ = i_ - battle.units;
                            if (k_ < 1 || k_ >= acr_gen1_battle_fighters(&battle) || acr_gen1_battle_team(&battle, k_) == 0 ||
                                !g_voice.ap_max[k_]) continue;
                            pl_ = g_intro_pilot[k_][0] ? g_intro_pilot[k_] : g_intro_ac[k_];
                            down_ = battle.f[k_].ap <= 0;
                            hurt_ = (int32_t)battle.f[k_].ap * 2 < g_voice.ap_max[k_];
                        }
                        const int v_ = i_ < battle.units ? i_ : ACR_GEN1_MAX_UNITS + (i_ - battle.units);
                        const unsigned seed_ = (unsigned)i_ * 7u + (unsigned)battle.mission.run.tick / 97u;
                        if (down_) {
                            if (!g_voice.down[v_]) {
                                g_voice.down[v_] = 1;
                                voice_say(pl_, missions_pilot_line(tac_, MISSIONS_PILOT_DOWN, seed_), 1);
                                g_voice.pending_lost = 1; g_voice.lost_at = now_ + 2500;
                            }
                            continue;
                        }
                        ++na_;
                        if (!g_voice.opened && live_ms > 1500 && g_bintro.style != ACR_GEN1_INTRO_RIVAL) {
                            g_voice.opened = 1;   /* (the rival intro already had the lead's line) */
                            voice_say(pl_, missions_pilot_line(tac_, MISSIONS_PILOT_OPEN, seed_), 0);
                        }
                        if (hurt_ && !g_voice.hurt[v_] && now_ >= g_voice.next_ms) {
                            g_voice.hurt[v_] = 1;
                            voice_say(pl_, missions_pilot_line(tac_, MISSIONS_PILOT_HURT, seed_), 0);
                        }
                        if (g_voice.pending_lost && now_ >= g_voice.lost_at && now_ >= g_voice.next_ms) {
                            g_voice.pending_lost = 0;
                            voice_say(pl_, missions_pilot_line(tac_, MISSIONS_PILOT_LOST_ONE, seed_), 0);
                        }
                        if (!g_voice.taunted && g_voice.own_ap_max > 0 && (int32_t)battle.f[0].ap * 10 < g_voice.own_ap_max * 3 &&
                            battle.f[0].ap > 0 && now_ >= g_voice.next_ms) {
                            g_voice.taunted = 1;
                            voice_say(pl_, missions_pilot_line(tac_, MISSIONS_PILOT_TAUNT, seed_), 0);
                        }
                    }
                    if (!na_) g_voice.pending_lost = 0;
                    if (g_bintro.style == ACR_GEN1_INTRO_RIVAL) g_voice.opened = 1;
                }
                /* [Gen2] its AC2 energy bar: AC2 energy weapons pay from it
                 * and the AI reads it (feel pass; the Gen 1 bar was used) */
                battle.f[1].gen2_energy_on = (uint8_t)g_gen2_link_live;
                if (g_gen2_link_live) {
                    battle.f[1].gen2_energy = g_gen2_link.ac.energy;
                    battle.f[1].gen2_energy_max = g_gen2_link.stats.boost_max;
                    battle.f[1].gen2_charging = g_gen2_link.ac.charging;
                    battle.f[1].gen2_en_spent = 0;
                }
                /* [Gen2] its extension's state, to the battle (relation missiles,
                 * the interceptor: acr_gen2_ext.h) */
                if (g_gen2_link_live) acr_gen2_ext_to_battle(&battle.f[1], &g_gen2_link);
                else battle.f[1].gen2_ext_kind = 0;
                for (int k_ = 0; k_ < 2; ++k_) {   /* [Gen2] B1: your AC2 energy bar, the same way (B4: either player's) */
                    const gen2_pilot_s *const gp_ = &g_g2p[k_];
                    if (k_ == 1 && g_gen2_link_live) continue;   /* (GEN 2 TEST's opponent: its own, above) */
                    battle.f[k_].gen2_energy_on = (uint8_t)gp_->live;
                    if (gp_->live) {
                        battle.f[k_].gen2_energy = gp_->link.ac.energy;
                        battle.f[k_].gen2_energy_max = gp_->link.stats.boost_max;
                        battle.f[k_].gen2_charging = gp_->link.ac.charging;
                        battle.f[k_].gen2_en_spent = 0;
                    }
                }
                for (int k_ = 0; k_ < 2; ++k_) {   /* [Gen2] the pilots' extensions too */
                    if (k_ == 1 && g_gen2_link_live) continue;
                    if (g_g2p[k_].live) acr_gen2_ext_to_battle(&battle.f[k_], &g_g2p[k_].link);
                    else battle.f[k_].gen2_ext_kind = 0;
                }
                /* Replays (docs/REPLAYS.md): every step's controls, and what the game
                 * changed between steps. Not the rankings' thousands of steps a frame,
                 * nor the title screen's film. */
                const int rec_ = !g_rank && g_rogue_fight != 6;
                if (rec_) fr_before_step(&battle, in2, act);
                acr_gen1_battle_step(&battle, in2, act);
                if (rec_) fr_after_step(&battle);
                if (g_gen2_link_live) acr_gen2_ext_from_battle(&battle.f[1], &g_gen2_link);
                for (int k_ = 0; k_ < 2; ++k_)
                    if (g_g2p[k_].live && !(k_ == 1 && g_gen2_link_live)) acr_gen2_ext_from_battle(&battle.f[k_], &g_g2p[k_].link);
                /* [Gen2] an extension booster's flame (fx.h) */
                fx_set_ext_flame(1, g_gen2_link_live && g_gen2_link.ac.ext_flame
                                        ? (g_gen2_link.stats.ext_kind == ACR_GEN2_EXT_DIVE ? 2 : 1)
                                    : g_g2p[1].live && g_g2p[1].link.ac.ext_flame
                                        ? (g_g2p[1].link.stats.ext_kind == ACR_GEN2_EXT_DIVE ? 2 : 1) : 0);
                fx_set_ext_flame(0, g_g2p[0].live && g_g2p[0].link.ac.ext_flame
                                        ? (g_g2p[0].link.stats.ext_kind == ACR_GEN2_EXT_DIVE ? 2 : 1) : 0);
                if (g_gen2_link_live && battle.f[1].gen2_en_spent) {
                    g_gen2_link.ac.energy -= battle.f[1].gen2_en_spent;
                    if (g_gen2_link.ac.energy < 0) g_gen2_link.ac.energy = 0;
                    battle.f[1].gen2_en_spent = 0;
                }
                for (int k_ = 0; k_ < 2; ++k_) {
                    gen2_pilot_s *const gp_ = &g_g2p[k_];
                    if (gp_->live && battle.f[k_].gen2_en_spent) {
                        gp_->link.ac.energy -= battle.f[k_].gen2_en_spent;
                        if (gp_->link.ac.energy < 0) gp_->link.ac.energy = 0;
                        battle.f[k_].gen2_en_spent = 0;
                    }
                }
                {   /* VIBRATION (rumble.h): each player's controller shakes when their AC loses AP */
                    static int32_t rumble_ap_[4];
                    for (int k_ = 0; k_ < LOCAL_N(); ++k_) {
                        const int32_t ap_ = battle.f[k_].ap;
                        SDL_Gamepad *const p_ = k_ >= 2 ? pads[k_] : (k_ == 0 || two_players) ? ctl[k_] : NULL;
                        const rumble_out r_ = rumble_for_hit(rumble_ap_[k_], ap_, battle.f[k_].ap_max, g_settings.vibration);
                        if (p_ && r_.ms && !ai_pilot_recording(k_)) SDL_RumbleGamepad(p_, r_.low, r_.high, r_.ms);
                        rumble_ap_[k_] = ap_;
                    }
                }
                if (g_rank) ++g_rank_steps;
                /* AC1 workbench: UNLIMITED EN for player 1, never while recorded */
                if (ac1wb_unlimited_en() && wb_extras_ok() && !ai_pilot_recording(0) && battle.f[0].def) {
                    battle.f[0].ac.energy = battle.f[0].def->stats.energy_capacity;
                    battle.f[0].ac.drained = 0;
                }
                if (g_gen2_link_live) {
                    acr_gen2_target gen2_tg_;
                    const int tgi_ = acr_gen1_battle_target(&battle, 1);
                    gen2_in.blade = (uint8_t)((!gen2_swing0_ && battle.f[1].swing) || gen2_shield_press_);
                    if (tgi_ >= 0 && tgi_ < acr_gen1_battle_fighters(&battle)) {   /* locked on an AC */
                        acr_gen2_link_target(&gen2_tg_, &battle.f[tgi_].ac);
                        gen2_in.target = &gen2_tg_;
                    }
                    acr_gen2_link_step(&g_gen2_link, &battle.f[1].ac, &gen2_in, g_tick_rate > 0 ? g_tick_rate : 22,
                                       battle.stage, g_stage_on ? g_stage.half : ARENA);
                    battle.f[1].gen2_shield_up = g_gen2_link.ac.shield_up;   /* [Gen2] the battle blocks with it */
                }
                for (int k_ = 0; k_ < 2; ++k_) {   /* [Gen2] B1: your AC2 body moves (B4: either player's) */
                    gen2_pilot_s *const gp_ = &g_g2p[k_];
                    if (!gp_->live) continue;
                    acr_gen2_target tg_;
                    const int tgi_ = acr_gen1_battle_target(&battle, k_);
                    g2p_in_[k_].blade = (uint8_t)((!g2p_swing0_[k_] && battle.f[k_].swing) || g2p_shield_press_[k_]);
                    if (tgi_ >= 0 && tgi_ < acr_gen1_battle_fighters(&battle)) {
                        acr_gen2_link_target(&tg_, &battle.f[tgi_].ac);
                        g2p_in_[k_].target = &tg_;
                    }
                    acr_gen2_link_step(&gp_->link, &battle.f[k_].ac, &g2p_in_[k_], g_tick_rate > 0 ? g_tick_rate : 22,
                                       battle.stage, g_stage_on ? g_stage.half : ARENA);
                    acr_gen2_link_look(&gp_->link, &battle.f[k_].ac, g2p_look_[k_]);
                    battle.f[k_].gen2_shield_up = gp_->link.ac.shield_up;
                }
                /* Effects watch every step, not only every frame: a fast shot
                 * (WG-RF/E, 2,700 a tick) can be born and hit between two
                 * frames. Presentation only. (Online, rollback steps the
                 * fight; there the effects still look once a frame.) */
                fx_update(&battle, SDL_GetTicksNS());
                {   /* testing aid: say when a breakable breaks and which doors it reached */
                    static int16_t broken_seen_[ACR_GEN1_MAX_BREAKABLES];
                    for (int i_ = 0; i_ < battle.gim.breakables; ++i_) {
                        const acr_gen1_breakable *k_ = &battle.gim.breakable[i_];
                        if (k_->hp <= 0 && broken_seen_[i_] != battle.gim.stage) {
                            broken_seen_[i_] = battle.gim.stage;
                            const int d_ = acr_gen1_door_find(&battle.gim, k_->target);
                            SDL_Log("stage %d: area %d broken; its event: kind %d, a %d, b %d, line %d, command %d (door %s, state %d)",
                                    battle.gim.stage - 1, k_->game_area, k_->kind, k_->count, k_->target, k_->line, k_->cmd,
                                    d_ >= 0 ? "found" : "missing", d_ >= 0 ? battle.gim.door[d_].state : -1);
                        }
                    }
                }
                if (g_stage_on && battle.gim.stage == g_stage.id + 1) {
                    for (int i_ = 0; i_ < battle.gim.doors; ++i_)
                        demo_stage_place_area(&g_stage, battle.gim.door[i_].area, battle.gim.door[i_].offset);
                    for (int i_ = 0; i_ < battle.gim.breakables; ++i_) {
                        demo_stage_place_area(&g_stage, battle.gim.breakable[i_].area, battle.gim.breakable[i_].offset);
                        if (battle.gim.breakable[i_].has_wreck)
                            demo_stage_place_area(&g_stage, battle.gim.breakable[i_].wreck_area, battle.gim.breakable[i_].wreck_offset);
                    }
                    for (int i_ = 0; i_ < battle.gim.lifts; ++i_)
                        demo_stage_place_area(&g_stage, battle.gim.lift[i_].area, battle.gim.lift[i_].offset);
                    for (int i_ = 0; i_ < battle.gim.ships; ++i_)
                        demo_stage_place_area(&g_stage, battle.gim.ship[i_].area, battle.gim.ship[i_].offset);
                    if (battle.gim.doors == 0 && battle.gim.breakables == 0 && battle.gim.lifts == 0 && battle.gim.ships == 0)
                        for (int i_ = 0; i_ < g_stage.drawn_moveds; ++i_) {
                            const int32_t z_[3] = { 0, 0, 0 };
                            demo_stage_place_area(&g_stage, g_stage.drawn_moved[i_].area, z_);
                        }
                }
                WARN_TICKS(wticks);
            }
            if (battle.mission.flags & ACR_GEN1_MISSION_SWAP) {
                /* P4 Altered circumstances: the examiner withdraws and the
                 * challenger (an arena AC, flown by its own AI) drops in
                 * from above on the east side; the clock gets its extra
                 * time and the Nest says to go on. */
                if (missions_challenger() && acr_gen1_mission_foe(&battle) == 2) {
                    /* split screen co-op: the opponent is fighter 2 */
                    const rogue_fight *cf = missions_fight_info();
                    memcpy(parts_ai[0], cf->parts[1], sizeof parts_ai[0]);
                    demo_load(dir, parts_ai[0], &ac_data[2], err, sizeof err);
                    g_paint_on[2] = 1;
                    memcpy(g_paint[2], cf->colours[1], sizeof g_paint[2]);
                    g_rogue_prof = cf->ai;
                    g_ai_mode = AI_ROGUE;
                    g_plus_ai[0] = cf->plus[1];
                    set_rate(&clock, &ac_data[2].def, g_tick_rate);
                    ac_data[2].def.stage = g_stage_on ? &g_stage.collision : NULL;
                    SETUP_FIGHTER(2);
                    acr_gen1_mission_spot drop = acr_gen1_p4_challenger_drop;
                    drop.y -= ACR_GEN1_P4_DROP_HEIGHT;
                    spot_spawn(&battle.f[2].ac, &ac_data[2].def, &drop);
                    prevs[2] = battle.f[2].ac;
                    SPLIT_COOP_AI();
                    battle.targeted = 0;
                    acr_gen1_battle_retarget(&battle);
                } else if (missions_challenger()) {
                    const rogue_fight *cf = missions_fight_info();
                    memcpy(parts2, cf->parts[1], sizeof parts2);
                    demo_load(dir, parts2, &ac_data[1], err, sizeof err);
                    g_paint_on[1] = 1;
                    memcpy(g_paint[1], cf->colours[1], sizeof g_paint[1]);
                    g_rogue_prof = cf->ai;
                    g_ai_mode = AI_ROGUE;
                    g_plus2 = cf->plus[1];
                    g_options[1] = missions_foe_options();
                    SETUP_FIGHTER(1);
                    acr_gen1_mission_spot drop = acr_gen1_p4_challenger_drop;
                    drop.y -= ACR_GEN1_P4_DROP_HEIGHT;
                    spot_spawn(T, def2, &drop);
                    prevs[1] = *T;
                    const acr_gen1_ai_profile p_ = ai_profile(g_ai_mode);
                    acr_gen1_ai_init(&g_ai[1], &p_, 0x5678u + (uint32_t)(++g_ai_round) * 7919u);
                    battle.targeted = 0;
                    acr_gen1_battle_retarget(&battle);
                } else
                    SDL_Log("missions: the challenger isn't in this import (re-import your disc); the examiner stays");
                round_ms += missions_extra_ms();
                acr_gen1_mission_challenger_in(&battle);
                radio_say(missions_radio(1));
            }
            if (battle.mission.run.on) {   /* a mission played from its spec (acr_gen1_mspec.h) */
                static uint16_t seen_radio, seen_out;
                static uint32_t last_tick;
                static int spec_line_up;   /* the radio box shows the spec's line */
                const acr_gen1_mspec_run *r_ = &battle.mission.run;
                if (r_->tick < last_tick) seen_radio = seen_out = 0;   /* a new mission */
                last_tick = r_->tick;
                {   /* Testing aid: ACR_MISSION_WATCH=1 logs, once a second, what the spec's
                     * conditions read: the tick, the section the player is in (by position)
                     * and the one stood on (the floor's, acr_gen1_mspec_floor), the feet's
                     * height against that floor, the radio line up. */
                    static uint32_t watch_at, watch_last;
                    static int watch = -1;
                    if (watch < 0) { const char *e_ = SDL_getenv("ACR_MISSION_WATCH"); watch = e_ && *e_ && *e_ != '0'; }
                    if (r_->tick < watch_last) watch_at = 0;   /* a new mission */
                    watch_last = r_->tick;
                    if (watch && r_->tick >= watch_at) {
                        if (!watch_at)   /* the map's area boxes once (game x as ACR_PLAYER_AT takes it) */
                            for (int bi_ = 1; bi_ <= 2; ++bi_) {
                                int32_t lo_[3], hi_[3];
                                if (acr_gen1_mspec_area_box(&battle, bi_, lo_, hi_))
                                    SDL_Log("mission watch: area box %d x %d..%d, z %d..%d", bi_, (int)lo_[0], (int)hi_[0],
                                            (int)lo_[2], (int)hi_[2]);
                            }
                        watch_at = r_->tick + 22;
                        const acr_gen1_ac *a_ = &battle.f[0].ac;
                        int32_t fy_ = 0;
                        int on_ = -1;
                        const int found_ = acr_gen1_mspec_floor(&battle, 0, &fy_, &on_);
                        SDL_Log("mission watch: tick %u, in section %d, standing on section %d, at %d %d %d, floor %s%d, radio line %d",
                                (unsigned)r_->tick, r_->player_section, found_ ? on_ : -1,
                                (int)ACR_GX(a_->x / 64), (int)(a_->y / 64), (int)(a_->z / 64),
                                found_ ? "" : "none ", found_ ? (int)fy_ : 0, r_->radio);
                        /* and each enemy unit: placement, active, down, AP, where, target */
                        if (SDL_getenv("ACR_MISSION_WATCH_UNITS"))
                            for (int u_ = 0; u_ < battle.units; ++u_) {
                                const acr_gen1_unit *un_ = &battle.unit[u_];
                                SDL_Log("  unit %d: placement %d type %d active %d wait %d down %d ap %d at %d %d %d target %d brain %d anim %d mv %d oa %d %d %d %d mot %d",
                                        u_, un_->record, un_->type, un_->active, un_->wait, un_->down, (int)un_->ap,
                                        (int)ACR_GX(un_->x / 64), (int)(un_->y / 64), (int)(un_->z / 64), un_->target, un_->brain, un_->anim, un_->o_move, un_->o_anim[1], un_->o_anim[2], un_->o_anim[3], un_->o_anim[4], un_->motion != NULL);
                            }
                        if (SDL_getenv("ACR_MISSION_WATCH_UNITS"))   /* units the spawn check moved or took out */
                            for (int u_ = 0; u_ < battle.units; ++u_) {
                                const acr_gen1_unit *un_ = &battle.unit[u_];
                                if (un_->spawn_fix >= 2)
                                    SDL_Log("  spawn fix: unit %d placement %d %s from %d %d %d", u_, un_->record,
                                            un_->spawn_fix == 2 ? "moved" : "taken out", (int)ACR_GX(un_->spawn_was[0]),
                                            (int)un_->spawn_was[1], (int)un_->spawn_was[2]);
                            }
                        SDL_Log("  player AP %d, unit tactics: fell back %d, called help %d (answered %d), ducked %d, peeked %d",
                                (int)battle.f[0].ap, battle.tactics.flee, battle.tactics.help, battle.tactics.answered,
                                battle.tactics.duck, battle.tactics.peek);
                        for (int k_ = 1; k_ < acr_gen1_battle_fighters(&battle); ++k_)   /* a mission file's squad */
                            SDL_Log("  AC %d: team %d AP %d at %d %d %d target %d weapon %d kneeling %d energy %d", k_,
                                    acr_gen1_battle_team(&battle, k_), (int)battle.f[k_].ap, (int)(battle.f[k_].ac.sx / 64),
                                    (int)(battle.f[k_].ac.sy / 64), (int)(battle.f[k_].ac.sz / 64), battle.f[k_].target,
                                    battle.f[k_].current, battle.f[k_].kneeling, (int)battle.f[k_].ac.energy);
                    }
                }
                if (r_->radio_serial != seen_radio) {
                    seen_radio = r_->radio_serial;
                    if (r_->radio >= 0) {
                        const char *line_ = r_->radio >= ACR_GEN1_CUSTOM_LINE_BASE ? missions_own_line(r_->radio - ACR_GEN1_CUSTOM_LINE_BASE)
                                                                                   : demo_units_radio(g_import_dir, r_->radio);
                        char num_[24];
                        SDL_snprintf(num_, sizeof num_, "(radio line %d)", r_->radio);
                        g_radio_until = 0;
                        radio_say(line_ ? line_ : num_);
                        spec_line_up = 1;
                    }
                }
                /* The line stays as long as the mission's radio says (its
                 * box's own life, chat 4f), not the 5 seconds of radio_say. */
                if (spec_line_up) {
                    if (r_->radio < 0) { g_radio_until = 0; spec_line_up = 0; }
                    else g_radio_until = SDL_GetTicks() + 1000;
                }
                /* Sounds, music, fades, parts, Ravens: logged for now (the
                 * missions engine's sound and music numbers aren't matched to
                 * the import's yet; docs/missions/RUNNER.md). */
                for (; seen_out != r_->out_serial; ++seen_out) {
                    static const char *const k_out_[] = { "?", "music", "sound", "fade to black", "fade to white",
                                                          "part", "Raven beaten", "fade from black", "fade from white" };
                    const int kind_ = r_->out[seen_out % ACR_GEN1_MSPEC_OUTBOX].kind;
                    SDL_Log("mission spec: %s %d", k_out_[kind_ < 9 ? kind_ : 0], r_->out[seen_out % ACR_GEN1_MSPEC_OUTBOX].v);
                    if (kind_ == ACR_MSO_FADE_BLACK || kind_ == ACR_MSO_FADE_WHITE || kind_ == ACR_MSO_FADE_IN ||
                        kind_ == ACR_MSO_FADE_FROM_WHITE) {   /* drawn over the fight (g_mfade) */
                        g_mfade.on = 1;
                        g_mfade.white = kind_ == ACR_MSO_FADE_WHITE || kind_ == ACR_MSO_FADE_FROM_WHITE;
                        g_mfade.in = kind_ == ACR_MSO_FADE_IN || kind_ == ACR_MSO_FADE_FROM_WHITE;
                        g_mfade.ticks = r_->out[seen_out % ACR_GEN1_MSPEC_OUTBOX].v > 0 ? r_->out[seen_out % ACR_GEN1_MSPEC_OUTBOX].v : 1;
                        g_mfade.at = r_->tick;
                    }
                    if (kind_ == ACR_MSO_RAVEN) arena_mission_raven(r_->out[seen_out % ACR_GEN1_MSPEC_OUTBOX].v);
                    /* A part found in the mission: yours from this moment, whatever the mission's
                     * end (the MoA disc adds it to the inventory at once and never takes it back;
                     * acr_gen1_mspec.h "Using a point"). */
                    if (kind_ == ACR_MSO_GIVE_PART) {
                        int cat_, ix_;
                        if (acr_gen1_owned_part(r_->out[seen_out % ACR_GEN1_MSPEC_OUTBOX].v, &cat_, &ix_)) {
                            if (g_hangar.owned[cat_][ix_] < ACR_GEN1_OWN_MAX) ++g_hangar.owned[cat_][ix_];
                            hangar_save();
                            SDL_Log("mission spec: part found: category %d part %d, now %d owned", cat_, ix_, g_hangar.owned[cat_][ix_]);
                        }
                    }
                }
                /* Master of Arena's end now comes from its story, after the ending screen
                 * (missions.c ending_done: the disc's 0x800571D0 runs only from the menu,
                 * after Enter Factory + the Final Mission were won in story mode). */
            }
            if (battle.mission.map) {      /* the map's script: log each step it takes */
                static acr_gen1_mission last_m;
                const acr_gen1_mission *m_ = &battle.mission;
                if (m_->phase != last_m.phase || m_->result != last_m.result || (m_->flags & ~last_m.flags) ||
                    (m_->end_ticks && !last_m.end_ticks)) {
                    int up = 0;
                    for (int u_ = 0; u_ < battle.units; ++u_) up += battle.unit[u_].active && !battle.unit[u_].down;
                    SDL_Log("mission %02d script: step %d, flags %d, ending in %d ticks%s (%d units in the fight)",
                            m_->map - 1, m_->phase, m_->flags, m_->end_ticks,
                            m_->result == ACR_GEN1_MISSION_FAILED ? ", FAILED" : m_->result ? ", DONE" : "", up);
                }
                last_m = *m_;
            }
            for (int k = 0; k < LOCAL_N(); ++k) { in2[k].boost_tapped = 0; boost_released[k] = !in2[k].boost; }
            /* Rogue Arena co-op: the order the players go down (the free-for-all's ranks) */
            if (g_rogue_fight == 4)
                for (int k = 0; k < LOCAL_N() && k < acr_gen1_battle_fighters(&battle); ++k)
                    if (battle.f[k].ap <= 0 && !g_down_at[k]) g_down_at[k] = ++g_downs;
            /* the open floor's square walls (the shown position too, so drawing stops there) */
            const int32_t lim = ARENA * 64;
            for (int k = 0; k < 2 && !g_stage_on; ++k) {
                acr_gen1_ac *q = &battle.f[k].ac;
                int32_t *const xs[3] = { &q->x, &q->px, &q->sx }, *const zs[3] = { &q->z, &q->pz, &q->sz };
                for (int c = 0; c < 3; ++c) {
                    if (*xs[c] > lim) { *xs[c] = lim; q->vx = 0; }
                    if (*xs[c] < -lim) { *xs[c] = -lim; q->vx = 0; }
                    if (*zs[c] > lim) { *zs[c] = lim; q->vz = 0; }
                    if (*zs[c] < -lim) { *zs[c] = -lim; q->vz = 0; }
                }
            }
            /* The target comes back 3 seconds after it is destroyed. */
            if (!two_players && !g_ai_mode && battle.f[1].ap <= 0) {
                respawn_ms += battle.step_ms;
                if (respawn_ms >= 3000) {
                    respawn_ms = 0;
                    battle.f[1].ap = battle.f[1].ap_max;
                    if (g_stage_on) stage_spawn(T, def2, 1);
                    else acr_gen1_ac_spawn(T, def2, target_side() * 64, (target_dist() - 2500) * 64, 2048);
                    prevs[1] = *T;
                }
            }
        }

        /* The replay viewer and photo mode (fight_cam.h, docs/REPLAYS.md): the
         * camera's sticks, and the replay's steps for this frame. */
        g_replay_capturing = mode == MODE_FIGHT && fr_steps() > 0 && !round_over && !fcam_hides_hud();
        {   /* Testing aids: ACR_REPLAY_AT=ms opens the replay that long after the round ends
             * (ACR_REPLAY_SEEK=ms into it, ACR_REPLAY_CAM=0..3 CHASE ORBIT TV FREE,
             * ACR_REPLAY_PAUSE=1); ACR_PHOTO_AT=ms (since the start) takes a photo in
             * photo mode, ACR_PHOTO_STYLE=0..2 (CRT, CRT FLAT, CLEAN). */
            static int replay_auto_done, photo_auto_done;
            const char *ra_ = SDL_getenv("ACR_REPLAY_AT");
            if (ra_ && !replay_auto_done && mode == MODE_FIGHT && round_over && result_since &&
                SDL_GetTicks() - result_since >= (Uint64)SDL_atoi(ra_) && !fcam_hides_hud() && fr_steps() > 0) {
                replay_auto_done = 1;
                REPLAY_OPEN();
                if (fr_playing() && SDL_getenv("ACR_REPLAY_SAVE")) {   /* ACR_REPLAY_SAVE=1: and saves it (the viewer's START) */
                    char m_[96];
                    replay_save(&g_live_keep, pp, ac_data, dir, 0, round_result, m_, sizeof m_);
                    fcam_note(m_);
                }
                if (fr_playing()) {
                    const char *sk_ = SDL_getenv("ACR_REPLAY_SEEK"), *cm_ = SDL_getenv("ACR_REPLAY_CAM");
                    if (sk_) fr_play_seek(fr_first() + SDL_atoi(sk_) / (battle.step_ms ? battle.step_ms : 16));
                    fcam_test_set(cm_ ? SDL_atoi(cm_) : -1, SDL_getenv("ACR_REPLAY_PAUSE") != NULL, -1);
                }
            }
            const char *pa_ = SDL_getenv("ACR_PHOTO_AT");
            if (pa_ && !photo_auto_done && mode == MODE_FIGHT && (SDL_GetTicksNS() - start_ns) / 1000000 >= (Uint64)SDL_atoi(pa_)) {
                photo_auto_done = 1;
                if (!fcam_replay_on()) g_paused = 1;
                fcam_photo_open(g_fight_eye, g_fight_look);
                fcam_test_photo(SDL_getenv("ACR_PHOTO_STYLE") ? SDL_atoi(SDL_getenv("ACR_PHOTO_STYLE")) : PHOTO_CRT);
            }
        }
        /* Spectating (docs/SPECTATING.md): in a big online match, once your own AC
         * is down and the round goes on, the replay viewer's cameras watch the
         * pilots still up. It only looks at the fight: nothing is sent, the match
         * stays in step. Testing aids: ACR_SPECTATE=1 watches from the start (your
         * AC still up, flown by nobody), ACR_SPEC_CAM=0..3, ACR_SPEC_NEXT_MS=ms
         * moves to the next pilot that often; ACR_NO_SPECTATE=1 switches it off. */
        if (mode == MODE_FIGHT && g_party && battle.count && !round_over && !fcam_photo_on() && !SDL_getenv("ACR_NO_SPECTATE")) {
            static Uint64 down_at_, next_at_;
            const int nf_ = acr_gen1_battle_fighters(&battle), me_ = net_info.local;
            const int forced_ = SDL_getenv("ACR_SPECTATE") != NULL && live_ms >= ACR_GEN1_READY_MS;
            unsigned alive_ = 0;
            for (int k = 0; k < nf_; ++k)
                if (battle.f[k].ap > 0 && !(forced_ && k == me_)) alive_ |= 1u << k;
            const int down_ = me_ < nf_ && (battle.f[me_].ap <= 0 || forced_) && alive_;
            if (!down_) {
                down_at_ = 0;
                if (fcam_spectate_on()) fcam_spectate_close();
            } else if (!fcam_spectate_on()) {
                if (!down_at_) down_at_ = SDL_GetTicks();
                else if ((forced_ || SDL_GetTicks() - down_at_ > 2500) && !g_paused) {   /* (a moment on your own wreck first) */
                    int f_ = -1;
                    for (int k = 0; k < nf_ && f_ < 0; ++k)   /* a teammate first */
                        if ((alive_ >> k & 1u) && battle.f[k].team == battle.f[me_].team) f_ = k;
                    fcam_spectate_open(f_ >= 0 ? f_ : me_, nf_, alive_);
                    g_fcam_last_ns = 0;
                    next_at_ = SDL_GetTicks();
                    if (SDL_getenv("ACR_SPEC_CAM")) fcam_test_set(SDL_atoi(SDL_getenv("ACR_SPEC_CAM")), 0, -1);
                    SDL_Log("spectate: P%d is down, watching fighter %d", me_ + 1, fcam_follow() + 1);
                }
            } else {
                fcam_spectate_alive(alive_);
                const char *nx_ = SDL_getenv("ACR_SPEC_NEXT_MS");
                if (nx_ && SDL_GetTicks() - next_at_ >= (Uint64)SDL_atoi(nx_)) {
                    SDL_Event ev_ = { 0 };
                    int td_;
                    ev_.type = SDL_EVENT_KEY_DOWN;
                    ev_.key.scancode = SDL_SCANCODE_C;
                    fcam_event(&ev_, &td_);
                    next_at_ = SDL_GetTicks();
                    SDL_Log("spectate: now watching fighter %d", fcam_follow() + 1);
                }
            }
        } else if (fcam_spectate_on()) fcam_spectate_close();   /* (the round is over: the result, as ever) */
        if (mode == MODE_FIGHT && fcam_hides_hud()) {
            const Uint64 fc_now_ = SDL_GetTicksNS();
            const float fc_dt_ = g_fcam_last_ns ? (float)(fc_now_ - g_fcam_last_ns) / 1e9f : 0.0f;
            g_fcam_last_ns = fc_now_;
            const int n_ = fcam_frame(pads, 4, fc_dt_, battle.step_ms, acr_gen1_battle_fighters(&battle));
            if (fcam_replay_on() && fr_playing()) {
                int leave_ = 0;
                if (fcam_jumped()) { fx_reset(); sfx_reset(); }
                for (int i_ = 0; i_ < n_; ++i_) {
                    if (!fr_play_advance(1)) break;
                    fx_update(fr_play_battle(), SDL_GetTicksNS());   /* (fast shots: every step, as the fight does) */
                }
                {   /* (the log: did it play out as recorded, once at each end) */
                    static int ended_;
                    if (fr_play_pos() >= fr_steps() && !ended_)
                        SDL_Log("replay: played to the end, %d checks played out differently", fr_play_mismatches());
                    ended_ = fr_play_pos() >= fr_steps();
                    /* Testing aid: ACR_REPLAY_LEAVE=1 leaves a replay file's viewer at its end (as B). */
                    leave_ = ended_ && g_replay_watching && SDL_getenv("ACR_REPLAY_LEAVE");
                    if (leave_) ended_ = 0;
                }
                memcpy(&battle, fr_play_battle(), sizeof battle);
                for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) prevs[k] = *fr_play_prev(k);
                stage_doors_follow(&battle);
                if (leave_) REPLAY_CLOSE();
            }
        } else if (mode != MODE_FIGHT && (fcam_hides_hud() || fr_playing())) {
            fcam_close_all();   /* (left the fight some other way) */
            fr_play_close();
        }
        int pw = 0, ph = 0;
        /* Two hubs, player 2 on their own screen: their solo fight is drawn there
         * (player 1's window keeps their hub's last picture meanwhile). */
        if (g_hubs2 && g_window2 && g_hub_side == 1 && !two_players && !g_net) g_frame_window = g_window2;
        if (g_window2) SDL_GL_MakeCurrent(g_frame_window, gl);   /* (a hub frame may have left player 2's current) */
        SDL_GetWindowSizeInPixels(g_frame_window, &pw, &ph);
        if (pw < 1 || ph < 1) { SDL_Delay(10); continue; }
        acr_render_begin(pw, ph, 18, 22, 28);
        refresh_model(0, dir, parts, ac_data[0].model);
        refresh_model(1, dir, parts2, ac_data[1].model);
        for (int k = 2; k < acr_gen1_battle_fighters(&battle); ++k) refresh_model(k, dir, parts_ai[k - 2], ac_data[k].model);
        const int nf = acr_gen1_battle_fighters(&battle);
        if (mode == 1 && !fcam_replay_on()) {   /* AI pilot training (not a replay's battle): is this fight recorded, and for whom (ai_pilot.h) */
            aip_frame af_;
            SDL_zero(af_);
            /* 1v1 only (owner, 2026-12-06): co-op fights (an Arena 2v2 with a
             * partner, split screen or online) are played too differently from a
             * normal 1v1 to teach the pilot, so a fight with more than two ACs is
             * never recorded. */
            if (!g_rank && !g_autopilot && !battle.mission.map && !battle.mission.own && nf == 2) {
                const int ak_ = arena_fight_kind();
                const int arena_kind_ = ak_ == 2 ? ACR_GEN1_REC_COMMUNITY : ak_ == 3 ? ACR_GEN1_REC_EX : ACR_GEN1_REC_ARENA;
                if (g_rogue_fight == 2) af_.kind = arena_kind_;                  /* the Arena (solo, split screen or online co-op) */
                else if (!g_rogue_fight && (g_split_vs || (g_net && two_players))) af_.kind = ACR_GEN1_REC_VS;   /* versus */
                else if (!g_rogue_fight && !two_players && !g_net && ac1wb_flying() >= 0)
                    af_.kind = ACR_GEN1_REC_VS;   /* AC TEST, flying as an AC1 Raven (ac1_workbench.h): recorded for it */
            }
            if (af_.kind) {
                /* fighter 0 is the save in the garage; split screen's other
                 * human (versus, or the co-op partner) is fighter 1 on the
                 * other save; online, only your own fighter */
                const int other_human_ = !g_net && two_players && (g_split_vs || g_split_coop);
                af_.seats = g_net ? 1 : other_human_ ? 2 : 1;
                af_.fighter[0] = g_net ? net_info.local : 0;
                af_.player[0] = g_save_slot;
                af_.fighter[1] = 1;
                af_.player[1] = !g_save_slot;
                for (int i_ = 0; i_ < af_.seats; ++i_) {
                    const int k_ = af_.fighter[i_];
                    const int *src_ = k_ == 0 ? parts : parts2;
                    for (int s_ = 0; s_ < SLOT_COUNT; ++s_) af_.parts[i_][s_] = (uint8_t)(src_[s_] < 0 ? 255 : src_[s_]);
                    af_.options[i_] = g_net || i_ == 0 ? g_hangar.options : g_hangar2.options;   /* (each save's own garage) */
                    af_.hangar[i_] = g_net || i_ == 0 ? &g_hangar : &g_hangar2;
                    af_.left[i_] = !g_net && g_split_left[k_ < 2 ? k_ : 0];
                }
                af_.round_over = round_over;
                af_.result = round_result;
                af_.live_ms = live_ms;
                af_.stage = g_stage_on ? g_stage_id : -1;   /* the stage this fight is on (the same one its steering uses) */
                af_.b = &battle;
            }
            ai_pilot_fight_frame(&af_);
        }
        const int split_only = mode == 1 ? split_only_view() : -1;   /* split screen: one left, the other full screen */
        /* 3-4 players on this PC (Rogue Arena co-op): a four-way split, P1 top left, P2 top right, P3 bottom left, P4 bottom right */
        const int quad_ = !fcam_hides_hud() && LOCAL_N() > 2 && split_only < 0;
        const int views = fcam_hides_hud() ? 1 : quad_ ? LOCAL_N() : split_only >= 0 ? 1 : two_players && !g_net ? 2 : 1;   /* (a replay, photo mode: one view) */
        {   /* weapon effects: once a frame, watching the fight from outside */
            static int fx_tried;
            if (!fx_tried) { fx_tried = 1; fx_load(g_import_dir); }
            for (int k = 0; k < nf; ++k) {
                fx_set_weapons(k, (const char (*)[24])ac_data[k].weapon_type, ac_data[k].weapons);
                fx_set_looks(k, ac_data[k].look, ac_data[k].weapons);
            }
            fx_set_wind_dust(g_stage_on && (g_rogue_fight == 3 || g_replay_units) && missions_dust(), g_stage.horizon);   /* mission file dust = true */
            fx_set_down_smoke(g_rogue_fight == 3 && missions_squad()
                              ? (g_party ? ((1u << missions_squad()) - 1u) << g_party_side : (1u << (1 + missions_squad())) - 2u) : 0u);   /* downed squad ACs keep smoking */
            fx_update(&battle, SDL_GetTicksNS());
        }
        {   /* fight sounds: the same, heard from your own AC (player 1 on a shared screen) */
            static int sfx_tried;
            if (!sfx_tried) { sfx_tried = 1; sfx_open(g_import_dir); menu_sound_polish(); }
            const int ear = g_net ? net_info.local : split_only >= 0 ? split_only : g_split_flip && two_players;   /* player 1's AC */
            for (int k = 0; k < nf; ++k) sfx_set_weapons(k, (const char (*)[24])ac_data[k].weapon_type, ac_data[k].weapons);
            sfx_listen sl;
            SDL_zero(sl);
            sl.view = ear;
            sl.beeps = g_warn_beeps;
            g_warn_beeps = 0;
            /* Under the loading card nothing is heard yet: the four-leg and
             * caterpillar drive drones the whole fight, and bled through it. */
            sl.round_over = round_over || ui_transition_input_blocked(SDL_GetTicks());
            /* Split screen, both still in: each player hears their own AC,
             * mono on their own side, or on their own output (the hub's
             * SOUND). */
            const int split_sound_ = two_players && !g_net && split_only < 0 && g_split_session && !quad_;   /* (four: player 1's ears) */
            sl.split = split_sound_ && g_split_out.sound_pick != SPLIT_SOUND_SHARED;
            sl.view2 = !(g_split_flip && two_players);   /* player 2's AC */
            sl.beeps2 = g_warn_beeps2;
            g_warn_beeps2 = 0;
            /* [Gen2] AC2's own sounds for AC2 ACs (sfx.c "Gen 2"): their
             * movement states from the links, and the AC2 computer's voice
             * (the pilot's head part picks it) when you fly one. */
            sl.gen2_voice = -1;
#if ACR_GEN2
            if (g_gen2_link_live && nf > 1) {
                sl.gen2[1].on = 1;
                sl.gen2[1].state = g_gen2_link.ac.state;
                sl.gen2[1].ob_charge = (int16_t)SDL_min(g_gen2_link.ac.ob_charge, 30000);
                sl.gen2[1].shield_up = g_gen2_link.ac.shield_up;
            }
            for (int k_ = 0; k_ < 2 && k_ < nf; ++k_) {   /* the pilots (B4: either player) */
                const gen2_pilot_s *gp_ = &g_g2p[k_];
                if (!gp_->live) continue;
                sl.gen2[k_].on = 1;
                sl.gen2[k_].state = gp_->link.ac.state;
                sl.gen2[k_].ob_charge = (int16_t)SDL_min(gp_->link.ac.ob_charge, 30000);
                sl.gen2[k_].shield_up = gp_->link.ac.shield_up;
            }
            /* the voice: the listening player's own AC's computer (player 1's on a shared screen) */
            if (ear >= 0 && ear < 2 && g_g2p[ear].on)
                sl.gen2_voice = g_g2p[ear].file_ok ? acr_gen2_acfile_voice(&g_g2p[ear].file) : 2;
            sl.gen2_test_mode = g_gen2_menu && !g_gen2_arena;
#endif
            sfx_p2_output(sl.split && g_split_out.sound_pick >= SPLIT_SOUND_DEVICE ? g_audio_id[g_split_out.sound_pick - SPLIT_SOUND_DEVICE] : 0);
            if (!g_paused) sfx_update(&battle, &sl, SDL_GetTicksNS());
        }
        /* Two monitors (the hub's SCREEN): player 2's view goes to their own
         * window, drawn first; then player 1's fills this one. */
        {
            const int want_ = ((views == 2 && g_split_session) || g_hubs2) && !g_net &&   /* (two hubs: kept for the session) */
                              (g_split_out.screen_pick > 0 || SDL_getenv("ACR_SPLIT_SCREEN2"));
            p2_window(!want_ ? 0 : g_split_out.screen_pick > 0 ? g_screen_id[g_split_out.screen_pick - 1] : 1, window, gl);
        }
        const int dual = views == 2 && g_window2 != NULL;
        const int ph_main = ph;
        for (int vo_ = 0; vo_ < views; ++vo_) {
        const int vi = dual ? 1 - vo_ : vo_;
        /* online: your own player, full screen; player 2 leading: player 1 still on the left */
        const int view = g_net ? net_info.local : split_only >= 0 ? split_only : vi < 2 ? vi ^ (g_split_flip && two_players) : vi;
        int pw2_ = 0, ph2_ = 0;
        if (dual && vi == 1) {
            SDL_GL_MakeCurrent(g_window2, gl);
            SDL_GetWindowSizeInPixels(g_window2, &pw2_, &ph2_);
            if (pw2_ < 1 || ph2_ < 1) { pw2_ = 640; ph2_ = 360; }
            acr_render_begin(pw2_, ph2_, 18, 22, 28);
        }
        /* one screen, stacked (split_stacked): player 1's view on top, player 2's below */
        const int stack_ = !dual && views == 2 && split_stacked(pw, ph_main);
        const int vy = quad_ ? (vi / 2) * ph_main / 2 : stack_ ? vi * ph_main / 2 : 0;
        const int ph = quad_ ? (vi / 2 + 1) * ph_main / 2 - vy : dual && vi == 1 ? ph2_ : stack_ ? (vi + 1) * ph_main / 2 - vy : ph_main;
        const int vx = quad_ ? (vi % 2) * pw / 2 : dual || stack_ ? 0 : vi * pw / views;
        const int vpw = quad_ ? (vi % 2 + 1) * pw / 2 - vx : dual ? (vi ? pw2_ : pw) : stack_ ? pw : (vi + 1) * pw / views - vx;
        /* Rogue Arena co-op: once your AC is down, your view follows your
         * partner's for the rest of the fight. */
        int cam_ = view;
        if ((g_rogue_fight == 4 || g_split_coop) && battle.count > 2 && battle.f[view].ap <= 0)   /* (a teammate still up: P2, then the rest) */
            for (int k_ = 0; k_ < LOCAL_N(); ++k_) {
                const int o_ = view < 2 && k_ < 2 ? 1 - view : k_ == view ? -1 : k_;
                if (o_ >= 0 && o_ != view && o_ < acr_gen1_battle_fighters(&battle) && battle.f[o_].ap > 0 &&
                    battle.f[o_].team == battle.f[view].team) { cam_ = o_; break; }
            }
        if ((fcam_replay_on() || fcam_spectate_on()) && fcam_follow() < acr_gen1_battle_fighters(&battle)) cam_ = fcam_follow();   /* the AC the replay (or the spectator) watches */
        const acr_gen1_ac ac = battle.f[cam_].ac;
        const acr_gen1_ac prev = prevs[cam_];
        /* The AC this view's pilot is aimed at (its target; the other AC in 1v1). */
        const int tgi = acr_gen1_battle_target(&battle, view) >= 0 ? acr_gen1_battle_target(&battle, view)
                      : view < 2 ? 1 - view : g_team1_from;   /* (players 3, 4: the first opponent) */
        const acr_gen1_ac *const T = &battle.f[tgi].ac;
        const acr_gen1_ac tprev = prevs[tgi];
        /* Interpolate the shown ACs (already between Gen 1 ticks) between
         * the last two steps. */
        const float a = fcam_replay_on() ? fcam_alpha() : (float)acr_clock_alpha(&clock) / (float)ACR_FX_ONE;
        const float px = (prev.sx + (ac.sx - prev.sx) * a) / 64.0f;
        const float py = -(prev.sy + (ac.sy - prev.sy) * a) / 64.0f;
        const float pz = (prev.sz + (ac.sz - prev.sz) * a) / 64.0f;
        int dyaw = (int)ac.syaw - (int)prev.syaw;
        if (dyaw > 2048) dyaw -= 4096;
        if (dyaw < -2048) dyaw += 4096;
        const float yaw = ((float)prev.syaw + dyaw * a) * (6.2831853f / 4096.0f);

        /* The game's camera, measured in the recomp (same rig in the first
         * mission and in VS): eye 325 behind the AC and 227 up, looking at
         * a point 81 ahead and 187 up (about 6 degrees down), view centred.
         * Single player shows 41 degrees vertically on 4:3 (H 320); VS
         * keeps the same 53 degrees across on its tall half views (H 160 on
         * 160x240). So: 41 degrees vertically, widened when needed to keep
         * at least 53 degrees across. The engine's right is (cos, 0, -sin)
         * of the facing, so x is mirrored after the usual look-at. */
        float proj[16], viewm[16];
        {
            const float aspect = (float)vpw / (float)ph, half_v = 0.375f, half_h = 0.5f;
            const float t = (half_h / aspect > half_v ? half_h / aspect : half_v) * fcam_zoom();   /* (photo mode zooms) */
            acr_mat_perspective(proj, 2.0f * atanf(t), aspect, 12.0f, 80000.0f);
        }
        float sky_eye[3] = { 0, 0, 0 };
        float cam_fwd[3] = { 0, 0, 1 };
        {
            /* L2/R2 tilt (measured): the look-at point turns on a circle of
             * 82 around a pivot 186 up the AC's axis, up to ~66 degrees; the
             * eye sits opposite, 328 out and 7.5 degrees above level when
             * level (stretching to ~365 looking down), kept 100 above the
             * floor (measured at the up limit: 93 behind, 103 up). */
            /* The camera's swing toward the target (acr_gen1_camera: VS
             * 0x8008774C), between ticks; the chase camera clamps the
             * pitch to +-800. */
            const acr_gen1_fighter *cf = &battle.f[cam_];
            const float ct = acr_gen1_tick_fraction(&ac);
            const float cam_p = cf->cam_pitch_prev + (cf->cam_pitch - cf->cam_pitch_prev) * ct,
                        cam_y = cf->cam_yaw_prev + (float)(((cf->cam_yaw - cf->cam_yaw_prev + 2048) & 4095) - 2048) * ct;
            float th_units = (float)prev.pitch + (float)(ac.pitch - prev.pitch) * a + cam_p;
            /* A mission's ending, controls let go: the camera comes level
             * (owner, 2026-12-10; ours, the eye's easing below smooths it). */
            if (g_rogue_fight == 3 && (battle.mission.end_ticks || battle.mission.result || round_over)) th_units = 0;
            if (th_units > ACR_GEN1_CAM_PITCH_MAX) th_units = ACR_GEN1_CAM_PITCH_MAX;
            if (th_units < -ACR_GEN1_CAM_PITCH_MAX) th_units = -ACR_GEN1_CAM_PITCH_MAX;
            const float th = th_units * (6.2831853f / 4096.0f);
            const float cyaw = yaw + cam_y * (6.2831853f / 4096.0f);
            const float fx = sinf(cyaw), fz = cosf(cyaw), pivot = CAM_PIVOT;
            const float lo = CAM_LOOK_AHEAD * cosf(th), lu = pivot + CAM_LOOK_AHEAD * sinf(th);
            /* 325 back and 40 up from the follow point = 328 at 7.5 degrees */
            const float base = sqrtf(CAM_DIST_HALF * CAM_DIST_HALF + 40.0f * 40.0f);
            const float phi = 0.1309f - th, down = th < 0 ? -th / 1.1519f : 0.0f;
            float eb = (base + 37.0f * down) * cosf(phi), eu = (base + 37.0f * down) * sinf(phi);
            if (pivot + eu < 100.0f && eu < 0) { const float t = (pivot - 100.0f) / -eu; eb *= sqrtf(t); eu *= t; }
            /* The game's chase camera eases toward its spot a quarter of the
             * way each Gen 1 tick (camera +0x0E = 2, from stat +0x3C; AC1Recomp
             * docs/mapping/stat-block.md), so it trails a fast AC and swings
             * round on turns. Kept per second at any frame rate; snaps on a
             * jump (reset, respawn). */
            static float cam_eye[ACR_GEN1_MAX_FIGHTERS][3], cam_look[ACR_GEN1_MAX_FIGHTERS][3];   /* by view: online, your own fighter (up to 16) */
            static int cam_ok[ACR_GEN1_MAX_FIGHTERS];
            static Uint64 cam_ns[ACR_GEN1_MAX_FIGHTERS];
            float eye[3] = { px - fx * eb, py + pivot + eu, pz - fz * eb };
            float look[3] = { px + fx * lo, py + lu, pz + fz * lo };
            if (g_stage_on) {   /* walls and ceilings: the spot stays on the AC's side */
                const float follow[3] = { px, py + pivot, pz };
                cam_clip(&g_stage.collision, follow, eye);
            }
            {
                const Uint64 now_ns = SDL_GetTicksNS();
                const float dt = cam_ok[view] ? (float)(now_ns - cam_ns[view]) / 1e9f : 0.0f;
                cam_ns[view] = now_ns;
                const float ex = eye[0] - cam_eye[view][0], ey = eye[1] - cam_eye[view][1], ez = eye[2] - cam_eye[view][2];
                if (!cam_ok[view] || ex * ex + ey * ey + ez * ez > 2000.0f * 2000.0f || dt > 0.5f) {
                    for (int c = 0; c < 3; ++c) { cam_eye[view][c] = eye[c]; cam_look[view][c] = look[c]; }
                    cam_ok[view] = 1;
                } else {
                    /* The eye moves a quarter of the way a tick (camera
                     * +0x0E = 2) and the look-at point half (VS 0x80087B90). */
                    const float k = 1.0f - expf(-CAM_EYE_RATE * dt), kl = 1.0f - expf(-CAM_LOOK_RATE * dt);
                    cam_eye[view][0] += ex * k; cam_eye[view][1] += ey * k; cam_eye[view][2] += ez * k;
                    for (int c = 0; c < 3; ++c) cam_look[view][c] += (look[c] - cam_look[view][c]) * kl;
                }
                if (g_stage_on) {
                    const acr_gen1_stage *cs = &g_stage.collision;
                    const float follow[3] = { px, py + pivot, pz };
                    /* The eased eye can cut a corner through a roof or wall
                     * (it trails the clipped spot): pulled in toward the AC
                     * again, then its box (60 every way) pushed out
                     * (0x80088070). */
                    {
                        const int32_t a[3] = { (int32_t)follow[0], (int32_t)-follow[1], (int32_t)follow[2] },
                                      b[3] = { (int32_t)cam_eye[view][0], (int32_t)-cam_eye[view][1],
                                               (int32_t)cam_eye[view][2] };
                        int32_t t;
                        if (acr_gen1_stage_segment(cs, a, b, &t)) {
                            const float f = (float)(t > 40 ? t - 40 : 0) / 1024.0f;
                            for (int c = 0; c < 3; ++c)
                                cam_eye[view][c] = follow[c] + (cam_eye[view][c] - follow[c]) * f;
                        }
                    }
                    cam_push_out(cs, cam_eye[view], 60, 60);
                    /* Between the floor and the ceiling over the eye (the
                     * fight's y is down). Both are looked for from the AC's
                     * height, not the eye's: from the eye, a roof less than
                     * 400 over it was taken for the floor and the camera was
                     * lifted through it. */
                    const int32_t ex = (int32_t)cam_eye[view][0], ez = (int32_t)cam_eye[view][2],
                                  fol = (int32_t)-follow[1];
                    int32_t fy, cy;
                    const int has_floor = acr_gen1_stage_floor(cs, ex, ez, fol, &fy);
                    const int has_ceil = acr_gen1_stage_ceiling(cs, ex, ez, fol, &cy);
                    if (has_floor && cam_eye[view][1] < (float)-fy + 100.0f)
                        cam_eye[view][1] = (float)-fy + 100.0f;
                    if (has_ceil && cam_eye[view][1] > (float)-cy - 60.0f &&
                        (!has_floor || cy + 60 < fy - 100))
                        cam_eye[view][1] = (float)-cy - 60.0f;
                } else if (cam_eye[view][1] < 100.0f) cam_eye[view][1] = 100.0f;
                for (int c = 0; c < 3; ++c) { eye[c] = cam_eye[view][c]; look[c] = cam_look[view][c]; sky_eye[c] = eye[c]; }
                /* Testing aid: ACR_CAM_AT="x,y,z" holds the eye still there (engine
                 * world, y up) and turns it to the AC, to watch what it leaves behind. */
                const char *ca_ = SDL_getenv("ACR_CAM_AT");
                if (ca_) {
                    SDL_sscanf(ca_, "%f,%f,%f", &eye[0], &eye[1], &eye[2]);
                    look[0] = px; look[1] = py + pivot; look[2] = pz;
                    /* testing: ACR_CAM_LOOK="x,y,z" looks there instead of at
                     * the player; ACR_CAM_STEP="dx,dy,dz" moves the eye (and the
                     * look point) that far every frame drawn, the same path in
                     * every run, for filming flicker in motion. */
                    const char *cl_ = SDL_getenv("ACR_CAM_LOOK"), *cs_ = SDL_getenv("ACR_CAM_STEP");
                    if (cl_) SDL_sscanf(cl_, "%f,%f,%f", &look[0], &look[1], &look[2]);
                    if (cs_) {
                        static int cam_frames_;
                        float d_[3] = { 0, 0, 0 };
                        SDL_sscanf(cs_, "%f,%f,%f", &d_[0], &d_[1], &d_[2]);
                        if (view == 0) ++cam_frames_;
                        for (int c = 0; c < 3; ++c) { eye[c] += d_[c] * (float)cam_frames_; look[c] += d_[c] * (float)cam_frames_; }
                    }
                    for (int c = 0; c < 3; ++c) sky_eye[c] = eye[c];
                }
                const char *co_ = SDL_getenv("ACR_CAM_OFF");   /* testing: a camera "dx,dy,dz" from the player, looking at it */
                if (co_) {
                    float o_[3] = { 0, 0, 0 };
                    SDL_sscanf(co_, "%f,%f,%f", &o_[0], &o_[1], &o_[2]);
                    eye[0] = px + o_[0]; eye[1] = py + o_[1]; eye[2] = pz + o_[2];
                    look[0] = px; look[1] = py + pivot; look[2] = pz;
                    for (int c = 0; c < 3; ++c) sky_eye[c] = eye[c];
                }
                /* Testing aid: ACR_CAM_UP=<units> lifts what the camera looks at, to see the sky (skylife.h). */
                { const char *cu_ = SDL_getenv("ACR_CAM_UP"); if (cu_) look[1] += (float)SDL_atof(cu_); }
                /* The pre-fight intro (fight_intro.h): its shots until READY;
                 * then READY eases from where it stood (or was skipped) into
                 * the fight camera just worked out. */
                {
                    const int iv_ = view & 1;
                    const float lt_ = (float)live_ms + (!g_paused ? a * (float)battle.step_ms : 0.0f);
                    if (!round_over && live_ms < 0 && g_mintro.on) {
                        /* A mission file's squad intro (mission_intro.h). */
                        mission_intro_scene ms_;
                        SDL_zero(ms_);
                        ms_.squad = g_mintro.squad;
                        for (int k = 0; k < g_mintro.squad; ++k) {
                            const acr_gen1_ac *q_ = &battle.f[1 + k].ac, *qp_ = &prevs[1 + k];
                            ms_.ac[k][0] = (qp_->sx + (q_->sx - qp_->sx) * a) / 64.0f;
                            ms_.ac[k][1] = -(qp_->sy + (q_->sy - qp_->sy) * a) / 64.0f;
                            ms_.ac[k][2] = (qp_->sz + (q_->sz - qp_->sz) * a) / 64.0f;
                            ms_.stop[0] += (float)g_mintro.stop[k].x / (float)g_mintro.squad;
                            ms_.stop[1] += (float)-g_mintro.stop[k].y / (float)g_mintro.squad;
                            ms_.stop[2] += (float)g_mintro.stop[k].z / (float)g_mintro.squad;
                        }
                        ms_.yaw = (float)g_mintro.run * (6.2831853f / 4096.0f);
                        ms_.own[0] = px; ms_.own[1] = py; ms_.own[2] = pz;
                        ms_.own_ground[0] = (float)g_mintro.own.x; ms_.own_ground[1] = (float)-g_mintro.own.y;
                        ms_.own_ground[2] = (float)g_mintro.own.z;
                        ms_.own_yaw = (float)g_mintro.own.facing * (6.2831853f / 4096.0f);
                        for (int c = 0; c < 3; ++c) { ms_.fight_eye[c] = eye[c]; ms_.fight_look[c] = look[c]; }
                        mission_intro_camera(&ms_, lt_ + (float)MISSION_INTRO_MS, eye, look);
                        if (g_stage_on) {
                            int32_t fy_;
                            if (acr_gen1_stage_floor(&g_stage.collision, (int32_t)eye[0], (int32_t)eye[2], (int32_t)-eye[1] + 2000, &fy_) &&
                                eye[1] < (float)-fy_ + 60.0f)
                                eye[1] = (float)-fy_ + 60.0f;   /* above the dunes */
                            /* Never inside the map 15 tank or behind it (owner, 2026-12-08: "intro
                             * clips through the tank a bit"): the eye is pulled in toward what it
                             * looks at, to the first face between, then its box pushed out. */
                            cam_clip(&g_stage.collision, look, eye);
                        }
                        for (int c = 0; c < 3; ++c) { g_intro_eye[iv_][c] = eye[c]; g_intro_look[iv_][c] = look[c]; sky_eye[c] = eye[c]; }
                        g_intro_had[iv_] = 1;
                    } else if (!round_over && live_ms < 0 && g_bintro.on) {
                        /* A mission file's battle intro (mission_intro.h). */
                        battle_intro_scene bs_;
                        SDL_zero(bs_);
                        for (int c = 0; c < 3; ++c) { bs_.foe[c] = g_bintro.foe[c]; bs_.own_side[c] = g_bintro.side[c]; }
                        if (!g_bintro.counted) {   /* the first frames, under the black */
                            bs_.own_side[0] = (float)g_bintro.own.x; bs_.own_side[1] = (float)-g_bintro.own.y; bs_.own_side[2] = (float)g_bintro.own.z;
                            for (int c = 0; c < 3; ++c) bs_.foe[c] = bs_.own_side[c];
                        }
                        {   /* where each force is now (units only; the player is out of sight) */
                            float fs_[3] = { 0, 0, 0 }, os_[3] = { 0, 0, 0 };
                            int fn_ = 0, on_ = 0;
                            for (int u_ = 0; u_ < battle.units; ++u_) {
                                const acr_gen1_unit *q_ = &battle.unit[u_];
                                if (!q_->active || q_->down || q_->ap <= 0) continue;
                                const float w_[3] = { q_->x / 64.0f, -q_->y / 64.0f, q_->z / 64.0f };
                                float *to_ = q_->team == 0 ? os_ : fs_;
                                for (int c = 0; c < 3; ++c) to_[c] += w_[c];
                                if (q_->team == 0) ++on_; else ++fn_;
                            }
                            for (int c = 0; c < 3; ++c) {
                                bs_.foe_now[c] = fn_ ? fs_[c] / (float)fn_ : bs_.foe[c];
                                bs_.own_now[c] = on_ ? os_[c] / (float)on_ : bs_.own_side[c];
                            }
                        }
                        bs_.own[0] = px; bs_.own[1] = py; bs_.own[2] = pz;
                        bs_.own_yaw = (float)g_bintro.own.facing * (6.2831853f / 4096.0f);
                        for (int c = 0; c < 3; ++c) { bs_.fight_eye[c] = eye[c]; bs_.fight_look[c] = look[c]; }
                        intro_style_scene is_;
                        SDL_zero(is_);
                        is_.b = bs_;
                        is_.start[0] = (float)g_bintro.own.x; is_.start[1] = (float)-g_bintro.own.y; is_.start[2] = (float)g_bintro.own.z;
                        is_.run_from[0] = (float)g_bintro.run_from.x; is_.run_from[1] = (float)-g_bintro.run_from.y;
                        is_.run_from[2] = (float)g_bintro.run_from.z;
                        is_.run_at = g_bintro.run_at;
                        if (!g_bintro.ran) for (int c = 0; c < 3; ++c) is_.b.own[c] = is_.run_from[c];   /* where your run will begin */
                        if (g_bintro.rival >= 0 && g_bintro.rival < battle.units) {
                            const acr_gen1_unit *q_ = &battle.unit[g_bintro.rival];
                            is_.have_rival = 1;
                            for (int c = 0; c < 3; ++c) is_.rival[c] = g_bintro.rival_at[c];
                            is_.rival_now[0] = q_->x / 64.0f; is_.rival_now[1] = -q_->y / 64.0f; is_.rival_now[2] = q_->z / 64.0f;
                        }
                        if (g_bintro.style == ACR_GEN1_INTRO_RECON && g_bintro.counted && !g_bintro.recon_picked) {
                            /* the feed's camera: the first turn round the enemy with a clear view down
                             * to it (a fortress wall or a roof would fill the picture) */
                            g_bintro.recon_picked = 1;
                            for (int k_ = 0; k_ < 8; ++k_) {
                                is_.recon_turn = (float)k_ * 0.785398f;
                                float e2_[3], l2_[3];
                                int clear_ = 1;
                                for (int m_ = 0; m_ < 3 && clear_ && g_stage_on; ++m_) {
                                    intro_style_camera(g_bintro.style, &is_, RECON_INTRO_FEED_MS * (float)m_ / 2.5f, e2_, l2_);
                                    const int32_t a_[3] = { (int32_t)l2_[0], (int32_t)-l2_[1] - 200, (int32_t)l2_[2] };
                                    const int32_t b_[3] = { (int32_t)e2_[0], (int32_t)-e2_[1], (int32_t)e2_[2] };
                                    int32_t t_;
                                    if (acr_gen1_stage_segment(&g_stage.collision, a_, b_, &t_)) clear_ = 0;
                                }
                                if (clear_) { g_bintro.recon_turn = is_.recon_turn; break; }
                            }
                        }
                        is_.recon_turn = g_bintro.recon_turn;
                        intro_style_camera(g_bintro.style, &is_, lt_ + (float)g_bintro.total, eye, look);
                        if (g_stage_on) {
                            int32_t fy_;
                            if (acr_gen1_stage_floor(&g_stage.collision, (int32_t)eye[0], (int32_t)eye[2], (int32_t)-eye[1] + 2000, &fy_) &&
                                eye[1] < (float)-fy_ + 60.0f)
                                eye[1] = (float)-fy_ + 60.0f;   /* above the dunes */
                            cam_clip(&g_stage.collision, look, eye);
                        }
                        for (int c = 0; c < 3; ++c) { g_intro_eye[iv_][c] = eye[c]; g_intro_look[iv_][c] = look[c]; sky_eye[c] = eye[c]; }
                        g_intro_had[iv_] = 1;
                    } else if (!round_over && live_ms < 0) {
                        fight_intro_scene sc_;
                        sc_.own[0] = px; sc_.own[1] = py; sc_.own[2] = pz;
                        sc_.own_yaw = yaw;
                        sc_.foe[0] = (tprev.sx + (T->sx - tprev.sx) * a) / 64.0f;
                        sc_.foe[1] = -(tprev.sy + (T->sy - tprev.sy) * a) / 64.0f;
                        sc_.foe[2] = (tprev.sz + (T->sz - tprev.sz) * a) / 64.0f;
                        sc_.foe_yaw = (float)T->syaw * (6.2831853f / 4096.0f);
                        sc_.own_r = sc_.foe_r = 0;
                        for (int c = 0; c < 3; ++c) sc_.own_team[c] = sc_.own[c];
                        if (acr_gen1_battle_fighters(&battle) > 2 && g_rogue_fight != 3) {   /* team shots */
                            intro_teams it_;
                            intro_team_find(&battle, view, &it_);
                            for (int c = 0; c < 3; ++c) { sc_.own_team[c] = it_.own[c]; sc_.foe[c] = it_.foe[c]; }
                            sc_.own_r = it_.own_r; sc_.foe_r = it_.foe_r;
                            if (it_.foe_r > 0) sc_.foe_yaw = it_.foe_yaw;
                            if (it_.foe_r <= 0)   /* one AC facing: the nearest one itself */
                                for (int k = 0; k < acr_gen1_battle_fighters(&battle); ++k)
                                    if (acr_gen1_battle_team(&battle, k) == it_.foe_team) {
                                        sc_.foe_yaw = (float)battle.f[k].ac.syaw * (6.2831853f / 4096.0f);
                                        break;
                                    }
                        }
                        /* Where the shots stand: picked once an intro, where the stage leaves
                         * them a clear view (walls, pillars, ceilings). */
                        static struct { int ok; float fly_side, fly_r, fly_h, wide_ang, wide_h; } pick_[2];
                        if (!g_intro_had[iv_]) pick_[iv_].ok = 0;
                        if (!pick_[iv_].ok) {
                            pick_[iv_].ok = 1;
                            pick_[iv_].fly_side = 1; pick_[iv_].fly_r = 1; pick_[iv_].fly_h = 1;
                            pick_[iv_].wide_ang = 0; pick_[iv_].wide_h = 1;
                            if (g_stage_on) {
                                /* Scored by what each sample along the shot sees: the AC(s) it
                                 * should show (chest high) and the point it looks at, with
                                 * nothing of the stage in between, and its path open. Under a
                                 * deck or roof (Ocean Platform) the lower heights win. */
                                const acr_gen1_stage *cs_ = &g_stage.collision;
                                const float oc_[3] = { sc_.own[0], sc_.own[1] + 150.0f, sc_.own[2] },
                                            fc_[3] = { sc_.foe[0], sc_.foe[1] + 150.0f, sc_.foe[2] };
                                static const float hs_[4] = { 1.0f, 0.5f, 0.22f, 3.0f }, rs_[3] = { 1.0f, 0.6f, 0.3f };
                                const int open_ = !intro_covered(cs_, oc_);   /* the ACs stand under open sky */
                                int best_ = -1000;
                                for (int hi_ = 0; hi_ < 4; ++hi_)
                                    for (int ri_ = 0; ri_ < 3; ++ri_)
                                        for (int ai_ = 0; ai_ < 2; ++ai_) {
                                            sc_.fly_side = ai_ ? -1.0f : 1.0f; sc_.fly_r = rs_[ri_]; sc_.fly_h = hs_[hi_];
                                            sc_.wide_ang = 0; sc_.wide_h = 1;
                                            int score_ = 0;
                                            float was_[3] = { 0, 0, 0 };
                                            for (int ki_ = 0; ki_ < 6; ++ki_) {
                                                float e_[3], l_[3], f_[3];
                                                fight_intro_camera(&sc_, (float)ki_ * 990.0f, e_, l_, f_);
                                                score_ += (intro_clear(cs_, e_, l_) >= 1024) + 2 * (intro_clear(cs_, e_, oc_) >= 1024) +
                                                          2 * (intro_clear(cs_, e_, fc_) >= 1024);
                                                if (ki_ && intro_clear(cs_, was_, e_) < 1024) score_ -= 3;
                                                if (open_ && intro_covered(cs_, e_)) score_ -= 6;   /* under a deck the ACs aren't under */
                                                for (int c = 0; c < 3; ++c) was_[c] = e_[c];
                                            }
                                            if (score_ > best_) {
                                                best_ = score_;
                                                pick_[iv_].fly_side = sc_.fly_side; pick_[iv_].fly_r = sc_.fly_r; pick_[iv_].fly_h = sc_.fly_h;
                                            }
                                        }
                                static const float wa_[7] = { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.5f, -1.5f };
                                best_ = -1000;
                                sc_.fly_side = pick_[iv_].fly_side; sc_.fly_r = pick_[iv_].fly_r; sc_.fly_h = pick_[iv_].fly_h;
                                for (int hi_ = 0; hi_ < 3; ++hi_)
                                    for (int wi_ = 0; wi_ < 7; ++wi_) {
                                        sc_.wide_ang = wa_[wi_]; sc_.wide_h = hs_[hi_];
                                        int score_ = 0;
                                        for (int ki_ = 0; ki_ < 3; ++ki_) {
                                            float e_[3], l_[3], f_[3];
                                            fight_intro_camera(&sc_, FIGHT_INTRO_SHOT_WIDE + (float)ki_ * 990.0f, e_, l_, f_);
                                            score_ += 2 * (intro_clear(cs_, e_, oc_) >= 1024) + (intro_clear(cs_, e_, l_) >= 1024);
                                            if (open_ && intro_covered(cs_, e_)) score_ -= 6;
                                        }
                                        if (score_ > best_) { best_ = score_; pick_[iv_].wide_ang = sc_.wide_ang; pick_[iv_].wide_h = sc_.wide_h; }
                                    }
                            }
                        }
                        sc_.fly_side = pick_[iv_].fly_side; sc_.fly_r = pick_[iv_].fly_r; sc_.fly_h = pick_[iv_].fly_h;
                        sc_.wide_ang = pick_[iv_].wide_ang; sc_.wide_h = pick_[iv_].wide_h;
                        float fol_[3];
                        fight_intro_camera(&sc_, lt_ + (float)ACR_GEN1_INTRO_MS, eye, look, fol_);
                        if (g_stage_on) {
                            const acr_gen1_stage *cs_ = &g_stage.collision;
                            /* Pulled in toward what it shows if the stage is in the way, but
                             * not from open sky down under a deck (Ocean Platform's rig): up
                             * there a deck between is only something in the picture. */
                            if (intro_covered(cs_, eye) || intro_covered(cs_, fol_)) cam_clip(cs_, fol_, eye);
                            cam_push_out(cs_, eye, 60, 60);
                            int32_t fy_, cy_;
                            if (intro_covered(cs_, fol_) &&   /* (a roof over what it shows, not a deck it looks over) */
                                acr_gen1_stage_ceiling(cs_, (int32_t)eye[0], (int32_t)eye[2], (int32_t)-fol_[1], &cy_) &&
                                eye[1] > (float)-cy_ - 120.0f)
                                eye[1] = (float)-cy_ - 120.0f;   /* under a roof */
                            if (acr_gen1_stage_floor(cs_, (int32_t)eye[0], (int32_t)eye[2], (int32_t)-fol_[1], &fy_) &&
                                eye[1] < (float)-fy_ + 40.0f)
                                eye[1] = (float)-fy_ + 40.0f;
                        } else if (eye[1] < 40.0f) eye[1] = 40.0f;
                        for (int c = 0; c < 3; ++c) { g_intro_eye[iv_][c] = eye[c]; g_intro_look[iv_][c] = look[c]; sky_eye[c] = eye[c]; }
                        g_intro_had[iv_] = 1;
                    } else if (g_intro_had[iv_] && !round_over && live_ms < ACR_GEN1_READY_MS) {
                        const float to_e_[3] = { eye[0], eye[1], eye[2] }, to_l_[3] = { look[0], look[1], look[2] };
                        const float c_[3] = { px, py, pz };
                        fight_intro_blend(c_, g_intro_eye[iv_], g_intro_look[iv_], to_e_, to_l_, lt_ / (float)ACR_GEN1_READY_MS, eye, look);
                        for (int c = 0; c < 3; ++c) sky_eye[c] = eye[c];
                    } else g_intro_had[iv_] = 0;
                }
                /* The title's films (title.h): their set shots in place of the
                 * fight camera, kept clear of the stage as the intro's are. */
                if (g_rogue_fight == 6 && acr_gen1_battle_fighters(&battle) >= 2) {
                    static Uint64 film_last_ns;
                    const Uint64 fnow_ = SDL_GetTicksNS();
                    const float fdt_ = film_last_ns ? (float)(fnow_ - film_last_ns) / 1e6f : 0.0f;
                    film_last_ns = fnow_;
                    const float ft_ = g_title_film_ms ? (float)(SDL_GetTicks() - g_title_film_ms) : 0.0f;
                    title_cine_scene ts_;
                    for (int k = 0; k < 2; ++k) {
                        const acr_gen1_ac *q_ = &battle.f[k].ac, *qp_ = &prevs[k];
                        float *o_ = k ? ts_.b : ts_.a;
                        o_[0] = (qp_->sx + (q_->sx - qp_->sx) * a) / 64.0f;
                        o_[1] = -(qp_->sy + (q_->sy - qp_->sy) * a) / 64.0f;
                        o_[2] = (qp_->sz + (q_->sz - qp_->sz) * a) / 64.0f;
                    }
                    ts_.a_yaw = (float)battle.f[0].ac.syaw * (6.2831853f / 4096.0f);
                    ts_.b_yaw = (float)battle.f[1].ac.syaw * (6.2831853f / 4096.0f);
                    {   /* each new shot: the side of the two ACs where the stage leaves the clearer view */
                        static int side_shot = -1, side_movie = -1;
                        static float side_pick = 1.0f;
                        const int si_ = title_cine_shot(ft_, g_title_movie);
                        if (si_ != side_shot || side_movie != g_title_movie) {
                            side_shot = si_; side_movie = g_title_movie;
                            int best_ = -1;
                            for (int sd_ = 0; sd_ < 2; ++sd_) {
                                ts_.side = sd_ ? -1.0f : 1.0f;
                                float re_[3], rl_[3], rs_[3];
                                int free_ = 1024;
                                for (int pt_ = 0; pt_ < 3 && g_stage_on; ++pt_) {   /* the start, the middle and the end of the shot */
                                    if (!title_cine_raw(&ts_, ft_ + (float)pt_ * 2000.0f, g_title_movie, re_, rl_, rs_)) continue;
                                    const int32_t sa_[3] = { (int32_t)rs_[0], (int32_t)-rs_[1], (int32_t)rs_[2] },
                                                  sb_[3] = { (int32_t)re_[0], (int32_t)-re_[1], (int32_t)re_[2] };
                                    int32_t hit_;
                                    if (acr_gen1_stage_segment(&g_stage.collision, sa_, sb_, &hit_) && hit_ < free_) free_ = hit_;
                                    if (intro_covered(&g_stage.collision, re_) && !intro_covered(&g_stage.collision, rs_)) free_ -= 200;
                                }
                                if (free_ > best_) { best_ = free_; side_pick = ts_.side; }
                            }
                        }
                        ts_.side = side_pick;
                    }
                    float fe_[3], fl_[3], fs_[3];
                    if (title_cine_camera(&ts_, ft_, g_title_movie, fdt_ > 100.0f ? 0.0f : fdt_, fe_, fl_, fs_)) {
                        for (int c = 0; c < 3; ++c) { eye[c] = fe_[c]; look[c] = fl_[c]; }
                        if (g_stage_on) {
                            const acr_gen1_stage *cs_ = &g_stage.collision;
                            cam_clip(cs_, fs_, eye);   /* walls and pillars between: pulled in toward the AC it shows */
                            cam_push_out(cs_, eye, 60, 60);
                            int32_t fy_;
                            if (acr_gen1_stage_floor(cs_, (int32_t)eye[0], (int32_t)eye[2], (int32_t)-fs_[1], &fy_) &&
                                eye[1] < (float)-fy_ + 40.0f)
                                eye[1] = (float)-fy_ + 40.0f;
                        } else if (eye[1] < 40.0f) eye[1] = 40.0f;
                        for (int c = 0; c < 3; ++c) sky_eye[c] = eye[c];
                    }
                }
            }
            /* The end of the fight (end_cam.h): the last kill, then this view's own
             * result - the winner from the front and low, the camera lifting away
             * from the loser. Only the picture (online too). A mission: no kill shot
             * (its ending is short and the last target may be anything). */
            if (round_over && g_endcam_t0 && end_cam_on(g_settings.visuals) && !fcam_hides_hud() &&
                g_rogue_fight != 6 && !g_rank) {
                const float t_ms_ = (float)(SDL_GetTicks() - g_endcam_t0);
                const int team_ = acr_gen1_battle_team(&battle, view);
                const int won_ = g_rogue_fight == 3 && !g_party && battle.mission.result
                               ? battle.mission.result == ACR_GEN1_MISSION_DONE : round_result == 1 + team_;
                /* the AC that went down on the other side: this view's target first */
                int down_ = -1;
                if (won_ && g_endcam_ko && g_rogue_fight != 3 && t_ms_ < (float)ECAM_KILL_MS) {
                    if (tgi < acr_gen1_battle_fighters(&battle) && battle.f[tgi].ap <= 0 &&
                        acr_gen1_battle_team(&battle, tgi) != team_) down_ = tgi;
                    for (int k_ = 0; down_ < 0 && k_ < acr_gen1_battle_fighters(&battle); ++k_)
                        if (battle.f[k_].ap <= 0 && acr_gen1_battle_team(&battle, k_) != team_) down_ = k_;
                }
                const float own_[3] = { px, py, pz };
                float sub_[3] = { px, py, pz }, syaw_ = yaw;
                if (down_ >= 0) {
                    const acr_gen1_ac *q_ = &battle.f[down_].ac, *qp_ = &prevs[down_];
                    sub_[0] = (qp_->sx + (q_->sx - qp_->sx) * a) / 64.0f;
                    sub_[1] = -(qp_->sy + (q_->sy - qp_->sy) * a) / 64.0f;
                    sub_[2] = (qp_->sz + (q_->sz - qp_->sz) * a) / 64.0f;
                    syaw_ = (float)q_->syaw * (6.2831853f / 4096.0f);
                }
                /* the winner's shot starts its own clock after the kill's */
                const int shot_ = down_ >= 0 ? ECAM_KILL : won_ ? ECAM_WIN : ECAM_LOSE;
                const float t_s_ = (shot_ == ECAM_WIN && g_endcam_ko && g_rogue_fight != 3 ? t_ms_ - (float)ECAM_KILL_MS : t_ms_) / 1000.0f;
                float ee_[3], el_[3], ef_[3];
                end_cam_shot(shot_, t_s_ < 0.0f ? 0.0f : t_s_, sub_, syaw_, own_, ee_, el_, ef_);
                if (g_stage_on) {
                    const acr_gen1_stage *cs_ = &g_stage.collision;
                    cam_clip(cs_, ef_, ee_);   /* walls and pillars between: pulled in toward the AC it shows */
                    cam_push_out(cs_, ee_, 60, 60);
                    int32_t fy_;
                    if (acr_gen1_stage_floor(cs_, (int32_t)ee_[0], (int32_t)ee_[2], (int32_t)-ef_[1], &fy_) &&
                        ee_[1] < (float)-fy_ + 40.0f)
                        ee_[1] = (float)-fy_ + 40.0f;
                } else if (ee_[1] < 40.0f) ee_[1] = 40.0f;
                const float k_ = end_cam_blend(t_ms_);   /* out of the fight camera */
                for (int c = 0; c < 3; ++c) {
                    eye[c] += (ee_[c] - eye[c]) * k_; look[c] += (el_[c] - look[c]) * k_;
                    sky_eye[c] = eye[c];
                }
            }
            /* The replay's and photo mode's cameras (fight_cam.h): kept out of walls
             * and floors except the free camera, which goes where it is flown. */
            if (fcam_hides_hud()) {
                const float acp_[3] = { px, py, pz };
                if (fcam_camera(acp_, yaw, eye, look)) {
                    if (g_stage_on && !fcam_free_flight()) {
                        const float fol_[3] = { px, py + CAM_PIVOT, pz };
                        cam_clip(&g_stage.collision, fol_, eye);
                        cam_push_out(&g_stage.collision, eye, 60, 60);
                        int32_t fy_;
                        if (acr_gen1_stage_floor(&g_stage.collision, (int32_t)eye[0], (int32_t)eye[2], (int32_t)-eye[1] + 2000, &fy_) &&
                            eye[1] < (float)-fy_ + 60.0f)
                            eye[1] = (float)-fy_ + 60.0f;
                    } else if (!g_stage_on && !fcam_free_flight() && eye[1] < 40.0f) eye[1] = 40.0f;
                    for (int c = 0; c < 3; ++c) sky_eye[c] = eye[c];
                }
            }
            if (vo_ == 0) for (int c = 0; c < 3; ++c) { g_fight_eye[c] = eye[c]; g_fight_look[c] = look[c]; }
            const float fwd[3] = { look[0] - eye[0], look[1] - eye[1], look[2] - eye[2] };
            const float up[3] = { 0, 1, 0 };
            acr_mat_look(viewm, eye, fwd, up);
            for (int c = 0; c < 3; ++c) cam_fwd[c] = fwd[c];
            for (int k = 0; k < 4; ++k) viewm[4 * k] = -viewm[4 * k];
        }
        acr_fog fog = { 30000.0f, 60000.0f, 18, 22, 28 };
        if (g_stage_on) demo_stage_fog(&g_stage, &fog);   /* our backdrop's horizon haze */
        if (g_stage_on && (g_rogue_fight == 3 || g_replay_units)) missions_fog(&fog.start, &fog.end);   /* our mission file's own (fog = [..]) */
        if (g_rogue_fight == 1 && g_rogue_cond == ACR_GEN1_COND_FOG) {   /* Rogue Arena's DENSE FOG: grey, close */
            fog.start = 2500.0f; fog.end = 12000.0f;
            fog.r = (uint8_t)((fog.r + 120) / 2); fog.g = (uint8_t)((fog.g + 124) / 2); fog.b = (uint8_t)((fog.b + 128) / 2);
        }
        acr_render_view3d_scaled(vx, vy, vpw, ph, proj, viewm, &fog);   /* 3D RESOLUTION applies */

        /* the arena (its sky first, around the eye), or the open floor's grid and walls */
        if (g_stage_on) demo_stage_draw_sky(&g_stage, sky_eye, (float)SDL_GetTicks() / 1000.0f);
        if (g_stage_on && g_settings.visuals) skylife_draw(&g_stage, sky_eye, cam_fwd, g_paused);   /* GRAPHICS > VISUALS: birds, stars, a far battle (skylife.h) */
        if (g_stage_on) demo_stage_draw(&g_stage, 0);
        if (ACR_GEN2 && g_stage_on) gen2_mission_draw(&battle, &g_light);   /* [Gen2] AC2 MISSIONS' enemies */
        if (g_stage_on && g_rogue_fight == 3 && g_mission_units.objects && battle.units)   /* a mission's borrowed units */
            demo_units_draw(&g_mission_units, &battle, (float)SDL_GetTicksNS() / (float)ACR_GEN1_TICK_NS, &g_light);
        if (g_stage_on && acr_gen1_mission_map_ok(g_stage_id) && (!g_rogue_fight || (g_rogue_fight == 3 && missions_solo()) || g_replay_units)) {   /* menu fights: no mission units, but MoA missions have theirs */
            if (g_units.map != g_stage_id) {
                demo_units_free(&g_units);
                demo_units_load(g_import_dir, g_stage_id, &g_units);
                ui_transition_busy(SDL_GetTicks());
            }
            demo_units_draw(&g_units, battle.units ? &battle : NULL, (float)SDL_GetTicksNS() / (float)ACR_GEN1_TICK_NS, &g_light);
            if (battle.units) demo_units_draw_added(&battle, (float)SDL_GetTicksNS() / (float)ACR_GEN1_TICK_NS, &g_light);
            {   /* a mission's "fall" (m4's meteorite coming down): its extra model on its line */
                float fp_[3], fd_[3];
                int slot_;
                if (acr_gen1_mspec_fall(&battle, a, fp_, &slot_, fd_)) {
                    const float ep_[3] = { (float)ACR_GX(fp_[0]), -fp_[1], fp_[2] },
                                ed_[3] = { (float)ACR_GX(fd_[0]), -fd_[1], fd_[2] };
                    demo_units_draw_extra(&g_units, slot_, ep_, ed_, (float)SDL_GetTicks() / 400.0f);
                }
            }
        }
        if (g_stage_on) draw_pickups(&battle);
        if (g_stage_on) draw_keys(&battle);
        for (int g = -ARENA; g <= ARENA && !g_stage_on; g += 2000) {
            line3(v3((float)g, 0, (float)-ARENA), v3((float)g, 0, (float)ARENA), 52, 70, 76);
            line3(v3((float)-ARENA, 0, (float)g), v3((float)ARENA, 0, (float)g), 52, 70, 76);
        }
        for (int w = 0; w < 4 && !g_stage_on; ++w) {
            const float s0 = (w & 1) ? ARENA : -ARENA;
            for (int h = 0; h <= 3000; h += 1000) {
                if (w < 2) line3(v3(s0, (float)h, -ARENA), v3(s0, (float)h, ARENA), 120, 150, 160);
                else line3(v3(-ARENA, (float)h, s0), v3(ARENA, (float)h, s0), 120, 150, 160);
            }
        }
        /* pillars for a sense of speed, then the ACs and shots */
        for (int i = -2; i <= 2 && !g_stage_on; ++i)
            for (int j = -2; j <= 2; ++j)
                if (i || j) add_box(v3(i * 7000.0f, 1500, j * 7000.0f), 0, v3(300, 1500, 300), 0.35f, 0.42f, 0.48f);
        float crouch = 0;
        if (ac.state == ACR_GEN1_CROUCH) crouch = 90;
        if (ac.state == ACR_GEN1_LANDING) crouch = 70;
        if (battle.f[cam_].kneeling || battle.f[cam_].stand_ms > 0) crouch = 150;
        flush_scene();
        for (int k = 0; k < nf; ++k) {
            {   /* a new swing (even straight after the last): its animation starts over */
                static uint16_t prev_swing[ACR_GEN1_MAX_FIGHTERS];
                if (battle.f[k].swing && (!prev_swing[k] || battle.f[k].swing < prev_swing[k])) g_pose[k].shown = -1;
                prev_swing[k] = battle.f[k].swing;
            }
            g_swinging[k] = battle.f[k].swing != 0;
            {
                const acr_gen1_fighter *fl = &battle.f[k];
                g_look[k].air_swing = fl->swing && fl->air_swing;
                g_look[k].stagger = fl->stagger;
                g_look[k].hit_seq = fl->hit_seq; g_look[k].hit_side = fl->hit_side; g_look[k].hit_air = fl->hit_air;
                g_look[k].wrecked = fl->def && fl->ap <= 0;
                g_look[k].drive_walk = fl->def && fl->def->drive_walk;
                const acr_gen1_weapon *cw = fl->weapons && fl->current < fl->weapons ? &fl->weapon[fl->current] : NULL;
                g_look[k].kneel_anim = cw && cw->aim_table == 4 ? ACR_GEN1_SHOW_KNEEL_R : ACR_GEN1_SHOW_KNEEL_L;
                g_look[k].kneel_on = fl->kneeling || fl->stand_ms > 0;
                const acr_gen1_root_track *kt = fl->def ? fl->def->anim[ACR_GEN1_ANIM_KNEEL] : NULL;
                const int32_t need = kt && kt->length > 0 && kt->length <= 64 ? kt->length * 1000 / 22 : ACR_GEN1_KNEEL_MS;
                g_look[k].kneel_tick = g_model[k].ok
                    ? acr_gen1_kneel_tick(fl->kneel_ms, fl->stand_ms, need, anim_ticks(&g_model[k], g_look[k].kneel_anim)) : 0.0f;
                float rate = 1.0f;
                if (g_look[k].drive_walk && fl->def->motion.boost_max > 0) {
                    const float sp = sqrtf((float)fl->ac.vx * fl->ac.vx + (float)fl->ac.vz * fl->ac.vz);
                    rate = sp / (float)fl->def->motion.boost_max;
                    if (rate > 1.0f) rate = 1.0f;
                }
                g_look[k].walk_rate = rate;
                /* The firing layer: a gun or cannon shot with a post-shot
                 * hold plays the set's layer of that number (hold - 7) while
                 * the hold lasts; a hit that cuts the hold ends it. */
                if (!fl->hold_left || !cw) g_look[k].firing = 0;
                else if (fl->hold_left > g_look[k].layer_seen) {
                    g_look[k].firing = cw->hold >= 7 ? cw->hold - 6 : 0;
                    g_look[k].layer_hold = fl->hold_left;
                }
                g_look[k].layer_seen = fl->hold_left;
                g_look[k].layer_since = (uint16_t)(g_look[k].layer_hold > fl->hold_left ? g_look[k].layer_hold - fl->hold_left : 0);
            }
            g_aim_table[k] = acr_gen1_aim(&battle, k, g_aim[k]);
            if (g_rogue_fight == 3 && (battle.mission.end_ticks || battle.mission.result || round_over) &&
                acr_gen1_battle_team(&battle, k) == 0)
                g_aim_table[k] = -1;   /* the mission's ending: the gun lowered to the animation's own pose */
            /* The muzzle drawn last frame feeds the battle's shots and lock. */
            acr_gen1_fighter *fk = &battle.f[k];
            const acr_gen1_weapon *wk = fk->weapons && fk->current < fk->weapons ? &fk->weapon[fk->current] : NULL;
            g_muzzle_parts[k] = !wk || wk->kind == ACR_GEN1_BLADE ? 0
                              : wk->mount == ACR_GEN1_MOUNT_HAND ? 1u << ACR_PART_HAND
                              : wk->mount == ACR_GEN1_MOUNT_ARMS ? 1u << ACR_PART_ARMS
                              : wk->back_side == 1 ? 1u << ACR_PART_BACK_RIGHT     /* its own barrel */
                              : wk->back_side == 0 ? 1u << ACR_PART_BACK_LEFT
                              : (1u << ACR_PART_BACK_LEFT) | (1u << ACR_PART_BACK_RIGHT);
            /* (rankings: the standing model's muzzles, as online play, so a
             * fight doesn't depend on when frames were drawn) */
            g_barrel[k].mount = (uint8_t)(!wk || wk->kind == ACR_GEN1_BLADE ? 255 : wk->mount);
            g_barrel[k].back_side = wk ? wk->back_side : 0;
            fk->muzzle_set = (uint8_t)(g_muzzle[k].ok && !g_rank);
            if (fk->muzzle_set)
                for (int c = 0; c < 3; ++c) fk->muzzle[c] = (int16_t)g_muzzle[k].p[c];
            /* (the barrels were measured for the weapon drawn last frame: after a switch they wait a frame) */
            fk->barrel_set = (uint8_t)(fk->muzzle_set && wk && g_barrel[k].mount == wk->mount ? g_barrel[k].mask : 0);
            for (int q = 0; q < 4; ++q)
                for (int c = 0; c < 3; ++c) fk->barrel[q][c] = (int16_t)g_barrel[k].p[q][c];
            /* Round decided, or READY: nobody is at the controls, so every AC
             * eases back to its neutral stance instead of holding the last
             * walk / boost / aim it was doing. */
            if (round_over || live_ms < ACR_GEN1_READY_MS) { SDL_zero(g_in[k]); continue; }
            g_in[k].crouch = (uint8_t)(battle.f[k].kneeling || battle.f[k].stand_ms > 0);   /* the cannon stance keeps its own pose */
            if (battle.f[k].modern) {                /* modern: the stick as the AC took it */
                g_in[k].move = battle.f[k].used.move;
                g_in[k].strafe = battle.f[k].used.strafe;
                g_in[k].turn = battle.f[k].used.turn;
            }
        }
        /* The AC the camera follows (2026-12-01: was drawn with this view's
         * own model, so a downed co-op player saw their AC laid over the
         * partner they were watching). */
        g_flash_n = g_settings.flash_lights ? fx_lights(g_flash, 8) : 0;
        if (GEN2_ON() && g_gen2 && nf > 1) {   /* [Gen2] the picked back cannon is out, the other folds (gen2_ac.h) */
            const acr_gen1_fighter *f1_ = &battle.f[1];
            const int s_ = f1_->current < f1_->weapons ? f1_->weapon[f1_->current].slot : -1;
            gen2_ac_back_ready(g_gen2, s_ == SLOT_BACK_L ? 1 : s_ == SLOT_BACK_R ? 2 : 0);
        }
        draw_ac(cam_, &ac, px, py, pz, yaw, crouch);
        const float tx = (tprev.sx + (T->sx - tprev.sx) * a) / 64.0f, ty = -(tprev.sy + (T->sy - tprev.sy) * a) / 64.0f,
                    tz = (tprev.sz + (T->sz - tprev.sz) * a) / 64.0f;
        /* Every other AC still standing, between the last two steps. */
        float ox[ACR_GEN1_MAX_FIGHTERS], oy[ACR_GEN1_MAX_FIGHTERS], oz[ACR_GEN1_MAX_FIGHTERS];
        for (int j = 0; j < nf; ++j) {
            const acr_gen1_ac *o = &battle.f[j].ac, op = prevs[j];
            ox[j] = (op.sx + (o->sx - op.sx) * a) / 64.0f;
            oy[j] = -(op.sy + (o->sy - op.sy) * a) / 64.0f;
            oz[j] = (op.sz + (o->sz - op.sz) * a) / 64.0f;
            if (j == cam_ || (battle.f[j].ap <= 0 && !g_blend[j].ok)) continue;   /* a wreck stays, as drawn */
            int odyaw = (int)o->syaw - (int)op.syaw;
            if (odyaw > 2048) odyaw -= 4096;
            if (odyaw < -2048) odyaw += 4096;
            draw_ac(j, o, ox[j], oy[j], oz[j], ((float)op.syaw + odyaw * a) * (6.2831853f / 4096.0f),
                    (battle.f[j].kneeling || battle.f[j].stand_ms > 0) ? 150.0f : 0.0f);
        }
        g_flash_n = 0;
        {   /* height marker, down to the floor under the AC */
            float ground = 0;
            int32_t fy;
            if (g_stage_on && acr_gen1_stage_floor(&g_stage.collision, (int32_t)px, (int32_t)pz, (int32_t)-py - 120, &fy))
                ground = (float)-fy;
            if (py > ground + 1.0f && !fcam_hides_hud() && !((g_mintro.on || g_bintro.on) && live_ms < 0))   /* (not over the squad intro's drop; nor a replay or photo) */
                line3(v3(px, ground, pz), v3(px, py, pz), 230, 160, 40);
        }
        flush_scene();
        if (g_stage_on) demo_stage_draw(&g_stage, 1);   /* see-through faces last */
        fx_set_glow(g_settings.glow);   /* GRAPHICS > GLOW */
        fx_set_ac_shadows(g_settings.shadows);   /* GRAPHICS > SHADOWS: no round ones under the ACs */
        {   /* GRAPHICS > CONTRAILS: white under a blue sky, black smoke on desert stages */
            const int desert = g_stage_on && demo_stage_desert(&g_stage);
            fx_set_contrails(g_settings.contrails && g_stage_on && (desert || demo_stage_blue_sky(&g_stage)));
            fx_set_desert(desert);   /* black smoke trails (owner, 2026-12-08) */
        }
        fx_set_landing_dust(g_settings.landing_dust);                                            /* GRAPHICS > LANDING DUST */
        fx_set_boost_dust(g_settings.boost_dust);                                                /* GRAPHICS > BOOST DUST */
        fx_set_damage_smoke(g_settings.damage_smoke);                                            /* GRAPHICS > DAMAGE SMOKE */
        fx_set_water_splashes(g_settings.splashes);                                              /* GRAPHICS > WATER SPLASHES */
        fx_set_more(g_settings.visuals && !SDL_getenv("ACR_NO_MORE_FX"));                        /* VISUALS: more fight effects (2026-12-17) */
        fx_draw(&battle, sky_eye, cam_fwd);   /* shots, flashes, smoke, blasts */
        if (g_settings.visuals && g_stage_on)   /* GRAPHICS > VISUALS: snow, sand, motes... drifting by stage (atmos.h) */
            atmos_draw(atmos_kind(g_stage.id), sky_eye, cam_fwd, g_paused);
        if (g_settings.visuals && g_stage_on) beacons_draw(&g_stage, sky_eye, cam_fwd, g_paused);   /* red warning lights on tall tops (beacons.h) */
        if (g_settings.visuals && g_stage_on) weather_draw(&g_stage, sky_eye, cam_fwd, g_paused);   /* rain splashes, steam vents (weather.h) */
        if (g_settings.heat_haze) {   /* GRAPHICS > HEAT HAZE: last in the 3D, so the HUD is never bent */
            acr_haze hz[ACR_HAZE_MAX];
            const int nh = fx_haze(&battle, hz, ACR_HAZE_MAX);
            acr_render_haze(hz, nh, (float)(SDL_GetTicksNS() % 1000000000000ull) / 1e9f);
        }

        /* HUD, on a 480-high grid as wide as this view's shape. */
        g_vw = acr_render_hud(vx, vy, vpw, ph);
        g_vh = 480.0f;
        /* The intro (fight_intro.h): no HUD during its shots; READY fades it in. */
        const int intro_now_ = !round_over && live_ms < 0;
        const float intro_t_ = (float)live_ms + (!g_paused ? a * (float)battle.step_ms : 0.0f);
        if (intro_now_) acr_hud_fade(0.0f);
        else if (g_intro_had[view & 1]) acr_hud_fade(fight_intro_ease(intro_t_ / (float)ACR_GEN1_READY_MS));
        /* The title's films (title.h): no HUD in the movie, nor on the demo's set shots. */
        if (g_rogue_fight == 6 &&
            (g_title_movie || title_cine_on(g_title_film_ms ? (float)(SDL_GetTicks() - g_title_film_ms) : 0.0f, 0)))
            acr_hud_fade(0.0f);
        if (fcam_hides_hud()) acr_hud_fade(0.0f);   /* a replay, photo mode: the picture alone */
        const float rc_y = two_players ? 130.0f : g_vh - 80.0f;   /* right-hand column of the test readouts */
        const acr_gen1_stats *st = &ac_data[view].def.stats;
        {
            static int hud_tried;
            if (!hud_tried) { hud_tried = 1; battle_hud_load(g_import_dir); }
        }
        char line[160];
        #define TEXT(x, y, s) acr_hud_text((x), (y), (s), 220, 230, 235)
        if (show_help) {
            /* Test readouts (F1), under the help. */
            static const char *const k_state[] = { "GROUND", "CROUCH", "AIR", "LANDING" };
            /* Speeds per Gen 1 tick, as the recomp measures them. */
            const int dx = (ac.x - ac.px) / 64, dz = (ac.z - ac.pz) / 64, dy = (ac.y - ac.py) / 64;
            acr_hud_rect(0, g_vh - 100, g_vw, 100, 0, 0, 0, 140, 1);
            SDL_snprintf(line, sizeof line, "ENERGY %5d  %-7s  SPEED %3d  RISE %4d", (int)ac.energy,
                         k_state[ac.state], (int)sqrtf((float)(dx * dx + dz * dz)), -dy);
            TEXT(20, g_vh - 48, line);
            /* Landing check: the landing animation's length against the pause
             * the latest landing really had, and its touchdown speed (the recomp
             * measured about 20 ticks after a hop that touched down at 5,000+). */
            {
                const acr_gen1_root_track *land = ac_data[view].def.anim[ACR_GEN1_ANIM_LAND];
                char land_len[16];
                if (land && land->length) SDL_snprintf(land_len, sizeof land_len, "%d TICKS", (int)land->length);
                else SDL_snprintf(land_len, sizeof land_len, "NOT FOUND");
                SDL_snprintf(line, sizeof line, "LANDING ANIM %s  LAST LANDING %d TICKS, FALL %d  PAUSE: %s",
                             land_len, (int)ac.landing_pause, (int)ac.vy_at_touchdown,
                             g_landing_anim ? "OLD GUESS" : "DISC");
                TEXT(20, g_vh - 80, line);
            }
            SDL_snprintf(line, sizeof line, "LEGS %s  BOOSTER %s  GENERATOR %s", ac_data[view].names[SLOT_LEGS],
                         ac_data[view].names[SLOT_BOOSTER], ac_data[view].names[SLOT_GEN]);
            TEXT(20, g_vh - 64, line);
            SDL_snprintf(line, sizeof line, "%d STEPS/S%s  HUD %s (F9)%s", g_tick_rate, g_tick_rate == 22 ? " (GEN 1)" : "",
                         g_hud_frame ? "WIDE" : "4:3", battle.f[view].human_plus ? "  HUMAN PLUS" : "");
            TEXT(20, g_vh - 32, line);
        }
        /* Weapon, ammo, AP, lock box and the target's marker. Gone once
         * the round is decided: the result screen shows only the result
         * (the user, 2026-12-01). The WIN / LOSE word at the end of this
         * block stays. */
        {
            const acr_gen1_fighter *me = &battle.f[view], *tg = &battle.f[tgi];
            /* A mission unit aimed at: its marker, AP and radar dot instead. */
            const int tany = acr_gen1_battle_target_any(&battle, view);
            const acr_gen1_unit *tun = tany >= ACR_GEN1_MAX_FIGHTERS ? &battle.unit[tany - ACR_GEN1_MAX_FIGHTERS] : NULL;
            const int tg_alive = tun ? tun->ap > 0 && !tun->down : tg->ap > 0;
            float mk[3] = { tx, ty + 100, tz };
            if (tun) { mk[0] = (float)tun->x / 64.0f; mk[1] = -(float)tun->y / 64.0f + tun->height * 0.5f; mk[2] = (float)tun->z / 64.0f; }
            if (me->weapons && !round_over) {
                const acr_gen1_weapon *w = &me->weapon[me->current];
                if (w->stance && !me->human_plus) {
                    const char *hint = me->legs == ACR_GEN1_LEGS_TRACKS ? NULL
                                     : me->legs == ACR_GEN1_LEGS_FOUR ? (acr_gen1_stance_ok(me) ? NULL : "LAND TO FIRE")
                                     : !me->kneeling ? "FIRE TO KNEEL" : acr_gen1_stance_ok(me) ? "KNEELING" : "KNEELING...";
                    if (hint) battle_hud_text(g_vw, g_hud_frame, 1, 312.0f - 4.0f * (float)SDL_strlen(hint), 160, hint, 0,
                                              255, 255, 0);
                }
                if (me->modern) {
                    const char *mh = !ctl[g_net ? 0 : view] ? "CONNECT A TWIN-STICK CONTROLLER"
                                   : me->hard_lock ? "HARD LOCK" : NULL;
                    if (mh) battle_hud_text(g_vw, g_hud_frame, 1, 312.0f - 4.0f * (float)SDL_strlen(mh), 172, mh, 0, 255, 160, 60);
                }
                /* A cannon out of its stance is stowed: no sight, no markers
                 * (owner, 2026-12-01; the sim drops its locks too). */
                const int fcs_on = !w->stance || acr_gen1_stance_ok(me);
                /* [Gen2] Your AC2 AC: AC2's own sight, markers and cursor
                 * (battle_hud_gen2.c) once the import has their pictures. */
                const int g2s = view >= 0 && view < 2 && g_g2p[view].on && g_g2p[view].link_ok && battle_hud_gen2_sight_ok();
                const int g2_kind = w->kind == ACR_GEN1_MISSILE ? 1
                                  : ac_data[view].weapon_slot[me->current] == 1 || ac_data[view].weapon_slot[me->current] == 2 ? 2 : 0;
                if (fcs_on && w->box_w && (!me->modern || me->hard_lock)) {   /* modern: only with hard lock */
                    /* The game's sight (VS 0x800576E0): the inner lock box as
                     * an octagon, half-sizes sin(angle) and corners cut by 512,
                     * on a frame 16,384 out along the AC's facing and view tilt,
                     * seen through the camera. When the camera trails or swings
                     * toward the target, the sight drifts off the screen's
                     * centre. Locks are judged on the target's middle, so an AC
                     * whose body pokes out of the sight can stay locked. */
                    float pt = ((float)prev.pitch + (float)(ac.pitch - prev.pitch) * a) * (6.2831853f / 4096.0f);
                    float syaw = yaw;
                    float box_scale = 1.0f;
                    if (me->modern && me->hist_n) {   /* modern controls: the smaller sight, lagging the facing */
                        syaw = (float)me->sight_yaw * (6.2831853f / 4096.0f);
                        pt = (float)me->sight_pitch * (6.2831853f / 4096.0f);
                        box_scale = (float)(battle.modern.box_pct ? battle.modern.box_pct : ACR_GEN1_MODERN_BOX_PCT) / 100.0f;
                    }
                    /* AC2's (0x159788): half-sizes tan(angle) x 1,000 and corners cut by 25 at 1,000 out. */
                    const float D = (float)ACR_GEN1_SIGHT_DEPTH, cut = g2s ? D * 0.025f : (float)ACR_GEN1_SIGHT_CORNER;
                    const float aw = (float)(w->inner_w ? w->inner_w : w->box_w) * box_scale * (6.2831853f / 4096.0f),
                                ah = (float)(w->inner_h ? w->inner_h : w->box_h) * box_scale * (6.2831853f / 4096.0f);
                    const float sw = (g2s ? tanf(aw) : sinf(aw)) * D, sh = (g2s ? tanf(ah) : sinf(ah)) * D;
                    const vec3 fw = v3(sinf(syaw) * cosf(pt), sinf(pt), cosf(syaw) * cosf(pt)),
                               up = v3(-sinf(syaw) * sinf(pt), cosf(pt), -cosf(syaw) * sinf(pt)),
                               rt = v3(cosf(syaw), 0, -sinf(syaw));
                    const vec3 o = v3(px, py + 186.0f, pz);
                    const float oct[8][2] = { { -sw + cut, sh }, { sw - cut, sh }, { sw, sh - cut }, { sw, -sh + cut },
                                              { sw - cut, -sh }, { -sw + cut, -sh }, { -sw, -sh + cut }, { -sw, sh - cut } };
                    float hx[8], hy[8];
                    int seen = 1;
                    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
                    for (int c = 0; c < 8 && seen; ++c) {
                        const float r = oct[c][0], u = oct[c][1];
                        seen = to_hud(proj, viewm, v3(o.x + rt.x * r + up.x * u + fw.x * D, o.y + up.y * u + fw.y * D,
                                                      o.z + rt.z * r + up.z * u + fw.z * D), g_vw, &hx[c], &hy[c]);
                        if (hx[c] < x0) x0 = hx[c];
                        if (hx[c] > x1) x1 = hx[c];
                        if (hy[c] < y0) y0 = hy[c];
                        if (hy[c] > y1) y1 = hy[c];
                    }
                    float bx = g_vw * 0.5f, by = g_vh * 0.45f, bw = 0, bh = 0;
                    if (seen) {
                        bx = (x0 + x1) * 0.5f; by = (y0 + y1) * 0.5f; bw = x1 - x0; bh = y1 - y0;
                        /* The sight takes the lock's colour once the target is locked
                         * (battle_hud_sight). DISPLAY > LOCK SIGHT: MEDIUM and LARGE
                         * fill a band inside the line; the outline itself, and so the
                         * lock area on screen, is the same at every size. */
                        const float sgw = hud_look_sight_width(g_settings.lock_sight, ph > 0 ? 480.0f / (float)ph : 1.0f);
                        if (g2s) battle_hud_gen2_sight(hx, hy, sgw, me->locked);
                        else battle_hud_sight(hx, hy, sgw, me->locked);
                    }
                    if (w->kind == ACR_GEN1_MISSILE && acr_gen1_battle_seek(&battle, view) >= 0) {
                        /* The missile lock cursor (player block +0x20 / +0x22): the
                         * game's diamond (VS 0x800580EC), only while it is heading
                         * for a target: it slides onto the target's middle, and
                         * once that lock is made it's gone (back in the centre,
                         * hidden) until it heads out for the next (2026-12-01). */
                        const float cy = tanf(me->cursor_yaw * (6.2831853f / 4096.0f)),
                                    cp = tanf(me->cursor_pitch * (6.2831853f / 4096.0f));
                        if (g2s)
                            battle_hud_gen2_missile_cursor(g_vw, g_hud_frame, bx + cy * proj[0] * g_vw * 0.5f, by - cp * proj[5] * g_vh * 0.5f,
                                                           hud_look_sight_width(g_settings.lock_sight, ph > 0 ? 480.0f / (float)ph : 1.0f));
                        else
                            battle_hud_missile_cursor(g_vw, g_hud_frame, bx + cy * proj[0] * g_vw * 0.5f,
                                                      by - cp * proj[5] * g_vh * 0.5f);
                    }
                    (void)bw; (void)bh;
                }
                /* The aiming guide (sight bit 1; acr_gen1_aim_guide): the
                 * manual-aim reticle of rockets, the flamethrower and the
                 * energy cannons. Three short dashes marching out from the
                 * AC the way the shot will go, in the game's colour 12
                 * (80, 10, 10) added to the screen (VS 0x8004FC6C), from the
                 * same point as the sight's frame. Modern controls: with hard
                 * lock only, as the sight. DISPLAY > LOCK SIGHT thickens them
                 * like the sight. */
                acr_gen1_guide gd;
                if (fcs_on && (!me->modern || me->hard_lock) && acr_gen1_aim_guide(&battle, view, &gd)) {
                    const float gw = hud_look_sight_width(g_settings.lock_sight, ph > 0 ? 480.0f / (float)ph : 1.0f);
                    for (int k = 0; k < 3; ++k) {
                        float gx[2], gy[2];
                        int seen = 1;
                        for (int e = 0; e < 2 && seen; ++e)
                            seen = to_hud(proj, viewm, v3(px + (float)gd.dash[k][e][0], py + 186.0f - (float)gd.dash[k][e][1],
                                                          pz + (float)gd.dash[k][e][2]), g_vw, &gx[e], &gy[e]);
                        if (seen && g2s) battle_hud_gen2_guide(gx[0], gy[0], gx[1], gy[1], gw);
                        else if (seen) acr_hud_line_add(gx[0], gy[0], gx[1], gy[1], 80, 10, 10, gw);
                    }
                }
                /* The lock-on marker on the target (VS 0x80057B8C guns and
                 * cannons, 0x80057E8C missiles): shown while the target is in
                 * the sight, not for rockets and other straight-firing weapons.
                 * It eases toward the target a quarter of the way each frame. */
                static float mk_x[ACR_GEN1_MAX_FIGHTERS], mk_y[ACR_GEN1_MAX_FIGHTERS];
                static int mk_on[ACR_GEN1_MAX_FIGHTERS];
                float sx, sy;
                const int vslot = view < ACR_GEN1_MAX_FIGHTERS ? view : 0;
                if (fcs_on && tg_alive && !w->straight && w->kind != ACR_GEN1_BLADE && acr_gen1_in_lock_box(&battle, view, w) &&
                    to_hud(proj, viewm, v3(mk[0], mk[1], mk[2]), g_vw, &sx, &sy)) {
                    if (!mk_on[vslot]) { mk_x[vslot] = sx; mk_y[vslot] = sy; }
                    mk_x[vslot] += (sx - mk_x[vslot]) * 0.25f;
                    mk_y[vslot] += (sy - mk_y[vslot]) * 0.25f;
                    mk_on[vslot] = 1;
                    const float ddx = mk[0] - px, ddy = mk[1] - py, ddz = mk[2] - pz;
                    const int missile = w->kind == ACR_GEN1_MISSILE;
                    const int on_main = missile ? acr_gen1_battle_locks_on(&battle, view, tany) : 0;
                    const float dd = sqrtf(ddx * ddx + ddy * ddy + ddz * ddz);
                    if (g2s)
                        battle_hud_gen2_lock_marker(g_vw, g_hud_frame, mk_x[vslot], mk_y[vslot], g2_kind, missile ? on_main > 0 : me->locked,
                                                    (int)(dd / ACR_GEN2_WORLD_PER_UNIT), on_main);
                    else
                        battle_hud_lock_marker(g_vw, g_hud_frame, mk_x[vslot], mk_y[vslot], missile, missile ? on_main > 0 : me->locked,
                                               (int)dd, on_main);
                } else {
                    mk_on[vslot] = 0;
                }
                /* Missiles: every other enemy in the lock box gets its own
                 * marker too (owner, 2026-12-01): its distance while not
                 * locked, LOCK and its own numbered boxes once it is. */
                if (fcs_on && w->kind == ACR_GEN1_MISSILE && !w->straight) {
                    for (int t = 0; t < ACR_GEN1_MAX_FIGHTERS + battle.units; ++t) {
                        if (t == tany) continue;
                        float wp[3];
                        if (t < ACR_GEN1_MAX_FIGHTERS) {
                            if (t >= nf || battle.f[t].ap <= 0) continue;
                            wp[0] = ox[t]; wp[1] = oy[t] + 100; wp[2] = oz[t];
                        } else {
                            const acr_gen1_unit *u = &battle.unit[t - ACR_GEN1_MAX_FIGHTERS];
                            if (!u->active || u->ap <= 0 || u->down) continue;
                            wp[0] = (float)u->x / 64.0f; wp[1] = -(float)u->y / 64.0f + u->height * 0.5f; wp[2] = (float)u->z / 64.0f;
                        }
                        if (!acr_gen1_in_lock_box_of(&battle, view, t, w) || !to_hud(proj, viewm, v3(wp[0], wp[1], wp[2]), g_vw, &sx, &sy))
                            continue;
                        const float ex = wp[0] - px, ey = wp[1] - py, ez = wp[2] - pz;
                        const int on_t = acr_gen1_battle_locks_on(&battle, view, t);
                        const float de = sqrtf(ex * ex + ey * ey + ez * ez);
                        if (g2s) battle_hud_gen2_lock_marker(g_vw, g_hud_frame, sx, sy, 1, on_t > 0, (int)(de / ACR_GEN2_WORLD_PER_UNIT), on_t);
                        else battle_hud_lock_marker(g_vw, g_hud_frame, sx, sy, 1, on_t > 0, (int)de, on_t);
                    }
                }
            }
            (void)rc_y;
            /* Co-op: your teammate's name over their AC. Kept inside the view and
             * off each other (split screen's half is 320 wide; 2026-12-17). */
            {
                float tag_x[ACR_GEN1_MAX_FIGHTERS], tag_y[ACR_GEN1_MAX_FIGHTERS], tag_w[ACR_GEN1_MAX_FIGHTERS];
                int tags = 0;
                for (int j = 0; j < nf && battle.count && !round_over; ++j) {
                    float sx, sy;
                    if (j == view || battle.f[j].ap <= 0 ||
                        acr_gen1_battle_team(&battle, j) != acr_gen1_battle_team(&battle, view) ||
                        !to_hud(proj, viewm, v3(ox[j], oy[j] + 260, oz[j]), g_vw, &sx, &sy)) continue;
                    const char *nm = g_party ? (j < pinfo.players ? (pinfo.pilot[j][0] ? pinfo.pilot[j] : pinfo.name[j])
                                                : j < g_party_side ? g_party_wing_name[j - pinfo.players] : "AI")
                                   : g_net && j < 2 ? net_info.name[j]
                                   : g_split_coop && j >= SPLIT_WING_FROM && j < SPLIT_WING_FROM + g_split_wing_n ? g_split_wing_name[j - SPLIT_WING_FROM]
                                   : g_split_coop && j < 2 ? ((j ^ g_split_flip) ? "PLAYER 2" : "PLAYER 1")
                                   : "ALLY";
                    const float tw = 8.0f * (float)SDL_strlen(nm);
                    float tx = sx - tw * 0.5f, ty = sy - 10;
                    if (tx > g_vw - 2 - tw) tx = g_vw - 2 - tw;
                    if (tx < 20) tx = 20;   /* (right of the AP bar) */
                    for (int pass = 0; pass < 4; ++pass)        /* a name already there: this one a line up */
                        for (int q = 0; q < tags; ++q)
                            if (tx < tag_x[q] + tag_w[q] + 4 && tag_x[q] < tx + tw + 4 && ty < tag_y[q] + 10 && tag_y[q] < ty + 10)
                                ty = tag_y[q] - 10;
                    tag_x[tags] = tx; tag_y[tags] = ty; tag_w[tags] = tw; ++tags;
                    uint8_t nc[3];
                    hud_look_tint(120, 230, 150, nc);   /* the HUD's colour (DISPLAY > HUD COLOR) */
                    acr_hud_text(tx, ty, nm, nc[0], nc[1], nc[2]);
                }
            }
            /* The game's HUD (battle_hud.c); hidden on the result screen. */
            if (!round_over) {
                battle_hud_state hs;
                SDL_zero(hs);
                hs.ap = me->ap;
                hs.ap_max = me->ap_max;
                hs.energy = ac.energy;
                hs.energy_max = st->energy_capacity;
                hs.red_zone = st->red_zone;
                hs.drained = ac.drained;
                /* Missions show no enemy AP (the user, 2026-11-30): only arena and VS fights. */
                const int in_mission_ = g_rogue_fight == 3 || battle.mission.map || battle.mission.own;
                hs.enemy_ap = in_mission_ ? -1 : tun ? (tg_alive ? tun->ap : 0) : tg->ap > 0 ? tg->ap : 0;
                hs.heading = ac.syaw;
                for (int k = 0; k < me->weapons && hs.weapons < BATTLE_HUD_MAX_WEAPONS; ++k) {
                    const acr_gen1_weapon *wk = &me->weapon[k];
                    if (wk->kind == ACR_GEN1_BLADE && me->weapons > 1) continue;   /* the blade has its own button */
                    if (k == me->current) hs.current = hs.weapons;
                    hs.gen2.slot[hs.weapons] = ac_data[view].weapon_slot[k];   /* [Gen2] AC2's HUD rows */
                    hs.weapon[hs.weapons].name = ac_data[view].weapon_type[k][0] ? ac_data[view].weapon_type[k] : wk->name;
                    hs.weapon[hs.weapons].ammo = me->ammo[k];
                    hs.weapon[hs.weapons].ammo_max = wk->ammo;
                    ++hs.weapons;
                }
                hs.radar_range = ac_data[view].radar_range;
                hs.enemy_dx = tun ? (tun->x - ac.sx) / 64 : (T->sx - ac.sx) / 64;
                hs.enemy_dz = tun ? (tun->z - ac.sz) / 64 : (T->sz - ac.sz) / 64;
                hs.enemy_up = tun ? -(tun->y - ac.sy) / 64 : -(T->sy - ac.sy) / 64;   /* engine y grows down */
                /* P77-ST: a stealth AC isn't drawn on an enemy's radar (VS 0x800570B4). */
                hs.enemy_on_radar = tg_alive && !(!tun && tgi >= 0 && tgi < nf && battle.f[tgi].stealth);
                /* The stage's boundary boxes (bits 1 yellow, 2 red), shown
                 * while the AC is inside the outer box (bit 0). */
                if (g_stage_on && acr_gen1_stage_has_area_rule(&g_stage.collision)) {
                    const acr_gen1_stage *cs_ = &g_stage.collision;
                    const uint8_t bits_ = acr_gen1_stage_area_bits(cs_, ac.sx / 64, ac.sy / 64, ac.sz / 64);
                    hs.area_lines = bits_ & 1;
                    for (unsigned bi = 0; bi < cs_->bounds && bi < ACR_GEN1_STAGE_BOUNDS; ++bi) {
                        const acr_gen1_stage_bound *bd = &cs_->bound[bi];
                        if (bd->bit != 1 && bd->bit != 2) continue;
                        hs.area_box[bd->bit - 1].x0 = bd->lo[0] - ac.sx / 64;
                        hs.area_box[bd->bit - 1].x1 = bd->hi[0] - ac.sx / 64;
                        hs.area_box[bd->bit - 1].z0 = bd->lo[2] - ac.sz / 64;
                        hs.area_box[bd->bit - 1].z1 = bd->hi[2] - ac.sz / 64;
                        hs.area_box[bd->bit - 1].on = 1;
                    }
                }
                /* A mission map's own area boxes (class 249 points: 1 the
                 * warning line, 2 the limit; past it is out of area and the
                 * mission fails), while inside box 0. Map 15's desert has
                 * these but no stage boundary boxes (owner, 2026-12-08: the
                 * radar's perimeter "doesn't match actual fencing"). */
                else if (battle.mission.run.on && battle.mission.sections && !battle.mission.own_area &&
                         acr_gen1_mspec_area_box(&battle, 2, (int32_t[3]){ 0, 0, 0 }, (int32_t[3]){ 0, 0, 0 })) {
                    const int32_t gp_[3] = { ACR_GX(ac.sx / 64), ac.sy / 64, ac.sz / 64 };
                    hs.area_lines = (acr_gen1_mspec_area_bits(&battle, gp_) & 1) != 0;
                    hs.area_far = hs.area_lines;
                    for (int bi = 0; bi < 2; ++bi) {
                        int32_t lo_[3], hi_[3];
                        if (!acr_gen1_mspec_area_box(&battle, bi + 1, lo_, hi_)) continue;
                        const int32_t xa_ = ACR_GX(lo_[0]), xb_ = ACR_GX(hi_[0]);
                        hs.area_box[bi].x0 = (xa_ < xb_ ? xa_ : xb_) - ac.sx / 64;
                        hs.area_box[bi].x1 = (xa_ < xb_ ? xb_ : xa_) - ac.sx / 64;
                        hs.area_box[bi].z0 = lo_[2] - ac.sz / 64;
                        hs.area_box[bi].z1 = hi_[2] - ac.sz / 64;
                        hs.area_box[bi].on = 1;
                    }
                }
                /* Our own missions' fence (acr_gen1_mspec.h; open maps such as
                 * map 15 have no boundary boxes): its edge as the red limit and
                 * a yellow line 2,000 inside it, the arenas' look. */
                else if (battle.mission.spec && battle.mission.spec->fence > 2000) {
                    const int32_t fe_ = battle.mission.spec->fence;
                    hs.area_lines = 1;
                    hs.area_far = 1;   /* out of range: arcs on the rim toward it (owner: perimeter "still not showing") */
                    for (int bi = 0; bi < 2; ++bi) {
                        const int32_t h_ = bi ? fe_ : fe_ - 2000;
                        hs.area_box[bi].x0 = -h_ - ac.sx / 64;
                        hs.area_box[bi].x1 = h_ - ac.sx / 64;
                        hs.area_box[bi].z0 = -h_ - ac.sz / 64;
                        hs.area_box[bi].z1 = h_ - ac.sz / 64;
                        hs.area_box[bi].on = 1;
                    }
                }
                /* Co-op: every other AC on the radar too, teammates in their own colour. */
                for (int j = 0; j < nf && hs.others < BATTLE_HUD_MAX_OTHERS; ++j) {
                    if (j == view || (j == tgi && !tun) || battle.f[j].ap <= 0) continue;
                    if (battle.f[j].stealth && acr_gen1_battle_team(&battle, j) != acr_gen1_battle_team(&battle, view)) continue;
                    hs.other[hs.others].dx = (battle.f[j].ac.sx - ac.sx) / 64;
                    hs.other[hs.others].dz = (battle.f[j].ac.sz - ac.sz) / 64;
                    hs.other[hs.others].up = -(battle.f[j].ac.sy - ac.sy) / 64;
                    hs.other[hs.others].ally = acr_gen1_battle_team(&battle, j) == acr_gen1_battle_team(&battle, view);
                    ++hs.others;
                }
                for (int u = 0; u < battle.units && hs.others < BATTLE_HUD_MAX_OTHERS; ++u) {   /* mission units */
                    const acr_gen1_unit *un = &battle.unit[u];
                    if (!un->active || un->down || un->ghost || un == tun) continue;
                    hs.other[hs.others].dx = (un->x - ac.sx) / 64;
                    hs.other[hs.others].dz = (un->z - ac.sz) / 64;
                    hs.other[hs.others].up = -(un->y - ac.sy) / 64;
                    hs.other[hs.others].ally = (un->team & 1) == acr_gen1_battle_team(&battle, view);
                    ++hs.others;
                }
                /* HIT: this AC landed one; DAMAGED: it took one. Both blink
                 * on their countdown (lit 12 of every 16 ticks, VS
                 * 0x8005699C). LEAVING AREA, ARMOR LOW (a tenth of the AC's
                 * AP) and CHARGING blink as the game's (battle_warn.c). */
                if (battle_warn_blink(me->hit_flash)) hs.messages |= BATTLE_HUD_MSG_HIT;
                for (int j = 0; j < nf; ++j)     /* an enemy aimed at us landed a hit */
                    if (acr_gen1_battle_team(&battle, j) != acr_gen1_battle_team(&battle, view) &&
                        acr_gen1_battle_target(&battle, j) == view && battle_warn_blink(battle.f[j].hit_flash))
                        hs.messages |= BATTLE_HUD_MSG_DAMAGED;
                if (view < ACR_GEN1_MAX_FIGHTERS && !round_over) {
                    const unsigned bx = g_warn[view].boxes;
                    if (bx & BATTLE_WARN_BOX_LEAVING_AREA) hs.messages |= BATTLE_HUD_MSG_LEAVING_AREA;
                    if (bx & BATTLE_WARN_BOX_ARMOR_LOW) hs.messages |= BATTLE_HUD_MSG_ARMOR_LOW;
                    if (bx & BATTLE_WARN_BOX_CHARGING) hs.messages |= BATTLE_HUD_MSG_CHARGING;
                }
                /* REC: only while a replay is captured, and never in missions. */
                hs.recording = g_replay_capturing && g_rogue_fight != 3 && !battle.mission.map && !battle.mission.own;
                if (ai_pilot_recording(view)) hs.recording = 1;   /* AI pilot training (ai_pilot.h) */
                hs.ac_name = g_party ? pinfo.name[view] : g_net ? net_info.name[view] : view == 0 || !two_players ? g_hangar.ac_name : "";
                hs.time_ms = (two_players || g_ai_mode) && g_round_clock ? (int)round_ms : -1;
                /* Our Uplink Hack missions: the hack's bar and its zone on the radar. */
                if (battle.mission.run.on && battle.mission.spec && battle.mission.spec->uplink_on &&
                    battle.mission.spec->uplink_ticks) {
                    const acr_gen1_mspec *us_ = battle.mission.spec;
                    hs.uplink_on = 1;
                    hs.uplink_permille = (int)((uint64_t)battle.mission.run.uplink_held * 1000u / us_->uplink_ticks);
                    hs.uplink_state = battle.mission.run.uplink_state;
                    hs.uplink_dx = ACR_GX(us_->uplink_x) - ac.sx / 64;   /* game x to engine x */
                    hs.uplink_dz = us_->uplink_z - ac.sz / 64;
                    hs.uplink_r = us_->uplink_r;
                    hs.uplink_attacker = acr_gen1_battle_team(&battle, view) != 0;   /* a versus mission's other side */
                }
                /* A mission's boss AC (2026-12-17): its bar under the compass, its warnings. */
                if (battle.mission.run.on && battle.mission.spec && battle.mission.spec->ours && !round_over) {
                    for (int u_ = 0; u_ < battle.units; ++u_) {
                        const acr_gen1_unit *q_ = &battle.unit[u_];
                        if (!q_->a_boss || q_->team == 0 || !q_->active || q_->down || q_->ap_max <= 0) continue;
                        const char *bn_ = NULL;
                        missions_acu_names(q_->record, &bn_, NULL, NULL);
                        hs.boss_on = 1;
                        hs.boss_name = bn_;
                        hs.boss_permille = (int)((int64_t)(q_->ap > 0 ? q_->ap : 0) * 1000 / q_->ap_max);
                        hs.boss_phase = q_->a_phase;
                        hs.boss_warn = acr_gen1_boss_warning(q_);
                        static int boss_move_seen_ = -1;   /* ACR_MISSION_WATCH: its special moves in the log */
                        if (q_->a_move != boss_move_seen_ && SDL_getenv("ACR_MISSION_WATCH")) {
                            boss_move_seen_ = q_->a_move;
                            SDL_Log("mission watch: boss move %d (phase %d, AP %d, at %d %d %d, air %d), tick %d", q_->a_move,
                                    q_->a_phase, (int)q_->ap, (int)(q_->x / 64), (int)(q_->y / 64), (int)(q_->z / 64), q_->a_air,
                                    (int)battle.mission.run.tick);
                        }
                        break;
                    }
                }
                if (view >= 0 && view < 2 && g_g2p[view].on && g_g2p[view].link_ok) {   /* [Gen2] B1: the AC2-style gauges for your AC2 AC (B4: each pane its own) */
                    const acr_gen2_link *l_ = &g_g2p[view].link;
                    hs.gen2.on = 1;
                    hs.gen2.energy = l_->ac.energy;
                    hs.gen2.energy_max = l_->stats.boost_max;
                    hs.gen2.red_zone = l_->stats.boost_redarea;
                    hs.gen2.charging = l_->ac.charging;
                    hs.gen2.heat = me->gen2_temp;
                    hs.gen2.heat_limit = me->gen2_temp_limit;
                    hs.gen2.overheat = me->gen2_overheat;
                    hs.gen2.kmh_x10 = (int)(acr_gen2_link_kmh(l_) * 10.0f + 0.5f);
                    hs.gen2.ob = l_->ac.state == ACR_GEN2_ST_OVERBOOST ? 2 : l_->ac.ob_charge > 0 ? 1 : 0;
                    hs.gen2.maker = g_g2p[view].head_maker;
                    hs.gen2.locked = me->locked != 0;
                    hs.gen2.alt = (float)(-ac.sy / 64) / ACR_GEN2_WORLD_PER_UNIT;   /* engine y grows down */
                    hs.gen2.scope = 1;
                    hs.gen2.radar_range = g_g2p[view].radar_range;
                    hs.gen2.radar_scan = g_g2p[view].radar_scan;
                    hs.gen2.pane = view;
                    hs.gen2.ext_type = acr_gen2_ext_type(l_);   /* [Gen2] its extension */
                    hs.gen2.ext_state = acr_gen2_ext_state(l_);
                    hs.gen2.ext_on = l_->ac.ext_on;
                    hs.gen2.ext_ammo = l_->stats.ext_kind >= ACR_GEN2_EXT_RELATION ? (int)l_->ac.ext_ammo : -1;
                    hs.messages &= ~(unsigned)BATTLE_HUD_MSG_CHARGING;   /* the Gen 1 bar's: not used */
                    if (l_->ac.charging && ((SDL_GetTicks() / 250) & 1)) hs.messages |= BATTLE_HUD_MSG_CHARGING;
                }
                battle_hud_draw(&hs, g_vw, g_hud_frame);
            }
            acr_hud_fade(fcam_hides_hud() ? 0.0f : 1.0f);   /* (the intro's fade: not the words over it; a replay: none) */
            if (g_rogue_fight == 3 && !intro_now_ && !fcam_hides_hud() && wingmen_slot() >= 0 && wingmen_slot() < acr_gen1_battle_fighters(&battle)) {
                /* the hired wingman's AP, top left under yours (wingmen.h) */
                const acr_gen1_fighter *wf_ = &battle.f[wingmen_slot()];
                char wl_[48], wn_[24];
                SDL_strlcpy(wn_, wingmen_pilot(), sizeof wn_);
                for (char *c_ = wn_; *c_; ++c_) if (*c_ >= 'a' && *c_ <= 'z') *c_ = (char)(*c_ - 32);
                if (wf_->ap > 0) SDL_snprintf(wl_, sizeof wl_, "WING %s %d", wn_, (int)wf_->ap);
                else SDL_snprintf(wl_, sizeof wl_, "WING %s DOWN", wn_);
                const int low_ = wf_->ap <= 0 || (int64_t)wf_->ap * 3 < (int64_t)wf_->ap_max;
                battle_hud_text(g_vw, g_hud_frame, -1, 12, 50, wl_, 0, low_ ? 255 : 120, low_ ? 110 : 220, low_ ? 90 : 255);
            }
            /* The round's start: READY while the controls are held, then GO;
             * before them, the intro's card, names and skip line. */
            if (intro_now_ && g_mintro.on) {
                const char *nm_[3] = { g_intro_ac[1], g_intro_ac[2], g_intro_ac[3] };
                mission_intro_draw(g_vw, intro_t_ + (float)MISSION_INTRO_MS, missions_fly_name(), nm_, g_mintro.squad);
            } else if (intro_now_ && g_bintro.on) {
                const intro_style_words iw_ = { missions_fly_name(), missions_fly_requester(), g_bintro.rival_ac, g_bintro.rival_pilot,
                                                 g_bintro.rival_line, g_bintro.rival_boss };
                intro_style_draw(g_bintro.style, g_vw, intro_t_ + (float)g_bintro.total, &iw_, g_bintro.counted ? &g_bintro.n : NULL);
            } else if (intro_now_) {
                const int fo_ = tgi >= 0 && tgi < ACR_GEN1_MAX_FIGHTERS ? tgi : 1 - view;
                const int ow_ = view >= 0 && view < ACR_GEN1_MAX_FIGHTERS ? view : 0;
                fight_intro_card ic_;
                ic_.mode = g_intro_mode;
                ic_.stage = g_stage_on ? g_stage.name : "";
                ic_.ac[0] = g_intro_ac[ow_]; ic_.pilot[0] = g_intro_pilot[ow_];
                ic_.ac[1] = g_intro_ac[fo_]; ic_.pilot[1] = g_intro_pilot[fo_];
                ic_.online = g_net || two_players;
                ic_.teams = 0;
                ic_.card_line = NULL;
                char tn_[2][16], tl_[2][96], cl_[48];
                if (acr_gen1_battle_fighters(&battle) > 2 && g_rogue_fight != 3) {   /* team intro */
                    intro_teams it_;
                    intro_team_find(&battle, ow_, &it_);
                    intro_team_names(&battle, it_.own_team, tn_[0], sizeof tn_[0], tl_[0], sizeof tl_[0]);
                    intro_team_names(&battle, it_.foe_team, tn_[1], sizeof tn_[1], tl_[1], sizeof tl_[1]);
                    ic_.teams = 1;
                    for (int s_ = 0; s_ < 2; ++s_) { ic_.ac[s_] = tn_[s_]; ic_.pilot[s_] = tl_[s_]; }
                    if (it_.teams > 2) {
                        if (it_.teams == acr_gen1_battle_fighters(&battle))
                            SDL_snprintf(cl_, sizeof cl_, "%d ACS  FREE-FOR-ALL", acr_gen1_battle_fighters(&battle));
                        else SDL_snprintf(cl_, sizeof cl_, "%d ACS  %d TEAMS", acr_gen1_battle_fighters(&battle), it_.teams);
                        ic_.card_line = cl_;
                    }
                }
                fight_intro_draw(g_vw, intro_t_ + (float)ACR_GEN1_INTRO_MS, &ic_);
            } else if (!round_over && live_ms < ACR_GEN1_READY_MS + ACR_GEN1_GO_MS && !(g_rogue_fight == 6 && g_title_movie))
                battle_hud_start_word(g_vw, g_hud_frame, live_ms < ACR_GEN1_READY_MS);
            /* The end banner (docs/CHANGELOG.md, 2026-12-17): since the fight ended. */
            static Uint64 s_end_t0;
            if (!round_over) s_end_t0 = 0;
            else if (!s_end_t0) s_end_t0 = SDL_GetTicks();
            const int end_ms_ = round_over ? (int)SDL_min(SDL_GetTicks() - s_end_t0, (Uint64)600000) : -1;
            /* The end camera (end_cam.h) shows the ACs behind the band: it clears once the word is in. */
            battle_hud_end_banner_shade(round_over && end_cam_on(g_settings.visuals) && g_rogue_fight != 3 && !g_rank
                                        ? 150 - SDL_clamp((end_ms_ - 500) / 6, 0, 105) : 150);
            /* A mission of ours or the disc's, flown alone or split: its result over the fade to black. */
            if (round_over && g_rogue_fight == 3 && !g_party && !fcam_hides_hud() &&
                (battle.mission.result == ACR_GEN1_MISSION_DONE || battle.mission.result == ACR_GEN1_MISSION_FAILED)) {
                const int ok_ = battle.mission.result == ACR_GEN1_MISSION_DONE;
                battle_hud_end_banner(g_vw, 176, 64, ok_ ? "MISSION ACCOMPLISHED" : "MISSION FAILED", end_ms_,
                                      ok_ ? 120 : 255, ok_ ? 230 : 80, ok_ ? 255 : 60);
            }
            /* Round over: each player's own result in their own view. */
            if (round_over && g_rogue_fight != 3 && g_rogue_fight != 6 && !fcam_hides_hud()) {   /* (missions: no words, the fade to black instead; the title's films, a replay: none) */
                const int won = round_result == 1 + acr_gen1_battle_team(&battle, view), draw = round_result == 3;
                battle_hud_end_banner(g_vw, 128, 148, NULL, end_ms_, draw ? 240 : won ? 120 : 255, draw ? 240 : won ? 230 : 80, draw ? 240 : won ? 255 : 60);
                battle_hud_word(g_vw, g_hud_frame, draw ? BATTLE_HUD_DRAW : won ? BATTLE_HUD_WIN : BATTLE_HUD_LOSE, 70,
                                draw ? 240 : won ? 120 : 255, draw ? 240 : won ? 230 : 80, draw ? 240 : won ? 255 : 60);
            } else if (round_over && g_party) {
                /* A big match's mission (co-op or versus): each side's own result. Team 0
                 * flies the mission; team 1 (a versus mission's other side) wins when it
                 * fails. The way out is Esc. */
                const int team_ = acr_gen1_battle_team(&battle, view);
                const int won = round_result == 1 + team_, draw = round_result == 3;
                /* An Uplink Hack (2026-12-13): the attackers stopped the hack, or it got done. */
                const int up_ = battle.mission.spec && battle.mission.spec->uplink_on;
                const char *w_ = draw ? "DRAW" : team_ == 0 ? (won ? "MISSION ACCOMPLISHED" : "MISSION FAILED")
                               : up_ ? (won ? "HACK STOPPED" : "HACK COMPLETED")
                                     : (won ? "YOU STOPPED THEM" : "THEY GOT THROUGH");
                battle_hud_text(g_vw, g_hud_frame, 0, 160.0f - 3.0f * (float)SDL_strlen(w_), 70, w_, 1,
                                draw ? 240 : won ? 120 : 255, draw ? 240 : won ? 230 : 80, draw ? 240 : won ? 255 : 60);
                battle_hud_text(g_vw, g_hud_frame, 0, 160.0f - 2.0f * 10.0f, 92, "ESC: LEAVE", 0, 200, 200, 200);
            }
        }
        if (GEN2_ON() && !two_players && !g_net && !g_rogue_fight) {
            /* [Gen 2] readout (no keyboard needed, e.g. handhelds): the opponent's
             * AC2 motion and state, and the frame rate. */
            static Uint64 fps_t0;
            static int fps_frames, fps_shown;
            const Uint64 fps_now = SDL_GetTicksNS();
            ++fps_frames;
            if (!fps_t0) fps_t0 = fps_now;
            if (fps_now - fps_t0 >= 1000000000ull) { fps_shown = fps_frames; fps_frames = 0; fps_t0 = fps_now; }
            char st[96], ln[160];
            gen2_ac_status(g_gen2, st, sizeof st);
            SDL_snprintf(ln, sizeof ln, "GEN2 %s  %s  ST %d  %.0f KM/H  FPS %d", gen2_roster_name(gen2_roster_selected()), st,
                         g_gen2_link_live ? g_gen2_link.ac.state : -1,
                         g_gen2_link_live ? (double)acr_gen2_link_kmh(&g_gen2_link) : 0.0, fps_shown);
            acr_hud_rect(12, g_vh - 22, g_vw - 24, 12, 0, 0, 0, 160, 1);
            TEXT(16, g_vh - 20, ln);
        }
        if (show_help && !two_players) {
            acr_hud_rect(12, 22, g_vw - 24, 128, 0, 0, 0, 160, 1);
            TEXT(20, 28, "MOVE: STICK/DPAD UP-DOWN  TURN: LEFT-RIGHT");
            TEXT(20, 40, "STRAFE: LB/RB  BOOST: A (NO DIRECTION = RISE)  LOOK UP/DOWN: LT/RT, BOTH = LEVEL (PGUP/PGDN)");
            TEXT(20, 52, "FIRE: X (F)  SWITCH WEAPON: Y (TAB)  BLADE: B (V)  SWITCH TARGET: BACK TAP (X)");
            if (g_direct_test) {
                TEXT(20, 64, "BACK+X/Y/B/RB (B/G/C/L): BOOSTER/GENERATOR/BACK WEAPON/LEGS");
                TEXT(20, 76, "START/R: RESET  F1: HIDE HELP  F5: ANIM SMOOTH/STEPPED  F9: HUD 4:3/WIDE  ESC: QUIT");
            } else {
                TEXT(20, 64, "BACK+START (ESC): BACK TO THE GARAGE");
                TEXT(20, 76, "START/R: RESET  F1: HIDE HELP  F9: HUD 4:3/WIDE  (KEYS 1-9 = F1-F9)");
            }
            TEXT(20, 88, "BACK+A (H): HUMAN PLUS  (T): STEP RATE");
            TEXT(20, 100, "BACK+LB (F2): TWO PLAYERS  BACK+R3 (F3): LANDING PAUSE GUESS/ANIMATION");
            TEXT(20, 112, "BACK+UP (F4): OPPONENT STILL / AI PRESETS  BACK+DOWN (F6): AI VS AI (WATCH)");
            if (ACR_GEN2 && g_gen2_menu) TEXT(20, 184, "BACK+RB / BACK+X ( ] / [ ): NEXT / PREVIOUS AC2 OPPONENT");
            if (ACR_GEN2) TEXT(20, 148, !GEN2_ON() ? "BACK+L3 (F10) OR SETTINGS > TEST OPPONENT: GEN 2 TEST AC"
                          : g_gen2 ? "BACK+L3 (F10): GEN 2 AC ON (AC2 MOVEMENT, ENERGY, AP, HITS, HEAT AND WEAPON)"
                                   : "BACK+L3 (F10): NO GEN 2 TEST AC MODEL (RE-IMPORT AN ARMORED CORE 2 DISC)");
            if (GEN2_ON() && g_gen2_link_live) {
                char line[96];
                const acr_gen2_ac *ga = &g_gen2_link.ac;
                SDL_snprintf(line, sizeof line, "GEN 2 MOVEMENT (AC2): STATE %d  %.1f KM/H  EN %d/%d  (F12): OVERBOOST",
                             ga->state, (double)acr_gen2_link_kmh(&g_gen2_link), (int)ga->energy, (int)g_gen2_link.stats.boost_max);
                TEXT(20, 172, line);
            }
            if (GEN2_ON() && g_gen2) {
                char line[96];
                SDL_snprintf(line, sizeof line, "(F11): GEN 2 MOTION %s %s", gen2_ac_forced(g_gen2) ? "LOCKED" : "AUTO",
                             gen2_ac_clip_name(g_gen2));
                for (char *q = line; *q; ++q) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
                TEXT(20, 160, line);
            }
            if (g_stage.ok) TEXT(20, 136, g_test_boundary ? "BACK+RIGHT (F8): TEST BOUNDARY ON (1,500 PAST THE STARTS)"
                                          : g_stage.own_bounds ? "BACK+RIGHT (F8): TEST BOUNDARY OFF (THE STAGE'S OWN AREA)"
                                                               : "BACK+RIGHT (F8): TEST BOUNDARY OFF (NO OUT OF AREA HERE)");
            TEXT(20, 124, g_stage.ok ? "BACK+LEFT (F7): GREEN SILO / OCEAN PLATFORM / MISSION MAPS 11, 6 / OPEN FLOOR"
                                     : "BACK+LEFT (F7): ARENA STAGE (RE-IMPORT THE DISC FOR STAGES)");
        }
        if (dual && vi == 1) {   /* player 2's screen done: show it, back to this window */
            shot2_maybe(pw2_, ph2_, (SDL_GetTicksNS() - start_ns) / 1000000);   /* testing: ACR_SHOT2 */
            SDL_GL_SwapWindow(g_window2);
            SDL_GL_MakeCurrent(window, gl);
            acr_render_begin(pw, ph_main, 18, 22, 28);
        }
        }
        /* Whole-screen HUD: the split line and the result. */
        const float full_w = acr_render_hud(0, 0, pw, ph);
        if (two_players || g_ai_mode) {
            if (quad_) {                                                             /* four: both lines */
                acr_hud_rect(0, 239, full_w, 2, 0, 0, 0, 255, 1);
                acr_hud_rect(full_w / 2.0f - 1, 0, 2, 480, 0, 0, 0, 255, 1);
            } else if (two_players && !g_net && split_only < 0 && !dual) {
                if (split_stacked(pw, ph)) acr_hud_rect(0, 239, full_w, 2, 0, 0, 0, 255, 1);   /* stacked: across the middle */
                else acr_hud_rect(full_w / 2.0f - 1, 0, 2, 480, 0, 0, 0, 255, 1);
            }
        }
        if (g_rogue_fight == 1 && g_rogue_banner[0][0] && !round_over && live_ms >= 0 && live_ms < 6000) {
            /* Rogue Arena variety: the elite / condition banner for the
             * fight's first seconds (big enough for a 480-line CRT). */
            for (int l_ = 0; l_ < 2 && g_rogue_banner[l_][0]; ++l_) {
                const float nw = (float)SDL_strlen(g_rogue_banner[l_]) * 8.5f + 16, by = 34.0f + 22.0f * (float)l_;
                acr_hud_rect(full_w / 2 - nw / 2, by, nw, 18, 10, 14, 20, 220, 1);
                acr_hud_text(full_w / 2 - nw / 2 + 8, by + 5, g_rogue_banner[l_], 255, 200, 80);
            }
        }
        if (g_split_note[0] && SDL_GetTicks() < g_split_note_until) {   /* split screen: someone is leaving / left */
            const float nw = (float)SDL_strlen(g_split_note) * 8.5f + 16;
            acr_hud_rect(full_w / 2 - nw / 2, 150, nw, 18, 10, 14, 20, 220, 1);
            acr_hud_text(full_w / 2 - nw / 2 + 8, 155, g_split_note, 255, 220, 120);
        }
        /* The opponent's name in yellow over the top of the screen (Arena / Rogue
         * Arena: its AC; AC TEST: "OPPONENT: AI ..."; Gen 2 test: its pilot) was
         * taken out (owner, 2026-12-13: "We don't need the yellow text on screen
         * with the enemy AC name or pilot name", "It can be removed altogether").
         * Way back: docs/CHANGELOG.md 2026-12-13. */
        if ((g_rogue_fight == 3 || battle.mission.run.on) && !round_over && SDL_GetTicks() < g_radio_until &&
            !((g_mintro.on || g_bintro.on) && live_ms < 0)) {   /* a mission's radio (not over the squad intro's titles) */
            /* Long lines (the spec missions' radio) split at a space near the middle. */
            const size_t len_ = SDL_strlen(g_radio);
            if (len_ <= 72) battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)len_, 196, g_radio, 0, 140, 230, 255);
            else {
                char a_[200];
                size_t cut_ = len_ / 2;
                while (cut_ < len_ && g_radio[cut_] != ' ') ++cut_;
                SDL_memcpy(a_, g_radio, cut_);
                a_[cut_] = 0;
                const char *b_ = g_radio + cut_ + (cut_ < len_);
                battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(a_), 188, a_, 0, 140, 230, 255);
                battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(b_), 198, b_, 0, 140, 230, 255);
            }
        }
        if (g_rogue_fight && !round_over && SDL_GetTicks() < give_up_until)
            battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * 29.0f, 180, "ESC AGAIN: GIVE UP (A LOSS)", 0, 255, 90, 70);
        if (mode == 1 && g_rogue_fight == 3 && tutorial_on() && !round_over && !g_paused) tutorial_draw(full_w);
        if (g_paused && mode == 1 && !fcam_photo_on()) {   /* the pause menu */
            acr_hud_rect(0, 0, full_w, 480, 0, 0, 0, 150, 1);
            battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * 6.0f, 92, "PAUSED", 1, 255, 255, 255);
            const char *quit = g_rogue_fight == 3 ? (tutorial_on() ? "LEAVE TRAINING" : "ABORT MISSION") : g_rogue_fight ? "GIVE UP (A LOSS)" : "QUIT";
            const char *items[3] = { "RESUME", "PHOTO MODE", quit };
            for (int q = 0; q < 3; ++q) {
                char row[48];
                SDL_snprintf(row, sizeof row, "%s %s", g_pause_sel == q ? ">" : " ", items[q]);
                const int on = g_pause_sel == q;
                battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(row), 120.0f + 14.0f * (float)q, row, 0,
                                on ? 255 : 150, on ? 220 : 170, on ? 120 : 180);
            }
            battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * 30.0f, 172, "A / ENTER: CHOOSE  START / ESC: BACK", 0, 140, 160, 170);
        }
        if (mode == 1 && g_rogue_fight == 6) {   /* the title's films: the movie's bars and words, or DEMO (title.h) */
            const float ft_ = g_title_film_ms ? (float)(SDL_GetTicks() - g_title_film_ms) : 0.0f;
            if (g_title_movie) title_movie_draw(full_w, ft_, g_title_name[0], g_title_name[1], g_stage_on ? g_stage.name : "");
            else title_demo_draw(full_w, ft_, g_title_name[0], g_title_name[1], g_stage_on ? g_stage.name : "");
        }
        if (round_over && g_rogue_fight != 3 && g_rogue_fight != 6 && !fcam_hides_hud()) {   /* (a replay: not over its picture) */
            /* The result itself is in each player's view; here, how it ended. */
            /* Only when a clock actually ran out (2026-12-01: fights with no
             * time limit - Arena, Rogue Arena, online co-op - start at 0 ms
             * and showed TIME UP under every result). Online: the match's own flag. */
            const int time_up = g_party ? (int)party_hr.cur.time_up : g_net ? (int)net_rb.cur.time_up : g_round_clock && round_ms <= 0 && (two_players || g_ai_mode);
            int out = 0;
            for (int j = 0; j < acr_gen1_battle_fighters(&battle); ++j) out |= acr_gen1_battle_out_of_area(&battle, j) == 2;
            /* A map's script decides by its objective: the game's own words. */
            const char *why = battle.mission.result == ACR_GEN1_MISSION_FAILED ? "MISSION FAILED"
                            : battle.mission.result == ACR_GEN1_MISSION_DONE   ? "MISSION ACCOMPLISHED"
                            : out ? "OUT OF AREA" : "KNOCKED OUT";
            if (time_up) battle_hud_word(full_w, g_hud_frame, BATTLE_HUD_TIME_UP, 140, 255, 230, 120);
            else battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 3.0f * (float)SDL_strlen(why), 140, why, 1, 255, 230, 120);
            {
                char next[48];
                if (g_party) {   /* a big match: which team took the round */
                    const int w_ = acr_gen1_battle_winner(&battle, time_up);
                    if (w_ == ACR_GEN1_DRAW) SDL_snprintf(next, sizeof next, "ROUND %d  DRAW", (int)party_hr.cur.round);
                    else if (w_ >= 0) SDL_snprintf(next, sizeof next, "ROUND %d  TEAM %d WINS%s", (int)party_hr.cur.round, w_ + 1,
                                                   w_ == acr_gen1_battle_team(&battle, net_info.local) ? " (YOURS)" : "");
                    else SDL_snprintf(next, sizeof next, "ROUND %d", (int)party_hr.cur.round);
                }
                else if (g_net) SDL_snprintf(next, sizeof next, "ROUND %d  %d - %d", (int)net_rb.cur.round, (int)net_rb.cur.wins[0],
                                        (int)net_rb.cur.wins[1]);
                else SDL_snprintf(next, sizeof next, "%s", result_locked ? "" : g_rogue_fight ? "ENTER TO GO ON" : "START TO RESET");
                battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(next), 152 + (time_up ? 54 : 0), next, 0,
                                255, 230, 120);
            }
        }
        if (g_party) {
            /* A big match: who is who, and how the connection is doing. */
            char line[160];
            int left_ = 0;
            for (int k = 1; k < party_hr.players; ++k) left_ += party_hr.gone >> k & 1;
            const uint32_t late_ = party_hr.local ? (uint32_t)(party_hr.target256 / 256) : party_hr.late;
            SDL_snprintf(line, sizeof line, "BIG MATCH  P%d OF %d  %s  %s %u  CHECKS %u", net_info.local + 1, party_hr.players,
                         party_hr.local ? "GUEST" : "HOST", party_hr.local ? "LEAD" : "LATE", late_, party_hr.checks_ok);
            if (fcam_spectate_on()) acr_hud_fade(1.0f);   /* (spectating hides the HUD: not these) */
            if (show_help && !fcam_spectate_on()) battle_hud_text(full_w, g_hud_frame, 0, 4, 4, line, 0, 160, 200, 255);
            const char *alert = NULL;
            if (net_lost == 2) alert = "THE HOST LEFT  (ESC: QUIT)";
            else if (net_lost) alert = "CONNECTION LOST  (ESC: QUIT)";
            else if (acr_hr_desync(&party_hr)) alert = "OUT OF STEP WITH THE HOST (DESYNC)";
            else if (party_hr.local && party_hr.frame >= party_hr.have_next + ACR_HR_WINDOW) alert = "WAITING FOR THE HOST...";
            if (alert) battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(alert), 100, alert, 0, 255, 90, 70);
            if (left_ && !alert) {
                SDL_snprintf(line, sizeof line, "%d LEFT: THE AI FLIES THEM", left_);
                battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(line), fcam_spectate_on() ? 208 : 226, line, 0, 160, 200, 255);
            }
        } else if (g_net) {
            /* Online: who is who, and how the connection is doing. */
            char line[160];
            SDL_snprintf(line, sizeof line, "ONLINE  P%d %s  PING %d MS  DELAY %d  FIXES %u (DEEPEST %u)",
                         net_info.local + 1, g_net_host ? "HOST" : "GUEST", net_link_ping_ms(net), net_info.delay,
                         net_rb.rollbacks, net_rb.deepest);
            if (show_help) battle_hud_text(full_w, g_hud_frame, 0, 4, 4, line, 0, 160, 200, 255);
            const char *alert = NULL;
            if (net_lost == 2) alert = hub_linked ? "THE OTHER PLAYER LEFT. BACK TO THE HUB..." : "THE OTHER PLAYER LEFT  (ESC: QUIT)";
            else if (net_lost) alert = "CONNECTION LOST  (ESC: QUIT)";
            else if (acr_rb_desync(&net_rb)) alert = "OUT OF STEP WITH THE OTHER PC (DESYNC)";
            else if (net_link_quiet_ms(net, SDL_GetTicks()) > 1000 || (net_wait_since && SDL_GetTicks() - net_wait_since > 330))
                alert = "WAITING FOR THE OTHER PLAYER...";
            if (alert) battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(alert), 100, alert, 0, 255, 90, 70);
            if (acr_rb_desync(&net_rb)) {
                SDL_snprintf(line, sizeof line, "FIRST DIFFERENT AT STEP %u", acr_rb_desync(&net_rb) - 1);
                battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(line), 110, line, 0, 255, 90, 70);
                for (int r = 0; r < 2; ++r)   /* what differs (desync report), once both sides' have come in */
                    if (g_sect.on && g_sect.text[r][0])
                        battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(g_sect.text[r]), 120 + 10 * (float)r,
                                        g_sect.text[r], 0, 255, 200, 70);
            }
        }
        /* The replay viewer and photo mode: their words over the picture; after a
         * round, the way in. */
        if (fcam_hides_hud()) {
            acr_hud_fade(1.0f);
            const int fl_ = fcam_follow();
            char fname_[48] = "";
            if (fcam_replay_on() && fl_ >= 0 && fl_ < ACR_GEN1_MAX_FIGHTERS)
                SDL_snprintf(fname_, sizeof fname_, "%s", g_intro_ac[fl_][0] ? g_intro_ac[fl_] : fl_ == 0 ? g_hangar.ac_name : "");
            for (char *c_ = fname_; *c_; ++c_) *c_ = (char)SDL_toupper((unsigned char)*c_);
            if (fcam_spectate_on() && fl_ >= 0 && fl_ < acr_gen1_battle_fighters(&battle)) {   /* the pilot watched, and their AP */
                const char *nm_ = fl_ < pinfo.players ? (pinfo.pilot[fl_][0] ? pinfo.pilot[fl_] : pinfo.name[fl_])
                                : fl_ < g_party_side && fl_ - pinfo.players < 4 ? g_party_wing_name[fl_ - pinfo.players] : "";
                char n2_[24];
                SDL_strlcpy(n2_, nm_, sizeof n2_);
                if (!n2_[0]) SDL_snprintf(n2_, sizeof n2_, "AI %d", fl_ + 1);
                for (char *c_ = n2_; *c_; ++c_) *c_ = (char)SDL_toupper((unsigned char)*c_);
                SDL_snprintf(fname_, sizeof fname_, "%s  AP %d", n2_, (int)battle.f[fl_].ap);
            }
            if (!fname_[0]) SDL_snprintf(fname_, sizeof fname_, "AC %d", fl_ + 1);
            fcam_draw(full_w, g_hud_frame, fr_play_pos(), fr_first(), fr_steps(), battle.step_ms, pads[0] != NULL || pads[1] != NULL, fname_);
        } else if (round_over && !g_net && !g_party && !g_rank && g_rogue_fight != 6 && fr_steps() > 0 && !result_locked && !g_paused) {
            const int pad_ = pads[0] != NULL || pads[1] != NULL;
            const char *w_ = pad_ ? "Y: WATCH REPLAY" : "TAB: WATCH REPLAY";
            battle_hud_text(full_w, g_hud_frame, 0, 160.0f - 2.0f * (float)SDL_strlen(w_), 176, w_, 0, 150, 220, 255);
        }
        #undef TEXT
    present:;
        if (mode != MODE_FIGHT) g_was_fight = 0;
        {   /* screen changes: a fade between menus, the loading card before a fight (ui_style.c) */
            static int shown_mode_one = -1;
            if (!g_hubs2) hub2_shown_mode = shown_mode_one;   /* (two hubs: each player's own, HUB2_TAKE) */
            #define shown_mode hub2_shown_mode
            const Uint64 tnow = SDL_GetTicks();
            const int screen_ = mode * 100 + (mode == 0 ? gui.screen : 0);   /* the garage's own pages too */
            if (screen_ != shown_mode) {
                int card_ = mode == MODE_FIGHT ? 1 : shown_mode / 100 == MODE_FIGHT ? 2 : 0;
                if (card_) { music_stop(); ambience_stop(); }   /* the stage's loop (Ocean Platform's water) too */
                if (card_ == 2) {
                    /* The card back to the menus is where the fight is put away
                     * (owner, 2026-11-30: "loading screens ... need to do what they're
                     * supposed to do"). Each menu fight sets these again when it starts;
                     * left over, they carried into the next fight or AC TEST. Session
                     * state (split screen, the co-op link, the stage itself: AC TEST
                     * loads its own, g_test_stage) stays. */
                    g_rogue_fight = 0;
                    for (int k_ = 0; k_ < ACR_GEN1_MAX_FIGHTERS; ++k_) g_paint_on[k_] = 0;
                    memset(g_fight_emblem, 0, sizeof g_fight_emblem);
                    memset(&battle.mission, 0, sizeof battle.mission);
                    g_mission_units.objects = 0;
                    g_radio_until = 0;
                    g_round_start_ms = ROUND_MS; g_round_clock = 1;
                }
                if (card_ == 1 && arena_take_quick()) card_ = -1;   /* arena RETRY / NEXT: straight in (2026-11-30) */
                if (card_ == 0 && mode == 0 && g_hub_open_next && !g_hubs2) {   /* back home after a mission */
                    card_ = 3;
                    SDL_Log("missions: back to the main menu, the hub opens");
                }
                g_hub_open_next = 0;
                if (shown_mode != -1 && card_ >= 0 && !(g_hubs2 && !card_))   /* the card both ways between the hub and a fight */
                    ui_transition_start(card_, tnow);   /* every loading card stops the music (owner, 2026-11-30) */
                shown_mode = screen_;   /* (two hubs: no fade between menu pages, it would cover both players) */
            }
            #undef shown_mode
            if (!g_hubs2) shown_mode_one = hub2_shown_mode;
            /* Fight music once the card is down: one of the disc's ten VS / Arena
             * songs. Missions stay silent for now (the disc gives most none). */
            static int fight_song_done = 0;
            if (g_fight_song_again) { g_fight_song_again = 0; fight_song_done = 0; }
            if (mode != MODE_FIGHT) fight_song_done = 0;
            else if (!fight_song_done && !ui_transition_holding(tnow)) {
                fight_song_done = 1;
                if (g_rogue_fight == 2 && arena_fight_song() >= 0) music_play(arena_fight_song());
                else if (g_rogue_fight != 3) music_play(music_fight_song(SDL_rand_bits()));
                else if (missions_music() >= 0) {   /* a mission file's song (C2: the giant tank's) */
                    SDL_Log("missions: song %d", missions_music());
                    music_play(missions_music());
                }
                if (g_stage_on) ambience_start(g_stage_id);
            }
            /* Victory or loss: the song fades out and the stage's own sound
             * carries on alone, as in the game (owner, 2026-11-30). */
            if (mode == MODE_FIGHT && round_over && music_playing() >= 0 && music_playing() != MUSIC_MENU)
                music_fade_out(2000);
            music_tick();
            /* Every menu screen (garage, hub, arena list, ...) plays the disc's
             * menu song once the fade is done, as the game does at its menus
             * (menu_song.c). It carries on across menu pages; a fight's card
             * stops it and it starts again from the top afterwards. */
            if (mode != MODE_FIGHT && !ui_transition_holding(tnow) && music_playing() < 0)
                music_play_menu();
            int tpw = 0, tph = 0;
            SDL_GetWindowSizeInPixels(window, &tpw, &tph);
            if (tpw > 0 && tph > 0 && mode != MODE_FIGHT) {   /* step 4: the VERSUS picker, partner notices */
                stage_preview_set_screen(tpw, tph);
                if (mode == 0) vs_pick_draw(&vpick, acr_render_hud(0, 0, tpw, tph));
                partner_notice_draw(acr_render_hud(0, 0, tpw, tph));
            }
            if (g_hubs2 && g_hub_pane[2] > 0 && g_window2) {
                /* Two hubs on two screens: this player's window is drawn; keep its
                 * picture and show it; the other window gets its player's last one. */
                acr_render_pane_save(g_hub_side);
                acr_render_pane(0, 0, 0, 0, 0, 0);
                g_hub_pane[2] = 0;
                const Uint64 el_ = (SDL_GetTicksNS() - start_ns) / 1000000;
                int ow_ = 0, oh_ = 0;
                if (g_hub_side == 1) {   /* player 2's done: theirs to their screen, player 1's again in the main window */
                    SDL_GetWindowSizeInPixels(g_window2, &ow_, &oh_);
                    acr_render_size(ow_, oh_);
                    acr_render_pane_show(1, 0, 0, ow_, oh_);   /* (from the kept picture, as every other frame: see below) */
                    shot2_maybe(ow_, oh_, el_);
                    SDL_GL_SwapWindow(g_window2);
                    SDL_GL_MakeCurrent(window, gl);
                    SDL_GetWindowSizeInPixels(window, &ow_, &oh_);
                    acr_render_begin(ow_, oh_, 11, 12, 14);
                    acr_render_pane_show(0, 0, 0, ow_, oh_);
                } else {                 /* player 1's done: player 2's last picture on their screen */
                    SDL_GetWindowSizeInPixels(window, &ow_, &oh_);
                    acr_render_size(ow_, oh_);
                    acr_render_pane_show(0, 0, 0, ow_, oh_);   /* (kept picture: no shimmer between frames) */
                    SDL_GL_MakeCurrent(g_window2, gl);
                    SDL_GetWindowSizeInPixels(g_window2, &ow_, &oh_);
                    acr_render_begin(ow_, oh_, 11, 12, 14);
                    acr_render_pane_show(1, 0, 0, ow_, oh_);
                    shot2_maybe(ow_, oh_, el_);
                    SDL_GL_SwapWindow(g_window2);
                    SDL_GL_MakeCurrent(window, gl);
                }
                SDL_GetWindowSizeInPixels(window, &tpw, &tph);
            } else if (g_hubs2 && g_hub_pane[2] > 0) {
                /* Two hubs: this player's pane is drawn; keep its picture, show
                 * the other player's last one beside it, name the panes. */
                int ww_ = 0, wh_ = 0, o_[4];
                acr_render_pane_save(g_hub_side);
                acr_render_pane(0, 0, 0, 0, 0, 0);
                g_hub_pane[2] = 0;
                SDL_GetWindowSizeInPixels(window, &ww_, &wh_);   /* (the real window again) */
                acr_render_size(ww_, wh_);
                /* Both panes from their kept pictures: with multisampling the copy
                 * can come out softer than the live drawing, and the live side
                 * changes every frame, so each pane shimmered ("dimmer"). */
                if (split_stacked(ww_, wh_)) {
                    /* Stacked: player 1's pane on top, player 2's below; the
                     * spare room above, below and at the sides filled, the
                     * names in it when there is room. */
                    int r_[2][4];
                    hub2_pane_rect(0, ww_, wh_, r_[0]);
                    hub2_pane_rect(1, ww_, wh_, r_[1]);
                    acr_render_pane_show(0, r_[0][0], r_[0][1], r_[0][2], r_[0][3]);
                    acr_render_pane_show(1, r_[1][0], r_[1][1], r_[1][2], r_[1][3]);
                    const int top_ = r_[0][1], bot_y_ = r_[1][1] + r_[1][3];
                    for (int sd_ = 0; sd_ < 2; ++sd_) {
                        if (r_[0][0] > 0) {   /* the sides (a window wider than 2:3) */
                            const float cw_ = acr_render_hud(sd_ ? r_[0][0] + r_[0][2] : 0, 0, r_[0][0], wh_);
                            acr_hud_rect(0, 0, cw_, 480, 0x0b, 0x0c, 0x0e, 255, 1);
                        }
                        const int by_ = sd_ ? bot_y_ : 0, bh_ = sd_ ? wh_ - bot_y_ : top_;
                        if (bh_ < 1) continue;
                        const float bw_ = acr_render_hud(0, by_, ww_, bh_);
                        acr_hud_rect(0, 0, bw_, 480, 0x0b, 0x0c, 0x0e, 255, 1);
                        if (bh_ < 24) continue;   /* too thin to read */
                        char t_[64];
                        const char *nm_ = sd_ == g_hub_side ? g_hangar.pilot_name : g_hangar2.pilot_name;
                        SDL_snprintf(t_, sizeof t_, "PLAYER %d  %s", sd_ + 1, nm_);
                        const float ts_ = 480.0f * SDL_min(0.4f, 32.0f / (float)bh_);   /* about 32 pixels at most */
                        acr_hud_text_size(bw_ * 0.5f - (float)SDL_strlen(t_) * ts_ * 0.5f, 140, t_, ts_, 0xf1, 0xe6, 0xc8, 255);
                    }
                    tpw = ww_; tph = wh_;
                    goto hub2_bars_done;
                }
                hub2_pane_rect(g_hub_side, ww_, wh_, o_);
                acr_render_pane_show(g_hub_side, o_[0], o_[1], o_[2], o_[3]);
                hub2_pane_rect(1 - g_hub_side, ww_, wh_, o_);
                acr_render_pane_show(1 - g_hub_side, o_[0], o_[1], o_[2], o_[3]);
                for (int bar_ = 0; bar_ < 2 && o_[1] >= 16; ++bar_) {   /* the bars above and below (a window wider than 8:3 has none) */
                    const float bw_ = acr_render_hud(0, bar_ ? o_[1] + o_[3] : 0, ww_, o_[1]);
                    acr_hud_rect(0, 0, bw_, 480, 0x0b, 0x0c, 0x0e, 255, 1);
                    const float ts_ = 64;
                    if (bar_) {
                        const char *t_ = "MULTIPLAYER > DISCONNECT: END SPLIT SCREEN";
                        acr_hud_text_size(bw_ * 0.5f - (float)SDL_strlen(t_) * ts_ * 0.375f, 60, t_, ts_ * 0.75f, 0x8f, 0x8a, 0x80, 255);
                        continue;
                    }
                    for (int sd_ = 0; sd_ < 2; ++sd_) {
                        char t_[64];
                        const char *nm_ = sd_ == g_hub_side ? g_hangar.pilot_name : g_hangar2.pilot_name;
                        SDL_snprintf(t_, sizeof t_, "PLAYER %d  %s", sd_ + 1, nm_);
                        acr_hud_text_size(bw_ * (0.25f + 0.5f * (float)sd_) - (float)SDL_strlen(t_) * ts_ * 0.5f, 330, t_, ts_,
                                          0xf1, 0xe6, 0xc8, 255);
                    }
                }
                tpw = ww_; tph = wh_;
            hub2_bars_done:;
            }
            if (g_mfade.on && (mode != MODE_FIGHT || !battle.mission.run.on || battle.mission.run.tick < g_mfade.at))
                g_mfade.on = 0;                        /* the fight (or the mission) is over */
            if (g_mfade.on && tpw > 0 && tph > 0 && !fcam_hides_hud()) {
                const float ft_ = (float)(battle.mission.run.tick - g_mfade.at) / (float)g_mfade.ticks;
                const float fa_ = ft_ >= 1.0f ? (g_mfade.in ? 0.0f : 1.0f) : g_mfade.in ? 1.0f - ft_ : ft_;
                if (fa_ <= 0.0f && g_mfade.in) g_mfade.on = 0;
                else {
                    const uint8_t fc_ = g_mfade.white ? 255 : 0;
                    acr_hud_rect(0, 0, acr_render_hud(0, 0, tpw, tph), 480, fc_, fc_, fc_, (uint8_t)(fa_ * 255.0f), 1);
                }
            }
            {   /* A mission's end: a fade to black once it is decided (no result words), then the
                 * debrief (rogue_over_at, MISSION_END_MS). Owner, 2026-12-08. */
                if (mode == MODE_FIGHT && g_rogue_fight == 3 && round_over && rogue_over_at && tpw > 0 && tph > 0 && !fcam_hides_hud()) {
                    const Uint64 since_ = SDL_GetTicks() - rogue_over_at;
                    const float k_ = since_ >= MISSION_FADE_MS ? 1.0f : (float)since_ / (float)MISSION_FADE_MS;
                    acr_hud_rect(0, 0, acr_render_hud(0, 0, tpw, tph), 480, 0, 0, 0, (uint8_t)(k_ * 255.0f), 1);
                }
            }
            if (tpw > 0 && tph > 0) ui_transition_draw(acr_render_hud(0, 0, tpw, tph), tnow);
        }
        {   /* Photo mode (fight_cam.h): this frame, drawn without its words, to a PNG */
            const int pst_ = mode == MODE_FIGHT ? fcam_photo_due() : -1;
            if (pst_ >= 0) {
                int cw_ = 0, ch_ = 0;
                SDL_GetWindowSizeInPixels(g_frame_window, &cw_, &ch_);
                uint8_t *raw_ = cw_ > 0 && ch_ > 0 ? malloc((size_t)cw_ * (size_t)ch_ * 4) : NULL;
                uint8_t *img_ = NULL;
                int iw_ = 0, ih_ = 0, ok_ = 0;
                char name_[64] = "";
                if (raw_) acr_render_read(cw_, ch_, raw_);
                if (raw_ && photo_filter(raw_, cw_, ch_, 1, pst_, &img_, &iw_, &ih_)) {
                    const size_t rawz_ = (size_t)ih_ * (1 + 4 * (size_t)iw_);
                    const size_t cap_ = 8 + 25 + 12 + 2 + rawz_ + (rawz_ + 65534) / 65535 * 5 + 4 + 12 + 64;
                    uint8_t *png_ = malloc(cap_);
                    const size_t len_ = png_ ? emblem_png_encode(img_, iw_, ih_, png_, cap_) : 0;
                    if (len_) {
                        char dir_[1024], path_[1200];
                        const char *pd_ = SDL_getenv("ACR_PHOTO_DIR");
                        if (pd_ && pd_[0]) SDL_strlcpy(dir_, pd_, sizeof dir_);
                        else {
                            char *pref_ = acr_pref_path();
                            SDL_snprintf(dir_, sizeof dir_, "%sphotos", pref_ ? pref_ : "");
                            SDL_free(pref_);
                        }
                        SDL_CreateDirectory(dir_);
                        SDL_Time now_t_ = 0;
                        SDL_DateTime dt_;
                        SDL_zero(dt_);
                        SDL_GetCurrentTime(&now_t_);
                        SDL_TimeToDateTime(now_t_, &dt_, true);
                        for (int try_ = 0; try_ < 50 && !ok_; ++try_) {
                            SDL_snprintf(name_, sizeof name_, try_ ? "ACR-%04d%02d%02d-%02d%02d%02d-%d.PNG" : "ACR-%04d%02d%02d-%02d%02d%02d.PNG",
                                         dt_.year, dt_.month, dt_.day, dt_.hour, dt_.minute, dt_.second, try_ + 1);
                            char lower_[64];
                            SDL_strlcpy(lower_, name_, sizeof lower_);
                            SDL_strlcpy(lower_ + SDL_strlen(lower_) - 4, ".png", 5);
                            SDL_snprintf(path_, sizeof path_, "%s/%s", dir_, lower_);
                            SDL_PathInfo pi_;
                            if (SDL_GetPathInfo(path_, &pi_)) continue;   /* (taken this second already) */
                            ok_ = SDL_SaveFile(path_, png_, len_);
                        }
                        SDL_Log("photo mode: %s %s (%s, %dx%d)", ok_ ? "saved" : "couldn't save", path_, photo_style_name(pst_), iw_, ih_);
                    }
                    free(png_);
                }
                free(img_);
                free(raw_);
                fcam_photo_saved(ok_ ? name_ : NULL);
            }
        }
        const char *shot = SDL_getenv("ACR_SHOT");
        int spw = 0, sph = 0;
        SDL_GetWindowSizeInPixels(g_frame_window, &spw, &sph);
        /* ACR_SHOT_EVERY=ms (with ACR_SHOT_SEQ): the frames that many ms apart, not in a row (the title's films) */
        static int seq_i;
        const Uint64 shot_every_ = SDL_getenv("ACR_SHOT_EVERY") ? (Uint64)SDL_atoi(SDL_getenv("ACR_SHOT_EVERY")) : 0;
        if (shot && (SDL_GetTicksNS() - start_ns) / 1000000 >=
                        (Uint64)SDL_atoi(SDL_getenv("ACR_SHOT_MS") ? SDL_getenv("ACR_SHOT_MS") : "2000") + shot_every_ * (Uint64)seq_i) {
            SDL_Surface *img = SDL_CreateSurface(spw, sph, SDL_PIXELFORMAT_RGBA32);
            uint8_t *buf = img ? malloc((size_t)spw * (size_t)sph * 4) : NULL;
            if (buf) {
                acr_render_read(spw, sph, buf);
                for (int y = 0; y < sph; ++y)      /* GL rows run bottom up */
                    memcpy((uint8_t *)img->pixels + (size_t)y * (size_t)img->pitch,
                           buf + (size_t)(sph - 1 - y) * (size_t)spw * 4, (size_t)spw * 4);
                /* ACR_SHOT_SEQ=N with a %d in ACR_SHOT: N frames in a row
                 * (the reference shots in docs/feel/projectiles.md). */
                const int seq_n = SDL_getenv("ACR_SHOT_SEQ") ? SDL_atoi(SDL_getenv("ACR_SHOT_SEQ")) : 0;
                char seq_path[1024];
                if (seq_n > 0) SDL_snprintf(seq_path, sizeof seq_path, shot, seq_i);
                SDL_SaveBMP(img, seq_n > 0 ? seq_path : shot);
                if (seq_n > 0 && ++seq_i < seq_n) running = 2;
            }
            free(buf);
            if (img) SDL_DestroySurface(img);
            if (running == 2) running = 1; else running = 0;
        }
        SDL_GL_SwapWindow(g_frame_window);
        if (g_frame_window != window) SDL_GL_MakeCurrent(window, gl);   /* (player 2's solo fight on their screen) */
        frame_pace(window);   /* FRAME RATE (and the ACR_FPS testing aid) */
    }

    if (net && g_net) {
        SDL_Log("netplay: ended at step %u, %u fixes (deepest %u steps), %u checks in step, desync at %u, ping %d ms, "
                "%u waits, %u skips, adv %d/%d",
                net_rb.frame, net_rb.rollbacks, net_rb.deepest, net_rb.checks_ok, acr_rb_desync(&net_rb),
                net_link_ping_ms(net), net_rb.waits, net_skips, net_rb.local_adv256 / 256, net_rb.remote_adv256 / 256);
    }
    if (party) {
        if (g_party) {
            SDL_Log("party: ended at step %u as player %d of %d, %u checks in step, desync at %u, %u late steps, %u steps run again, "
                    "%u packets (%u bad)", party_hr.frame, party_hr.local + 1, party_hr.players, party_hr.checks_ok,
                    acr_hr_desync(&party_hr), party_hr.late, party_hr.resims, party_hr.packets_in, party_hr.packets_bad);
            uint8_t bye[8];
            const int n = acr_hr_write_bye(&party_hr, bye, sizeof bye);
            for (int r = 0; r < 3; ++r)
                for (int k = party_hr.local ? 0 : 1; k < (party_hr.local ? 1 : party_hr.players); ++k)
                    net_party_send(party, k, bye, n, SDL_GetTicks());
        }
        net_party_close(party);
        party = NULL;
    }
    lobby_host_end();                 /* off the list now (else it drops off by itself in 45 s) */
    net_link_close(net);
    net_finder_close(finder);
    for (int k = 0; k < 2; ++k) if (pads[k]) SDL_CloseGamepad(pads[k]);
    sfx_close();
    music_close();
    ambience_close();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    free(block);
    return 0;
}
