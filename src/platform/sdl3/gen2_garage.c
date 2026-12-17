/* [Gen2] GARAGE > GEN 2 GARAGE: see gen2_garage.h. */
#include "gen2_garage.h"

#include <SDL3/SDL.h>

#include "acr_render.h"
#include "acr_gen2_garage.h"
#include "acr_models_ac2.h"
#include "gen2_ac.h"
#include "emblem.h"
#include "pref_path.h"
#include "ui_style.h"

static acr_gen2_shop g_shop;
/* [Gen2] B4: one Gen 2 garage per split screen player (gen2_garage_use_player):
 * g_g, g_loaded and g_have_save are the player's now */
static acr_gen2_garage g_gs[2];
static int g_loadeds[2];        /* read (or made new) from the save */
static int g_have_saves[2];     /* the player has a Gen 2 garage (the save file exists) */
static int g_player;
#define g_g (g_gs[g_player])
#define g_loaded (g_loadeds[g_player])
#define g_have_save (g_have_saves[g_player])
static char g_import[1024];
/* the 3D preview (gen2_garage_draw_ac) */
static SDL_Thread *g_pv_thread;
static SDL_AtomicInt g_pv_done;
static int g_pv_ok, g_pv_flip;
static acr_gen2_garage_ac g_pv_job;
static char g_pv_job_dir[1200], g_pv_job_key[256];
static char g_pv_want[256], g_pv_shown_key[256], g_pv_shown_dir[1200], g_pv_failed[256];
static Uint64 g_pv_want_ms;

void gen2_garage_init(const char *import_dir) {
    SDL_strlcpy(g_import, import_dir ? import_dir : "", sizeof g_import);
    g_shop.count = 0;   /* read again (a re-import) */
    g_loadeds[0] = g_loadeds[1] = 0;
    g_pv_shown_key[0] = g_pv_failed[0] = 0;   /* the preview is built again from the new import */
}

void gen2_garage_use_player(int player) { g_player = player == 1; }
int gen2_garage_player(void) { return g_player; }

static int shop_load(void) {
    if (g_shop.count) return 1;
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/gen2/ac2/shop.toml", g_import);
    char *t = SDL_LoadFile(path, NULL);
    int n = t ? acr_gen2_shop_parse(t, &g_shop) : 0;
    SDL_free(t);
    if (n > 0) {   /* [Gen2] Another Age's new parts, when its disc was imported too */
        SDL_snprintf(path, sizeof path, "%s/gen2/ac2/shop-aa.toml", g_import);
        t = SDL_LoadFile(path, NULL);
        if (t) n = acr_gen2_shop_parse_more(t, &g_shop);
        SDL_free(t);
    }
    return n > 0;
}

int gen2_garage_part_maker(int f) {
    if (f <= 0 || f > 65535 || !shop_load()) return -1;
    const acr_gen2_shop_part *p = acr_gen2_shop_find(&g_shop, (uint16_t)f);
    return p ? p->maker : -1;
}

const acr_gen2_shop_part *gen2_garage_part(int f) {
    if (f <= 0 || f > 65535 || !shop_load()) return NULL;
    return acr_gen2_shop_find(&g_shop, (uint16_t)f);
}

static void save_file(char *out, size_t size) {
    char *d = acr_save_path();
    SDL_snprintf(out, size, "%sgen2-garage%s.toml", d ? d : "", g_player ? "-p2" : "");   /* [Gen2] B4: player 2's own */
    SDL_free(d);
}

static void garage_load(void) {
    if (g_loaded) return;
    char path[1200];
    save_file(path, sizeof path);
    char *t = SDL_LoadFile(path, NULL);
    g_have_save = acr_gen2_garage_parse(t, &g_g);   /* none: a new garage (acr_gen2_garage_new) */
    SDL_free(t);
    g_loaded = 1;
}

static void garage_save(void) {
    char path[1200];
    save_file(path, sizeof path);
    static char text[32768];
    const int n = acr_gen2_garage_write(&g_g, text, sizeof text);
    if (n <= 0 || !SDL_SaveFile(path, text, (size_t)n)) SDL_Log("gen 2 garage: cannot save %s", path);
    else g_have_save = 1;
}

/* ---- the built AC ---- */

/* acr_ac2_assemble keeps its work in static buffers: one build at a time
 * (the preview's thread and the sortie AC's). */
static SDL_Mutex *g_build_lock;


static void ac_key(const acr_gen2_garage_ac *ac, char *out, size_t size) {
    size_t n = 0;
    out[0] = 0;
    for (int i = 0; i < ACR_GEN2_SLOTS && n < size; ++i)
        n += (size_t)SDL_snprintf(out + n, size - n, "%u,", (unsigned)ac->slot[i]);
    /* [Gen2] the build's version: 2 = back units on their own sides (2026-12-17), so an AC
     * built before that is built again */
    if (n < size) SDL_snprintf(out + n, size - n, "%u;%s;%d;b2\n", (unsigned)ac->options, ac->name, ACR_GEN2_REC_WORDS);
}

/* [Gen2] The AC's emblem pick beside it (emblem.txt, an emblem.h id; empty
 * for none), which gen2_ac_load_dir puts on the left shoulder. Written only
 * when it changed. */
static void emblem_file(const char *dir) {
    char path[1300];
    SDL_snprintf(path, sizeof path, "%s/emblem.txt", dir);
    char *old = SDL_LoadFile(path, NULL);
    const int same = old ? !SDL_strcmp(old, g_g.ac.emblem) : !g_g.ac.emblem[0];
    SDL_free(old);
    if (same) return;
    SDL_CreateDirectory(dir);
    if (!SDL_SaveFile(path, g_g.ac.emblem, SDL_strlen(g_g.ac.emblem))) SDL_Log("gen 2 garage: cannot write %s", path);
}

/* The AC's folder (ac.glb, gait.toml, build.toml) from the disc import. */
static int assemble(const acr_gen2_garage_ac *a, const char *name, const char *dir) {
    acr_ac2_custom c = {
        name,
        a->slot[ACR_GEN2_SLOT_HEAD], a->slot[ACR_GEN2_SLOT_CORE], a->slot[ACR_GEN2_SLOT_ARMS], a->slot[ACR_GEN2_SLOT_LEGS],
        a->slot[ACR_GEN2_SLOT_BOOSTER], a->slot[ACR_GEN2_SLOT_FCS], a->slot[ACR_GEN2_SLOT_GENERATOR],
        a->slot[ACR_GEN2_SLOT_RADIATOR], a->slot[ACR_GEN2_SLOT_ARM_R], a->slot[ACR_GEN2_SLOT_ARM_L],
        a->slot[ACR_GEN2_SLOT_BACK_L], a->slot[ACR_GEN2_SLOT_BACK_R], a->slot[ACR_GEN2_SLOT_INSIDE],
        a->slot[ACR_GEN2_SLOT_EXTENSION], a->options,
    };
    char src[1200], err[300];
    SDL_snprintf(src, sizeof src, "%s/gen2/ac2/src", g_import);
    if (!g_build_lock) g_build_lock = SDL_CreateMutex();
    if (g_build_lock) SDL_LockMutex(g_build_lock);
    const int ok = acr_ac2_assemble(src, dir, &c, err, sizeof err);
    if (g_build_lock) SDL_UnlockMutex(g_build_lock);
    if (!ok) SDL_Log("gen 2 garage: the AC couldn't be built (%s); re-import the Armored Core 2 disc", err);
    return ok;
}

