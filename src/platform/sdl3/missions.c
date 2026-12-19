#include "missions.h"
#include "career.h"
#include "partner_gate.h"
#include "ui_style.h"

#include <SDL3/SDL.h>

#include <string.h>

#include "../../gen1/acr_gen1_mission.h"
#include "../../gen1/acr_gen1_custom.h"
#include "../../gen1/acr_gen1_stage.h"
#include "../../gen1/acr_gen1_battle.h"
#include "../../gen1/acr_gen1_faction.h"
#include "pref_path.h"
#include "acr_kitbash.h"
#include "../../gen1/acr_gen1_arena.h"
#include "../../model/acr_png.h"
#include "../../render/acr_render.h"
#include "arena.h"
#include "mail.h"
#include "sfx.h"
#include "net_relay.h"
#include "results.h"
#include "wingmen.h"
#include "challenges.h"
#include "raven_news.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define GOOD UI_GOOD
#define BAD UI_BAD

enum { MS_LIST, MS_BRIEF, MS_ASK, MS_REPORT, MS_FOLDERS, MS_ENDING,
       MS_CODE,    /* MY MISSIONS: typing a share code (docs/missions/SHARING.md) */
       MS_GET,     /* ... and fetching it from the relay */
       MS_STAND,   /* a mission's online standings (clear rate, fastest clears) */
       MS_HUB,     /* MY MISSIONS > X: the MISSION HUB, published missions to browse and get (2026-12-17) */
       MS_RATE,    /* ... rating (or reporting) one */
       MS_GRADE,   /* the mission grade, before the report (docs/missions/GRADES.md) */
       MS_CHAL,    /* MISSION > CHALLENGES: the daily and weekly challenges (challenges.h) */
       MS_STORY_END,   /* the Calder City story's ending (missions_story.inc) */
       MS_HIRE };  /* hiring a wingman (wingmen.h, docs/WINGMEN.md) */

/* The list's folders, one per game the missions come from (2026-11-29). */
enum { MF_AC1, MF_PP, MF_MOA, MF_ACR, MF_USER, MF_STORY, MF_COUNT };   /* MF_STORY: the Calder City story (missions_story.inc), last so older key scripts keep their rows */
static const char *const k_folder_name[MF_COUNT] = {
    "ARMORED CORE", "PROJECT PHANTASMA", "MASTER OF ARENA", "ARMORED CORE [R]", "MY MISSIONS", "CALDER CITY STORY",
};

#define LIST_ROWS 14
#define ENDING_MS (600 * 1000 / 60)   /* the disc's 600 frames, taken at 60 a second (not measured) */
#define ENDING_MIN_MS 3000            /* A skips it after this */
#define TEXT_SIZE 12.0f

typedef struct tex { uint32_t id; int w, h; } tex;

static struct missions_state {
    char import_dir[1024];
    acr_gen1_hangar *h;
    const acr_gen1_catalog *cat;
    acr_gen1_mission_list list;
    int moa;                        /* MoA missions read from the import */
    int screen, cur, top;
    int page, ask, view_only;
    tex pic[ACR_GEN1_MISSION_PAGES];
    int pic_for;                    /* the list row whose pictures are loaded, -1 none */
    tex report[3], digits, digits_red;
    int report_pic;                 /* 0..2 = RTIM 63..65 */
    int report_ms;
    acr_gen1_mission_report rep;
    int fight_row;
    rogue_fight fight;
    uint8_t rolled[ACR_GEN1_MISSIONS_MAX];   /* the variant rolled for each row, 0 = not yet */
    acr_gen1_mission_info shown;            /* M.cur as rolled: what the briefing shows */
    acr_gen1_mission_info fly;              /* the sortie as rolled */
    uint16_t foe_options;                   /* fighter 1's option bits (the challenger's after it comes) */
    char message[96];
    int message_ms, err, snd;
    int folder, fcur;                       /* the open folder; the folder screen's cursor */
    int vis[ACR_GEN1_MISSIONS_MAX], nvis;   /* the open folder's rows (list indices), in order */
    int pos;                                /* the cursor within vis (M.cur = vis[pos]) */
    int later;                              /* the open folder's jobs not offered yet (progress_rows) */
    int view;                               /* LEFT / RIGHT: 0 every client's jobs, else only that client's
                                             * (ACR_FACTION_MURAKUMO, CHROME, NEST) */
    char pin[48];                           /* the partner's offer, pinned on the folders and the list */
    int pin_on;                             /* the cursor is on it */
    /* Master of Arena's story (acr_gen1_moa_flow.h). The tables and mail
     * text are the disc's (the same in both copies); the story's progress
     * is in the mission record (g_record), which is each player's own. */
    acr_gen1_moa_tables moa_t;
    acr_gen1_moa_mail moa_mail[ACR_GEN1_MOA_MAILS];
    tex moa_pic[ACR_GEN1_MOA_MAILS];        /* each mail's first picture (loaded when read; never freed, so the copies share them) */
    uint8_t moa_pic_tried[ACR_GEN1_MOA_MAILS];
    int fly_offered;                        /* the sortie was on the story's list (it moves the story) */
    int chained;                            /* the sortie is the Final Mission after Enter Factory */
    int chain_next;                         /* a mission to start at once (19), -1 none */
    int chain_offered;                      /* the Enter Factory that started it was on the story's list */
    int chain_row;                          /* the Enter Factory row that started it (the list's cursor after) */
    int ending_ms;
    int fly_story;                          /* the sortie is story chapter fly_story - 1 (0: not from the story folder) */
    int story_end_due, story_page, story_ms;   /* the story's ending: due after the report; its page and time */
    /* The sortie's grade (our mission files; docs/missions/GRADES.md). */
    acr_gen1_grade_out gr;
    acr_gen1_hidden gr_hid[3];
    int gr_hids, gr_new_best, gr_ms, gr_secs, gr_enemies, gr_downed, gr_ap;
    unsigned gr_found_before;
} g_ms[2], *g_mp = &g_ms[0];
/* Split screen's two hubs (multiplayer step 5): each player has their own
 * copy of this screen (cursor, open briefing, pictures, rolled variants);
 * M is the copy in use. The records are swapped by missions_swap_record. */
#define M (*g_mp)

/* The Calder City story (missions_story.inc, included further down). */
static int story_reached(void);
static void story_open_folder(void);
static void story_after_fight(int success);
static void story_mail_register(void);

/* MY MISSIONS' share code (code_open .. code_poll, below). */
static const char k_code_chars[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   /* the relay's (no 0/O, 1/I) */
#define CODE_COLS 8
#define CODE_ROWS 5   /* 4 rows of letters, then DEL / PASTE / GET */
static char g_code[9];
static int g_kx, g_ky;
static relay_req *g_get;
static char g_get_code[10];
static int g_get_ok;
static char g_get_msg[120];
static void upper(const char *in, char *out, size_t cap);
static void brief_grades(const acr_gen1_mission_info *m, float x, float y, float w);
#define GRADE_SHOW_MS 2600   /* the grade screen's rows come in one by one, the letter last */
static int g_code_back;   /* where B goes from the code keyboard, and the fetch's end (MS_LIST or MS_HUB) */
static void hub_got_mark(void);
void missions_use_player(int who) {
    static int made;
    if (who && !made) {   /* player 2's copy starts as player 1's list, on the first screen */
        made = 1;
        g_ms[1] = g_ms[0];
        g_ms[1].screen = MS_FOLDERS;
        g_ms[1].cur = g_ms[1].top = g_ms[1].page = g_ms[1].pos = g_ms[1].fcur = 0;
        g_ms[1].pic_for = -1;
        SDL_memset(g_ms[1].pic, 0, sizeof g_ms[1].pic);
        g_ms[1].message_ms = 0;
        g_ms[1].pin[0] = 0; g_ms[1].pin_on = 0;
        SDL_memset(g_ms[1].rolled, 0, sizeof g_ms[1].rolled);
        g_ms[1].fly_offered = g_ms[1].chained = g_ms[1].chain_offered = g_ms[1].ending_ms = 0;
        g_ms[1].chain_next = -1;
    }
    g_mp = &g_ms[who ? 1 : 0];
}

static acr_gen1_mission_record g_record;

/* After a mission the player goes back to the main menu, not the mission
 * list (owner, 2026-12-08: "completing a mission should take the player back
 * to the main hub menu and not back into mission select menu. there should be
 * some hub opening transition"). g_home_now: a mission without a report just
 * ended, leave at once; g_home_open: this leave is the end of a mission, so
 * the hub opens with its own transition (ui_transition_start 3). */
static int g_home_now, g_home_open;
int missions_take_home_now(void) { const int h = g_home_now; g_home_now = 0; if (h) g_home_open = 1; return h; }
int missions_take_home_open(void) { const int h = g_home_open; g_home_open = 0; return h; }

/* Which folder a mission belongs to, by its id. */
static int folder_of(const acr_gen1_mission_info *m) {
    if (m->user) return MF_USER;   /* the player's mission files (load_user_missions) */
    if (m->own) return MF_ACR;
    if (!SDL_strncmp(m->id, "PP-", 3)) return MF_PP;
    if (!SDL_strncmp(m->id, "MOA-", 4)) return MF_MOA;
    if (!SDL_strncmp(m->id, "AC-", 3)) return MF_AC1;
    return MF_ACR;
}
/* Master of Arena's slot of a "MOA-NN" mission, -1 other. */
static int moa_slot(const acr_gen1_mission_info *m) {
    if (SDL_strncmp(m->id, "MOA-", 4)) return -1;
    const int s = SDL_atoi(m->id + 4);
    return s >= 0 && s < ACR_GEN1_MOA_SLOTS ? s : -1;
}
/* On the story's list now (acr_gen1_moa_offered); other games' missions always. */
static int story_offers(const acr_gen1_mission_info *m) {
    const int s = moa_slot(m);
    if (s < 0) return 1;
    acr_gen1_moa_marks mk;
    acr_gen1_moa_marks_of(&g_record, mk);
    return acr_gen1_moa_offered(&g_record.moa, &M.moa_t, mk, s);
}
/* Shown in its folder: on the story's list, or every one with the test
 * switch ACR_MISSIONS_ALL=1 (owner, 2026-12-02). */
static int listed(const acr_gen1_mission_info *m) {
    if (m->training) return 0;   /* the training: MISSION > TRAINING on the hub flies it (docs/TRAINING.md) */
    static int all = -1;
    if (all < 0) { const char *e = SDL_getenv("ACR_MISSIONS_ALL"); all = e && *e && *e != '0'; }
    return all || story_offers(m);
}
/* Progression (owner, 2026-12-13): in our own folder each client offers
 * only its next few jobs (acr_gen1_missions_progress); ACR_MISSIONS_ALL=1
 * shows them all. `rows` holds n list indices; returns how many stay. */
static int progress_rows(int f, int *rows, int n) {
    static int all = -1;
    if (all < 0) { const char *e = SDL_getenv("ACR_MISSIONS_ALL"); all = e && *e && *e != '0'; }
    if (f != MF_ACR || all) return n;
    return acr_gen1_missions_progress(&M.list, &g_record, rows, n, ACR_GEN1_MISSIONS_OPEN_PER_CLIENT);
}
static int folder_count(int f) {
    if (f == MF_STORY) return story_reached();
    int rows[ACR_GEN1_MISSIONS_MAX], n = 0;
    for (int i = 0; i < M.list.count; ++i) if (folder_of(&M.list.m[i]) == f && listed(&M.list.m[i])) rows[n++] = i;
    return progress_rows(f, rows, n);
}
/* LEFT / RIGHT shows one client's jobs only (Murakumo, Chrome, the Nest). */
static int client_of(int row) { return acr_faction_of_client(M.list.m[row].requester); }
static void client_filter(void) {
    if (!M.view) return;
    int n = 0;
    for (int k = 0; k < M.nvis; ++k) if (client_of(M.vis[k]) == M.view) M.vis[n++] = M.vis[k];
    M.nvis = n;
}
static void open_folder(int f) {
    M.folder = f;
    if (f == MF_STORY) { story_open_folder(); return; }
    M.nvis = 0;
    for (int i = 0; i < M.list.count; ++i)
        if (folder_of(&M.list.m[i]) == f && listed(&M.list.m[i])) M.vis[M.nvis++] = i;
    int fly = 0;
    for (int k = 0; k < M.nvis; ++k) fly += M.list.m[M.vis[k]].playable;
    M.nvis = progress_rows(f, M.vis, M.nvis);
    for (int k = 0; k < M.nvis; ++k) fly -= M.list.m[M.vis[k]].playable;
    M.later = fly;   /* jobs the clients hold back until you clear more */
    client_filter();
    M.pos = M.top = 0;
    M.cur = M.nvis ? M.vis[0] : 0;
}
/* The open folder's rows again after a fight (the story may have moved: a
 * mission won leaves the list, new ones come), the cursor on `row` if it
 * is still listed, else as near its old place as the list allows. Before,
 * the old rows stayed until the folder was opened again and the cursor
 * could sit on a mission that isn't listed (the Final Mission after the
 * chain: A opened its briefing). */
static void scroll_to_cursor(void);
static void refresh_folder(int row) {
    const int pos = M.pos;
    open_folder(M.folder);
    M.pos = M.nvis ? SDL_min(pos, M.nvis - 1) : 0;
    for (int k = 0; k < M.nvis; ++k) if (M.vis[k] == row) M.pos = k;
    M.cur = M.nvis ? M.vis[M.pos] : 0;
    scroll_to_cursor();
}

acr_gen1_mission_record *missions_record(void) { return &g_record; }
static int g_gate;   /* split screen: confirming asks about player 2 first */
void missions_partner_gate(int on) { g_gate = on; }
/* The fight being booked was flown together (split screen or online co-op).
 * Only a solo Enter Factory chains into the Final Mission: one flown
 * together books Enter Factory as the finale, as split screen did before
 * the two hubs (a partner merely being connected doesn't count). */
static int g_together;
void missions_set_together(int on) { g_together = on; }
void missions_set_pin(const char *label) {
    SDL_strlcpy(M.pin, label ? label : "", sizeof M.pin);
    if (!M.pin[0]) M.pin_on = 0;
}
void missions_go(void) { M.screen = MS_LIST; }
static acr_gen1_mission_record g_record_other;   /* split screen: the other player's */
void missions_swap_record(void) {
    const acr_gen1_mission_record t = g_record;
    g_record = g_record_other; g_record_other = t;
}

static void say(const char *t) {
    SDL_strlcpy(M.message, t, sizeof M.message);
    M.message_ms = 2500;
    M.err = 1;
}
void missions_say(const char *t) { say(t); M.err = 0; }

/* 1234567 -> "1,234,567" */
static void num(long v, char *out, size_t cap) {
    char t[32];
    const int neg = v < 0;
    unsigned long u = (unsigned long)(neg ? -v : v);
    int n = 0, k = 0;
    do { if (k && k % 3 == 0) t[n++] = ','; t[n++] = (char)('0' + u % 10u); u /= 10u; ++k; } while (u && n < 28);
    if (neg) t[n++] = '-';
    size_t o = 0;
    for (int i = n - 1; i >= 0 && o + 1 < cap; --i) out[o++] = t[i];
    out[o] = 0;
}

/* ---- pictures ---- */

static tex load_png(const char *path) {
    tex t = { 0, 0, 0 };
    size_t size = 0;
    uint8_t *data = SDL_LoadFile(path, &size);
    if (!data) return t;
    acr_image img;
    const int ok = acr_png_decode(data, size, &img);
    SDL_free(data);
    if (!ok) return t;
    uint8_t *rgba = SDL_malloc((size_t)img.w * img.h * 4);
    if (rgba) {
        if (img.indexed) for (int i = 0; i < img.w * img.h; ++i) SDL_memcpy(rgba + 4 * i, img.palette[img.pixels[i]], 4);
        else SDL_memcpy(rgba, img.pixels, (size_t)img.w * img.h * 4);
        t.id = acr_render_texture(rgba, img.w, img.h, 1);
        t.w = img.w;
        t.h = img.h;
        SDL_free(rgba);
    }
    acr_image_free(&img);
    return t;
}

static void load_pictures(int row) {
    if (M.pic_for == row) return;
    SDL_memset(M.pic, 0, sizeof M.pic);   /* the old textures stay with the renderer; few and small */
    M.pic_for = row;
    const acr_gen1_mission_info *m = &M.list.m[row];
    const int pp = !SDL_strncmp(m->id, "PP-", 3);
    if (m->own || (SDL_strncmp(m->id, "MOA-", 4) && !pp)) return;
    const int slot = SDL_atoi(m->id + (pp ? 3 : 4));
    for (int k = 0; k < m->pictures && k < ACR_GEN1_MISSION_PAGES; ++k) {
        char path[1300];
        SDL_snprintf(path, sizeof path, "%s/missions/%s%02d-pic-%d.png", M.import_dir, pp ? "pp-" : "", slot, k);
        M.pic[k] = load_png(path);
    }
}

/* ---- Master of Arena's mail in the inbox (mail.h) ---- */

/* The inbox shows plain text: the disc's "@1".."@0" highlights and "%n"
 * picture marks come out (the picture is drawn above the text). */
static void clean_markup(char *b) {
    char *w = b;
    for (const char *r = b; *r; ++r) {
        if ((r[0] == '@' || r[0] == '%') && r[1] >= '0' && r[1] <= '9') { ++r; continue; }
        *w++ = *r;
    }
    *w = 0;
}
static int moa_mail_rows(int *out) { return acr_gen1_moa_mail_list(&g_record.moa, out, ACR_GEN1_MOA_MAILS); }
static int src_count(void) { int k[ACR_GEN1_MOA_MAILS]; return moa_mail_rows(k); }
static void src_get(int i, const char **from, const char **subject, const char **body, int *read) {
    int k[ACR_GEN1_MOA_MAILS];
    const int n = moa_mail_rows(k);
    if (i < 0 || i >= n) return;
    const acr_gen1_moa_mail *m = &M.moa_mail[k[i]];
    *from = m->sender; *subject = m->subject; *body = m->body;
    *read = (g_record.moa.mail[k[i]] & 2) != 0;
}
static int g_record_dirty;   /* the save changed (a mail was read): main.c saves it */
static void src_mark_read(int i) {
    int k[ACR_GEN1_MOA_MAILS];
    if (i < 0 || i >= moa_mail_rows(k)) return;
    g_record.moa.mail[k[i]] |= 2;
    g_record_dirty = 1;
}
static tex load_png(const char *path);
static float src_picture(int i, float x, float y, float w, float h) {
    int k[ACR_GEN1_MOA_MAILS];
    if (i < 0 || i >= moa_mail_rows(k)) return 0;
    const int m = k[i];
    if (!M.moa_mail[m].pictures) return 0;
    if (!M.moa_pic_tried[m]) {
        char path[1300];
        SDL_snprintf(path, sizeof path, "%s/missions/mail-%02d-pic-0.png", M.import_dir, m);
        M.moa_pic[m] = load_png(path);
        M.moa_pic_tried[m] = 1;
    }
    const tex *t = &M.moa_pic[m];
    if (!t->id || t->w <= 0 || t->h <= 0) return 0;
    float s = SDL_min(w / (float)t->w, h / (float)t->h);
    if (s > 2) s = 2;
    acr_hud_sprite(t->id, t->w, t->h, 0, 0, (float)t->w, (float)t->h, x, y, (float)t->w * s, (float)t->h * s,
                   255, 255, 255, 255, ACR_HUD_ALPHA);
    return (float)t->h * s;
}
static const mail_game k_moa_mail_source = { src_count, src_get, src_mark_read, src_picture };

int missions_take_save(void) { const int d = g_record_dirty; g_record_dirty = 0; return d; }
/* main.c adopted a save from before the story (acr_gen1_moa_adopt): the
 * record changed, so it is saved like a read mail is. */
void missions_story_adopted(void) { g_record_dirty = 1; }
void missions_record_changed(void) { g_record_dirty = 1; }

/* Delivers the story's due mail (0x800A24FC); NEW MAIL for the newest. */
int missions_mail_check(void) {
    if (!M.import_dir[0]) return 0;   /* before missions_init: no tables yet */
    acr_gen1_moa_marks mk;
    acr_gen1_moa_marks_of(&g_record, mk);
    int got[ACR_GEN1_MOA_MAILS];
    const int n = acr_gen1_moa_mail_deliver(&g_record.moa, &M.moa_t, mk, got, ACR_GEN1_MOA_MAILS);
    if (n > 0) {
        mail_game_arrived(M.moa_mail[got[n - 1]].sender);
        SDL_Log("missions: %d Master of Arena mail(s) arrived (chapter %d)", n, g_record.moa.chapter);
        g_record_dirty = 1;
    }
    return n;
}

/* After an arena fight: the story's four rank gates (0x800BC900). */
int missions_arena_done(int moa_rank, int first_win) {
    const int pts = g_record.moa.points;
    const int moved = acr_gen1_moa_after_arena(&g_record.moa, moa_rank, first_win);
    if (g_record.moa.points != pts) g_record_dirty = 1;
    if (moved) { SDL_Log("missions: Master of Arena chapter %d (arena rank %d)", g_record.moa.chapter, moa_rank); g_record_dirty = 1; }
    missions_mail_check();
    return moved;
}

/* ---- setup ---- */

/* The player's own mission files (2026-12-10, mission builder stage 1;
 * docs/missions/MY-MISSIONS.md): every .toml file in the "missions" folder
 * of the game's folder (acr_pref_path), made if missing. They are listed in
 * the MY MISSIONS folder; a file that doesn't read is left out, with the
 * reason in the log. */
static int name_order(const void *a, const void *b) {
    return SDL_strcasecmp(*(const char *const *)a, *(const char *const *)b);
}
/* 1 when a line of the file starts with kit_ (its own map). */
static int has_kit_line(const char *t) {
    for (const char *p = t; p && *p; ) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!SDL_strncmp(p, "kit_", 4)) return 1;
        p = SDL_strchr(p, '\n');
        if (p) ++p;
    }
    return 0;
}
static char g_user_dir[1100];   /* that folder, shown on the folder screen */
static void load_user_missions(const char *import_dir) {
    acr_gen1_custom_user_clear();
    char *base = acr_pref_path();
    if (!base) return;
    char *dir = g_user_dir;
    SDL_snprintf(g_user_dir, sizeof g_user_dir, "%smissions", base);
    SDL_free(base);
    SDL_CreateDirectory(dir);
    int n = 0;
    char **names = SDL_GlobDirectory(dir, "*.toml", SDL_GLOB_CASEINSENSITIVE, &n);
    if (!names) return;
    SDL_qsort(names, (size_t)n, sizeof *names, name_order);
    int ok = 0, slot = ACR_KITBASH_PLAYER_FIRST;
    char stages[1200];
    SDL_snprintf(stages, sizeof stages, "%s/stages", import_dir);
    for (int i = 0; i < n; ++i) {
        char path[1400], err[200];
        SDL_snprintf(path, sizeof path, "%s/%s", g_user_dir, names[i]);
        size_t len = 0;
        char *t = SDL_LoadFile(path, &len);
        if (!t) continue;
        if (len > 256 * 1024) { SDL_Log("missions: %s: too big for a mission file", names[i]); SDL_free(t); continue; }
        /* Its own map (kit_ lines, docs/missions/BUILDER.md): built from this
         * import's disc maps into the next player map stage, and the file
         * flown there (its map line put last, so it wins). Without the
         * source discs the map isn't built and the mission shows greyed. */
        char *use = t;
        size_t use_len = len;
        if (has_kit_line(t)) {
            {
                if (slot >= ACR_KITBASH_BUILDER_ID) { SDL_Log("missions: %s left out: too many missions with their own map", names[i]); SDL_free(t); continue; }
                const int got = acr_kitbash_player_build(t, len, slot, stages, err, sizeof err);
                if (got == 0) { SDL_Log("missions: %s left out: its map: %s", names[i], err); SDL_free(t); continue; }
                if (got == 1) SDL_Log("missions: %s: its map built as stage %d", names[i], slot);
                if (got == -1) SDL_Log("missions: %s: its map needs a disc this import lacks", names[i]);
                use = SDL_malloc(len + 32);
                if (!use) { SDL_free(t); continue; }
                SDL_memcpy(use, t, len);
                use_len = len + (size_t)SDL_snprintf(use + len, 32, "\nmap = %d\n", slot);
                ++slot;
            }
        }
        if (acr_gen1_custom_user_add(names[i], use, use_len, err, sizeof err)) ++ok;
        else SDL_Log("missions: %s left out: %s", names[i], err);
        if (use != t) SDL_free(use);
        SDL_free(t);
    }
    SDL_free(names);
    if (n) SDL_Log("missions: %d of %d player mission files in %s", ok, n, dir);
}

