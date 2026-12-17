/* GARAGE > AI PILOT's pages (AI pilot training, steps 3 and 4; ai_pilot.h).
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
static acr_gen1_profile_pick g_samples[ACR_GEN1_PROFILE_SAMPLES];   /* PROFILE TEXT (the fitted pilot's) */
static int g_have_samples;

/* Which sample the save's pick is (0..2): none picked is sample 1 (the
 * default); a pick that is none of them now (the pilot was fitted again
 * and its samples changed) is -1, and sample 1 stands until the player
 * picks again (docs/AI-PILOT.md). */
static int picked(const store *s) {
    if (!s || !s->pick.n) return 0;
    for (int i = 0; i < ACR_GEN1_PROFILE_SAMPLES; ++i)
        if (g_samples[i].n == s->pick.n && !SDL_memcmp(g_samples[i].phrase, s->pick.phrase, sizeof s->pick.phrase[0] * s->pick.n))
            return i;
    return -1;
}
static const acr_gen1_profile_pick *in_use(const store *s) {
    const int k = picked(s);
    return &g_samples[k < 0 ? 0 : k];
}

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
    g_have_samples = s->has_pilot;
    if (g_have_samples) acr_gen1_profile_samples(&s->pilot, g_samples);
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
 * caterpillars...). The options are placed afterwards from the fights
 * (auto_options). 0: the rules refuse the part with the rest. */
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
static int g_spar_stage = -1;

/* The stages offered: the fight list this import has, and for SPAR (`s`
 * the player's store) only those the pilot has fight data for
 * (pilot_stages; none known = all). s NULL: no filter (a Raven's test). */
static int stage_usable(store *s, int id) {
    if (!stage_list_have(g_import, id)) return 0;
    const int n = pilot_stages(s);
    return acr_gen1_arena_stage_ok(s ? s->stage : NULL, n, id);
}
static int stage_count_for(store *s) {
    int n = 0;
    for (int i = 0; i < STAGE_LIST_FIGHT_N; ++i) if (stage_usable(s, stage_list_fight[i])) ++n;
    return n;
}
static int stage_at_for(store *s, int pos) {   /* the pos-th stage offered */
    for (int i = 0, n = 0; i < STAGE_LIST_FIGHT_N; ++i)
        if (stage_usable(s, stage_list_fight[i]) && n++ == pos) return stage_list_fight[i];
    return 0;
}
static int stage_count(void) { return stage_count_for(NULL); }
static int stage_at(int pos) { return stage_at_for(NULL, pos); }

/* The opponent SPAR flies: the pilot as it is now and its AI build. */
static int spar_foe(const store *s, const acr_gen1_pilot **p, const acr_gen1_saved_build **b, int *fights) {
    if (!s || !s->has_pilot || !s->has_build) return 0;
    *p = &s->pilot; *b = &s->build; *fights = s->pilot_fights;
    return 1;
}

/* Why SPAR can't start (NULL: it can). */
static const char *spar_fault(const store *s) {
    const acr_gen1_pilot *p;
    const acr_gen1_saved_build *b;
    int fights;
    if (!spar_foe(s, &p, &b, &fights)) return "SPAR NEEDS THE TRAINED PILOT (10 FIGHTS).";
    if (!stage_count()) return "THIS IMPORT HAS NO FIGHT STAGES.";
    if (!stage_count_for((store *)s)) return "NO STAGE HERE THE PILOT HAS FOUGHT ON.";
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
    if (g_spar_stage < 0 || g_spar_stage >= stage_count_for((store *)s)) g_spar_stage = 0;
    g->stage = stage_at_for((store *)s, g_spar_stage);
    SDL_snprintf(g->name[0], sizeof g->name[0], "%s / %s", g_look->ac_name, g_look->pilot_name);
    SDL_snprintf(g->name[1], sizeof g->name[1], "%s / AI PILOT", b->ac_name[0] ? b->ac_name : "AI BUILD");
    g_spar_opts = (uint16_t)(b->options & ~(1u << ACR_GEN1_OPTION_MODERN_BIT));
    SDL_memcpy(g_spar_paint, b->paint, sizeof g_spar_paint);
    SDL_Log("ai pilot: spar on stage %d against the pilot (fitted from %d fights)", g->stage, fights);
    return 1;
}

const struct rogue_fight *ai_pilot_spar_fight(void) { return &g_spar; }
uint16_t ai_pilot_spar_options(void) { return g_spar_opts; }
void ai_pilot_spar_paint(uint8_t out[4][4][3]) { SDL_memcpy(out, g_spar_paint, sizeof g_spar_paint); }

