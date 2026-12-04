/* GARAGE > AI PILOT's pages (AI pilot training, step 3; ai_pilot.h).
 * Included by ai_pilot.c (it reads the per-save store directly).
 *
 * Everything is drawn on the HUD grid (480 high) for a 4:3 CRT at 480p:
 * text 12 units or bigger, thick bars, one idea a line. Weak areas show in
 * PILOT REPORT's bars like any other number; no text points them out
 * (owner, 2026-12-03). */

static char (*g_names)[ACR_GEN1_PART_MAX][24];
static char g_import[1200];
static const acr_gen1_hangar *g_look;   /* the garage in use (SPAR's AC; BEST FIT's names and paint) */

void ai_pilot_set_names(char (*names)[ACR_GEN1_PART_MAX][24], const char *import_dir) {
    g_names = names;
    SDL_strlcpy(g_import, import_dir ? import_dir : "", sizeof g_import);
}

/* The slots in the order the pages list them, and their short names. */
static const uint8_t k_show[ACR_GEN1_SLOT_COUNT] = {
    ACR_GEN1_SLOT_HEAD, ACR_GEN1_SLOT_CORE, ACR_GEN1_SLOT_ARMS, ACR_GEN1_SLOT_LEGS, ACR_GEN1_SLOT_GENERATOR,
    ACR_GEN1_SLOT_BOOSTER, ACR_GEN1_SLOT_FCS, ACR_GEN1_SLOT_HAND, ACR_GEN1_SLOT_BACK_L, ACR_GEN1_SLOT_BACK_R,
    ACR_GEN1_SLOT_BLADE
};
static const char *const k_slot_name[ACR_GEN1_SLOT_COUNT] = {
    "CORE", "BOOSTER", "HEAD", "ARMS", "BLADE", "ARM WEAPON", "BACK L", "BACK R", "GENERATOR", "FCS", "LEGS"
};

static int slot_required(int k) {
    return k == ACR_GEN1_SLOT_HEAD || k == ACR_GEN1_SLOT_CORE || k == ACR_GEN1_SLOT_ARMS || k == ACR_GEN1_SLOT_LEGS ||
           k == ACR_GEN1_SLOT_GENERATOR || k == ACR_GEN1_SLOT_FCS;
}

static const char *part_name(int slot, int part) {
    if (part == ACR_GEN1_NO_PART) return "NONE";
    if (slot < 0 || slot >= ACR_GEN1_SLOT_COUNT || part < 0 || part >= ACR_GEN1_PART_MAX) return "?";
    const int cat = (int)acr_gen1_slot_category((acr_gen1_slot)slot);
    if (!g_names || cat < 0 || cat >= ACR_GEN1_CAT_COUNT || !g_names[cat][part][0]) return "A PART";
    return g_names[cat][part];
}

/* ---- what the fights show (built when the section opens, and after a change) ---- */

static struct {
    int fights, wins, losses, mode[5];
    uint32_t ms, ground_ms, air_ms, range_ms[ACR_GEN1_REC_RANGES];
} V;
static acr_gen1_pilot_stats g_pst;     /* PILOT REPORT (from the first fight) */
static acr_gen1_train_parts g_parts;   /* parts with data (AI BUILD, the report's PARTS) */

static void tally(store *s) {
    SDL_zero(V);
    SDL_zero(g_pst);
    SDL_zero(g_parts);
    if (!s || !s->text) return;
    const int n = read_summaries(s);
    for (int i = 0; i < n; ++i) {
        const acr_gen1_rec_summary *sum = &g_sum[i];
        ++V.fights;
        if (sum->result == ACR_GEN1_REC_WIN) ++V.wins;
        if (sum->result == ACR_GEN1_REC_LOSS) ++V.losses;
        if (sum->mode < 5) ++V.mode[sum->mode];
        V.ms += sum->live_ms;
        V.ground_ms += sum->ground_ms;
        V.air_ms += sum->air_ms;
        for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) V.range_ms[k] += sum->range_ms[k];
    }
    if (n) {
        acr_gen1_trainer_stats(g_sum, n, s->has_build ? s->build.fitted : NULL, &g_pst);
        acr_gen1_trainer_parts(g_sum, n, &g_parts);
    }
}

/* ---- the AI build (the page's working copy) ---- */

static struct {
    acr_gen1_saved_build b;
    int changed;
} E;

/* Why `b` can't go to VS START (the game's words), or NULL when it can. */
static const char *build_fault(const acr_gen1_saved_build *b) {
    if (!g_cat) return NULL;
    const unsigned why = acr_gen1_community_check(b, g_cat);
    if (!why) return NULL;
    if (why & ACR_GEN1_COMMUNITY_NO_PART) return "A PART ISN'T IN THIS IMPORT.";
    if (why & ACR_GEN1_COMMUNITY_OPTIONS) return "TOO MANY OPTION PARTS FOR THE CORE.";
    static acr_gen1_hangar h;   /* big: not on the stack */
    SDL_zero(h);
    SDL_memcpy(h.fitted, b->fitted, sizeof h.fitted);
    h.options = (uint16_t)(b->options & ~(1u << ACR_GEN1_OPTION_MODERN_BIT));
    const char *m = acr_gen1_sortie_message(acr_gen1_sortie_from_fail(acr_gen1_garage_check(&h, g_cat, NULL)));
    static char up[64];
    SDL_strlcpy(up, m ? m : "IT DOESN'T PASS VS START.", sizeof up);
    for (char *c = up; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);   /* the HUD font is caps */
    return up;
}

/* Fits `part` into slot k of `b` by the game's fitting rules: parts it
 * can't go with come off (a hand weapon for weapon arms, a booster for
 * caterpillars...), and a new core keeps its options in bit order while
 * they fit. 0: the rules refuse the part with the rest. */
static int try_fit(acr_gen1_saved_build *b, int k, int part) {
    if (part == ACR_GEN1_NO_PART) {
        if (slot_required(k)) return 0;
        b->fitted[k] = ACR_GEN1_NO_PART;
        return 1;
    }
    if (!g_cat) { b->fitted[k] = (uint8_t)part; return 1; }
    static acr_gen1_hangar h;
    SDL_zero(h);
    SDL_memcpy(h.fitted, b->fitted, sizeof h.fitted);
    h.fitted[k] = (uint8_t)part;
    acr_gen1_fit_build fb;
    acr_gen1_garage_build(&h, g_cat, &fb);
    const uint32_t off = acr_gen1_fit_repair(&fb, (acr_gen1_slot)k);
    if (off & (1u << k)) return 0;
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s)
        if (off & (1u << s)) h.fitted[s] = ACR_GEN1_NO_PART;
    SDL_memcpy(b->fitted, h.fitted, sizeof b->fitted);
    if (k == ACR_GEN1_SLOT_CORE && b->options) {
        const acr_gen1_catalog_part *core = &g_cat->part[ACR_GEN1_CAT_CORE][part];
        unsigned used = 0;
        int full = 0;
        for (unsigned bit = 0; bit < ACR_GEN1_OPTION_MAX; ++bit) {
            const uint16_t m = (uint16_t)(1u << bit);
            if (!(b->options & m)) continue;
            const acr_gen1_catalog_part *o = &g_cat->part[ACR_GEN1_CAT_OPTION][bit];
            const unsigned cost = !o->present ? 0u : bit == ACR_GEN1_OPTION_MODERN_BIT ? core->slots : o->slots;
            if (!full && core->present && used + cost <= core->slots) { used += cost; continue; }
            full = 1;
            b->options &= (uint16_t)~m;
        }
    }
    return 1;
}

/* The next part with data for slot k after `from` (dir +1 / -1), NONE
 * among them for slots that may be empty; -1 when there is no other. */
