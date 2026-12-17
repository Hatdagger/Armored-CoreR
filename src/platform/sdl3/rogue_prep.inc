/* Rogue Arena's reworked screens (user, 2026-12-02; mockups in the project
 * doc claude/rogue-arena-rework.md), included by rogue.c.
 *
 * Three panes in ASSEMBLE's look on the plain monitor glass (the belt
 * pattern is gone): left your AC with its weapons, centre the menu, right
 * the next opponent. In co-op (2v2) the left pane splits for both players
 * and the right one for the pair.
 *
 * After a win: a "+n P" notice in the middle of the screen, then
 * PREPARATION (SHOP / GARAGE / STORAGE) until READY. The shop sells only
 * what came up as prizes (every win adds its prizes; the oldest drop when
 * it's full); what can't be afforded is greyed and struck through. Bought
 * parts go to storage, nothing is fitted or thrown away by itself. Storage
 * holds every spare part (in co-op shared by both players: either can fit
 * or sell any of them; the seller gets the P). Triangle compares the
 * highlighted part with the one fitted.
 *
 * A new attempt starts with a pick of 1 of 3 ACs (in co-op the same three
 * for both). How to go back: docs/CHANGELOG.md, 2026-12-02. */

/* ---- co-op's side of the shared storage (rogue_coop.inc) ---- */
static int coop_store_n(void);
static void coop_store_item(int n, int *cat, int *idx, int *owner, int *locked);
static int coop_store_fit(int n, acr_gen1_rogue_offer *o);
static int coop_store_equip(int n, int put);
static int coop_store_sell(int n);
static void coop_store_hold(int n);
static void coop_side_changed(void);
static int coop_borrow_who(void);
static const char *coop_owner_name(int p);

static rogue_part_drawer g_part_drawer;
void rogue_set_part_drawer(rogue_part_drawer fn) { g_part_drawer = fn; }

/* ---- text sizes: readable on a 240p CRT ---- */
#define T_BIG 12.0f
#define T_ROW 11.0f
#define T_SMALL 9.0f

static float spin(void) { return (float)(SDL_GetTicks() % 12000u) / 12000.0f * 6.2831853f; }

typedef struct { float x, y, w, h; } box;

/* The LADDER screen shows 20 of the 50 ranks at a time (the 480p rows of
 * the 19 + 1 ladder), scrolled with up / down; it opens with the player
 * five rows from the bottom. */
#define LADDER_ROWS (SLOTS < 20 ? SLOTS : 20)
static int ladder_clamp(int top) {
    return top < LADDER_ROWS - 1 ? LADDER_ROWS - 1 : top > SLOTS - 1 ? SLOTS - 1 : top;
}
static int ladder_top_for(int wins) { return ladder_clamp(wins + LADDER_ROWS - 5); }

static void three(float hud_w, box *l, box *c, box *r) {
    const crt_geo g = crt_get(hud_w);
    const float m = 8, gap = 6, top = g.cy + 8, h = g.ch - 16;
    const float inner = g.cw - 2 * m - 2 * gap;
    const float sw = inner * 0.31f, cw = inner - 2 * sw, x0 = g.cx + m;
    *l = (box){ x0, top, sw, h };
    *c = (box){ x0 + sw + gap, top, cw, h };
    *r = (box){ x0 + sw + gap + cw + gap, top, sw, h };
}

/* A pane with a title line: left label (steel) and right label (cream). */
static void pane(box b, const char *left, const char *right) {
    panel(b.x, b.y, b.w, b.h);
    if (left) text_at(b.x + 8, b.y + 7, left, T_SMALL, DIM);
    if (right) text_right(b.x + b.w - 8, b.y + 7, right, T_SMALL, WHITE);
    acr_hud_rect(b.x + 6, b.y + 20, b.w - 12, 1, 0x2f, 0x8a, 0x38, 255, 1);
}

/* A menu row: focus bar, text, a right-hand note; dim and struck through
 * for what can't be had. */
static void prow(box b, float y, const char *t, const char *note, int sel, int dim, int strike) {
    if (sel) crt_focus(b.x + 4, y - 4, b.w - 8, T_ROW + 7);
    const uint8_t r = sel ? 0xd8 : dim ? 0x3c : 0x7d, g = sel ? 0xff : dim ? 0x8c : 0xff, bb = sel ? 0xd8 : dim ? 0x42 : 0x7d;
    text_at(b.x + 10, y, t, T_ROW, r, g, bb);
    if (note) text_right(b.x + b.w - 10, y + 1, note, T_SMALL, r, g, bb);
    if (strike) acr_hud_rect(b.x + 8, y + T_ROW * 0.5f - 1, b.w - 16, 2, 0xff, 0x8a, 0x60, 200, 1);
}

/* ---- the parts as words ---- */

static int slot_of_cat(int cat, int nth) {
    for (int s = 0; s < SLOT_COUNT; ++s)
        if ((int)acr_gen1_slot_category((acr_gen1_slot)s) == cat && !nth--) return s;
    return -1;
}

/* The AC pane: model, name, P, then the weapons. `hl` marks slots that
 * would change (bit = slot), `parts` the build to show. */
static void ac_block(box b, const char *title, const char *right, const uint8_t fitted[SLOT_COUNT], const uint8_t colours[4][3],
                     uint32_t hl, int plus, int opts, int income, float model_h) {
    pane(b, title, right);
    int parts[SLOT_COUNT];
    for (int s = 0; s < SLOT_COUNT; ++s) parts[s] = fitted[s];
    draw_ac(parts, colours, b.x + 6, b.y + 24, b.w - 12, model_h, 1.15f, spin(), 0, 1.0f);
    static const struct { int slot; const char *label; } k_w[] = {
        { ACR_GEN1_SLOT_HAND, "R ARM" }, { ACR_GEN1_SLOT_BLADE, "L ARM" }, { ACR_GEN1_SLOT_BACK_L, "BACK L" },
        { ACR_GEN1_SLOT_BACK_R, "BACK R" },
    };
    float y = b.y + 28 + model_h;
    const int warms = is_warms(fitted[ACR_GEN1_SLOT_ARMS]);
    for (int i = 0; i < 4; ++i) {
        const int s = k_w[i].slot;
        const char *n = warms && (s == ACR_GEN1_SLOT_HAND || s == ACR_GEN1_SLOT_BLADE)
                      ? pname(ACR_GEN1_CAT_ARMS, fitted[ACR_GEN1_SLOT_ARMS]) : pname(acr_gen1_slot_category((acr_gen1_slot)s), fitted[s]);
        const int on = (hl >> s) & 1u;
        if (on) { text_at(b.x + 8, y, k_w[i].label, T_SMALL, AMBER); text_right(b.x + b.w - 8, y, n, T_SMALL, AMBER); }
        else { text_at(b.x + 8, y, k_w[i].label, T_SMALL, DIM); text_right(b.x + b.w - 8, y, n, T_SMALL, WHITE); }
        y += 13;
    }
    /* any other slot that changes (body parts, generator...) */
    for (int s = 0; s < SLOT_COUNT; ++s) {
        if (!((hl >> s) & 1u) || s == ACR_GEN1_SLOT_HAND || s == ACR_GEN1_SLOT_BLADE || s == ACR_GEN1_SLOT_BACK_L || s == ACR_GEN1_SLOT_BACK_R) continue;
        const int cat = acr_gen1_slot_category((acr_gen1_slot)s);
        text_at(b.x + 8, y, cat_label(cat), T_SMALL, AMBER);
        text_right(b.x + b.w - 8, y, pname(cat, fitted[s]), T_SMALL, AMBER);
        y += 13;
    }
    if (plus || opts || income) {
        char t[64];
        SDL_snprintf(t, sizeof t, "%s%s%s", plus ? "H+ " : "", opts ? "ALL OPT " : "", income ? "+P/WIN" : "");
        text_at(b.x + 8, y + 2, t, T_SMALL, GOOD);
    }
}

