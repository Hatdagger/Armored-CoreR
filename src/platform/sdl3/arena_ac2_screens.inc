/* [Gen2] The AC2 ARENA's screens in Armored Core 2's own look (included by
 * arena.c; drawn only in ACR_GEN2 builds, for ACR_GEN1_ARENA_AC2).
 *
 * Layout, colours and words are read from the arena menu code in SLUS_200.14
 * (USA): docs/research/gen2-arena-screens.md. AC2 lays its menus out on a
 * 640 x 448 screen; ac2s_begin() maps that onto the HUD grid (480 high) with
 * room under it for ACR's button hints. Where ACR adds something AC2 doesn't
 * have (the hints, the AC picture, the stage preview, END/RETRY/NEXT), it is
 * said so below.
 *
 * Two of AC2's window calls do it all:
 *  - 0x24C8A0 a plain box: rect, a colour, a second colour for the focused
 *    one, an open delay (5 frames more each row of the ranking board);
 *  - 0x24EBA8 a titled window: style 0-5 (colours, table 0x436DC0), title,
 *    body text, its rect and the rect it opens out from.
 * Both open from their centre over 6 frames (0x24C928: half size / 6 a frame). */

#define AC2S_FRAME_MS (1000.0f / 60.0f)

static struct {
    float s, ox, oy;      /* AC2 screen -> HUD */
    int screen, row;      /* what was drawn last frame: a change re-opens the windows */
    float open_ms;        /* since then */
    int ask_on;           /* AS_ASK: its windows open over the profile, on their own clock */
    float ask_ms, *clock; /* since the challenge window came up; the clock ac2s_open reads */
} S2;

/* The window styles of 0x24EBA8 (the rim / title colour, then the body). */
static const uint8_t k_ac2_style[6][2][3] = {
    { { 5, 125, 150 }, { 2, 99, 119 } },    /* 0: AC NAME, PILOT NAME */
    { { 23, 66, 109 }, { 17, 52, 85 } },    /* 1: MESSAGE "Challenge opponent?" */
    { { 5, 125, 150 }, { 2, 77, 99 } },     /* 2: BATTLEFIELD */
    { { 23, 66, 109 }, { 17, 52, 85 } },    /* 3 */
    { { 159, 68, 10 }, { 128, 54, 8 } },    /* 4: a warning MESSAGE */
    { { 23, 66, 109 }, { 17, 52, 85 } },    /* 5: MESSAGE "Credits acquired." */
};
/* The ranking board's boxes (0x2542E8 / 0x2543B8): rank, then name; orange when focused. */
static const uint8_t k_ac2_rank_box[3] = { 5, 125, 150 }, k_ac2_name_box[3] = { 2, 99, 119 };
static const uint8_t k_ac2_focus[3] = { 255, 134, 45 };
/* Text colours (0x4271E0, PS2 128 = full): white, and "@c1" red. */
#define AC2S_WHITE 255, 255, 255
#define AC2S_RED 255, 96, 96
#define AC2S_GREY 150, 160, 168

static void ac2s_begin(float hud_w, int elapsed_ms, int row) {
    S2.s = 436.0f / 448.0f;   /* 448 lines into 436, the hints under them */
    S2.ox = hud_w * 0.5f - 320.0f * S2.s;
    S2.oy = 2.0f;
    const int screen = A.v.screen == AS_ASK ? AS_PROFILE : A.v.screen;   /* the profile stays open under the challenge */
    if (screen != S2.screen || row != S2.row) { S2.screen = screen; S2.row = row; S2.open_ms = 0; }
    else S2.open_ms += (float)elapsed_ms;
    if (A.v.screen != AS_ASK) S2.ask_on = 0;
    else if (!S2.ask_on) { S2.ask_on = 1; S2.ask_ms = 0; }
    else S2.ask_ms += (float)elapsed_ms;
    S2.clock = &S2.open_ms;
    acr_hud_rect(0, 0, hud_w, 480, 4, 8, 14, 255, 1);   /* AC2's menus sit on a dark field */
    g_ui_w = hud_w;
}

/* How far open a window is, `delay` frames after the screen came up (6 frames to open). */
static float ac2s_open(int delay) {
    const float t = (*S2.clock - (float)delay * AC2S_FRAME_MS) / (6.0f * AC2S_FRAME_MS);
    return t <= 0 ? 0 : t >= 1 ? 1 : t;
}

