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

/* ---- the run hub's text: 16 a letter, nothing smaller (240p rule) ----
 * The HUD grid is 480 high and the font 8x8, so on a 240-line screen 16 is
 * the font's own 8 lines; anything smaller loses lines of the letters and
 * can't be read (seen in a 320x240 window, 2026-12-02). Text sits on even
 * grid points so it lands on whole TV pixels. Panes cut what doesn't fit. */
#define T_HUB 16.0f
static float ev(float v) { return (float)((int)(v * 0.5f) * 2); }
static const char *cut(const char *t, float w, char *out, size_t cap) {
    int n = (int)(w / T_HUB);
    if (n < 0) n = 0;
    if ((size_t)n >= cap) n = (int)cap - 1;
    SDL_snprintf(out, cap, "%.*s", n, t ? t : "");
    return out;
}
static void h_at(float x, float y, const char *t, uint8_t r, uint8_t g, uint8_t b) { text_at(ev(x), ev(y), t, T_HUB, r, g, b); }
static void h_right(float rx, float y, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    h_at(rx - T_HUB * (float)SDL_strlen(t), y, t, r, g, b);
}
static void h_mid(float cx, float y, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    h_at(cx - T_HUB * (float)SDL_strlen(t) * 0.5f, y, t, r, g, b);
}

static float spin(void) { return (float)(SDL_GetTicks() % 12000u) / 12000.0f * 6.2831853f; }

typedef struct { float x, y, w, h; } box;

static void three(float hud_w, box *l, box *c, box *r) {
    const crt_geo g = crt_get(hud_w);
    const float m = 8, gap = 6, top = g.cy + 8, h = g.ch - 16;
    const float inner = g.cw - 2 * m - 2 * gap;
    const float sw = inner * 0.31f, cw = inner - 2 * sw, x0 = g.cx + m;
    *l = (box){ x0, top, sw, h };
    *c = (box){ x0 + sw + gap, top, cw, h };
    *r = (box){ x0 + sw + gap + cw + gap, top, sw, h };
}

/* The hub's three panes: narrower sides (9 letters), a wider menu (14). */
static void three_hub(float hud_w, box *l, box *c, box *r) {
    const crt_geo g = crt_get(hud_w);
    const float m = 8, gap = 6, top = ev(g.cy + 4), h = ev(g.ch - 8);   /* 392 high: 20 ladder rows of 18 */
    const float inner = g.cw - 2 * m - 2 * gap;
    const float sw = ev(inner * 0.29f), cw = ev(inner - 2 * sw), x0 = ev(g.cx + m);
    *l = (box){ x0, top, sw, h };
    *c = (box){ x0 + sw + gap, top, cw, h };
    *r = (box){ x0 + sw + gap + cw + gap, top, sw, h };
}

/* A pane with a 16-unit title line; the right label only where it fits. */
static void pane16(box b, const char *left, const char *right) {
    panel(b.x, b.y, b.w, b.h);
    char t[48];
    const float in = b.w - 16;
    float lw = 0;
    if (left && left[0]) { cut(left, in, t, sizeof t); h_at(b.x + 8, b.y + 4, t, DIM); lw = T_HUB * (float)(SDL_strlen(t) + 1); }
    if (right && right[0] && T_HUB * (float)SDL_strlen(right) <= in - lw) h_right(b.x + b.w - 8, b.y + 4, right, WHITE);
    acr_hud_rect(b.x + 6, ev(b.y + 22), b.w - 12, 2, 0x2f, 0x8a, 0x38, 255, 1);
}

/* A 16-unit menu row with its focus bar. */
static void prow16(box b, float y, const char *t, int sel, int dim) {
    if (sel) crt_focus(b.x + 4, ev(y) - 4, b.w - 8, 24);
    char s[48];
    cut(t, b.w - 20, s, sizeof s);
    const uint8_t r = sel ? 0xd8 : dim ? 0x3c : 0x7d, g = sel ? 0xff : dim ? 0x8c : 0xff, bb = sel ? 0xd8 : dim ? 0x42 : 0x7d;
    h_at(b.x + 10, y, s, r, g, bb);
}

