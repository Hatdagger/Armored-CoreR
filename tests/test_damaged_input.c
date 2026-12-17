/* Damaged input (2026-12-17 audit): everything that reads bytes from outside
 * the game is fed real inputs with random damage: packets from another
 * player (rollback, lockstep, host-run, messages, invites), emblem pictures,
 * replays, shared missions, the relay's lists and the save's text. Nothing
 * may crash, read or write out of bounds, or hang. (Linux / macOS only: it
 * lists folders and uses alarm().) The run is the same every
 * time (a fixed seed), so a failure can be repeated; the "checked" CI job
 * runs it with the address and undefined-behaviour sanitizers, which is where
 * out-of-bounds reads show.
 *
 *   test_damaged_input <repo folder> [iterations] [seed]
 *
 * Found on its first runs: three endless loops and two list overruns in the
 * mission file reader (a "-" with no number; `targets` or `break_sections`
 * given twice), a read before the token list in the mission spec reader, and
 * step numbers from a packet overflowing an int. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <signal.h>
#include <unistd.h>
#include "acr_gen1_match.h"
#include "acr_hostrun.h"
#include "acr_lockstep.h"
#include "acr_rollback.h"
#include "acr_msg.h"
#include "acr_invite.h"
#include "acr_replay.h"
#include "acr_emblem_wire.h"
#include "acr_brief.h"
#include "acr_upnp.h"
#include "acr_gen1_mspec.h"
#include "acr_gen1_custom.h"
#include "acr_gen1_community.h"
#include "acr_gen1_garage.h"
#include "acr_gen1_pilot.h"
#include "acr_gen1_rank.h"
#include "acr_gen1_eac.h"
#include "acr_gen1_career.h"
#include "acr_gen1_rogue.h"
#include "acr_gen1_coop.h"

static uint64_t S = 88172645463325252ull, S_was; static long IT;
static void hung(int sig) { (void)sig; fprintf(stderr, "HUNG at iteration %ld, state %llu\n", IT, (unsigned long long)S_was); abort(); }
static uint32_t rnd(void) { S ^= S << 13; S ^= S >> 7; S ^= S << 17; return (uint32_t)(S >> 16); }

#define MAXSEED 4000
static uint8_t *seed[MAXSEED]; static int seedlen[MAXSEED], nseed;
static int group_first[16], group_n[16];
static void add_seed(const void *d, int n) { if (nseed >= MAXSEED) return; seed[nseed] = malloc(n + 1); memcpy(seed[nseed], d, n); seed[nseed][n] = 0; seedlen[nseed++] = n; }
static void add_dir(const char *dir, const char *ext) {
    DIR *d = opendir(dir); if (!d) return; struct dirent *e;
    while ((e = readdir(d))) {
        if (ext && !strstr(e->d_name, ext)) continue;
        char p[1024]; snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        FILE *f = fopen(p, "rb"); if (!f) continue;
        static char buf[1 << 20]; int n = (int)fread(buf, 1, sizeof buf - 1, f); fclose(f);
        if (n > 0) add_seed(buf, n);
    }
    closedir(d);
}
static const char *tok[] = { "\n", "=", "\"", "[", "]", ",", "-1", "99999999999", "4294967296", "-2147483648", "65536", "255", "256", "0", "%%\n", "[build]\n", "[pilot]\n", "unit = ", "ac_unit = ", "kit_", "{", "}", ":", "#rank ", "#bout ", "code=", "parts = [", "\t", "\\", "\\n", "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", "1e99", "0x7fffffff", "trigger", "wave", "stage = ", "map = " };
static uint8_t out[1 << 20];
static int mutate(int g, int text) {
    const int s = group_first[g] + (int)(rnd() % group_n[g]);
    int n = seedlen[s]; memcpy(out, seed[s], n);
    int k = 1 + rnd() % 6;
    while (k--) {
        if (n <= 0) { out[0] = (uint8_t)rnd(); n = 1; }
        const int at = rnd() % n;
        switch (rnd() % (text ? 9 : 6)) {
        case 0: out[at] = (uint8_t)rnd(); break;
        case 1: out[at] ^= 1u << (rnd() % 8); break;
        case 2: { int c = 1 + rnd() % 16; if (at + c > n) c = n - at; memmove(out + at, out + at + c, n - at - c); n -= c; break; }
        case 3: { int c = 1 + rnd() % 8; if (n + c < (int)sizeof out - 1) { memmove(out + at + c, out + at, n - at); for (int i = 0; i < c; ++i) out[at + i] = (uint8_t)rnd(); n += c; } break; }
        case 4: n = at; break;
        case 5: { static const uint8_t v[] = { 0, 0xff, 0x7f, 0x80, 1 }; int c = 1 + rnd() % 4; for (int i = 0; i < c && at + i < n; ++i) out[at + i] = v[rnd() % 5]; break; }
        case 6: case 7: { const char *t = tok[rnd() % (sizeof tok / sizeof *tok)]; int c = (int)strlen(t); if (n + c < (int)sizeof out - 1) { memmove(out + at + c, out + at, n - at); memcpy(out + at, t, c); n += c; } break; }
        case 8: { /* swap in a number */ int e = at; while (e < n && out[e] >= '0' && out[e] <= '9') ++e; if (e > at) { const char *t = tok[6 + rnd() % 8]; int c = (int)strlen(t); if (n - (e - at) + c < (int)sizeof out - 1) { memmove(out + at + c, out + e, n - e); memcpy(out + at, t, c); n += c - (e - at); } } break; }
        }
    }
    if (text && rnd() % 4 == 0) {   /* a line repeated many times (a key given twice, lists past their ends) */
        int a = rnd() % (n ? n : 1); while (a > 0 && out[a - 1] != '\n') --a; int e = a; while (e < n && out[e] != '\n') ++e; if (e < n) ++e;
        const int len = e - a, rep = 1 + rnd() % 80;
        if (len > 0 && len < 400 && n + len * rep < (int)sizeof out - 1) { memmove(out + e + len * rep, out + e, n - e); for (int k = 0; k < rep; ++k) memcpy(out + e + k * len, out + a, len); n += len * rep; }
    }
    out[n] = 0;
    if (text) for (int i = 0; i < n; ++i) if (!out[i]) out[i] = ' ';
    return n;
}