static int next_part(int k, int from, int dir) {
    int list[ACR_GEN1_PART_MAX + 1], n = 0, at = -1;
    if (!slot_required(k)) list[n++] = ACR_GEN1_NO_PART;
    for (int p = 0; p < ACR_GEN1_PART_MAX; ++p) {
        if (!g_parts.fights[k][p]) continue;
        if (g_cat && !g_cat->part[acr_gen1_slot_category((acr_gen1_slot)k)][p].present) continue;
        list[n++] = p;
    }
    for (int i = 0; i < n; ++i) if (list[i] == from) at = i;
    const int start = at >= 0 ? at : dir > 0 ? n - 1 : 0;
    for (int step = 1; step <= n; ++step) {
        const int i = ((start + dir * step) % n + n) % n;
        if (list[i] == from) continue;
        acr_gen1_saved_build t = E.b;
        if (try_fit(&t, k, list[i])) return list[i];   /* (the rules refuse some with the rest: skipped) */
    }
    return -1;
}

/* ---- SPAR ---- */

static rogue_fight g_spar;
static uint16_t g_spar_opts;
static uint8_t g_spar_paint[4][4][3];
static int g_spar_foe;   /* 0 the pilot as it is now, k: snapshot k-1 */
static int g_spar_stage = -1;

static int stage_count(void) {
    int n = 0;
    for (int i = 0; i < STAGE_LIST_FIGHT_N; ++i) if (stage_list_have(g_import, stage_list_fight[i])) ++n;
    return n;
}
static int stage_at(int pos) {   /* the pos-th stage this import has */
    for (int i = 0, n = 0; i < STAGE_LIST_FIGHT_N; ++i)
        if (stage_list_have(g_import, stage_list_fight[i]) && n++ == pos) return stage_list_fight[i];
    return 0;
}

/* The opponent SPAR would fly: the pilot and build (current or a snapshot). */
static int spar_foe(const store *s, const acr_gen1_pilot **p, const acr_gen1_saved_build **b, int *fights) {
    if (!s || !s->has_pilot || !s->has_build) return 0;
    if (g_spar_foe > 0 && g_spar_foe <= s->nsnap) {
        const snap *sn = &s->snaps[g_spar_foe - 1];
        *p = &sn->pilot; *b = &sn->build; *fights = sn->fights;
    } else { *p = &s->pilot; *b = &s->build; *fights = s->pilot_fights; }
    return 1;
}

/* Why SPAR can't start (NULL: it can). */
static const char *spar_fault(const store *s) {
    const acr_gen1_pilot *p;
    const acr_gen1_saved_build *b;
    int fights;
    if (!spar_foe(s, &p, &b, &fights)) return "SPAR NEEDS THE TRAINED PILOT (10 FIGHTS).";
    if (!stage_count()) return "THIS IMPORT HAS NO FIGHT STAGES.";
    if (g_look && g_cat) {
        acr_gen1_fit_numbers fn;
        const unsigned f = acr_gen1_garage_check(g_look, g_cat, &fn);
        if (f) {
            static char m[96];
            const char *t = acr_gen1_sortie_message(acr_gen1_sortie_from_fail(f));
            SDL_snprintf(m, sizeof m, "YOUR AC: %s", t ? t : "IT DOESN'T PASS VS START.");
            for (char *c = m; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
            return m;
        }
    }
    const char *bf = build_fault(b);
    if (bf) {
        static char m[96];
        SDL_snprintf(m, sizeof m, "AI BUILD: %s", bf);
        return m;
    }
    return NULL;
}

static int spar_prepare(const store *s) {
    const acr_gen1_pilot *p;
    const acr_gen1_saved_build *b;
    int fights;
    if (!g_look || !spar_foe(s, &p, &b, &fights)) return 0;
    rogue_fight *g = &g_spar;
    SDL_zerop(g);
    for (int k = 0; k < SLOT_COUNT; ++k) {
        g->parts[0][k] = g_look->fitted[k];
        g->parts[1][k] = b->fitted[k];
    }
    SDL_memcpy(g->colours[0], g_look->colours, sizeof g->colours[0]);
    for (int c = 0; c < 4; ++c)
        for (int ch = 0; ch < 3; ++ch) {
            const int v = b->paint[ACR_GEN1_PAINT_CORE][c][ch];
            g->colours[1][c][ch] = (uint8_t)(v > 63 ? 63 : v);
        }
    /* flown as a Community Arena entry is: the hard brain with this pilot */
    acr_gen1_ai_preset(&g->ai, ACR_GEN1_AI_BALANCED);
    g->ai.brain = ACR_GEN1_BRAIN_UTILITY;
    g->ai.pilot = *p;
    g->ai.pilot.present = 1;
    if (g_spar_stage < 0) g_spar_stage = 0;
    g->stage = stage_at(g_spar_stage);
    SDL_snprintf(g->name[0], sizeof g->name[0], "%s / %s", g_look->ac_name, g_look->pilot_name);
    SDL_snprintf(g->name[1], sizeof g->name[1], "%s / AI PILOT", b->ac_name[0] ? b->ac_name : "AI BUILD");
    g_spar_opts = (uint16_t)(b->options & ~(1u << ACR_GEN1_OPTION_MODERN_BIT));
    SDL_memcpy(g_spar_paint, b->paint, sizeof g_spar_paint);
    SDL_Log("ai pilot: spar on stage %d against %s (fitted from %d fights)", g->stage,
            g_spar_foe ? "a snapshot" : "the pilot", fights);
    return 1;
}

const struct rogue_fight *ai_pilot_spar_fight(void) { return &g_spar; }
uint16_t ai_pilot_spar_options(void) { return g_spar_opts; }
void ai_pilot_spar_paint(uint8_t out[4][4][3]) { SDL_memcpy(out, g_spar_paint, sizeof g_spar_paint); }

void ai_pilot_spar_over(ai_pilot_ui *ui, int result) {
    SDL_Log("ai pilot: spar over (%s)", result == 1 ? "you won" : result == 2 ? "the pilot won" : "a draw");
    if (!ui) return;
    ui->page = AIP_PAGE_SPAR;
    ui->sub = 2;
    SDL_strlcpy(ui->msg, result == 1 ? "SPAR OVER: YOU WON." : result == 2 ? "SPAR OVER: YOUR AI PILOT WON." : "SPAR OVER: A DRAW.",
                sizeof ui->msg);
}

void ai_pilot_say(ai_pilot_ui *ui, const char *t) { if (ui) SDL_strlcpy(ui->msg, t ? t : "", sizeof ui->msg); }

int ai_pilot_glow(void) {
    const store *s = cur();
    return s && s->state != AIP_DECLINED && s->has_pilot && !s->ready_seen;
}

/* ---- RESET AI PILOT ---- */

static void reset_pilot(store *s) {
    SDL_Log("ai pilot: RESET AI PILOT for %s (%d fights, %d snapshots deleted)", s->save, s->fights, s->nsnap);
    SDL_free(s->text);
    s->text = NULL;
    s->len = 0;
    s->fights = s->seq = 0;
    s->has_pilot = s->has_build = s->pilot_fights = 0;
    SDL_zero(s->pilot);
    SDL_zero(s->build);
    s->ready_seen = 0;
    s->nsnap = 0;
    snaps_save(s);   /* (removes the file) */
    store_save(s);   /* the answer stays as it was: recording stays on */
    g_spar_foe = 0;
}

/* ---- opening, input ---- */

static int row_open(const store *s, int row) {   /* the main page's list: 1 the page opens */
    switch (row) {
    case 0: return V.fights > 0;                              /* PILOT REPORT */
    case 1: case 3: return s && s->has_pilot && s->has_build;   /* AI BUILD, SPAR */
    case 5: return 1;                                         /* DATA */
    default: return 0;                                        /* PROFILE TEXT, SUBMIT: step 4 */
    }
}
static const char *row_why(int row) {
    switch (row) {
    case 0: return "NO FIGHTS RECORDED YET.";
    case 2: case 4: return "COMES IN AN UPDATE (STEP 4).";
    default: return "AFTER 10 FIGHTS.";
    }
}
#define AIP_ROWS 6

void ai_pilot_open(ai_pilot_ui *ui, const acr_gen1_hangar *h) {
    SDL_zerop(ui);
    ui->choice = 0;   /* OPT IN highlighted */
    g_look = h;
    store *s = cur();
    /* a save that reached its 10 fights before the analyzer came: fit now */
    if (s && s->fights >= AIP_TRAIN_FIGHTS && (!s->has_pilot || s->pilot_fights != s->fights) && s->state != AIP_DECLINED) {
        const int first = refit(s, h);
        if (first) snap_take(s);
        store_save(s);
    }
    if (s && s->has_pilot && !s->ready_seen && s->state != AIP_DECLINED) { s->ready_seen = 1; store_save(s); }   /* the glow goes */
    if (s && g_spar_foe > s->nsnap) g_spar_foe = 0;
    tally(s);
}

static void leave_build(ai_pilot_ui *ui, store *s) {
    if (E.changed && s) {
        s->build = E.b;
        refit(s, NULL);   /* the pilot's habits go to the new weapons; its leg type's fights count more */
        store_save(s);
        tally(s);
        SDL_strlcpy(ui->msg, "AI BUILD KEPT. THE PILOT WAS FITTED TO IT AGAIN.", sizeof ui->msg);
    }
    E.changed = 0;
    ui->page = AIP_PAGE_MAIN;
}

static int input_main(ai_pilot_ui *ui, store *s, garage_action a) {
    if (a == GA_UP || a == GA_DOWN) {
        ui->row = (ui->row + (a == GA_DOWN ? 1 : AIP_ROWS - 1)) % AIP_ROWS;
        ui->msg[0] = 0;
        sfx_ui(SFX_UI_CURSOR);
        return AIP_STAY;
    }
    if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); return AIP_LEAVE; }
    if (a != GA_OK) return AIP_STAY;
    if (!row_open(s, ui->row)) { SDL_strlcpy(ui->msg, row_why(ui->row), sizeof ui->msg); sfx_ui(SFX_UI_BACK); return AIP_STAY; }
    sfx_ui(SFX_UI_OK);
    ui->msg[0] = 0;
    ui->sub = 0;
    switch (ui->row) {
    case 0: ui->page = AIP_PAGE_REPORT; break;
    case 1: ui->page = AIP_PAGE_BUILD; E.b = s->build; E.changed = 0; break;
    case 3: ui->page = AIP_PAGE_SPAR; ui->sub = 2; break;
    case 5: ui->page = AIP_PAGE_DATA; break;
    }
    return AIP_STAY;
}

