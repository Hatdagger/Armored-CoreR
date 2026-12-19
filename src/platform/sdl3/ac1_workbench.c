/* AC1 workbench (ac1_workbench.h, docs/AC1-WORKBENCH.md). */
#include "ac1_workbench.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "ai_pilot.h"
#include "demo_data.h"
#include "pref_path.h"
#include "stage_list.h"
#include "ui_style.h"
#include "../../gen1/acr_gen1_pilot.h"
#include "../../gen1/acr_gen1_trainer.h"
#include "../../net/acr_replay.h"
#include "../../render/acr_render.h"

/* ---- the switch: SHA-256 of the password (the password itself is never
 * in the repository) ---- */

static const uint8_t k_pass_sha[32] = {
    0xa3, 0xf0, 0x83, 0xa3, 0x6d, 0x83, 0xa2, 0x8e, 0x0c, 0xea, 0x62, 0xf0, 0xeb, 0xab, 0xee, 0x60,
    0x39, 0x84, 0x8f, 0xf7, 0x38, 0xab, 0x50, 0xe6, 0x86, 0xbd, 0x4e, 0xe8, 0x0c, 0x9a, 0x1f, 0x66,
};

typedef struct sha256 { uint32_t h[8]; uint8_t buf[64]; uint64_t bytes; size_t n; } sha256;
static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
static void sha_block(sha256 *s, const uint8_t *p) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
    };
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
        w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; ++i) {
        const uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
    for (int i = 0; i < 64; ++i) {
        const uint32_t t1 = h + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
        const uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
static void sha_init(sha256 *s) {
    static const uint32_t h0[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    SDL_zerop(s);
    SDL_memcpy(s->h, h0, sizeof h0);
}
static void sha_add(sha256 *s, const uint8_t *p, size_t n) {
    s->bytes += n;
    while (n--) {
        s->buf[s->n++] = *p++;
        if (s->n == 64) { sha_block(s, s->buf); s->n = 0; }
    }
}
static void sha_end(sha256 *s, uint8_t out[32]) {
    const uint64_t bits = s->bytes * 8;
    const uint8_t one = 0x80, zero = 0;
    sha_add(s, &one, 1);
    while (s->n != 56) sha_add(s, &zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha_add(s, len, 8);
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 4; ++j) out[i * 4 + j] = (uint8_t)(s->h[i] >> (24 - 8 * j));
}

/* SHA-256 of a whole file as 64 lowercase hex digits (the updater checks
 * downloads with it, 2026-12-19). 1 = done, 0 = could not read the file. */
int ac1wb_sha256_file(const char *path, char hex[65]) {
    SDL_IOStream *io = SDL_IOFromFile(path, "rb");
    if (!io) return 0;
    sha256 s;
    sha_init(&s);
    static uint8_t buf[1 << 16];
    size_t n;
    while ((n = SDL_ReadIO(io, buf, sizeof buf)) > 0) sha_add(&s, buf, n);
    const int ok = SDL_GetIOStatus(io) == SDL_IO_STATUS_EOF;
    SDL_CloseIO(io);
    if (!ok) return 0;
    uint8_t out[32];
    sha_end(&s, out);
    for (int i = 0; i < 32; ++i) SDL_snprintf(hex + i * 2, 3, "%02x", out[i]);
    return 1;
}

int ac1wb_password_ok(const char *text, size_t len) {
    if (!text) return 0;
    while (len && (text[0] == ' ' || text[0] == '\t' || text[0] == '\r' || text[0] == '\n')) { ++text; --len; }
    if (len >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB && (uint8_t)text[2] == 0xBF) { text += 3; len -= 3; }   /* Notepad's BOM */
    while (len && (text[len - 1] == ' ' || text[len - 1] == '\t' || text[len - 1] == '\r' || text[len - 1] == '\n')) --len;
    if (len >= 2 && text[0] == '"' && text[len - 1] == '"') { ++text; len -= 2; }
    sha256 s;
    uint8_t d[32];
    sha_init(&s);
    sha_add(&s, (const uint8_t *)text, len);
    sha_end(&s, d);
    uint8_t diff = 0;
    for (int i = 0; i < 32; ++i) diff |= (uint8_t)(d[i] ^ k_pass_sha[i]);
    return diff == 0;
}

/* ---- the Ravens ---- */

typedef struct raven {
    char pilot[32], ac[32];
    int points, portrait;   /* portrait: MENU_TIM entry (0: none) */
    char profile[256];
} raven;
static raven g_r[AC1WB_RAVENS];
static int g_have_disc;   /* the ranking came from the AC1 import (portraits, profiles) */
static int g_on;
static char g_import[1200];

/* Without the AC1 import: the names and points (in the repo's
 * docs/ARENA-AC1.md already), no portraits or profile texts. */
static const struct { const char *pilot, *ac; int points; } k_names[AC1WB_RAVENS] = {
    { "Hustler One", "Nine-Ball", 150 }, { "Losvaize", "Valkyrie", 140 }, { "Barutazaru", "Fefnir", 130 },
    { "Wolf", "Fenrir", 120 }, { "Crescent Moon", "Crescent Moon", 110 }, { "Lynx Minx", "Pretty Kitty", 100 },
    { "Nick Kawasaki", "Dragon Killer", 90 }, { "Mizuho Kamui", "Kamui mk. 17", 80 }, { "Peace Maker", "Blue Steel", 70 },
    { "White Queen", "Check Mate II", 60 }, { "Puryunu Touri", "Toufuku-go", 50 }, { "Invincible Q", "Bounty", 40 },
    { "Boss Savage", "Sledgehammer", 30 }, { "Dynamitable", "Blockbuster", 20 }, { "Falcon", "Vigilante", 10 },
};

static void str_value(const char *v, char *out, size_t cap) {   /* a TOML "..." value */
    size_t n = 0;
    if (*v == '"') ++v;
    for (; *v && *v != '"' && *v != '\n' && n + 1 < cap; ++v) {
        if (*v == '\\' && v[1]) ++v;
        out[n++] = *v;
    }
    out[n] = 0;
}

static uint32_t g_tex[AC1WB_RAVENS];
static int g_tex_tried[AC1WB_RAVENS];

static void read_ranking(void) {
    for (int i = 0; i < AC1WB_RAVENS; ++i) {
        SDL_zero(g_r[i]);
        SDL_strlcpy(g_r[i].pilot, k_names[i].pilot, sizeof g_r[i].pilot);
        SDL_strlcpy(g_r[i].ac, k_names[i].ac, sizeof g_r[i].ac);
        g_r[i].points = k_names[i].points;
        g_tex_tried[i] = 0;
    }
    g_have_disc = 0;
    char path[1300];
    SDL_snprintf(path, sizeof path, "%s/ac1/ranking.toml", g_import);
    char *t = (char *)SDL_LoadFile(path, NULL);
    if (!t) return;
    int cur = -1, got = 0;
    for (const char *l = t; l && *l;) {
        int v;
        if (!SDL_strncmp(l, "[[raven]]", 9)) cur = -2;
        else if (SDL_sscanf(l, "rank = %d", &v) == 1 && cur == -2 && v >= 1 && v <= AC1WB_RAVENS) { cur = v - 1; ++got; }
        else if (cur >= 0) {
            raven *r = &g_r[cur];
            if (!SDL_strncmp(l, "pilot = ", 8)) str_value(l + 8, r->pilot, sizeof r->pilot);
            else if (!SDL_strncmp(l, "ac = ", 5)) str_value(l + 5, r->ac, sizeof r->ac);
            else if (!SDL_strncmp(l, "profile = ", 10)) str_value(l + 10, r->profile, sizeof r->profile);
            else if (SDL_sscanf(l, "points = %d", &v) == 1) r->points = v;
            else if (SDL_sscanf(l, "portrait = %d", &v) == 1) r->portrait = v;
        }
        l = SDL_strchr(l, '\n');
        if (l) ++l;
    }
    SDL_free(t);
    g_have_disc = got == AC1WB_RAVENS;
    SDL_Log("ac1 workbench: the ranking %s", g_have_disc ? "from the AC1 import" : "names only (no AC1 import)");
}

void ac1wb_reload(void) { read_ranking(); }

/* The listed builds (owner, 2026-12-04; project doc claude/ac1-raven-builds.md:
 * the fan wiki, parts read off AC1's ranking pictures, so mostly guesses).
 * Slot order core, booster, head, arms, arm L (blade), arm R (hand), back L,
 * back R, generator, FCS, legs. "" = not known (the garage's part stays: pick
 * it), "-" = none. A two-slot back unit is listed in back L only. Where the
 * wiki gives two (profile / mission) the profile's is used. Emblem: an emblem
 * id (emblem.h): AC1's sheet "c:32".. "c:45", Falcon the Phantasma "RN". */
static const struct { const char *part[ACR_GEN1_SLOT_COUNT]; const char *emblem; } k_listed[AC1WB_RAVENS] = {
    { { "XCL-01", "B-VR-33", "HD-X1487", "AN-K1", "LS-2001", "WG-XP2000", "WC-GN230", "WM-S40/2", "GBG-10000", "TRYX-QUAD", "LN-1001B" }, "c:32" },
    { { "XCA-00", "B-VR-33", "HD-GRY-NX", "AN-K1", "-", "WG-RF/5", "-", "WC-ST120", "GRD-RX6", "TRYX-QUAD", "LN-501" }, "c:33" },
    { { "XCH-01", "B-T2", "HD-REDEYE", "AN-3001", "LS-2001", "WG-HG512", "WC-LN350", "WM-S60/6", "GBG-10000", "TRYX-QUAD", "LFH-X5X" }, "c:34" },
    { { "XCH-01", "-", "HD-06-RADAR", "AW-MG25/2", "-", "-", "WX-S800/2", "-", "GBG-10000", "COMDEX-G0", "LC-HTP-AAA" }, "c:35" },
    { { "XCH-01", "B-T001", "HD-REDEYE", "AN-3001", "LS-3303", "WG-HG512", "WM-MVG802", "-", "GRD-RX6", "TRYX-QUAD", "LNKS-1B46J" }, "c:36" },
    { { "XCL-01", "B-T001", "HD-08-DISH", "AW-S60/2", "-", "-", "WC-ST120", "-", "GRD-RX7", "TRYX-QUAD", "LF-DEX-1" }, "c:37" },
    { { "XCL-01", "B-VR-33", "HD-ONE", "AN-K1", "-", "WG-RF/5", "RZ-BBP", "-", "GRD-RX6", "TRYX-QUAD", "LN-SSVT" }, "c:38" },
    { { "XCA-00", "-", "HD-08-DISH", "AW-RF120", "-", "-", "WC-GN230", "WM-MVG802", "GPS-VVA", "TRYX-QUAD", "LC-MOS18" }, "c:39" },
    { { "XCH-01", "B-T001", "HD-01-SRVT", "AN-3001", "-", "WG-HG235", "-", "-", "GRD-RX6", "TRYX-QUAD", "LN-501" }, "c:40" },
    { { "XCH-01", "B-T001", "HD-D-9066", "AN-D-7001", "LS-3303", "WG-XP1000", "-", "-", "GRD-RX7", "TRYX-QUAD", "LN-D-8000R" }, "c:41" },
    { { "XCH-01", "B-T001", "HD-ZERO", "AN-K1", "LS-3303", "WG-HG512", "XCS-9900", "-", "GRD-RX7", "QX-9009", "LNKS-1B46J" }, "c:42" },
    { { "XCL-01", "B-VR-33", "HD-X1487", "AN-K1", "LS-3303", "WG-1-KARASAWA", "RZ-A0", "WM-S40/2", "GRD-RX7", "QX-9009", "LN-1001B" }, "c:43" },
    { { "XCH-01", "B-VR-33", "HD-REDEYE", "AN-3001", "LS-3303", "WG-B2180", "WM-S60/4", "WR-M70", "GRD-RX7", "", "LN-3001" }, "c:44" },
    { { "XCL-01", "B-T001", "HD-06-RADAR", "AW-XC5500", "-", "-", "WM-S60/4", "WM-S60/4", "GBG-XR", "QX-9009", "LB-4401" }, "c:45" },
    { { "XCA-00", "B-P320", "HD-REDEYE", "AN-101", "LS-2001", "WG-RF35", "WC-ST120", "-", "GRD-RX5", "QX-21", "LN-1001" }, "p:0" },
};
/* The listed paint (owner, 2026-12-04: "do your best to match colors"):
 * BASE, OPTIONAL, DETAIL, JOINT on every part, 0..63 as CHANGE COLOR. Ranks
 * 1-3 are the owner's own (his saved Nine-Ball, Valkyrie, Fefnir); 4-15 were
 * picked from AC1's ranking pictures (and, where the AC is also in Master of
 * Arena's arena, its colours there) in the owner's style: the lit colour as
 * base, a darker or second colour as optional, the accent as detail, a dark
 * grey joint. Then 1-12 replaced by the owner's own saved ACs (2026-12-04:
 * "take those changes first"); 13-15 are still the matched picks. */
static const uint8_t k_listed_paint[AC1WB_RAVENS][4][3] = {
    { { 33, 10, 10 }, { 9, 9, 9 }, { 28, 10, 10 }, { 10, 10, 10 } },
    { { 46, 46, 46 }, { 27, 27, 27 }, { 36, 36, 36 }, { 10, 10, 10 } },
    { { 23, 33, 33 }, { 17, 29, 17 }, { 21, 36, 21 }, { 10, 10, 10 } },
    { { 24, 24, 10 }, { 14, 16, 8 }, { 40, 20, 4 }, { 10, 10, 10 } },
    { { 38, 32, 14 }, { 30, 22, 8 }, { 34, 8, 8 }, { 10, 10, 10 } },
    { { 24, 30, 16 }, { 16, 20, 10 }, { 38, 40, 30 }, { 10, 10, 10 } },
    { { 32, 36, 26 }, { 15, 19, 11 }, { 20, 23, 16 }, { 10, 10, 10 } },
    { { 20, 20, 32 }, { 12, 12, 22 }, { 31, 31, 31 }, { 10, 10, 10 } },
    { { 40, 40, 40 }, { 12, 10, 30 }, { 34, 6, 10 }, { 10, 10, 10 } },
    { { 42, 43, 44 }, { 26, 27, 28 }, { 40, 32, 10 }, { 10, 10, 10 } },
    { { 38, 6, 6 }, { 38, 34, 8 }, { 44, 40, 16 }, { 10, 10, 10 } },
    { { 19, 20, 21 }, { 19, 20, 21 }, { 16, 24, 16 }, { 8, 8, 8 } },
    { { 38, 30, 14 }, { 14, 10, 30 }, { 44, 38, 18 }, { 10, 10, 10 } },
    { { 30, 21, 16 }, { 18, 12, 9 }, { 38, 32, 24 }, { 10, 10, 10 } },
    { { 40, 40, 41 }, { 8, 8, 28 }, { 26, 26, 26 }, { 10, 10, 10 } },
};
/* Ravens also in Master of Arena's arena (owner, 2026-12-04: "copy the
 * data we have for the double listing units and mark them as copied from
 * MoA"): the same ACs, read from this PC's MoA import at run time (nothing
 * from the disc in the repository), arena/<folder>/<RR>.toml. Parts,
 * options and colours come from there; names and the AC1 emblem stay the
 * AC1 Raven's. Left out: Nine-Ball (MoA's Arena rank 1: its build on the
 * MoA disc is wrong, owner) and Pretty Kitty (MoA's Kitten is grey; the
 * owner keeps AC1's green one, 2026-12-04).
 * Their AI is MoA's too (owner, 2026-12-04: "we can use the MOA AI and I
 * will skip those items"): TEST FIGHT flies the MoA opponent's own AI (the
 * one its Ex Arena fight uses) and the export says ai_source; no piloting
 * needed. `arena` is the Ex Arena's number (the folder's). */
static const struct { const char *folder; int rank; const char *who; } k_moa[AC1WB_RAVENS] = {
    [3]  = { "04-caterpillar", 5, "EX ARENA CATERPILLAR 5: FENRIR / HOUND" },
    [4]  = { "01-humanoid", 2, "EX ARENA HUMANOID 2: MOON / CRESCENT IB" },
    [10] = { "01-humanoid", 3, "EX ARENA HUMANOID 3: VLAD / FALLEN FORTUNE" },
    [11] = { "01-humanoid", 7, "EX ARENA HUMANOID 7: INVISIBLE Q / BOUNTY" },
    [13] = { "03-reverse-joint", 1, "EX ARENA REVERSE JOINT 1: DYNAMITE / BLOCKBUSTER" },
};
/* The owner's own ACs (ranks 1-12 saved on his PC, 2026-12-04): their
 * option parts (bit n = option n; 0 = the garage's stay). For the Ravens
 * that are also in MoA's arena (k_moa) MoA's version is the listed build
 * instead (owner: "start with MOA's versions as the base when possible"). */
static const uint16_t k_listed_options[AC1WB_RAVENS] = { 0x17BA, 0x19A, 0x19A, 0x1BA, 0x1BA, 0x1BA, 0x1BA, 0x19A, 0x19A, 0x19A, 0x19A, 0x19A, 0, 0, 0 };
static char (*g_names)[ACR_GEN1_PART_MAX][24];
void ac1wb_set_names(char (*names)[ACR_GEN1_PART_MAX][24]) { g_names = names; }

static void raven_name(int i, char *out, size_t cap) { SDL_snprintf(out, cap, "raven-%02d", i + 1); }

/* ---- settings (the toggles) ---- */

static int g_en = 1, g_plus = 1;
static void dir_path(char *out, size_t cap, const char *file) {
    char *pref = acr_save_path();
    SDL_snprintf(out, cap, "%sac1-workbench", pref ? pref : "");
    SDL_CreateDirectory(out);
    if (file) SDL_snprintf(out + SDL_strlen(out), cap - SDL_strlen(out), "/%s", file);
    SDL_free(pref);
}
static void settings_read(void) {
    char path[1300];
    dir_path(path, sizeof path, "settings.txt");
    char *t = (char *)SDL_LoadFile(path, NULL);
    if (!t) return;
    for (const char *l = t; l && *l;) {
        int v;
        if (SDL_sscanf(l, "unlimited_en = %d", &v) == 1) g_en = v != 0;
        else if (SDL_sscanf(l, "human_plus = %d", &v) == 1) g_plus = v != 0;
        l = SDL_strchr(l, '\n');
        if (l) ++l;
    }
    SDL_free(t);
}
static void settings_write(void) {
    char path[1300], t[256];
    dir_path(path, sizeof path, "settings.txt");
    const int n = SDL_snprintf(t, sizeof t,
        "# AC1 workbench (docs/AC1-WORKBENCH.md): player 1's extras in fights nobody records\n"
        "unlimited_en = %d\nhuman_plus = %d\n", g_en, g_plus);
    SDL_SaveFile(path, t, (size_t)n);
}

void ac1wb_init(const char *import_dir) {
    SDL_strlcpy(g_import, import_dir ? import_dir : "", sizeof g_import);
    g_on = 0;
    /* Where the switch file may be (owner, 2026-12-04): next to the game, or
     * in the save folder (acr_save_path) or its ac1-workbench folder. The
     * save folder is the one Android's SAVE LOCATION picks (and Syncthing
     * shares), so the workbench works there too; next to the game can't
     * be reached on Android. */
    char *save = acr_save_path();
    const char *base = SDL_GetBasePath();
    char path[3][1300];
    SDL_snprintf(path[0], sizeof path[0], "%s" AC1WB_SWITCH_FILE, base ? base : "");
    SDL_snprintf(path[1], sizeof path[1], "%s" AC1WB_SWITCH_FILE, save ? save : "");
    SDL_snprintf(path[2], sizeof path[2], "%sac1-workbench/" AC1WB_SWITCH_FILE, save ? save : "");
    SDL_free(save);
    for (int k = 0; k < 3 && !g_on; ++k) {
        if (k && !path[k][0]) continue;
        size_t n = 0;
        char *t = (char *)SDL_LoadFile(path[k], &n);
        if (!t) continue;
        g_on = n < 4096 && ac1wb_password_ok(t, n);
        SDL_free(t);
        /* never say what's wrong with it: a wrong file is just no file */
    }
    if (!g_on) return;
    SDL_Log("ac1 workbench: on");
    read_ranking();
    settings_read();
}

int ac1wb_on(void) { return g_on; }

/* ---- flying as a Raven ---- */

static acr_gen1_hangar *g_h;
static const acr_gen1_catalog *g_cat;
static acr_gen1_hangar g_real;   /* the player's own garage while flying */
static char g_unknown[128];      /* the listed build's slots left to pick (the last one loaded) */
static int g_fly = -1;

void ac1wb_bind(acr_gen1_hangar *h, const acr_gen1_catalog *cat) { g_h = h; g_cat = cat; }
int ac1wb_flying(void) { return g_on ? g_fly : -1; }

const acr_gen1_hangar *ac1wb_real_hangar(void) {
    if (g_fly < 0) return NULL;
    return &g_real;   /* credits and parts won while flying aren't kept (the unlocked parts could be sold) */
}

void ac1wb_forget(void) {
    if (g_fly < 0) return;
    g_fly = -1;
    ai_pilot_raven_fly(NULL);
}

int ac1wb_unlimited_en(void) { return g_on && g_en && g_fly < 0; }
int ac1wb_human_plus(void) { return g_on && g_plus && g_fly < 0; }

static void upper_name(const char *in, char *out, size_t cap);

/* Raven i's MoA build (k_moa) into `b` (names: the Raven's, emblem: its
 * AC1 one). Options the core has no room for are left off (MoA's arena
 * gives its ACs every option), lowest first kept. 0: not a MoA Raven, or
 * the MoA import hasn't got it. */
/* Raven i's MoA AI (its arena opponent's, as the Ex Arena flies it). 0: not
 * a MoA Raven, or not in this import. */
static acr_gen1_rogue_foe g_roster[ACR_GEN1_ROGUE_ROSTER];
static int moa_ai(int i, acr_gen1_ai_profile *out) {
    if (i < 0 || i >= AC1WB_RAVENS || !k_moa[i].folder) return 0;
    const int arena = SDL_atoi(k_moa[i].folder);
    const int n = demo_rogue_roster(g_import, g_roster, ACR_GEN1_ROGUE_ROSTER, g_names);
    for (int k = 0; k < n; ++k)
        if (g_roster[k].arena == arena && g_roster[k].rank == k_moa[i].rank) { *out = g_roster[k].ai; return 1; }
    return 0;
}

static int moa_build(int i, acr_gen1_saved_build *b) {
    if (i < 0 || i >= AC1WB_RAVENS || !k_moa[i].folder || !g_cat) return 0;
    char path[1400];
    SDL_snprintf(path, sizeof path, "%s/arena/%s/%02d.toml", g_import, k_moa[i].folder, k_moa[i].rank);
    char *t = (char *)SDL_LoadFile(path, NULL);
    if (!t) return 0;
    static const char *const k_key[ACR_GEN1_SLOT_COUNT] = {
        "core", "booster", "head", "arms", "blade", "hand", "back_l", "back_r", "generator", "fcs", "legs" };
    int got = 0, options = 0, col[12], ncol = 0;
    SDL_zerop(b);
    for (const char *l = t; l && *l;) {
        int v;
        char key[24];
        if (SDL_sscanf(l, "%23s = %d", key, &v) == 2) {
            for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k)
                if (!SDL_strcmp(key, k_key[k]) && v >= 0 && v <= 255) { b->fitted[k] = (uint8_t)v; got |= 1 << k; }
            if (!SDL_strcmp(key, "options")) options = v;
        }
        if (!SDL_strncmp(l, "colours", 7) && SDL_strchr(l, '[')) {
            const char *c = SDL_strchr(l, '[') + 1;
            while (ncol < 12) {
                char *end;
                const long x = SDL_strtol(c, &end, 10);
                if (end == c) break;
                col[ncol++] = (int)(x < 0 ? 0 : x > 63 ? 63 : x);
                c = end;
                while (*c == ',' || *c == ' ') ++c;
            }
        }
        l = SDL_strchr(l, '\n');
        if (l) ++l;
    }
    SDL_free(t);
    if (got != (1 << ACR_GEN1_SLOT_COUNT) - 1) return 0;
    {   /* options, while the core has room */
        const int core = b->fitted[ACR_GEN1_SLOT_CORE];
        const unsigned room = core < ACR_GEN1_PART_MAX ? g_cat->part[ACR_GEN1_CAT_CORE][core].slots : 0;
        unsigned used = 0;
        for (int bit = 0; bit < ACR_GEN1_OPTION_MAX; ++bit) {
            if (!(options & (1 << bit)) || bit == (int)ACR_GEN1_OPTION_MODERN_BIT || !g_cat->part[ACR_GEN1_CAT_OPTION][bit].present) continue;
            const unsigned cost = g_cat->part[ACR_GEN1_CAT_OPTION][bit].slots;
            if (used + cost <= room) { used += cost; b->options |= (uint16_t)(1u << bit); }
        }
    }
    if (ncol == 12) {
        uint8_t c4[4][3];
        for (int k = 0; k < 12; ++k) c4[k / 3][k % 3] = (uint8_t)col[k];
        acr_gen1_paint_fill(b->paint, (const uint8_t (*)[3])c4);
    } else acr_gen1_paint_fill(b->paint, k_listed_paint[i]);
    SDL_strlcpy(b->emblem, k_listed[i].emblem, sizeof b->emblem);
    upper_name(g_r[i].ac, b->ac_name, sizeof b->ac_name);
    upper_name(g_r[i].pilot, b->pilot_name, sizeof b->pilot_name);
    return 1;
}

/* The mark: a Raven's AC copied from MoA (raven-NN-source.txt holds where
 * from; gone once the owner saves an AC of his own over it). */
static int g_from_moa[AC1WB_RAVENS];
static void source_path(int i, char *out, size_t cap);
static void source_set(int i, int on) {
    char path[1300];
    source_path(i, path, sizeof path);
    if (on) {
        char t[200];
        const int n = SDL_snprintf(t, sizeof t, "copied from Master of Arena: arena/%s/%02d.toml (%s)\n",
                                   k_moa[i].folder, k_moa[i].rank, k_moa[i].who);
        SDL_SaveFile(path, t, (size_t)n);
    } else SDL_RemovePath(path);
    g_from_moa[i] = on;
}

/* Ravens with a MoA twin and no AC saved yet get the MoA one, marked. */
static void copy_from_moa(void) {
    for (int i = 0; i < AC1WB_RAVENS; ++i) {
        char path[1300];
        source_path(i, path, sizeof path);
        g_from_moa[i] = k_moa[i].folder && SDL_GetPathInfo(path, NULL);   /* (a mark left from before a Raven left k_moa: ignored) */
        if (!k_moa[i].folder) continue;
        char name[16];
        raven_name(i, name, sizeof name);
        ai_pilot_raven r;
        ai_pilot_raven_get(name, &r);
        if (r.has_build) continue;   /* a saved AC stays */
        acr_gen1_saved_build b;
        if (!moa_build(i, &b)) continue;
        b.id = SDL_rand_bits() | 1u;
        ai_pilot_raven_set_build(name, &b);
        source_set(i, 1);
        SDL_Log("ac1 workbench: %s's AC copied from Master of Arena (%s)", name, k_moa[i].who);
    }
}

/* The listed build of Raven i over the garage's AC: parts by name (the
 * import's), "" kept, "-" empty; the emblem and the listed paint; options
 * stay the garage's. Then the game's fitting rules (acr_gen1_build_load). `unknown`
 * gets the slots left to pick (not listed, or not in this import). */
static const char *const k_slot_word[ACR_GEN1_SLOT_COUNT] = {
    "CORE", "BOOSTER", "HEAD", "ARMS", "ARM L", "ARM R", "BACK L", "BACK R", "GENERATOR", "FCS", "LEGS" };
static void listed_build(int i, char *unknown, size_t cap) {
    if (unknown && cap) unknown[0] = 0;
    if (!g_h || !g_cat) return;
    acr_gen1_saved_build b;
    if (moa_build(i, &b)) {   /* a MoA twin: MoA's version is the base (owner, 2026-12-04) */
        const uint32_t miss = acr_gen1_build_load(g_h, g_cat, &b);
        if (miss) SDL_Log("ac1 workbench: MoA build of raven-%02d: slots 0x%x not fitted", i + 1, (unsigned)miss);
        return;
    }
    acr_gen1_build_from_hangar(g_h, &b);
    for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k) {
        const char *want = k_listed[i].part[k];
        if (!SDL_strcmp(want, "-")) { b.fitted[k] = ACR_GEN1_NO_PART; continue; }
        int found = -1;
        const int cat = (int)acr_gen1_slot_category((acr_gen1_slot)k);
        for (int p = 0; want[0] && g_names && p < ACR_GEN1_PART_MAX && found < 0; ++p)
            if (g_cat->part[cat][p].present && !SDL_strcmp(g_names[cat][p], want)) found = p;
        if (found >= 0) b.fitted[k] = (uint8_t)found;
        else if (unknown && cap) {
            const size_t n = SDL_strlen(unknown);
            SDL_snprintf(unknown + n, cap - n, "%s%s", n ? ", " : "", k_slot_word[k]);
        }
    }
    SDL_strlcpy(b.emblem, k_listed[i].emblem, sizeof b.emblem);
    acr_gen1_paint_fill(b.paint, k_listed_paint[i]);
    if (k_listed_options[i]) b.options = k_listed_options[i];
    const uint32_t miss = acr_gen1_build_load(g_h, g_cat, &b);
    if (miss) SDL_Log("ac1 workbench: listed build of raven-%02d: slots 0x%x not fitted", i + 1, (unsigned)miss);
}

static void upper_name(const char *in, char *out, size_t cap) {   /* the garage's names: caps, 19 characters */
    size_t n = 0;
    for (; *in && n + 1 < cap && n < 19; ++in) out[n++] = (char)SDL_toupper((unsigned char)*in);
    out[n] = 0;
}

static void fly(int i) {
    if (!g_h || !g_cat) return;
    if (g_fly < 0) g_real = *g_h;
    acr_gen1_hangar_give_all(g_h, g_cat);   /* every part, while flying */
    char name[16];
    raven_name(i, name, sizeof name);
    ai_pilot_raven r;
    ai_pilot_raven_get(name, &r);
    if (r.has_build) {
        const uint32_t miss = acr_gen1_build_load(g_h, g_cat, &r.build);
        if (miss) SDL_Log("ac1 workbench: %s's AC loaded, slots 0x%x not fitted (parts not in this import)", name, (unsigned)miss);
    } else listed_build(i, g_unknown, sizeof g_unknown);   /* nothing saved yet: start from the listed build */
    upper_name(g_r[i].ac, g_h->ac_name, sizeof g_h->ac_name);
    upper_name(g_r[i].pilot, g_h->pilot_name, sizeof g_h->pilot_name);
    g_fly = i;
    ai_pilot_raven_fly(name);
}

static void stop(void) {
    if (g_fly < 0 || !g_h) return;
    *g_h = g_real;
    g_fly = -1;
    ai_pilot_raven_fly(NULL);
}

static void save_as(int i) {
    if (!g_h) return;
    char name[16];
    raven_name(i, name, sizeof name);
    ai_pilot_raven r;
    ai_pilot_raven_get(name, &r);
    acr_gen1_saved_build b;
    acr_gen1_build_from_hangar(g_h, &b);
    b.id = r.has_build && r.build.id ? r.build.id : (SDL_rand_bits() | 1u);
    b.folder = 0;
    b.saved = 0;
    upper_name(g_r[i].ac, b.ac_name, sizeof b.ac_name);
    upper_name(g_r[i].pilot, b.pilot_name, sizeof b.pilot_name);
    ai_pilot_raven_set_build(name, &b);
    if (g_from_moa[i]) source_set(i, 0);   /* his own now, not MoA's copy */
    SDL_Log("ac1 workbench: %s's AC saved (%s)", name, b.ac_name);
}

/* ---- notes ---- */

#define NOTES_MAX 1200
static char g_notes[NOTES_MAX + 1];
static int g_notes_of = -1;
static void notes_path(int i, char *out, size_t cap) {
    char f[40];
    SDL_snprintf(f, sizeof f, "raven-%02d-notes.txt", i + 1);
    dir_path(out, cap, f);
}
static void source_path(int i, char *out, size_t cap) {
    char f[40];
    SDL_snprintf(f, sizeof f, "raven-%02d-source.txt", i + 1);
    dir_path(out, cap, f);
}
static void notes_load(int i) {
    if (g_notes_of == i) return;
    g_notes[0] = 0;
    char path[1300];
    notes_path(i, path, sizeof path);
    size_t n = 0;
    char *t = (char *)SDL_LoadFile(path, &n);
    if (t) {
        size_t o = 0;
        for (size_t k = 0; k < n && o < NOTES_MAX; ++k)
            if (t[k] != '\r') g_notes[o++] = t[k];
        g_notes[o] = 0;
        SDL_free(t);
    }
    g_notes_of = i;
}
static void notes_save(int i) {
    char path[1300];
    notes_path(i, path, sizeof path);
    SDL_SaveFile(path, g_notes, SDL_strlen(g_notes));
}

/* ---- EXPORT ALL ---- */

static void put_quoted(char *buf, size_t cap, size_t *n, const char *s) {
    if (*n < cap) buf[(*n)++] = '"';
    for (; *s && *n + 3 < cap; ++s) {
        if (*s == '"' || *s == '\\') buf[(*n)++] = '\\';
        if (*s == '\n') { buf[(*n)++] = '\\'; buf[(*n)++] = 'n'; continue; }
        buf[(*n)++] = *s;
    }
    if (*n < cap) buf[(*n)++] = '"';
}

static int export_all(char *where, size_t where_cap) {
    const size_t cap = 8u * 1024 * 1024;
    char *buf = (char *)SDL_malloc(cap);
    if (!buf) return 0;
    size_t n = 0;
    n += (size_t)SDL_snprintf(buf + n, cap - n,
        "ACR-AC1-RAVENS 1\n"
        "# Armored-CoreR AC1 workbench export (docs/AC1-WORKBENCH.md). Send this file in chat.\n"
        "# Per Raven: names (rank order), notes, the pilot (the hard brain's numbers), its AC (ACRBUILD),\n"
        "# then the fights recorded (the frozen per-fight summaries, format %d), so it can be fitted again.\n"
        "rules = %d\nanalyzer = %d\n",
        ACR_GEN1_REC_FORMAT, ACR_REPLAY_RULES, ACR_GEN1_TRAIN_FORMAT);
    int with_build = 0;
    for (int i = 0; i < AC1WB_RAVENS && n < cap; ++i) {
        char name[16];
        raven_name(i, name, sizeof name);
        ai_pilot_raven r;
        ai_pilot_raven_get(name, &r);
        notes_load(i);
        n += (size_t)SDL_snprintf(buf + n, cap - n, "\n[[raven]]\nrank = %d\npilot = ", i + 1);
        put_quoted(buf, cap, &n, g_r[i].pilot);
        n += (size_t)SDL_snprintf(buf + n, cap - n, "\nac = ");
        put_quoted(buf, cap, &n, g_r[i].ac);
        n += (size_t)SDL_snprintf(buf + n, cap - n, "\npoints = %d\nfights = %d\npilot_fights = %d\nhas_ac = %d\n",
                                  g_r[i].points, r.fights, r.has_pilot ? r.pilot_fights : 0, r.has_build);
        if (g_from_moa[i] && k_moa[i].folder)   /* the AC is MoA's copy, not one the owner built */
            n += (size_t)SDL_snprintf(buf + n, cap - n, "ac_source = \"moa:%s/%02d\"\n", k_moa[i].folder, k_moa[i].rank);
        if (k_moa[i].folder)   /* flown by MoA's AI for that opponent, not a recorded pilot */
            n += (size_t)SDL_snprintf(buf + n, cap - n, "ai_source = \"moa:%s/%02d\"\n", k_moa[i].folder, k_moa[i].rank);
        n += (size_t)SDL_snprintf(buf + n, cap - n, "notes = ");
        put_quoted(buf, cap, &n, g_notes);
        n += (size_t)SDL_snprintf(buf + n, cap - n, "\n");
        if (r.has_pilot && n < cap) {
            n += (size_t)SDL_snprintf(buf + n, cap - n, "[pilot]\n");
            if (n < cap) n += acr_gen1_pilot_write(&r.pilot, buf + n, cap - n);
        }
        if (r.has_build && n < cap) {
            ++with_build;
            n += acr_gen1_build_share_write(&r.build, "", buf + n, cap - n);
        }
        /* the fights (re-read: the store above may have been swapped out by notes_load's file calls) */
        ai_pilot_raven_get(name, &r);
        if (r.summaries && r.summaries_len && n + r.summaries_len + 2 < cap) {
            SDL_memcpy(buf + n, r.summaries, r.summaries_len);
            n += r.summaries_len;
            if (buf[n - 1] != '\n') buf[n++] = '\n';
        }
        n += (size_t)SDL_snprintf(buf + n, cap - n, "[end-raven]\n");
    }
    int ok = 0;
    if (n < cap) {
        char path[1300];
        dir_path(path, sizeof path, "AC1-RAVENS-EXPORT.txt");
        ok = SDL_SaveFile(path, buf, n);
        SDL_strlcpy(where, path, where_cap);
        SDL_Log("ac1 workbench: EXPORT ALL wrote %s (%u bytes, %d Ravens with an AC)", path, (unsigned)n, with_build);
    }
    SDL_free(buf);
    return ok;
}

/* ---- portraits (the AC1 import's MENU_TIM, 8-bit TIMs) ---- */

static uint32_t portrait(int i, int *w, int *h) {
    *w = 120; *h = 128;
    if (!g_have_disc || i < 0 || i >= AC1WB_RAVENS || g_r[i].portrait <= 0) return 0;
    if (g_tex_tried[i]) return g_tex[i];
    g_tex_tried[i] = 1;
    char path[1400];
    SDL_snprintf(path, sizeof path, "%s/ac1/unpacked/GG/MS/MENU_TIM/%03d.bin", g_import, g_r[i].portrait);
    size_t n = 0;
    uint8_t *d = (uint8_t *)SDL_LoadFile(path, &n);
    if (!d) return 0;
#define U32(o) ((uint32_t)d[o] | (uint32_t)d[(o) + 1] << 8 | (uint32_t)d[(o) + 2] << 16 | (uint32_t)d[(o) + 3] << 24)
#define U16(o) ((uint32_t)d[o] | (uint32_t)d[(o) + 1] << 8)
    if (n > 40 && U32(0) == 0x10 && (U32(4) & 7) == 1 && (U32(4) & 8)) {
        const size_t clen = U32(8);
        const size_t cw = U16(16), clut = 20;
        const size_t p = 8 + clen;
        if (cw >= 256 && p + 12 <= n) {
            const int pw = (int)U16(p + 8) * 2, ph = (int)U16(p + 10);
            if (pw > 0 && ph > 0 && pw <= 256 && ph <= 256 && p + 12 + (size_t)pw * (size_t)ph <= n) {
                uint8_t *rgba = (uint8_t *)SDL_malloc((size_t)pw * (size_t)ph * 4);
                if (rgba) {
                    for (int k = 0; k < pw * ph; ++k) {
                        const uint8_t ix = d[p + 12 + (size_t)k];
                        const uint32_t v = U16(clut + (size_t)ix * 2);
                        const uint8_t r = (uint8_t)((v & 31) << 3), g = (uint8_t)(((v >> 5) & 31) << 3), b = (uint8_t)(((v >> 10) & 31) << 3);
                        rgba[k * 4 + 0] = (uint8_t)(r | r >> 5);
                        rgba[k * 4 + 1] = (uint8_t)(g | g >> 5);
                        rgba[k * 4 + 2] = (uint8_t)(b | b >> 5);
                        rgba[k * 4 + 3] = v == 0 ? 0 : 255;
                    }
                    g_tex[i] = acr_render_texture(rgba, pw, ph, 1);
                    *w = pw; *h = ph;
                    SDL_free(rgba);
                }
            }
        }
    }
#undef U32
#undef U16
    SDL_free(d);
    return g_tex[i];
}

/* ---- the screen ---- */

static ai_pilot_raven g_info[AC1WB_RAVENS];   /* fights, AC, pilot (read when the screen opens and after changes) */
static void refresh(int i) {
    char name[16];
    raven_name(i, name, sizeof name);
    ai_pilot_raven_get(name, &g_info[i]);
    g_info[i].summaries = NULL;   /* not kept: the store may move */
    g_info[i].summaries_len = 0;
}
static void refresh_all(void) { for (int i = 0; i < AC1WB_RAVENS; ++i) refresh(i); }

void ac1wb_say(ac1wb_ui *ui, const char *t) { if (ui) SDL_strlcpy(ui->msg, t ? t : "", sizeof ui->msg); }

void ac1wb_open(ac1wb_ui *ui) {
    const int keep_stage = ui->stage;
    SDL_zerop(ui);
    ui->stage = keep_stage;
    if (g_fly >= 0) ui->row = g_fly;
    g_notes_of = -1;   /* the notes files may have been edited outside the game */
    copy_from_moa();
    refresh_all();
}

enum { SUB_FLY, SUB_LISTED, SUB_SAVE, SUB_TEST, SUB_NOTES, SUB_RESET, SUB_ROWS };
static int g_test_raven = -1;
int ac1wb_test_raven(void) { return g_test_raven; }

void ac1wb_test_over(ac1wb_ui *ui, int result) {
    if (!ui) return;
    ui->page = AC1WB_PAGE_RAVEN;
    ui->sub = SUB_TEST;
    ac1wb_say(ui, result == 1 ? "TEST FIGHT OVER: YOU WON." : result == 2 ? "TEST FIGHT OVER: THE RAVEN WON." : "TEST FIGHT OVER: A DRAW.");
}

enum { ROW_EN = AC1WB_RAVENS, ROW_PLUS, ROW_EXPORT, ROW_IMPORT };
static int list_rows(void) { return g_have_disc ? ROW_EXPORT + 1 : ROW_IMPORT + 1; }

int ac1wb_input(ac1wb_ui *ui, garage_action a) {
    if (a == GA_NONE) return AC1WB_STAY;
    if (ui->page == AC1WB_PAGE_NOTES) {
        if (ui->editing) {
            if (a == GA_CANCEL) { ui->editing = 0; notes_save(ui->raven); SDL_StopTextInput(SDL_GetKeyboardFocus()); ac1wb_say(ui, "NOTES SAVED."); }
            return AC1WB_STAY;
        }
        if (a == GA_OK) {
            ui->editing = 1;
            SDL_StartTextInput(SDL_GetKeyboardFocus());
            ac1wb_say(ui, "");
        } else if (a == GA_CANCEL) { ui->page = AC1WB_PAGE_RAVEN; ac1wb_say(ui, ""); }
        return AC1WB_STAY;
    }
    if (ui->page == AC1WB_PAGE_RAVEN) {
        const int i = ui->raven;
        char name[16];
        raven_name(i, name, sizeof name);
        if (ui->confirm) {
            if (a == GA_LEFT || a == GA_RIGHT || a == GA_UP || a == GA_DOWN) ui->confirm = ui->confirm == 1 ? 2 : 1;
            else if (a == GA_CANCEL) ui->confirm = 0;
            else if (a == GA_OK) {
                if (ui->confirm == 2) { ai_pilot_raven_reset(name); refresh(i); ac1wb_say(ui, "RECORDINGS RESET. THE AC STAYS."); }
                ui->confirm = 0;
            }
            return AC1WB_STAY;
        }
        if (a == GA_CANCEL) { ui->page = AC1WB_PAGE_LIST; ac1wb_say(ui, ""); return AC1WB_STAY; }
        if (a == GA_UP) { ui->sub = (ui->sub + SUB_ROWS - 1) % SUB_ROWS; ac1wb_say(ui, ""); }
        if (a == GA_DOWN) { ui->sub = (ui->sub + 1) % SUB_ROWS; ac1wb_say(ui, ""); }
        if ((a == GA_LEFT || a == GA_RIGHT) && ui->sub == SUB_TEST) {
            const int n = ai_pilot_stage_count();
            if (n > 0) ui->stage = (ui->stage + (a == GA_LEFT ? n - 1 : 1)) % n;
        }
        if (a != GA_OK) return AC1WB_STAY;
        switch (ui->sub) {
        case SUB_FLY:
            if (g_fly == i) { stop(); ac1wb_say(ui, "STOPPED FLYING. YOUR OWN GARAGE IS BACK."); }
            else {
                g_unknown[0] = 0;
                fly(i);
                char m[96];
                if (g_info[i].has_build) SDL_strlcpy(m, "FLYING AS THIS RAVEN: ITS SAVED AC IS IN THE GARAGE.", sizeof m);
                else if (g_unknown[0]) SDL_snprintf(m, sizeof m, "LISTED BUILD IN THE GARAGE. PICK: %s", g_unknown);
                else SDL_strlcpy(m, "LISTED BUILD IN THE GARAGE: CHECK IT, THEN SAVE IT.", sizeof m);
                ac1wb_say(ui, m);
            }
            refresh(i);
            return AC1WB_CHANGED;
        case SUB_LISTED:
            if (g_fly != i) { ac1wb_say(ui, "FLY AS THIS RAVEN FIRST (EVERY PART UNLOCKED)."); return AC1WB_STAY; }
            {
                listed_build(i, g_unknown, sizeof g_unknown);
                char m[96];
                if (g_unknown[0]) SDL_snprintf(m, sizeof m, "LISTED BUILD LOADED. PICK: %s", g_unknown);
                else SDL_strlcpy(m, "LISTED BUILD LOADED: CHECK IT, THEN SAVE IT.", sizeof m);
                ac1wb_say(ui, m);
            }
            return AC1WB_CHANGED;
        case SUB_SAVE:
            save_as(i);
            refresh(i);
            ac1wb_say(ui, "YOUR GARAGE'S AC IS NOW THIS RAVEN'S AC.");
            return AC1WB_STAY;
        case SUB_TEST: {
            char label[64];
            SDL_snprintf(label, sizeof label, "%s / %s", g_r[i].ac, g_r[i].pilot);
            for (char *c = label; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
            acr_gen1_ai_profile moa;
            const int use_moa = moa_ai(i, &moa);
            const char *why = ai_pilot_raven_spar(name, label, g_h, ui->stage, use_moa ? &moa : NULL);
            if (why) { ac1wb_say(ui, why); return AC1WB_STAY; }
            ac1wb_say(ui, "");
            g_test_raven = i;
            return AC1WB_TEST_GO;
        }
        case SUB_NOTES:
            notes_load(i);
            ui->page = AC1WB_PAGE_NOTES;
            ac1wb_say(ui, "");
            return AC1WB_STAY;
        case SUB_RESET:
            ui->confirm = 1;
            return AC1WB_STAY;
        }
        return AC1WB_STAY;
    }
    /* the list */
    const int rows = list_rows();
    if (a == GA_CANCEL) return AC1WB_LEAVE;
    if (a == GA_UP) { ui->row = (ui->row + rows - 1) % rows; ac1wb_say(ui, ""); }
    if (a == GA_DOWN) { ui->row = (ui->row + 1) % rows; ac1wb_say(ui, ""); }
    if (a == GA_OK || ((a == GA_LEFT || a == GA_RIGHT) && (ui->row == ROW_EN || ui->row == ROW_PLUS))) {
        if (ui->row < AC1WB_RAVENS) {
            if (a != GA_OK) return AC1WB_STAY;
            ui->raven = ui->row;
            ui->page = AC1WB_PAGE_RAVEN;
            ui->sub = 0;
            ac1wb_say(ui, "");
            refresh(ui->raven);
        } else if (ui->row == ROW_EN) { g_en = !g_en; settings_write(); }
        else if (ui->row == ROW_PLUS) { g_plus = !g_plus; settings_write(); }
        else if (ui->row == ROW_EXPORT) {
            char where[1300] = "";
            ac1wb_say(ui, export_all(where, sizeof where) ? "EXPORTED: AC1-WORKBENCH/AC1-RAVENS-EXPORT.TXT IN THE SAVE FOLDER."
                                                           : "THE EXPORT COULD NOT BE WRITTEN.");
            refresh_all();
        } else if (ui->row == ROW_IMPORT) return AC1WB_IMPORT;
    }
    return AC1WB_STAY;
}

void ac1wb_text(ac1wb_ui *ui, const char *utf8) {
    if (!ui || ui->page != AC1WB_PAGE_NOTES || !ui->editing || !utf8) return;
    size_t n = SDL_strlen(g_notes);
    for (const char *c = utf8; *c && n < NOTES_MAX; ++c)
        if ((unsigned char)*c >= 0x20 && (unsigned char)*c < 0x7F) g_notes[n++] = *c;   /* the HUD font: ASCII */
    g_notes[n] = 0;
}

int ac1wb_key(ac1wb_ui *ui, int scancode) {
    if (!ui || ui->page != AC1WB_PAGE_NOTES || !ui->editing) return 0;
    size_t n = SDL_strlen(g_notes);
    if (scancode == SDL_SCANCODE_BACKSPACE) { if (n) g_notes[n - 1] = 0; return 1; }
    if (scancode == SDL_SCANCODE_RETURN || scancode == SDL_SCANCODE_KP_ENTER) {
        if (n < NOTES_MAX) { g_notes[n] = '\n'; g_notes[n + 1] = 0; }
        return 1;
    }
    if (scancode == SDL_SCANCODE_ESCAPE) { ac1wb_input(ui, GA_CANCEL); return 1; }
    return 1;   /* every other key is typing (its text comes as text input) */
}

/* ---- drawing ---- */

static void text(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    char up[256];
    size_t n = 0;
    for (; *t && n + 1 < sizeof up; ++t) up[n++] = (char)SDL_toupper((unsigned char)*t);
    up[n] = 0;
    acr_hud_text_size(x, y, up, size, r, g, b, 255);
}
static void text_right(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    text(x - (float)SDL_strlen(t) * size, y, t, size, r, g, b);
}
/* Words wrapped at `cols` characters; returns the y under the last line. */
static float wrap(float x, float y, const char *t, int cols, float size, float step, int max_lines, uint8_t r, uint8_t g, uint8_t b) {
    char line[128];
    int lines = 0;
    while (*t && lines < max_lines) {
        while (*t == ' ') ++t;
        int len = 0, cut = -1;
        while (t[len] && t[len] != '\n' && len < cols) { if (t[len] == ' ') cut = len; ++len; }
        if (t[len] && t[len] != '\n' && t[len] != ' ' && cut > 0) len = cut;
        if (len > (int)sizeof line - 1) len = (int)sizeof line - 1;
        SDL_memcpy(line, t, (size_t)len);
        line[len] = 0;
        text(x, y, line, size, r, g, b);
        y += step;
        ++lines;
        t += len;
        if (*t == '\n') ++t;
    }
    return y;
}

static void draw_portrait(int i, float x, float y) {
    int w, h;
    const uint32_t tex = portrait(i, &w, &h);
    acr_hud_rect(x - 2, y - 2, 124, 132, 0x8f, 0x8a, 0x80, 255, 0);
    if (tex) acr_hud_sprite(tex, w, h, 0, 0, (float)w, (float)h, x, y, 120, 128, 255, 255, 255, 255, ACR_HUD_ALPHA);
    else text(x + 24, y + 58, "NO PICTURE", 8, UI_WHITE);
}

static void draw_status(int i, float x, float y, int cols) {
    char line[128];
    const ai_pilot_raven *r = &g_info[i];
    SDL_snprintf(line, sizeof line, "FIGHTS RECORDED: %d", r->fights);
    text(x, y, line, 10, UI_WHITE);
    y += 16;
    if (r->has_build && g_from_moa[i]) SDL_snprintf(line, sizeof line, "AC: COPIED FROM MOA");
    else if (r->has_build) SDL_snprintf(line, sizeof line, "AC SAVED: %s", r->build.ac_name);
    else SDL_snprintf(line, sizeof line, "AC SAVED: NONE YET");
    text(x, y, line, 10, r->has_build ? 0x8c : 0xff, r->has_build ? 0xe0 : 0x5a, r->has_build ? 0x9a : 0x4e);
    y += 16;
    if (g_from_moa[i] && k_moa[i].who)   /* where from */
        y = wrap(x, y, k_moa[i].who, cols * 10 / 8, 8, 12, 2, UI_WHITE) + 2;
    if (k_moa[i].folder) text(x, y, "PILOT: MOA'S AI (NO PILOTING NEEDED)", 10, 0x8c, 0xe0, 0x9a);
    else if (r->has_pilot) {
        SDL_snprintf(line, sizeof line, "PILOT: FITTED FROM %d FIGHT%s", r->pilot_fights, r->pilot_fights == 1 ? "" : "S");
        text(x, y, line, 10, UI_WHITE);
        y += 16;
        const acr_gen1_pilot *p = &r->pilot;
        SDL_snprintf(line, sizeof line, "DIST %d  DODGE %d%%  AIM %d  REACT %d MS",
                     p->dist_blade == p->dist ? p->dist : p->dist_blade, p->dodge, p->aim_err, p->react_ms);
        if ((int)SDL_strlen(line) > cols) line[cols] = 0;
        text(x, y, line, 9, UI_WHITE);
    } else text(x, y, r->has_build ? "PILOT: BALANCED (NO FIGHTS)" : "PILOT: AFTER THE AC IS SAVED", 10, UI_WHITE);
}

static void draw_list(ac1wb_ui *ui, float hud_w) {
    const float lx = hud_w * 0.5f - 300, lw = 290, rx = lx + lw + 10, rw = 600 - lw - 10;
    char line[96];
    ui_panel(lx, UI_TOP + 4, lw, UI_BOTTOM - UI_TOP - 12);
    ui_panel(rx, UI_TOP + 4, rw, UI_BOTTOM - UI_TOP - 12);
    float y = 54;
    const float step = 18.5f;
    for (int i = 0; i < list_rows(); ++i) {
        if (i == ROW_EN) y += 8;
        const int on = ui->row == i;
        if (on) ui_select(lx + 6, y - 4, lw - 12, step);
        const uint8_t r = on ? 0xff : 0xe4, g = on ? 0xec : 0xe0, b = on ? 0xc8 : 0xd4;
        if (i < AC1WB_RAVENS) {
            SDL_snprintf(line, sizeof line, "%2d %s", i + 1, g_r[i].pilot);
            text(lx + 14, y, line, 10, r, g, b);
            SDL_snprintf(line, sizeof line, "%s%d", g_from_moa[i] ? "MOA " : g_info[i].has_build ? "AC " : "", g_info[i].fights);
            text_right(lx + lw - 30, y, line, 9, g_info[i].has_build ? 0x8c : 0x8f, g_info[i].has_build ? 0xe0 : 0x8a,
                       g_info[i].has_build ? 0x9a : 0x80);
            if (g_fly == i) acr_hud_rect(lx + lw - 24, y + 1, 9, 9, UI_BAD, 255, 1);   /* flown now */
        } else {
            const char *t = i == ROW_EN ? (g_en ? "UNLIMITED EN       ON" : "UNLIMITED EN       OFF")
                          : i == ROW_PLUS ? (g_plus ? "HUMAN PLUS         ON" : "HUMAN PLUS         OFF")
                          : i == ROW_EXPORT ? "EXPORT ALL" : "IMPORT THE AC1 DISC";
            text(lx + 14, y, t, 10, r, g, b);
        }
        y += step;
    }
    text(lx + 14, y + 6, "NUMBER: FIGHTS RECORDED", 8, UI_WHITE);
    /* the right: the Raven under the cursor, or what the row does */
    float ty = 58;
    if (ui->row < AC1WB_RAVENS) {
        const int i = ui->row;
        draw_portrait(i, rx + 12, ty);
        const float ix = rx + 144;
        SDL_snprintf(line, sizeof line, "RANK %d", i + 1);
        text(ix, ty, line, 9, UI_WHITE);
        text(ix, ty + 16, g_r[i].pilot, 11, UI_HILITE);
        text(ix, ty + 36, "AC", 9, UI_WHITE);
        text(ix, ty + 50, g_r[i].ac, 10, UI_WHITE);
        SDL_snprintf(line, sizeof line, "%d POINTS", g_r[i].points);
        text(ix, ty + 72, line, 10, UI_WHITE);
        if (g_fly == i) text(ix, ty + 96, "FLYING AS THIS RAVEN", 9, UI_BAD);
        ty += 140;
        if (g_r[i].profile[0]) ty = wrap(rx + 12, ty, g_r[i].profile, 30, 9, 13, 5, UI_WHITE) + 8;
        else ty = wrap(rx + 12, ty, "NO PROFILE: IMPORT THE AC1 DISC FOR THE PORTRAITS AND PROFILES.", 30, 9, 13, 3, UI_DIM) + 8;
        draw_status(i, rx + 12, ty, 30);
    } else {
        const char *t = ui->row == ROW_EN ? "PLAYER 1'S AC NEVER RUNS OUT OF ENERGY, IN OFFLINE FIGHTS NOBODY RECORDS. OFF WHILE YOU FLY AS A RAVEN, AND IN FIGHTS YOUR OWN AI PILOT LEARNS FROM."
                      : ui->row == ROW_PLUS ? "PLAYER 1'S AC HAS HUMAN PLUS AT FULL, IN OFFLINE FIGHTS NOBODY RECORDS. OFF WHILE YOU FLY AS A RAVEN, AND IN FIGHTS YOUR OWN AI PILOT LEARNS FROM."
                      : ui->row == ROW_EXPORT ? "ONE FILE WITH EVERY RAVEN: NAMES, NOTES, ITS AC, ITS PILOT AND THE FIGHTS RECORDED. IT GOES IN AC1-WORKBENCH IN THE SAVE FOLDER (SAVES NEXT TO THE GAME). SEND IT IN CHAT."
                      : "DROP OR PICK YOUR ARMORED CORE (AC1) DISC: ONLY ITS RAVEN RANKING IS READ (PORTRAITS, PROFILES, POINTS).";
        wrap(rx + 12, ty, t, 30, 10, 15, 14, UI_WHITE);
    }
    ui_footer(hud_w, ui->row == ROW_EN || ui->row == ROW_PLUS ? "UP/DOWN CHOOSE   A / LEFT / RIGHT SWITCH   B BACK"
                                                              : "UP/DOWN CHOOSE   A OPEN   B BACK", ui->msg);
}

static void draw_raven(ac1wb_ui *ui, float hud_w) {
    const int i = ui->raven;
    const float lx = hud_w * 0.5f - 300, w = 600;
    char line[96];
    ui_panel(lx, UI_TOP + 4, w, UI_BOTTOM - UI_TOP - 12);
    draw_portrait(i, lx + 14, 58);
    const float ix = lx + 146;
    SDL_snprintf(line, sizeof line, "RANK %d   %d POINTS", i + 1, g_r[i].points);
    text(ix, 58, line, 9, UI_WHITE);
    text(ix, 74, g_r[i].pilot, 12, UI_HILITE);
    SDL_snprintf(line, sizeof line, "AC %s", g_r[i].ac);
    text(ix, 94, line, 10, UI_WHITE);
    draw_status(i, ix, 118, 44);
    /* the rows */
    float y = 200;
    const float step = 24;
    for (int k = 0; k < SUB_ROWS; ++k) {
        const int on = ui->sub == k;
        if (on) ui_select(lx + 8, y - 6, w - 16, step - 2);
        const uint8_t r = on ? 0xff : 0xe4, g = on ? 0xec : 0xe0, b = on ? 0xc8 : 0xd4;
        const char *t = k == SUB_FLY ? (g_fly == i ? "STOP FLYING AS THIS RAVEN" : "FLY AS THIS RAVEN")
                      : k == SUB_LISTED ? "LOAD THE LISTED BUILD"
                      : k == SUB_SAVE ? "SAVE CURRENT AC AS THIS RAVEN"
                      : k == SUB_TEST ? "TEST FIGHT" : k == SUB_NOTES ? "NOTES" : "RESET RECORDINGS";
        text(lx + 18, y, t, 11, r, g, b);
        if (k == SUB_TEST) {
            const int n = ai_pilot_stage_count();
            if (n) {
                if (ui->stage < 0 || ui->stage >= n) ui->stage = 0;
                SDL_snprintf(line, sizeof line, "< %s >", stage_list_name(ai_pilot_stage_at(ui->stage)));
                text_right(lx + w - 18, y + 1, line, 9, r, g, b);
            }
        }
        y += step;
    }
    /* what the chosen row does */
    y += 6;
    const char *about =
        ui->sub == SUB_FLY ? (g_fly == i ? "YOUR OWN GARAGE COMES BACK AS IT WAS. CREDITS AND PARTS WON WHILE FLYING ARE NOT KEPT."
                                         : "EVERY PART UNLOCKED AND THIS RAVEN'S AC IN THE GARAGE. YOUR VS, ARENA AND AC TEST FIGHTS ARE RECORDED FOR IT, WITH UNLIMITED EN AND HUMAN PLUS OFF. YOUR SAVE KEEPS YOUR OWN GARAGE.")
      : ui->sub == SUB_LISTED ? "PUTS THE BUILD LISTED FOR THIS RAVEN (THE FAN WIKI'S PARTS, ITS AC1 EMBLEM AND MATCHED PAINT) IN THE GARAGE AGAIN. UNKNOWN PARTS STAY AS THEY ARE: PICK THEM, THEN SAVE."
      : ui->sub == SUB_SAVE ? "THE AC IN YOUR GARAGE NOW (PARTS, OPTIONS, PAINT, EMBLEM) BECOMES THIS RAVEN'S, WITH ITS NAMES. ITS PILOT IS FITTED TO IT AGAIN."
      : ui->sub == SUB_TEST ? (k_moa[i].folder ? "YOUR GARAGE'S AC AGAINST THIS RAVEN'S AC, FLOWN BY MOA'S AI FOR IT (ITS EX ARENA OPPONENT'S). LEFT / RIGHT: THE STAGE. NOT RECORDED."
                                               : "YOUR GARAGE'S AC AGAINST THIS RAVEN'S AC, FLOWN BY ITS PILOT AS THE AC1 ARENA WILL. LEFT / RIGHT: THE STAGE. NOT RECORDED.")
      : ui->sub == SUB_NOTES ? "FREE TEXT ABOUT THIS RAVEN (ITS STYLE, WHAT IT CAN DO). IT GOES IN THE EXPORT."
      : "DELETES THIS RAVEN'S RECORDED FIGHTS AND ITS PILOT. ITS AC STAYS.";
    wrap(lx + 18, y, about, 52, 9, 13, 5, UI_WHITE);
    if (ui->confirm) {
        const float bw = 300, bh = 90, bx = hud_w * 0.5f - bw * 0.5f, by = 250;
        ui_popup(bx, by, bw, bh);
        text(bx + 16, by + 14, "RESET THIS RAVEN'S RECORDINGS?", 10, UI_HILITE);
        text(bx + 16, by + 30, "THIS CANNOT BE UNDONE.", 9, UI_WHITE);
        for (int k = 0; k < 2; ++k) {
            const int on = ui->confirm == k + 1;
            const float x = bx + 50 + k * 120;
            if (on) ui_select(x - 8, by + 54, 80, 22);
            text(x + 8, by + 58, k ? "YES" : "NO", 11, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4);
        }
    }
    ui_footer(hud_w, ui->sub == SUB_TEST ? "UP/DOWN CHOOSE   LEFT/RIGHT STAGE   A FIGHT   B BACK" : "UP/DOWN CHOOSE   A SELECT   B BACK", ui->msg);
}

static void draw_notes(ac1wb_ui *ui, float hud_w) {
    const int i = ui->raven;
    const float lx = hud_w * 0.5f - 300, w = 600;
    ui_panel(lx, UI_TOP + 4, w, UI_BOTTOM - UI_TOP - 12);
    char line[96];
    SDL_snprintf(line, sizeof line, "NOTES: %s", g_r[i].pilot);
    text(lx + 18, 58, line, 11, UI_HILITE);
    acr_hud_rect(lx + 12, 80, w - 24, 300, ui->editing ? 0xff : 0x8f, ui->editing ? 0xec : 0x8a, ui->editing ? 0xc8 : 0x80, 255, 0);
    static char shown[NOTES_MAX + 4];
    SDL_snprintf(shown, sizeof shown, "%s%s", g_notes, ui->editing && (SDL_GetTicks() / 400) % 2 ? "_" : "");
    wrap(lx + 20, 90, shown[0] ? shown : "(EMPTY)", 56, 9, 14, 20, shown[0] ? 0xe4 : 0x8f, shown[0] ? 0xe0 : 0x8a, shown[0] ? 0xd4 : 0x80);
    SDL_snprintf(line, sizeof line, "%d / %d CHARACTERS", (int)SDL_strlen(g_notes), NOTES_MAX);
    text(lx + 18, 388, line, 8, UI_WHITE);
    text(lx + 18, 402, "ALSO A FILE: AC1-WORKBENCH/RAVEN-NN-NOTES.TXT IN THE SAVE FOLDER.", 8, UI_WHITE);
    ui_footer(hud_w, ui->editing ? "TYPE ON THE KEYBOARD   ENTER NEW LINE   ESC / B DONE" : "A EDIT   B BACK", ui->msg);
}

void ac1wb_draw(ac1wb_ui *ui, float hud_w) {
    ui_back(hud_w);
    char right[64] = "";
    if (g_fly >= 0) SDL_snprintf(right, sizeof right, "FLYING AS %s", g_r[g_fly].pilot);
    for (char *c = right; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
    if (ui->page == AC1WB_PAGE_LIST) {
        ui_header(hud_w, "ARENA", "AC1 WORKBENCH", right[0] ? right : NULL);
        draw_list(ui, hud_w);
    } else if (ui->page == AC1WB_PAGE_RAVEN) {
        ui_header(hud_w, "AC1 WORKBENCH", "RAVEN", right[0] ? right : NULL);
        draw_raven(ui, hud_w);
    } else {
        ui_header(hud_w, "AC1 WORKBENCH", "NOTES", right[0] ? right : NULL);
        draw_notes(ui, hud_w);
    }
}