void ai_pilot_spar_over(ai_pilot_ui *ui, int result) {
    SDL_Log("ai pilot: spar over (%s)", result == 1 ? "you won" : result == 2 ? "the pilot won" : "a draw");
    if (!ui) return;
    ui->page = AIP_PAGE_SPAR;
    ui->sub = 1;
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
    SDL_Log("ai pilot: RESET AI PILOT for %s (%d fights deleted)", s->save, s->fights);
    SDL_free(s->text);
    s->text = NULL;
    s->len = 0;
    s->fights = s->seq = 0;
    s->has_pilot = s->has_build = s->pilot_fights = 0;
    SDL_zero(s->pilot);
    SDL_zero(s->build);
    s->ready_seen = 0;
    SDL_zero(s->pick);   /* the profile pick goes with the pilot; `submitted` stays (so does the entry) */
    store_save(s);   /* the answer stays as it was: recording stays on */
}

/* ---- opening, input ---- */

static int row_open(const store *s, int row) {   /* the main page's list: 1 the page opens */
    switch (row) {
    case 0: return V.fights > 0;                              /* PILOT REPORT */
    case 5: return 1;                                         /* DATA */
    default: return s && s->has_pilot && s->has_build;        /* AI BUILD, PROFILE TEXT, SPAR, SUBMIT */
    }
}
static const char *row_why(int row) {
    return row ? "AFTER 10 FIGHTS." : "NO FIGHTS RECORDED YET.";
}
#define AIP_ROWS 6

void ai_pilot_open(ai_pilot_ui *ui, const acr_gen1_hangar *h) {
    SDL_zerop(ui);
    ui->choice = 0;   /* OPT IN highlighted */
    g_look = h;
    store *s = cur();
    /* a save that reached its 10 fights before the analyzer came: fit now */
    if (s && s->fights >= AIP_TRAIN_FIGHTS && (!s->has_pilot || s->pilot_fights != s->fights) && s->state != AIP_DECLINED) {
        refit(s, h);
        store_save(s);
    }
    if (s && s->has_pilot && !s->ready_seen && s->state != AIP_DECLINED) { s->ready_seen = 1; store_save(s); }   /* the glow goes */
    tally(s);
    if (s && s->has_build && s->has_pilot) {   /* an AI build from before the options were automatic: placed now */
        acr_gen1_saved_build b = s->build;
        auto_options(&b, &g_parts);
        if (b.options != s->build.options) {
            SDL_Log("ai pilot: option parts placed from the fights for %s (%04x -> %04x)", s->save, s->build.options, b.options);
            s->build.options = b.options;
            refit(s, NULL);
            store_save(s);
            tally(s);
        }
    }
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
    case 2: {
        ui->page = AIP_PAGE_PROFILE;
        const int k = picked(s);
        ui->sub = k < 0 ? 0 : k;
        if (k < 0) SDL_strlcpy(ui->msg, "THE PILOT LEARNED MORE: NEW SAMPLES. PICK AGAIN.", sizeof ui->msg);
        break;
    }
    case 3: ui->page = AIP_PAGE_SPAR; ui->sub = 1; break;
    case 4: ui->page = AIP_PAGE_SUBMIT; ui->confirm = 0; break;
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
        auto_options(&E.b, &g_parts);   /* (a new core can hold more or fewer) */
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
            auto_options(&b, &g_parts);
            E.b = b;
            E.changed = 1;
            SDL_strlcpy(ui->msg, "BEST FIT: THE PARTS YOU FIGHT WITH MOST.", sizeof ui->msg);
            sfx_ui(SFX_UI_OK);
        } else { SDL_strlcpy(ui->msg, "NO AC FROM YOUR FIGHTS PASSES VS START.", sizeof ui->msg); sfx_ui(SFX_UI_BACK); }
    }
    return AIP_STAY;
}

static int input_spar(ai_pilot_ui *ui, store *s, garage_action a) {
    if (a == GA_UP || a == GA_DOWN) { ui->sub ^= 1; sfx_ui(SFX_UI_CURSOR); return AIP_STAY; }   /* STAGE, FIGHT */
    if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); ui->page = AIP_PAGE_MAIN; ui->msg[0] = 0; return AIP_STAY; }
    if ((a == GA_LEFT || a == GA_RIGHT) && ui->sub == 0) {
        const int n = stage_count_for(s);
        if (n) g_spar_stage = ((g_spar_stage < 0 ? 0 : g_spar_stage) + (a == GA_RIGHT ? 1 : -1) + n) % n;
        ui->msg[0] = 0;
        sfx_ui(SFX_UI_CURSOR);
        return AIP_STAY;
    }
    if (a == GA_OK && ui->sub == 1) {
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

/* ---- PROFILE TEXT (step 4) ---- */

static int input_profile(ai_pilot_ui *ui, store *s, garage_action a) {
    if (a == GA_UP || a == GA_DOWN) {
        ui->sub = (ui->sub + (a == GA_DOWN ? 1 : ACR_GEN1_PROFILE_SAMPLES - 1)) % ACR_GEN1_PROFILE_SAMPLES;
        ui->msg[0] = 0;
        sfx_ui(SFX_UI_CURSOR);
        return AIP_STAY;
    }
    if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); ui->page = AIP_PAGE_MAIN; ui->msg[0] = 0; return AIP_STAY; }
    if (a == GA_OK && g_have_samples) {
        s->pick = g_samples[ui->sub];
        store_save(s);
        SDL_Log("ai pilot: profile text sample %d picked for %s", ui->sub + 1, s->save);
        SDL_snprintf(ui->msg, sizeof ui->msg, "SAMPLE %d PICKED: IT GOES WITH YOUR NEXT %s.", ui->sub + 1,
                     s->submitted ? "UPDATE" : "SUBMIT");
        sfx_ui(SFX_UI_OK);
    }
    return AIP_STAY;
}