static float ac2s_x(float x) { return S2.ox + x * S2.s; }
static float ac2s_y(float y) { return S2.oy + y * S2.s; }

/* A box opening from its centre: fill + rim. 0 while it hasn't opened yet. */
static int ac2s_box(float x, float y, float w, float h, const uint8_t rim[3], const uint8_t body[3], int delay) {
    const float k = ac2s_open(delay);
    if (k <= 0) return 0;
    const float cx = x + w * 0.5f, cy = y + h * 0.5f, ww = w * k, hh = h * k;
    const float X = ac2s_x(cx - ww * 0.5f), Y = ac2s_y(cy - hh * 0.5f), W = ww * S2.s, H = hh * S2.s;
    acr_hud_rect(X, Y, W, H, body[0], body[1], body[2], 200, 1);
    acr_hud_rect(X, Y, W, H, rim[0], rim[1], rim[2], 255, 0);
    acr_hud_rect(X + 1, Y + 1, W - 2, H - 2, rim[0], rim[1], rim[2], 120, 0);
    return k >= 1;
}

/* AC2's titled window: the title in a tab of the rim colour along the top. 1 when fully open. */
static int ac2s_window(int style, float x, float y, float w, float h, const char *title, int delay) {
    const uint8_t (*c)[3] = k_ac2_style[style < 0 || style > 5 ? 0 : style];
    if (!ac2s_box(x, y, w, h, c[0], c[1], delay)) return 0;
    if (title && title[0]) {
        const float tw = 16.0f * (float)SDL_strlen(title) + 12;
        acr_hud_rect(ac2s_x(x), ac2s_y(y), tw, 20, c[0][0], c[0][1], c[0][2], 255, 1);
        acr_hud_text_size(ac2s_x(x) + 6, ac2s_y(y) + 2, title, 16, AC2S_WHITE, 255);
    }
    return 1;
}

static void ac2s_text(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text_size(ac2s_x(x), ac2s_y(y), t, size, r, g, b, 255);
}
static void ac2s_text_right(float rx, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text_size(ac2s_x(rx) - size * (float)SDL_strlen(t), ac2s_y(y), t, size, r, g, b, 255);
}

/* Lines of body text as AC2's printer (0x253420) lays them out: '\n' (the
 * disc's "@/") starts a line 24 down, a space moves 12 across (the leading
 * ones too: the profile's first six lines start 12 spaces in, beside the
 * emblem), text at 12 px. Long lines wrap at a space. Lines `first` to
 * `first + rows - 1` are drawn; returns how many lines the text has. */
static int ac2s_lines(float x, float y, float w, int first, int rows, const char *t) {
    const float cw = 12.0f;   /* AC2's advance, in AC2 pixels */
    char line[128];
    int n = 0;
    for (const char *p = t; *p;) {
        int lead = 0;
        while (p[lead] == ' ') ++lead;
        const int cols = (int)((w - cw * (float)lead) / cw);
        const char *q = p + lead;
        int len = 0, cut = -1;
        while (q[len] && q[len] != '\n' && len < (cols > 1 ? cols : 1)) { if (q[len] == ' ') cut = len; ++len; }
        if (q[len] && q[len] != '\n' && cut > 0) len = cut;
        if (n >= first && n < first + rows) {
            SDL_snprintf(line, sizeof line, "%.*s", len < (int)sizeof line - 1 ? len : (int)sizeof line - 1, q);
            acr_hud_text_size(ac2s_x(x + cw * (float)lead), ac2s_y(y + 24.0f * (float)(n - first)), line, cw * S2.s, AC2S_WHITE, 255);
        }
        ++n;
        p = q + len;
        if (*p == '\n' || *p == ' ') ++p;
    }
    return n;
}

static void ac2s_hints(float hud_w, const char *t) {
    const char *m = A.v.message_ms > 0 ? A.v.message : NULL;
    if (m && m[0]) acr_hud_text_size(hud_w * 0.5f - 8.0f * (float)SDL_strlen(m), 442, m, 16, AC2S_RED, 255);
    acr_hud_text_size(hud_w * 0.5f - 6.0f * (float)SDL_strlen(t), 462, t, 12, AC2S_GREY, 255);
}