static acr_gen1_ac_def def; static acr_gen1_battle start;
static acr_gen1_match_rules rules = { .round_ms = 20000, .next_round_ms = 3000, .arena_half = 20000 };
static void setup(void) {
    memset(&def, 0, sizeof def);
    def.stats.energy_capacity = 28000; def.stats.thrust = 32; def.stats.thrust_80 = 25; def.stats.thrust_120 = 38;
    def.stats.turn_accel = 22; def.stats.turn_speed = 41;
    acr_gen1_motion_from_stats(&def.stats, &def.motion);
    def.step_rate = 60; def.gen1_rate = 22;
    memset(&start, 0, sizeof start);
    start.step_ms = 16; start.step_rate = 60; start.gen1_rate = 22;
    for (int i = 0; i < ACR_GEN1_MAX_FIGHTERS; ++i) {
        acr_gen1_fighter *f = &start.f[i];
        f->def = &def; f->intercept_shot = -1; f->swing_target = -1; f->last_missile = -1;
        acr_gen1_ac_spawn(&f->ac, &def, (i & 2) ? 1500 * 64 : 0, (i & 1) ? 2500 * 64 : 0, (i & 1) ? 2048 : 0);
        f->ap = f->ap_max = 4000; f->shell_factor = 27; f->energy_factor = 32;
        acr_gen1_weapon *w = f->weapon; memset(w, 0, sizeof f->weapon);
        w[0].kind = ACR_GEN1_GUN; strcpy(w[0].name, "RIFLE"); w[0].attack = 218; w[0].ammo = 200; w[0].range = 6100;
        w[0].lock_ms = 1; w[0].box_w = 240; w[0].box_h = 240; w[0].inner_w = 200; w[0].inner_h = 200; w[0].lock_value = 60;
        w[0].interval = 5; w[0].hold = 13; w[0].speed = 700; w[0].shots = 1;
        f->weapons = 1; f->ammo[0] = 200;
    }
}