static void foe_block(box b, const char *title, const acr_gen1_rogue_foe *f, float model_h, int ghost) {
    char n[48];
    pane(b, title, NULL);
    (void)n;
    int parts[SLOT_COUNT];
    for (int s = 0; s < SLOT_COUNT; ++s) parts[s] = f->parts[s];
    draw_ac(parts, f->colours, b.x + 6, b.y + 24, b.w - 12, model_h, 1.15f, -spin(), 0, 1.0f);
    float y = b.y + 28 + model_h;
    text_at(b.x + 8, y, f->ac[0] ? f->ac : f->pilot, T_ROW, HILITE); y += 15;
    if (f->pilot[0] && f->ac[0]) { text_at(b.x + 8, y, f->pilot, T_SMALL, WHITE); y += 13; }
    {
        static const struct { int slot; const char *label; } k_w[] = {
            { ACR_GEN1_SLOT_HAND, "R ARM" }, { ACR_GEN1_SLOT_BLADE, "L ARM" }, { ACR_GEN1_SLOT_BACK_L, "BACK L" }, { ACR_GEN1_SLOT_BACK_R, "BACK R" },
        };
        const int warms = is_warms(f->parts[ACR_GEN1_SLOT_ARMS]);
        for (int i = 0; i < 4; ++i) {
            const int s = k_w[i].slot;
            const char *v = warms && i < 2 ? pname(ACR_GEN1_CAT_ARMS, f->parts[ACR_GEN1_SLOT_ARMS])
                                           : pname(acr_gen1_slot_category((acr_gen1_slot)s), f->parts[s]);
            text_at(b.x + 8, y, k_w[i].label, T_SMALL, DIM);
            text_right(b.x + b.w - 8, y, v, T_SMALL, WHITE);
            y += 13;
        }
    }
    if (f->ai.rebel || ghost) {
        SDL_snprintf(n, sizeof n, "%s%s", ghost ? "GHOST  " : "", f->ai.rebel ? "HUMAN PLUS" : "");
        text_at(b.x + 8, y, n, T_SMALL, BAD);
    }
}

/* ---- the preparation's lists ---- */

enum { TAB_SHOP, TAB_GARAGE, TAB_STORE, TAB_N };
static const char *const k_tab[TAB_N] = { "SHOP", "GARAGE", "REPO" };   /* REPOSITORY */

static void spares_refresh(void) {
    R.spare_n = acr_gen1_rogue_spares(&R.run, R.spare, (int)(sizeof R.spare / sizeof R.spare[0]));
}

static int store_n(void) {
    if (R.borrow) return coop_store_n();
    spares_refresh();
    return R.spare_n;
}

static void store_item(int n, int *cat, int *idx, int *owner, int *locked) {
    *owner = -1; *locked = 0;
    if (R.borrow) { coop_store_item(n, cat, idx, owner, locked); return; }
    *cat = R.spare[n][0]; *idx = R.spare[n][1];
}

static int store_fit(int n, acr_gen1_rogue_offer *o) {
    if (R.borrow) return coop_store_fit(n, o);
    const acr_gen1_rogue_world w = world();
    return acr_gen1_rogue_spare_fit(&R.run, &w, R.spare[n][0], R.spare[n][1], o);
}

static void changed(void) {
    if (R.borrow) coop_side_changed();
    else save_run();
}

/* Rows of the current tab: its items, then (SHOP) RE-ROLL, then READY. */
static int prep_items(void) {
    switch (R.tab) {
    case TAB_SHOP: return R.run.shop_n;
    case TAB_GARAGE: return 1;                       /* OPEN GARAGE */
    default: return store_n();
    }
}
static int prep_rows(void) { return prep_items() + (R.tab == TAB_SHOP) + 1; }
static int row_reroll(void) { return R.tab == TAB_SHOP ? R.run.shop_n : -1; }
static int row_ready(void) { return prep_rows() - 1; }

/* What the highlighted row is, as an offer (0 = none, an upgrade or a
 * command). `fit`: where it would go on the AC (preview). */
static int prep_offer(acr_gen1_rogue_offer *o, int *fits) {
    *fits = 0;
    SDL_zero(*o);
    const acr_gen1_rogue_world w = world();
    if (R.tab == TAB_SHOP && R.cur < R.run.shop_n) {
        acr_gen1_rogue_ware_offer(&R.run.shop[R.cur], o);
        if (o->kind == ACR_GEN1_OFFER_PART) {
            static acr_gen1_rogue t;                 /* as if bought */
            t = R.run;
            if (t.hangar.owned[o->cat][o->index] < ACR_GEN1_OWN_MAX) ++t.hangar.owned[o->cat][o->index];
            acr_gen1_rogue_offer f;
            *fits = acr_gen1_rogue_spare_fit(&t, &w, o->cat, o->index, &f);
            if (*fits) { o->nput = f.nput; SDL_memcpy(o->put_slot, f.put_slot, sizeof o->put_slot);
                         SDL_memcpy(o->put_fitted, f.put_fitted, sizeof o->put_fitted); SDL_memcpy(o->put_lost, f.put_lost, sizeof o->put_lost); }
        }
        return 1;
    }
    if (R.tab == TAB_STORE && R.cur < store_n()) {
        int cat, idx, owner, locked;
        store_item(R.cur, &cat, &idx, &owner, &locked);
        acr_gen1_rogue_offer f;
        *fits = store_fit(R.cur, &f);
        if (*fits) *o = f;
        o->kind = ACR_GEN1_OFFER_PART; o->cat = (uint8_t)cat; o->index = (uint8_t)idx;
        o->cost = (uint8_t)acr_gen1_rogue_sell_price(&w, cat, (unsigned)idx);
        return 1;
    }
    return 0;
}

static void prep_open(int tab) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue_restock(&R.run, &w);
    R.screen = RS_PREP;
    R.tab = tab;
    R.cur = 0;
    if (R.borrow) coop_store_hold(-1);
    changed();
}

/* ---- the next fight's opponent (solo) ---- */

static int hub_foe(acr_gen1_rogue_foe *f) { return next_foe(f); }