static const char *ac2s_about(int rank) {   /* by ladder rank; the words are kept by disc rank */
    const acr_gen1_rogue_foe *f = foe_at(rank);
    return f && f->rank < ACR_GEN1_ARENA_PLACES ? g_ac2_about[f->rank] : "";
}

/* ---- the ranking board (AC2 0x253F8C) ----
 * One row a rank: the rank in a box at x 56 (88 x 32), the pilot in a box
 * at x 152 (420 x 32), rows 40.5 apart from y 46, each opening 5 frames
 * after the one above. The game lists ranks 1-50 (the player starts at 50).
 * Row status as the game sets it: beaten (3), the one you can challenge (2,
 * the rank just above yours only), the rest (1). */
#define AC2S_ROWS 10
static void ac2_draw_ladder(float hud_w, int elapsed_ms) {
    int rows[ROWS_MAX];
    const int n = page_rows(rows);
    const int me = my_rank(A.v.arena);
    ac2s_begin(hud_w, elapsed_ms, -1);
    int top = A.v.lcur - AC2S_ROWS / 2;
    if (top > n - AC2S_ROWS) top = n - AC2S_ROWS;
    if (top < 0) top = 0;
    for (int i = 0; i < AC2S_ROWS && top + i < n; ++i) {
        const int rank = rows[top + i];
        const float y = 46.0f + 40.5f * (float)i;
        const int sel = top + i == A.v.lcur;
        const int delay = 5 * i;
        const int a = ac2s_box(56, y, 88, 32, sel ? k_ac2_focus : k_ac2_rank_box, k_ac2_rank_box, delay);
        const int b = ac2s_box(152, y, 420, 32, sel ? k_ac2_focus : k_ac2_name_box, k_ac2_name_box, delay);
        if (!a || !b) continue;
        if (sel) {   /* the focused row: AC2's second colour (orange) over both boxes */
            acr_hud_rect(ac2s_x(56), ac2s_y(y), 88 * S2.s, 32 * S2.s, k_ac2_focus[0], k_ac2_focus[1], k_ac2_focus[2], 70, 1);
            acr_hud_rect(ac2s_x(152), ac2s_y(y), 420 * S2.s, 32 * S2.s, k_ac2_focus[0], k_ac2_focus[1], k_ac2_focus[2], 70, 1);
        }
        char line[64], name[64];
        SDL_snprintf(line, sizeof line, "%d", rank);
        ac2s_text_right(136, y + 8, line, 16, AC2S_WHITE);
        rank_pilot(rank, name, sizeof name);
        const int beaten = rank != me && acr_gen1_arena_defeated(&A.s, A.v.arena, rank);
        const int can = rank != me && fightable(rank) && why_at(rank) == ACR_GEN1_ARENA_OK;
        SDL_snprintf(line, sizeof line, "%.22s", name);
        if (beaten) ac2s_text(164, y + 8, line, 16, AC2S_GREY);
        else if (can) ac2s_text(164, y + 8, line, 16, AC2S_RED);
        else ac2s_text(164, y + 8, line, 16, AC2S_WHITE);
        if (rank == me) ac2s_text_right(560, y + 8, "YOU", 16, k_ac2_focus[0], k_ac2_focus[1], k_ac2_focus[2]);
        else if (can) ac2s_text_right(560, y + 8, "CHALLENGE", 16, AC2S_RED);
    }
    if (top > 0) ac2s_text(584, 52, "^", 16, AC2S_WHITE);
    if (top + AC2S_ROWS < n) ac2s_text(584, 46 + 40.5f * (AC2S_ROWS - 1) + 8, "v", 16, AC2S_WHITE);
    message(hud_w, elapsed_ms);
    ac2s_hints(hud_w, "UP/DOWN: PILOT   A: PROFILE   B: BACK");
}

/* ---- a Raven's profile (AC2 0x255AE8) ----
 * PILOT RANK in a box at (16, 56, 88 x 32), the AC NAME window (112, 56,
 * 304 x 52), the PILOT NAME window (16, 116, 304 x 52) and the pilot's
 * words under them (16, 176, 392 x 216), the emblem beside their first
 * lines. ACR adds the AC on the right (AC2 shows the Raven's AC in its own
 * menu scene). */