static void build_list(void);
static void roll_variants(void);
/* Each frame: the shared mission's answer. Saved, checked, then the list
 * read again with it in (the cursor on it). */
static void code_poll(void) {
    int status;
    const char *body;
    if (!g_get || !relay_done(g_get, &status, &body)) return;
    size_t len = 0;
    const char *file = status == 200 && body ? acr_gen1_custom_share_file(body, SDL_strlen(body), &len) : NULL;
    char err[200] = "", name[32];
    SDL_snprintf(name, sizeof name, "shared-%s.toml", g_get_code);
    if (status == 0) SDL_strlcpy(g_get_msg, "COULDN'T REACH THE SHARING SERVER.", sizeof g_get_msg);
    else if (status == 404 && body && SDL_strstr(body, "removed")) SDL_strlcpy(g_get_msg, "THAT MISSION WAS TAKEN DOWN.", sizeof g_get_msg);
    else if (status == 404) SDL_strlcpy(g_get_msg, "NO MISSION HAS THAT CODE.", sizeof g_get_msg);
    else if (status != 200) SDL_snprintf(g_get_msg, sizeof g_get_msg, "THE SERVER SAID NO (%d).", status);
    else if (!file || !acr_gen1_custom_user_check(file, len, err, sizeof err)) {
        SDL_strlcpy(g_get_msg, "THAT ISN'T A MISSION THIS GAME CAN READ (A NEWER GAME MAY).", sizeof g_get_msg);
        SDL_Log("missions: shared %s doesn't read: %s", g_get_code, err);
    } else {
        char path[1300];
        SDL_snprintf(path, sizeof path, "%s/%s", g_user_dir, name);
        if (!g_user_dir[0] || !acr_save_file(path, file, len)) SDL_strlcpy(g_get_msg, "COULDN'T SAVE IT IN THE MY MISSIONS FOLDER.", sizeof g_get_msg);
        else {
            SDL_Log("missions: shared %s saved as %s", g_get_code, path);
            hub_got_mark();
            build_list();
            roll_variants();
            open_folder(MF_USER);
            char id[ACR_GEN1_MISSION_ID];
            acr_gen1_custom_user_id(name, id);
            const acr_gen1_mission_info *got = NULL;
            for (int k = 0; k < M.nvis; ++k)
                if (!SDL_strcmp(M.list.m[M.vis[k]].id, id)) { M.pos = k; M.cur = M.vis[k]; got = &M.list.m[M.vis[k]]; }
            scroll_to_cursor();
            char up[48];
            upper(got ? got->name : "IT", up, sizeof up);
            g_get_ok = got != NULL;
            if (!got) SDL_strlcpy(g_get_msg, "SAVED, BUT IT DIDN'T LOAD: SEE THE LOG.", sizeof g_get_msg);
            else if (!got->playable) SDL_snprintf(g_get_msg, sizeof g_get_msg, "GOT %s. IT NEEDS A DISC YOUR IMPORT LACKS: ITS BRIEFING SAYS WHICH.", up);
            else SDL_snprintf(g_get_msg, sizeof g_get_msg, "GOT %s. IT'S IN MY MISSIONS.", up);
        }
    }
    if (!g_get_ok) SDL_Log("missions: shared %s: status %d: %.200s", g_get_code, status, body ? body : "");
    sfx_ui(g_get_ok ? SFX_UI_OK : SFX_UI_BACK);
    relay_free(g_get);
    g_get = NULL;
}

/* The mission list: P4's, ours, the player's (MY MISSIONS), the discs'.
 * Again after a shared mission comes in (the rows move: rolled variants
 * start over). */
static void build_list(void) {
    const char *import_dir = M.import_dir;
    char path[1300];
    SDL_snprintf(path, sizeof path, "%s/missions/missions.toml", import_dir);
    char *t = SDL_LoadFile(path, NULL);
    load_user_missions(import_dir);
    M.moa = acr_gen1_missions_build(&M.list, t);
    SDL_free(t);
    SDL_memset(M.rolled, 0, sizeof M.rolled);
    M.pic_for = -1;
    /* Project Phantasma's missions (2026-11-27), after MoA's. */
    SDL_snprintf(path, sizeof path, "%s/missions/missions-pp.toml", import_dir);
    t = SDL_LoadFile(path, NULL);
    if (t) SDL_Log("missions: %d Project Phantasma missions", acr_gen1_missions_append(&M.list, t));
    SDL_free(t);
    /* Our mission files on Project Phantasma's or Armored Core's maps fly
     * only with that disc imported (its maps under stages/50..66 or
     * stages/101..160); without it they show greyed, and the briefing says
     * which disc. Armored Core's maps came in 2026-12-08 (PR 370): an import
     * of that disc from before then has to be done again. */
    for (int i = 0; i < M.list.count; ++i) {
        acr_gen1_mission_info *m = &M.list.m[i];
        if (!m->custom || m->map < 20) continue;
        SDL_snprintf(path, sizeof path, "%s/stages/%02d/stage.toml", import_dir, m->map);
        SDL_IOStream *f = SDL_IOFromFile(path, "rb");
        if (f) SDL_CloseIO(f);
        else m->playable = 0;
    }
    acr_gen1_moa_windows(&M.list, &M.moa_t);
}

void missions_init(const char *import_dir, acr_gen1_hangar *hangar, const acr_gen1_catalog *cat) {
    SDL_strlcpy(M.import_dir, import_dir, sizeof M.import_dir);
    M.h = hangar;
    M.cat = cat;
    char path[1300];
    build_list();
    char *t;
    for (int k = 0; k < 3; ++k) {
        SDL_snprintf(path, sizeof path, "%s/missions/report-%d.png", import_dir, 63 + k);
        M.report[k] = load_png(path);
    }
    SDL_snprintf(path, sizeof path, "%s/missions/report-digits.png", import_dir);
    M.digits = load_png(path);
    SDL_snprintf(path, sizeof path, "%s/missions/report-digits-red.png", import_dir);
    M.digits_red = load_png(path);
    M.pic_for = -1;
    M.screen = MS_LIST;
    M.chain_next = -1;
    /* Master of Arena's story: the chapter windows (build_list) and the mail (2026-12-02). */
    SDL_snprintf(path, sizeof path, "%s/missions/mail-moa.toml", import_dir);
    t = SDL_LoadFile(path, NULL);
    const int mails = acr_gen1_moa_mail_read(t, &M.moa_t, M.moa_mail);
    SDL_free(t);
    for (int k = 0; k < ACR_GEN1_MOA_MAILS; ++k) clean_markup(M.moa_mail[k].body);
    SDL_Log("missions: %d Master of Arena mails", mails);
    mail_set_game(MAIL_FOLDER_MOA, &k_moa_mail_source);
    story_mail_register();
}

/* Each mission with variants gets one rolled when the screen opens, kept
 * until it is flown (so the list, the briefing and the sortie agree).
 * Testing aid: ACR_MISSION_VARIANT=1|2|3 picks it instead. */
static void roll_variants(void) {
    const char *force = SDL_getenv("ACR_MISSION_VARIANT");
    for (int i = 0; i < M.list.count; ++i) {
        if (!M.list.m[i].variants || M.rolled[i]) continue;
        int v = force ? SDL_atoi(force) : acr_gen1_mission_roll((uint32_t)SDL_rand_bits());
        if (v < 1 || v > M.list.m[i].variants) v = 1;
        M.rolled[i] = (uint8_t)v;
        SDL_Log("missions: %s rolled variant %d (%s)", M.list.m[i].id, v, acr_gen1_mission_variant_name(v));
    }
}

/* Row `row` as rolled. */
static void as_rolled(int row, acr_gen1_mission_info *out) {
    acr_gen1_mission_variant(&M.list.m[row], M.rolled[row] ? M.rolled[row] : 1, out);
}

/* A daily / weekly challenge being flown (challenges.h): its twists are
 * armed (acr_gen1_challenge_arm) until it ends. */
static acr_gen1_challenge g_chal;
static int g_chal_on;
static void chal_disarm(void) { g_chal_on = 0; acr_gen1_challenge_arm(NULL, 0); }
int missions_challenge(void) { return g_chal_on; }

void missions_open(void) {
    chal_disarm();
    roll_variants();
    M.screen = MS_FOLDERS;
    M.cur = M.top = 0;
    M.message[0] = 0;
    M.message_ms = 0;
}

/* ---- sortie ---- */

static void scroll_to_cursor(void);

const rogue_fight *missions_fight_info(void) { return &M.fight; }
int32_t missions_round_ms(void) { return M.fly.time_ms; }
uint16_t missions_foe_options(void) { return M.foe_options; }
int missions_rule(void) { return M.fly.rule; }
int missions_solo(void) { return !M.fly.own && acr_gen1_mission_map_ok(M.fly.map); }
int missions_variant(void) { return M.fly.variant; }
int missions_custom(void) { return M.fly.custom; }
int missions_squad(void) { return M.fly.custom ? M.fly.squad : 0; }
int missions_squad_intro(void) { return M.fly.custom && M.fly.squad && M.fly.squad_intro; }
int missions_fog(float *start, float *end) {
    if (!M.fly.custom || M.fly.fog_end <= M.fly.fog_start) return 0;
    *start = (float)M.fly.fog_start; *end = (float)M.fly.fog_end;
    return 1;
}
int missions_dust(void) { return M.fly.custom && M.fly.dust; }
int missions_music(void) { return M.fly.custom ? M.fly.music : -1; }
const char *missions_fly_name(void) { return M.fly.name; }
void missions_squad_scale(int *ap_pct, int *damage_pct) {
    *ap_pct = M.fly.custom && M.fly.squad_ap_pct ? M.fly.squad_ap_pct : 100;
    *damage_pct = M.fly.custom && M.fly.squad_damage_pct ? M.fly.squad_damage_pct : 100;
}
int missions_squad_spot(int k, int32_t at[4]) {
    if (!M.fly.custom || k < 0 || k >= M.fly.squad) return 0;
    memcpy(at, M.fly.squad_at[k], sizeof M.fly.squad_at[k]);
    return 1;
}
int32_t missions_extra_ms(void) { return M.fly.extra_ms; }

const char *missions_radio(int event) {
    if (M.fly.rule != ACR_GEN1_OWN_P4_ALTERED) return NULL;
    /* The mockup's variant-3 briefing as radio (the user, 2026-11-25), less
     * "the examiner flies a light build" (it flies its usual one), and the
     * Nest's words when the challenger comes. */
    return event == 0 ? "NEST: A shortened test today. Win, and you're through."
         : event == 1 ? "NEST: Continue the test." : NULL;
}

int missions_challenger(void) {
    const acr_gen1_rogue_foe *f = M.fly.late_ac[0] ? arena_find_ac(M.fly.late_ac) : NULL;
    if (!f) return 0;
    rogue_fight *g = &M.fight;
    for (int s = 0; s < SLOT_COUNT; ++s) g->parts[1][s] = f->parts[s];
    memcpy(g->colours[1], f->colours, sizeof g->colours[1]);
    g->plus[1] = f->ai.rebel;
    g->ai = f->ai;
    if (f->ac[0] && f->pilot[0]) SDL_snprintf(g->name[1], sizeof g->name[1], "%s / %s", f->ac, f->pilot);
    else SDL_strlcpy(g->name[1], f->ac[0] ? f->ac : f->pilot, sizeof g->name[1]);
    M.foe_options = f->options;
    return 1;
}

