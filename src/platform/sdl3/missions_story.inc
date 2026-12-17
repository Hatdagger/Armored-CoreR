/* The Calder City story (2026-12-17, docs/CAMPAIGN.md; the chapters, mail
 * and ending are src/gen1/acr_gen1_story.c). Included by missions.c, after
 * its helpers, so it shares the screen's state (M) and the record.
 *
 * MISSIONS > CALDER CITY STORY lists the chapters reached: the cleared ones
 * (fly them again; nothing moves) and the open one. Later chapters show as
 * "???". A chapter is flown as its mission file always is; its briefing
 * gets the story's pages in front and the chapter's title as its name. Won
 * from this folder, the open chapter clears: its mail arrives, and after
 * an arc's last one the report leads to that arc's ending pages, then its
 * bonus. Arc 2 (The Winter Line, chapters 11-20) follows arc 1 in the same
 * list, which scrolls. */

/* missions.c's drawing helpers, defined after this file */
static void header(float hud_w, const char *title);
static void panel(float x, float y, float w, float h);
static void row_bar(float x, float y, float w);
static void text_right(float rx, float y, const char *t, uint8_t r, uint8_t g, uint8_t b);
static void hints(const char *t);

/* The list row a chapter flies: its mission, else `alt` when the mission
 * is missing or can't be flown with this import; -1 when neither exists. */
static int story_row(int c) {
    if (c < 0 || c >= acr_gen1_story_count) return -1;
    const acr_gen1_story_chapter *k = &acr_gen1_story_chapters[c];
    int main_ = -1, alt = -1;
    for (int i = 0; i < M.list.count; ++i) {
        if (!SDL_strcasecmp(M.list.m[i].id, k->mission)) main_ = i;
        if (k->alt && !SDL_strcasecmp(M.list.m[i].id, k->alt)) alt = i;
    }
    if (main_ >= 0 && M.list.m[main_].playable) return main_;
    if (alt >= 0 && M.list.m[alt].playable) return alt;
    return main_ >= 0 ? main_ : alt;
}

static int story_reached(void) { return acr_gen1_story_reached(&g_record.story); }
static int story_end_arc(void) { return acr_gen1_story_ending_due(&g_record.story); }   /* the arc whose ending shows next, -1 none */

static void story_open_folder(void) {
    M.nvis = story_reached();
    for (int k = 0; k < M.nvis; ++k) M.vis[k] = story_row(k);
    M.later = 0;
    /* the open chapter first under the cursor */
    const int cur = acr_gen1_story_current(&g_record.story);
    M.pos = cur >= 0 ? cur : 0;
    M.top = 0;
    scroll_to_cursor();   /* two arcs are more rows than the list shows */
    M.cur = M.nvis && M.vis[M.pos] >= 0 ? M.vis[M.pos] : 0;
}

/* Chapter c's briefing: the mission as rolled, with the story's pages
 * first and the chapter as its name. */
static void story_brief(int c, int row, acr_gen1_mission_info *out) {
    as_rolled(row, out);
    const acr_gen1_story_chapter *k = &acr_gen1_story_chapters[c];
    char page[ACR_GEN1_MISSION_PAGES][ACR_GEN1_MISSION_TEXT];
    int n = 0;
    for (int i = 0; i < ACR_GEN1_STORY_PAGES && k->page[i] && n < ACR_GEN1_MISSION_PAGES; ++i)
        SDL_strlcpy(page[n++], k->page[i], ACR_GEN1_MISSION_TEXT);
    for (int i = 0; i < out->pages && n < ACR_GEN1_MISSION_PAGES; ++i) SDL_strlcpy(page[n++], out->page[i], ACR_GEN1_MISSION_TEXT);
    SDL_memcpy(out->page, page, sizeof page);
    out->pages = (uint8_t)n;
    SDL_snprintf(out->name, sizeof out->name, "CH %d: %s", c + 1, k->title);
    SDL_strlcpy(out->sender, k->sender, sizeof out->sender);
}

static int story_playable(int row) { return row >= 0 && M.list.m[row].playable && !locked(&M.list.m[row]); }

static void story_skip(void) {   /* a chapter this import can't fly: X moves the story on without it */
    const int c = acr_gen1_story_current(&g_record.story);
    if (c < 0 || M.pos != c) return;
    const int r = acr_gen1_story_won(&g_record.story, c);
    SDL_Log("missions: story chapter %d skipped (its mission can't be flown here)", c + 1);
    g_record_dirty = 1;
    if (r == 2 && story_end_arc() >= 0) { M.story_end_due = 1; M.story_page = 0; M.story_ms = 0; M.screen = MS_STORY_END; return; }
    story_open_folder();
}