static void ac2_draw_profile(float hud_w, int elapsed_ms) {
    const int rank = cursor_rank(), me = my_rank(A.v.arena);
    const acr_gen1_rogue_foe *f = foe_at(rank);
    const int mine = rank == me && A.h;
    ac2s_begin(hud_w, elapsed_ms, rank);
    char line[64];
    if (ac2s_box(16, 56, 88, 32, k_ac2_rank_box, k_ac2_rank_box, 0)) {
        SDL_snprintf(line, sizeof line, "%d", rank);
        ac2s_text_right(96, 64, line, 16, AC2S_WHITE);
    }
    if (ac2s_window(0, 112, 56, 304, 52, "AC NAME", 0)) {
        SDL_snprintf(line, sizeof line, "%.18s", mine ? A.h->ac_name : f ? f->ac : "?");
        ac2s_text(124, 82, line, 16, AC2S_WHITE);
    }
    if (ac2s_window(0, 16, 116, 304, 52, "PILOT NAME", 0)) {
        SDL_snprintf(line, sizeof line, "%.18s", mine ? (A.h->pilot_name[0] ? A.h->pilot_name : "YOU") : f ? f->pilot : "?");
        ac2s_text(28, 142, line, 16, AC2S_WHITE);
    }
    /* the pilot's words: from (box + 16, box + 12) as AC2 prints them
     * (0x2575C8), eight lines a page; the emblem in the space the first six
     * lines leave (12 spaces = 144 x 144). Pages turn every 8 s. */
    const uint32_t em = mine ? 0 : vs_emblem(A.import_dir, A.v.arena, acr_gen1_arena_holder(&A.s, A.v.arena, rank));
    if (ac2s_window(0, 16, 176, 392, 216, NULL, 2)) {
        const char *about = mine ? "" : ac2s_about(rank);
        if (!about || !about[0]) about = mine ? "" : "No profile. RE-IMPORT DISC for AC2.";
        const int lines = ac2s_lines(32, 188, 368, 0, 0, about), pages = (lines + 7) / 8;
        const int page = pages > 1 ? (int)(S2.open_ms / 8000.0f) % pages : 0;
        ac2s_lines(32, 188, 368, page * 8, 8, about);
        if (em && about[0] == ' ' && page == 0)
            acr_hud_sprite(em, 64, 64, 0, 0, 64, 64, ac2s_x(32), ac2s_y(190), 128 * S2.s, 128 * S2.s, 255, 255, 255, 255, ACR_HUD_ALPHA);
        if (pages > 1) {
            char pg[16];
            SDL_snprintf(pg, sizeof pg, "%d/%d", page + 1, pages);
            acr_hud_text_size(ac2s_x(400) - 12.0f * (float)SDL_strlen(pg), ac2s_y(372), pg, 12, AC2S_GREY, 255);
        }
    }
    /* ACR's: the AC */
    if (ac2s_window(2, 424, 56, 200, 336, NULL, 4) && (mine || f)) {
        int parts[SLOT_COUNT];
        for (int k = 0; k < SLOT_COUNT; ++k) parts[k] = mine ? A.h->fitted[k] : f->parts[k];
        if (mine && g_draw_paint)
            g_draw_paint(parts, (const uint8_t (*)[4][3])A.h->paint, ac2s_x(428), ac2s_y(60), 192 * S2.s, 328 * S2.s, 1.0f,
                         profile_yaw(parts), 0, 1.0f);
        else draw_ac_picture(parts, mine ? (const uint8_t (*)[3])A.h->colours : f->colours, ac2s_x(428), ac2s_y(60),
                             192 * S2.s, 328 * S2.s);
    }
    message(hud_w, elapsed_ms);
    const char *hint = "UP/DOWN: PILOT   B: LIST";
    if (!mine && f && fightable(rank)) {
        const acr_gen1_arena_why why = why_at(rank);
        hint = why != ACR_GEN1_ARENA_OK ? acr_gen1_arena_why_text(why) : "UP/DOWN: PILOT   A: CHALLENGE   B: LIST";
    }
    ac2s_hints(hud_w, hint);
}

/* ---- the challenge (AC2 0x2562B4) ----
 * AC2 asks "Challenge opponent?" in a MESSAGE window (168, 158, 304 x 72)
 * and offers its arenas in the BATTLEFIELD window (172, 96, 296 x 236).
 * ACR asks both at once: the stage preview in the BATTLEFIELD window, the
 * question in the MESSAGE window moved under it. */