const char *gen2_garage_active_dir(void) {
    static char dirs[2][1200];
    char *const dir = dirs[g_player];
    if (!g_import[0] || !shop_load()) return NULL;
    garage_load();
    if (!g_have_save) return NULL;   /* never opened: GEN 2 TEST flies its own pick */
    char *pref = acr_pref_path();
    SDL_snprintf(dir, sizeof dirs[0], "%sgen2/garage-ac%s", pref ? pref : "", g_player ? "-p2" : "");
    SDL_free(pref);
    char path[1300], key[256];
    SDL_snprintf(path, sizeof path, "%s/garage-key.txt", dir);
    char *old = SDL_LoadFile(path, NULL);
    ac_key(&g_g.ac, key, sizeof key);
    const int same = old && !SDL_strcmp(old, key);
    SDL_free(old);
    SDL_snprintf(path, sizeof path, "%s/ac.glb", dir);
    const int have = SDL_GetPathInfo(path, NULL);
    emblem_file(dir);
    if (same && have) return dir;
    /* build it again, if the AC passes AC2's check; else the last one built */
    if (acr_gen2_fit_check(&g_shop, &g_g.ac) != ACR_GEN2_FIT_OK) return have ? dir : NULL;
    if (!assemble(&g_g.ac, g_g.ac.name[0] ? g_g.ac.name : "GEN 2 AC", dir)) return NULL;
    SDL_snprintf(path, sizeof path, "%s/garage-key.txt", dir);
    SDL_SaveFile(path, key, SDL_strlen(key));
    return dir;
}

const char *gen2_garage_active_dir_of(int player) {
    const int was = g_player;
    g_player = player == 1;
    const char *d = gen2_garage_active_dir();
    g_player = was;
    return d;
}

int gen2_garage_versus(int player) {
    const int was = g_player;
    g_player = player == 1;
    int on = 0;
    if (g_import[0] && shop_load()) {
        garage_load();
        on = g_have_save && !g_g.versus_gen1;
    }
    g_player = was;
    return on;
}

/* ---- the AC2 ARENA (B3) ---- */

const char *gen2_garage_ac_name(void) {
    if (!g_import[0] || !shop_load()) return NULL;
    garage_load();
    if (!g_have_save) return NULL;
    return g_g.ac.name[0] ? g_g.ac.name : "GEN 2 AC";
}

const char *gen2_garage_sortie_check(void) {
    if (!g_import[0] || !shop_load()) return NULL;
    garage_load();
    if (!g_have_save) return NULL;
    const int fit = acr_gen2_fit_check(&g_shop, &g_g.ac);
    return fit == ACR_GEN2_FIT_OK ? NULL : acr_gen2_fit_message(fit);
}

long gen2_garage_credits(void) {
    if (!g_import[0]) return 0;
    garage_load();
    return g_have_save ? (long)g_g.credits : 0;
}

long gen2_garage_pay(long credits) {
    if (!g_import[0] || credits <= 0) return 0;
    garage_load();   /* none yet: a new garage (acr_gen2_garage_new), saved below */
    const int32_t added = acr_gen2_garage_earn(&g_g, credits);
    garage_save();
    SDL_Log("gen 2 garage: %ld credits paid in, %ld now", (long)added, (long)g_g.credits);
    return added;
}

/* ---- [Gen2] B5: online versus ---- */

/* garage-key.txt (ac_key) back into an AC: the parts the folder was built with. */
static int key_parse(const char *t, acr_gen2_garage_ac *ac) {
    SDL_zerop(ac);
    if (!t) return 0;
    const char *p = t;
    for (int i = 0; i < ACR_GEN2_SLOTS; ++i) {
        char *end = NULL;
        const unsigned long v = SDL_strtoul(p, &end, 10);
        if (end == p || *end != ',') return 0;
        ac->slot[i] = (uint16_t)v;
        p = end + 1;
    }
    char *end = NULL;
    ac->options = (uint16_t)SDL_strtoul(p, &end, 10);
    if (end == p || *end != ';') return 0;
    p = end + 1;
    size_t n = 0;
    while (p[n] && p[n] != ';' && n + 1 < sizeof ac->name) { ac->name[n] = p[n]; ++n; }
    ac->name[n] = 0;
    return 1;
}

int gen2_garage_net_mine(int player, acr_gen2_garage_ac *out) {
    const char *dir = gen2_garage_versus(player) ? gen2_garage_active_dir_of(player) : NULL;
    if (!dir) return 0;
    char path[1300];
    SDL_snprintf(path, sizeof path, "%s/garage-key.txt", dir);
    char *t = SDL_LoadFile(path, NULL);
    const int ok = key_parse(t, out);
    SDL_free(t);
    return ok;
}

const char *gen2_garage_net_build(int who, const acr_gen2_garage_ac *ac) {
    static char dirs[3][1200];
    if (!g_import[0] || who < 0 || who > 2) return NULL;
    char *const dir = dirs[who];
    char *pref = acr_pref_path();
    SDL_snprintf(dir, sizeof dirs[0], "%sgen2/net-ac-%d", pref ? pref : "", who);
    SDL_free(pref);
    char path[1300], key[256];
    acr_gen2_garage_ac named = *ac;
    SDL_strlcpy(named.name, "GEN 2 AC", sizeof named.name);   /* the same name on both PCs: the check covers the parts */
    ac_key(&named, key, sizeof key);
    SDL_snprintf(path, sizeof path, "%s/garage-key.txt", dir);
    char *old = SDL_LoadFile(path, NULL);
    const int same = old && !SDL_strcmp(old, key);
    SDL_free(old);
    SDL_snprintf(path, sizeof path, "%s/ac.glb", dir);
    if (same && SDL_GetPathInfo(path, NULL)) return dir;
    if (!assemble(&named, named.name, dir)) return NULL;
    SDL_snprintf(path, sizeof path, "%s/garage-key.txt", dir);
    SDL_SaveFile(path, key, SDL_strlen(key));
    return dir;
}

uint32_t gen2_garage_ac_check(const char *dir) {
    static const char *const files[] = { "build.toml", "gait.toml" };
    uint32_t h = 2166136261u;
    if (!dir) return 0;
    for (int f = 0; f < 2; ++f) {
        char path[1300];
        size_t n = 0;
        SDL_snprintf(path, sizeof path, "%s/%s", dir, files[f]);
        unsigned char *t = SDL_LoadFile(path, &n);
        if (!t) { h ^= 0xFFu; h *= 16777619u; continue; }
        for (size_t i = 0; i < n; ++i) {
            if (t[i] == '\r') continue;   /* line endings ignored, as the Gen 1 data check */
            h ^= t[i];
            h *= 16777619u;
        }
        SDL_free(t);
    }
    return h ? h : 1u;
}

/* ---- the screen ---- */

enum { PG_ASSEMBLY, PG_OPTIONS, PG_SHOP, PG_EMBLEM, PG_DATA, PAGES };
static const char *const k_page[PAGES] = { "ASSEMBLY", "OPTIONAL PARTS", "SHOP", "EMBLEM", "AC DATA" };
static const char *const k_tab[PAGES] = { "ASSEMBLY", "OPTIONS", "SHOP", "EMBLEM", "AC DATA" };   /* the page tabs (narrower) */
#define LIST_ROWS 14
#define SHOP_CATS (ACR_GEN2_CATS)   /* every category, optional parts last */
enum { DATA_SLOTS = ACR_GEN2_STORED, DATA_ALL = DATA_SLOTS, DATA_VERSUS, DATA_NEW, DATA_ROWS };

static void say(gen2_garage_ui *ui, const char *m, int bad) {
    SDL_strlcpy(ui->message, m ? m : "", sizeof ui->message);
    ui->message_bad = bad;
}