static int input_build(ai_pilot_ui *ui, store *s, garage_action a) {
    const int rows = ACR_GEN1_SLOT_COUNT + 1;   /* the slots, then BEST FIT */
    if (a == GA_UP || a == GA_DOWN) { ui->sub = (ui->sub + (a == GA_DOWN ? 1 : rows - 1)) % rows; sfx_ui(SFX_UI_CURSOR); return AIP_STAY; }
    if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); leave_build(ui, s); return AIP_STAY; }
    if (ui->sub < ACR_GEN1_SLOT_COUNT && (a == GA_LEFT || a == GA_RIGHT)) {
        const int k = k_show[ui->sub];
        const int p = next_part(k, E.b.fitted[k], a == GA_RIGHT ? 1 : -1);
        if (p < 0) { SDL_strlcpy(ui->msg, "NO OTHER PART WITH DATA FITS HERE.", sizeof ui->msg); sfx_ui(SFX_UI_BACK); return AIP_STAY; }
        try_fit(&E.b, k, p);
        E.changed = 1;
        ui->msg[0] = 0;
        sfx_ui(SFX_UI_CURSOR);
        return AIP_STAY;
    }
    if (ui->sub == ACR_GEN1_SLOT_COUNT && a == GA_OK) {   /* BEST FIT: the parts the pilot has most data for */
        const int n = read_summaries(s);
        acr_gen1_saved_build b;
        if (n && acr_gen1_trainer_best_fit(g_sum, n, g_cat, &E.b, &b)) {
            b.id = E.b.id;
            E.b = b;
            E.changed = 1;
            SDL_strlcpy(ui->msg, "BEST FIT: THE PARTS YOU FIGHT WITH MOST.", sizeof ui->msg);
            sfx_ui(SFX_UI_OK);
        } else { SDL_strlcpy(ui->msg, "NO AC FROM YOUR FIGHTS PASSES VS START.", sizeof ui->msg); sfx_ui(SFX_UI_BACK); }
    }
    return AIP_STAY;
}

static int input_spar(ai_pilot_ui *ui, store *s, garage_action a) {
    if (a == GA_UP || a == GA_DOWN) { ui->sub = (ui->sub + (a == GA_DOWN ? 1 : 2)) % 3; sfx_ui(SFX_UI_CURSOR); return AIP_STAY; }
    if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); ui->page = AIP_PAGE_MAIN; ui->msg[0] = 0; return AIP_STAY; }
    if (a == GA_LEFT || a == GA_RIGHT) {
        const int d = a == GA_RIGHT ? 1 : -1;
        if (ui->sub == 0) {   /* the pilot now, or one of the snapshots */
            const int n = 1 + (s ? s->nsnap : 0);
            g_spar_foe = (g_spar_foe + d + n) % n;
        } else if (ui->sub == 1) {
            const int n = stage_count();
            if (n) g_spar_stage = ((g_spar_stage < 0 ? 0 : g_spar_stage) + d + n) % n;
        } else return AIP_STAY;
        ui->msg[0] = 0;
        sfx_ui(SFX_UI_CURSOR);
        return AIP_STAY;
    }
    if (a == GA_OK && ui->sub == 2) {
        const char *why = spar_fault(s);
        if (why) { SDL_strlcpy(ui->msg, why, sizeof ui->msg); sfx_ui(SFX_UI_BACK); return AIP_STAY; }
        if (!spar_prepare(s)) return AIP_STAY;
        ui->msg[0] = 0;
        sfx_ui(SFX_UI_OK);
        return AIP_SPAR_GO;
    }
    return AIP_STAY;
}

static int input_data(ai_pilot_ui *ui, store *s, garage_action a) {
    if (ui->confirm) {   /* RESET AI PILOT?  NO / YES */
        if (a == GA_LEFT || a == GA_RIGHT || a == GA_UP || a == GA_DOWN) { ui->confirm = ui->confirm == 1 ? 2 : 1; sfx_ui(SFX_UI_CURSOR); }
        else if (a == GA_CANCEL || (a == GA_OK && ui->confirm == 1)) { ui->confirm = 0; sfx_ui(SFX_UI_BACK); }
        else if (a == GA_OK) {
            ui->confirm = 0;
            reset_pilot(s);
            tally(s);
            SDL_strlcpy(ui->msg, "AI PILOT RESET: TRAINING 0 / 10.", sizeof ui->msg);
            sfx_ui(SFX_UI_OK);
        }
        return AIP_STAY;
    }
    if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); ui->page = AIP_PAGE_MAIN; ui->msg[0] = 0; return AIP_STAY; }
    if (a == GA_OK) { ui->confirm = 1; sfx_ui(SFX_UI_OK); }   /* the box opens on NO */
    return AIP_STAY;
}