static void ac2_draw_ask(float hud_w, int elapsed_ms) {
    ac2_draw_profile(hud_w, elapsed_ms);
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 120, 1);
    S2.clock = &S2.ask_ms;
    if (ac2s_window(2, 172, 96, 296, 236, "BATTLEFIELD", 0)) {
        const int id = A.nac2 ? A.ac2_ids[A.ac2_at] : -1;
        stage_list_pick_draw(id, A.ac2_at, A.nac2, ac2s_x(184), ac2s_y(122), 272 * S2.s, 204 * S2.s, 1);
    }
    if (ac2s_window(1, 168, 340, 304, 72, "MESSAGE", 3)) {
        ac2s_text(180, 366, "Challenge opponent?", 16, AC2S_WHITE);
        if (A.nac2) ac2s_text(180, 388, stage_name(A.ac2_ids[A.ac2_at]), 16, AC2S_GREY);
    }
    ac2s_hints(hud_w, "A: FIGHT   B: BACK   LEFT/RIGHT: BATTLEFIELD");
}

/* ---- after the fight (AC2 0x2544A4, 0x253BD8) ----
 * AC2's words: "Credits acquired." (the prize x 100, first win only) and
 * "Special part acquired." in a MESSAGE window (156, 96, 328 x 244). The
 * ARENA REPORT title is AC2's; WIN / LOSE, the rank line and END / RETRY /
 * NEXT are ACR's. */
static void ac2_draw_result(float hud_w, int elapsed_ms) {
    ac2s_begin(hud_w, elapsed_ms, -2);
    char line[96], c[24];
    if (ac2s_window(5, 156, 96, 328, 244, "ARENA REPORT", 0)) {
        if (A.v.pay.won) ac2s_text(176, 128, "WIN", 24, k_ac2_focus[0], k_ac2_focus[1], k_ac2_focus[2]);
        else ac2s_text(176, 128, "LOSE", 24, AC2S_RED);
        SDL_snprintf(line, sizeof line, "%.24s", A.v.pay_foe);
        ac2s_text(176, 164, line, 16, AC2S_WHITE);
        if (A.v.pay.won) {
            SDL_snprintf(line, sizeof line, "PILOT RANK  %d > %d", A.v.pay.old_rank, A.v.pay.new_rank);
            ac2s_text(176, 194, line, 16, AC2S_WHITE);
            if (A.v.pay.money) {
                num((long)A.v.pay.money, c, sizeof c);
                SDL_snprintf(line, sizeof line, "%s C", c);
                ac2s_text(176, 230, line, 16, AC2S_WHITE);
                ac2s_text(176, 254, "Credits acquired.", 16, AC2S_WHITE);
            }
            if (A.v.pay.prize_id >= 0) ac2s_text(176, 284, "Special part acquired.", 16, AC2S_WHITE);
        } else {
            SDL_snprintf(line, sizeof line, "PILOT RANK  %d", A.v.pay.old_rank);
            ac2s_text(176, 194, line, 16, AC2S_WHITE);
        }
    }
    static const char *const k_word[3] = { "END", "RETRY", "NEXT" };
    int items[3];
    const int n = result_items(items);
    if (A.v.rcur >= n) A.v.rcur = n - 1;
    const float bw = 96, gap = 16, bx = 320 - (n * bw + (n - 1) * gap) * 0.5f;
    for (int i = 0; i < n; ++i) {
        const float ix = bx + (float)i * (bw + gap);
        const int sel = i == A.v.rcur;
        if (!ac2s_box(ix, 356, bw, 32, sel ? k_ac2_focus : k_ac2_rank_box, k_ac2_name_box, 4 + 2 * i)) continue;
        if (sel) acr_hud_rect(ac2s_x(ix), ac2s_y(356), bw * S2.s, 32 * S2.s, k_ac2_focus[0], k_ac2_focus[1], k_ac2_focus[2], 70, 1);
        const char *t = k_word[items[i]];
        const float tx = ix + bw * 0.5f - 8.0f * (float)SDL_strlen(t) / S2.s;
        if (!item_ok(items[i])) ac2s_text(tx, 364, t, 16, AC2S_GREY);
        else ac2s_text(tx, 364, t, 16, AC2S_WHITE);
    }
    ac2s_hints(hud_w, "LEFT / RIGHT: CHOOSE   A: OK");
}