/* LABEL ......... n */
static float stat16(box b, float y, const char *label, long v) {
    char t[16];
    SDL_snprintf(t, sizeof t, "%ld", v);
    h_at(b.x + 10, y, label, DIM);
    h_right(b.x + b.w - 10, y, t, WHITE);
    return y + 18;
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

/* The four weapons at 16: the slot's label with the part under it, or (a
 * short pane, `compact`) the four parts only, in the order R ARM, L ARM,
 * BACK L, BACK R. `hl`: slots that would change, in amber. */
static float weapons16(box b, float y, const int parts[SLOT_COUNT], uint32_t hl, int compact) {
    static const struct { int slot; const char *label; } k_w[4] = {
        { ACR_GEN1_SLOT_HAND, "R ARM" }, { ACR_GEN1_SLOT_BLADE, "L ARM" }, { ACR_GEN1_SLOT_BACK_L, "BACK L" },
        { ACR_GEN1_SLOT_BACK_R, "BACK R" },
    };
    const int warms = is_warms(parts[ACR_GEN1_SLOT_ARMS]);
    char t[24];
    for (int i = 0; i < 4; ++i) {
        const int s = k_w[i].slot;
        const char *n = warms && i < 2 ? pname(ACR_GEN1_CAT_ARMS, parts[ACR_GEN1_SLOT_ARMS])
                                       : pname(acr_gen1_slot_category((acr_gen1_slot)s), parts[s]);
        const int on = (int)((hl >> s) & 1u);
        cut(n, b.w - 16, t, sizeof t);
        if (compact) {
            if (on) h_at(b.x + 8, y, t, AMBER); else h_at(b.x + 8, y, t, WHITE);
            y += 18;
            continue;
        }
        if (on) { h_at(b.x + 8, y, k_w[i].label, AMBER); h_right(b.x + b.w - 8, y + 17, t, AMBER); }
        else { h_at(b.x + 8, y, k_w[i].label, DIM); h_right(b.x + b.w - 8, y + 17, t, WHITE); }
        y += 36;
    }
    return y;
}

/* The AC pane: model, name, P, then the weapons. `hl` marks slots that
 * would change (bit = slot), `parts` the build to show. */
static void ac_block(box b, const char *title, const char *right, const uint8_t fitted[SLOT_COUNT], const uint8_t colours[4][3],
                     uint32_t hl, int plus, int opts, int income, float model_h) {
    pane16(b, title, right);
    int parts[SLOT_COUNT];
    for (int s = 0; s < SLOT_COUNT; ++s) parts[s] = fitted[s];
    const int compact = b.h < 250;               /* co-op's half panes */
    int extra = 0;                               /* other slots that change (body parts, generator...) */
    for (int s = 0; s < SLOT_COUNT; ++s)
        if (((hl >> s) & 1u) && s != ACR_GEN1_SLOT_HAND && s != ACR_GEN1_SLOT_BLADE && s != ACR_GEN1_SLOT_BACK_L && s != ACR_GEN1_SLOT_BACK_R) ++extra;
    const int tags = plus || opts || income;
    /* the model takes what the text leaves (26: the title; 24: the caller's P line at the foot) */
    const float room = b.h - 26 - 4 - (compact ? 72.0f : 144.0f) - (tags ? 18.0f : 0.0f) - 24;
    if (model_h > room) model_h = room;
    if (model_h < 40) model_h = 40;
    draw_ac(parts, colours, b.x + 6, b.y + 26, b.w - 12, model_h, 1.15f, spin(), 0, 1.0f);
    float y = b.y + 30 + model_h;
    const float foot = b.y + b.h - 24;
    if (extra && !compact) {
        /* a preview: what changes comes first, then as many weapons as fit */
        char t[24];
        for (int s = 0; s < SLOT_COUNT && y + 16 <= foot; ++s) {
            if (!((hl >> s) & 1u) || s == ACR_GEN1_SLOT_HAND || s == ACR_GEN1_SLOT_BLADE || s == ACR_GEN1_SLOT_BACK_L || s == ACR_GEN1_SLOT_BACK_R) continue;
            cut(pname(acr_gen1_slot_category((acr_gen1_slot)s), fitted[s]), b.w - 16, t, sizeof t);
            h_at(b.x + 8, y, t, AMBER);
            y += 17;
        }
        if (y + 72 <= foot) y = weapons16(b, y, parts, hl, 1);
    } else y = weapons16(b, y, parts, hl, compact);
    if (tags && y + 16 <= foot) {
        char t[64], c[24];
        SDL_snprintf(t, sizeof t, "%s%s%s", plus ? "H+ " : "", opts ? "OPT " : "", income ? "+P" : "");
        h_at(b.x + 8, y + 2, cut(t, b.w - 16, c, sizeof c), GOOD);
    }
}

/* A name on one line of 16-unit text, or broken at a space onto two. */
static int wrap16(const char *t, float w, char a[24], char b[24]) {
    const int n = (int)(w / T_HUB) < 23 ? (int)(w / T_HUB) : 23, len = (int)SDL_strlen(t);
    b[0] = 0;
    if (len <= n || n < 2) { SDL_snprintf(a, 24, "%.*s", n > 0 ? n : 0, t); return 1; }
    int at = n;
    for (int k = n; k > 0; --k) if (t[k] == ' ') { at = k; break; }
    SDL_snprintf(a, 24, "%.*s", at, t);
    SDL_snprintf(b, 24, "%.*s", n, t + at + (t[at] == ' '));
    return 2;
}

static void foe_block(box b, const char *title, const acr_gen1_rogue_foe *f, float model_h, int ghost) {
    char n[2][2][24];
    pane16(b, title, NULL);
    int parts[SLOT_COUNT];
    for (int s = 0; s < SLOT_COUNT; ++s) parts[s] = f->parts[s];
    const int compact = b.h < 250;               /* co-op's half panes: one name, one line */
    const int two = !compact && f->pilot[0] && f->ac[0];
    const int tag = f->ai.rebel || ghost;
    int ln[2] = { 1, 0 };
    ln[0] = wrap16(f->ac[0] ? f->ac : f->pilot, b.w - 16, n[0][0], n[0][1]);
    if (compact) ln[0] = 1;
    if (two) ln[1] = wrap16(f->pilot, b.w - 16, n[1][0], n[1][1]);
    const float names = (ln[0] + ln[1]) * 17.0f + 4;
    const float room = b.h - 26 - 4 - names - (compact ? 72.0f : 144.0f) - (tag ? 18.0f : 0.0f) - 4;
    if (model_h > room) model_h = room;
    if (model_h < 40) model_h = 40;
    draw_ac(parts, f->colours, b.x + 6, b.y + 26, b.w - 12, model_h, 1.15f, -spin(), 0, 1.0f);
    float y = b.y + 30 + model_h;
    for (int k = 0; k < ln[0]; ++k, y += 17) h_at(b.x + 8, y, n[0][k], HILITE);
    for (int k = 0; k < ln[1]; ++k, y += 17) h_at(b.x + 8, y, n[1][k], WHITE);
    y += 4;
    y = weapons16(b, y, parts, 0, compact);
    if (tag && y + 16 <= b.y + b.h - 2) {
        const char *t = ghost && f->ai.rebel ? "GHOST H+" : ghost ? "GHOST" : b.w - 16 >= 160 ? "HUMAN PLUS" : "HUMAN +";
        h_at(b.x + 8, y, t, BAD);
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
        case HB_LADDER: R.screen = RS_LADDER; break;
        case HB_STAGE:
            R.screen = RS_STAGES;
            R.cur = 0;
            for (int i = 0; i < R.nstages; ++i) if (k_stage[R.stages[i]].id == stage_now()) R.cur = i;
            break;
        default: save_run(); R.screen = RS_MENU; R.cur = 0; return RC_LEAVE;
        }
        return RC_NONE;
    case RS_LADDER:
        if (a == GA_OK || a == GA_CANCEL) { R.screen = RS_HUB; R.cur = HB_LADDER; } else R.snd = -2;
        return RC_NONE;
    case RS_NOTICE:
        if (a == GA_OK || a == GA_CANCEL) prep_open(TAB_SHOP);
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
    h_right(l.x + l.w - 8, l.y + l.h - 22, r, HILITE);
}

static void hub_right(box rr) {
    acr_gen1_rogue_foe f;
    char t[32];
    if (!hub_foe(&f)) { pane16(rr, "NEXT", NULL); h_at(rr.x + 8, rr.y + 30, "NONE LEFT", DIM); return; }
    SDL_snprintf(t, sizeof t, "VS RANK %d", rank_now() - 1);
    if (T_HUB * (float)SDL_strlen(t) > rr.w - 16) SDL_snprintf(t, sizeof t, "RANK %d", rank_now() - 1);
    foe_block(rr, t, &f, 200, next_is_ghost());
}

/* The ladder, 20 rows of 16-unit text: `c` is the menu's and the
 * opponent's panes together, so the names have room. */
static void ladder_list(box c) {
    char line[64], fit[48];
    pane16(c, "LADDER", "RANK 20 > 1");
    const acr_gen1_rogue_world w = world();
    const float rh = 18;
    for (int i = SLOTS - 1; i >= 0; --i) {
        const float y = ev(c.y + 27 + (SLOTS - 1 - i) * rh);
        char n[32] = "-";
        if (i == R.run.wins) SDL_snprintf(n, sizeof n, "%s", R.run.hangar.ac_name[0] ? R.run.hangar.ac_name : "YOU");
        else if (i) {
            acr_gen1_rogue_foe f;
            if (acr_gen1_rogue_rung(&R.run, &w, &R.run.slot[i], &f))
                SDL_snprintf(n, sizeof n, "%s%s", f.ac[0] ? f.ac : f.pilot, R.run.slot[i].kind == ACR_GEN1_ROGUE_GHOST ? "*" : "");
        }
        SDL_snprintf(line, sizeof line, "%2d %s", SLOTS - i, n);
        cut(line, c.w - 20, fit, sizeof fit);
        if (i == R.run.wins) { crt_focus(c.x + 4, y - 1, c.w - 8, rh); h_at(c.x + 10, y, fit, HILITE); }
        else if (i < R.run.wins) h_at(c.x + 10, y, fit, DIM);
        else if (i == R.run.wins + 1) h_at(c.x + 10, y, fit, BAD);
        else h_at(c.x + 10, y, fit, WHITE);
    }
}

/* The stage list over the menu pane (the solo and the co-op hub's). */
static void stage_popup(box c, const char *head, int cur) {
    float pitch = R.nstages ? (c.h - 16 - 34) / (float)R.nstages : 24;
    pitch = pitch > 24 ? 24 : ev(pitch);
    const float ph = 34 + R.nstages * pitch, py = ev(c.y + (c.h - ph) * 0.5f);
    crt_popup(c.x, py, c.w, ph);
    h_at(c.x + 10, py + 8, head, DIM);
    for (int i = 0; i < R.nstages; ++i) prow16(c, py + 32 + i * pitch, k_stage[R.stages[i]].name, i == cur, 0);
}

static void hub_draw(float hud_w) {
    box l, c, rr;
    three_hub(hud_w, &l, &c, &rr);
    char t[48];
    hub_left(l);
    if (R.screen == RS_LADDER) { ladder_list((box){ c.x, c.y, rr.x + rr.w - c.x, c.h }); return; }
    hub_right(rr);
    SDL_snprintf(t, sizeof t, "RANK %d", rank_now());
    pane16(c, t, NULL);
    static const char *const k_rows[HB_N] = { "NEXT BATTLE", "PREPARATION", "LADDER", "STAGE", "QUIT" };
    float y = c.y + 32;
    for (int i = 0; i < HB_N; ++i) {
        prow16(c, y, k_rows[i], R.screen == RS_HUB && i == R.cur, R.screen != RS_HUB);
        y += 24;
        if (i == HB_STAGE) {                      /* the stage's name on its own line */
            h_right(c.x + c.w - 10, y - 2, cut(stage_name(stage_now()), c.w - 20, t, sizeof t), DIM);
            y += 20;
        }
    }
    y += 10;
    acr_hud_rect(c.x + 6, ev(y - 8), c.w - 12, 2, 0x2f, 0x8a, 0x38, 255, 1);
    y = stat16(c, y, "WINS", R.run.wins);
    y = stat16(c, y, "BEST RANK", SLOTS - R.run.best);
    y = stat16(c, y, "ATTEMPT", R.run.attempt + 1);
    y = stat16(c, y, "GHOSTS", R.run.ghosts);
    y = stat16(c, y, "SHOP", R.run.shop_n);
    stat16(c, y, "REPOSITORY", store_n());
    if (R.screen == RS_STAGES) stage_popup(c, "STAGE", R.cur);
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
    h_right(l.x + l.w - 8, l.y + l.h - 22, r, HILITE);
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

/* +n P in the middle of the screen (like the mail notice). */
static void notice_draw(float hud_w) {
    const crt_geo g = crt_get(hud_w);
    const float w = 260, h = 104, x = ev(hud_w * 0.5f - w * 0.5f), y = ev(g.cy + g.ch * 0.5f - h * 0.5f);
    acr_hud_rect(g.cx, g.cy, g.cw, g.ch, 0, 0, 0, 150, 1);
    crt_popup(x, y, w, h);
    h_mid(hud_w * 0.5f, y + 10, "PRIZE MONEY", DIM);
    char t[24];
    SDL_snprintf(t, sizeof t, "+%d P", R.notice_p > 0 ? R.notice_p : 1);
    text_at(ev(hud_w * 0.5f - 16.0f * (float)SDL_strlen(t)), y + 34, t, 32, AMBER);
    SDL_snprintf(t, sizeof t, "RANK %d", rank_now());
    h_mid(hud_w * 0.5f, y + 78, t, WHITE);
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
        static const char *const k_legs[4] = { "TWO LEGS", "REV. JOINT", "FOUR LEGS", "TANK" };
        const char *kind = legs == ACR_GEN1_NO_PART ? "" : k_legs[legs < 14 ? 0 : legs < 21 ? 1 : legs < 27 ? 2 : 3];
        if (k == cur) h_mid(b.x + b.w * 0.5f, b.y + b.h - 22, kind, HILITE);
        else h_mid(b.x + b.w * 0.5f, b.y + b.h - 22, kind, DIM);
    }
}

static int prep_specs_n(void) { return R.tab == TAB_GARAGE ? 0 : prep_items(); }