int gen2_garage_open(gen2_garage_ui *ui, char *why, int why_size) {
    SDL_memset(ui, 0, sizeof *ui);
    if (!g_import[0] || !shop_load()) {
        SDL_strlcpy(why, "NO AC2 SHOP IN THIS IMPORT: RE-IMPORT THE ARMORED CORE 2 DISC (SYSTEM > RE-IMPORT DISC).",
                    (size_t)why_size);
        return 0;
    }
    garage_load();
    if (!g_have_save) garage_save();   /* the Gen 2 garage starts now */
    const int fit = acr_gen2_fit_check(&g_shop, &g_g.ac);
    say(ui, fit ? acr_gen2_fit_message(fit) : "", fit != 0);
    return 1;
}

/* The parts of a category, in shop order. */
static int cat_parts(int cat, const acr_gen2_shop_part **out, int max) {
    int n = 0;
    for (int i = 0; i < g_shop.count && n < max; ++i) if (g_shop.part[i].cat == cat) out[n++] = &g_shop.part[i];
    return n;
}

/* The ASSEMBLY list: "NONE" first where the slot may be empty, then what
 * the player may fit there (everything with the test switch on). */
static int slot_list(int slot, uint16_t *out, int max) {
    int n = 0;
    const int need = slot == ACR_GEN2_SLOT_HEAD || slot == ACR_GEN2_SLOT_CORE || slot == ACR_GEN2_SLOT_ARMS ||
                     slot == ACR_GEN2_SLOT_LEGS;
    if (!need && n < max) out[n++] = 0;
    const acr_gen2_shop_part *p[ACR_GEN2_SHOP_MAX];
    const int k = cat_parts(acr_gen2_slot_cat(slot), p, ACR_GEN2_SHOP_MAX);
    for (int i = 0; i < k && n < max; ++i)
        if (acr_gen2_can_fit(&g_g, slot, p[i]->f)) out[n++] = p[i]->f;
    return n;
}

static void scroll_to(int cur, int *top, int rows) {
    if (cur < *top) *top = cur;
    if (cur >= *top + rows) *top = cur - rows + 1;
    if (*top < 0) *top = 0;
}

static void changed(gen2_garage_ui *ui, const char *m) {
    garage_save();
    const int fit = acr_gen2_fit_check(&g_shop, &g_g.ac);
    if (m && *m) say(ui, m, 0);
    else say(ui, fit ? acr_gen2_fit_message(fit) : "", fit != 0);
}

static int input_assembly(gen2_garage_ui *ui, garage_action a) {
    if (!ui->list_open) {
        if (a == GA_UP) ui->slot = (ui->slot + ACR_GEN2_SLOTS - 1) % ACR_GEN2_SLOTS;
        if (a == GA_DOWN) ui->slot = (ui->slot + 1) % ACR_GEN2_SLOTS;
        if (a == GA_OK) {
            uint16_t l[ACR_GEN2_SHOP_MAX + 1];
            const int n = slot_list(ui->slot, l, ACR_GEN2_SHOP_MAX + 1);
            if (!n) { say(ui, "YOU HAVE NO PARTS FOR THIS SLOT.", 1); return GEN2G_STAY; }
            ui->list_open = 1;
            ui->list = 0;
            for (int i = 0; i < n; ++i) if (l[i] == g_g.ac.slot[ui->slot]) ui->list = i;
            ui->list_top = 0;
            scroll_to(ui->list, &ui->list_top, LIST_ROWS);
        }
        if (a == GA_CANCEL) return GEN2G_LEAVE;
        return GEN2G_STAY;
    }
    uint16_t l[ACR_GEN2_SHOP_MAX + 1];
    const int n = slot_list(ui->slot, l, ACR_GEN2_SHOP_MAX + 1);
    if (a == GA_CANCEL || !n) { ui->list_open = 0; return GEN2G_STAY; }
    if (a == GA_UP) ui->list = (ui->list + n - 1) % n;
    if (a == GA_DOWN) ui->list = (ui->list + 1) % n;
    if (a == GA_LEFT) ui->list = ui->list >= LIST_ROWS ? ui->list - LIST_ROWS : 0;
    if (a == GA_RIGHT) ui->list = ui->list + LIST_ROWS < n ? ui->list + LIST_ROWS : n - 1;
    scroll_to(ui->list, &ui->list_top, LIST_ROWS);
    if (a == GA_OK) {
        const uint16_t f = l[ui->list < n ? ui->list : n - 1];
        if (f && f == g_g.ac.slot[ui->slot]) { say(ui, "THIS PART IS ALREADY EQUIPPED.", 0); return GEN2G_STAY; }
        int rm = 0;
        const int r = acr_gen2_equip(&g_shop, &g_g.ac, ui->slot, f, &rm);
        if (r != ACR_GEN2_EQ_OK) { say(ui, acr_gen2_equip_message(r, 0), 1); return GEN2G_STAY; }
        ui->list_open = 0;
        changed(ui, acr_gen2_equip_message(r, rm));
    }
    return GEN2G_STAY;
}

static int input_options(gen2_garage_ui *ui, garage_action a) {
    if (a == GA_UP) ui->opt = (ui->opt + ACR_GEN2_OPTIONS - 1) % ACR_GEN2_OPTIONS;
    if (a == GA_DOWN) ui->opt = (ui->opt + 1) % ACR_GEN2_OPTIONS;
    if (a == GA_CANCEL) return GEN2G_LEAVE;
    if (a == GA_OK) {
        const uint16_t f = (uint16_t)(ACR_GEN2_OPTION_F + ui->opt);
        const int on = g_g.ac.options >> ui->opt & 1;
        if (!acr_gen2_shop_find(&g_shop, f)) return GEN2G_STAY;
        if (!on && !acr_gen2_can_fit(&g_g, -1, f)) { say(ui, "YOU DON'T HAVE THIS PART: BUY IT IN THE SHOP.", 1); return GEN2G_STAY; }
        if (!acr_gen2_option_toggle(&g_shop, &g_g.ac, ui->opt)) { say(ui, "NOT ENOUGH OPEN SLOTS.", 1); return GEN2G_STAY; }
        changed(ui, NULL);
    }
    return GEN2G_STAY;
}

static int input_shop(gen2_garage_ui *ui, garage_action a) {
    const acr_gen2_shop_part *p[ACR_GEN2_SHOP_MAX];
    if (a == GA_CANCEL) return GEN2G_LEAVE;
    if (a == GA_LEFT || a == GA_RIGHT) {
        ui->shop_cat = (ui->shop_cat + (a == GA_LEFT ? SHOP_CATS - 1 : 1)) % SHOP_CATS;
        ui->shop = ui->shop_top = 0;
        return GEN2G_STAY;
    }
    const int n = cat_parts(ui->shop_cat, p, ACR_GEN2_SHOP_MAX);
    if (!n) return GEN2G_STAY;
    if (a == GA_UP) ui->shop = (ui->shop + n - 1) % n;
    if (a == GA_DOWN) ui->shop = (ui->shop + 1) % n;
    scroll_to(ui->shop, &ui->shop_top, LIST_ROWS);
    if (g_g.all_parts && (a == GA_OK || a == GA_EXTRA)) {
        say(ui, "TEST MODE: EVERY PART IS FREE TO FIT. TURN IT OFF IN AC DATA.", 0);
        return GEN2G_STAY;
    }
    if (a == GA_OK) {
        const int r = acr_gen2_buy(&g_shop, &g_g, p[ui->shop]->f);
        if (r == ACR_GEN2_SHOP_NO_CREDITS) say(ui, "NOT ENOUGH CREDITS.", 1);
        else if (r == ACR_GEN2_SHOP_OK) { char m[96]; SDL_snprintf(m, sizeof m, "BOUGHT %s.", p[ui->shop]->name); changed(ui, m); }
    }
    if (a == GA_EXTRA) {
        const int r = acr_gen2_sell(&g_shop, &g_g, p[ui->shop]->f);
        if (r == ACR_GEN2_SHOP_NONE_SPARE)
            say(ui, acr_gen2_owned(&g_g, p[ui->shop]->f) ? "UNEQUIP THE PART TO SELL IT." : "NO PARTS TO SELL.", 1);
        else if (r == ACR_GEN2_SHOP_OK) { char m[96]; SDL_snprintf(m, sizeof m, "SOLD %s.", p[ui->shop]->name); changed(ui, m); }
    }
    return GEN2G_STAY;
}