/* ---- SUBMIT (step 4): the AI pilot to the Community Arena ----
 * One entry per player (the relay replaces the older one); no share code
 * (owner, 2026-12-03). It carries the AI build with the pilot and AC names
 * from the player's garage (so a name the relay refuses can be changed with
 * GARAGE's RENAME), the fitted pilot, the fight count and the profile text
 * in use (docs/AI-PILOT.md, acr_gen1_community.h). */

static const char *look_pilot(void) { return g_look && g_look->pilot_name[0] ? g_look->pilot_name : "RAVEN"; }
static const char *look_ac(void) { return g_look && g_look->ac_name[0] ? g_look->ac_name : "AC"; }
static const char *look_emblem(void) { return g_look ? g_look->emblem : ""; }

static const char *submit_fault(const store *s) {
    if (!s || !s->has_pilot || !s->has_build || !g_have_samples) return "SUBMIT NEEDS THE TRAINED PILOT (10 FIGHTS).";
    if (s->pilot_fights < ACR_GEN1_ARENA_MIN_FIGHTS) return "SUBMIT NEEDS THE TRAINED PILOT (10 FIGHTS).";
    if (!relay_url()[0]) return "THIS BUILD OF THE GAME HAS NO SERVER.";
    const char *bf = build_fault(&s->build);
    if (bf) {
        static char m[96];
        SDL_snprintf(m, sizeof m, "AI BUILD: %s", bf);
        return m;
    }
    return NULL;
}

/* The player id: the save's (shared builds use it too), else the one this
 * file kept from an earlier submit (the save may not have been saved since),
 * else a new one, given to the save as well. */
static const char *submit_player(store *s) {
    char *id = g_player_id ? g_player_id() : NULL;
    if (id && id[0]) SDL_strlcpy(s->player, id, sizeof s->player);
    else {
        if (!s->player[0])
            SDL_snprintf(s->player, sizeof s->player, "%08x%08x", (unsigned)SDL_rand_bits(),
                         (unsigned)(SDL_rand_bits() ^ (Uint32)SDL_GetTicks()));
        if (id) {
            SDL_strlcpy(id, s->player, ACR_GEN1_PLAYER_ID + 1);
            if (g_player_changed) g_player_changed();
        }
    }
    return s->player;
}

static void submit_start(ai_pilot_ui *ui, store *s) {
    static acr_gen1_arena_entry e;
    SDL_zero(e);
    /* the AI build takes the garage's names (and keeps them: ITS AC shows what the arena shows) */
    SDL_strlcpy(s->build.pilot_name, look_pilot(), sizeof s->build.pilot_name);
    SDL_strlcpy(s->build.ac_name, look_ac(), sizeof s->build.ac_name);
    e.b = s->build;
    e.pilot = s->pilot;
    e.fights = (uint16_t)(s->pilot_fights > 65535 ? 65535 : s->pilot_fights);
    e.rules = ACR_REPLAY_RULES;
    e.phrase_format = ACR_GEN1_ARENA_PHRASE_FORMAT;
    const acr_gen1_profile_pick *pk = in_use(s);
    e.phrases = pk->n;
    SDL_memcpy(e.phrase, pk->phrase, sizeof e.phrase);
    e.nstage = (uint8_t)pilot_stages(s);   /* challengers get only these (2026-12-05) */
    SDL_memcpy(e.stage, s->stage, sizeof e.stage);
    /* Ghost pilots (2026-12-16): the garage's emblem goes with it, and a
     * picture of the player's own ("u:...", only this PC has it) goes as
     * the picture itself, so other players see it on the ghost. Disc
     * emblems go by name only (never disc data on the relay). */
    SDL_strlcpy(s->build.emblem, look_emblem(), sizeof s->build.emblem);
    e.b = s->build;
    static uint8_t wire[ACR_EMBLEM_WIRE_MAX];
    static char b64[ACR_EMBLEM_WIRE_B64_MAX];
    b64[0] = 0;
    if (!SDL_strncmp(e.b.emblem, "u:", 2)) {
        const int wn = emblem_wire_of(e.b.emblem, wire, (int)sizeof wire);
        if (wn > 0 && acr_emblem_wire_b64_encode(wire, wn, b64, (int)sizeof b64) > 0) e.emblem_b64 = b64;
        else e.b.emblem[0] = 0;   /* the picture is gone from this PC: no emblem */
    }
    static char text[12288 + ACR_EMBLEM_WIRE_B64_MAX];
    const size_t n = acr_gen1_arena_entry_write(&e, submit_player(s), text, sizeof text);
    store_save(s);
    if (!n || n >= sizeof text) { SDL_strlcpy(ui->msg, "COULDN'T WRITE THE ENTRY.", sizeof ui->msg); return; }
    ui->req = relay_start("POST", "/v1/arena", text, NULL);
    SDL_strlcpy(ui->msg, ui->req ? "SENDING..." : "COULDN'T START THE CONNECTION.", sizeof ui->msg);
    SDL_Log("ai pilot: submitting to the Community Arena for %s (%d fights, %d profile lines, %d stages, emblem %s%s)", s->save, e.fights,
            e.phrases, e.nstage, e.b.emblem[0] ? e.b.emblem : "none", e.emblem_b64 ? " as a picture" : "");
}