static int prepare_sortie(void) {
    acr_gen1_mission_info *m = &M.fly;
    as_rolled(M.cur, m);
    if (!m->playable || !M.h) return 0;
    M.foe_options = m->foe_set ? m->foe_options : M.h->options;
    rogue_fight *g = &M.fight;
    SDL_zero(*g);
    /* The mission's opponent (P4: the examiner from the user's card, flown
     * by the balanced AI in main.c); without one, a copy of the player's AC. */
    for (int s = 0; s < SLOT_COUNT; ++s) {
        g->parts[0][s] = M.h->fitted[s];
        g->parts[1][s] = m->foe_set ? m->foe_parts[s] : M.h->fitted[s];
    }
    memcpy(g->colours[0], M.h->colours, sizeof g->colours[0]);
    if (m->foe_set) memcpy(g->colours[1], m->foe_colours, sizeof g->colours[1]);
    else memcpy(g->colours[1], M.h->colours, sizeof g->colours[1]);
    g->stage = m->map;
    SDL_snprintf(g->name[0], sizeof g->name[0], "%s / %s", M.h->ac_name, M.h->pilot_name);
    if (m->foe_ac[0]) SDL_snprintf(g->name[1], sizeof g->name[1], "%s / %s", m->foe_ac, m->foe_pilot);
    else SDL_strlcpy(g->name[1], m->foe_pilot[0] ? m->foe_pilot : "OPPONENT", sizeof g->name[1]);
    /* A mission file's squad (acr_gen1_custom.h): enemy ACs 1..3 from the
     * file's AI Battle card, each with its own weapons, names and pilot. */
    for (int k = 0; m->custom && k < m->squad && k < 3; ++k) {
        for (int s = 0; s < SLOT_COUNT; ++s) g->parts[1 + k][s] = m->squad_parts[k][s];
        memcpy(g->colours[1 + k], m->squad_colours, sizeof g->colours[1 + k]);
        SDL_snprintf(g->name[1 + k], sizeof g->name[1 + k], "%s / %s", m->squad_ac[k], m->squad_pilot[k]);
        acr_gen1_ai_preset(k == 0 ? &g->ai : &g->pair_ai[k - 1], m->squad_ai[k]);
    }
    if (m->custom && m->squad) M.foe_options = m->squad_options;
    M.fight_row = M.cur;
    M.fly_story = M.folder == MF_STORY && M.nvis ? M.pos + 1 : 0;
    M.fly_offered = story_offers(m);
    M.chained = 0;
    return 1;
}

int missions_launch(const char *id) {
    missions_open();
    for (int i = 0; i < M.list.count; ++i)
        if (!SDL_strcasecmp(M.list.m[i].id, id)) {
            open_folder(folder_of(&M.list.m[i]));
            for (int k = 0; k < M.nvis; ++k) if (M.vis[k] == i) M.pos = k;
            M.cur = i;
            M.screen = MS_LIST;
            scroll_to_cursor();
            if (prepare_sortie()) { SDL_Log("missions: %s launched directly (ACR_MISSION)", id); return 1; }
            break;
        }
    SDL_Log("missions: ACR_MISSION=%s: no such playable mission", id);
    return 0;
}

void missions_open_challenges(void) {
    missions_open();
    challenges_open();
    for (int k = 0; k < ACR_GEN1_CHAL_KINDS; ++k) {   /* its map's disc imported? */
        const char *id = challenges_mission_of(k);
        int ok = 0;
        for (int i = 0; id && i < M.list.count; ++i)
            if (!SDL_strcmp(M.list.m[i].id, id) && M.list.m[i].custom) ok = M.list.m[i].playable;
        challenges_set_flyable(k, ok);
    }
    M.screen = MS_CHAL;
}

/* CHALLENGES > A: the challenge's mission with its twists armed. The list
 * row stays as it is (the twists only reach this sortie): the mission file
 * read again with them gives the clock, haze and squad numbers. */
static int chal_fly(void) {
    const acr_gen1_challenge *c = challenges_chosen();
    if (!c) return 0;
    for (int i = 0; i < M.list.count; ++i) {
        if (SDL_strcmp(M.list.m[i].id, c->mission) || !M.list.m[i].custom) continue;
        if (!M.list.m[i].playable) break;
        M.cur = i;
        wingmen_cancel();   /* a challenge is flown alone (its leaderboard): no hired wingman left over */
        if (!prepare_sortie()) break;
        g_chal = *c;
        g_chal_on = 1;
        acr_gen1_challenge_arm(c->mission, c->twists);
        static acr_gen1_custom f;
        static acr_gen1_mission_info tw;
        if (acr_gen1_custom_find(c->mission, &f)) {
            acr_gen1_custom_info(&f, &tw);
            M.fly.time_ms = tw.time_ms;
            M.fly.fog_start = tw.fog_start;
            M.fly.fog_end = tw.fog_end;
            M.fly.squad_ap_pct = tw.squad_ap_pct;
            M.fly.squad_damage_pct = tw.squad_damage_pct;
        }
        SDL_Log("missions: challenge %s: %s with twists %u (clock %d ms)", c->board, c->mission, c->twists, (int)M.fly.time_ms);
        return 1;
    }
    say(M.list.count ? "THIS CHALLENGE'S MAP NEEDS ITS DISC IMPORTED (SETTINGS > RE-IMPORT DISC)."
                     : "CHALLENGES NEED MASTER OF ARENA IMPORTED.");
    M.err = 1;
    return 0;
}

int missions_launch_variant(const char *id, int variant) {
    missions_open();
    for (int i = 0; i < M.list.count; ++i)
        if (!SDL_strcasecmp(M.list.m[i].id, id)) {
            open_folder(folder_of(&M.list.m[i]));
            for (int k = 0; k < M.nvis; ++k) if (M.vis[k] == i) M.pos = k;
            M.cur = i;
            M.screen = MS_LIST;
            scroll_to_cursor();
            if (variant > 0) M.rolled[i] = (uint8_t)variant;   /* the picker's variant, not one rolled here */
            if (prepare_sortie()) { SDL_Log("missions: %s (variant %d) prepared for a partner's sortie", id, variant); return 1; }
            break;
        }
    SDL_Log("missions: partner's mission %s: not playable here", id);
    return 0;
}

const char *missions_fly_id(void) { return M.fly.id; }
/* Saved replays (replay_file.h): a mission's replay sets the mission up as
 * flown (its file, map rules, fog) without a sortie; done puts back what was. */
static acr_gen1_mission_info g_replay_was;
static int g_replay_use;
int missions_replay_use(const char *id, int variant) {
    for (int i = 0; id && id[0] && i < M.list.count; ++i)
        if (!SDL_strcasecmp(M.list.m[i].id, id)) {
            if (!g_replay_use) g_replay_was = M.fly;
            g_replay_use = 1;
            acr_gen1_mission_variant(&M.list.m[i], variant > 0 ? variant : 1, &M.fly);
            return 1;
        }
    return 0;
}
void missions_replay_done(void) {
    if (g_replay_use) M.fly = g_replay_was;
    g_replay_use = 0;
}
int missions_training(void) { return M.fly.custom && M.fly.training; }
int missions_training_done(void) {
    for (int i = 0; i < M.list.count; ++i)
        if (M.list.m[i].training && (acr_gen1_mission_flags(&g_record, M.list.m[i].id) & ACR_GEN1_MISSION_DONE_BIT)) return 1;
    return 0;
}

static int g_kills;
void missions_set_kills(int kills) { g_kills = kills < 0 ? 0 : kills; }
static int g_time_ms;   /* how long the mission took (0 unknown), for its online result */
void missions_set_time(int ms) { g_time_ms = ms > 0 ? ms : 0; }
static int g_fight_ms;   /* the fight's live time, clock or not (challenges) */
void missions_set_fight_ms(int ms) { g_fight_ms = ms > 0 ? ms : 0; }
/* Mission grades: how long the sortie took and its enemies (main.c, before missions_fight_over). */
static int g_tally_secs, g_tally_enemies, g_tally_downed;
void missions_set_tally(int secs, int enemies, int downed) {
    g_tally_secs = secs > 0 ? secs : 0;
    g_tally_enemies = enemies > 0 ? enemies : 0;
    g_tally_downed = downed > 0 ? downed : 0;
}

/* A mission's hidden objectives: its file's, else the two picked from its id. */
static int hidden_of(const acr_gen1_mission_info *m, acr_gen1_hidden h[3]) {
    if (m->hiddens) { memcpy(h, m->hidden, sizeof m->hidden); return m->hiddens; }
    return acr_gen1_hidden_default(m->id, h);
}
static int graded(const acr_gen1_mission_info *m) { return m->custom && !m->training; }
static results_standings g_stand;
static int32_t pay_of(const acr_gen1_mission_info *m) { return m->reward; }
int missions_drop_intro(void) { return M.fly.drop_intro; }
int missions_battle_intro(void) { return M.fly.custom && M.fly.battle_intro; }
int missions_intro_style(void) { return M.fly.custom ? M.fly.battle_intro : 0; }
int missions_start_at(int32_t at[4]) {
    if (!M.fly.start_on) return 0;
    for (int i = 0; i < 4; ++i) at[i] = M.fly.start_at[i];
    return 1;
}
int missions_side_b_at(int32_t at[4]) {
    if (!M.fly.side_b_on) return 0;
    for (int i = 0; i < 4; ++i) at[i] = M.fly.side_b_at[i];
    return 1;
}

/* The mission file being flown (read once a mission). */
static const acr_gen1_custom *own_file(void) {
    static acr_gen1_custom c;
    static char id[ACR_GEN1_MISSION_ID];
    if (!M.fly.custom) return NULL;
    if (SDL_strcmp(id, M.fly.id)) {
        id[0] = 0;
        if (!acr_gen1_custom_find(M.fly.id, &c)) return NULL;
        SDL_strlcpy(id, M.fly.id, sizeof id);
    }
    return &c;
}

/* Our mission files' `needs` (2026-12-13): a raid stays SIGNAL LOST until
 * the Uplink Hack that locates it is cleared on this save. */
static int locked(const acr_gen1_mission_info *m) { return acr_gen1_mission_locked(&g_record, m, NULL); }

int missions_acu_names(int placement, const char **ac, const char **pilot, int *tactic) {
    const acr_gen1_custom *c = own_file();
    const int k = placement - 50;
    if (!c || k < 0 || k >= c->adds || c->add[k].src != ACR_GEN1_CUSTOM_ADD_ACU || c->add[k].umap >= c->acus) return 0;
    const int a = c->add[k].umap;
    if (ac) *ac = c->acu[a].ac;
    if (pilot) *pilot = c->acu[a].pilot;
    if (tactic) *tactic = c->acu[a].tactic;
    return 1;
}

/* The flown mission's boss AC (`boss` line, 2026-12-17): its pilot's own
 * line k (0 opening, 1 phase 2, 2 phase 3, 3 down; NULL: the file has
 * none) and the song for its phase 3 (-1 none). */
const char *missions_boss_line(int k) {
    const acr_gen1_custom *c = own_file();
    if (!c || !c->boss || k < 0 || k >= c->boss_lines || !c->boss_line[k][0]) return NULL;
    return c->boss_line[k];
}
int missions_boss_music(void) {
    const acr_gen1_custom *c = own_file();
    return c && c->boss ? c->boss_music : -1;
}

/* Enemy AC pilots' lines (owner, 2026-12-14: "enemy AC's in missions should
 * get their own intros and voice lines"), by their tactic and the moment.
 * Made up; shown in the radio box as "PILOT: line". */
const char *missions_pilot_line(int tactic, int event, unsigned seed) {
    static const char *const k_lines[ACR_GEN1_ACU_TACTICS][MISSIONS_PILOT_EVENTS][3] = {
        {   /* BALANCED */
            { "Target confirmed. Engaging.", "Nothing personal, Raven. Just the job.", "Stay sharp. This one's good." },
            { "Armor's holding. Keep pressing.", "You hit harder than the file said.", "Taking damage. Adjusting." },
            { "We lost one! Tighten up!", "Damn it... Cover the gap!", "They're down. Don't let it be for nothing." },
            { "You're slowing down, Raven.", "Almost done here.", "Your AC won't take much more." },
            { "System failure... pulling out...", "Can't... hold it...", "Mission... failed..." },
        },
        {   /* RUSH */
            { "Fresh meat! I'm going in!", "Try to keep up with me!", "Close range, Raven. My favourite." },
            { "That stings! Do it again!", "Ha! Is that all?", "Barely a scratch!" },
            { "They got one of ours! You're mine!", "Now I'm angry!", "Pay for that, Raven!" },
            { "Down you go!", "Smell that? Burning armor!", "Run while you can!" },
            { "No... not like this!", "I went in too deep...", "Argh! Ejecting!" },
        },
        {   /* SNIPER */
            { "In position. I have your heat.", "One shot, one Raven.", "Don't bother hiding." },
            { "They found me. Relocating.", "Hit. Changing angle.", "Lucky shot." },
            { "Lost a teammate. Recalculating.", "No more cover for you.", "That was a mistake, Raven." },
            { "Your armor's showing.", "Steady... steady...", "Lining up the last one." },
            { "Should've moved sooner...", "Scope's gone... I'm blind...", "Out of the fight." },
        },
        {   /* FLANK */
            { "Swinging wide. Keep it busy.", "Look left, Raven. Wrong way.", "Going round the side." },
            { "Flank's taking fire!", "It spotted me. Breaking off.", "Not bad, Raven." },
            { "One down! Collapse on it!", "We're thinner now. Hit it from both sides!", "Don't give it room!" },
            { "Got you boxed in.", "Nowhere left to run.", "Closing the circle." },
            { "Cut off... I'm done...", "Too wide... too slow...", "Damn... flank's broken..." },
        },
        {   /* COVER */
            { "Covering fire. Move!", "I've got your back. Go!", "Suppressing." },
            { "Taking hits, still covering!", "Hold on, rearming!", "I can take it." },
            { "Lost my lead! Falling back!", "Who do I cover now?!", "Stay with me!" },
            { "It's weakening! Push!", "Now! Finish it!", "Keep the pressure on!" },
            { "Sorry... couldn't hold...", "Cover's gone...", "Pulling out..." },
        },
        {   /* RESERVE */
            { "Holding back. Missiles ready.", "Let the others soften it up.", "Watching from here." },
            { "It's coming for the back line!", "Reserve under fire!", "Hit! Moving!" },
            { "Front line's thinning. Moving up.", "Our turn. Advance!", "Reserve, engage!" },
            { "Missiles away. Goodbye, Raven.", "That should do it.", "Finish it off." },
            { "Should've stayed back...", "Reserve... down...", "Can't... retreat..." },
        },
    };
    if (tactic < 0 || tactic >= ACR_GEN1_ACU_TACTICS) tactic = 0;
    if (event < 0 || event >= MISSIONS_PILOT_EVENTS) return NULL;
    return k_lines[tactic][event][seed % 3];
}

const char *missions_fly_requester(void) {
    const acr_gen1_custom *c = own_file();
    return c ? c->requester : "";
}

const char *missions_own_line(int k) {
    const acr_gen1_custom *c = own_file();
    if (!c) return NULL;
    const int more = k - ACR_GEN1_CUSTOM_TRIGGERS;
    if (more == 0) return c->keys ? "Locked. Find the key." : "This door is locked.";
    if (more == 1) return "Key picked up.";
    if (more == 2) return "Door unlocked.";
    {   /* the uplink hack's lines (acr_gen1_mspec.h ACR_UPLINK_SAY_*) */
        static const char *const k_uplink[ACR_UPLINK_LINES] = {
            "Uplink connected. Hold the ground around the uplink.",
            "Hack at 25%. Firewall down, pulling asset logs.",
            "Hack at 50%. Supply routes coming through.",
            "Hack at 75%. Almost there, keep them off the tower!",
            "Enemy at the uplink! The hack is stalled.",
            "Nobody on the uplink. Get back to the tower!",
            "Hack complete. Site locations uploaded.",
        };
        const int u = k + ACR_GEN1_CUSTOM_LINE_BASE - ACR_GEN1_MSPEC_UPLINK_LINE;
        if (u >= 0 && u < ACR_UPLINK_LINES) return k_uplink[u];
    }
    return k >= 0 && k < c->trigs && c->trig[k].say[0] ? c->trig[k].say : NULL;
}

int missions_own_keys(int32_t pos[][3], int max) {
    const acr_gen1_custom *c = own_file();
    int n = 0;
    for (int k = 0; c && k < c->keys && n < max; ++k, ++n)
        for (int i = 0; i < 3; ++i) pos[n][i] = c->key[k][i];
    return n;
}

int missions_perimeter_apply(struct acr_gen1_stage *s) {
    const acr_gen1_mission_info *m = &M.fly;
    if (!m->custom || !m->perims || !s) return 0;
    s->bounds = 0;
    for (int k = 0; k < m->perims && s->bounds + 3 <= ACR_GEN1_STAGE_BOUNDS; ++k) {
        const int32_t *q = m->perim[k];
        acr_gen1_stage_bound *b = &s->bound[s->bounds];
        b[0] = (acr_gen1_stage_bound){ { -32000, q[4], -32000 }, { 32000, q[5], 32000 }, 0 };
        b[1] = (acr_gen1_stage_bound){ { q[0], q[4], q[1] }, { q[2], q[5], q[3] }, 1 };
        b[2] = (acr_gen1_stage_bound){ { q[0] - 1500, q[4], q[1] - 1500 }, { q[2] + 1500, q[5], q[3] + 1500 }, 2 };
        s->bounds = (uint8_t)(s->bounds + 3);
    }
    SDL_Log("mission %s: its own perimeter, %d box(es)", m->id, m->perims);
    return 1;
}