/* ---- input ---- */

enum { HB_NEXT, HB_PREP, HB_LADDER, HB_STAGE, HB_QUIT, HB_N };
enum { BR_FIGHT, BR_PREP, BR_SKIP };
static int bonus_rows(int ids[3]) {
    int n = 0;
    ids[n++] = BR_FIGHT;
    if (acr_gen1_rogue_prize_due(&R.run)) ids[n++] = BR_PREP;
    ids[n++] = BR_SKIP;
    return n;
}
static const char *const k_bonus_row[3] = { "FIGHT NOW", "PREPARE FIRST", "SKIP IT" };
enum { ASK_BUY, ASK_STORE, ASK_REROLL, ASK_SELL, ASK_SELL2 };

static rogue_command prep_input(garage_action a) {
    const acr_gen1_rogue_world w = world();
    switch (R.screen) {
    case RS_START: {
        if (a == GA_LEFT || a == GA_UP) R.cur = (R.cur + 2) % 3;
        else if (a == GA_RIGHT || a == GA_DOWN) R.cur = (R.cur + 1) % 3;
        else if (a == GA_CANCEL) { R.screen = RS_MENU; R.cur = 0; }
        else if (a == GA_OK) {
            if (acr_gen1_rogue_pick_start(&R.run, &w, R.cur)) { R.snd = SFX_UI_EQUIP; save_run(); to_hub(); }
            else say("THAT AC COULD NOT BE BUILT.");
        } else R.snd = -2;
        return RC_NONE;
    }
    case RS_HUB:
        R.cur = step(R.cur, HB_N, a);
        if (a == GA_CANCEL) { R.cur = HB_QUIT; return RC_NONE; }
        if (a != GA_OK) return RC_NONE;
        switch (R.cur) {
        case HB_NEXT:
            if (acr_gen1_rogue_check(&R.run, &R.cat)) { say("YOUR AC CAN'T SORTIE AS IT IS: CHECK THE GARAGE."); break; }
            if (!R.nstages) { say("RE-IMPORT YOUR DISC: NO STAGES FOUND."); break; }
            if (!prepare_fight()) { say("THE NEXT OPPONENT COULD NOT BE LOADED."); break; }
            vs_start();
            R.screen = RS_VS;
            break;
        case HB_PREP: prep_open(TAB_SHOP); break;
        case HB_LADDER: R.screen = RS_LADDER; R.cur = ladder_top_for(R.run.wins); break;
        case HB_STAGE:
            R.screen = RS_STAGES;
            R.cur = 0;
            for (int i = 0; i < R.nstages; ++i) if (stage_list_fight[R.stages[i]] == stage_now()) R.cur = i;
            break;
        default: save_run(); R.screen = RS_MENU; R.cur = 0; return RC_LEAVE;
        }
        return RC_NONE;
    case RS_LADDER:
        /* R.cur = the slot on the top row; up / down scroll a rank,
         * left / right a page. */
        if (a == GA_OK || a == GA_CANCEL) { R.screen = RS_HUB; R.cur = HB_LADDER; }
        else if (a == GA_UP || a == GA_DOWN || a == GA_LEFT || a == GA_RIGHT) {
            const int d = a == GA_UP ? 1 : a == GA_DOWN ? -1 : a == GA_RIGHT ? LADDER_ROWS : -LADDER_ROWS;
            const int t = ladder_clamp(R.cur + d);
            if (t == R.cur) R.snd = -2; else R.cur = t;
        } else R.snd = -2;
        return RC_NONE;
    case RS_NOTICE:
        if (a == GA_OK || a == GA_CANCEL) { R.notice_p = 0; to_hub(); }   /* a bonus round first, or PREPARATION */
        else R.snd = -2;
        return RC_NONE;
    case RS_BONUS: {
        /* The BONUS ROUND pop-up: FIGHT NOW, PREPARE FIRST (while the
         * win's preparation is still to do), SKIP IT. */
        int ids[3];
        const int n = bonus_rows(ids);
        R.cur = step(R.cur, n, a);
        if (a == GA_CANCEL) { R.cur = n - 1; return RC_NONE; }
        if (a != GA_OK) return RC_NONE;
        const int k = acr_gen1_rogue_bonus_due(&R.run);
        if (k < 0) { to_hub(); return RC_NONE; }
        switch (ids[R.cur < n ? R.cur : 0]) {
        case BR_FIGHT:
            if (acr_gen1_rogue_check(&R.run, &R.cat)) { say("YOUR AC CAN'T SORTIE AS IT IS: CHECK THE GARAGE."); break; }
            if (!R.nstages) { say("RE-IMPORT YOUR DISC: NO STAGES FOUND."); break; }
            if (!prepare_bonus(k)) { say("THE BONUS ROUND COULD NOT BE SET UP."); break; }
            return RC_FIGHT;
        case BR_PREP: prep_open(TAB_SHOP); break;
        default:
            acr_gen1_rogue_bonus_over(&R.run, k, 0, 0);
            save_run();
            say("BONUS ROUND SKIPPED.");
            to_hub();
            break;
        }
        return RC_NONE;
    }
    case RS_BONUS_PRIZE:
        if (a == GA_OK || a == GA_CANCEL) to_hub();
        else R.snd = -2;
        return RC_NONE;
    case RS_PREP: {
        if (a == GA_PREV_TAB || a == GA_NEXT_TAB || ((a == GA_LEFT || a == GA_RIGHT) && R.tab != TAB_STORE)) {
            const int d = a == GA_PREV_TAB || a == GA_LEFT ? TAB_N - 1 : 1;
            R.tab = (R.tab + d) % TAB_N;
            R.cur = 0;
            if (R.borrow) coop_store_hold(R.tab == TAB_STORE && store_n() ? 0 : -1);
            return RC_NONE;
        }
        if (a == GA_LEFT || a == GA_RIGHT) { R.snd = -2; return RC_NONE; }
        if (a == GA_EXTRA) {                        /* Square: SELL the highlighted repository part */
            if (R.tab != TAB_STORE || R.cur >= store_n()) { R.snd = -2; return RC_NONE; }
            int cat, idx, owner, locked;
            store_item(R.cur, &cat, &idx, &owner, &locked);
            if (locked) { say("YOUR PARTNER IS ON THAT PART."); return RC_NONE; }
            R.ask_kind = ASK_SELL; R.ask_cur = 1; R.ask_n = 2; R.screen = RS_PREP_ASK;   /* NO first: a sale can't be undone */
            return RC_NONE;
        }
        if (a == GA_INFO) {
            acr_gen1_rogue_offer o;
            int fits;
            if (prep_offer(&o, &fits)) { R.specs_back = RS_PREP; R.screen = RS_SPECS; }
            else R.snd = -2;
            return RC_NONE;
        }
        const int rows = prep_rows(), was = R.cur;
        R.cur = step(R.cur, rows, a);
        if (R.cur != was && R.borrow && R.tab == TAB_STORE) coop_store_hold(R.cur < store_n() ? R.cur : -1);
        if (a == GA_CANCEL) { R.cur = row_ready(); return RC_NONE; }
        if (a != GA_OK) return RC_NONE;
        if (R.cur == row_ready()) {                 /* READY: done until the next win */
            const int due = acr_gen1_rogue_prize_due(&R.run);
            if (due && acr_gen1_rogue_check(&R.run, &R.cat)) { say("YOUR AC CAN'T SORTIE AS IT IS: FIX IT IN THE GARAGE."); return RC_NONE; }
            if (R.borrow) coop_store_hold(-1);
            R.prep_ready = due;
            acr_gen1_rogue_prep_done(&R.run);
            changed();
            if (due) R.snd = SFX_UI_EQUIP;
            if (!R.borrow) { R.screen = RS_HUB; R.cur = HB_NEXT; return RC_NONE; }
            to_hub();                               /* co-op: back to its screens */
            return RC_NONE;
        }
        if (R.cur == row_reroll()) {
            if (!acr_gen1_rogue_shop_can_reroll(&R.run)) {
                say(R.run.reroll_win == R.run.wins && R.run.wins ? "ONE RE-ROLL PER WIN." : R.run.wins ? "NOT ENOUGH P." : "WIN A FIGHT FIRST.");
                return RC_NONE;
            }
            R.ask_kind = ASK_REROLL; R.ask_cur = 0; R.ask_n = 2; R.screen = RS_PREP_ASK;
            return RC_NONE;
        }
        if (R.tab == TAB_GARAGE) { R.prep_garage = 1; return RC_GARAGE; }
        if (R.tab == TAB_SHOP) {
            if ((int32_t)R.run.shop[R.cur].cost > R.run.hangar.credits) { say("NOT ENOUGH P."); return RC_NONE; }
            R.ask_kind = ASK_BUY; R.ask_cur = 0; R.ask_n = 2; R.screen = RS_PREP_ASK;
            return RC_NONE;
        }
        {                                           /* storage: equip (where) / sell / back */
            int cat, idx, owner, locked;
            store_item(R.cur, &cat, &idx, &owner, &locked);
            if (locked) { say("YOUR PARTNER IS ON THAT PART."); return RC_NONE; }
            acr_gen1_rogue_offer o;
            R.ask_n = 0;
            if (store_fit(R.cur, &o)) for (int k = 0; k < o.nput; ++k) R.ask_put[R.ask_n++] = k;
            R.ask_put[R.ask_n++] = -1;              /* SELL */
            R.ask_put[R.ask_n++] = -2;              /* BACK */
            R.ask_kind = ASK_STORE; R.ask_cur = 0; R.screen = RS_PREP_ASK;
        }
        return RC_NONE;
    }
    case RS_PREP_ASK: {
        R.ask_cur = step(R.ask_cur, R.ask_n, a);
        if (a == GA_CANCEL) { R.screen = RS_PREP; return RC_NONE; }
        if (a != GA_OK) return RC_NONE;
        R.screen = RS_PREP;
        if (R.ask_kind == ASK_SELL || R.ask_kind == ASK_SELL2) {
            if (R.ask_cur) return RC_NONE;          /* NO */
            int cat, idx, owner, locked;
            store_item(R.cur, &cat, &idx, &owner, &locked);
            if (R.ask_kind == ASK_SELL && R.borrow && owner >= 0 && owner != coop_borrow_who()) {
                R.ask_kind = ASK_SELL2; R.ask_cur = 1; R.ask_n = 2; R.screen = RS_PREP_ASK;   /* the partner's part: ask again */
                return RC_NONE;
            }
            int ok;
            if (R.borrow) ok = coop_store_sell(R.cur);
            else { ok = acr_gen1_rogue_sell(&R.run, &w, cat, (unsigned)idx); if (ok) changed(); }
            if (ok) { say("SOLD."); R.snd = SFX_UI_OK; } else say("IT CAN'T BE SOLD NOW.");
            const int n = prep_rows();
            if (R.cur >= n) R.cur = n - 1;
            if (R.borrow) coop_store_hold(R.cur < store_n() ? R.cur : -1);
            return RC_NONE;
        }
        if (R.ask_kind == ASK_BUY) {
            if (R.ask_cur) return RC_NONE;
            const acr_gen1_rogue_ware s = R.run.shop[R.cur];
            if (acr_gen1_rogue_buy(&R.run, &w, R.cur)) {
                say(s.kind == ACR_GEN1_OFFER_PART || s.kind == ACR_GEN1_OFFER_SET ? "BOUGHT: IT'S IN THE REPOSITORY." : "BOUGHT.");
                R.snd = SFX_UI_EQUIP;
                changed();
                if (R.cur >= prep_rows()) R.cur = prep_rows() - 1;
            } else say("NOT ENOUGH P.");
            return RC_NONE;
        }
        if (R.ask_kind == ASK_REROLL) {
            if (!R.ask_cur && acr_gen1_rogue_shop_reroll(&R.run, &w)) { say("NEW PRIZES IN THE SHOP."); changed(); }
            return RC_NONE;
        }
        const int put = R.ask_put[R.ask_cur];
        if (put == -2) return RC_NONE;
        if (put == -1) {                            /* SELL: confirm first */
            R.ask_kind = ASK_SELL; R.ask_cur = 1; R.ask_n = 2; R.screen = RS_PREP_ASK;
            return RC_NONE;
        } else {
            int ok;
            if (R.borrow) ok = coop_store_equip(R.cur, put);
            else { ok = acr_gen1_rogue_spare_equip(&R.run, &w, R.spare[R.cur][0], R.spare[R.cur][1], put); if (ok) changed(); }
            if (ok) { say("EQUIPPED. WHAT CAME OFF IS IN THE REPOSITORY."); R.snd = SFX_UI_EQUIP; } else say("IT CAN'T BE EQUIPPED NOW.");
        }
        const int n = prep_rows();
        if (R.cur >= n) R.cur = n - 1;
        if (R.borrow) coop_store_hold(R.cur < store_n() ? R.cur : -1);
        return RC_NONE;
    }
    default: break;
    }
    return RC_NONE;
}