static acr_hr *hr[3]; static acr_ls *ls[3]; static acr_rb *rb[2];
static acr_gen1_mspec *spec; static acr_gen1_custom *cus; static acr_gen1_community *com; static acr_gen1_catalog *cat;
static acr_gen1_hangar *hang; static acr_gen1_builds *builds; static acr_gen1_rogue *rog; static acr_gen1_coop *coop;
static acr_gen1_eac *eac; static acr_gen1_rank_cache *rc; static acr_career *car; static acr_gen1_sections *sec;

static void net_reset(void) {
    for (int k = 0; k < 3; ++k) { acr_hr_init(hr[k], 3, k, &start, &rules); acr_ls_init(ls[k], 3, k, 2, &start, &rules); }
    for (int k = 0; k < 2; ++k) acr_rb_init(rb[k], k, 2, &start, &rules);
}
enum { G_HR, G_LS, G_RB, G_MSG, G_INV, G_REPLAY, G_EMB, G_TEXT, G_MISSION, G_LIST };

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : ".";
    long iters = argc > 2 ? atol(argv[2]) : 60000; if (argc > 3) S = strtoull(argv[3], 0, 10);
    signal(SIGALRM, hung);
    setup();
    for (int k = 0; k < 3; ++k) { hr[k] = calloc(1, sizeof **hr); ls[k] = calloc(1, sizeof **ls); }
    for (int k = 0; k < 2; ++k) rb[k] = calloc(1, sizeof **rb);
    spec = calloc(1, sizeof *spec); cus = calloc(1, sizeof *cus); com = calloc(1, sizeof *com); cat = calloc(1, sizeof *cat);
    hang = calloc(1, sizeof *hang); builds = calloc(1, sizeof *builds); rog = calloc(1, sizeof *rog); coop = calloc(1, sizeof *coop);
    eac = calloc(64, sizeof *eac); rc = calloc(1, sizeof *rc); car = calloc(1, sizeof *car); sec = calloc(1, sizeof *sec);
    for (int c = 0; c < (int)(sizeof cat->part / sizeof cat->part[0]); ++c) for (int i = 0; i < 20; ++i) { cat->part[c][i].present = 1; cat->part[c][i].stats.present = 1; }
    net_reset();
    uint8_t pkt[4096]; int n;
    /* seeds: real packets from running sessions */
    group_first[G_HR] = nseed;
    for (int t = 0; t < 40; ++t) { for (int k = 0; k < 3; ++k) acr_hr_tick(hr[k], rnd()); for (int k = 0; k < 3; ++k) for (int to = 0; to < 3; ++to) if ((n = acr_hr_write(hr[k], to, pkt, sizeof pkt)) > 0) { add_seed(pkt, n); if (to != k) acr_hr_read(hr[to], pkt, n); } }
    group_n[G_HR] = nseed - group_first[G_HR]; group_first[G_LS] = nseed;
    for (int t = 0; t < 40; ++t) { for (int k = 0; k < 3; ++k) acr_ls_tick(ls[k], rnd()); for (int k = 0; k < 3; ++k) for (int to = 0; to < 3; ++to) if ((n = acr_ls_write(ls[k], to, pkt, sizeof pkt)) > 0) { add_seed(pkt, n); if (to != k) acr_ls_read(ls[to], pkt, n); } }
    group_n[G_LS] = nseed - group_first[G_LS]; group_first[G_RB] = nseed;
    for (int t = 0; t < 40; ++t) { for (int k = 0; k < 2; ++k) { acr_rb_tick(rb[k], rnd()); if ((n = acr_rb_write(rb[k], pkt, sizeof pkt)) > 0) { add_seed(pkt, n); acr_rb_read(rb[!k], pkt, n); } } }
    group_n[G_RB] = nseed - group_first[G_RB]; group_first[G_MSG] = nseed;
    static acr_msg ma, mb; acr_msg_init(&ma); acr_msg_init(&mb);
    { static uint8_t big[9000]; for (int i = 0; i < 9000; ++i) big[i] = (uint8_t)i; acr_msg_send(&ma, big, 9000); acr_msg_send(&ma, "hello", 5);
      for (uint64_t now = 0; now < 2000; now += 50) { while ((n = acr_msg_write(&ma, now, pkt, sizeof pkt)) > 0) { add_seed(pkt, n); acr_msg_read(&mb, pkt, n); } while ((n = acr_msg_write(&mb, now, pkt, sizeof pkt)) > 0) { add_seed(pkt, n); acr_msg_read(&ma, pkt, n); } } }
    group_n[G_MSG] = nseed - group_first[G_MSG]; group_first[G_INV] = nseed;
    static acr_invite va, vb; acr_invite_init(&va, 0); acr_invite_init(&vb, 1);
    { uint8_t m[ACR_INVITE_MSG_MAX], o[ACR_INVITE_MSG_MAX]; int ol; n = acr_invite_offer_send(&va, (acr_invite_kind)1, 3, 4, "MISSION C1", m); if (n > 0) add_seed(m, n);
      acr_invite_recv(&vb, m, n, 1, o, &ol); n = acr_invite_ready(&vb, m); if (n > 0) add_seed(m, n); acr_invite_recv(&va, m, n, 1, o, &ol); if (ol > 0) add_seed(o, ol); n = acr_invite_cancel(&va, m); if (n > 0) add_seed(m, n); }
    group_n[G_INV] = nseed - group_first[G_INV]; group_first[G_REPLAY] = nseed;
    add_seed("ACRP\1\0\0\0aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 56);
    group_n[G_REPLAY] = nseed - group_first[G_REPLAY]; group_first[G_EMB] = nseed;
    { static uint8_t rgba[128 * 128 * 4], w[ACR_EMBLEM_WIRE_MAX]; for (int i = 0; i < 128 * 128; ++i) { rgba[i * 4] = (uint8_t)((i / 7) * 40); rgba[i * 4 + 1] = (uint8_t)(i >> 6); rgba[i * 4 + 3] = 255; }
      n = acr_emblem_wire_pack(rgba, 128, 0, w, sizeof w); if (n > 0) add_seed(w, n); n = acr_emblem_wire_pack(rgba, 64, 1, w, sizeof w); if (n > 0) add_seed(w, n);
      memset(rgba, 9, sizeof rgba); n = acr_emblem_wire_pack(rgba, 64, 0, w, sizeof w); if (n > 0) add_seed(w, n); }
    group_n[G_EMB] = nseed - group_first[G_EMB]; group_first[G_TEXT] = nseed;
    { char p[512];
      static const char *const k_text[] = {
          "RANK a=ABCD-EFGH b=JKLM-NPQR wins=2:1 draws=0 ap=120:40\n",
          "#total 2\n#page 0\nABCD-EFGH\tNAME\tREQ\t170\t1\t45\t3\t9\t2\t12\tDESTROY\tSUMMARY TEXT\n",
          "MISSION BRIEFING: Destroy Cobalt Reach underground fortress squatters. Payout 48,000 C. Time 03:40. Wingman Vesper.",
          "http://192.168.1.1:5000/rootDesc.xml",
          "ACRBUILD 1\nplayer     = \"0123456789abcdef\"\n\n[build]\nid         = 42\nac_name    = \"FIRST\"\npilot_name = \"RAVEN\"\nparts      = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13]\n",
      };
      for (size_t i = 0; i < sizeof k_text / sizeof *k_text; ++i) add_seed(k_text[i], (int)strlen(k_text[i]));
      snprintf(p, sizeof p, "%s/data/community", root); add_dir(p, ".txt");
      snprintf(p, sizeof p, "%s/relay/fixtures", root); add_dir(p, ".txt"); }
    group_n[G_TEXT] = nseed - group_first[G_TEXT]; group_first[G_MISSION] = nseed;
    { char p[512];
      snprintf(p, sizeof p, "%s/data/missions/acr", root); add_dir(p, ".toml");
      snprintf(p, sizeof p, "%s/docs/missions/examples", root); add_dir(p, ".toml");
      snprintf(p, sizeof p, "%s/data/missions/moa", root); add_dir(p, ".json"); }
    group_n[G_MISSION] = nseed - group_first[G_MISSION]; group_first[G_LIST] = nseed;
    group_n[G_LIST] = nseed - group_first[G_LIST];
    if (!group_n[G_MISSION] || group_n[G_TEXT] < 6) { printf("FAIL: the repo's mission and list files weren't found under %s\n", root); return 1; }

    static uint8_t rgba[ACR_EMBLEM_WIRE_SIDE * ACR_EMBLEM_WIRE_SIDE * 4]; static uint8_t msgbuf[ACR_MSG_MAX];
    char err[256];
    /* The cases the first runs found, spelled out (each hung or overran before its fix). */
    {
        static const char *const k_hang[] = {
            "id = \"X1\"\nname = \"X\"\nmap = 4\nlock = [-]\n",
            "id = \"X1\"\nname = \"X\"\nmap = 4\ntrigger = [\"time\", - 95, 0, 0, 0, \"spawn\", 61]\n",
            "id = \"X1\"\nname = \"X\"\nmap = 4\nac_unit = [\"A\", \"B\", -, \"BALANCED\"]\n",
        };
        for (size_t i = 0; i < sizeof k_hang / sizeof *k_hang; ++i) { alarm(20); acr_gen1_custom_parse(k_hang[i], strlen(k_hang[i]), cus, err, sizeof err); }
        static char many[16384];
        int o = snprintf(many, sizeof many, "id = \"X1\"\nname = \"X\"\nmap = 4\n");
        for (int k = 0; k < 40; ++k) o += snprintf(many + o, sizeof many - (size_t)o, "targets = [5, 6, 7, 8, 9, 10, 11, 12]\nbreak_sections = [1, 2, 3, 4, 5, 6, 7, 8]\nkeep_sections = [1, 2, 3, 4, 5, 6, 7, 8]\n");
        acr_gen1_custom_parse(many, (size_t)o, cus, err, sizeof err);
        if (cus->targets > ACR_GEN1_CUSTOM_TARGETS || cus->break_secs > ACR_GEN1_CUSTOM_BREAKS || cus->keep_secs > ACR_GEN1_CUSTOM_BREAKS) { printf("FAIL: a list key given 40 times ran past its list\n"); return 1; }
        static const char *const k_json[] = { "{\"a\"}", "{\"format\":\"acg1-mission-spec/1\",\"player\"}", "{\"format\":\"acg1-mission-spec/1\"}", "{}" };
        for (size_t i = 0; i < sizeof k_json / sizeof *k_json; ++i) {
            char *t = malloc(strlen(k_json[i]) + 1);   /* (its own block, so a read past it shows) */
            memcpy(t, k_json[i], strlen(k_json[i]) + 1);
            acr_gen1_mspec_parse(t, strlen(k_json[i]), spec, err, sizeof err);
            free(t);
        }
        alarm(0);
    }
    for (long it = 0; it < iters; ++it) {
        S_was = S; IT = it;
        alarm(60);   /* an endless loop fails the test (with the state to repeat it) instead of hanging the build */
        const int g = rnd() % (G_LIST + 1);
        if (!group_n[g]) continue;
        n = mutate(g, g >= G_TEXT);
        switch (g) {
        case G_HR: { int k = rnd() % 3; acr_hr_read(hr[k], out, n); acr_hr_tick(hr[k], rnd()); acr_hr_write(hr[k], rnd() % 3, pkt, sizeof pkt); if (it % 500 == 0) net_reset(); break; }
        case G_LS: { int k = rnd() % 3; acr_ls_read(ls[k], out, n); acr_ls_tick(ls[k], rnd()); acr_ls_write(ls[k], rnd() % 3, pkt, sizeof pkt); break; }
        case G_RB: { int k = rnd() % 2; acr_rb_read(rb[k], out, n); acr_rb_tick(rb[k], rnd()); acr_rb_write(rb[k], pkt, sizeof pkt); break; }
        case G_MSG: acr_msg_read(&mb, out, n); acr_msg_recv(&mb, msgbuf, sizeof msgbuf); acr_msg_write(&mb, (uint64_t)it * 20, pkt, sizeof pkt); if (it % 300 == 0) acr_msg_init(&mb); break;
        case G_INV: { uint8_t o[ACR_INVITE_MSG_MAX]; int ol = 0; acr_invite_recv(&vb, out, n, rnd(), o, &ol); break; }
        case G_REPLAY: { acr_replay_reader rd; uint8_t *copy = malloc(n ? n : 1); memcpy(copy, out, n);
            if (acr_replay_open(&rd, copy, (uint32_t)n) == ACR_REPLAY_OK) { acr_rb_pad pads[ACR_REPLAY_TRACKS]; uint32_t h; int guard = 0; while (acr_replay_next(&rd, pads, &h) != ACR_REPLAY_EV_END && ++guard < 200000) {} }
            free(copy); break; }
        case G_EMB: { int sm; uint8_t *copy = malloc(n ? n : 1); memcpy(copy, out, n); acr_emblem_wire_unpack(copy, n, rgba, &sm); free(copy);
            static uint8_t dec[ACR_EMBLEM_WIRE_MAX]; acr_emblem_wire_b64_decode((const char *)out, n, dec, sizeof dec); break; }
        case G_TEXT: case G_LIST: case G_MISSION: {
            char *t = malloc(n + 1); memcpy(t, out, n + 1);
            if (g == G_MISSION) {
                if (acr_gen1_custom_parse(t, (size_t)n, cus, err, sizeof err)) {
                    static acr_gen1_mission_info mi; acr_gen1_custom_info(cus, &mi); acr_gen1_custom_intro(cus);
                    uint8_t parts[ACR_GEN1_SLOT_COUNT]; for (int a = 0; a < 8; ++a) acr_gen1_custom_acu_parts(cus, a, parts);
                    acr_gen1_custom_spec(cus, NULL, 0, spec, err, sizeof err);
                    acr_gen1_custom_builtin_spec(cus, spec, err, sizeof err);
                }
                acr_gen1_custom_user_add("fuzz.toml", t, (size_t)n, err, sizeof err); if (acr_gen1_custom_user_count() > 30) acr_gen1_custom_user_clear();
                acr_gen1_mspec_parse(t, (size_t)n, spec, err, sizeof err);
                acr_gen1_sections_parse(t, sec);
            } else {
                acr_gen1_community_read(com, t, rnd() & 1 ? cat : NULL);
                static acr_gen1_arena_entry ae; acr_gen1_arena_entry_read(t, &ae);
                static acr_gen1_community_record cr; acr_gen1_community_record_read(&cr, t);
                static acr_gen1_saved_build sb; acr_gen1_build_share_read(t, &sb);
                acr_gen1_builds_read(builds, t); acr_gen1_save_read(hang, t);
                static acr_gen1_pilot pl; acr_gen1_pilot_read(&pl, t, NULL);
                static acr_gen1_rec_summary rs; acr_gen1_rec_read(&rs, t);
                static acr_gen1_hub_page hp; acr_gen1_hub_parse(t, &hp);
                acr_gen1_eac_parse(t, (size_t)n, eac, 64);
                static acr_gen1_rank_result rr; acr_gen1_rank_parse_line(t, &rr);
                static acr_gen1_rank_key key; acr_gen1_rank_cache_read(rc, t, &key);
                acr_career_read(car, t); acr_gen1_rogue_read(rog, t);
                acr_gen1_coop_read(coop, t); acr_gen1_coop_state_read(coop, t); acr_gen1_coop_side_read(coop, rnd() & 1, t);
                static acr_brief br; acr_brief_parse(t, &br);
                char host[64], path[128]; int port; uint8_t ip[4]; acr_upnp_parse_url(t, host, sizeof host, &port, path, sizeof path); acr_upnp_parse_ip(t, ip);
                acr_gen1_rogue_extra_unpack(rog, (const uint8_t *)t, n > 255 ? 255 : n);
            }
            free(t); break; }
        }
    }
    printf("damaged input: %ld inputs read, no crash\n", iters);
    return 0;
}