int ai_pilot_input(ai_pilot_ui *ui, garage_action a) {
    if (a == GA_NONE) return AIP_STAY;
    store *s = cur();
    if (!s) return a == GA_CANCEL ? AIP_LEAVE : AIP_STAY;
    if (s->state == AIP_UNASKED) {
        if (a == GA_LEFT || a == GA_RIGHT || a == GA_UP || a == GA_DOWN) { ui->choice ^= 1; sfx_ui(SFX_UI_CURSOR); return AIP_STAY; }
        if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); return AIP_LEAVE; }   /* not an answer: asked again next time */
        if (a == GA_OK) {
            s->state = ui->choice ? AIP_DECLINED : AIP_ON;
            store_save(s);
            SDL_Log("ai pilot: %s for %s", s->state == AIP_ON ? "opted in" : "no thanks", s->save);
            sfx_ui(SFX_UI_OK);
            return s->state == AIP_DECLINED ? AIP_LEAVE : AIP_STAY;   /* NO THANKS: back to the hub (the entry is gone) */
        }
        return AIP_STAY;
    }
    switch (ui->page) {
    case AIP_PAGE_REPORT:
        if (a == GA_LEFT || a == GA_RIGHT) {
            ui->report = (ui->report + (a == GA_RIGHT ? 1 : AIP_REPORT_PAGES - 1)) % AIP_REPORT_PAGES;
            sfx_ui(SFX_UI_CURSOR);
        } else if (a == GA_CANCEL || a == GA_OK) { sfx_ui(SFX_UI_BACK); ui->page = AIP_PAGE_MAIN; }
        return AIP_STAY;
    case AIP_PAGE_BUILD: return input_build(ui, s, a);
    case AIP_PAGE_SPAR: return input_spar(ui, s, a);
    case AIP_PAGE_DATA: return input_data(ui, s, a);
    default: return input_main(ui, s, a);
    }
}

/* ---- drawing helpers ---- */

#define AIP_AMBER 0xff, 0xbe, 0x3c   /* little data so far (AI BUILD) */
#define AIP_BAR 0x7c, 0xc8, 0xd0     /* every bar the same colour: no number is called good or bad */

static float para(float x, float y, float size, int w, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    while (*t) {
        int n = (int)SDL_strlen(t);
        if (n > w) {
            n = w;
            while (n > 0 && t[n] != ' ') --n;
            if (!n) n = w;
        }
        char line[96];
        SDL_snprintf(line, sizeof line, "%.*s", n, t);
        acr_hud_text_size(x, y, line, size, r, g, b, 255);
        y += size + 9;
        t += n;
        while (*t == ' ') ++t;
    }
    return y;
}

static void text_right(float right, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text_size(right - (float)SDL_strlen(t) * size, y, t, size, r, g, b, 255);
}

static void cross(float x, float y, float ts, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    const float tw = (float)SDL_strlen(t) * ts, my = y + ts * 0.5f;
    acr_hud_line(x - 2, my, x + tw + 2, my, r, g, b, 255);
    acr_hud_line(x - 2, my + 1, x + tw + 2, my + 1, r, g, b, 255);
}

/* A bar `w` wide, filled to `v` of `max`. */
static void bar(float x, float y, float w, float h, uint32_t v, uint32_t max) {
    acr_hud_rect(x, y, w, h, 0x4a, 0x50, 0x54, 255, 1);
    const float f = max ? (float)(v > max ? max : v) / (float)max : 0.0f;
    if (f > 0) acr_hud_rect(x, y, w * f < 2 ? 2 : w * f, h, AIP_BAR, 255, 1);
}

/* One line of a report page: a label, its bar, the value. */
typedef struct rep { float x, w, y; } rep;
static void rep_bar(rep *r, const char *label, uint32_t v, uint32_t max, const char *value) {
    acr_hud_text_size(r->x, r->y, label, 12, UI_WHITE, 255);   /* (labels up to 15 characters) */
    bar(r->x + 190, r->y + 1, r->w - 190 - 130, 11, v, max);
    if (value) text_right(r->x + r->w, r->y, value, 12, UI_WHITE);
    r->y += 21;
}
static void rep_head(rep *r, const char *t) {
    r->y += 4;
    acr_hud_text_size(r->x, r->y, t, 12, UI_HILITE, 255);
    r->y += 20;
}
static void rep_line(rep *r, const char *t) {
    acr_hud_text_size(r->x, r->y, t, 12, UI_WHITE, 255);
    r->y += 21;
}
static const char *pct(uint32_t permille) {   /* "37%" (rotating buffers: several on a line) */
    static char b[8][12];
    static int i;
    i = (i + 1) & 7;
    SDL_snprintf(b[i], sizeof b[i], "%u%%", (unsigned)((permille + 5) / 10));
    return b[i];
}
static const char *tenth(uint32_t x10, const char *unit) {   /* "4.5 A MIN" */
    static char b[8][24];
    static int i;
    i = (i + 1) & 7;
    SDL_snprintf(b[i], sizeof b[i], "%u.%u%s", (unsigned)(x10 / 10), (unsigned)(x10 % 10), unit);
    return b[i];
}
static const char *secs(uint32_t ms) { return tenth((ms + 50) / 100, " S"); }

/* ---- the pages ---- */