/* ---- drawing ---- */

static void compare_lines(box b, float y, const acr_gen1_rogue_offer *o) {
    /* three numbers against the part fitted in that slot */
    const int slot = o->nput ? o->put_slot[0] : slot_of_cat(o->cat, 0);
    if (slot < 0) return;
    const int lid = R.run.hangar.fitted[slot];
    char t[64];
    SDL_snprintf(t, sizeof t, "VS FITTED  %s", lid == ACR_GEN1_NO_PART ? "(EMPTY)" : pname(o->cat, lid));
    text_at(b.x + 8, y, t, T_SMALL, DIM);
    y += 14;
    int rows[ST_N];
    const int n = stat_rows(o->cat, o->cat == ACR_GEN1_CAT_ARMS && is_warms(o->index), is_radar(o->cat, o->index), rows);
    int shown = 0;
    for (int i = 0; i < n && shown < 3; ++i) {
        if (rows[i] == ST_WEIGHT || rows[i] == ST_DRAIN) continue;   /* the telling ones first */
        long va = 0, vb = 0;
        char ta[24], tb[24];
        const int kb = stat_of(o->cat, o->index, rows[i], &vb, tb, sizeof tb);
        const int ka = lid != ACR_GEN1_NO_PART ? stat_of(o->cat, lid, rows[i], &va, ta, sizeof ta) : 0;
        if (kb != 1) continue;
        char a[16], c[16];
        num(vb, c, sizeof c);
        if (ka == 1) num(va, a, sizeof a); else SDL_strlcpy(a, "-", sizeof a);
        const int better = ka == 1 && va != vb && k_stat[rows[i]].better ? ((vb > va) == (k_stat[rows[i]].better > 0) ? 1 : -1) : 0;
        text_at(b.x + 8, y, k_stat[rows[i]].label, T_SMALL, DIM);
        if (better > 0) text_right(b.x + b.w - 8, y, c, T_SMALL, HILITE);
        else if (better < 0) text_right(b.x + b.w - 8, y, c, T_SMALL, BAD);
        else text_right(b.x + b.w - 8, y, c, T_SMALL, WHITE);
        char was[24];
        SDL_snprintf(was, sizeof was, "NOW %s", a);
        text_right(b.x + b.w - 8, y + 12, was, 9, DIM);
        y += 26;
        ++shown;
    }
    long w0 = 0, w1 = 0;
    char a[16], c[16];
    if (stat_of(o->cat, o->index, ST_WEIGHT, &w1, a, sizeof a) == 1) {
        if (lid == ACR_GEN1_NO_PART || stat_of(o->cat, lid, ST_WEIGHT, &w0, a, sizeof a) != 1) w0 = 0;
        num(w1, c, sizeof c);
        num(w0, a, sizeof a);
        text_at(b.x + 8, y, "WEIGHT", T_SMALL, DIM);
        if (w1 > w0) text_right(b.x + b.w - 8, y, c, T_SMALL, BAD); else text_right(b.x + b.w - 8, y, c, T_SMALL, HILITE);
        char was[24];
        SDL_snprintf(was, sizeof was, "NOW %s", lid == ACR_GEN1_NO_PART ? "-" : a);
        text_right(b.x + b.w - 8, y + 12, was, 9, DIM);
    }
}