int missions_fight_over(int result, int32_t ap_left, int32_t ap_max, int32_t ammo_cost, int bonus) {
    const acr_gen1_mission_info *m = &M.fly;
    const int success = result == 1;
    /* A daily / weekly challenge (challenges.h): its board and first-clear
     * bonus; it isn't booked on the mission record nor sent as a result. */
    const int chal = g_chal_on;
    int32_t chal_pay = 0;
    if (chal) {
        chal_pay = challenges_fight_over(&g_chal, success, g_fight_ms,
                                         ap_max > 0 ? (int)((int64_t)SDL_max(ap_left, 0) * 100 / ap_max) : 0, M.h ? M.h->pilot_name : "");
        chal_disarm();
    }
    const int slot = moa_slot(m);
    M.chain_next = -1;
    /* Master of Arena: Enter Factory won -> the Final Mission at once, no
     * report, nothing booked yet (FDAT 207 0x800528B8). */
    if (slot >= 0 && !g_together && acr_gen1_moa_chain(slot, success) >= 0) {   /* (flown together: no chain) */
        M.chain_next = acr_gen1_moa_chain(slot, success);
        M.chain_offered = M.fly_offered;
        SDL_Log("missions: %s won: the Final Mission starts at once", m->id);
        return 0;
    }
    char career_letter = 0;   /* the grade for the pilot career (career_grade), set below */
    if ((slot < 0 || acr_gen1_moa_has_report(slot)) && !m->training) {   /* (the training: no bill, no pay) */
        const int32_t price = M.h && M.cat ? acr_gen1_mission_ac_price(M.h, M.cat) : 0;
        const int32_t repair = acr_gen1_mission_repair_cost(ap_max, ap_left, price);
        /* A variant's bonus is its special addition (success only, as the game's). */
        /* Our mission files' pay per kill (kill_pay): the special addition,
         * on a success as the game's own additions are. */
        const int32_t kill_pay = m->kill_pay > 0 ? m->kill_pay * g_kills : 0;
        if (kill_pay) SDL_Log("missions: %s: %d kill(s) x %d C = %d C special addition", m->id, g_kills, (int)m->kill_pay, (int)kill_pay);
        /* The grade (docs/missions/GRADES.md): its pay is a special addition too.
         * A challenge run isn't graded: a twisted run isn't the mission's own. */
        int32_t grade_pay = 0;
        SDL_zero(M.gr);
        if (graded(m) && !chal) {
            acr_gen1_grade_in gi = { success, ap_left, ap_max, g_tally_secs, g_tally_enemies, g_tally_downed, g_kills, ammo_cost, pay_of(m) };
            acr_gen1_mission_grade(m, &gi, &M.gr);
            M.gr_hids = hidden_of(m, M.gr_hid);
            M.gr_ap = ap_max > 0 ? (int)((int64_t)SDL_max(ap_left, 0) * 100 / ap_max) : 0;
            M.gr_secs = g_tally_secs; M.gr_enemies = g_tally_enemies; M.gr_downed = g_tally_downed;
            if (success) grade_pay = M.gr.pay_grade + M.gr.pay_hidden;
            if (success && M.gr.grade > ACR_GEN1_GRADE_NONE) career_letter = acr_gen1_grade_letter(M.gr.grade)[0];
            SDL_Log("missions: %s graded %s (score %d: AP %d time %d [%ds, par %d] enemies %d [%d/%d] ammo %d hidden %d [%d of %d]), +%d C",
                    m->id, acr_gen1_grade_letter(M.gr.grade), M.gr.score, M.gr.part[0], M.gr.part[1], g_tally_secs, (int)M.gr.par,
                    M.gr.part[2], g_tally_downed, g_tally_enemies, M.gr.part[3], M.gr.part[4], M.gr.met_count, M.gr_hids, (int)grade_pay);
        }
        if (M.h) acr_gen1_mission_settle(M.h, &M.rep, success, pay_of(m), (bonus ? m->bonus : 0) + kill_pay + grade_pay + chal_pay,
                                         ammo_cost, repair, wingmen_bill());
        if (wingmen_bill()) SDL_Log("missions: %s: wingman's fee %d C (deduction)", m->id, (int)wingmen_bill());
    }
    if (!m->training)   /* the pilot career (career.h): the training isn't a sortie */
        career_mission(m->id, m->name, success, g_together, g_kills,
                       ap_max > 0 ? (int)((int64_t)SDL_max(ap_left, 0) * 100 / ap_max) : 101, g_time_ms, m->dust, bonus);
    if (!m->training && career_letter)   /* mission grades -> the career (PERFECTIONIST: 5 S grades) */
        career_grade(m->id, career_letter);
    g_kills = 0;
    g_tally_secs = g_tally_enemies = g_tally_downed = 0;
    /* The online standings: missions shipped with the game only
     * (results_add skips the rest). Not a challenge run. */
    if ((m->own || m->custom) && !m->user && !m->training && !chal)
        results_add(m->id, success, g_time_ms, ap_max > 0 ? (int)((int64_t)SDL_max(ap_left, 0) * 100 / ap_max) : 0,
                    M.h ? M.h->pilot_name : "");
    /* RAVEN NEWS: a rival's open challenge on this mission (raven_news.h) */
    if ((m->own || m->custom) && !m->user) {
        const int32_t prize_ = raven_news_mission_done(m->id, success, g_time_ms,
                                                       ap_max > 0 ? (int)((int64_t)SDL_max(ap_left, 0) * 100 / ap_max) : 0);
        if (prize_ > 0 && M.h) M.h->credits = (int32_t)SDL_min((int64_t)M.h->credits + prize_, (int64_t)ACR_GEN1_CREDITS_TOP);
    }
    g_time_ms = 0;
    /* The Final Mission after Enter Factory is booked on Enter Factory (the
     * menu's T+0 is still 18). */
    const char *booked = M.chained ? "MOA-18" : m->id;
    if (!chal) acr_gen1_mission_book(&g_record, booked, success);
    M.gr_new_best = 0;
    if (graded(m) && !chal && !M.chained) {
        acr_gen1_mission_best(&g_record, m->id, &M.gr_found_before);
        M.gr_new_best = acr_gen1_mission_grade_book(&g_record, m->id, success ? M.gr.grade : 0, M.gr.met);
    }
    if (!chal) story_after_fight(success);   /* the Calder City story moves on (missions_story.inc); not on a challenge run */
    else M.fly_story = 0;
    M.rolled[M.fight_row] = 0;          /* flown: the next offer rolls again */
    roll_variants();
    const int back_to = M.chained ? M.chain_row : M.fight_row;
    M.screen = MS_LIST;
    if (slot >= 0 && M.fly_offered) {   /* the story moves (0x80093CD8) */
        acr_gen1_moa_gift g;
        const int ch = g_record.moa.chapter;
        acr_gen1_moa_after_mission(&g_record.moa, success, arena_moa_rank(), &g);
        if (g_record.moa.chapter != ch) SDL_Log("missions: Master of Arena chapter %d -> %d", ch, g_record.moa.chapter);
        if (g.credits && M.h) {
            const int64_t c = (int64_t)M.h->credits + g.credits;
            M.h->credits = (int32_t)(c > ACR_GEN1_CREDITS_TOP ? ACR_GEN1_CREDITS_TOP : c);
        }
        int cat, ix;
        if (g.owned_part >= 0 && M.h && acr_gen1_owned_part(g.owned_part, &cat, &ix) && M.h->owned[cat][ix] < ACR_GEN1_OWN_MAX)
            ++M.h->owned[cat][ix];
        if (g.credits) SDL_Log("missions: chapter %d gift: %d C and part %d", g_record.moa.chapter, g.credits, g.owned_part);
        acr_gen1_moa_marks mk;
        acr_gen1_moa_marks_of(&g_record, mk);
        if (acr_gen1_moa_ending_due(&g_record.moa, mk)) { M.ending_ms = 0; M.screen = MS_ENDING; }
    }
    if ((slot < 0 || acr_gen1_moa_has_report(slot)) && !m->training) {
        /* The report's picture: 63 or 64 after a success (the game picks one at
         * random, rand() <= 0x4000 -> 64), 65 after a failure. */
        M.report_pic = success ? (SDL_rand(2) ? 1 : 0) : 2;
        M.report_ms = 0;
        M.screen = MS_REPORT;
        if (graded(m) && !chal) { M.gr_ms = 0; M.screen = MS_GRADE; }   /* the grade first, then the report (not for a challenge run) */
    }
    if (M.screen != MS_ENDING) missions_mail_check();
    if (M.screen == MS_LIST) g_home_now = 1;   /* no report to show: straight back to the main menu */
    refresh_folder(back_to);
    M.chained = 0;
    return 1;
}

int missions_take_chain(void) {
    if (M.chain_next < 0) return 0;
    char id[ACR_GEN1_MISSION_ID];
    SDL_snprintf(id, sizeof id, "MOA-%02d", M.chain_next);
    M.chain_next = -1;
    for (int i = 0; i < M.list.count; ++i)
        if (!SDL_strcmp(M.list.m[i].id, id)) {
            M.chain_row = M.fight_row;   /* Enter Factory's row */
            M.cur = i;
            if (!prepare_sortie()) break;
            M.chained = 1;
            M.fly_offered = M.chain_offered;   /* ACR_MISSIONS_ALL: an Enter Factory off the list moves nothing */
            return 1;
        }
    SDL_Log("missions: %s can't be flown: Enter Factory is booked as won", id);
    acr_gen1_mission_book(&g_record, "MOA-18", 1);
    M.screen = MS_LIST;
    refresh_folder(M.fight_row);   /* (prepare_sortie failed: fight_row is still Enter Factory's) */
    return 0;
}

/* The end of Master of Arena (0x800ABE38, then 0x800571D0). */
static void ending_done(void) {
    acr_gen1_moa_finish(&g_record.moa);
    arena_mission_game_end();
    g_record_dirty = 1;
    SDL_Log("missions: Master of Arena finished: every mission can be played again");
    open_folder(M.folder);
    M.screen = MS_LIST;
    missions_mail_check();
}

/* Split screen co-op: the other player's own bill for the mission just
 * flown (their reward, repair and ammunition, on their own save). */
void missions_settle_other(acr_gen1_hangar *h, int result, int32_t ap_left, int32_t ap_max, int32_t ammo_cost, int bonus) {
    if (!h) return;
    const acr_gen1_mission_info *m = &M.fly;
    const int32_t price = M.cat ? acr_gen1_mission_ac_price(h, M.cat) : 0;
    const int32_t repair = acr_gen1_mission_repair_cost(ap_max, ap_left, price);
    acr_gen1_mission_report rep;
    SDL_zero(rep);
    acr_gen1_mission_settle(h, &rep, result == 1, m->reward, bonus ? m->bonus : 0, ammo_cost, repair, 0);
    acr_gen1_mission_book(&g_record, m->id, result == 1);   /* player 2's record (swapped in) */
}

/* ---- input ---- */

static int step(int cur, int n, garage_action a) {
    if (n <= 0) return 0;
    if (a == GA_UP) return (cur + n - 1) % n;
    if (a == GA_DOWN) return (cur + 1) % n;
    return cur;
}

static void scroll_to_cursor(void) {
    if (M.pos < M.top) M.top = M.pos;
    if (M.pos >= M.top + LIST_ROWS) M.top = M.pos - LIST_ROWS + 1;
}

static int brief_pages(void) { return 1 + M.shown.pages; }   /* the mail header, then the text */

/* ---- MY MISSIONS: a shared mission by its code (mission builder stage 4,
 * docs/missions/SHARING.md). The relay keeps missions the builder shared;
 * the code typed here fetches one, and it is saved in the MY MISSIONS
 * folder as shared-<CODE>.toml (the same code again updates that file). ---- */


static void code_open(void) {
    g_code[0] = 0;
    g_kx = g_ky = 0;
    g_code_back = M.screen == MS_HUB ? MS_HUB : MS_LIST;
    M.screen = MS_CODE;
}
static void code_add(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (!SDL_strchr(k_code_chars, c) || !c) return;
    const size_t n = SDL_strlen(g_code);
    if (n < 8) { g_code[n] = c; g_code[n + 1] = 0; } else M.snd = -2;
}
static void code_get(void) {
    if (SDL_strlen(g_code) != 8) { say("A CODE IS 8 LETTERS AND NUMBERS, LIKE K7QX-M2PD."); return; }
    SDL_snprintf(g_get_code, sizeof g_get_code, "%.4s-%.4s", g_code, g_code + 4);
    g_get_ok = 0;
    M.screen = MS_GET;
    if (!relay_url()[0]) { SDL_strlcpy(g_get_msg, "THIS BUILD OF THE GAME HAS NO SHARING SERVER.", sizeof g_get_msg); return; }
    char path[48];
    SDL_snprintf(path, sizeof path, "/v1/missions/%s", g_get_code);
    if (g_get) relay_free(g_get);
    g_get = relay_start("GET", path, NULL, NULL);
    SDL_strlcpy(g_get_msg, g_get ? "DOWNLOADING..." : "COULDN'T START THE CONNECTION.", sizeof g_get_msg);
}
static void code_input(garage_action a) {
    switch (a) {
    case GA_UP: g_ky = (g_ky + CODE_ROWS - 1) % CODE_ROWS; break;
    case GA_DOWN: g_ky = (g_ky + 1) % CODE_ROWS; break;
    case GA_LEFT: g_kx = (g_kx + CODE_COLS - 1) % CODE_COLS; break;
    case GA_RIGHT: g_kx = (g_kx + 1) % CODE_COLS; break;
    case GA_CANCEL: M.screen = g_code_back == MS_HUB ? MS_HUB : MS_LIST; break;
    case GA_EXTRA: {   /* X: DEL */
        const size_t n = SDL_strlen(g_code);
        if (n) g_code[n - 1] = 0; else M.snd = -2;
        break;
    }
    case GA_OK:
        if (g_ky < 4) code_add(k_code_chars[g_ky * CODE_COLS + g_kx]);
        else if (g_kx < 2) { const size_t n = SDL_strlen(g_code); if (n) g_code[n - 1] = 0; else M.snd = -2; }
        else if (g_kx < 5) {   /* PASTE: a code copied from a message (any case, dash or spaces) */
            char *t = SDL_GetClipboardText();
            g_code[0] = 0;
            for (const char *p = t ? t : ""; *p && SDL_strlen(g_code) < 8; ++p) code_add(*p);
            SDL_free(t);
            if (!g_code[0]) say("NO CODE TO PASTE.");
        } else code_get();
        break;
    default: break;
    }
}

/* A wingman can be hired for this mission: our own mission files flown
 * alone on this PC (not the training, not with a partner waiting). */
static int hire_ok(const acr_gen1_mission_info *m) {
    return m->custom && !m->own && acr_gen1_mission_map_ok(m->map) && !m->training && !g_gate && !SDL_getenv("ACR_NO_WINGMEN");
}

/* ---- MY MISSIONS > X: the MISSION HUB (2026-12-17, docs/missions/SHARING.md).
 * Missions the builder PUBLISHED (shared with `listed = 1`) are listed by the
 * relay: NEW, TOP RATED, MOST PLAYED, 20 a page. A gets one (as a code would:
 * shared-<CODE>.toml in MY MISSIONS), Triangle rates one you have (1-5 stars,
 * or REPORT), X still takes a code typed in. Only mission files travel, never
 * disc data: a mission on a disc you haven't imported shows NEEDS DISC. ---- */
#define HUB_ROWS 10
static const char *const k_hub_sort[3] = { "new", "top", "played" };
static const char *const k_hub_sort_name[3] = { "NEW", "TOP RATED", "MOST PLAYED" };
static struct {
    relay_req *req, *vote;
    int sort, page, cur, top;
    int state;                          /* 0 not asked, 1 asking, 2 got the page, 3 no answer */
    acr_gen1_hub_page pg;
    uint8_t got[ACR_GEN1_HUB_PAGE];     /* in MY MISSIONS already (shared-<CODE>.toml) */
    uint8_t ready[ACR_GEN1_HUB_PAGE];   /* its map's disc is in this import (own maps: 2, can't tell here) */
    int choice;                         /* MS_RATE: 0..4 = 1..5 stars, 5 = REPORT */
    int voting_report;
} g_hub;
static char *(*g_hub_player)(void);
static void (*g_hub_player_changed)(void);
void missions_bind_player(char *(*id)(void), void (*changed)(void)) { g_hub_player = id; g_hub_player_changed = changed; }