static missions_command story_list_input(garage_action a) {
    /* An ending that was due but never seen (the game was closed on the
     * report, or a save from before this arc's ending): the first press here
     * shows it. */
    if (story_end_arc() >= 0 && a != GA_CANCEL) {
        M.story_end_due = 1; M.story_page = 0; M.story_ms = 0;
        M.screen = MS_STORY_END;
        return MC_NONE;
    }
    if (a == GA_UP || a == GA_DOWN) {
        M.pos = step(M.pos, M.nvis, a);
        M.cur = M.nvis && M.vis[M.pos] >= 0 ? M.vis[M.pos] : 0;
        scroll_to_cursor();
        return MC_NONE;
    }
    if (a == GA_CANCEL) { M.screen = MS_FOLDERS; return MC_NONE; }
    if (!M.nvis) return MC_NONE;
    const int row = M.vis[M.pos];
    if (a == GA_EXTRA) {
        if (!story_playable(row) && M.pos == acr_gen1_story_current(&g_record.story)) story_skip();
        else M.snd = -2;
        return MC_NONE;
    }
    if (a == GA_OK || a == GA_INFO) {
        if (row < 0) { say("THIS CHAPTER'S MISSION IS NOT IN THIS BUILD. X: SKIP IT."); return MC_NONE; }
        story_brief(M.pos, row, &M.shown);
        M.view_only = !story_playable(row);
        M.page = 0;
        load_pictures(row);
        M.screen = MS_BRIEF;
    }
    return MC_NONE;
}

static void draw_story_list(float hud_w) {
    header(hud_w, k_folder_name[MF_STORY]);
    const float x = 40, w = SDL_max(560.0f, SDL_min(hud_w - 80.0f, 760.0f));
    panel(x - 16, 48, w + 32, 34 + 22.0f * LIST_ROWS);
    acr_hud_text(x, 56, "CHAPTER", DIM);
    acr_hud_text(x + 212, 56, "MISSION", DIM);
    text_right(x + w - 120, 56, "REWARD", DIM);
    text_right(x + w, 56, "STATUS", DIM);
    const int cur = acr_gen1_story_current(&g_record.story);
    for (int c = M.top; c < acr_gen1_story_count && c < M.top + LIST_ROWS; ++c) {
        const float y = 78 + 22.0f * (float)(c - M.top);
        char line[64];
        if (c >= M.nvis) {   /* not reached yet */
            SDL_snprintf(line, sizeof line, "%2d  ???", c + 1);
            acr_hud_text(x, y, line, 90, 100, 110);
            continue;
        }
        const int row = M.vis[c], sel = c == M.pos, on_ = story_playable(row);
        if (sel) row_bar(x, y, w + 12);
        const uint8_t r = on_ ? (sel ? 255 : 220) : 120, g = on_ ? (sel ? 220 : 230) : 135, b = on_ ? (sel ? 120 : 235) : 145;
        SDL_snprintf(line, sizeof line, "%2d  %s", c + 1, acr_gen1_story_chapters[c].title);
        acr_hud_text(x, y, line, r, g, b);
        if (row >= 0) {
            const acr_gen1_mission_info *m = &M.list.m[row];
            char nm[48];
            upper(m->name, nm, sizeof nm);
            nm[w >= 700 ? 24 : 17] = 0;
            acr_hud_text(x + 212, y, nm, on_ ? 220 : 120, on_ ? 230 : 135, on_ ? 235 : 145);
            char cr[24];
            num(m->reward, cr, sizeof cr);
            SDL_snprintf(line, sizeof line, "%s C", cr);
            text_right(x + w - 120, y, line, on_ ? 220 : 120, on_ ? 230 : 135, on_ ? 235 : 145);
        }
        static const uint8_t good[3] = { GOOD }, bad[3] = { BAD }, hi[3] = { HILITE };
        const uint8_t *k = c < cur || cur < 0 ? good : on_ ? hi : bad;
        text_right(x + w, y, c < cur || cur < 0 ? "CLEARED" : on_ ? "NEW" : "NEEDS DISC", k[0], k[1], k[2]);
    }
    const float ry = 48 + 34 + 22.0f * LIST_ROWS + 8;
    panel(x - 16, ry, w + 32, 44);
    char line[96];
    {   /* the arc under the cursor, and how far along it is */
        const int a = acr_gen1_story_arc_of(M.pos);
        const acr_gen1_story_arc *k = &acr_gen1_story_arcs[a];
        const int done = SDL_clamp((int)g_record.story.cleared - k->first, 0, k->count);
        SDL_snprintf(line, sizeof line, "ARC %d: %s   CLEARED %d / %d%s", a + 1, k->name, done, k->count,
                     g_record.story.finished > a ? "   STORY CLEAR" : "");
    }
    acr_hud_text(x, ry + 10, line, WHITE);
    if (M.top > 0) text_right(x + w, ry + 10, "MORE ABOVE", DIM);
    else if (acr_gen1_story_count > LIST_ROWS) text_right(x + w, ry + 10, "MORE BELOW", DIM);
    acr_hud_text(x, ry + 26, cur >= 0 ? "WIN THE NEW CHAPTER TO GO ON. CLEARED ONES CAN BE FLOWN AGAIN."
                                      : "EVERY CHAPTER CAN BE FLOWN AGAIN.", DIM);
    const int skip = cur >= 0 && M.pos == cur && M.nvis && !story_playable(M.vis[M.pos]);
    hints(skip ? "UP/DOWN: CHOOSE   A: BRIEFING   X: SKIP CHAPTER   B: BACK" : "UP/DOWN: CHOOSE   A: BRIEFING   B: BACK");
}