/* Each frame on the page: the relay's answer. */
static void submit_poll(ai_pilot_ui *ui, store *s) {
    int status;
    const char *body;
    if (!ui->req || !relay_done((relay_req *)ui->req, &status, &body)) return;
    if (status == 200 && s) {
        char again[4];
        relay_value(body, "replaced", again, sizeof again);
        char code[24];
        relay_value(body, "code", code, sizeof code);
        if (code[0]) arena_comm_mine_add(code);   /* live rankings: its moves come as mail */
        s->submitted = 1;
        store_save(s);
        SDL_strlcpy(ui->msg, again[0] == '1' ? "UPDATED: YOUR COMMUNITY ARENA ENTRY WAS REPLACED."
                                            : "SENT: YOUR AI PILOT JOINS THE COMMUNITY ARENA.", sizeof ui->msg);
        SDL_Log("ai pilot: submitted for %s (%s)", s->save, again[0] == '1' ? "replaced the older entry" : "a new entry");
        sfx_ui(SFX_UI_OK);
    } else {
        char why[48];
        relay_value(body, "error", why, sizeof why);   /* the relay's reason, if it gave one */
        for (char *c = why; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
        if (status == 429) SDL_strlcpy(ui->msg, "TOO MANY UPLOADS TODAY. TRY TOMORROW.", sizeof ui->msg);
        else if (status == 403 && SDL_strstr(why, "NAME NOT ALLOWED"))
            SDL_strlcpy(ui->msg, "A NAME ISN'T ALLOWED: RENAME IN THE GARAGE, THEN SUBMIT.", sizeof ui->msg);
        else if (status == 403 && SDL_strstr(why, "UPLOADS BLOCKED")) SDL_strlcpy(ui->msg, "UPLOADS FROM THIS SAVE ARE BLOCKED.", sizeof ui->msg);
        else if (status == 0) SDL_strlcpy(ui->msg, "COULDN'T REACH THE SERVER.", sizeof ui->msg);
        else SDL_snprintf(ui->msg, sizeof ui->msg, "THE SERVER REFUSED IT (%d%s%s).", status, why[0] ? ": " : "", why);
        SDL_Log("ai pilot: submit refused, status %d: %.200s", status, body ? body : "");
        sfx_ui(SFX_UI_BACK);
    }
    relay_free((relay_req *)ui->req);
    ui->req = NULL;
}

static int input_submit(ai_pilot_ui *ui, store *s, garage_action a) {
    if (ui->req) return AIP_STAY;   /* sending: wait for the answer */
    if (ui->confirm) {   /* SEND YOUR AI PILOT?  NO / YES */
        if (a == GA_LEFT || a == GA_RIGHT || a == GA_UP || a == GA_DOWN) { ui->confirm = ui->confirm == 1 ? 2 : 1; sfx_ui(SFX_UI_CURSOR); }
        else if (a == GA_CANCEL || (a == GA_OK && ui->confirm == 1)) { ui->confirm = 0; sfx_ui(SFX_UI_BACK); }
        else if (a == GA_OK) { ui->confirm = 0; sfx_ui(SFX_UI_OK); submit_start(ui, s); }
        return AIP_STAY;
    }
    if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); ui->page = AIP_PAGE_MAIN; ui->msg[0] = 0; return AIP_STAY; }
    if (a == GA_OK) {
        const char *why = submit_fault(s);
        if (why) { SDL_strlcpy(ui->msg, why, sizeof ui->msg); sfx_ui(SFX_UI_BACK); return AIP_STAY; }
        ui->msg[0] = 0;
        ui->confirm = 1;   /* the box opens on NO */
        sfx_ui(SFX_UI_OK);
    }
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
    case AIP_PAGE_PROFILE: return input_profile(ui, s, a);
    case AIP_PAGE_SUBMIT: return input_submit(ui, s, a);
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
    if (n > AIP_TRAIN_FIGHTS) SDL_snprintf(line, sizeof line, "TRAINED ON %d FIGHTS", n);   /* it keeps learning past 10 */
    else SDL_snprintf(line, sizeof line, "TRAINING %d / %d", shown, AIP_TRAIN_FIGHTS);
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
            text_right(lx + w - 22, y + 1, k ? "AFTER 10 FIGHTS" : "NO FIGHTS YET", 11, r, g, b);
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
    {
        int nopt = 0;
        for (int bit = 0; bit < ACR_GEN1_OPTION_MAX; ++bit) if (E.b.options & (1u << bit)) ++nopt;
        SDL_snprintf(line, sizeof line, "OPTION PARTS: %d, PLACED FROM YOUR FIGHTS.", nopt);
        acr_hud_text_size(tx, y, line, 11, UI_WHITE, 255);
    }
    y += 16;
    acr_hud_text_size(tx, y, "AMBER: LITTLE DATA ON THAT PART SO FAR.", 11, AIP_AMBER, 255);
    ui_footer(hud_w, ui->sub == ACR_GEN1_SLOT_COUNT ? "UP/DOWN SLOT   A BEST FIT   B KEEP AND BACK" : "UP/DOWN SLOT   LEFT/RIGHT PART   B KEEP AND BACK",
              ui->msg);
}