static void draw_optin(ai_pilot_ui *ui, float hud_w, float tx) {
    float y = 62;
    acr_hud_text_size(tx, y, "TRAIN AN AI PILOT THAT FIGHTS LIKE YOU", 13, UI_HILITE, 255);
    y += 30;
    y = para(tx, y, 12, 42, "THE GAME CAN LEARN HOW YOU FIGHT AND BUILD AN AI PILOT FROM IT, MISTAKES AND ALL.", UI_WHITE);
    y += 8;
    y = para(tx, y, 12, 42, "RECORDED: YOUR OWN VERSUS AND ARENA FIGHTS (COMMUNITY AND EX ARENAS TOO).", UI_WHITE);
    y = para(tx, y, 12, 42, "NOT RECORDED: ROGUE ARENA AND MISSIONS.", UI_WHITE);
    y += 8;
    y = para(tx, y, 12, 42, "WHAT FOR: AFTER 10 FIGHTS YOUR PILOT FLIES AN AC YOU ARM, YOU CAN SPAR WITH IT AND SEND IT TO THE COMMUNITY ARENA.", UI_WHITE);
    y += 8;
    y = para(tx, y, 12, 42, "YOUR FIGHT DATA STAYS ON THIS DEVICE. ONLY A FINISHED PILOT IS SENT, AND ONLY WHEN YOU SUBMIT IT.", UI_WHITE);
    para(tx, y, 12, 42, "RECORDING CAN BE SWITCHED OFF IN SYSTEM.", UI_WHITE);
    const float by = 382, bw = 200, bh = 34;
    for (int k = 0; k < 2; ++k) {
        const float bx = hud_w * 0.5f + (k ? 20 : -20 - bw);
        const int on = ui->choice == k;
        if (on) ui_select(bx, by, bw, bh);
        else acr_hud_rect(bx, by, bw, bh, 0x8f, 0x8a, 0x80, 255, 0);
        const char *t = k ? "NO THANKS" : "OPT IN";
        const float ts = 14;
        acr_hud_text_size(bx + bw * 0.5f - (float)SDL_strlen(t) * ts * 0.5f, by + (bh - ts) * 0.5f, t,
                          ts, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
    }
    ui_footer(hud_w, "LEFT/RIGHT CHOOSE   A ANSWER   B LATER", NULL);
}

static void draw_main(ai_pilot_ui *ui, const store *s, float hud_w, float lx, float w, float tx) {
    const int state = s ? s->state : AIP_UNASKED;
    char line[96];
    const int n = s ? s->fights : 0, shown = n > AIP_TRAIN_FIGHTS ? AIP_TRAIN_FIGHTS : n;
    float y = 62;
    SDL_snprintf(line, sizeof line, "TRAINING %d / %d", shown, AIP_TRAIN_FIGHTS);
    acr_hud_text_size(tx, y, line, 16, UI_HILITE, 255);
    {
        const char *rec = state == AIP_ON ? "RECORDING ON" : "RECORDING OFF";
        text_right(lx + w - 22, y + 3, rec, 11, state == AIP_ON ? 0xff : 0xe4, state == AIP_ON ? 0x6a : 0xe0, state == AIP_ON ? 0x5a : 0xd4);
    }
    y += 28;
    {   /* the ten fights as boxes */
        const float bw = (w - 44 - 9 * 6) / 10.0f;
        for (int k = 0; k < AIP_TRAIN_FIGHTS; ++k) {
            const float bx = tx + k * (bw + 6);
            if (k < shown) acr_hud_rect(bx, y, bw, 14, UI_GOOD, 255, 1);
            else acr_hud_rect(bx, y, bw, 14, 0x8f, 0x8a, 0x80, 255, 0);
        }
    }
    y += 28;
    if (n < AIP_TRAIN_FIGHTS) {
        SDL_snprintf(line, sizeof line, "%d MORE FINISHED FIGHT%s (A WIN OR A LOSS, 15 S OR LONGER) IN VERSUS OR THE ARENA.",
                     AIP_TRAIN_FIGHTS - n, AIP_TRAIN_FIGHTS - n == 1 ? "" : "S");
        y = para(tx, y, 12, 42, line, UI_WHITE);
    } else if (s && s->has_pilot) {
        SDL_snprintf(line, sizeof line, "FITTED FROM %d FIGHT%s. IT KEEPS LEARNING FROM EVERY NEW ONE.",
                     s->pilot_fights, s->pilot_fights == 1 ? "" : "S");
        y = para(tx, y, 12, 42, line, UI_WHITE);
        if (s->has_build) {
            SDL_snprintf(line, sizeof line, "ITS AC: %s", s->build.ac_name[0] ? s->build.ac_name : "NO NAME");
            acr_hud_text_size(tx, y, line, 12, UI_HILITE, 255);
            y += 21;
        }
    } else y = para(tx, y, 12, 42, "TRAINING DONE: THE PILOT IS FITTED AFTER YOUR NEXT RECORDED FIGHT.", UI_WHITE);
    if (state != AIP_ON) y = para(tx, y, 12, 42, "RECORDING IS OFF: SYSTEM > AI PILOT TRAINING TURNS IT BACK ON.", UI_WHITE);
    if (!(s && s->has_pilot)) {   /* before training: what has been seen so far */
        y += 4;
        acr_hud_text_size(tx, y, "SEEN SO FAR", 12, UI_HILITE, 255);
        y += 20;
        if (!V.fights) {
            acr_hud_text_size(tx, y, "NO FIGHTS RECORDED YET.", 12, UI_WHITE, 255);
            y += 21;
        } else {
            SDL_snprintf(line, sizeof line, "%d FIGHT%s: %d WON, %d LOST.  %u MIN %02u S", V.fights, V.fights == 1 ? "" : "S",
                         V.wins, V.losses, (unsigned)(V.ms / 60000), (unsigned)(V.ms / 1000 % 60));
            acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
            y += 21;
            const uint32_t moved = V.ground_ms + V.air_ms;
            int best = 0;
            for (int k = 1; k < ACR_GEN1_REC_RANGES; ++k) if (V.range_ms[k] > V.range_ms[best]) best = k;
            static const char *const k_bin[ACR_GEN1_REC_RANGES] = {
                "UNDER 500", "500-1000", "1000-1500", "1500-2000", "2000-2500", "2500-3000", "3000-4000", "4000-5000", "5000-7000", "7000+" };
            const unsigned ground = moved ? (unsigned)((uint64_t)V.ground_ms * 100 / moved) : 0;
            SDL_snprintf(line, sizeof line, "GROUND %u%%   AIR %u%%   MOSTLY AT %s", ground, moved ? 100 - ground : 0, k_bin[best]);
            acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
            y += 21;
        }
    }
    y += 6;
    acr_hud_rect(tx, y, w - 44, 1, 0x8f, 0x8a, 0x80, 255, 1);
    y += 12;
    /* the section's pages */
    static const char *const k_rows[AIP_ROWS] = { "PILOT REPORT", "AI BUILD", "PROFILE TEXT", "SPAR", "SUBMIT", "DATA" };
    for (int k = 0; k < AIP_ROWS; ++k) {
        const int open = row_open(s, k), on = ui->row == k;
        const float ts = 13;
        if (on) ui_select(tx - 8, y - 5, w - 28, ts + 10);
        const uint8_t r = on ? 0xff : open ? 0xe4 : 0x5a, g = on ? 0xec : open ? 0xe0 : 0x58, b = on ? 0xc8 : open ? 0xd4 : 0x54;
        acr_hud_text_size(tx, y, k_rows[k], ts, r, g, b, 255);
        if (!open) {
            cross(tx, y, ts, k_rows[k], r, g, b);
            text_right(lx + w - 22, y + 1, k == 2 || k == 4 ? "IN AN UPDATE" : k ? "AFTER 10 FIGHTS" : "NO FIGHTS YET", 11, r, g, b);
        } else if (k == 3 && s && s->nsnap) {
            SDL_snprintf(line, sizeof line, "+%d SNAPSHOT%s", s->nsnap, s->nsnap == 1 ? "" : "S");
            text_right(lx + w - 22, y + 1, line, 11, r, g, b);
        }
        y += 24;
    }
    ui_footer(hud_w, "UP/DOWN CHOOSE   A OPEN   B BACK", ui->msg);
}

static const char *legs_name(int legs) {
    return legs == ACR_GEN1_LEGS_TRACKS ? "CATERPILLARS" : legs == ACR_GEN1_LEGS_FOUR ? "FOUR LEGS" : legs == ACR_GEN1_LEGS_TWO ? "TWO LEGS" : "ANY";
}

static void draw_report(ai_pilot_ui *ui, const store *s, float hud_w, float lx, float w, float tx) {
    static const char *const k_pages[AIP_REPORT_PAGES] = { "OVERVIEW", "DISTANCE", "BOOSTER", "WEAPONS", "PARTS" };
    const acr_gen1_pilot_stats *st = &g_pst;
    char line[96], head[48];
    SDL_snprintf(head, sizeof head, "%d / %d  %s", ui->report + 1, AIP_REPORT_PAGES, k_pages[ui->report]);
    acr_hud_text_size(tx, 60, head, 14, UI_HILITE, 255);
    SDL_snprintf(line, sizeof line, "FROM %d FIGHT%s", V.fights, V.fights == 1 ? "" : "S");
    text_right(lx + w - 22, 62, line, 11, UI_WHITE);
    rep r = { tx, w - 44, 86 };
    switch (ui->report) {
    case 0: {   /* OVERVIEW */
        SDL_snprintf(line, sizeof line, "%d WON, %d LOST. %u MIN %02u S OF FIGHTING.", V.wins, V.losses,
                     (unsigned)(V.ms / 60000), (unsigned)(V.ms / 1000 % 60));
        rep_line(&r, line);
        SDL_snprintf(line, sizeof line, "VERSUS %d   ARENA %d   COMMUNITY %d   EX %d", V.mode[ACR_GEN1_REC_VS],
                     V.mode[ACR_GEN1_REC_ARENA], V.mode[ACR_GEN1_REC_COMMUNITY], V.mode[ACR_GEN1_REC_EX]);
        rep_line(&r, line);
        if (st->legs != 255 && s && s->has_build) {
            SDL_snprintf(line, sizeof line, "ITS AC'S LEGS: %s (%u OF THE FIGHTS)", legs_name(st->legs), (unsigned)st->same_legs);
            rep_line(&r, line);
        }
        rep_head(&r, "AP: TIME AND HOW HARD IT PUSHES");
        static const char *const k_stand[ACR_GEN1_REC_STANDINGS] = { "AHEAD", "EVEN", "BEHIND" };
        for (int k = 0; k < ACR_GEN1_REC_STANDINGS; ++k) {
            SDL_snprintf(line, sizeof line, "CLOSES %s", pct(st->stand_fwd[k]));
            rep_bar(&r, k_stand[k], st->stand[k], 1000, line);
        }
        rep_bar(&r, "LOW AP RETREAT", st->low_back, 1000, pct(st->low_back));
        rep_head(&r, "THE FIRST 5 SECONDS");
        rep_bar(&r, "FORWARD", st->open_fwd, 1000, pct(st->open_fwd));
        rep_bar(&r, "BACK", st->open_back, 1000, pct(st->open_back));
        rep_bar(&r, "LEFT", st->open_l, 1000, pct(st->open_l));
        rep_bar(&r, "RIGHT", st->open_r, 1000, pct(st->open_r));
        rep_bar(&r, "BOOSTING", st->open_boost, 1000, pct(st->open_boost));
        rep_bar(&r, "SAME EACH TIME", st->open_agree, 1000, pct(st->open_agree));
        break;
    }
    case 1: {   /* DISTANCE */
        static const char *const k_lab[ACR_GEN1_REC_RANGES] = { ".5", "1", "1.5", "2", "2.5", "3", "4", "5", "7", "7+" };
        static const int32_t k_edge[ACR_GEN1_REC_RANGES] = { 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000, 7000, 99999 };
        const float cx = tx, cw = w - 44, ch = 96, cy = r.y + 4, col = cw / ACR_GEN1_REC_RANGES;
        uint32_t top = 1;
        for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) if (st->range[k] > top) top = st->range[k];
        int push = -1;
        for (int k = 0; st->push_dist >= 0 && k < ACR_GEN1_REC_RANGES; ++k) if (st->push_dist < k_edge[k]) { push = k; break; }
        for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) {
            const float bx = cx + k * col + 6, bw = col - 12, bh = ch * (float)st->range[k] / (float)top;
            acr_hud_rect(bx, cy, bw, ch, 0x30, 0x36, 0x3a, 255, 1);
            if (bh > 0) acr_hud_rect(bx, cy + ch - bh, bw, bh, AIP_BAR, 255, 1);
            if (k == push) acr_hud_rect(bx - 3, cy - 3, bw + 6, ch + 6, UI_HILITE, 255, 0);
            acr_hud_text_size(SDL_floorf(bx + bw * 0.5f - (float)SDL_strlen(k_lab[k]) * 6.0f), cy + ch + 6, k_lab[k], 12, UI_WHITE, 255);   /* (whole units: no bleed from the next glyph) */
        }
        r.y = cy + ch + 26;
        rep_line(&r, "TIME AT EACH DISTANCE (THOUSANDS)");
        if (st->push_dist >= 0)
            SDL_snprintf(line, sizeof line, "IT PUSHES FOR ABOUT %d (THE BOXED BAR)", (int)st->push_dist);
        else SDL_snprintf(line, sizeof line, "MOSTLY BETWEEN %d AND %d", (int)st->dist_q25, (int)st->dist_q75);
        rep_line(&r, line);
        rep_bar(&r, "CLOSING IN", st->fwd, 1000, pct(st->fwd));
        rep_bar(&r, "BACKING OFF", st->back, 1000, pct(st->back));
        rep_bar(&r, "IN THE AIR", st->air, 1000, pct(st->air));
        rep_bar(&r, "ABOVE IT", st->above, 1000, pct(st->above));
        rep_bar(&r, "BELOW IT", st->below, 1000, pct(st->below));
        rep_bar(&r, "STRAFING LEFT", st->strafe_l, 1000, pct(st->strafe_l));
        rep_bar(&r, "STRAFING RIGHT", st->strafe_r, 1000, pct(st->strafe_r));
        if (st->strafe_hold_ms > 60000) rep_line(&r, "RARELY CHANGES SIDE");
        else if (st->strafe_hold_ms) {
            SDL_snprintf(line, sizeof line, "CHANGES SIDE EVERY %s", secs(st->strafe_hold_ms));
            rep_line(&r, line);
        }
        break;
    }
    case 2: {   /* BOOSTER */
        rep_bar(&r, "BOOSTING", st->boost, 1000, pct(st->boost));
        rep_bar(&r, "BOOSTS", st->boosts_min, 600, tenth(st->boosts_min, " A MIN"));
        rep_bar(&r, "HOPS", st->hops_min, 300, tenth(st->hops_min, " A MIN"));
        rep_bar(&r, "DASHES", st->dashes_min, 300, tenth(st->dashes_min, " A MIN"));
        rep_bar(&r, "BOOST LENGTH", st->burst_ms, 4000, secs(st->burst_ms));
        rep_head(&r, "ENERGY");
        rep_bar(&r, "BOOSTS FROM", st->start_e50, 100, pct(st->start_e50 * 10u));
        rep_bar(&r, "LETS GO AT", st->end_e50, 100, pct(st->end_e50 * 10u));
        rep_bar(&r, "LANDS AT", st->land_e50, 100, pct(st->land_e50 * 10u));
        SDL_snprintf(line, sizeof line, "%u IN 100", (unsigned)((st->drains + 5) / 10));
        rep_bar(&r, "OVERDRAINS", st->drains, 1000, line);
        rep_head(&r, "UNDER FIRE");
        rep_bar(&r, "TIME UNDER FIRE", st->threat, 1000, pct(st->threat));
        rep_bar(&r, "BOOSTS THEN", st->threat_boosts_min, 600, tenth(st->threat_boosts_min, " A MIN"));
        rep_bar(&r, "DODGES MISSILES", st->missile_react, 1000, st->missiles ? pct(st->missile_react) : "-");
        if (st->missiles && st->missile_react_ms) {
            SDL_snprintf(line, sizeof line, "REACTS TO A MISSILE IN %s", secs(st->missile_react_ms));
            rep_line(&r, line);
        }
        break;
    }
    case 3: {   /* WEAPONS */
        const uint32_t react = st->box_react_gun_ms ? st->box_react_gun_ms : st->box_react_ms;
        SDL_snprintf(line, sizeof line, "SIGHT TO SHOT %s   SWITCHES %s", secs(react), tenth(st->switches_min, "/MIN"));
        rep_line(&r, line);
        SDL_snprintf(line, sizeof line, "LOCK IN %s   LOSES %s OF LOCKS", secs(st->lock_wait_ms), pct(st->locks_lost));
        rep_line(&r, line);
        int order[ACR_GEN1_TRAIN_WEAPONS], n = 0;
        for (int k = 0; k < st->weapons && k < ACR_GEN1_TRAIN_WEAPONS; ++k) order[n++] = k;
        for (int i = 1; i < n; ++i)   /* most held first */
            for (int j = i; j > 0 && st->w[order[j]].held_ms > st->w[order[j - 1]].held_ms; --j) {
                const int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
            }
        if (!n) rep_line(&r, "NO WEAPON USED YET.");
        for (int i = 0; i < n && i < 5; ++i) {
            const acr_gen1_train_weapon *wp = &st->w[order[i]];
            r.y += 2;
            SDL_snprintf(line, sizeof line, "%s: %s", wp->slot < ACR_GEN1_SLOT_COUNT ? k_slot_name[wp->slot] : "?", part_name(wp->slot, wp->part));
            acr_hud_text_size(r.x, r.y, line, 12, UI_HILITE, 255);
            SDL_snprintf(line, sizeof line, "%u FIGHT%s", (unsigned)wp->fights, wp->fights == 1 ? "" : "S");
            text_right(r.x + r.w, r.y, line, 11, UI_WHITE);
            r.y += 18;
            const float half = (r.w - 24) * 0.5f;
            if (wp->kind == ACR_GEN1_BLADE) {
                acr_hud_text_size(r.x, r.y, "HITS", 12, UI_WHITE, 255);
                bar(r.x + 60, r.y + 1, half - 120, 11, 1000u - wp->whiff, 1000);
                acr_hud_text_size(r.x + half - 52, r.y, pct(1000u - wp->whiff), 12, UI_WHITE, 255);
                SDL_snprintf(line, sizeof line, "SWINGS %s", tenth(wp->presses_min, " A MIN"));
                acr_hud_text_size(r.x + half + 24, r.y, line, 12, UI_WHITE, 255);
            } else {
                acr_hud_text_size(r.x, r.y, "IN HAND", 12, UI_WHITE, 255);
                bar(r.x + 96, r.y + 1, half - 156, 11, wp->share, 1000);
                acr_hud_text_size(r.x + half - 52, r.y, pct(wp->share), 12, UI_WHITE, 255);
                acr_hud_text_size(r.x + half + 24, r.y, "HITS", 12, UI_WHITE, 255);
                bar(r.x + half + 84, r.y + 1, half - 144, 11, wp->hit, 1000);
                text_right(r.x + r.w, r.y, pct(wp->hit), 12, UI_WHITE);
                r.y += 18;
                if (wp->kind == ACR_GEN1_MISSILE)
                    SDL_snprintf(line, sizeof line, "AT %d   LOCKS %s   OUT OF REACH %s", (int)wp->dist,
                                 tenth(wp->locks, ""), pct(wp->out_of_reach));
                else
                    SDL_snprintf(line, sizeof line, "AT %d   OUT OF REACH %s   NO LOCK %s", (int)wp->dist,
                                 pct(wp->out_of_reach), pct(wp->unlocked));
                acr_hud_text_size(r.x, r.y, line, 12, UI_WHITE, 255);
            }
            r.y += 19;
        }
        break;
    }
    default: {  /* PARTS: each slot's most used part */
        for (int o = 0; o < ACR_GEN1_SLOT_COUNT; ++o) {
            const int k = k_show[o];
            int top = -1, others = 0;
            uint32_t fitted = 0;
            for (int p = 0; p < ACR_GEN1_PART_MAX; ++p) {
                if (!g_parts.ms[k][p]) continue;
                fitted += g_parts.ms[k][p];
                if (top < 0 || g_parts.ms[k][p] > g_parts.ms[k][top]) top = p;
            }
            for (int p = 0; p < ACR_GEN1_PART_MAX; ++p) if (g_parts.ms[k][p] && p != top) ++others;
            const uint32_t none = g_parts.total_ms > fitted ? g_parts.total_ms - fitted : 0;
            const int shown = top < 0 || none > g_parts.ms[k][top] ? ACR_GEN1_NO_PART : top;
            const uint32_t v = shown == ACR_GEN1_NO_PART ? none : g_parts.ms[k][top];
            acr_hud_text_size(r.x, r.y, k_slot_name[k], 12, UI_WHITE, 255);
            acr_hud_text_size(r.x + 132, r.y, part_name(k, shown), 12, UI_WHITE, 255);
            bar(r.x + 384, r.y + 1, 70, 11, v, g_parts.total_ms ? g_parts.total_ms : 1);
            if (others) {
                SDL_snprintf(line, sizeof line, "+%d", others);
                text_right(r.x + r.w, r.y, line, 12, UI_WHITE);
            }
            r.y += 24;
        }
        r.y += 4;
        rep_line(&r, "MOST USED PART IN EACH SLOT, AND ITS SHARE");
        rep_line(&r, "OF THE FIGHTING TIME (+N: OTHER PARTS USED).");
        break;
    }
    }
    (void)s;
    ui_footer(hud_w, "LEFT/RIGHT PAGE   B BACK", NULL);
}