/* After a fight flown from the story folder (missions_fight_over). */
static void story_after_fight(int success) {
    const int c = M.fly_story - 1;
    M.fly_story = 0;
    if (c < 0 || !success) return;
    const int r = acr_gen1_story_won(&g_record.story, c);
    if (!r) return;
    g_record_dirty = 1;
    SDL_Log("missions: story chapter %d cleared%s", c + 1, r == 2 ? ": the ending is next" : "");
    mail_game_arrived(acr_gen1_story_chapters[c].mail.from);
    if (r == 2 && story_end_arc() >= 0) { M.story_end_due = 1; M.story_page = 0; M.story_ms = 0; }
}

static const char *const *story_end_text(void) {   /* the due arc's ending pages (NULL: none due) */
    const int a = story_end_arc();
    return a >= 0 ? acr_gen1_story_arcs[a].ending : NULL;
}
static int story_end_pages(void) {
    const char *const *t = story_end_text();
    int n = 0;
    while (t && n < ACR_GEN1_STORY_ENDING_PAGES && t[n]) ++n;
    return n;
}

#define STORY_PAGE_MIN_MS 1200   /* A moves on after this */

static missions_command story_end_input(garage_action a) {
    if (a != GA_OK || M.story_ms < STORY_PAGE_MIN_MS) return MC_NONE;
    if (++M.story_page < story_end_pages()) { M.story_ms = 0; return MC_NONE; }
    const int arc = story_end_arc();
    const int32_t bonus = acr_gen1_story_finish(&g_record.story);
    if (bonus && M.h) {
        const int64_t cr = (int64_t)M.h->credits + bonus;
        M.h->credits = (int32_t)(cr > ACR_GEN1_CREDITS_TOP ? ACR_GEN1_CREDITS_TOP : cr);
        SDL_Log("missions: Calder City story arc %d finished: %d C bonus", arc + 1, (int)bonus);
        mail_game_arrived(acr_gen1_story_arcs[arc].epilogue->from);
    }
    g_record_dirty = 1;
    /* a save that cleared arc 2 with arc 1's ending still unseen: that one next */
    if (story_end_arc() >= 0) { M.story_page = 0; M.story_ms = 0; return MC_NONE; }
    M.story_end_due = 0;
    if (M.folder == MF_STORY) story_open_folder();
    M.screen = MS_LIST;
    g_home_open = 1;
    return MC_LEAVE;
}

static void draw_story_end(float hud_w, int elapsed_ms) {
    M.story_ms += elapsed_ms;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 255, 1);
    const int n = story_end_pages();
    const char *t = M.story_page < n ? story_end_text()[M.story_page] : "";
    const int a = SDL_min(255, M.story_ms * 255 / 900);
    const int last = M.story_page == n - 1;
    const float size = last ? 18.0f : 12.0f;
    int lines = 1;
    for (const char *s = t; *s; ++s) lines += *s == '\n';
    float y = 240.0f - (float)lines * size * 0.8f;
    while (*t) {
        const char *nl = SDL_strchr(t, '\n');
        const size_t len = nl ? (size_t)(nl - t) : SDL_strlen(t);
        char line[64];
        SDL_strlcpy(line, t, SDL_min(len + 1, sizeof line));
        /* the font advances one size per character */
        acr_hud_text_size(hud_w * 0.5f - size * (float)SDL_strlen(line) * 0.5f, y, line, size,
                          last ? 255 : 230, last ? 236 : 230, last ? 120 : 225, (uint8_t)a);
        y += size * 1.6f;
        t = nl ? nl + 1 : t + len;
    }
    if (M.story_ms >= STORY_PAGE_MIN_MS) {
        char hint[48];
        SDL_snprintf(hint, sizeof hint, "%d / %d   A: CONTINUE", M.story_page + 1, n);
        hints(hint);
    }
}

/* The story's mail in MAIL > ARMORED CORE [R] (mail.h). */
static int story_mail_count(void) { return acr_gen1_story_mail_count(&g_record.story); }
static void story_mail_get(int i, const char **from, const char **subject, const char **body, int *read) {
    uint32_t bit;
    const acr_gen1_story_mail *m = acr_gen1_story_mail_at(&g_record.story, i, &bit);
    if (!m) return;
    *from = m->from; *subject = m->subject; *body = m->body;
    *read = (g_record.story.read & bit) != 0;
}
static void story_mail_read(int i) {
    uint32_t bit;
    if (!acr_gen1_story_mail_at(&g_record.story, i, &bit)) return;
    g_record.story.read |= bit;
    g_record_dirty = 1;
}
static const mail_game k_story_mail_source = { story_mail_count, story_mail_get, story_mail_read, NULL };
static void story_mail_register(void) { mail_set_game(MAIL_FOLDER_ACR, &k_story_mail_source); }