static void upgrade_lines(box b, float y, int kind) {
    static const char *const k_hp[] = { "NO LOAD LIMITS", "NO ENERGY LIMIT", "CANNONS STANDING", "FASTER ENERGY" };
    static const char *const k_op[] = { "EVERY OPTION PART", "FITTED AT ONCE", "NO SLOT LIMIT" };
    static const char *const k_in[] = { "EVERY WIN PAYS", "1 P MORE" };
    const char *const *l = kind == ACR_GEN1_OFFER_HPLUS ? k_hp : kind == ACR_GEN1_OFFER_OPTS ? k_op : k_in;
    const int n = kind == ACR_GEN1_OFFER_HPLUS ? 4 : kind == ACR_GEN1_OFFER_OPTS ? 3 : 2;
    for (int i = 0; i < n; ++i, y += 14) text_at(b.x + 8, y, l[i], T_SMALL, WHITE);
}

static void hub_left(box l) {
    char r[32];
    SDL_snprintf(r, sizeof r, "%ld P", (long)R.run.hangar.credits);
    ac_block(l, "YOUR AC", R.run.hangar.ac_name, R.run.hangar.fitted, (const uint8_t (*)[3])R.run.hangar.colours, 0,
             R.run.plus, R.run.opts, R.run.income, 200);
    text_right(l.x + l.w - 8, l.y + l.h - 16, r, T_ROW, HILITE);
}

static void hub_right(box rr) {
    acr_gen1_rogue_foe f;
    char t[32];
    if (R.borrow) { coop_next_pane(rr.x, rr.y, rr.w, rr.h); return; }   /* co-op: the next rung's rivals */
    if (!hub_foe(&f)) { pane(rr, "NEXT", NULL); text_at(rr.x + 8, rr.y + 30, "NO OPPONENT LEFT", T_SMALL, DIM); return; }
    SDL_snprintf(t, sizeof t, "NEXT: RANK %d", rank_now() - 1);
    foe_block(rr, t, &f, 200, next_is_ghost());
}

static void ladder_list(box c) {
    char line[64];
    const int top = ladder_clamp(R.cur), bottom = top - LADDER_ROWS + 1;
    SDL_snprintf(line, sizeof line, "RANK %d > %d", SLOTS - bottom, SLOTS - top);
    pane(c, "LADDER", line);
    const acr_gen1_rogue_world w = world();
    const float rh = (c.h - 30) / (float)LADDER_ROWS;
    if (top < SLOTS - 1) text_right(c.x + c.w - 8, c.y + 26, "^", T_SMALL, HILITE);
    if (bottom > 0) text_right(c.x + c.w - 8, c.y + 26 + (LADDER_ROWS - 1) * rh, "v", T_SMALL, HILITE);
    for (int i = top; i >= bottom; --i) {
        const float y = c.y + 26 + (top - i) * rh;
        char n[32] = "-";
        if (i == R.run.wins) SDL_snprintf(n, sizeof n, "%s", R.run.hangar.ac_name[0] ? R.run.hangar.ac_name : "YOU");
        else if (i) {
            acr_gen1_rogue_foe f;
            if (acr_gen1_rogue_rung(&R.run, &w, &R.run.slot[i], &f))
                SDL_snprintf(n, sizeof n, "%s%s", f.ac[0] ? f.ac : f.pilot, R.run.slot[i].kind == ACR_GEN1_ROGUE_GHOST ? "*" : "");
        }
        SDL_snprintf(line, sizeof line, "%2d %s", SLOTS - i, n);
        if (i > R.run.wins) {   /* variety (2026-12-16): elite, champion and condition rungs ahead */
            static const char *const k_short[ACR_GEN1_COND_COUNT] = { "", "LOW-G", "FOG", "AMMO", "OVERCH", "ARMOR", "GLASS" };
            const int rv = acr_gen1_rogue_rival_at(SLOTS, i), cd = acr_gen1_rogue_cond_at(R.run.seed, SLOTS, i);
            const char *tag = rv == ACR_GEN1_RIVAL_ELITE ? "ELITE" : rv == ACR_GEN1_RIVAL_CHAMPION ? "CHAMP" : k_short[cd];
            if (tag[0]) text_right(c.x + c.w - 22, y, tag, T_SMALL, AMBER);
        }
        if (i == R.run.wins) { crt_focus(c.x + 4, y - 2, c.w - 8, rh); text_at(c.x + 10, y, line, T_SMALL, HILITE); }
        else if (i < R.run.wins) text_at(c.x + 10, y, line, T_SMALL, DIM);
        else if (i == R.run.wins + 1) text_at(c.x + 10, y, line, T_SMALL, BAD);
        else text_at(c.x + 10, y, line, T_SMALL, WHITE);
    }
}