static int hub_has_file(const char *code) {
    if (!g_user_dir[0]) return 0;
    char path[1300];
    SDL_snprintf(path, sizeof path, "%s/shared-%s.toml", g_user_dir, code);
    SDL_IOStream *f = SDL_IOFromFile(path, "rb");
    if (f) SDL_CloseIO(f);
    return f != NULL;
}
static void hub_got_mark(void) {
    for (int i = 0; i < g_hub.pg.count; ++i) g_hub.got[i] = (uint8_t)hub_has_file(g_hub.pg.e[i].code);
}
static void hub_fetch(void) {
    if (g_hub.req) { relay_free(g_hub.req); g_hub.req = NULL; }
    g_hub.state = 3;
    if (!relay_url()[0]) return;
    char path[64];
    SDL_snprintf(path, sizeof path, "/v1/missions?sort=%s&page=%d", k_hub_sort[g_hub.sort], g_hub.page);
    g_hub.req = relay_start("GET", path, NULL, NULL);
    g_hub.state = g_hub.req ? 1 : 3;
}
static void hub_poll(void) {
    int status;
    const char *body;
    if (g_hub.req && relay_done(g_hub.req, &status, &body)) {
        if (status == 200 && acr_gen1_hub_parse(body, &g_hub.pg)) {
            g_hub.state = 2;
            g_hub.page = g_hub.pg.page;
            if (g_hub.cur >= g_hub.pg.count) g_hub.cur = g_hub.pg.count ? g_hub.pg.count - 1 : 0;
            if (g_hub.top > g_hub.cur) g_hub.top = g_hub.cur;
            hub_got_mark();
            for (int i = 0; i < g_hub.pg.count; ++i) {
                const acr_gen1_hub_entry *h = &g_hub.pg.e[i];
                if (h->own) { g_hub.ready[i] = 2; continue; }
                g_hub.ready[i] = 1;
                if (h->map >= 20) {   /* as build_list: PP's and AC's maps need that disc imported */
                    char path[1300];
                    SDL_snprintf(path, sizeof path, "%s/stages/%02d/stage.toml", M.import_dir, h->map);
                    SDL_IOStream *f = SDL_IOFromFile(path, "rb");
                    if (f) SDL_CloseIO(f);
                    g_hub.ready[i] = f != NULL;
                }
            }
        } else {
            g_hub.state = 3;
            SDL_Log("missions: hub list: status %d: %.200s", status, body ? body : "");
        }
        relay_free(g_hub.req);
        g_hub.req = NULL;
    }
    if (g_hub.vote && relay_done(g_hub.vote, &status, &body)) {
        char why[64] = "", stars[8] = "", votes[8] = "";
        relay_value(body, "error", why, sizeof why);
        relay_value(body, "stars", stars, sizeof stars);
        relay_value(body, "votes", votes, sizeof votes);
        if (status == 200 && g_hub.voting_report) say("THANKS: THE OWNER WILL LOOK AT IT.");
        else if (status == 200) {
            const int s10 = SDL_atoi(stars), n = SDL_atoi(votes);
            if (g_hub.cur < g_hub.pg.count) { g_hub.pg.e[g_hub.cur].stars10 = s10; g_hub.pg.e[g_hub.cur].votes = n; }
            char t[96];
            SDL_snprintf(t, sizeof t, "THANKS FOR RATING. NOW %d.%d FROM %d VOTE%s.", s10 / 10, s10 % 10, n, n == 1 ? "" : "S");
            say(t);
        } else if (status == 403 && SDL_strstr(why, "own")) say("THAT'S YOUR OWN MISSION: OTHERS RATE IT.");
        else if (status == 429) say(g_hub.voting_report ? "TOO MANY REPORTS TODAY." : "TOO MANY VOTES FROM HERE.");
        else if (status == 0) say("COULDN'T REACH THE SHARING SERVER.");
        else if (status == 404) say("THAT MISSION ISN'T IN THE HUB ANY MORE.");
        else say("THE SERVER SAID NO.");
        M.message_ms = 4000;
        relay_free(g_hub.vote);
        g_hub.vote = NULL;
    }
}
static void hub_open(void) {
    M.screen = MS_HUB;
    if (g_hub.state != 2 && !g_hub.req) hub_fetch();
    else hub_got_mark();
}
static void hub_input(garage_action a) {
    const int n = g_hub.state == 2 ? g_hub.pg.count : 0;
    const int pages = g_hub.pg.total > 0 ? (g_hub.pg.total + ACR_GEN1_HUB_PAGE - 1) / ACR_GEN1_HUB_PAGE : 1;
    switch (a) {
    case GA_UP: case GA_DOWN:
        if (!n) { M.snd = -2; break; }
        g_hub.cur = step(g_hub.cur, n, a);
        if (g_hub.cur < g_hub.top) g_hub.top = g_hub.cur;
        if (g_hub.cur >= g_hub.top + HUB_ROWS) g_hub.top = g_hub.cur - HUB_ROWS + 1;
        break;
    case GA_LEFT: case GA_RIGHT:   /* NEW / TOP RATED / MOST PLAYED */
        g_hub.sort = (g_hub.sort + (a == GA_RIGHT ? 1 : 2)) % 3;
        g_hub.page = g_hub.cur = g_hub.top = 0;
        hub_fetch();
        break;
    case GA_PREV_TAB: case GA_NEXT_TAB: {
        const int to = g_hub.page + (a == GA_NEXT_TAB ? 1 : -1);
        if (to < 0 || to >= pages) { M.snd = -2; break; }
        g_hub.page = to;
        g_hub.cur = g_hub.top = 0;
        hub_fetch();
        break;
    }
    case GA_OK:
        if (g_hub.state == 3) { hub_fetch(); break; }   /* try again */
        if (!n) { M.snd = -2; break; }
        g_code[0] = 0;
        for (const char *c = g_hub.pg.e[g_hub.cur].code; *c; ++c) code_add(*c);
        g_code_back = MS_HUB;
        code_get();
        break;
    case GA_INFO:   /* rate (or report) one you have */
        if (!n) { M.snd = -2; break; }
        if (!g_hub.got[g_hub.cur]) { say("GET IT AND FLY IT FIRST, THEN RATE IT."); M.snd = -2; break; }
        g_hub.choice = 4;
        M.screen = MS_RATE;
        break;
    case GA_EXTRA: code_open(); break;
    case GA_CANCEL: M.screen = MS_LIST; break;
    default: break;
    }
}
static void rate_send(void) {
    const acr_gen1_hub_entry *h = &g_hub.pg.e[g_hub.cur];
    char path[64], body[96];
    if (g_hub.vote) { say("STILL SENDING..."); return; }
    if (!relay_url()[0]) { say("THIS BUILD OF THE GAME HAS NO SHARING SERVER."); return; }
    g_hub.voting_report = g_hub.choice == 5;
    if (g_hub.voting_report) {
        SDL_snprintf(path, sizeof path, "/v1/missions/%s/report", h->code);
        SDL_strlcpy(body, "why=hub\n", sizeof body);
    } else {
        char *id = g_hub_player ? g_hub_player() : NULL;
        if (!id) { say("NO PLAYER ID IN THIS SAVE."); return; }
        if (!id[0]) {   /* the save's player id, made as a first build upload makes it */
            SDL_snprintf(id, 17, "%08x%08x", (unsigned)SDL_rand_bits(), (unsigned)(SDL_rand_bits() ^ (Uint32)SDL_GetTicks()));
            if (g_hub_player_changed) g_hub_player_changed();
        }
        SDL_snprintf(path, sizeof path, "/v1/missions/%s/rate", h->code);
        SDL_snprintf(body, sizeof body, "player=%s\nstars=%d\n", id, g_hub.choice + 1);
    }
    g_hub.vote = relay_start("POST", path, body, NULL);
    say(g_hub.vote ? "SENDING..." : "COULDN'T START THE CONNECTION.");
}
static void rate_input(garage_action a) {
    switch (a) {
    case GA_LEFT: case GA_UP: g_hub.choice = (g_hub.choice + 5) % 6; break;
    case GA_RIGHT: case GA_DOWN: g_hub.choice = (g_hub.choice + 1) % 6; break;
    case GA_OK: rate_send(); M.screen = MS_HUB; break;
    case GA_CANCEL: M.screen = MS_HUB; break;
    default: break;
    }
}

#include "missions_story.inc"

static missions_command input(garage_action a) {
    acr_gen1_mission_info *m = &M.list.m[M.cur];
    /* the pinned listing (step 4) takes the input while the cursor is on it */
    if (M.pin[0] && (M.screen == MS_FOLDERS || M.screen == MS_LIST)) {
        const int top = M.screen == MS_FOLDERS ? M.fcur == 0 : M.pos == 0;
        if (!M.pin_on && a == GA_UP && top) { M.pin_on = 1; return MC_NONE; }
        if (M.pin_on) {
            if (a == GA_UP || a == GA_DOWN) { M.pin_on = 0; return MC_NONE; }
            if (a == GA_OK) return MC_READY;
            if (a == GA_CANCEL) M.pin_on = 0;
            else { M.snd = -3; return MC_NONE; }
        }
    } else M.pin_on = 0;
    switch (M.screen) {
    case MS_CHAL: {
        const int r = challenges_input(a);
        if (r == CH_LEAVE) return MC_LEAVE;
        if (r == CH_FLY) return chal_fly() ? MC_SORTIE : MC_NONE;
        if (a == GA_EXTRA) say("LEADERBOARDS: ASKING RAVEN NET AGAIN.");
        return MC_NONE;
    }
    case MS_FOLDERS:
        if (a == GA_UP || a == GA_DOWN) { M.fcur = step(M.fcur, MF_COUNT, a); return MC_NONE; }
        if (a == GA_CANCEL) return MC_LEAVE;
        if (a == GA_OK) {
            if (!folder_count(M.fcur) && M.fcur != MF_USER) { M.snd = -3; return MC_NONE; }   /* crossed out: nothing (MY MISSIONS opens empty: X gets one by code) */
            open_folder(M.fcur);
            M.screen = MS_LIST;
        }
        return MC_NONE;
    case MS_LIST:
        if (M.folder == MF_STORY) return story_list_input(a);
        if (a == GA_UP || a == GA_DOWN) {
            M.pos = step(M.pos, M.nvis, a);
            M.cur = M.nvis ? M.vis[M.pos] : 0;
            scroll_to_cursor();
            return MC_NONE;
        }
        if ((a == GA_PREV_TAB || a == GA_NEXT_TAB) && M.nvis) {   /* L1/R1: a page at a time (2026-12-19) */
            M.pos += a == GA_NEXT_TAB ? LIST_ROWS : -LIST_ROWS;
            if (M.pos < 0) M.pos = 0;
            if (M.pos >= M.nvis) M.pos = M.nvis - 1;
            M.cur = M.vis[M.pos];
            scroll_to_cursor();
            return MC_NONE;
        }
        if (a == GA_CANCEL) { M.screen = MS_FOLDERS; return MC_NONE; }
        if (a == GA_LEFT || a == GA_RIGHT) {   /* which client's jobs: your side first, Murakumo, Chrome, the Nest */
            M.view = (M.view + (a == GA_RIGHT ? 1 : 3)) % 4;
            open_folder(M.folder);
            return MC_NONE;
        }
        if (a == GA_EXTRA && M.folder == MF_USER) { hub_open(); return MC_NONE; }   /* the MISSION HUB (its X: by code) */
        if (a == GA_EXTRA && M.nvis) {   /* the mission's online standings */
            results_standings_start(&g_stand, m->id);
            M.screen = MS_STAND;
            return MC_NONE;
        }
        if (!M.nvis) return MC_NONE;
        /* Triangle / Tab reads a briefing that can't be flown yet. */
        if (a == GA_INFO || (a == GA_OK && m->playable && !locked(m))) {
            as_rolled(M.cur, &M.shown);
            M.view_only = !m->playable || locked(m);
            M.page = 0;
            load_pictures(M.cur);
            M.screen = MS_BRIEF;
            return MC_NONE;
        }
        if (a == GA_OK && m->playable && locked(m)) say("SIGNAL LOST: CLEAR THE UPLINK HACK THAT LOCATES IT FIRST.");
        else if (a == GA_OK) say("NOT AVAILABLE YET.");
        return MC_NONE;
    case MS_BRIEF:
        if (a == GA_CANCEL) { M.screen = MS_LIST; return MC_NONE; }
        if (a == GA_LEFT || a == GA_UP) { if (M.page > 0) --M.page; else M.snd = -2; return MC_NONE; }
        if (a == GA_RIGHT || a == GA_DOWN || a == GA_OK) {
            if (M.page + 1 < brief_pages()) { ++M.page; return MC_NONE; }
            if (a != GA_OK) { M.snd = -2; return MC_NONE; }
            if (M.view_only) { say("NOT AVAILABLE YET."); return MC_NONE; }
            M.ask = 0;
            M.screen = MS_ASK;
        }
        return MC_NONE;
    case MS_ASK:
        if (a == GA_LEFT || a == GA_RIGHT || a == GA_UP || a == GA_DOWN) {
            /* YES, WINGMAN (our own mission files), NO: left to right */
            if (!hire_ok(&M.shown)) { M.ask = 1 - M.ask; return MC_NONE; }
            static const int k_pos[3] = { 0, 2, 1 }, k_ask[3] = { 0, 2, 1 };   /* ask -> place, place -> ask */
            const int fwd = a == GA_RIGHT || a == GA_DOWN;
            M.ask = k_ask[(k_pos[M.ask] + (fwd ? 1 : 2)) % 3];
            return MC_NONE;
        }
        if (a == GA_CANCEL || (a == GA_OK && M.ask == 1)) { M.screen = MS_BRIEF; return MC_NONE; }
        if (a != GA_OK) return MC_NONE;
        wingmen_cancel();
        {
            acr_gen1_fit_numbers n;
            const acr_gen1_sortie s = M.h && M.cat ? acr_gen1_sortie_from_fail(acr_gen1_garage_check(M.h, M.cat, &n))
                                                   : ACR_GEN1_SORTIE_INCOMPLETE;
            if (s != ACR_GEN1_SORTIE_OK) { say(acr_gen1_sortie_message(s)); M.screen = MS_BRIEF; return MC_NONE; }
        }
        if (!prepare_sortie()) { say("NOT AVAILABLE YET."); M.screen = MS_BRIEF; return MC_NONE; }
        if (M.ask == 2 && hire_ok(&M.fly)) {   /* the wingman list first */
            wingmen_open(pay_of(&M.fly), M.h ? M.h->credits : 0);
            M.screen = MS_HIRE;
            return MC_NONE;
        }
        if (g_gate) return MC_PARTNER;   /* (missions_go once player 2 is settled) */
        M.screen = MS_LIST;
        return MC_SORTIE;
    case MS_HIRE: {
        M.snd = -3;   /* (the list plays its own sounds) */
        const int r = wingmen_input(a);
        if (r < 0) { wingmen_cancel(); M.ask = 2; M.screen = MS_ASK; return MC_NONE; }   /* back to the box, on WINGMAN */
        if (r == 0) return MC_NONE;
        M.screen = MS_LIST;
        return MC_SORTIE;
    }
    case MS_STAND:
        if (a == GA_CANCEL || a == GA_OK || a == GA_EXTRA) M.screen = MS_LIST;
        return MC_NONE;
    case MS_CODE: code_input(a); return MC_NONE;
    case MS_GET:
        if ((a == GA_OK || a == GA_CANCEL) && !g_get) M.screen = g_code_back == MS_HUB ? MS_HUB : g_get_ok ? MS_LIST : MS_CODE;
        else if (a == GA_CANCEL) { relay_free(g_get); g_get = NULL; M.screen = g_code_back == MS_HUB ? MS_HUB : MS_CODE; }   /* stop waiting */
        return MC_NONE;
    case MS_STORY_END: return story_end_input(a);
    case MS_HUB: hub_input(a); return MC_NONE;
    case MS_RATE: rate_input(a); return MC_NONE;
    case MS_ENDING:
        if (a == GA_OK && M.ending_ms >= ENDING_MIN_MS) { ending_done(); g_home_open = 1; return MC_LEAVE; }
        return MC_NONE;
    case MS_GRADE:
        if (a != GA_OK && a != GA_CANCEL) return MC_NONE;
        if (M.gr_ms < GRADE_SHOW_MS) { M.gr_ms = GRADE_SHOW_MS; return MC_NONE; }   /* show it all */
        M.report_ms = 0;
        M.screen = MS_REPORT;
        return MC_NONE;
    case MS_REPORT:
        if (a != GA_OK && a != GA_CANCEL) return MC_NONE;
        if (M.report_ms < 46 * 1000 / 30) { M.report_ms = 46 * 1000 / 30; M.snd = -3; return MC_NONE; }   /* show it all */
        if (M.story_end_due) { M.story_page = 0; M.story_ms = 0; M.screen = MS_STORY_END; return MC_NONE; }   /* the story's last chapter: its ending */
        M.screen = MS_LIST;
        g_home_open = 1;
        return MC_LEAVE;   /* back to the main menu (owner, 2026-12-08), not the mission list */
    }
    return MC_NONE;
}

/* A key while the code keyboard is up: letters and digits type, Backspace
 * deletes, Enter gets it (main.c, before its own key mapping). 1 if taken. */
int missions_key(int scancode) {
    if (M.screen != MS_CODE) return 0;
    if (scancode == SDL_SCANCODE_V && (SDL_GetModState() & SDL_KMOD_CTRL)) { g_kx = 2; g_ky = 4; code_input(GA_OK); return 1; }   /* paste */
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z) { code_add((char)('A' + scancode - SDL_SCANCODE_A)); return 1; }
    if (scancode >= SDL_SCANCODE_2 && scancode <= SDL_SCANCODE_9) { code_add((char)('2' + scancode - SDL_SCANCODE_2)); return 1; }
    if (scancode == SDL_SCANCODE_BACKSPACE) { const size_t n = SDL_strlen(g_code); if (n) g_code[n - 1] = 0; return 1; }
    if (scancode == SDL_SCANCODE_RETURN || scancode == SDL_SCANCODE_KP_ENTER) { code_get(); sfx_ui(SFX_UI_OK); return 1; }
    return 0;
}

missions_command missions_input(garage_action a) {
    if (a == GA_NONE) return MC_NONE;
    const int screen = M.screen, cur = M.cur, page = M.page, ask = M.ask, fcur = M.fcur, pin = M.pin_on;
    M.err = 0;
    M.snd = -1;
    const missions_command c = input(a);
    int k = M.snd == -2 ? SFX_UI_BACK : M.snd == -3 ? -1 : M.snd;
    if (M.snd == -1) {
        if (M.err) k = SFX_UI_BACK;
        else if (a == GA_OK) k = SFX_UI_OK;
        else if (a == GA_CANCEL) k = SFX_UI_BACK;
        else if (M.screen != screen || M.cur != cur || M.page != page || M.ask != ask || M.fcur != fcur || M.pin_on != pin) k = SFX_UI_CURSOR;
    }
    if (k >= 0) sfx_ui(k);
    return c;
}

/* ---- drawing ---- */

static void panel(float x, float y, float w, float h) {
    ui_panel(x, y, w, h);
}

static void row_bar(float x, float y, float w) { ui_select(x - 6, y - 3, w, 14); }

static void text_right(float rx, float y, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text(rx - 8.0f * (float)SDL_strlen(t), y, t, r, g, b);
}

static float g_ui_w = 640;   /* this frame's HUD width, for hints() */

static void header(float hud_w, const char *title) {
    g_ui_w = hud_w;
    ui_back(hud_w);
    char right[48] = "";
    if (M.h) {
        char c[24];
        num(M.h->credits, c, sizeof c);
        SDL_snprintf(right, sizeof right, "COAM %s", c);
    }
    ui_header(hud_w, "MISSION", SDL_strcasecmp(title, "MISSION") && SDL_strcasecmp(title, "MISSIONS") ? title : NULL, right);
}

static void message(float hud_w, int elapsed_ms) {   /* shown in the footer, by hints() */
    (void)hud_w;
    if (M.message_ms > 0) M.message_ms -= elapsed_ms;
}

static void hints(const char *t) { ui_footer(g_ui_w, t, M.message_ms > 0 ? M.message : NULL); }

static void upper(const char *in, char *out, size_t cap) {
    size_t o = 0;
    for (; *in && o + 1 < cap; ++in) out[o++] = (char)(*in >= 'a' && *in <= 'z' ? *in - 32 : *in);
    out[o] = 0;
}

static const char *status_of(const acr_gen1_mission_info *m, uint8_t c[3]) {
    const unsigned f = acr_gen1_mission_flags(&g_record, m->id);
    static const uint8_t good[3] = { GOOD }, dim[3] = { DIM }, white[3] = { WHITE }, bad[3] = { BAD };
    const uint8_t *k = dim;
    const char *t = "NOT AVAILABLE";
    if (m->playable && locked(m)) t = "SIGNAL LOST";
    else if (m->playable) {
        t = f & ACR_GEN1_MISSION_DONE_BIT ? "COMPLETED" : f & ACR_GEN1_MISSION_FAILED_BIT ? "FAILED" : "OPEN";
        k = f & ACR_GEN1_MISSION_DONE_BIT ? good : f & ACR_GEN1_MISSION_FAILED_BIT ? bad : white;
        /* our mission files: the best grade in place of COMPLETED (docs/missions/GRADES.md) */
        const int g = graded(m) ? acr_gen1_mission_best(&g_record, m->id, NULL) : 0;
        if (g && (f & ACR_GEN1_MISSION_DONE_BIT)) {
            static const char *const k_rank[] = { "", "RANK D", "RANK C", "RANK B", "RANK A", "RANK S" };
            t = k_rank[g];
            if (g == ACR_GEN1_GRADE_S) { static const uint8_t gold[3] = { 255, 214, 90 }; k = gold; }
        }
    }
    memcpy(c, k, 3);
    return t;
}