static void draw_spar(ai_pilot_ui *ui, const store *s, float hud_w, float lx, float w, float tx) {
    char line[96];
    const acr_gen1_pilot *p;
    const acr_gen1_saved_build *b;
    int fights = 0;
    if (!spar_foe(s, &p, &b, &fights)) { ui_footer(hud_w, "B BACK", "SPAR NEEDS THE TRAINED PILOT."); return; }
    float y = 64;
    SDL_snprintf(line, sizeof line, "YOUR AI PILOT, TRAINED ON %d FIGHT%s", fights, fights == 1 ? "" : "S");
    acr_hud_text_size(tx, y, line, 13, UI_HILITE, 255);
    y += 30;
    SDL_snprintf(line, sizeof line, "YOU:  %s / %s", g_look ? g_look->ac_name : "?", g_look ? g_look->pilot_name : "?");
    acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
    y += 20;
    SDL_snprintf(line, sizeof line, "VS:   %s / AI PILOT", b->ac_name[0] ? b->ac_name : "AI BUILD");
    acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
    y += 28;
    /* row 0: the stage */
    {
        store *ws = (store *)s;   /* (pilot_stages keeps its cache in the store) */
        const int on = ui->sub == 0, n = stage_count_for(ws);
        if (g_spar_stage < 0 || g_spar_stage >= n) g_spar_stage = 0;
        if (on) ui_select(tx - 8, y - 5, 80, 23);
        acr_hud_text_size(tx, y, "STAGE", 12, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        if (n) acr_hud_text_size(tx, y + 22, stage_list_name(stage_at_for(ws, g_spar_stage)), 12, UI_WHITE, 255);
        /* (2026-12-06 play-test: one dim line ran under the preview and was cut
         * off at 480p; now two white lines inside the left column) */
        if (pilot_stages(ws)) {
            acr_hud_text_size(tx, y + 46, "ONLY STAGES IT", 11, UI_WHITE, 255);
            acr_hud_text_size(tx, y + 62, "HAS FOUGHT ON.", 11, UI_WHITE, 255);
        }
        const float pvw = 256, pvh = 144;
        stage_list_pick_draw(n ? stage_at_for(ws, g_spar_stage) : 0, g_spar_stage, n, lx + w - 22 - pvw, y, pvw, pvh, on);
        y += pvh + 36;
    }
    /* row 1: FIGHT */
    {
        const int on = ui->sub == 1;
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
    rep_head(&r, "AFTER THE FIRST 10");
    rep_line(&r, "EVERY NEW COUNTED FIGHT IS RECORDED AND");
    rep_line(&r, "THE PILOT IS FITTED AGAIN. NEWER FIGHTS");
    rep_line(&r, "COUNT MORE; THE NEWEST 100 ARE KEPT.");
    /* RESET AI PILOT */
    const float by = 382, bw = 240, bh = 30, bx = hud_w * 0.5f - bw * 0.5f;
    ui_select(bx, by, bw, bh);
    acr_hud_text_size(bx + bw * 0.5f - 14 * 13 * 0.5f, by + (bh - 13) * 0.5f, "RESET AI PILOT", 13, UI_HILITE, 255);
    if (ui->confirm) {
        const float pw = 460, ph = 210, px = hud_w * 0.5f - pw * 0.5f, py = 130;
        ui_popup(px, py, pw, ph);
        acr_hud_text_size(px + 20, py + 16, "RESET AI PILOT?", 14, UI_HILITE, 255);
        float yy = para(px + 20, py + 42, 12, 34, "DELETES EVERY RECORDED FIGHT, THE PILOT AND ITS AI BUILD. THIS CANNOT BE UNDONE.", UI_WHITE);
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

/* A profile text as the arena shows it: ACR_GEN1_PROFILE_COLS columns,
 * ACR_GEN1_PROFILE_ROWS lines, the same word wrap (arena.c draw_wrapped),
 * so what the player picks is what the Community Arena's box shows. */
#define AIP_PT 15.0f                                 /* text size (the arena's is 16) */
#define AIP_PT_LH 19.0f                              /* line height */
#define AIP_PT_W (ACR_GEN1_PROFILE_COLS * AIP_PT + 20)
#define AIP_PT_H (ACR_GEN1_PROFILE_ROWS * AIP_PT_LH + 12)
static void profile_box(float x, float y, const char *text, int on) {
    if (on) ui_select(x, y, AIP_PT_W, AIP_PT_H);
    else acr_hud_rect(x, y, AIP_PT_W, AIP_PT_H, 0x8f, 0x8a, 0x80, 255, 0);
    const char *p = text;
    for (int r = 0; r < ACR_GEN1_PROFILE_ROWS && *p; ++r) {
        while (*p == ' ') ++p;
        int n = (int)SDL_strlen(p), cut = n;
        if (n > ACR_GEN1_PROFILE_COLS) {
            cut = ACR_GEN1_PROFILE_COLS;
            while (cut > 0 && p[cut] != ' ') --cut;
            if (cut == 0) cut = ACR_GEN1_PROFILE_COLS;
        }
        char line[64];
        SDL_snprintf(line, sizeof line, "%.*s", cut, p);
        acr_hud_text_size(x + 10, y + 8 + AIP_PT_LH * (float)r, line, AIP_PT, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        p += cut;
    }
}

static void draw_profile(ai_pilot_ui *ui, const store *s, float hud_w, float lx, float w, float tx) {
    acr_hud_text_size(tx, 60, "YOUR ARENA PROFILE TEXT", 13, UI_HILITE, 255);
    text_right(lx + w - 22, 62, "STRENGTHS ONLY", 11, UI_WHITE);
    if (!g_have_samples) { ui_footer(hud_w, "B BACK", "AFTER 10 FIGHTS."); return; }
    const int use = picked(s);
    float y = 84;
    for (int i = 0; i < ACR_GEN1_PROFILE_SAMPLES; ++i) {
        char num[4], t[160];
        SDL_snprintf(num, sizeof num, "%d", i + 1);
        const int mine = i == (use < 0 ? 0 : use);
        acr_hud_text_size(tx, y + 8, num, 16, mine ? 0x8c : 0xe4, mine ? 0xe0 : 0xe0, mine ? 0x9a : 0xd4, 255);
        if (mine) acr_hud_rect(tx + 1, y + 30, 12, 12, UI_GOOD, 255, 1);   /* the one in use */
        acr_gen1_profile_text(g_samples[i].phrase, g_samples[i].n, t, sizeof t);
        profile_box(tx + 30, y, t, ui->sub == i);
        y += AIP_PT_H + 8;
    }
    char line[96];
    if (use < 0 || !s->pick.n) SDL_snprintf(line, sizeof line, "IN USE: SAMPLE 1 (THE DEFAULT)");   /* (a changed pick: the footer says so) */
    else SDL_snprintf(line, sizeof line, "IN USE: SAMPLE %d", use + 1);
    acr_hud_text_size(tx, y + 2, line, 12, UI_GOOD, 255);
    acr_hud_text_size(tx, y + 22, "READ FROM HOW YOU FIGHT. IT CHANGES AS YOU PLAY.", 11, UI_WHITE, 255);
    ui_footer(hud_w, "UP/DOWN CHOOSE   A PICK   B BACK", ui->msg);
}

/* SUBMIT's stage line (2026-12-06 play-test): the stages a challenger will
 * be offered, as many names as fit in 46 characters, then "+N MORE". */
static void stages_line(char *out, size_t cap, store *s) {
    const int n = pilot_stages(s);
    if (!n) { SDL_snprintf(out, cap, "STAGES: ANY (NO STAGE DATA YET)"); return; }
    SDL_snprintf(out, cap, "STAGES: ");
    for (int i = 0; i < n; ++i) {
        const char *nm = stage_list_name(s->stage[i]);
        const size_t len = SDL_strlen(out), need = SDL_strlen(nm) + (i ? 2 : 0);
        const int left = n - i;
        /* room for this name, and for " +N MORE" after it unless it is the last */
        if (len + need + (left > 1 ? 9 : 0) > 46 && i) { SDL_snprintf(out + len, cap - len, " +%d MORE", left); return; }
        SDL_snprintf(out + len, cap - len, "%s%s", i ? ", " : "", nm);
    }
}

static void draw_submit(ai_pilot_ui *ui, const store *s, float hud_w, float lx, float w, float tx) {
    char line[128];
    (void)lx; (void)w;
    acr_hud_text_size(tx, 60, "TO THE COMMUNITY ARENA", 13, UI_HILITE, 255);
    if (!s || !s->has_pilot || !s->has_build || !g_have_samples) { ui_footer(hud_w, "B BACK", "AFTER 10 FIGHTS."); return; }
    float y = 88;
    SDL_snprintf(line, sizeof line, "PILOT  %s", look_pilot());
    acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
    y += 20;
    SDL_snprintf(line, sizeof line, "AC     %s", look_ac());
    acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
    y += 20;
    SDL_snprintf(line, sizeof line, "FLOWN BY YOUR AI PILOT (%d FIGHTS)", s->pilot_fights);
    acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
    y += 20;
    stages_line(line, sizeof line, (store *)s);   /* challengers get only these (PR #311) */
    acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
    y += 18;
    {   /* ghost pilots (2026-12-16): the emblem it carries */
        const char *em = look_emblem();
        if (!em[0]) SDL_strlcpy(line, "EMBLEM NONE", sizeof line);
        else if (!SDL_strncmp(em, "u:", 2)) SDL_strlcpy(line, "EMBLEM YOUR OWN PICTURE (SENT WITH IT)", sizeof line);
        else SDL_snprintf(line, sizeof line, "EMBLEM %.30s", em);
        acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
    }
    y += 22;
    {
        const int k = picked(s);
        SDL_snprintf(line, sizeof line, "PROFILE TEXT: SAMPLE %d%s", k < 0 ? 1 : k + 1, k < 0 || !s->pick.n ? " (THE DEFAULT)" : "");
        acr_hud_text_size(tx, y, line, 12, UI_HILITE, 255);
        y += 20;
        char t[160];
        const acr_gen1_profile_pick *pk = in_use(s);
        acr_gen1_profile_text(pk->phrase, pk->n, t, sizeof t);
        profile_box(tx, y, t, 0);
        y += AIP_PT_H + 10;
    }
    const char *bf = build_fault(&s->build);
    if (bf) SDL_snprintf(line, sizeof line, "AI BUILD: %s", bf);
    acr_hud_text_size(tx, y, bf ? line : "THE AI BUILD PASSES VS START.", 12, bf ? 0xff : 0x8c, bf ? 0x5a : 0xe0, bf ? 0x4e : 0x9a, 255);
    y += 20;
    para(tx, y, 11, 46, s->submitted ? "UPDATE REPLACES YOUR ENTRY. NAMES FROM YOUR GARAGE. NO SHARE CODE."
                                     : "ONE ENTRY PER PLAYER; A NEW SUBMIT REPLACES IT. NAMES FROM YOUR GARAGE. NO SHARE CODE.",
         UI_WHITE);
    {   /* the button */
        const float bw = 200, bh = 32, bx = hud_w * 0.5f - bw * 0.5f, by = 370;
        const char *t = s->submitted ? "UPDATE" : "SUBMIT";
        ui_select(bx, by, bw, bh);
        acr_hud_text_size(bx + bw * 0.5f - (float)SDL_strlen(t) * 7.0f, by + 9, t, 14, UI_HILITE, 255);
    }
    if (ui->confirm) {
        const float pw = 460, ph = 214, px = hud_w * 0.5f - pw * 0.5f, py = 130;
        ui_popup(px, py, pw, ph);
        acr_hud_text_size(px + 20, py + 16, "SEND YOUR AI PILOT?", 14, UI_HILITE, 255);
        float yy = para(px + 20, py + 42, 12, 34, "IT JOINS THE COMMUNITY ARENA FOR EVERYONE, WITH ITS AI BUILD, EMBLEM AND PROFILE TEXT.", UI_WHITE);
        para(px + 20, yy + 6, 12, 35, s->submitted ? "IT REPLACES YOUR EARLIER ENTRY." : "YOUR FIGHT DATA STAYS ON THIS DEVICE.", UI_HILITE);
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
    ui_footer(hud_w, ui->req ? "SENDING..." : s->submitted ? "A UPDATE   B BACK" : "A SUBMIT   B BACK", ui->msg);
}

void ai_pilot_draw(ai_pilot_ui *ui, float hud_w) {
    const float w = 560, lx = hud_w * 0.5f - w * 0.5f, tx = lx + 22;
    const store *s = cur();
    const int state = s ? s->state : AIP_UNASKED;
    static const char *const k_page[] = { NULL, "PILOT REPORT", "AI BUILD", "SPAR", "DATA", "PROFILE TEXT", "SUBMIT" };
    submit_poll(ui, (store *)s);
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
    case AIP_PAGE_PROFILE: draw_profile(ui, s, hud_w, lx, w, tx); break;
    case AIP_PAGE_SUBMIT: draw_submit(ui, s, hud_w, lx, w, tx); break;
    default: draw_main(ui, s, hud_w, lx, w, tx); break;
    }
}

/* ---- AC1 workbench: the Ravens' stores (ac1_workbench.c, ai_pilot.h) ---- */

static store *raven_store(const char *name) {
    if (!name || !name[0]) return NULL;
    char key[64];
    SDL_snprintf(key, sizeof key, RAVEN_PREFIX "%s", name);
    return get(key);
}

void ai_pilot_raven_fly(const char *name) {
    if (name && name[0]) SDL_snprintf(g_raven_key, sizeof g_raven_key, RAVEN_PREFIX "%s", name);
    else g_raven_key[0] = 0;
    SDL_Log("ac1 workbench: %s", g_raven_key[0] ? g_raven_key : "not flying as a Raven");
}

int ai_pilot_raven_get(const char *name, ai_pilot_raven *out) {
    SDL_zerop(out);
    store *s = raven_store(name);
    if (!s) return 0;
    out->fights = s->fights;
    out->has_build = s->has_build;
    if (s->has_build) out->build = s->build;
    out->has_pilot = s->has_pilot;
    out->pilot_fights = s->pilot_fights;
    if (s->has_pilot) out->pilot = s->pilot;
    else balanced(&out->pilot);
    out->summaries = s->text;
    out->summaries_len = s->len;
    return 1;
}

void ai_pilot_raven_set_build(const char *name, const acr_gen1_saved_build *b) {
    store *s = raven_store(name);
    if (!s || !b) return;
    s->build = *b;
    s->has_build = 1;
    refit_raven(s);   /* the habits go to this build's weapons */
    store_save(s);
}

void ai_pilot_raven_reset(const char *name) {
    store *s = raven_store(name);
    if (!s) return;
    SDL_Log("ac1 workbench: %s's recordings reset (%d fights deleted; the build stays)", name, s->fights);
    SDL_free(s->text);
    s->text = NULL;
    s->len = 0;
    s->fights = s->seq = 0;
    s->has_pilot = s->pilot_fights = 0;
    SDL_zero(s->pilot);
    store_save(s);
}

int ai_pilot_stage_count(void) { return stage_count(); }
int ai_pilot_stage_at(int pos) { return stage_at(pos); }

const char *ai_pilot_raven_spar(const char *name, const char *label, const acr_gen1_hangar *you, int stage_pos,
                                const struct acr_gen1_ai_profile *ai) {
    store *s = raven_store(name);
    if (!s || !s->has_build) return "SAVE AN AC FOR THIS RAVEN FIRST.";
    if (!stage_count()) return "THIS IMPORT HAS NO FIGHT STAGES.";
    static char m[96];
    if (you && g_cat) {
        acr_gen1_fit_numbers fn;
        const unsigned f = acr_gen1_garage_check(you, g_cat, &fn);
        if (f) {
            const char *t = acr_gen1_sortie_message(acr_gen1_sortie_from_fail(f));
            SDL_snprintf(m, sizeof m, "YOUR AC: %s", t ? t : "IT DOESN'T PASS VS START.");
            for (char *c = m; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
            return m;
        }
    }
    const char *bf = build_fault(&s->build);
    if (bf) { SDL_snprintf(m, sizeof m, "RAVEN'S AC: %s", bf); return m; }
    if (!you) return "NO GARAGE.";
    const acr_gen1_saved_build *b = &s->build;
    rogue_fight *g = &g_spar;
    SDL_zerop(g);
    for (int k = 0; k < SLOT_COUNT; ++k) {
        g->parts[0][k] = you->fitted[k];
        g->parts[1][k] = b->fitted[k];
    }
    SDL_memcpy(g->colours[0], you->colours, sizeof g->colours[0]);
    for (int c = 0; c < 4; ++c)
        for (int ch = 0; ch < 3; ++ch) {
            const int v = b->paint[ACR_GEN1_PAINT_CORE][c][ch];
            g->colours[1][c][ch] = (uint8_t)(v > 63 ? 63 : v);
        }
    /* as the AC1 arena will fly it: the hard brain with the Raven's pilot
     * (the balanced pilot until a fight is recorded) */
    acr_gen1_ai_preset(&g->ai, ACR_GEN1_AI_BALANCED);
    g->ai.brain = ACR_GEN1_BRAIN_UTILITY;
    if (s->has_pilot) g->ai.pilot = s->pilot;
    else balanced(&g->ai.pilot);
    g->ai.pilot.present = 1;
    if (ai) g->ai = *ai;   /* AC1 workbench: a Raven flown by MoA's AI (its arena opponent's own) */
    const int n = stage_count();
    g_spar_stage = stage_pos >= 0 && stage_pos < n ? stage_pos : 0;
    g->stage = stage_at(g_spar_stage);
    SDL_snprintf(g->name[0], sizeof g->name[0], "%s / %s", you->ac_name, you->pilot_name);
    SDL_snprintf(g->name[1], sizeof g->name[1], "%s", label && label[0] ? label : b->ac_name);
    g_spar_opts = (uint16_t)(b->options & ~(1u << ACR_GEN1_OPTION_MODERN_BIT));
    SDL_memcpy(g_spar_paint, b->paint, sizeof g_spar_paint);
    if (ai) SDL_Log("ac1 workbench: test fight against %s on stage %d (MoA's AI)", name, g->stage);
    else SDL_Log("ac1 workbench: test fight against %s on stage %d (pilot from %d fights)", name, g->stage, s->pilot_fights);
    return NULL;
}