/* Stage picking shows no names (owner, 2026-12-03): the hub's STAGE row
 * notes the stage's place in the list, and the picker is its preview. */
static const char *stage_note(int id) {
    static char t[16];
    int at = 0;
    for (int i = 0; i < R.nstages; ++i) if (stage_list_fight[R.stages[i]] == id) at = i;
    SDL_snprintf(t, sizeof t, "%d / %d", at + 1, R.nstages);
    return R.nstages ? t : "NONE";
}

static void stage_popup(box c, const char *title, int cur) {
    const float pw = c.w - 20, vw = pw - 20, vh = vw * 0.75f, ph = vh + 64;
    crt_popup(c.x + 10, c.y + 60, pw, ph);
    text_at(c.x + 20, c.y + 68, title, T_SMALL, DIM);
    const int id = R.nstages ? stage_list_fight[R.stages[cur < R.nstages ? cur : 0]] : -1;
    stage_list_pick_draw(id, cur, R.nstages, c.x + 20, c.y + 84, vw, vh, 1);
}

static void hub_draw(float hud_w) {
    box l, c, rr;
    three(hud_w, &l, &c, &rr);
    char t[48];
    SDL_snprintf(t, sizeof t, "RANK %d  %s P", rank_now(), "");
    hub_left(l);
    hub_right(rr);
    if (R.screen == RS_LADDER) { ladder_list(c); return; }
    SDL_snprintf(t, sizeof t, "RANK %d", rank_now());
    pane(c, "MENU", t);
    static const char *const k_rows[HB_N] = { "NEXT BATTLE", "PREPARATION", "LADDER", "STAGE", "QUIT" };
    for (int i = 0; i < HB_N; ++i) {
        const char *note = i == HB_STAGE ? stage_note(stage_now()) : NULL;
        prow(c, c.y + 32 + i * 24.0f, k_rows[i], note, R.screen == RS_HUB && i == R.cur, R.screen != RS_HUB, 0);
    }
    float y = c.y + 32 + HB_N * 24.0f + 10;
    acr_hud_rect(c.x + 6, y - 6, c.w - 12, 1, 0x3a, 0x47, 0x4c, 255, 1);
    if (!R.borrow && !R.run.over && !R.run.cleared) {
        /* Variety (2026-12-16): what the next fight holds. */
        const int rung = R.run.wins + 1;
        const int rival = acr_gen1_rogue_rival_at(SLOTS, rung), cond = acr_gen1_rogue_cond_at(R.run.seed, SLOTS, rung);
        if (rival == ACR_GEN1_RIVAL_ELITE) {
            SDL_snprintf(t, sizeof t, "NEXT: ELITE RIVAL  +%d P", ACR_GEN1_ROGUE_ELITE_P);
            text_at(c.x + 10, y, t, T_SMALL, AMBER); y += 14;
        } else if (rival == ACR_GEN1_RIVAL_CHAMPION) {
            text_at(c.x + 10, y, "NEXT: THE CHAMPION", T_SMALL, AMBER); y += 14;
        }
        if (cond) {
            SDL_snprintf(t, sizeof t, "NEXT: %s", acr_gen1_rogue_cond_name(cond));
            text_at(c.x + 10, y, t, T_SMALL, AMBER); y += 14;
            text_at(c.x + 10, y, acr_gen1_rogue_cond_about(cond), T_SMALL, DIM); y += 14;
        }
        if (rival || cond) y += 4;
    }
    SDL_snprintf(t, sizeof t, "WINS %d  BEST %d", R.run.wins, (R.borrow ? ACR_GEN1_COOP_RUNGS : SLOTS) - R.run.best);
    text_at(c.x + 10, y, t, T_SMALL, WHITE); y += 14;
    SDL_snprintf(t, sizeof t, "ATTEMPT %d  GHOSTS %d", R.run.attempt + 1, R.run.ghosts);
    text_at(c.x + 10, y, t, T_SMALL, DIM); y += 14;
    SDL_snprintf(t, sizeof t, "SHOP %d  REPOSITORY %d", R.run.shop_n, store_n());
    text_at(c.x + 10, y, t, T_SMALL, DIM); y += 14;
    if (acr_gen1_boon_any(R.run.boons)) {        /* bonus round upgrades (they stack) */
        y += 6;
        text_at(c.x + 10, y, "UPGRADES", T_SMALL, AMBER); y += 14;
        for (int b = 0; b < ACR_GEN1_BOON_COUNT && y < c.y + c.h - 12; ++b) {
            if (!R.run.boons[b]) continue;
            if (R.run.boons[b] > 1) SDL_snprintf(t, sizeof t, "%s X%d", acr_gen1_boon_name(b), R.run.boons[b]);
            else SDL_snprintf(t, sizeof t, "%s", acr_gen1_boon_name(b));
            text_at(c.x + 10, y, t, T_SMALL, WHITE); y += 13;
        }
    }
    if (R.screen == RS_STAGES) {
        stage_popup(c, "STAGE", R.cur);
    }
}

/* The left pane in preparation: your AC as it would be with the
 * highlighted part (the slots it changes in yellow). In co-op the borrowed
 * side is the player's own. */
static void prep_left(box l, const acr_gen1_rogue_offer *o, int fits) {
    const uint8_t *f = R.run.hangar.fitted;
    uint32_t hl = 0;
    if (fits && o->nput) {
        f = o->put_fitted[0];
        for (int s = 0; s < SLOT_COUNT; ++s) if (o->put_fitted[0][s] != R.run.hangar.fitted[s]) hl |= 1u << s;
    }
    char r[32];
    SDL_snprintf(r, sizeof r, "%ld P", (long)R.run.hangar.credits);
    ac_block(l, R.borrow ? R.whose : "YOUR AC", hl ? "PREVIEW" : R.run.hangar.ac_name, f, (const uint8_t (*)[3])R.run.hangar.colours, hl,
             R.run.plus, R.run.opts, R.run.income, 200);
    text_right(l.x + l.w - 8, l.y + l.h - 16, r, T_ROW, HILITE);
}