static void draw_folders(float hud_w) {
    header(hud_w, "MISSIONS");
    const float x = 40, w = SDL_max(560.0f, SDL_min(hud_w - 80.0f, 760.0f));
    panel(x - 16, 48, w + 32, 34 + 22.0f * MF_COUNT);
    acr_hud_text(x, 56, "FOLDER", DIM);
    text_right(x + w, 56, "MISSIONS", DIM);
    for (int f = 0; f < MF_COUNT; ++f) {
        const float y = 78 + 22.0f * (float)f;
        const int n = folder_count(f), sel = f == M.fcur;
        if (sel) row_bar(x, y, w + 12);
        const uint8_t r = n ? (sel ? 255 : 220) : 120, g = n ? (sel ? 220 : 230) : 135, b = n ? (sel ? 120 : 235) : 145;
        acr_hud_text(x, y, k_folder_name[f], r, g, b);
        if (!n)   /* not available yet: crossed out */
            acr_hud_rect(x - 2, y + 3, 8.0f * (float)SDL_strlen(k_folder_name[f]) + 4, 1.5f, r, g, b, 255, 1);
        char c[16];
        SDL_snprintf(c, sizeof c, "%d", n);
        text_right(x + w, y, n ? c : "-", r, g, b);
    }
    if (M.fcur == MF_USER && g_user_dir[0]) {   /* where the player's mission files go (the end, if it is long) */
        const float y = 78 + 22.0f * (float)MF_COUNT + 12;
        const size_t room = (size_t)SDL_max(12.0f, w / 8.0f), len = SDL_strlen(g_user_dir);
        char line[160];
        if (len <= room) SDL_strlcpy(line, g_user_dir, sizeof line);
        else SDL_snprintf(line, sizeof line, "...%s", g_user_dir + len - (room - 3));
        acr_hud_text(x, y, "MISSION FILES GO IN THIS FOLDER:", DIM);
        acr_hud_text(x, y + 16, line, DIM);
    }
    hints("UP/DOWN: CHOOSE   A: OPEN   B: BACK");
}

/* A mission's ten (C7 -> 0, C23 -> 2) for the list's group rules; -1 for disc missions. */
static int id_group(const acr_gen1_mission_info *m) {
    if (!m->own) return -1;
    const char *p = m->id;
    while (*p && (*p < '0' || *p > '9')) ++p;
    return *p ? (p - m->id) * 1000 + SDL_atoi(p) / 10 : -1;
}

static void draw_list(float hud_w) {
    if (M.folder == MF_STORY) { draw_story_list(hud_w); return; }
    header(hud_w, k_folder_name[M.folder]);
    const float x = 40, w = SDL_max(560.0f, SDL_min(hud_w - 80.0f, 760.0f));
    panel(x - 16, 48, w + 32, 34 + 22.0f * LIST_ROWS);
    acr_hud_text(x, 56, "MISSION", DIM);
    acr_hud_text(x + 252, 56, "REQUESTER", DIM);
    text_right(x + w - 136, 56, "REWARD", DIM);
    text_right(x + w, 56, "STATUS", DIM);
    for (int i = 0; i < LIST_ROWS && M.top + i < M.nvis; ++i) {
        const int row = M.vis[M.top + i];
        acr_gen1_mission_info shown_;
        as_rolled(row, &shown_);
        const acr_gen1_mission_info *m = &shown_;
        const float y = 78 + 22.0f * (float)i;
        const int sel = row == M.cur;
        if (sel) row_bar(x, y, w + 12);
        char name[48], line[48], rq[48];
        SDL_snprintf(name, sizeof name, "%s%s", m->own ? m->id : "", m->own ? "  " : "");
        SDL_strlcat(name, m->name, sizeof name);
        upper(name, line, sizeof line);
        const int on_ = m->playable && !locked(m);   /* SIGNAL LOST rows are greyed too */
        const uint8_t r = on_ ? (sel ? 255 : 220) : 120, g = on_ ? (sel ? 220 : 230) : 135,
                      b = on_ ? (sel ? 120 : 235) : 145;
        acr_hud_text(x, y, line, r, g, b);
        {   /* grouping (2026-12-19): a rule above a row that starts a new ten (C10, C20...) */
            const int gk = id_group(m), pk = (M.top + i) ? id_group(&M.list.m[M.vis[M.top + i - 1]]) : gk;
            if (i && gk >= 0 && gk != pk) acr_hud_rect(x, y - 6, w, 1, 90, 110, 130, 255, 1);
        }
        /* a client's short name (MURAKUMO, CHROME, NEST): the full name ran into the reward */
        const int rqf = acr_faction_of_client(m->requester);
        upper(rqf ? acr_faction_short(rqf) : m->requester[0] ? m->requester : "-", rq, sizeof rq);
        rq[w >= 700 ? 24 : 13] = 0;
        {   /* the client: a colour tag */
            const int cf = acr_faction_of_client(m->requester);
            if (cf) {
                uint8_t fc[3];
                acr_faction_colour(cf, fc);
                acr_hud_rect(x + 236, y + 1, 9, 9, fc[0], fc[1], fc[2], 255, 1);
            }
        }
        acr_hud_text(x + 252, y, rq, on_ ? 220 : 120, on_ ? 230 : 135, on_ ? 235 : 145);
        char c[24];
        num(pay_of(m), c, sizeof c);
        SDL_snprintf(line, sizeof line, "%s C", c);
        text_right(x + w - 136, y, line, on_ ? 220 : 120, on_ ? 230 : 135, on_ ? 235 : 145);
        uint8_t k[3];
        const char *st = status_of(m, k);
        text_right(x + w, y, st, k[0], k[1], k[2]);
    }
    if (M.nvis > LIST_ROWS) {   /* scroll cues (2026-12-19): a bar on the right, MORE above / below */
        const float bt = 78, bh = 22.0f * LIST_ROWS - 8;
        acr_hud_rect(x + w + 8, bt, 3, bh, 60, 70, 80, 255, 1);
        const float th = SDL_max(10.0f, bh * LIST_ROWS / (float)M.nvis);
        const float ty = bt + (bh - th) * (float)M.top / (float)(M.nvis - LIST_ROWS);
        acr_hud_rect(x + w + 7, ty, 5, th, 255, 220, 120, 255, 1);
        char cue[32];
        if (M.top > 0) {
            SDL_snprintf(cue, sizeof cue, "^ %d MORE ABOVE", M.top);
            text_right(x + w, 66, cue, HILITE);
        }
        const int below = M.nvis - (M.top + LIST_ROWS);
        if (below > 0) {
            SDL_snprintf(cue, sizeof cue, "v %d MORE BELOW  L1/R1: PAGE", below);
            text_right(x + w, 48 + 34 + 22.0f * LIST_ROWS - 14, cue, HILITE);
        }
    }
    if (M.nvis > LIST_ROWS) {
        char line[32];
        SDL_snprintf(line, sizeof line, "%d-%d / %d", M.top + 1, SDL_min(M.top + LIST_ROWS, M.nvis), M.nvis);
        acr_hud_text(x + 84, 56, line, DIM);   /* after MISSION (the REQUESTER column moved right for the side tags) */
    }
    if (M.later && M.folder == MF_ACR) {   /* progression (2026-12-13): more jobs come as you clear these */
        char line[24];
        SDL_snprintf(line, sizeof line, "+%d LATER", M.later);
        acr_hud_text(x + 172, 56, line, HILITE);   /* between the page count and REQUESTER */
    }
    /* MISSION REPORT, as the game's SYSTEM screen gives it: Failure % is
     * 100 - Success %. */
    const float ry = 48 + 34 + 22.0f * LIST_ROWS + 8;
    panel(x - 16, ry, w + 32, 44);
    const int pct = g_record.sorties ? g_record.successes * 100 / g_record.sorties : 0;
    char line[128];
    SDL_snprintf(line, sizeof line, "MISSION REPORT   SORTIES %u   SUCCESS %u (%d%%)   FAILURE %u (%d%%)",
                 g_record.sorties, g_record.successes, pct, g_record.failures, g_record.sorties ? 100 - pct : 0);
    acr_hud_text(x, ry + 10, line, WHITE);
    if (M.view && !M.nvis) acr_hud_text(x, 78, "NO JOBS FROM THIS CLIENT HERE. LEFT / RIGHT: ANOTHER CLIENT.", DIM);
    if (M.folder == MF_USER && !M.nvis && !M.view) acr_hud_text(x, 78, "NO MISSIONS HERE YET. X / SQUARE: THE MISSION HUB (BROWSE, OR GET BY CODE).", DIM);
    if (M.folder == MF_USER) acr_hud_text(x, ry + 26, "PLAYER-MADE MISSIONS. X / SQUARE: MISSION HUB: BROWSE, RATE, GET BY CODE.", DIM);
    else if (M.folder == MF_MOA && !M.moa) acr_hud_text(x, ry + 26, "NO MASTER OF ARENA MISSIONS IN THIS IMPORT: RE-IMPORT YOUR DISC.", DIM);
    else if (M.folder == MF_MOA) acr_hud_text(x, ry + 26, "MASTER OF ARENA'S 20 MISSIONS ARE FROM YOUR DISC.", DIM);
    else {   /* which jobs are shown (LEFT / RIGHT) */
        char shown[64];
        SDL_snprintf(shown, sizeof shown, "SHOWING: %s%s", M.view ? acr_faction_short(M.view) : "ALL CLIENTS", M.view ? " JOBS" : "");
        if (M.view) {
            uint8_t fc[3];
            acr_faction_colour(M.view, fc);
            acr_hud_rect(x, ry + 27, 9, 9, fc[0], fc[1], fc[2], 255, 1);
        }
        acr_hud_text(x + (M.view ? 16 : 0), ry + 26, shown, WHITE);
    }
    hints(M.folder == MF_USER ? "UP/DOWN: CHOOSE   LEFT/RIGHT: CLIENT   A: BRIEFING   X: MISSION HUB   B: BACK"
                              : "UP/DOWN: CHOOSE   LEFT/RIGHT: CLIENT   A: BRIEFING   X: STANDINGS   B: BACK");
}

/* A mission's online standings: the clear rate and the fastest clears.
 * 8-unit text, inside 640 x 480. */
static void draw_standings(float hud_w) {
    results_standings_poll(&g_stand);
    header(hud_w, "STANDINGS");
    const acr_gen1_mission_info *m = &M.list.m[M.cur];
    const float x = 40, w = SDL_max(560.0f, SDL_min(hud_w - 80.0f, 760.0f));
    panel(x - 16, 48, w + 32, 380);
    char line[96], name[48];
    upper(m->name, name, sizeof name);
    SDL_snprintf(line, sizeof line, "%s  %s", m->id, name);
    acr_hud_text_size(x, 60, line, 13, WHITE, 255);
    uint8_t fc[3];
    const int client = acr_faction_of_client(m->requester);
    acr_faction_colour(client, fc);
    acr_hud_rect(x, 87, 9, 9, fc[0], fc[1], fc[2], 255, client != 0);
    upper(m->requester[0] ? m->requester : "-", name, sizeof name);
    SDL_snprintf(line, sizeof line, "CLIENT: %s", name);
    acr_hud_text(x + 16, 86, line, WHITE);
    const float y0 = 116;
    if (g_stand.state != 2) {
        acr_hud_text(x, y0, g_stand.state == 1 ? "ASKING THE RELAY..."
                            : (m->own || m->custom) && !m->user ? "NO ANSWER FROM THE RELAY. TRY AGAIN LATER."
                                                                : "ONLY MISSIONS THAT COME WITH THE GAME HAVE STANDINGS.", WHITE);
        hints("B: BACK");
        return;
    }
    const int pct = g_stand.attempts ? g_stand.clears * 100 / g_stand.attempts : 0;
    SDL_snprintf(line, sizeof line, "ATTEMPTS %d   CLEARS %d   CLEAR RATE %d%%", g_stand.attempts, g_stand.clears, pct);
    acr_hud_text(x, y0, line, WHITE);
    const float ly = y0 + 34;
    /* the fastest clears, one per pilot */
    const float rx = x;
    acr_hud_text(rx, ly, "FASTEST CLEARS", HILITE);
    if (!g_stand.nbest) acr_hud_text(rx, ly + 22, "NO CLEARS YET.", WHITE);
    for (int i = 0; i < g_stand.nbest; ++i) {
        const float y = ly + 22 + 22.0f * (float)i;
        const int t = g_stand.best[i].time_ms;
        SDL_snprintf(line, sizeof line, "%2d  %d:%02d.%d", i + 1, t / 60000, (t / 1000) % 60, (t / 100) % 10);
        acr_hud_text(rx, y, line, i == 0 ? 255 : 0xe4, i == 0 ? 236 : 0xe0, i == 0 ? 120 : 0xd4);
        acr_hud_text(rx + 116, y, g_stand.best[i].pilot, WHITE);
    }
    hints("B: BACK");
}

/* Text in lines that fit w (8 px a letter), split at spaces. */
static void wrapped(float x, float y, float w, const char *t, int tone) {
    static const uint8_t c[3][3] = { { WHITE }, { GOOD }, { BAD } };
    const int room = SDL_max(8, (int)(w / 8.0f));
    while (*t) {
        int n = (int)SDL_strlen(t);
        if (n > room) { n = room; while (n > 0 && t[n] != ' ') --n; if (!n) n = room; }
        char line[128];
        SDL_snprintf(line, sizeof line, "%.*s", SDL_min(n, 127), t);
        acr_hud_text(x, y, line, c[tone][0], c[tone][1], c[tone][2]);
        y += 16;
        t += n;
        while (*t == ' ') ++t;
    }
}

/* The code keyboard (letters the relay's codes use), and the fetch. */
static void draw_code(float hud_w) {
    header(hud_w, "MY MISSIONS");
    const float kw = 40, kh = 30, gw = CODE_COLS * kw, x = (hud_w - gw) * 0.5f, y = 120;
    panel(x - 24, 52, gw + 48, 92 + CODE_ROWS * kh);
    acr_hud_text(x, 60, "SHARE CODE OF A MISSION", DIM);
    char shown[12];
    SDL_snprintf(shown, sizeof shown, "%.4s%s%s", g_code, SDL_strlen(g_code) > 4 ? "-" : "", SDL_strlen(g_code) > 4 ? g_code + 4 : "");
    char line[16];
    SDL_snprintf(line, sizeof line, "%s%s", shown, M.screen == MS_CODE && SDL_strlen(g_code) < 8 ? "_" : "");
    acr_hud_text_size(x, 80, line, 24, HILITE, 255);
    if (M.screen == MS_CODE) {
        for (int ky = 0; ky < 4; ++ky)
            for (int kx = 0; kx < CODE_COLS; ++kx) {
                const float cx = x + kx * kw, cy = y + ky * kh;
                const int on = kx == g_kx && ky == g_ky;
                if (on) ui_select(cx, cy - 4, kw - 4, kh - 6);
                char k[2] = { k_code_chars[ky * CODE_COLS + kx], 0 };
                acr_hud_text_size(cx + 12, cy, k, 16, on ? 255 : 220, on ? 220 : 230, on ? 120 : 235, 255);
            }
        static const char *const lab[3] = { "DEL", "PASTE", "GET" };
        static const int span[3][2] = { { 0, 2 }, { 2, 5 }, { 5, 8 } };
        for (int k = 0; k < 3; ++k) {
            const float cx = x + span[k][0] * kw, cw = (float)(span[k][1] - span[k][0]) * kw;
            const int on = g_ky == 4 && g_kx >= span[k][0] && g_kx < span[k][1];
            if (on) ui_select(cx, y + 4 * kh - 4, cw - 4, kh - 6);
            acr_hud_text(cx + (cw - 4 - 8.0f * (float)SDL_strlen(lab[k])) * 0.5f, y + 4 * kh + 2, lab[k], on ? 255 : 220, on ? 220 : 230, on ? 120 : 235);
        }
        hints("A: TYPE   X: DELETE   B: BACK   (KEYBOARD: TYPE IT, ENTER GETS IT)");
    } else {
        wrapped(x - 8, y, gw + 16, g_get_msg, g_get ? 0 : g_get_ok ? 1 : 2);
        hints(g_get ? "B: STOP WAITING" : g_code_back == MS_HUB ? "A: BACK TO THE HUB" : g_get_ok ? "A: TO THE LIST" : "A: TRY ANOTHER CODE");
    }
}