static int input_data(gen2_garage_ui *ui, garage_action a) {
    if (a == GA_UP) { ui->data = (ui->data + DATA_ROWS - 1) % DATA_ROWS; ui->confirm = 0; }
    if (a == GA_DOWN) { ui->data = (ui->data + 1) % DATA_ROWS; ui->confirm = 0; }
    if (a == GA_CANCEL) return GEN2G_LEAVE;
    if (ui->data < DATA_SLOTS) {
        const int k = ui->data;
        if (a == GA_EXTRA) {   /* store */
            g_g.stored[k] = g_g.ac;
            g_g.stored_used[k] = 1;
            char m[96];
            SDL_snprintf(m, sizeof m, "THE AC IS STORED IN %d.", k + 1);
            changed(ui, m);
        }
        if (a == GA_OK) {      /* load: every part must be owned, unless the test switch is on */
            if (!g_g.stored_used[k]) { say(ui, "NOTHING STORED THERE.", 1); return GEN2G_STAY; }
            const acr_gen2_garage_ac want = g_g.stored[k];
            if (!g_g.all_parts) {
                acr_gen2_garage_ac keep = g_g.ac;
                SDL_memset(g_g.ac.slot, 0, sizeof g_g.ac.slot);
                g_g.ac.options = 0;
                int ok = 1;
                for (int i = 0; i < ACR_GEN2_SLOTS && ok; ++i) {
                    if (want.slot[i] && !acr_gen2_can_fit(&g_g, -2, want.slot[i])) ok = 0;
                    g_g.ac.slot[i] = want.slot[i];
                }
                for (int o = 0; o < ACR_GEN2_OPTIONS && ok; ++o)
                    if (want.options >> o & 1) {
                        if (!acr_gen2_can_fit(&g_g, -2, (uint16_t)(ACR_GEN2_OPTION_F + o))) ok = 0;
                        g_g.ac.options |= (uint16_t)(1u << o);
                    }
                if (!ok) { g_g.ac = keep; say(ui, "YOU DON'T HAVE EVERY PART OF THAT AC.", 1); return GEN2G_STAY; }
            }
            g_g.ac = want;
            char m[96];
            SDL_snprintf(m, sizeof m, "AC %d LOADED.", k + 1);
            changed(ui, m);
        }
        return GEN2G_STAY;
    }
    if (ui->data == DATA_ALL && a == GA_OK) {
        g_g.all_parts = !g_g.all_parts;
        changed(ui, g_g.all_parts ? "TEST MODE ON: EVERY PART IS FREE TO FIT." : "TEST MODE OFF: YOUR OWN PARTS AND CREDITS.");
    }
    if (ui->data == DATA_VERSUS && (a == GA_OK || a == GA_LEFT || a == GA_RIGHT)) {   /* [Gen2] B4 */
        g_g.versus_gen1 = !g_g.versus_gen1;
        changed(ui, g_g.versus_gen1 ? "SPLIT SCREEN VERSUS: YOUR GEN 1 GARAGE AC." : "SPLIT SCREEN VERSUS: THIS GEN 2 AC.");
    }
    if (ui->data == DATA_NEW && a == GA_OK) {
        if (!ui->confirm) { ui->confirm = 1; say(ui, "PRESS A AGAIN: THE GEN 2 GARAGE STARTS OVER.", 1); return GEN2G_STAY; }
        ui->confirm = 0;
        acr_gen2_garage_new(&g_g);
        changed(ui, "A NEW GEN 2 GARAGE.");
    }
    return GEN2G_STAY;
}

/* ---- EMBLEM (2026-12-17): AC2's 40 preset emblems (F 3800, acr-import's
 * gen2/ac2/emblems), then the player's own pictures (imported in the Gen 1
 * garage's EMBLEM > YOURS, shared by both). Cell 0 is NONE. AC2 draws the
 * emblem on a square on top of the left shoulder of every arms part. */
#define EM_COLS 5
#define EM_ROWS 5
#define EM_MAX (1 + EMBLEM_AC2 + 200)
static char g_em_ids[EM_MAX][EMBLEM_ID_MAX];

static int emblem_cells(void) {
    int n = 0;
    g_em_ids[n++][0] = 0;
    const int ac2 = emblem_ac2_count();
    for (int i = 0; i < ac2; ++i) SDL_snprintf(g_em_ids[n++], EMBLEM_ID_MAX, "g:%d", i);
    n += emblem_user_list(&g_em_ids[n], EM_MAX - n);
    return n;
}

static int input_emblem(gen2_garage_ui *ui, garage_action a) {
    const int n = emblem_cells();
    switch (a) {
    case GA_CANCEL: return GEN2G_LEAVE;
    case GA_LEFT: if (ui->em_cur > 0) --ui->em_cur; break;
    case GA_RIGHT: if (ui->em_cur + 1 < n) ++ui->em_cur; break;
    case GA_UP: if (ui->em_cur >= EM_COLS) ui->em_cur -= EM_COLS; break;
    case GA_DOWN: ui->em_cur = ui->em_cur + EM_COLS < n ? ui->em_cur + EM_COLS : n - 1; break;
    case GA_OK: {
        const char *id = g_em_ids[ui->em_cur < n ? ui->em_cur : 0];
        SDL_strlcpy(g_g.ac.emblem, id, sizeof g_g.ac.emblem);
        changed(ui, id[0] ? "EMBLEM SET." : "EMBLEM REMOVED.");
        return GEN2G_STAY;
    }
    default: return GEN2G_STAY;
    }
    if (ui->em_cur < 0) ui->em_cur = 0;
    const int row = ui->em_cur / EM_COLS;
    if (row < ui->em_top) ui->em_top = row;
    if (row >= ui->em_top + EM_ROWS) ui->em_top = row - EM_ROWS + 1;
    return GEN2G_STAY;
}

int gen2_garage_input(gen2_garage_ui *ui, garage_action a) {
    if (a == GA_NONE) return GEN2G_STAY;
    if ((a == GA_PREV_TAB || a == GA_NEXT_TAB) && !ui->list_open) {
        ui->page = (ui->page + (a == GA_PREV_TAB ? PAGES - 1 : 1)) % PAGES;
        ui->confirm = 0;
        if (ui->page == PG_EMBLEM) {   /* start on the worn emblem */
            const int n = emblem_cells();
            ui->em_cur = ui->em_top = 0;
            for (int i = 0; i < n; ++i) if (!SDL_strcmp(g_em_ids[i], g_g.ac.emblem)) ui->em_cur = i;
            ui->em_top = ui->em_cur / EM_COLS >= EM_ROWS ? ui->em_cur / EM_COLS - EM_ROWS + 1 : 0;
        }
        changed(ui, NULL);
        return GEN2G_STAY;
    }
    int r = GEN2G_STAY;
    switch (ui->page) {
    case PG_ASSEMBLY: r = input_assembly(ui, a); break;
    case PG_OPTIONS: r = input_options(ui, a); break;
    case PG_SHOP: r = input_shop(ui, a); break;
    case PG_EMBLEM: r = input_emblem(ui, a); break;
    default: r = input_data(ui, a); break;
    }
    if (r == GEN2G_LEAVE) {
        garage_save();
        gen2_garage_active_dir();   /* build the AC now, not at the next fight */
    }
    return r;
}

/* ---- the AC in 3D (beside the pages) ---- */