static void prep_draw(float hud_w) {
    box l, c, rr;
    three(hud_w, &l, &c, &rr);
    acr_gen1_rogue_offer o;
    int fits = 0;
    const int has = prep_offer(&o, &fits);
    prep_left(l, &o, fits);
    /* centre: tabs, then the list */
    pane(c, NULL, NULL);
    const float tw = (c.w - 16) / TAB_N;
    for (int k = 0; k < TAB_N; ++k) {
        const float x = c.x + 8 + k * tw;
        if (k == R.tab) {
            acr_hud_rect(x - 1, c.y + 2, tw, 18, 0x7d, 0xff, 0x7d, 60, 1);
            acr_hud_rect(x, c.y + 3, tw - 2, 16, 0x7d, 0xff, 0x7d, 255, 1);
            text_mid(x + tw * 0.5f, c.y + 7, k_tab[k], T_SMALL, 0x04, 0x1a, 0x07);
        } else {
            acr_hud_rect(x, c.y + 3, tw - 2, 16, 0x2f, 0x8a, 0x38, 255, 0);
            text_mid(x + tw * 0.5f, c.y + 7, k_tab[k], T_SMALL, DIM);
        }
    }
    const int items = prep_items();
    const float rh = 21;
    const int vis = (int)((c.h - 70) / rh);
    int top = R.cur - vis + 1;
    if (top < 0) top = 0;
    float y = c.y + 30;
    char note[24];
    const acr_gen1_rogue_world w = world();
    for (int i = top; i < prep_rows() && y < c.y + c.h - 50; ++i, y += rh) {
        if (i == row_ready()) break;
        const int sel = R.screen == RS_PREP && i == R.cur;
        if (i == row_reroll()) {
            const int can = acr_gen1_rogue_shop_can_reroll(&R.run);
            prow(c, y, R.run.reroll_win == R.run.wins && R.run.wins ? "RE-ROLLED" : "RE-ROLL", "1 P", sel, !can, 0);
            continue;
        }
        if (R.tab == TAB_GARAGE) { prow(c, y, "OPEN GARAGE", NULL, sel, 0, 0); continue; }
        if (R.tab == TAB_SHOP) {
            acr_gen1_rogue_offer so;
            acr_gen1_rogue_ware_offer(&R.run.shop[i], &so);
            char name[40], cat[96];
            offer_title(&so, name, sizeof name, cat, sizeof cat);
            const int poor = (int32_t)so.cost > R.run.hangar.credits;
            SDL_snprintf(note, sizeof note, "%s%u P", R.run.shop[i].batch == R.run.stocked ? "NEW " : "", (unsigned)so.cost);
            prow(c, y, name, note, sel, poor, poor);
            continue;
        }
        int cat, idx, owner, locked;
        store_item(i, &cat, &idx, &owner, &locked);
        if (locked) SDL_snprintf(note, sizeof note, "PARTNER ON IT");
        else if (owner >= 0) SDL_snprintf(note, sizeof note, "BY P%d  %u P", owner + 1, (unsigned)acr_gen1_rogue_sell_price(&w, cat, (unsigned)idx));
        else SDL_snprintf(note, sizeof note, "SELL %u P", (unsigned)acr_gen1_rogue_sell_price(&w, cat, (unsigned)idx));
        prow(c, y, pname(cat, idx), note, sel, locked, 0);
    }
    if (!items && R.tab == TAB_STORE) text_at(c.x + 10, c.y + 34, "EMPTY", T_SMALL, DIM);
    if (!items && R.tab == TAB_SHOP) text_at(c.x + 10, c.y + 56, "NOTHING FOR SALE YET", T_SMALL, DIM);
    {   /* READY, fixed at the bottom of the pane */
        const int due = acr_gen1_rogue_prize_due(&R.run);
        box rb = c;
        prow(rb, c.y + c.h - 26, due ? "READY" : "DONE", due ? "NEXT FIGHT" : NULL, R.screen == RS_PREP && R.cur == row_ready(), 0, 0);
    }
    /* right: the highlighted part */
    if (has && (o.kind == ACR_GEN1_OFFER_PART || o.kind == ACR_GEN1_OFFER_SET)) {
        pane(rr, R.tab == TAB_SHOP ? "BUY" : "REPO", pname(o.cat, o.index));
        if (g_part_drawer) g_part_drawer(o.cat, o.index, rr.x + 6, rr.y + 24, rr.w - 12, 150);
        float yy = rr.y + 180;
        text_at(rr.x + 8, yy, cat_label(o.cat), T_SMALL, DIM);
        SDL_snprintf(note, sizeof note, R.tab == TAB_SHOP ? "%u P" : "SELL %u P", (unsigned)o.cost);
        text_right(rr.x + rr.w - 8, yy, note, T_SMALL, HILITE);
        yy += 16;
        if (o.kind == ACR_GEN1_OFFER_SET) {
            for (int k = 0; k < o.xn; ++k, yy += 13) text_at(rr.x + 8, yy, pname(o.xcat[k], o.xindex[k]), T_SMALL, WHITE);
        } else compare_lines(rr, yy, &o);
        if (!fits) text_at(rr.x + 8, rr.y + rr.h - 32, "DOESN'T FIT YOUR AC NOW", T_SMALL, BAD);
        if (R.tab == TAB_STORE && R.borrow) {
            int cat, idx, owner, locked;
            store_item(R.cur, &cat, &idx, &owner, &locked);
            if (owner >= 0) { SDL_snprintf(note, sizeof note, "BROUGHT BY P%d", owner + 1); text_at(rr.x + 8, rr.y + rr.h - 46, note, T_SMALL, AMBER); }
        }
        text_at(rr.x + 8, rr.y + rr.h - 16, "TRIANGLE  COMPARE", T_SMALL, DIM);
    } else if (has) {
        char name[40], cat[96];
        offer_title(&o, name, sizeof name, cat, sizeof cat);
        pane(rr, "UPGRADE", name);
        upgrade_lines(rr, rr.y + 34, o.kind);
        SDL_snprintf(note, sizeof note, "%u P", (unsigned)o.cost);
        text_right(rr.x + rr.w - 8, rr.y + rr.h - 16, note, T_ROW, HILITE);
    } else {
        pane(rr, R.tab == TAB_GARAGE ? "GARAGE" : "NEXT", NULL);
        if (R.tab == TAB_GARAGE) {
            static const char *const k_g[] = { "FIT AND REMOVE PARTS.", "WHAT COMES OFF GOES", "TO THE REPOSITORY." };
            for (int i = 0; i < 3; ++i) text_at(rr.x + 8, rr.y + 34 + i * 14.0f, k_g[i], T_SMALL, WHITE);
        } else if (!R.borrow) hub_right(rr);
    }
    if (R.screen == RS_PREP_ASK) {
        const float pw = c.w + 20, ph = 46 + R.ask_n * 22.0f;
        const float px = c.x - 10, py = c.y + c.h * 0.5f - ph * 0.5f;
        crt_popup(px, py, pw, ph);
        char head[64];
        if (R.ask_kind == ASK_BUY) {
            acr_gen1_rogue_offer so;
            acr_gen1_rogue_ware_offer(&R.run.shop[R.cur], &so);
            char name[40], cat[96];
            offer_title(&so, name, sizeof name, cat, sizeof cat);
            SDL_snprintf(head, sizeof head, "BUY %s FOR %u P?", name, (unsigned)so.cost);
        } else if (R.ask_kind == ASK_REROLL) SDL_snprintf(head, sizeof head, "RE-ROLL THIS WIN'S PRIZES FOR 1 P?");
        else if (R.ask_kind == ASK_SELL)
            SDL_snprintf(head, sizeof head, "SELL %s FOR %u P?", has ? pname(o.cat, o.index) : "", (unsigned)o.cost);
        else if (R.ask_kind == ASK_SELL2) {
            int cat, idx, owner, locked;
            store_item(R.cur, &cat, &idx, &owner, &locked);
            SDL_snprintf(head, sizeof head, "%s BROUGHT IT. SELL ANYWAY?", owner >= 0 ? coop_owner_name(owner) : "");
        } else SDL_snprintf(head, sizeof head, "%s", has ? pname(o.cat, o.index) : "");
        text_mid(px + pw * 0.5f, py + 10, head, T_SMALL, HILITE);
        box pb = { px + 6, 0, pw - 12, 0 };
        for (int k = 0; k < R.ask_n; ++k) {
            const char *t;
            char sell[32];
            if (R.ask_kind != ASK_STORE) t = k ? "NO" : "YES";
            else if (R.ask_put[k] == -2) t = "BACK";
            else if (R.ask_put[k] == -1) { SDL_snprintf(sell, sizeof sell, "SELL FOR %u P", (unsigned)o.cost); t = sell; }
            else t = put_name(&o, R.ask_put[k]);
            prow(pb, py + 32 + k * 22.0f, t, NULL, k == R.ask_cur, 0, 0);
        }
    }
}