static void draw_build(ai_pilot_ui *ui, float hud_w, float lx, float w, float tx) {
    char line[96];
    float y = 60;
    SDL_snprintf(line, sizeof line, "%s", E.b.ac_name[0] ? E.b.ac_name : "AI BUILD");
    acr_hud_text_size(tx, y, line, 14, UI_HILITE, 255);
    text_right(lx + w - 22, y + 2, "FIGHTS WITH IT", 11, UI_WHITE);
    y += 26;
    for (int o = 0; o <= ACR_GEN1_SLOT_COUNT; ++o) {
        const int on = ui->sub == o;
        if (o == ACR_GEN1_SLOT_COUNT) y += 6;
        if (on) ui_select(tx - 8, y - 4, w - 28, 20);
        if (o == ACR_GEN1_SLOT_COUNT) {   /* BEST FIT */
            acr_hud_text_size(tx, y, "BEST FIT", 13, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
            text_right(lx + w - 22, y + 1, "THE PARTS YOU FIGHT WITH MOST", 11, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4);
            y += 22;
            break;
        }
        const int k = k_show[o], p = E.b.fitted[k];
        const int conf = p == ACR_GEN1_NO_PART ? -1 : acr_gen1_trainer_confidence(&g_parts, k, p);
        acr_hud_text_size(tx, y, k_slot_name[k], 12, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        const char *nm = part_name(k, p);
        if (on) SDL_snprintf(line, sizeof line, "< %s >", nm);
        else SDL_snprintf(line, sizeof line, "  %s", nm);
        if (conf == 1) acr_hud_text_size(tx + 124, y, line, 12, AIP_AMBER, 255);
        else if (conf < 0) acr_hud_text_size(tx + 124, y, line, 12, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        else acr_hud_text_size(tx + 124, y, line, 12, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        if (conf >= 0 && p < ACR_GEN1_PART_MAX) {
            SDL_snprintf(line, sizeof line, "%u FIGHT%s", (unsigned)g_parts.fights[k][p], g_parts.fights[k][p] == 1 ? "" : "S");
            if (conf == 1) text_right(lx + w - 22, y + 1, line, 11, AIP_AMBER);
            else text_right(lx + w - 22, y + 1, line, 11, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4);
        }
        y += 22;
    }
    y += 4;
    const char *fault = build_fault(&E.b);
    if (fault) acr_hud_text_size(tx, y, fault, 12, UI_BAD, 255);
    else acr_hud_text_size(tx, y, "PASSES VS START.", 12, UI_GOOD, 255);
    y += 20;
    acr_hud_text_size(tx, y, "ONLY PARTS YOUR PILOT HAS DATA FOR.", 11, UI_WHITE, 255);
    y += 16;
    acr_hud_text_size(tx, y, "AMBER: LITTLE DATA ON THAT PART SO FAR.", 11, AIP_AMBER, 255);
    ui_footer(hud_w, ui->sub == ACR_GEN1_SLOT_COUNT ? "UP/DOWN SLOT   A BEST FIT   B KEEP AND BACK" : "UP/DOWN SLOT   LEFT/RIGHT PART   B KEEP AND BACK",
              ui->msg);
}

static void date_of(int64_t when, char out[16]) {
    SDL_DateTime d;
    if (when > 0 && SDL_TimeToDateTime((SDL_Time)when * SDL_NS_PER_SECOND, &d, true))
        SDL_snprintf(out, 16, "%04d-%02d-%02d", d.year, d.month, d.day);
    else SDL_strlcpy(out, "", 16);
}

static void draw_spar(ai_pilot_ui *ui, const store *s, float hud_w, float lx, float w, float tx) {
    char line[96];
    const acr_gen1_pilot *p;
    const acr_gen1_saved_build *b;
    int fights = 0;
    if (!spar_foe(s, &p, &b, &fights)) { ui_footer(hud_w, "B BACK", "SPAR NEEDS THE TRAINED PILOT."); return; }
    float y = 64;
    /* row 0: which pilot */
    {
        const int on = ui->sub == 0;
        if (on) ui_select(tx - 8, y - 5, w - 28, 23);
        acr_hud_text_size(tx, y, "OPPONENT", 12, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        if (g_spar_foe) {
            char d[16];
            date_of(s->snaps[g_spar_foe - 1].when, d);
            SDL_snprintf(line, sizeof line, "< SNAPSHOT: %d FIGHTS %s >", fights, d);
        } else SDL_snprintf(line, sizeof line, "< YOUR PILOT NOW: %d FIGHTS >", fights);
        acr_hud_text_size(tx + 112, y, line, 12, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        y += 30;
    }
    SDL_snprintf(line, sizeof line, "YOU:  %s / %s", g_look ? g_look->ac_name : "?", g_look ? g_look->pilot_name : "?");
    acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
    y += 20;
    SDL_snprintf(line, sizeof line, "VS:   %s / AI PILOT", b->ac_name[0] ? b->ac_name : "AI BUILD");
    acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
    y += 28;
    /* row 1: the stage */
    {
        const int on = ui->sub == 1, n = stage_count();
        if (g_spar_stage < 0 || g_spar_stage >= n) g_spar_stage = 0;
        if (on) ui_select(tx - 8, y - 5, 80, 23);
        acr_hud_text_size(tx, y, "STAGE", 12, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        if (n) acr_hud_text_size(tx, y + 22, stage_list_name(stage_at(g_spar_stage)), 12, UI_WHITE, 255);
        const float pvw = 256, pvh = 144;
        stage_list_pick_draw(n ? stage_at(g_spar_stage) : 0, g_spar_stage, n, lx + w - 22 - pvw, y, pvw, pvh, on);
        y += pvh + 36;
    }
    /* row 2: FIGHT */
    {
        const int on = ui->sub == 2;
        const float bw = 200, bh = 32, bx = hud_w * 0.5f - bw * 0.5f;
        const char *why = spar_fault(s);
        if (on) ui_select(bx, y, bw, bh);
        else acr_hud_rect(bx, y, bw, bh, 0x8f, 0x8a, 0x80, 255, 0);
        const float ts = 14;
        const uint8_t r = on ? 0xff : why ? 0x5a : 0xe4, g = on ? 0xec : why ? 0x58 : 0xe0, bb = on ? 0xc8 : why ? 0x54 : 0xd4;
        acr_hud_text_size(bx + bw * 0.5f - 5 * ts * 0.5f, y + (bh - ts) * 0.5f, "FIGHT", ts, r, g, bb, 255);
        y += bh + 10;
        acr_hud_text_size(tx, y, "NOT RECORDED, NOT BOOKED: JUST PRACTICE.", 11, UI_WHITE, 255);
        if (why && !ui->msg[0]) acr_hud_text_size(tx, y + 16, why, 11, UI_BAD, 255);
    }
    ui_footer(hud_w, "UP/DOWN CHOOSE   LEFT/RIGHT CHANGE   A FIGHT   B BACK", ui->msg);
}

static void draw_data(ai_pilot_ui *ui, const store *s, float hud_w, float lx, float w, float tx) {
    char line[128];
    rep r = { tx, w - 44, 62 };
    SDL_snprintf(line, sizeof line, "FIGHTS COUNTED: %d", s ? s->fights : 0);
    rep_line(&r, line);
    SDL_snprintf(line, sizeof line, "SUMMARIES KEPT: %d OF THE NEWEST %d", V.fights, AIP_KEEP);
    rep_line(&r, line);
    if (s && s->has_pilot) SDL_snprintf(line, sizeof line, "PILOT: FITTED FROM %d FIGHTS", s->pilot_fights);
    else SDL_snprintf(line, sizeof line, "PILOT: NOT FITTED YET (%d FIGHTS)", AIP_TRAIN_FIGHTS);
    rep_line(&r, line);
    rep_line(&r, s && s->state == AIP_ON ? "RECORDING: ON" : "RECORDING: OFF (SYSTEM > AI PILOT TRAINING)");
    acr_hud_text_size(r.x, r.y, "ALL OF IT STAYS ON THIS DEVICE.", 11, UI_WHITE, 255);
    r.y += 18;
    rep_head(&r, "SNAPSHOTS: THE PILOT AT EVERY 10TH FIGHT");
    if (!s || !s->nsnap) rep_line(&r, "NONE YET.");
    for (int i = s ? s->nsnap - 1 : -1; i >= 0; --i) {   /* newest first */
        const snap *sn = &s->snaps[i];
        char d[16];
        date_of(sn->when, d);
        SDL_snprintf(line, sizeof line, "%3d FIGHTS  %-10s  %s", sn->fights, d, sn->build.ac_name[0] ? sn->build.ac_name : "NO NAME");
        rep_line(&r, line);
    }
    acr_hud_text_size(r.x, r.y, "SPAR CAN FLY A SNAPSHOT AGAINST YOU.", 11, UI_WHITE, 255);
    /* RESET AI PILOT */
    const float by = 382, bw = 240, bh = 30, bx = hud_w * 0.5f - bw * 0.5f;
    ui_select(bx, by, bw, bh);
    acr_hud_text_size(bx + bw * 0.5f - 14 * 13 * 0.5f, by + (bh - 13) * 0.5f, "RESET AI PILOT", 13, UI_HILITE, 255);
    if (ui->confirm) {
        const float pw = 460, ph = 210, px = hud_w * 0.5f - pw * 0.5f, py = 130;
        ui_popup(px, py, pw, ph);
        acr_hud_text_size(px + 20, py + 16, "RESET AI PILOT?", 14, UI_HILITE, 255);
        float yy = para(px + 20, py + 42, 12, 34, "DELETES EVERY RECORDED FIGHT, THE PILOT, ITS AI BUILD AND THE SNAPSHOTS. THIS CANNOT BE UNDONE.", UI_WHITE);
        para(px + 20, yy + 6, 12, 35, "YOUR COMMUNITY ARENA ENTRY STAYS. RECORDING STAYS AS IT IS.", UI_HILITE);
        for (int k = 0; k < 2; ++k) {
            const float qw = 120, qh = 28, qx = hud_w * 0.5f + (k ? 16 : -16 - qw), qy = py + ph - qh - 16;
            const int on = ui->confirm == k + 1;
            if (on) ui_select(qx, qy, qw, qh);
            else acr_hud_rect(qx, qy, qw, qh, 0x8f, 0x8a, 0x80, 255, 0);
            const char *t = k ? "YES" : "NO";
            acr_hud_text_size(qx + qw * 0.5f - (float)SDL_strlen(t) * 6.5f, qy + 7, t, 13, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        }
        ui_footer(hud_w, "LEFT/RIGHT CHOOSE   A ANSWER   B NO", NULL);
        return;
    }
    (void)lx;
    ui_footer(hud_w, "A RESET AI PILOT   B BACK", ui->msg);
}

void ai_pilot_draw(ai_pilot_ui *ui, float hud_w) {
    const float w = 560, lx = hud_w * 0.5f - w * 0.5f, tx = lx + 22;
    const store *s = cur();
    const int state = s ? s->state : AIP_UNASKED;
    static const char *const k_page[] = { NULL, "PILOT REPORT", "AI BUILD", "SPAR", "DATA" };
    ui_back(hud_w);
    if (state == AIP_UNASKED || ui->page == AIP_PAGE_MAIN) ui_header(hud_w, "GARAGE", "AI PILOT", NULL);
    else ui_header(hud_w, "AI PILOT", k_page[ui->page], NULL);
    ui_panel(lx, UI_TOP + 4, w, UI_BOTTOM - UI_TOP - 12);
    if (state == AIP_UNASKED) { draw_optin(ui, hud_w, tx); return; }
    switch (ui->page) {
    case AIP_PAGE_REPORT: draw_report(ui, s, hud_w, lx, w, tx); break;
    case AIP_PAGE_BUILD: draw_build(ui, hud_w, lx, w, tx); break;
    case AIP_PAGE_SPAR: draw_spar(ui, s, hud_w, lx, w, tx); break;
    case AIP_PAGE_DATA: draw_data(ui, s, hud_w, lx, w, tx); break;
    default: draw_main(ui, s, hud_w, lx, w, tx); break;
    }
}