/* The AC the preview shows: the one built, or with the part in view tried
 * on (the ASSEMBLY list's, the SHOP's when it fits a slot), as AC2's garage
 * shows a part on the AC before it is bought or fitted. */
static void preview_ac(const gen2_garage_ui *ui, acr_gen2_garage_ac *out) {
    *out = g_g.ac;
    uint16_t f = 0;
    int slot = -1;
    if (ui->page == PG_ASSEMBLY && ui->list_open) {
        uint16_t l[ACR_GEN2_SHOP_MAX + 1];
        const int n = slot_list(ui->slot, l, ACR_GEN2_SHOP_MAX + 1);
        if (n && ui->list < n) { f = l[ui->list]; slot = ui->slot; }
        if (!f && slot >= 0) { int rm; acr_gen2_equip(&g_shop, out, slot, 0, &rm); return; }
    } else if (ui->page == PG_SHOP) {
        const acr_gen2_shop_part *p[ACR_GEN2_SHOP_MAX];
        const int n = cat_parts(ui->shop_cat, p, ACR_GEN2_SHOP_MAX);
        if (n && ui->shop < n) f = p[ui->shop]->f;
        for (int s = 0; s < ACR_GEN2_SLOTS && f; ++s)
            if (acr_gen2_slot_cat(s) == ui->shop_cat) {
                slot = s == ACR_GEN2_SLOT_BACK_L ? ACR_GEN2_SLOT_BACK_R : s;   /* a back unit: on the right */
                break;
            }
    }
    if (!f || slot < 0) return;
    acr_gen2_garage_ac t = *out;
    int rm;
    if (acr_gen2_equip(&g_shop, &t, slot, f, &rm) == ACR_GEN2_EQ_OK) *out = t;
}

/* Built on a thread of its own, into two folders in turn (one shown while
 * the other is built), a moment after the part in view stops changing. */

static int SDLCALL preview_build(void *unused) {
    (void)unused;
    g_pv_ok = assemble(&g_pv_job, g_pv_job.name[0] ? g_pv_job.name : "GEN 2 AC", g_pv_job_dir);
    SDL_SetAtomicInt(&g_pv_done, 1);
    return 0;
}

static void preview_finish(void) {
    if (g_pv_ok) {
        SDL_strlcpy(g_pv_shown_dir, g_pv_job_dir, sizeof g_pv_shown_dir);
        SDL_strlcpy(g_pv_shown_key, g_pv_job_key, sizeof g_pv_shown_key);
        g_pv_flip ^= 1;
    } else SDL_strlcpy(g_pv_failed, g_pv_job_key, sizeof g_pv_failed);
}

static void preview_poll(const gen2_garage_ui *ui) {
    if (g_pv_thread && SDL_GetAtomicInt(&g_pv_done)) {
        SDL_WaitThread(g_pv_thread, NULL);
        g_pv_thread = NULL;
        preview_finish();
    }
    {   /* the emblem picked (EMBLEM page) on the preview too */
        static char em_dir[1200], em[sizeof g_g.ac.emblem];
        if (g_pv_shown_dir[0] && (SDL_strcmp(em_dir, g_pv_shown_dir) || SDL_strcmp(em, g_g.ac.emblem))) {
            emblem_file(g_pv_shown_dir);
            SDL_strlcpy(em_dir, g_pv_shown_dir, sizeof em_dir);
            SDL_strlcpy(em, g_g.ac.emblem, sizeof em);
        }
    }
    acr_gen2_garage_ac a;
    char key[256];
    preview_ac(ui, &a);
    ac_key(&a, key, sizeof key);
    const Uint64 now = SDL_GetTicks();
    if (SDL_strcmp(key, g_pv_want)) { SDL_strlcpy(g_pv_want, key, sizeof g_pv_want); g_pv_want_ms = now; }
    if (g_pv_thread || !SDL_strcmp(key, g_pv_shown_key) || !SDL_strcmp(key, g_pv_failed)) return;
    if (g_pv_shown_key[0] && now - g_pv_want_ms < 180) return;   /* still scrolling */
    if (!g_build_lock) g_build_lock = SDL_CreateMutex();
    char *pref = acr_pref_path();
    SDL_snprintf(g_pv_job_dir, sizeof g_pv_job_dir, "%sgen2/garage-preview-%d", pref ? pref : "", g_pv_flip);
    SDL_free(pref);
    g_pv_job = a;
    SDL_strlcpy(g_pv_job_key, key, sizeof g_pv_job_key);
    SDL_SetAtomicInt(&g_pv_done, 0);
    g_pv_thread = SDL_CreateThread(preview_build, "gen2-preview", NULL);
    if (!g_pv_thread) { preview_build(NULL); preview_finish(); }   /* no thread: build it here */
}

/* Where the pages and the preview go: the pages to the left and the AC on
 * the right, when the screen is wide enough (16:9); else the pages in the
 * middle and no AC. */
#define PAGES_W 600.0f
static int preview_rect(float hud_w, float *lx, float *box) {
    const float room = hud_w - PAGES_W - 3 * 14.0f;
    if (room < 150.0f) { *lx = hud_w * 0.5f - PAGES_W * 0.5f; return 0; }
    *lx = 14.0f;
    box[0] = *lx + PAGES_W + 14.0f; box[1] = UI_TOP + 26; box[2] = hud_w - box[0] - 14.0f; box[3] = UI_BOTTOM - box[1] - 30;
    return 1;
}

void gen2_garage_draw_back(gen2_garage_ui *ui, float hud_w) {
    float lx, b[4];
    ui_back(hud_w);
    if (!preview_rect(hud_w, &lx, b)) return;
    ui_panel(b[0], b[1], b[2], b[3]);
    preview_poll(ui);
}

void gen2_garage_draw_ac(gen2_garage_ui *ui, int pw, int ph, float hud_w, const acr_lighting *light) {
    float lx, b[4];
    if (ph < 1 || !preview_rect(hud_w, &lx, b) || !g_pv_shown_dir[0]) return;
    (void)ui; (void)pw;
    gen2_ac *g = gen2_ac_load_dir(g_pv_shown_dir);
    float mn[3], mx[3];
    if (!g || !gen2_ac_bounds(g, mn, mx)) return;
    const float s = (float)ph / 480.0f;
    const int x = (int)(b[0] * s) + 2, y = (int)(b[1] * s) + 2, w = (int)(b[2] * s) - 4, h = (int)(b[3] * s) - 4;
    if (w < 8 || h < 8) return;
    /* the whole AC, ~86% of the box's height or its width, a little from above */
    const float tall = mx[1] - mn[1], wide = SDL_max(mx[0] - mn[0], mx[2] - mn[2]);
    const float fov = 30.0f * 3.14159265f / 180.0f, aspect = (float)w / (float)h;
    const float need = SDL_max(tall, wide * 1.1f / aspect) / 0.86f;
    const float dist = need * 0.5f / SDL_tanf(fov * 0.5f) + wide * 0.5f;
    float proj[16], viewm[16];
    const float eye[3] = { 0, mn[1] + tall * 0.5f + dist * 0.08f, -dist }, fwd[3] = { 0, -0.08f, 1 }, up[3] = { 0, 1, 0 };
    acr_mat_perspective(proj, fov, aspect, 20.0f, 60000.0f);
    acr_mat_look(viewm, eye, fwd, up);
    for (int i = 0; i < 4; ++i) viewm[4 * i] = -viewm[4 * i];
    acr_render_view3d(x, y, w, h, proj, viewm, NULL);
    const float yaw = (float)(SDL_GetTicks() % 20000) / 20000.0f * 6.2831853f;   /* a turn every 20 s */
    gen2_ac_draw(g, 0, 0, 0, 3.14159265f + yaw, 1.0f, 0, light);
}

/* ---- drawing ---- */