/* Stars as five boxes (the HUD font has no star): filled to the rounded average. */
static void hub_stars(float x, float y, int stars10, int votes) {
    const int full = votes ? (stars10 + 5) / 10 : 0;
    for (int k = 0; k < 5; ++k) {
        if (k < full) acr_hud_rect(x + 10.0f * (float)k, y + 1, 8, 8, 0xff, 0xd2, 0x7a, 255, 1);
        else acr_hud_rect(x + 10.0f * (float)k, y + 1, 8, 8, 0x8d, 0x9a, 0xa3, 255, 0);
    }
}
static void draw_hub(float hud_w) {
    hub_poll();
    header(hud_w, "MISSION HUB");
    const float x = 40, w = SDL_max(560.0f, SDL_min(hud_w - 80.0f, 760.0f));
    /* the sort tabs (LEFT / RIGHT) and the page (L1 / R1) */
    float tx = x;
    for (int k = 0; k < 3; ++k) {
        const float tw = 8.0f * (float)SDL_strlen(k_hub_sort_name[k]) + 16;
        if (k == g_hub.sort) ui_select(tx - 4, 50, tw, 16);
        acr_hud_text(tx + 4, 54, k_hub_sort_name[k], k == g_hub.sort ? 255 : 200, k == g_hub.sort ? 236 : 205, k == g_hub.sort ? 120 : 210);
        tx += tw + 8;
    }
    char line[160];
    const int pages = g_hub.pg.total > 0 ? (g_hub.pg.total + ACR_GEN1_HUB_PAGE - 1) / ACR_GEN1_HUB_PAGE : 1;
    if (g_hub.state == 2) {
        SDL_snprintf(line, sizeof line, "PAGE %d/%d  (%d)", g_hub.page + 1, pages, g_hub.pg.total);
        text_right(x + w, 54, line, WHITE);
    }
    const float ly = 74;
    panel(x - 16, ly, w + 32, 30 + 20.0f * HUB_ROWS);
    acr_hud_text(x, ly + 8, "MISSION", HILITE);   /* (white labels: the dim grey doesn't read here on a CRT) */
    text_right(x + w - 150, ly + 8, "RATING", HILITE);
    text_right(x + w - 80, ly + 8, "PLAYS", HILITE);
    text_right(x + w, ly + 8, "STATUS", HILITE);
    if (g_hub.state != 2 || !g_hub.pg.count) {
        const char *t = g_hub.state == 1 ? "ASKING THE SHARING SERVER..."
                      : g_hub.state == 3 ? (relay_url()[0] ? "NO ANSWER FROM THE SHARING SERVER. A: TRY AGAIN." : "THIS BUILD OF THE GAME HAS NO SHARING SERVER.")
                      : "NO MISSIONS PUBLISHED YET. MAKE ONE IN THE MISSION BUILDER AND PRESS PUBLISH.";
        wrapped(x, ly + 30, w, t, 0);
    }
    for (int i = 0; g_hub.state == 2 && i < HUB_ROWS && g_hub.top + i < g_hub.pg.count; ++i) {
        const int k = g_hub.top + i;
        const acr_gen1_hub_entry *h = &g_hub.pg.e[k];
        const float y = ly + 28 + 20.0f * (float)i;
        const int sel = k == g_hub.cur;
        if (sel) row_bar(x, y, w + 12);
        char name[48];
        upper(h->name, name, sizeof name);
        name[w >= 700 ? 40 : 30] = 0;
        const int on = g_hub.ready[k] != 0;
        acr_hud_text(x, y, name, on ? (sel ? 255 : 220) : 170, on ? (sel ? 220 : 230) : 176, on ? (sel ? 120 : 235) : 184);
        hub_stars(x + w - 150 - 96, y, h->stars10, h->votes);
        SDL_snprintf(line, sizeof line, "%d", h->votes);
        text_right(x + w - 150, y, h->votes ? line : "-", WHITE);
        SDL_snprintf(line, sizeof line, "%d", h->downloads);
        text_right(x + w - 80, y, line, WHITE);
        if (g_hub.got[k]) { static const uint8_t good[3] = { GOOD }; text_right(x + w, y, "GOT", good[0], good[1], good[2]); }
        else if (!on) { static const uint8_t bad[3] = { BAD }; text_right(x + w, y, "NO DISC", bad[0], bad[1], bad[2]); }
    }
    /* the chosen one */
    const float dy = ly + 30 + 20.0f * HUB_ROWS + 6;
    panel(x - 16, dy, w + 32, UI_BOTTOM - 8 - dy);
    if (g_hub.state == 2 && g_hub.cur < g_hub.pg.count) {
        const acr_gen1_hub_entry *h = &g_hub.pg.e[g_hub.cur];
        char rq[32], win[32];
        upper(h->requester, rq, sizeof rq);
        upper(h->win, win, sizeof win);
        if (h->votes) SDL_snprintf(line, sizeof line, "%s   CLIENT %s   %d.%d STARS", h->code, rq, h->stars10 / 10, h->stars10 % 10);
        else SDL_snprintf(line, sizeof line, "%s   CLIENT %s   NOT RATED YET", h->code, rq);
        acr_hud_text(x, dy + 8, line, HILITE);
        const char *need = g_hub.ready[g_hub.cur] == 2 ? "OWN MAP (BUILT FROM YOUR DISCS)"
                         : g_hub.ready[g_hub.cur] ? "READY TO FLY"
                         : h->map >= ACR_GEN1_AC1_MAP_BASE ? "NEEDS YOUR ARMORED CORE DISC" : "NEEDS YOUR PROJECT PHANTASMA DISC";
        SDL_snprintf(line, sizeof line, "%s   UNITS %d   %s   %d DAY%s OLD", win, h->units, need, h->days, h->days == 1 ? "" : "S");
        acr_hud_text(x, dy + 24, line, g_hub.ready[g_hub.cur] ? 220 : 255, g_hub.ready[g_hub.cur] ? 230 : 120, g_hub.ready[g_hub.cur] ? 235 : 110);
        char sum[220];
        upper(h->summary, sum, sizeof sum);
        const size_t cut = (size_t)SDL_max(8.0f, w / 8.0f) * 3;   /* three lines at most */
        if (cut < sizeof sum) sum[cut] = 0;
        wrapped(x, dy + 42, w, sum[0] ? sum : "(NO BRIEFING)", 0);
    }
    hints("LEFT/RIGHT: SORT   L1/R1: PAGE   A: GET   TRIANGLE: RATE   X: CODE   B: BACK");
}
/* Rating one (MS_RATE): 1-5 stars, or REPORT it to the owner. */
static void draw_rate(float hud_w) {
    draw_hub(hud_w);
    const float pw = 360, ph = 120, px = (hud_w - pw) * 0.5f, py = 170;
    ui_popup(px, py, pw, ph);
    const acr_gen1_hub_entry *h = &g_hub.pg.e[g_hub.cur];
    char name[48];
    upper(h->name, name, sizeof name);
    name[40] = 0;
    acr_hud_text(px + 16, py + 12, "RATE", DIM);
    acr_hud_text(px + 56, py + 12, name, WHITE);
    for (int k = 0; k < 5; ++k) {
        const float bx = px + 24 + 44.0f * (float)k, by = py + 40;
        const int lit = g_hub.choice < 5 && k <= g_hub.choice;
        if (k == g_hub.choice) ui_select(bx - 6, by - 6, 36, 34);
        acr_hud_rect(bx, by, 24, 22, 0xff, 0xd2, 0x7a, 255, lit);
        char d[2] = { (char)('1' + k), 0 };
        acr_hud_text(bx + 8, by + 7, d, lit ? 30 : 220, lit ? 24 : 220, lit ? 10 : 220);
    }
    const float rx = px + 24 + 44.0f * 5;
    if (g_hub.choice == 5) ui_select(rx - 6, py + 34, 100, 34);
    acr_hud_text(rx + 8, py + 47, "REPORT", 255, 120, 110);
    acr_hud_text(px + 16, py + 92, g_hub.choice == 5 ? "TELL THE OWNER IT'S BROKEN OR NASTY." : "A: SEND   B: BACK", WHITE);
    hints("LEFT/RIGHT: CHOOSE   A: SEND   B: BACK");
}

/* One line of briefing text with the disc's markup: "@1" .. "@0"
 * highlighted, "%n" (picture n) not drawn but added to `pics` (a bit per
 * picture). */
/* Results flair (docs/CHANGELOG.md, 2026-12-17 "Results and briefing flair"):
 * ACR_NO_FLAIR=1 draws these screens still, as before. */
static int g_no_flair = -1;
#define GRADE_STAMP_MS 2400   /* when the letter lands */
/* 0..1 eased out (fast, then settling); 1 at once without flair. */
static float flair_ease(float f) {
    if (g_no_flair) return 1.0f;
    f = SDL_clamp(f, 0.0f, 1.0f);
    return 1.0f - (1.0f - f) * (1.0f - f);
}

/* Briefing flair: a page's text types itself out (g_type_left letters still
 * to draw this frame, -1 = all; g_type_x/y where the last one ended). */
static int g_type_left = -1;
static float g_type_x, g_type_y;
#define BRIEF_TYPE_CPS 150   /* letters a second */

static void markup_line(float x, float y, const char *s, size_t n, int *hi, unsigned *pics) {
    char seg[128];
    size_t k = 0;
    for (size_t i = 0; i <= n; ++i) {
        const int end = i == n;
        const int code = !end && (s[i] == '@' || s[i] == '%') && i + 1 < n && s[i + 1] >= '0' && s[i + 1] <= '9';
        if ((end || code) && k) {
            seg[k] = 0;
            if (*hi) acr_hud_text_size(x, y, seg, TEXT_SIZE, HILITE, 255);
            else acr_hud_text_size(x, y, seg, TEXT_SIZE, WHITE, 255);
            x += TEXT_SIZE * (float)k;
            k = 0;
        }
        if (end) break;
        if (code) {
            if (s[i] == '@') *hi = s[i + 1] == '1';
            else *pics |= 1u << (s[i + 1] - '0');
            ++i;
            continue;
        }
        if (g_type_left == 0) continue;   /* not typed yet (codes above still count) */
        if (k + 1 < sizeof seg) seg[k++] = s[i];
        if (g_type_left > 0) { --g_type_left; g_type_x = x + TEXT_SIZE * (float)k; g_type_y = y; }
    }
}

static void draw_brief(float hud_w) {
    if (g_no_flair < 0) { const char *e = SDL_getenv("ACR_NO_FLAIR"); g_no_flair = e && *e && *e != '0'; }
    /* since this page of this mission came up (briefing flair, docs/CHANGELOG.md) */
    static Uint64 s_t0;
    static int s_page = -1;
    static char s_id[sizeof M.shown.id];
    const Uint64 now_ = SDL_GetTicks();
    if (s_page != M.page || SDL_strcmp(s_id, M.shown.id) || now_ - s_t0 > 600000) {
        if (!(s_page == M.page && !SDL_strcmp(s_id, M.shown.id))) s_t0 = now_;
        s_page = M.page;
        SDL_strlcpy(s_id, M.shown.id, sizeof s_id);
    }
    const int bt = g_no_flair ? 1000000 : (int)SDL_min(now_ - s_t0, (Uint64)1000000);
    const acr_gen1_mission_info *m = &M.shown;
    char title[64], nm[48];
    upper(m->name, nm, sizeof nm);
    SDL_snprintf(title, sizeof title, "MISSIONS  -  %s", nm);
    header(hud_w, title);
    const float x = 40, w = SDL_max(560.0f, SDL_min(hud_w - 80.0f, 760.0f)), y0 = 56, ph = 330;
    panel(x - 16, y0, w + 32, ph);
    unsigned pics = 0;
    if (M.page == 0) {
        /* The mail header, laid out as the disc's own header page. */
        char line[96], c[24];
        float y = y0 + 24;
        if (m->sender[0]) {
            SDL_snprintf(line, sizeof line, "Sender:    %s", m->sender);
            acr_hud_text_size(x, y, line, TEXT_SIZE, WHITE, (uint8_t)SDL_clamp(bt * 255 / 200, 0, 255));
            y += TEXT_SIZE * 1.6f;
        }
        SDL_snprintf(line, sizeof line, "Requester: %s", m->requester[0] ? m->requester : "-");
        acr_hud_text_size(x, y, line, TEXT_SIZE, WHITE, (uint8_t)SDL_clamp((bt - 120) * 255 / 200, 0, 255));
        y += TEXT_SIZE * 3.2f;
        num((long)((float)pay_of(m) * flair_ease((float)(bt - 240) / 600.0f)), c, sizeof c);   /* counts up */
        SDL_snprintf(line, sizeof line, "Reward:    %s C", c);
        acr_hud_text_size(x, y, line, TEXT_SIZE, HILITE, (uint8_t)SDL_clamp((bt - 240) * 255 / 200, 0, 255));
        y += TEXT_SIZE * 3.2f;
        if (m->own) {
            /* Variant 3 is never briefed: its briefing reads as variant 1's. */
            SDL_snprintf(line, sizeof line, "ARMORED-CORER MISSION (PROLOGUE 4, %s VARIANT).",
                         acr_gen1_mission_variant_name(m->briefed ? m->briefed : 1));
            acr_hud_text(x, y, line, DIM);
        }
        else if (m->custom) {
            acr_hud_text(x, y, "ARMORED-CORER MISSION.", DIM);
            if (graded(m) && m->playable && !acr_gen1_mission_locked(&g_record, m, NULL)) brief_grades(m, x, y + 40, w);
            /* SIGNAL LOST: which mission locates it (its `needs`) */
            const char *need_ = NULL;
            if (m->playable && acr_gen1_mission_locked(&g_record, m, &need_)) {
                char nl_[96];
                const acr_gen1_mission_info *nm_ = NULL;
                for (int r_ = 0; need_ && r_ < M.list.count; ++r_)
                    if (!SDL_strcmp(M.list.m[r_].id, need_)) nm_ = &M.list.m[r_];
                SDL_snprintf(nl_, sizeof nl_, "SIGNAL LOST. CLEAR %s %s FIRST.", need_ ? need_ : "", nm_ ? nm_->name : "");
                upper(nl_, nl_, sizeof nl_);
                acr_hud_text(x, y + 16, nl_, BAD);
            }
            /* greyed: its map isn't in this import (missions_init); say which disc */
            else if (!m->playable)
                acr_hud_text(x, y + 16, m->map >= ACR_GEN1_OWN_MAP_FIRST ? "NEEDS ITS MAP'S DISC IMPORTED (AC OR PP)."
                                        : m->map >= ACR_GEN1_AC1_MAP_BASE ? "NEEDS YOUR ARMORED CORE DISC IMPORTED (ITS MAPS)."
                                                                          : "NEEDS YOUR PROJECT PHANTASMA DISC IMPORTED.", BAD);
        }
        else {
            acr_hud_text(x, y, SDL_strncmp(m->id, "PP-", 3) == 0 ? "FROM YOUR PROJECT PHANTASMA DISC."
                                                         : "FROM YOUR MASTER OF ARENA DISC.", DIM);
            if (!m->pages) acr_hud_text(x, y + 16, "THE DISC HAS NO BRIEFING FOR THIS MISSION.", DIM);
        }
    } else {
        const char *t = m->page[M.page - 1];
        float y = y0 + 24;
        int hi = 0;
        /* the page types itself out, a block cursor at the end of it */
        g_type_left = g_no_flair ? -1 : bt * BRIEF_TYPE_CPS / 1000;
        g_type_x = x;
        g_type_y = y;
        while (*t) {
            const char *nl = SDL_strchr(t, '\n');
            const size_t n = nl ? (size_t)(nl - t) : SDL_strlen(t);
            markup_line(x, y, t, n, &hi, &pics);
            y += TEXT_SIZE * 1.6f;
            t += n + (nl ? 1 : 0);
        }
        if (g_type_left == 0 || (g_type_left > 0 && g_type_left < BRIEF_TYPE_CPS && (bt / 250) % 2 == 0))
            acr_hud_rect(g_type_x + 1, g_type_y, TEXT_SIZE * 0.6f, TEXT_SIZE, HILITE, 255, 1);
        g_type_left = -1;
    }
    /* The pictures the page names, beside the text (104 x 100 on the PS1). */
    {
        const float pw = 146, pht = 140;
        float py = y0 + 12;
        for (int k = 0; k < ACR_GEN1_MISSION_PAGES; ++k) {
            if (!(pics & (1u << k)) || !M.pic[k].id || py + pht > y0 + ph - 24) continue;
            const float px = x + w - pw;
            acr_hud_rect(px - 2, py - 2, pw + 4, pht + 4, 70, 90, 100, 255, 0);
            /* the picture scans in from the top, then target corners and a slow scan line */
            const float in = g_no_flair ? 1.0f : SDL_clamp((float)(bt - 150) / 450.0f, 0.0f, 1.0f);
            if (in > 0) acr_hud_sprite(M.pic[k].id, M.pic[k].w, M.pic[k].h, 0, 0, (float)M.pic[k].w, (float)M.pic[k].h * in,
                                       px, py, pw, pht * in, 255, 255, 255, 255, ACR_HUD_ALPHA);
            if (!g_no_flair) {
                if (in > 0 && in < 1) acr_hud_line_add(px, py + pht * in, px + pw, py + pht * in, 190, 255, 220, 2);
                else if (in >= 1) {
                    const int st = (bt - 600) % 4200;   /* a scan line now and then */
                    if (st < 900) acr_hud_line_add(px, py + pht * (float)st / 900.0f, px + pw, py + pht * (float)st / 900.0f, 60, 110, 80, 1);
                    const float g = 10.0f + 2.0f * SDL_sinf((float)bt * 0.004f), o = 4.0f;
                    const uint8_t ca = 255;
                    const float x0 = px + o, y0_ = py + o, x1 = px + pw - o, y1 = py + pht - o;
                    acr_hud_line(x0, y0_, x0 + g, y0_, HILITE, ca); acr_hud_line(x0, y0_, x0, y0_ + g, HILITE, ca);
                    acr_hud_line(x1 - g, y0_, x1, y0_, HILITE, ca); acr_hud_line(x1, y0_, x1, y0_ + g, HILITE, ca);
                    acr_hud_line(x0, y1, x0 + g, y1, HILITE, ca); acr_hud_line(x0, y1 - g, x0, y1, HILITE, ca);
                    acr_hud_line(x1 - g, y1, x1, y1, HILITE, ca); acr_hud_line(x1, y1 - g, x1, y1 + 1, HILITE, ca);
                }
            }
            py += pht + 10;
        }
    }
    if (!g_no_flair && bt < 320) {   /* a bright line runs down the pane as the page opens */
        const float sy = y0 + 2 + (ph - 4) * (float)bt / 320.0f;
        acr_hud_line_add(x - 14, sy, x + w + 14, sy, 70, 90, 80, 2);
    }
    char line[64];
    SDL_snprintf(line, sizeof line, "PAGE %d / %d", M.page + 1, brief_pages());
    text_right(x + w, y0 + ph - 18, line, DIM);
    if (M.view_only) acr_hud_text(x, y0 + ph - 18, "NOT AVAILABLE YET: READ ONLY", BAD);
    if (M.screen == MS_ASK) {
        const float aw = 300, ax = hud_w * 0.5f - aw * 0.5f, ay = 372;
        panel(ax, ay, aw, 48);
        acr_hud_text(ax + 16, ay + 10, "ACCEPT THIS MISSION?", WHITE);
        const int hire_ = hire_ok(&M.shown);
        acr_hud_text(ax + (hire_ ? 36 : 60), ay + 28, "YES", M.ask == 0 ? 255 : 120, M.ask == 0 ? 220 : 135, M.ask == 0 ? 120 : 145);
        if (hire_) acr_hud_text(ax + 118, ay + 28, "WINGMAN", M.ask == 2 ? 255 : 120, M.ask == 2 ? 220 : 135, M.ask == 2 ? 120 : 145);
        acr_hud_text(ax + (hire_ ? 236 : 200), ay + 28, "NO", M.ask == 1 ? 255 : 120, M.ask == 1 ? 220 : 135, M.ask == 1 ? 120 : 145);
    }
    hints(M.page + 1 < brief_pages() ? "LEFT/RIGHT: PAGE   A: NEXT PAGE   B: BACK"
                                     : M.view_only ? "LEFT: PAGE   B: BACK" : "LEFT: PAGE   A: ACCEPT   B: BACK");
}