/* The BONUS ROUND pop-up (owner, 2026-12-15): what it is, its two
 * opponents, the tier of its prize, and the choice. */
static void bonus_draw(float hud_w) {
    const crt_geo g = crt_get(hud_w);
    const int k = acr_gen1_rogue_bonus_due(&R.run);
    int ids[3];
    const int n = bonus_rows(ids);
    const float w = 340, h = 150 + n * 22.0f, x = hud_w * 0.5f - w * 0.5f, y = g.cy + g.ch * 0.5f - h * 0.5f;
    acr_hud_rect(g.cx, g.cy, g.cw, g.ch, 0, 0, 0, 150, 1);
    crt_popup(x, y, w, h);
    text_mid(hud_w * 0.5f, y + 12, "BONUS ROUND", 20, AMBER);
    text_mid(hud_w * 0.5f, y + 40, "YOU AGAINST TWO RIVALS AT ONCE.", T_SMALL, WHITE);
    text_mid(hud_w * 0.5f, y + 56, "LOSING COSTS NOTHING.", T_SMALL, WHITE);
    text_mid(hud_w * 0.5f, y + 72, k >= 0 && acr_gen1_rogue_bonus_tier(k) ? "WIN: A STRONG UPGRADE FOR THIS RUN."
                                                                        : "WIN: AN UPGRADE FOR THIS RUN.", T_SMALL, HILITE);
    text_mid(hud_w * 0.5f, y + 88, "IT FITS YOUR AC AND STACKS.", T_SMALL, DIM);
    box pb = { x + 30, 0, w - 60, 0 };
    for (int i = 0; i < n; ++i) prow(pb, y + 112 + i * 22.0f, k_bonus_row[ids[i]], NULL, i == R.cur, 0, 0);
}

/* After a bonus round: the upgrade won, or that nothing was lost. */
static void bonus_prize_draw(float hud_w) {
    const crt_geo g = crt_get(hud_w);
    const float w = 360, h = 110, x = hud_w * 0.5f - w * 0.5f, y = g.cy + g.ch * 0.5f - h * 0.5f;
    acr_hud_rect(g.cx, g.cy, g.cw, g.ch, 0, 0, 0, 150, 1);
    crt_popup(x, y, w, h);
    text_mid(hud_w * 0.5f, y + 12, R.last_won ? "BONUS ROUND WON" : "BONUS ROUND LOST", T_SMALL, DIM);
    if (R.last_won) text_mid(hud_w * 0.5f, y + 36, R.bonus_line[0], 16, AMBER);
    else text_mid(hud_w * 0.5f, y + 36, R.bonus_line[0], 16, WHITE);
    text_mid(hud_w * 0.5f, y + 70, R.bonus_line[1], T_SMALL, WHITE);
}

/* +n P in the middle of the screen (like the mail notice). */
static void notice_draw(float hud_w) {
    const crt_geo g = crt_get(hud_w);
    const float w = 260, h = 96, x = hud_w * 0.5f - w * 0.5f, y = g.cy + g.ch * 0.5f - h * 0.5f;
    acr_hud_rect(g.cx, g.cy, g.cw, g.ch, 0, 0, 0, 150, 1);
    crt_popup(x, y, w, h);
    text_mid(hud_w * 0.5f, y + 12, "PRIZE MONEY", T_SMALL, DIM);
    char t[24];
    SDL_snprintf(t, sizeof t, "+%d P", R.notice_p > 0 ? R.notice_p : 1);
    text_mid(hud_w * 0.5f, y + 34, t, 26, AMBER);
    const int elite = !R.borrow && R.fight.rival == ACR_GEN1_RIVAL_ELITE;   /* variety: the elite's extra P */
    char rt[48];
    if (elite) SDL_snprintf(rt, sizeof rt, "RANK %d   ELITE BONUS +%d", rank_now(), ACR_GEN1_ROGUE_ELITE_P);
    else SDL_snprintf(rt, sizeof rt, "RANK %d", rank_now());
    text_mid(hud_w * 0.5f, y + 72, rt, T_SMALL, WHITE);
}

/* Pick 1 of 3: the three ACs turning, each with its weapons. */
static void start_draw(float hud_w, const uint8_t ch[3][SLOT_COUNT], int cur, const char *mark[3], const uint8_t colours[4][3]) {
    const crt_geo g = crt_get(hud_w);
    const float m = 8, gap = 6, w = (g.cw - 2 * m - 2 * gap) / 3.0f;
    for (int k = 0; k < 3; ++k) {
        box b = { g.cx + m + k * (w + gap), g.cy + 8, w, g.ch - 16 };
        char t[16];
        SDL_snprintf(t, sizeof t, "AC %d", k + 1);
        ac_block(b, t, mark && mark[k] ? mark[k] : NULL, ch[k], colours, 0, 0, 0, 0, 230);
        if (k == cur) {
            acr_hud_rect(b.x - 3, b.y - 3, b.w + 6, b.h + 6, 0x7d, 0xff, 0x7d, 50, 0);
            acr_hud_rect(b.x, b.y, b.w, b.h, 0xd8, 0xff, 0xd8, 255, 0);
            acr_hud_rect(b.x + 1, b.y + 1, b.w - 2, b.h - 2, 0x7d, 0xff, 0x7d, 255, 0);
        }
        const int legs = ch[k][ACR_GEN1_SLOT_LEGS];
        static const char *const k_legs[4] = { "TWO LEGS", "REVERSE JOINT", "FOUR LEGS", "TANK" };
        const char *kind = legs == ACR_GEN1_NO_PART ? "" : k_legs[legs < 14 ? 0 : legs < 21 ? 1 : legs < 27 ? 2 : 3];
        if (k == cur) text_mid(b.x + b.w * 0.5f, b.y + b.h - 22, kind, T_ROW, HILITE);
        else text_mid(b.x + b.w * 0.5f, b.y + b.h - 22, kind, T_ROW, DIM);
    }
}

static int prep_specs_n(void) { return R.tab == TAB_GARAGE ? 0 : prep_items(); }