static void text(float x, float y, const char *t, float size, int bad, int good, int dim) {
    if (bad) acr_hud_text_size(x, y, t, size, UI_BAD, 255);
    else if (good) acr_hud_text_size(x, y, t, size, UI_GOOD, 255);
    else if (dim) acr_hud_text_size(x, y, t, size, UI_DIM, 255);
    else acr_hud_text_size(x, y, t, size, UI_WHITE, 255);
}

static void right_text(float rx, float y, const char *t, float size, int bad, int dim) {
    text(rx - (float)SDL_strlen(t) * size, y, t, size, bad, 0, dim);
}

static const char *part_name(uint16_t f) {
    const acr_gen2_shop_part *p = acr_gen2_shop_find(&g_shop, f);
    return p ? p->name : f ? "?" : "NONE";
}

/* The AC's totals, against what the part in view would make them. */
static void draw_totals(float x, float y, float w, const acr_gen2_garage_ac *ac, const acr_gen2_garage_ac *try_ac) {
    acr_gen2_totals t, u;
    acr_gen2_totals_of(&g_shop, ac, &t);
    if (try_ac) acr_gen2_totals_of(&g_shop, try_ac, &u); else u = t;
    struct { const char *label; int now, then, limit; } r[] = {
        { "LOAD (LEGS)", t.upper, u.upper, u.legs_max },
        { "ARMS (CORE)", t.arms_load, u.arms_load, u.core_max },
        { "ENERGY", t.drain, u.drain, u.output },
        { "OPT. SLOTS", t.slots_used, u.slots_used, u.slots },
    };
    char line[64];
    for (int i = 0; i < 4; ++i) {
        text(x, y, r[i].label, 10, 0, 0, 1);
        if (try_ac && r[i].now != r[i].then) SDL_snprintf(line, sizeof line, "%d>%d/%d", r[i].now, r[i].then, r[i].limit);
        else SDL_snprintf(line, sizeof line, "%d/%d", r[i].then, r[i].limit);
        right_text(x + w, y, line, 10, r[i].then > r[i].limit, 0);
        y += 16;
    }
    SDL_snprintf(line, sizeof line, "%d", u.weight);
    text(x, y, "TOTAL WEIGHT", 10, 0, 0, 1);
    right_text(x + w, y, line, 10, 0, 0);
    y += 16;
    SDL_snprintf(line, sizeof line, "%d", u.ap);
    text(x, y, "ARMOR POINTS", 10, 0, 0, 1);
    right_text(x + w, y, line, 10, 0, 0);
}

/* A part's main numbers, by category (gen2-archive.md "Parts record stat fields"). */
static void draw_specs(float x, float y, float w, const acr_gen2_shop_part *p) {
    char line[64];
    if (!p) { text(x, y, "NO PART", 12, 0, 0, 1); return; }
    text(x, y, p->name, 12, 0, 0, 0);
    y += 16;
    static const char *const maker[3] = { "ZIO MATRIX", "EMERAUDE", "BALENA" };
    SDL_snprintf(line, sizeof line, "%s  %s%s", p->type, p->maker < 3 ? maker[p->maker] : "", p->aa ? "  (AA)" : "");
    text(x, y, line, 9, 0, 0, 1);
    y += 16;
    struct { const char *k; long v; } s[8];
    int n = 0;
    s[n].k = "PRICE"; s[n++].v = (long)p->price;
    if (p->cat != ACR_GEN2_CAT_OPTION) { s[n].k = "WEIGHT"; s[n++].v = p->w[0]; s[n].k = "ENERGY DRAIN"; s[n++].v = p->w[1]; }
    switch (p->cat) {
    case ACR_GEN2_CAT_HEAD: case ACR_GEN2_CAT_CORE: case ACR_GEN2_CAT_ARMS: case ACR_GEN2_CAT_LEGS:
        s[n].k = "ARMOR POINTS"; s[n++].v = p->w[7];
        s[n].k = "DEF SHELL"; s[n++].v = p->w[8];
        s[n].k = "DEF ENERGY"; s[n++].v = p->w[9];
        if (p->cat == ACR_GEN2_CAT_CORE) { s[n].k = "MAXIMUM WEIGHT"; s[n++].v = p->w[11]; s[n].k = "OPTION SLOTS"; s[n++].v = acr_gen2_core_slots(p); }
        if (p->cat == ACR_GEN2_CAT_LEGS) { s[n].k = "MAXIMUM WEIGHT"; s[n++].v = p->w[12]; }
        if (p->cat == ACR_GEN2_CAT_HEAD) { s[n].k = "COOLING"; s[n++].v = p->w[10]; }
        break;
    case ACR_GEN2_CAT_BOOSTER: s[n].k = "BOOST POWER"; s[n++].v = p->w[7]; s[n].k = "CHARGE DRAIN"; s[n++].v = p->w[8]; break;
    case ACR_GEN2_CAT_FCS: s[n].k = "MAXIMUM LOCK"; s[n++].v = p->w[8] & 0xFF; s[n].k = "PRECISION"; s[n++].v = p->w[9]; break;
    case ACR_GEN2_CAT_GENERATOR:
        s[n].k = "ENERGY OUTPUT"; s[n++].v = p->w[7]; s[n].k = "MAXIMUM CHARGE"; s[n++].v = p->w[8];
        s[n].k = "RED ZONE"; s[n++].v = p->w[9];
        break;
    case ACR_GEN2_CAT_RADIATOR: s[n].k = "COOLING"; s[n++].v = p->w[7]; s[n].k = "FORCED COOLING"; s[n++].v = p->w[8]; break;
    case ACR_GEN2_CAT_OPTION: s[n].k = "SLOTS"; s[n++].v = acr_gen2_option_slots(p); break;
    default: break;
    }
    if (p->has_weapon && n + 2 <= 8) { s[n].k = "ATTACK POWER"; s[n++].v = p->weapon[0]; s[n].k = "NUMBER OF AMMO"; s[n++].v = p->weapon[1]; }
    for (int i = 0; i < n; ++i) {
        text(x, y, s[i].k, 10, 0, 0, 1);
        SDL_snprintf(line, sizeof line, "%ld", s[i].v);
        right_text(x + w, y, line, 10, 0, 0);
        y += 15;
    }
    if (p->cat == ACR_GEN2_CAT_LEGS && acr_gen2_legs_own_booster(p)) text(x, y, "OWN BOOSTER: NO BOOSTER PART", 9, 0, 0, 1);
    if (p->cat == ACR_GEN2_CAT_ARMS && acr_gen2_weapon_arms(p)) text(x, y, "WEAPON ARMS: NO ARM WEAPONS", 9, 0, 0, 1);
    if (p->cat == ACR_GEN2_CAT_BACK && acr_gen2_two_slot(p)) text(x, y, "TAKES BOTH SHOULDERS", 9, 0, 0, 1);
}

static void draw_status(float x, float y) {
    const int fit = acr_gen2_fit_check(&g_shop, &g_g.ac);
    if (fit) text(x, y, acr_gen2_fit_message(fit), 11, 1, 0, 0);
    else text(x, y, "READY TO SORTIE.", 11, 0, 1, 0);
}