/* A report number as the game draws it (0x8009159C): 8-pixel digits from
 * the "0123456789-" strip, right-aligned in ten places from x, red when
 * below zero. */
static void report_number(float ox, float s, int x, int y, int32_t v) {
    const tex *t = v < 0 ? &M.digits_red : &M.digits;
    if (!t->id) return;
    char d[16];
    int n = 0;
    long u = v;
    if (u < 0) { d[n++] = 10; u = -u; }
    char tmp[12];
    int k = 0;
    do { tmp[k++] = (char)(u % 10); u /= 10; } while (u && k < 10);
    while (k) d[n++] = tmp[--k];
    float px = (float)(x + (9 - n) * 8);
    for (int i = 0; i < n; ++i, px += 8)
        acr_hud_sprite(t->id, t->w, t->h, 8.0f * (float)d[i], 0, 8, 16, ox + px * s, (float)y * s, 8 * s, 16 * s,
                       255, 255, 255, 255, ACR_HUD_ALPHA);
}

static void draw_report(float hud_w, int elapsed_ms) {
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 255, 1);
    const tex *p = &M.report[M.report_pic];
    const float s = 2.0f, ox = (hud_w - 320.0f * s) * 0.5f;
    M.report_ms += elapsed_ms;
    if (!p->id) {
        acr_hud_text(40, 60, "RE-IMPORT YOUR DISC FOR THE INCOME AND EXPENSE REPORT.", WHITE);
    } else {
        acr_hud_sprite(p->id, p->w, p->h, 0, 0, (float)p->w, (float)p->h, ox, 0, 320 * s, 240 * s, 255, 255, 255, 255,
                       ACR_HUD_ALPHA);
    }
    /* Rows as 0x80091804 places them, shown one after another (frames 0,
     * 5, 10, 15, 20, 30, 45 of the screen). */
    static const struct { int y, frame; } k_row[7] = {
        { 0x38, 0 }, { 0x48, 5 }, { 0x5E, 10 }, { 0x6F, 15 }, { 0x80, 20 }, { 0x9D, 30 }, { 0xBD, 45 } };
    const int32_t v[7] = { M.rep.reward, M.rep.addition, M.rep.ammo, M.rep.repair, M.rep.deduction, M.rep.balance,
                           M.rep.credits };
    const int frame = M.report_ms * 30 / 1000;
    if (g_no_flair < 0) { const char *e = SDL_getenv("ACR_NO_FLAIR"); g_no_flair = e && *e && *e != '0'; }
    for (int i = 0; i < 7; ++i)
        if (frame >= k_row[i].frame) {
            /* each number counts up to its value as its row comes in (the disc shows it at once) */
            const float f = flair_ease((float)(M.report_ms - k_row[i].frame * 1000 / 30) / 400.0f);
            report_number(ox, s, 0xCA, k_row[i].y, f >= 1.0f ? v[i] : (int32_t)((float)v[i] * f));
        }
    (void)hud_w;
}

/* ---- mission grades (docs/missions/GRADES.md) ---- */


static void grade_colour(int g, uint8_t c[3]) {
    static const uint8_t k[6][3] = { { 150, 150, 150 }, { 200, 120, 110 }, { 200, 200, 200 },
                                     { 120, 200, 235 }, { 140, 235, 140 }, { 255, 214, 90 } };
    memcpy(c, k[g >= 0 && g <= 5 ? g : 0], 3);
}

/* The briefing's best grade and hidden objectives (found ones named, the
 * rest "???"), from y down; 8-unit text inside 640 x 480. */
static void brief_grades(const acr_gen1_mission_info *m, float x, float y, float w) {
    unsigned found = 0;
    const int best = acr_gen1_mission_best(&g_record, m->id, &found);
    acr_gen1_hidden h[3];
    const int n = hidden_of(m, h);
    int got = 0;
    for (int k = 0; k < n; ++k) got += (found >> k) & 1;
    char line[96];
    uint8_t c[3];
    grade_colour(best, c);
    acr_hud_text(x, y, "BEST RANK", WHITE);
    acr_hud_text_size(x + 88, y - 4, acr_gen1_grade_letter(best), 16, c[0], c[1], c[2], 255);
    SDL_snprintf(line, sizeof line, "HIDDEN OBJECTIVES %d / %d", got, n);
    acr_hud_text(x + 136, y, line, WHITE);
    const int32_t par = acr_gen1_grade_par(m->par_s, 0, m->time_ms);
    for (int k = 0; k < n; ++k) {
        const float ly = y + 20 + 16.0f * (float)k;
        if ((found >> k) & 1) {
            char t[48];
            acr_gen1_hidden_text(&h[k], par, pay_of(m), t, sizeof t);
            SDL_snprintf(line, sizeof line, "+ %s: %s", acr_gen1_hidden_name(&h[k]), t);
            if (h[k].kind == ACR_GEN1_HID_TIME && !h[k].value) SDL_snprintf(line, sizeof line, "+ %s: CLEAR WITHIN PAR", acr_gen1_hidden_name(&h[k]));
            acr_hud_text(x + 8, ly, line, GOOD);
        } else acr_hud_text(x + 8, ly, "? ??????  (MEET IT IN A SORTIE TO REVEAL IT)", 190, 200, 205);
    }
    (void)w;
}

static void draw_grade(float hud_w, int elapsed_ms) {
    if (g_no_flair < 0) { const char *e = SDL_getenv("ACR_NO_FLAIR"); g_no_flair = e && *e && *e != '0'; }
    /* the show waits for the RETURNING card to clear (it used to run under it) */
    if (g_no_flair || !ui_transition_input_blocked(SDL_GetTicks())) M.gr_ms += elapsed_ms;
    const acr_gen1_mission_info *m = &M.fly;
    char title[64], nm[48];
    upper(m->name, nm, sizeof nm);
    SDL_snprintf(title, sizeof title, "MISSION GRADE  -  %s", nm);
    header(hud_w, title);
    /* the stamp's hit: the pane jolts for a moment (results flair, docs/CHANGELOG.md) */
    const int hit = M.gr_ms - GRADE_STAMP_MS;
    const int jolt = g_no_flair || hit < 0 || hit >= 160 ? 0 : (160 - hit) / 40 + 1;
    const float jx = (float)((hit / 30) % 2 ? jolt : -jolt), jy = (float)((hit / 45) % 2 ? -jolt : jolt) * 0.5f;
    const float x = 40 + jx, w = SDL_max(560.0f, SDL_min(hud_w - 80.0f, 760.0f)), y0 = 56 + jy;
    panel(x - 16, y0, w + 32, 380);
    const int success = M.rep.success;
    char line[96], v[48];
    if (!g_no_flair && hit >= 0 && hit - elapsed_ms < 0) sfx_ui(SFX_UI_OK);   /* the stamp lands */
    /* left: the five parts, one after another */
    static const char *const k_part[5] = { "AP LEFT", "TIME", "ENEMIES DOWN", "AMMUNITION", "HIDDEN OBJECTIVES" };
    static const int k_max[5] = { 35, 25, 15, 10, 15 };
    for (int i = 0; i < 5; ++i) {
        if (M.gr_ms < 250 * i) break;
        const float y = y0 + 20 + 24.0f * (float)i;
        acr_hud_text(x, y, k_part[i], WHITE);
        switch (i) {
        case 0: SDL_snprintf(v, sizeof v, "%d%%", M.gr_ap); break;
        case 1: SDL_snprintf(v, sizeof v, "%d:%02d / PAR %d:%02d", M.gr_secs / 60, M.gr_secs % 60, (int)M.gr.par / 60, (int)M.gr.par % 60); break;
        case 2: SDL_snprintf(v, sizeof v, "%d / %d", M.gr_downed, M.gr_enemies); break;
        case 3: num(-M.rep.ammo, v, sizeof v); SDL_strlcat(v, " C", sizeof v); break;
        default: SDL_snprintf(v, sizeof v, "%d / %d", M.gr.met_count, M.gr_hids); break;
        }
        acr_hud_text(x + 160, y, v, WHITE);
        /* its points count up and a bar fills under the row */
        const float f = flair_ease((float)(M.gr_ms - 250 * i) / 450.0f);
        const int pts = (int)((float)M.gr.part[i] * f + 0.5f);
        SDL_snprintf(line, sizeof line, "%d / %d", pts, k_max[i]);
        text_right(x + 394, y, line, HILITE);
        if (!g_no_flair) {
            const float bw = 394.0f, fill = bw * (float)pts / (float)k_max[i];
            const int full = M.gr.part[i] >= k_max[i];
            acr_hud_rect(x, y + 13, bw, 3, 40, 46, 52, 255, 1);
            if (fill > 0) acr_hud_rect(x, y + 13, fill, 3, full ? 255 : 150, full ? 214 : 190, full ? 90 : 205, 255, 1);
            if (f < 1.0f && fill > 2) acr_hud_rect(x + fill - 2, y + 11, 3, 7, 255, 255, 255, 255, 1);   /* the bar's bright tip */
        }
    }
    /* the hidden objectives: met ones named, the rest kept hidden unless found before */
    const float hy = y0 + 152;
    if (M.gr_ms >= 1300) {
        acr_hud_text(x, hy, "BONUS OBJECTIVES", HILITE);
        for (int k = 0; k < M.gr_hids; ++k) {
            const float ly = hy + 20 + 18.0f * (float)k;
            const int met = (M.gr.met >> k) & 1, known = met || ((M.gr_found_before >> k) & 1);
            char t[48];
            acr_gen1_hidden_text(&M.gr_hid[k], M.gr.par, pay_of(m), t, sizeof t);
            if (known) SDL_snprintf(line, sizeof line, "%s %s: %s", met ? "+" : "-", acr_gen1_hidden_name(&M.gr_hid[k]), t);
            else SDL_strlcpy(line, "- ??????", sizeof line);
            if (met && !((M.gr_found_before >> k) & 1)) SDL_strlcat(line, "  NEW!", sizeof line);
            if (met) acr_hud_text(x + 8, ly, line, GOOD);
            else acr_hud_text(x + 8, ly, line, 190, 200, 205);
        }
    }
    /* the pay it earned */
    const float py = y0 + 250;
    if (M.gr_ms >= 1700) {
        if (success) {
            const float pf = flair_ease((float)(M.gr_ms - 1700) / 500.0f);   /* the pay counts up */
            num((long)((float)M.gr.pay_grade * pf + 0.5f), v, sizeof v);
            SDL_snprintf(line, sizeof line, "RANK BONUS          + %s C", v);
            acr_hud_text(x, py, line, WHITE);
            num((long)((float)M.gr.pay_hidden * pf + 0.5f), v, sizeof v);
            SDL_snprintf(line, sizeof line, "OBJECTIVE BONUS     + %s C", v);
            acr_hud_text(x, py + 18, line, WHITE);
            acr_hud_text(x, py + 42, "PAID AS THE REPORT'S SPECIAL ADDITION.", 190, 200, 205);
        } else acr_hud_text(x, py, "MISSION FAILED: NO GRADE, NO BONUS.", BAD);
    }
    /* right: the letter */
    const float lx = x + w - 150, ly = y0 + 40;
    acr_hud_text(lx + 22, ly - 14, "RANK", WHITE);
    if (M.gr_ms >= 2100) {
        uint8_t c[3];
        const int g = success ? M.gr.grade : 0;
        grade_colour(g, c);
        const int t = M.gr_ms - 2100;
        const float sz = t < 300 ? 150.0f - (float)t * 0.2f : 90.0f;   /* stamps down */
        const char *L = acr_gen1_grade_letter(g);
        const float cx = lx + 45, cy = ly + 60;
        const int after = t - 300;   /* since the stamp landed */
        if (!g_no_flair && after >= 0) {
            /* the stamp's frame, two rings running out from the hit, and a flash */
            acr_hud_rect(cx - 51, cy - 51, 102, 102, c[0], c[1], c[2], 255, 0);
            acr_hud_rect(cx - 49, cy - 49, 98, 98, c[0], c[1], c[2], 150, 0);
            for (int r = 0; r < 2; ++r) {
                const int rt = after - r * 120;
                if (rt < 0 || rt >= 520) continue;
                const float d = 51.0f + (float)rt * 0.16f;
                acr_hud_rect(cx - d, cy - d, d * 2, d * 2, c[0], c[1], c[2], (uint8_t)(220 - rt * 220 / 520), 0);
            }
            if (after < 220) acr_hud_rect(cx - 51, cy - 51, 102, 102, 255, 255, 255, (uint8_t)(200 - after * 200 / 220), 1);
            /* S and A: glints around the letter for as long as the screen is up */
            if (success && g >= 4) {
                static const float k_gl[6][2] = { { -70, -50 }, { 66, -62 }, { 74, 20 }, { -76, 34 }, { -30, -74 }, { 40, 72 } };
                for (int q = 0; q < (g >= 5 ? 6 : 3); ++q) {
                    const int ph = (after + q * 370) % 1500;
                    if (ph >= 600) continue;
                    const float a = ph < 300 ? (float)ph / 300.0f : (float)(600 - ph) / 300.0f, r = 2.0f + 6.0f * a;
                    const uint8_t al = (uint8_t)(255.0f * a);
                    acr_hud_line(cx + k_gl[q][0] - r, cy + k_gl[q][1], cx + k_gl[q][0] + r + 1, cy + k_gl[q][1], 255, 244, 190, al);
                    acr_hud_line(cx + k_gl[q][0], cy + k_gl[q][1] - r, cx + k_gl[q][0], cy + k_gl[q][1] + r + 1, 255, 244, 190, al);
                }
            }
        }
        acr_hud_text_size(cx - sz * 0.5f, cy - sz * 0.5f, L, sz, c[0], c[1], c[2], 255);
        const float sf = flair_ease((float)t / 500.0f);   /* the score counts up */
        SDL_snprintf(line, sizeof line, "SCORE %d", success ? (int)((float)M.gr.score * sf + 0.5f) : 0);
        acr_hud_text(lx + 10, ly + 136, line, WHITE);
        if (success && M.gr_new_best && M.gr_ms >= 2400 && (g_no_flair || (M.gr_ms / 300) % 4 != 3))   /* blinks */
            acr_hud_text(lx + 10, ly + 154, "NEW BEST!", 255, 214, 90);
    }
}

/* A stand-in for the disc's ending screen (0x800ABE38: two pictures fade in
 * at frames 10 and 300 and it lasts 600 frames; which pictures is not read
 * yet), then the end (0x800571D0). */
static void draw_ending(float hud_w, int elapsed_ms) {
    M.ending_ms += elapsed_ms;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 255, 1);
    const int a1 = SDL_min(255, M.ending_ms * 255 / 1500), a2 = SDL_clamp((M.ending_ms - 5000) * 255 / 1500, 0, 255);
    const char *t1 = "MASTER OF ARENA", *t2 = "EVERY MISSION CAN NOW BE PLAYED AGAIN.";
    acr_hud_text_size(hud_w * 0.5f - 16.0f * (float)SDL_strlen(t1) * 0.5f, 180, t1, 16, 255, 236, 120, (uint8_t)a1);
    if (a2 > 0) acr_hud_text_size(hud_w * 0.5f - 11.0f * (float)SDL_strlen(t2) * 0.5f, 250, t2, 11, 220, 220, 220, (uint8_t)a2);
    if (M.ending_ms >= ENDING_MS) ending_done();
}

void missions_draw(float hud_w, int elapsed_ms) {
    if (M.screen == MS_ENDING) { draw_ending(hud_w, elapsed_ms); if (M.ending_ms >= ENDING_MIN_MS) hints("A: CONTINUE"); return; }
    switch (M.screen) {
    case MS_FOLDERS: draw_folders(hud_w); partner_pin_draw(hud_w, M.pin, M.pin_on); break;
    case MS_LIST: draw_list(hud_w); partner_pin_draw(hud_w, M.pin, M.pin_on); break;
    case MS_CODE: case MS_GET: code_poll(); hub_poll(); draw_code(hud_w); break;
    case MS_HUB: draw_hub(hud_w); break;
    case MS_RATE: draw_rate(hud_w); break;
    case MS_STAND: draw_standings(hud_w); break;
    case MS_CHAL: header(hud_w, "CHALLENGES"); challenges_draw(hud_w); hints("UP/DOWN: CHOOSE   A: FLY IT   X: REFRESH   B: BACK"); break;
    case MS_BRIEF: case MS_ASK: draw_brief(hud_w); break;
    case MS_HIRE: wingmen_draw(hud_w, elapsed_ms); return;
    case MS_REPORT: draw_report(hud_w, elapsed_ms); break;
    case MS_STORY_END: draw_story_end(hud_w, elapsed_ms); break;
    case MS_GRADE: draw_grade(hud_w, elapsed_ms); break;
    }
    if (M.screen == MS_GRADE) hints(M.gr_ms < GRADE_SHOW_MS ? "A: SHOW ALL" : "A: INCOME AND EXPENSE REPORT");
    if (M.screen == MS_REPORT && M.report_ms >= 46 * 1000 / 30)
        hints(M.rep.success ? "MISSION ACCOMPLISHED   A: CONTINUE" : "MISSION FAILED   A: CONTINUE");
    message(hud_w, elapsed_ms);
}

/* RAVEN NEWS's missions (missions.h): our own folder, offered now or not. */
int missions_news_list(struct raven_news_mission *out, int max) {
    int rows[ACR_GEN1_MISSIONS_MAX], n = 0;
    for (int i = 0; i < M.list.count; ++i) {
        const acr_gen1_mission_info *m = &M.list.m[i];
        if (folder_of(m) == MF_ACR && !m->user && m->playable && listed(m)) rows[n++] = i;
    }
    int offered[ACR_GEN1_MISSIONS_MAX];
    SDL_memcpy(offered, rows, sizeof(int) * (size_t)n);
    const int no = progress_rows(MF_ACR, offered, n);
    int k = 0;
    for (int j = 0; j < n && k < max; ++j) {
        const acr_gen1_mission_info *m = &M.list.m[rows[j]];
        raven_news_mission *o = &out[k++];
        SDL_zerop(o);
        SDL_strlcpy(o->id, m->id, sizeof o->id);
        SDL_strlcpy(o->name, m->name, sizeof o->name);
        o->time_ms = m->time_ms;
        o->reward = m->reward;
        for (int q = 0; q < no; ++q) if (offered[q] == rows[j]) o->open = !locked(m);
    }
    return k;
}