void gen2_garage_draw(gen2_garage_ui *ui, float hud_w) {
    char line[96];
    float lx, box[4];
    const int pv = preview_rect(hud_w, &lx, box);
    const float w = PAGES_W, lw = 300, rx = lx + lw + 12, rw = w - lw - 12;
    /* (B3: the AC2 ARENA pays in while the test switch is on too: shown both ways) */
    if (g_g.all_parts) SDL_snprintf(line, sizeof line, "TEST: EVERY PART  %ld C", (long)g_g.credits);
    else SDL_snprintf(line, sizeof line, "%ld C", (long)g_g.credits);
    ui_header(hud_w, "GEN 2 GARAGE", k_page[ui->page], line);
    /* the page tabs */
    for (int p = 0; p < PAGES; ++p) {
        const float tx = lx + p * (w / PAGES);
        if (p == ui->page) ui_select(tx + 2, UI_TOP + 2, w / PAGES - 4, 18);
        if (p == ui->page) acr_hud_text_size(tx + 8, UI_TOP + 6, k_tab[p], 10, UI_HILITE, 255);
        else acr_hud_text_size(tx + 8, UI_TOP + 6, k_tab[p], 10, UI_DIM, 255);
    }
    const float top = UI_TOP + 26, h = UI_BOTTOM - top - 30;
    ui_panel(lx, top, lw, h);
    ui_panel(rx, top, rw, h);
    const char *hint = "L1/R1 PAGE   B BACK";

    if (ui->page == PG_ASSEMBLY && !ui->list_open) {
        for (int s = 0; s < ACR_GEN2_SLOTS; ++s) {
            const float y = top + 10 + s * 22.0f;
            const int sel = s == ui->slot;
            if (sel) ui_select(lx + 4, y - 5, lw - 8, 20);
            acr_hud_text_size(lx + 10, y, acr_gen2_slot_title(s), 9, UI_DIM, 255);
            const uint16_t f = g_g.ac.slot[s];
            if (sel) acr_hud_text_size(lx + 120, y, part_name(f), 10, UI_HILITE, 255);
            else text(lx + 120, y, part_name(f), 10, 0, 0, !f);
        }
        draw_specs(rx + 10, top + 10, rw - 20, acr_gen2_shop_find(&g_shop, g_g.ac.slot[ui->slot]));
        draw_totals(rx + 10, top + 190, rw - 20, &g_g.ac, NULL);
        draw_status(rx + 10, top + h - 22);
        hint = "A CHANGE PART   L1/R1 PAGE   B BACK";
    } else if (ui->page == PG_ASSEMBLY) {
        uint16_t l[ACR_GEN2_SHOP_MAX + 1];
        const int n = slot_list(ui->slot, l, ACR_GEN2_SHOP_MAX + 1);
        if (ui->list >= n) ui->list = n ? n - 1 : 0;
        acr_hud_text_size(lx + 10, top + 8, acr_gen2_slot_title(ui->slot), 10, UI_HILITE, 255);
        for (int r = 0; r < LIST_ROWS && ui->list_top + r < n; ++r) {
            const int i = ui->list_top + r;
            const float y = top + 28 + r * 20.0f;
            const int sel = i == ui->list;
            if (sel) ui_select(lx + 4, y - 5, lw - 8, 19);
            const int on = l[i] && l[i] == g_g.ac.slot[ui->slot];
            if (on) acr_hud_text_size(lx + 10, y, "E", 10, UI_GOOD, 255);
            if (sel) acr_hud_text_size(lx + 26, y, part_name(l[i]), 10, UI_HILITE, 255);
            else text(lx + 26, y, part_name(l[i]), 10, 0, 0, 0);
            if (l[i] && !g_g.all_parts) {
                SDL_snprintf(line, sizeof line, "x%d", acr_gen2_owned(&g_g, l[i]));
                right_text(lx + lw - 10, y, line, 9, 0, 1);
            }
        }
        SDL_snprintf(line, sizeof line, "%d / %d", n ? ui->list + 1 : 0, n);
        right_text(lx + lw - 10, top + 8, line, 9, 0, 1);
        const uint16_t f = n ? l[ui->list] : 0;
        acr_gen2_garage_ac t = g_g.ac;
        int rm;
        const int ok = acr_gen2_equip(&g_shop, &t, ui->slot, f, &rm) == ACR_GEN2_EQ_OK;
        draw_specs(rx + 10, top + 10, rw - 20, acr_gen2_shop_find(&g_shop, f));
        draw_totals(rx + 10, top + 190, rw - 20, &g_g.ac, ok ? &t : NULL);
        hint = "A FIT   LEFT/RIGHT PAGE DOWN/UP   B CLOSE";
    } else if (ui->page == PG_OPTIONS) {
        for (int k = 0; k < ACR_GEN2_OPTIONS; ++k) {
            const float y = top + 10 + k * 20.0f;
            const uint16_t f = (uint16_t)(ACR_GEN2_OPTION_F + k);
            const acr_gen2_shop_part *p = acr_gen2_shop_find(&g_shop, f);
            const int sel = k == ui->opt, on = g_g.ac.options >> k & 1;
            if (sel) ui_select(lx + 4, y - 5, lw - 8, 19);
            if (on) acr_hud_text_size(lx + 10, y, "E", 10, UI_GOOD, 255);
            const int have = acr_gen2_can_fit(&g_g, -1, f);
            if (sel) acr_hud_text_size(lx + 26, y, p ? p->name : "?", 10, UI_HILITE, 255);
            else text(lx + 26, y, p ? p->name : "?", 10, 0, 0, !have);
            SDL_snprintf(line, sizeof line, "%d", acr_gen2_option_slots(p));
            right_text(lx + lw - 10, y, line, 9, 0, 1);
        }
        draw_specs(rx + 10, top + 10, rw - 20, acr_gen2_shop_find(&g_shop, (uint16_t)(ACR_GEN2_OPTION_F + ui->opt)));
        draw_totals(rx + 10, top + 190, rw - 20, &g_g.ac, NULL);
        draw_status(rx + 10, top + h - 22);
        hint = "A ON / OFF   L1/R1 PAGE   B BACK";
    } else if (ui->page == PG_SHOP) {
        const acr_gen2_shop_part *p[ACR_GEN2_SHOP_MAX];
        const int n = cat_parts(ui->shop_cat, p, ACR_GEN2_SHOP_MAX);
        if (ui->shop >= n) ui->shop = n ? n - 1 : 0;
        SDL_snprintf(line, sizeof line, "< %s >", acr_gen2_cat_title(ui->shop_cat));
        acr_hud_text_size(lx + 10, top + 8, line, 10, UI_HILITE, 255);
        for (int r = 0; r < LIST_ROWS && ui->shop_top + r < n; ++r) {
            const int i = ui->shop_top + r;
            const float y = top + 28 + r * 20.0f;
            const int sel = i == ui->shop;
            if (sel) ui_select(lx + 4, y - 5, lw - 8, 19);
            if (sel) acr_hud_text_size(lx + 10, y, p[i]->name, 10, UI_HILITE, 255);
            else text(lx + 10, y, p[i]->name, 10, 0, 0, 0);
            const int own = acr_gen2_owned(&g_g, p[i]->f);
            if (own && !g_g.all_parts) { SDL_snprintf(line, sizeof line, "x%d", own); right_text(lx + lw - 10, y, line, 9, 0, 1); }
        }
        draw_specs(rx + 10, top + 10, rw - 20, n ? p[ui->shop] : NULL);
        SDL_snprintf(line, sizeof line, "%ld C", (long)g_g.credits);
        text(rx + 10, top + h - 40, "CREDITS", 10, 0, 0, 1);
        right_text(rx + rw - 10, top + h - 40, line, 10, g_g.credits < 0, 0);
        hint = "A BUY   X SELL   LEFT/RIGHT KIND   L1/R1 PAGE   B BACK";
    } else if (ui->page == PG_EMBLEM) {
        const int n = emblem_cells();
        if (ui->em_cur >= n) ui->em_cur = n - 1;
        const float cs = 50, gap = 6, gx = lx + (lw - (EM_COLS * cs + (EM_COLS - 1) * gap)) / 2, gy = top + 12;
        for (int i = ui->em_top * EM_COLS; i < n && i < (ui->em_top + EM_ROWS) * EM_COLS; ++i) {
            const float x = gx + (i % EM_COLS) * (cs + gap), y = gy + (i / EM_COLS - ui->em_top) * (cs + gap);
            acr_hud_rect(x, y, cs, cs, 18, 22, 26, 255, 1);
            if (!g_em_ids[i][0]) acr_hud_text_size(x + cs / 2 - 16, y + cs / 2 - 4, "NONE", 8, UI_DIM, 255);
            else {
                const uint32_t t = emblem_texture(g_em_ids[i]);
                if (t) acr_hud_sprite(t, EMBLEM_SIZE, EMBLEM_SIZE, 0, 0, EMBLEM_SIZE, EMBLEM_SIZE, x + 2, y + 2, cs - 4, cs - 4,
                                      255, 255, 255, 255, ACR_HUD_ALPHA);
            }
            if (!SDL_strcmp(g_em_ids[i], g_g.ac.emblem)) acr_hud_rect(x + 1, y + 1, cs - 2, cs - 2, 120, 200, 120, 255, 0);
            if (i == ui->em_cur) {
                acr_hud_rect(x - 1, y - 1, cs + 2, cs + 2, 255, 220, 120, 255, 0);
                acr_hud_rect(x - 2, y - 2, cs + 4, cs + 4, 255, 220, 120, 255, 0);
            }
        }
        if (ui->em_top > 0) acr_hud_text_size(lx + lw - 14, gy - 8, "^", 8, UI_DIM, 255);
        if ((ui->em_top + EM_ROWS) * EM_COLS < n) acr_hud_text_size(lx + lw - 14, gy + EM_ROWS * (cs + gap) - 2, "v", 8, UI_DIM, 255);
        if (n == 1) {
            text(lx + 12, gy + cs + 16, "NO AC2 EMBLEMS IN THIS IMPORT:", 9, 0, 0, 1);
            text(lx + 12, gy + cs + 32, "RE-IMPORT THE ARMORED CORE 2 DISC.", 9, 0, 0, 1);
        }
        /* the picked one, bigger */
        const char *id = g_em_ids[ui->em_cur];
        const float ps = 160, px = rx + (rw - ps) / 2, py = top + 12;
        acr_hud_rect(px, py, ps, ps, 18, 22, 26, 255, 1);
        if (id[0]) {
            const uint32_t t = emblem_texture(id);
            if (t) acr_hud_sprite(t, EMBLEM_SIZE, EMBLEM_SIZE, 0, 0, EMBLEM_SIZE, EMBLEM_SIZE, px, py, ps, ps, 255, 255, 255, 255,
                                  ACR_HUD_ALPHA);
        }
        acr_hud_rect(px, py, ps, ps, 90, 100, 110, 255, 0);
        if (!id[0]) SDL_strlcpy(line, "NO EMBLEM", sizeof line);
        else if (id[0] == 'g') SDL_snprintf(line, sizeof line, "AC2 EMBLEM %d", SDL_atoi(id + 2) + 1);
        else SDL_strlcpy(line, "YOUR PICTURE", sizeof line);
        text(rx + 10, py + ps + 12, line, 11, 0, 0, 0);
        if (!SDL_strcmp(id, g_g.ac.emblem)) text(rx + 10, py + ps + 30, "ON YOUR AC NOW (LEFT SHOULDER).", 9, 0, 1, 0);
        text(rx + 10, top + h - 56, "ADD YOUR OWN PICTURES IN THE", 8, 0, 0, 1);
        text(rx + 10, top + h - 44, "GEN 1 GARAGE: EMBLEM > YOURS.", 8, 0, 0, 1);
        draw_status(rx + 10, top + h - 22);
        hint = "D-PAD CHOOSE   A USE   L1/R1 PAGE   B BACK";
    } else {
        for (int r = 0; r < DATA_ROWS; ++r) {
            const float y = top + 14 + r * 26.0f;
            const int sel = r == ui->data;
            if (sel) ui_select(lx + 4, y - 7, lw - 8, 22);
            if (r < DATA_SLOTS) SDL_snprintf(line, sizeof line, "AC %d: %s", r + 1, g_g.stored_used[r] ? g_g.stored[r].name : "EMPTY");
            else if (r == DATA_ALL) SDL_snprintf(line, sizeof line, "EVERY PART (TEST): %s", g_g.all_parts ? "ON" : "OFF");
            else if (r == DATA_VERSUS) SDL_snprintf(line, sizeof line, "VERSUS AC: %s", g_g.versus_gen1 ? "GEN 1" : "GEN 2");
            else SDL_strlcpy(line, "NEW GEN 2 GARAGE", sizeof line);
            if (sel) acr_hud_text_size(lx + 10, y, line, 10, UI_HILITE, 255);
            else text(lx + 10, y, line, 10, 0, 0, r < DATA_SLOTS && !g_g.stored_used[r]);
        }
        if (ui->data < DATA_SLOTS && g_g.stored_used[ui->data]) {
            const acr_gen2_garage_ac *s = &g_g.stored[ui->data];
            for (int i = 0; i < ACR_GEN2_SLOTS; ++i) {
                const float y = top + 10 + i * 17.0f;
                text(rx + 10, y, acr_gen2_slot_title(i), 8, 0, 0, 1);
                text(rx + 110, y, part_name(s->slot[i]), 9, 0, 0, !s->slot[i]);
            }
        } else if (ui->data == DATA_ALL) {
            text(rx + 10, top + 10, "ON: TRY ANY PART, NO CREDITS", 9, 0, 0, 0);
            text(rx + 10, top + 26, "NEEDED (THE SHOP IS SHUT).", 9, 0, 0, 0);
            text(rx + 10, top + 46, "OFF: ONLY PARTS YOU OWN.", 9, 0, 0, 0);
        } else if (ui->data == DATA_VERSUS) {   /* [Gen2] B4 */
            text(rx + 10, top + 10, "SPLIT SCREEN VERSUS FLIES:", 9, 0, 0, 0);
            text(rx + 10, top + 26, "GEN 2: THIS AC, BY AC2'S RULES", 9, 0, 0, 0);
            text(rx + 10, top + 42, "(AC2 BUTTONS, R3 OVER BOOST).", 9, 0, 0, 0);
            text(rx + 10, top + 62, "GEN 1: YOUR GEN 1 GARAGE AC.", 9, 0, 0, 0);
        } else if (ui->data == DATA_NEW) {
            text(rx + 10, top + 10, "AC2'S NEW GAME: ITS STARTING AC,", 9, 0, 0, 0);
            text(rx + 10, top + 26, "5000 C, NOTHING STORED. GEN 1", 9, 0, 0, 0);
            text(rx + 10, top + 42, "SAVES ARE NOT TOUCHED.", 9, 0, 0, 0);
        }
        draw_status(rx + 10, top + h - 22);
        hint = ui->data < DATA_SLOTS ? "A LOAD   X STORE HERE   L1/R1 PAGE   B BACK" : "A CHANGE   L1/R1 PAGE   B BACK";
    }
    if (pv && !SDL_strcmp(g_pv_want, g_pv_failed)) {
        acr_hud_text_size(box[0] + 8, box[1] + 8, "NO PICTURE:", 9, UI_DIM, 255);
        acr_hud_text_size(box[0] + 8, box[1] + 22, "RE-IMPORT THE AC2 DISC", 9, UI_DIM, 255);
    } else if (pv && SDL_strcmp(g_pv_want, g_pv_shown_key)) acr_hud_text_size(box[0] + 8, box[1] + 8, "BUILDING...", 9, UI_DIM, 255);
    else if (pv && !g_pv_shown_dir[0]) acr_hud_text_size(box[0] + 8, box[1] + 8, "NO AC", 9, UI_DIM, 255);
    ui_footer(hud_w, hint, ui->message[0] ? ui->message : NULL);
}
