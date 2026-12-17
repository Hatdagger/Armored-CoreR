/* GARAGE > ASSEMBLY > BUILDS (X / Square): the player's saved builds.
 * Included by garage.c after the CRT pop-up helpers. Design: docs/BUILDS.md
 * (user, 2026-12-01): pick a saved build or save the AC as a new one; all
 * parts are shared between builds; builds can be renamed (AC and pilot),
 * moved, sorted and put in folders. A small window inside the ASSEMBLY CRT,
 * sized for a 4:3 CRT at 240p (text 11-13 on the 480 grid).
 * Revert: docs/CHANGELOG.md, 2026-12-01 (saved builds). */

enum { BLD_LIST, BLD_ACTIONS, BLD_KEYS, BLD_DELETE, BLD_MOVE, BLD_SORT, BLD_TO_FOLDER, BLD_SHARE };
/* What the keyboard is naming. */
enum { KB_AC = 1, KB_PILOT, KB_NEW_FOLDER, KB_FOLDER, KB_CODE };
/* Sharing (BLD_SHARE window): upload or import, and how it went. */
enum { BSH_UPLOAD = 1, BSH_IMPORT };
enum { BSH_WAIT = 1, BSH_DONE, BSH_FAILED };

/* List rows: a negative entry is a command or a folder, else a build index. */
#define BR_BACK      (-1)
#define BR_NEW       (-2)
#define BR_NEW_DIR   (-3)
#define BR_IMPORT    (-4)   /* IMPORT A BUILD (CODE): docs/BUILDS.md, shared builds */
#define BR_DIR(f)    (-10 - (f))   /* folder 1..MAX */
#define BR_IS_DIR(r) ((r) <= -11)
#define BR_DIR_OF(r) (-10 - (r))
#define BLD_ROWS_MAX (ACR_GEN1_BUILD_MAX + ACR_GEN1_FOLDER_MAX + 3)
#define BLD_SHOWN 11                /* rows visible at once */

static int bld_rows(const garage_ui *ui, const garage_data *d, int out[BLD_ROWS_MAX]) {
    const acr_gen1_builds *s = d->builds;
    int n = 0;
    if (ui->bld_folder) out[n++] = BR_BACK;
    out[n++] = BR_NEW;
    if (!ui->bld_folder) {
        out[n++] = BR_NEW_DIR;
        out[n++] = BR_IMPORT;
        for (int f = 1; f <= ACR_GEN1_FOLDER_MAX; ++f) if (s->folder[f - 1][0]) out[n++] = BR_DIR(f);
    }
    for (int i = 0; i < s->count; ++i) if (s->b[i].folder == ui->bld_folder) out[n++] = i;
    return n;
}

static int bld_folder_count(const acr_gen1_builds *s, int f) {
    int n = 0;
    for (int i = 0; i < s->count; ++i) n += s->b[i].folder == f;
    return n;
}

static const char *const k_build_actions[] = {
    "LOAD", "SAVE CURRENT AC OVER IT", "RENAME AC", "RENAME PILOT", "MOVE UP / DOWN", "PUT IN FOLDER", "UPLOAD (SHARE CODE)", "DELETE"
};
enum { BA_LOAD, BA_OVER, BA_REN_AC, BA_REN_PILOT, BA_MOVE, BA_FOLDER, BA_UPLOAD, BA_DELETE, BA_COUNT };
static const char *const k_folder_actions[] = { "OPEN", "RENAME FOLDER", "DELETE FOLDER" };
enum { FA_OPEN, FA_RENAME, FA_DELETE, FA_COUNT };
static const char *const k_sort_names[ACR_GEN1_SORT_COUNT] = { "BY NAME (A-Z)", "NEWEST FIRST", "OLDEST FIRST" };

/* The on-screen keyboard: 10 x 4 characters, then SPACE / DEL / DONE. */
static const char k_keys[4][11] = { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ0123", "456789-./'" };
#define KB_COLS 10
#define KB_ROWS 5

static void bld_cursor_clamp(garage_ui *ui, int n) {
    if (ui->bld_cur >= n) ui->bld_cur = n - 1;
    if (ui->bld_cur < 0) ui->bld_cur = 0;
    if (ui->bld_cur < ui->bld_top) ui->bld_top = ui->bld_cur;
    if (ui->bld_cur >= ui->bld_top + BLD_SHOWN) ui->bld_top = ui->bld_cur - BLD_SHOWN + 1;
}

/* Opens on the build last loaded or saved (in its folder), so a swap back
 * is a short trip (owner's QoL pass, 2026-12-17). */
static void bld_open(garage_ui *ui, const garage_data *d) {
    ui->bld_open = 1;
    ui->bld_step = BLD_LIST;
    ui->bld_folder = 0;
    ui->bld_cur = ui->bld_top = 0;
    ui->specs_open = 0;
    const acr_gen1_builds *s = d->builds;
    for (int i = 0; s && s->active && i < s->count; ++i) {
        if (s->b[i].id != s->active) continue;
        ui->bld_folder = s->b[i].folder;
        int rows[BLD_ROWS_MAX];
        const int n = bld_rows(ui, d, rows);
        for (int k = 0; k < n; ++k) if (rows[k] == i) ui->bld_cur = k;
        bld_cursor_clamp(ui, n);
        break;
    }
}

static void kb_start(garage_ui *ui, int target, const char *text, int max) {
    ui->bld_step = BLD_KEYS;
    ui->kb_target = target;
    ui->kb_max = max;
    SDL_strlcpy(ui->kb_text, text, sizeof ui->kb_text);
    if ((int)SDL_strlen(ui->kb_text) > max) ui->kb_text[max] = 0;
    ui->kb_x = ui->kb_y = 0;
}

/* ---- sharing (docs/BUILDS.md): UPLOAD gives a code, IMPORT takes one ---- */

static uint32_t bld_new_id(void);

static void share_start(garage_ui *ui, int kind, const char *method, const char *path, const char *body) {
    if (ui->share_req) relay_free((relay_req *)ui->share_req);
    ui->share_req = NULL;
    ui->share_kind = kind;
    ui->share_code[0] = 0;
    ui->bld_step = BLD_SHARE;
    if (!relay_url()[0]) {
        ui->share_state = BSH_FAILED;
        SDL_strlcpy(ui->share_msg, "THIS BUILD OF THE GAME HAS NO SHARING SERVER.", sizeof ui->share_msg);
        return;
    }
    ui->share_req = relay_start(method, path, body, NULL);
    ui->share_state = ui->share_req ? BSH_WAIT : BSH_FAILED;
    SDL_strlcpy(ui->share_msg, ui->share_req ? (kind == BSH_UPLOAD ? "UPLOADING..." : "DOWNLOADING...")
                                             : "COULDN'T START THE CONNECTION.", sizeof ui->share_msg);
}

/* UPLOAD: the build's [build] section and this save's player id (made on
 * the first upload), so a later upload of the same build replaces it. */
static garage_command share_upload(garage_ui *ui, garage_data *d, int i) {
    acr_gen1_builds *s = d->builds;
    garage_command c = GC_NONE;
    if (!s->player[0]) {
        SDL_snprintf(s->player, sizeof s->player, "%08x%08x", (unsigned)SDL_rand_bits(), (unsigned)(SDL_rand_bits() ^ (Uint32)SDL_GetTicks()));
        c = GC_CHANGED;   /* saved with the save */
    }
    char text[4096];
    acr_gen1_build_share_write(&s->b[i], s->player, text, sizeof text);
    share_start(ui, BSH_UPLOAD, "POST", "/v1/builds", text);
    sfx_ui(SFX_UI_OK);
    return c;
}

/* IMPORT: the code typed in (any case, dash optional). */
static garage_command share_import(garage_ui *ui, const char *typed) {
    char code[12];
    int n = 0;
    for (const char *p = typed; *p && n < 8; ++p)
        if ((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9')) code[n++] = *p;
    code[n] = 0;
    if (n != 8) { say(ui, "A CODE IS 8 LETTERS AND NUMBERS, LIKE K7QX-M2PD."); sfx_ui(SFX_UI_BACK); return GC_NONE; }
    char path[48];
    SDL_snprintf(path, sizeof path, "/v1/builds/%.4s-%.4s", code, code + 4);
    share_start(ui, BSH_IMPORT, "GET", path, NULL);
    SDL_snprintf(ui->share_code, sizeof ui->share_code, "%.4s-%.4s", code, code + 4);
    sfx_ui(SFX_UI_OK);
    return GC_NONE;
}

/* Each frame while the window is open: picks up the answer. An import is
 * added to the list here; share_dirty makes the next input save it. */
static void share_poll(garage_ui *ui, const garage_data *d) {
    int status;
    const char *body;
    if (!ui->share_req || !relay_done((relay_req *)ui->share_req, &status, &body)) return;
    if (ui->share_kind == BSH_UPLOAD) {
        if (status == 200) {
            char code[16], again[4];
            relay_value(body, "code", code, sizeof code);
            relay_value(body, "replaced", again, sizeof again);
            SDL_strlcpy(ui->share_code, code, sizeof ui->share_code);
            ui->share_state = code[0] ? BSH_DONE : BSH_FAILED;
            SDL_strlcpy(ui->share_msg, again[0] == '1' ? "UPDATED: THE OLDER UPLOAD OF THIS BUILD IS REPLACED. SAME CODE."
                                                      : "ANYONE CAN IMPORT IT WITH THIS CODE.", sizeof ui->share_msg);
        } else {
            ui->share_state = BSH_FAILED;
            char why[48];
            relay_value(body, "error", why, sizeof why);   /* the relay's reason, if it gave one */
            for (char *c = why; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
            if (status == 429) SDL_strlcpy(ui->share_msg, "TOO MANY UPLOADS TODAY. TRY TOMORROW.", sizeof ui->share_msg);
            /* the relay's moderation (docs/MODERATION.md) */
            else if (status == 403 && SDL_strstr(why, "NAME NOT ALLOWED"))
                SDL_strlcpy(ui->share_msg, "A NAME IN THIS BUILD ISN'T ALLOWED. RENAME IT AND TRY AGAIN.", sizeof ui->share_msg);
            else if (status == 403 && SDL_strstr(why, "UPLOADS BLOCKED"))
                SDL_strlcpy(ui->share_msg, "UPLOADS FROM THIS SAVE ARE BLOCKED.", sizeof ui->share_msg);
            else if (status == 0) SDL_strlcpy(ui->share_msg, "COULDN'T REACH THE SHARING SERVER.", sizeof ui->share_msg);
            else SDL_snprintf(ui->share_msg, sizeof ui->share_msg, "THE SERVER REFUSED THE UPLOAD (%d%s%s).", status,
                              why[0] ? ": " : "", why);
            SDL_Log("builds: upload refused, status %d: %.200s", status, body);
        }
    } else {
        acr_gen1_saved_build b;
        acr_gen1_builds *s = d->builds;
        if (status == 200 && acr_gen1_build_share_read(body, &b)) {
            const int i = acr_gen1_builds_insert(s, &b, ui->bld_folder, bld_new_id());
            if (i < 0) {
                ui->share_state = BSH_FAILED;
                SDL_strlcpy(ui->share_msg, "BUILD LIST FULL: DELETE ONE FIRST.", sizeof ui->share_msg);
            } else {
                ui->share_state = BSH_DONE;
                ui->share_dirty = 1;
                const uint32_t miss = acr_gen1_build_missing(d->hangar, d->cat, &s->b[i]);
                int k = 0;
                for (int j = 0; j <= ACR_GEN1_SLOT_COUNT; ++j) k += (miss >> j) & 1;
                if (k) SDL_snprintf(ui->share_msg, sizeof ui->share_msg, "IMPORTED %s. %d PART%s YOU DON'T OWN (AMBER).",
                                    s->b[i].ac_name, k, k == 1 ? "" : "S");
                else SDL_snprintf(ui->share_msg, sizeof ui->share_msg, "IMPORTED %s. YOU OWN EVERY PART.", s->b[i].ac_name);
            }
        } else {
            ui->share_state = BSH_FAILED;
            if (status == 404 && body && SDL_strstr(body, "removed")) SDL_strlcpy(ui->share_msg, "THAT BUILD WAS TAKEN DOWN.", sizeof ui->share_msg);
            else if (status == 404) SDL_strlcpy(ui->share_msg, "NO BUILD HAS THAT CODE.", sizeof ui->share_msg);
            else if (status == 0) SDL_strlcpy(ui->share_msg, "COULDN'T REACH THE SHARING SERVER.", sizeof ui->share_msg);
            else if (status == 200) SDL_strlcpy(ui->share_msg, "THAT ISN'T A BUILD THIS GAME CAN READ.", sizeof ui->share_msg);
            else SDL_snprintf(ui->share_msg, sizeof ui->share_msg, "THE SERVER SAID NO (%d).", status);
            SDL_Log("builds: import failed, status %d: %.200s", status, body);
        }
    }
    relay_free((relay_req *)ui->share_req);
    ui->share_req = NULL;
    sfx_ui(ui->share_state == BSH_DONE ? SFX_UI_OK : SFX_UI_BACK);
}

/* The keyboard's DONE: puts the name where it goes. */
static garage_command kb_done(garage_ui *ui, garage_data *d) {
    acr_gen1_builds *s = d->builds;
    char name[24];
    SDL_strlcpy(name, ui->kb_text, sizeof name);
    for (int n = (int)SDL_strlen(name); n > 0 && name[n - 1] == ' '; --n) name[n - 1] = 0;   /* no trailing spaces */
    garage_command c = GC_CHANGED;
    if (ui->kb_target == KB_CODE) return share_import(ui, ui->kb_text);
    if (ui->kb_target == KB_AC || ui->kb_target == KB_PILOT) {
        if (!name[0]) { say(ui, "A NAME CAN'T BE EMPTY."); sfx_ui(SFX_UI_BACK); return GC_NONE; }
        acr_gen1_saved_build *b = &s->b[ui->bld_index];
        char *dst = ui->kb_target == KB_AC ? b->ac_name : b->pilot_name;
        SDL_strlcpy(dst, name, sizeof b->ac_name);
        if (b->id == s->active) {   /* the AC in the garage is this build: it takes the name too */
            SDL_strlcpy(ui->kb_target == KB_AC ? d->hangar->ac_name : d->hangar->pilot_name, name, sizeof d->hangar->ac_name);
        }
        say(ui, ui->kb_target == KB_AC ? "AC RENAMED." : "PILOT RENAMED.");
    } else if (ui->kb_target == KB_NEW_FOLDER) {
        if (!acr_gen1_folder_add(s, name)) { say(ui, "NO ROOM FOR ANOTHER FOLDER."); c = GC_NONE; }
        else say(ui, "FOLDER MADE.");
    } else if (ui->kb_target == KB_FOLDER) {
        SDL_strlcpy(s->folder[ui->bld_index - 1], name[0] ? name : "FOLDER", ACR_GEN1_FOLDER_NAME);
        say(ui, "FOLDER RENAMED.");
    }
    sfx_ui(c == GC_CHANGED ? SFX_UI_OK : SFX_UI_BACK);
    ui->bld_step = BLD_LIST;
    return c;
}

static garage_command kb_input(garage_ui *ui, garage_data *d, garage_action a) {
    const int len = (int)SDL_strlen(ui->kb_text);
    switch (a) {
    case GA_UP: ui->kb_y = (ui->kb_y + KB_ROWS - 1) % KB_ROWS; sfx_ui(SFX_UI_CURSOR); break;
    case GA_DOWN: ui->kb_y = (ui->kb_y + 1) % KB_ROWS; sfx_ui(SFX_UI_CURSOR); break;
    case GA_LEFT: ui->kb_x = (ui->kb_x + KB_COLS - 1) % KB_COLS; sfx_ui(SFX_UI_CURSOR); break;
    case GA_RIGHT: ui->kb_x = (ui->kb_x + 1) % KB_COLS; sfx_ui(SFX_UI_CURSOR); break;
    case GA_CANCEL:   /* B: delete a letter */
        if (len) { ui->kb_text[len - 1] = 0; sfx_ui(SFX_UI_CURSOR); }
        else { ui->bld_step = BLD_LIST; sfx_ui(SFX_UI_BACK); }   /* nothing left: give up */
        break;
    case GA_INFO: return kb_done(ui, d);   /* Y: done */
    case GA_EXTRA: ui->bld_step = BLD_LIST; sfx_ui(SFX_UI_BACK); break;   /* X: cancel */
    case GA_OK:
        if (ui->kb_y < 4) {
            if (len < ui->kb_max) { ui->kb_text[len] = k_keys[ui->kb_y][ui->kb_x]; ui->kb_text[len + 1] = 0; sfx_ui(SFX_UI_CURSOR); }
            else sfx_ui(SFX_UI_BACK);
        } else if (ui->kb_x < 4) {   /* SPACE */
            if (len < ui->kb_max && len) { ui->kb_text[len] = ' '; ui->kb_text[len + 1] = 0; sfx_ui(SFX_UI_CURSOR); }
        } else if (ui->kb_x < 7) {   /* DEL */
            if (len) ui->kb_text[len - 1] = 0;
            sfx_ui(SFX_UI_CURSOR);
        } else return kb_done(ui, d);   /* DONE */
        break;
    default: break;
    }
    return GC_NONE;
}

/* A build loaded onto the AC: says what had to stay behind. */
static garage_command bld_load(garage_ui *ui, garage_data *d, int i) {
    acr_gen1_builds *s = d->builds;
    const uint32_t miss = acr_gen1_build_load(d->hangar, d->cat, &s->b[i]);
    s->active = s->b[i].id;
    int n = 0;
    for (int k = 0; k <= ACR_GEN1_SLOT_COUNT; ++k) n += (miss >> k) & 1;
    if (!n) say(ui, "BUILD LOADED.");
    else {
        char line[64];
        SDL_snprintf(line, sizeof line, "LOADED. %d PART%s MISSING: KEPT WHAT WAS FITTED.", n, n == 1 ? "" : "S");
        say(ui, line);
    }
    sfx_ui(SFX_UI_EQUIP);
    ui->bld_open = 0;   /* back to ASSEMBLY to see it */
    return GC_CHANGED;
}

static uint32_t bld_new_id(void) {
    uint32_t id = (uint32_t)SDL_rand_bits() ^ (uint32_t)SDL_GetTicks();
    return id ? id : 1;
}

static garage_command builds_input(garage_ui *ui, garage_data *d, garage_action a) {
    acr_gen1_builds *s = d->builds;
    if (ui->share_dirty) {   /* an import landed: this input saves it */
        ui->share_dirty = 0;
        const garage_command c = builds_input(ui, d, a);
        return c == GC_NONE ? GC_CHANGED : c;
    }
    if (ui->bld_step == BLD_SHARE) {
        if (ui->share_state == BSH_WAIT) {
            if (a == GA_CANCEL) {   /* stop waiting (the request ends by itself) */
                relay_free((relay_req *)ui->share_req);
                ui->share_req = NULL;
                ui->bld_step = BLD_LIST;
                sfx_ui(SFX_UI_BACK);
            }
            return GC_NONE;
        }
        if (a == GA_EXTRA && ui->share_kind == BSH_UPLOAD && ui->share_code[0]) {   /* X: copy the code */
            SDL_SetClipboardText(ui->share_code);
            SDL_strlcpy(ui->share_msg, "CODE COPIED.", sizeof ui->share_msg);
            sfx_ui(SFX_UI_OK);
            return GC_NONE;
        }
        if (a == GA_OK || a == GA_CANCEL) {
            ui->bld_step = BLD_LIST;
            if (ui->share_kind == BSH_IMPORT && ui->share_state == BSH_DONE) {   /* onto the new build */
                int rows_[BLD_ROWS_MAX];
                const int m = bld_rows(ui, d, rows_);
                ui->bld_cur = m - 1;
                bld_cursor_clamp(ui, m);
            }
            sfx_ui(SFX_UI_BACK);
        }
        return GC_NONE;
    }
    if (ui->bld_step == BLD_KEYS) return kb_input(ui, d, a);
    int rows[BLD_ROWS_MAX];
    const int n = bld_rows(ui, d, rows);
    bld_cursor_clamp(ui, n);
    const int row = rows[ui->bld_cur];

    if (ui->bld_step == BLD_MOVE) {   /* the build follows Up / Down; A or B puts it down */
        if (a == GA_UP || a == GA_DOWN) {
            const int j = acr_gen1_builds_move(s, ui->bld_index, a == GA_UP ? -1 : 1);
            if (j != ui->bld_index) {
                ui->bld_index = j;
                const int m = bld_rows(ui, d, rows);
                for (int k = 0; k < m; ++k) if (rows[k] == j) ui->bld_cur = k;
                bld_cursor_clamp(ui, m);
                sfx_ui(SFX_UI_CURSOR);
            }
        } else if (a == GA_OK || a == GA_CANCEL || a == GA_EXTRA) {
            ui->bld_step = BLD_LIST;
            sfx_ui(SFX_UI_OK);
            return GC_CHANGED;
        }
        return GC_NONE;
    }

    if (ui->bld_step == BLD_ACTIONS || ui->bld_step == BLD_SORT || ui->bld_step == BLD_TO_FOLDER || ui->bld_step == BLD_DELETE) {
        int count = ui->bld_step == BLD_SORT ? ACR_GEN1_SORT_COUNT
                  : ui->bld_step == BLD_DELETE ? 2
                  : ui->bld_step == BLD_TO_FOLDER ? ACR_GEN1_FOLDER_MAX + 1
                  : BR_IS_DIR(row) ? FA_COUNT : BA_COUNT;
        if (a == GA_CANCEL || a == GA_EXTRA) { ui->bld_step = BLD_LIST; sfx_ui(SFX_UI_BACK); return GC_NONE; }
        if (a == GA_UP || a == GA_DOWN) {
            do ui->bld_act = (ui->bld_act + (a == GA_UP ? count - 1 : 1)) % count;
            while (ui->bld_step == BLD_TO_FOLDER && ui->bld_act > 0 && !s->folder[ui->bld_act - 1][0]);
            sfx_ui(SFX_UI_CURSOR);
            return GC_NONE;
        }
        if (a != GA_OK) return GC_NONE;
        if (ui->bld_step == BLD_SORT) {
            acr_gen1_builds_sort(s, ui->bld_folder, ui->bld_act);
            ui->bld_step = BLD_LIST;
            say(ui, "SORTED.");
            sfx_ui(SFX_UI_OK);
            return GC_CHANGED;
        }
        if (ui->bld_step == BLD_DELETE) {
            ui->bld_step = BLD_LIST;
            if (ui->bld_act != 1) { sfx_ui(SFX_UI_BACK); return GC_NONE; }   /* NO */
            if (ui->bld_delete_dir) { acr_gen1_folder_delete(s, ui->bld_index); say(ui, "FOLDER DELETED. ITS BUILDS ARE IN THE MAIN LIST."); }
            else { acr_gen1_builds_delete(s, ui->bld_index); say(ui, "BUILD DELETED. ITS PARTS STAY IN THE GARAGE."); }
            sfx_ui(SFX_UI_OK);
            return GC_CHANGED;
        }
        if (ui->bld_step == BLD_TO_FOLDER) {
            s->b[ui->bld_index].folder = (uint8_t)ui->bld_act;
            ui->bld_step = BLD_LIST;
            say(ui, ui->bld_act ? "MOVED TO THE FOLDER." : "MOVED TO THE MAIN LIST.");
            sfx_ui(SFX_UI_OK);
            return GC_CHANGED;
        }
        /* the actions of a folder or a build */
        if (BR_IS_DIR(row)) {
            const int f = BR_DIR_OF(row);
            ui->bld_index = f;
            if (ui->bld_act == FA_OPEN) { ui->bld_folder = f; ui->bld_cur = ui->bld_top = 0; ui->bld_step = BLD_LIST; sfx_ui(SFX_UI_OK); }
            else if (ui->bld_act == FA_RENAME) { kb_start(ui, KB_FOLDER, s->folder[f - 1], ACR_GEN1_FOLDER_NAME - 1); sfx_ui(SFX_UI_OK); }
            else { ui->bld_step = BLD_DELETE; ui->bld_delete_dir = 1; ui->bld_act = 0; sfx_ui(SFX_UI_OK); }
            return GC_NONE;
        }
        ui->bld_index = row;
        switch (ui->bld_act) {
        case BA_LOAD: return bld_load(ui, d, row);
        case BA_OVER:
            acr_gen1_builds_overwrite(s, row, d->hangar);
            ui->bld_step = BLD_LIST;
            say(ui, "CURRENT AC SAVED OVER THE BUILD.");
            sfx_ui(SFX_UI_OK);
            return GC_CHANGED;
        case BA_REN_AC: kb_start(ui, KB_AC, s->b[row].ac_name, 19); sfx_ui(SFX_UI_OK); return GC_NONE;
        case BA_REN_PILOT: kb_start(ui, KB_PILOT, s->b[row].pilot_name, 19); sfx_ui(SFX_UI_OK); return GC_NONE;
        case BA_MOVE: ui->bld_step = BLD_MOVE; sfx_ui(SFX_UI_OK); return GC_NONE;
        case BA_FOLDER: ui->bld_step = BLD_TO_FOLDER; ui->bld_act = s->b[row].folder; sfx_ui(SFX_UI_OK); return GC_NONE;
        case BA_UPLOAD: return share_upload(ui, d, row);
        default: ui->bld_step = BLD_DELETE; ui->bld_delete_dir = 0; ui->bld_act = 0; sfx_ui(SFX_UI_OK); return GC_NONE;
        }
    }

    /* the list */
    switch (a) {
    case GA_UP: case GA_DOWN:
        ui->bld_cur = (ui->bld_cur + (a == GA_UP ? n - 1 : 1)) % n;
        bld_cursor_clamp(ui, n);
        sfx_ui(SFX_UI_CURSOR);
        return GC_NONE;
    case GA_CANCEL:
        if (ui->bld_folder) {   /* out of the folder, onto it */
            const int f = ui->bld_folder;
            ui->bld_folder = 0;
            const int m = bld_rows(ui, d, rows);
            ui->bld_cur = 0;
            for (int k = 0; k < m; ++k) if (rows[k] == BR_DIR(f)) ui->bld_cur = k;
            bld_cursor_clamp(ui, m);
        } else ui->bld_open = 0;
        sfx_ui(SFX_UI_BACK);
        return GC_NONE;
    case GA_EXTRA: ui->bld_open = 0; sfx_ui(SFX_UI_BACK); return GC_NONE;
    case GA_START:   /* Start / T: load the build at once, no menu (2026-12-17) */
        if (row >= 0) return bld_load(ui, d, row);
        return GC_NONE;
    case GA_INFO: ui->bld_step = BLD_SORT; ui->bld_act = 0; sfx_ui(SFX_UI_OK); return GC_NONE;
    case GA_OK:
        if (row == BR_BACK) return builds_input(ui, d, GA_CANCEL);
        if (row == BR_NEW) {
            if (acr_gen1_builds_add(s, d->hangar, ui->bld_folder, bld_new_id()) < 0) {
                say(ui, "BUILD LIST FULL: DELETE ONE OR SAVE OVER ONE.");
                sfx_ui(SFX_UI_BACK);
                return GC_NONE;
            }
            ui->bld_cur = bld_rows(ui, d, rows) - 1;   /* onto the new build */
            bld_cursor_clamp(ui, ui->bld_cur + 1);
            say(ui, "CURRENT AC SAVED AS A NEW BUILD.");
            sfx_ui(SFX_UI_OK);
            return GC_CHANGED;
        }
        if (row == BR_IMPORT) {
            kb_start(ui, KB_CODE, "", 9);
            sfx_ui(SFX_UI_OK);
            return GC_NONE;
        }
        if (row == BR_NEW_DIR) {
            int free = 0;
            for (int f = 0; f < ACR_GEN1_FOLDER_MAX; ++f) free += !s->folder[f][0];
            if (!free) { say(ui, "NO ROOM FOR ANOTHER FOLDER."); sfx_ui(SFX_UI_BACK); return GC_NONE; }
            kb_start(ui, KB_NEW_FOLDER, "", ACR_GEN1_FOLDER_NAME - 1);
            sfx_ui(SFX_UI_OK);
            return GC_NONE;
        }
        ui->bld_step = BLD_ACTIONS;
        ui->bld_act = 0;
        sfx_ui(SFX_UI_OK);
        return GC_NONE;
    default: return GC_NONE;
    }
}

/* ---- drawing ---- */

/* Text in the chosen row's bright green, else the body green. */
static void ptext_on(float x, float y, const char *t, float size, int on) {
    if (on) ptext(x, y, t, size, POP_GB);
    else ptext(x, y, t, size, POP_G);
}

/* What a build's slot holds, short (for the details). */
static void bld_detail_row(const garage_data *d, float x, float w, float y, const char *label, int cat, unsigned idx, int missing) {
    ptext(x, y, label, 10, POP_GD);
    const char *nm = idx == ACR_GEN1_NO_PART ? "--" : part_name(d, cat, (int)idx);
    if (missing) ptext_right(x + w, y, nm, 10, POP_AMBER);
    else ptext_right(x + w, y, nm, 10, POP_G);
}

static void builds_draw(garage_ui *ui, const garage_data *d, float hud_w) {
    share_poll(ui, d);
    const acr_gen1_builds *s = d->builds;
    pop_geo g;
    pop_geo_get(hud_w, &g);
    /* the window covers ASSEMBLY's panes */
    const float x0 = g.cx + POP_PAD, y0 = g.cy + 6, w0 = g.cw - 2 * POP_PAD, h0 = g.ch - 12;
    acr_hud_rect(x0, y0, w0, h0, 0x02, 0x0d, 0x04, 255, 1);
    pane(x0, y0, w0, h0);
    char line[96];
    float tx = x0 + 8;
    tx += tab(tx, y0 + 8, "BUILDS", 13, 26, 1) + 10;
    if (ui->bld_folder) {
        SDL_snprintf(line, sizeof line, "> %s", s->folder[ui->bld_folder - 1]);
        ptext(tx, y0 + 15, line, 12, POP_GB);
    }
    SDL_snprintf(line, sizeof line, "%d / %d", s->count, ACR_GEN1_BUILD_MAX);
    ptext_right(x0 + w0 - 10, y0 + 15, line, 11, POP_GD);

    /* the list on the left, the build's details on the right */
    const float top = y0 + 44, lw = floorf((w0 - 24) * 0.56f), lx = x0 + 8, rx = lx + lw + 8, rw = x0 + w0 - 8 - rx;
    const float rh = 24, bottom = y0 + h0 - 8;
    pane(lx, top, lw, bottom - top);
    pane(rx, top, rw, bottom - top);
    int rows[BLD_ROWS_MAX];
    const int n = bld_rows(ui, d, rows);
    bld_cursor_clamp(ui, n);
    for (int k = 0; k < BLD_SHOWN && ui->bld_top + k < n; ++k) {
        const int r = rows[ui->bld_top + k], on = ui->bld_top + k == ui->bld_cur;
        const float y = top + 6 + k * (rh + 4);
        const int moving = ui->bld_step == BLD_MOVE && r == ui->bld_index;
        if (on) row_focus(lx + 4, y, lw - 8, rh);
        if (moving) acr_hud_rect(lx + 4, y, lw - 8, rh, POP_AMBER, 255, 0);
        const float ty = y + (rh - 12) * 0.5f;
        if (r == BR_BACK) ptext(lx + 12, ty, "< BACK", 12, POP_GD);
        else if (r == BR_NEW) ptext(lx + 12, ty, ui->bld_folder ? "+ SAVE CURRENT AC HERE" : "+ SAVE CURRENT AC", 12, POP_GB);
        else if (r == BR_NEW_DIR) ptext(lx + 12, ty, "+ NEW FOLDER", 12, POP_GD);
        else if (r == BR_IMPORT) ptext(lx + 12, ty, "+ IMPORT A BUILD (CODE)", 12, POP_GD);
        else if (BR_IS_DIR(r)) {
            const int f = BR_DIR_OF(r);
            SDL_snprintf(line, sizeof line, "[ %s ]", s->folder[f - 1]);
            ptext(lx + 12, ty, line, 12, POP_GB);
            SDL_snprintf(line, sizeof line, "%d", bld_folder_count(s, f));
            ptext_right(lx + lw - 12, ty, line, 11, POP_GD);
        } else {
            const acr_gen1_saved_build *b = &s->b[r];
            if (b->id == s->active) ptext(lx + 10, ty, ">", 12, POP_GB);   /* the build the AC came from */
            ptext_on(lx + 24, ty, b->ac_name[0] ? b->ac_name : "AC", 12, on);
            if (acr_gen1_build_missing(d->hangar, d->cat, b)) ptext_right(lx + lw - 12, ty, "!", 12, POP_AMBER);
        }
    }
    if (ui->bld_top > 0) ptext_right(lx + lw - 8, top - 12, "^", 11, POP_GD);
    if (ui->bld_top + BLD_SHOWN < n) ptext_right(lx + lw - 8, bottom + 1, "v", 11, POP_GD);

    /* details of the build under the cursor */
    const int r = rows[ui->bld_cur];
    const float dx = rx + 10, dw = rw - 20;
    float y = top + 10;
    if (r >= 0) {
        const acr_gen1_saved_build *b = &s->b[r];
        const uint32_t miss = acr_gen1_build_missing(d->hangar, d->cat, b);
        ptext(dx, y, b->ac_name, 12, POP_GB); y += 18;
        SDL_snprintf(line, sizeof line, "PILOT: %s", b->pilot_name);
        ptext(dx, y, line, 11, POP_G); y += 22;
        bld_detail_row(d, dx, dw, y, "HEAD", ACR_GEN1_CAT_HEAD, b->fitted[ACR_GEN1_SLOT_HEAD], (miss >> ACR_GEN1_SLOT_HEAD) & 1); y += 16;
        bld_detail_row(d, dx, dw, y, "CORE", ACR_GEN1_CAT_CORE, b->fitted[ACR_GEN1_SLOT_CORE], (miss >> ACR_GEN1_SLOT_CORE) & 1); y += 16;
        bld_detail_row(d, dx, dw, y, "ARMS", ACR_GEN1_CAT_ARMS, b->fitted[ACR_GEN1_SLOT_ARMS], (miss >> ACR_GEN1_SLOT_ARMS) & 1); y += 16;
        bld_detail_row(d, dx, dw, y, "LEGS", ACR_GEN1_CAT_LEGS, b->fitted[ACR_GEN1_SLOT_LEGS], (miss >> ACR_GEN1_SLOT_LEGS) & 1); y += 16;
        bld_detail_row(d, dx, dw, y, "ARM", ACR_GEN1_CAT_HAND, b->fitted[ACR_GEN1_SLOT_HAND], (miss >> ACR_GEN1_SLOT_HAND) & 1); y += 16;
        bld_detail_row(d, dx, dw, y, "BACK L", ACR_GEN1_CAT_BACK, b->fitted[ACR_GEN1_SLOT_BACK_L], (miss >> ACR_GEN1_SLOT_BACK_L) & 1); y += 16;
        bld_detail_row(d, dx, dw, y, "BACK R", ACR_GEN1_CAT_BACK, b->fitted[ACR_GEN1_SLOT_BACK_R], (miss >> ACR_GEN1_SLOT_BACK_R) & 1); y += 16;
        bld_detail_row(d, dx, dw, y, "BLADE", ACR_GEN1_CAT_BLADE, b->fitted[ACR_GEN1_SLOT_BLADE], (miss >> ACR_GEN1_SLOT_BLADE) & 1); y += 22;
        if (miss) {
            int k = 0;
            for (int i = 0; i <= ACR_GEN1_SLOT_COUNT; ++i) k += (miss >> i) & 1;
            SDL_snprintf(line, sizeof line, "%d PART%s SOLD (AMBER). LOADING KEEPS WHAT IS FITTED THERE.", k, k == 1 ? "" : "S");
            pwrapped(dx, y, dw, line, 10, 4, POP_AMBER);
        } else pwrapped(dx, y, dw, b->id == s->active ? "THE AC NOW IN THE GARAGE." : "EVERY PART IS IN THE GARAGE.", 10, 2, POP_GD);
    } else if (BR_IS_DIR(r)) {
        const int f = BR_DIR_OF(r);
        ptext(dx, y, s->folder[f - 1], 12, POP_GB); y += 20;
        SDL_snprintf(line, sizeof line, "%d BUILD%s", bld_folder_count(s, f), bld_folder_count(s, f) == 1 ? "" : "S");
        ptext(dx, y, line, 11, POP_G);
    } else if (r == BR_NEW) {
        pwrapped(dx, y, dw, "SAVES THE AC AS IT IS NOW (PARTS, OPTIONS, PAINT, EMBLEM, NAMES) AS A NEW BUILD. "
                 "BUILDS SHARE THE GARAGE'S PARTS.", 11, 8, POP_G);
    } else if (r == BR_NEW_DIR) {
        pwrapped(dx, y, dw, "A FOLDER TO GROUP BUILDS IN.", 11, 4, POP_G);
    } else if (r == BR_IMPORT) {
        pwrapped(dx, y, dw, "TYPE A SHARE CODE (LIKE K7QX-M2PD) TO ADD SOMEONE'S BUILD TO YOUR LIST. "
                 "PARTS YOU DON'T OWN SHOW IN AMBER. TO SHARE YOURS: A ON A BUILD, UPLOAD.", 11, 8, POP_G);
    }

    /* the small menus over it */
    const char *const *items = NULL;
    int count = 0;
    const char *title = NULL;
    const char *folder_items[ACR_GEN1_FOLDER_MAX + 1];
    static const char *const k_yes_no[] = { "NO", "YES" };
    if (ui->bld_step == BLD_ACTIONS) {
        if (BR_IS_DIR(r)) { items = k_folder_actions; count = FA_COUNT; title = "FOLDER"; }
        else { items = k_build_actions; count = BA_COUNT; title = "BUILD"; }
    } else if (ui->bld_step == BLD_SORT) { items = k_sort_names; count = ACR_GEN1_SORT_COUNT; title = "SORT THIS LIST"; }
    else if (ui->bld_step == BLD_DELETE) { items = k_yes_no; count = 2; title = ui->bld_delete_dir ? "DELETE THE FOLDER?" : "DELETE THE BUILD?"; }
    else if (ui->bld_step == BLD_TO_FOLDER) {
        folder_items[0] = "(MAIN LIST)";
        for (int f = 1; f <= ACR_GEN1_FOLDER_MAX; ++f) folder_items[f] = s->folder[f - 1][0] ? s->folder[f - 1] : NULL;
        items = folder_items; count = ACR_GEN1_FOLDER_MAX + 1; title = "PUT IN FOLDER";
    }
    if (items) {
        int shown = 0;
        for (int k = 0; k < count; ++k) shown += items[k] != NULL;
        const float mw = 300, mh = 40 + shown * 26.0f, mx = x0 + (w0 - mw) * 0.5f, my = y0 + (h0 - mh) * 0.5f;
        acr_hud_rect(mx - 4, my - 4, mw + 8, mh + 8, 0, 0, 0, 160, 1);
        acr_hud_rect(mx, my, mw, mh, 0x03, 0x14, 0x06, 255, 1);
        pane(mx, my, mw, mh);
        ptext(mx + 12, my + 10, title, 12, POP_GB);
        float iy = my + 32;
        for (int k = 0; k < count; ++k) {
            if (!items[k]) continue;
            if (k == ui->bld_act) row_focus(mx + 6, iy, mw - 12, 22);
            ptext_on(mx + 14, iy + 5, items[k], 12, k == ui->bld_act);
            iy += 26;
        }
    }

    if (ui->bld_step == BLD_KEYS) {   /* the keyboard */
        const float kw = 34, kh = 28, gw = KB_COLS * kw, mw = gw + 24, mh = 64 + KB_ROWS * kh + 8;
        const float mx = x0 + (w0 - mw) * 0.5f, my = y0 + (h0 - mh) * 0.5f;
        acr_hud_rect(mx - 4, my - 4, mw + 8, mh + 8, 0, 0, 0, 160, 1);
        acr_hud_rect(mx, my, mw, mh, 0x03, 0x14, 0x06, 255, 1);
        pane(mx, my, mw, mh);
        const char *what = ui->kb_target == KB_AC ? "AC NAME" : ui->kb_target == KB_PILOT ? "PILOT NAME"
                         : ui->kb_target == KB_CODE ? "SHARE CODE" : "FOLDER NAME";
        ptext(mx + 12, my + 8, what, 11, POP_GD);
        /* the name so far, with a blinking cursor */
        acr_hud_rect(mx + 12, my + 26, gw, 26, 0x01, 0x08, 0x02, 255, 1);
        pane(mx + 12, my + 26, gw, 26);
        SDL_snprintf(line, sizeof line, "%s%s", ui->kb_text, (ui->anim_ms / 400) % 2 ? "_" : " ");
        ptext(mx + 20, my + 32, line, 14, POP_GB);
        const float gx = mx + 12, gy = my + 60;
        char key[2] = { 0, 0 };
        for (int ky = 0; ky < 4; ++ky)
            for (int kx = 0; kx < KB_COLS; ++kx) {
                const float x = gx + kx * kw, yy = gy + ky * kh;
                const int on = ui->kb_x == kx && ui->kb_y == ky;
                if (on) row_focus(x + 1, yy + 1, kw - 2, kh - 2);
                key[0] = k_keys[ky][kx];
                ptext_on(x + (kw - 14) * 0.5f, yy + (kh - 14) * 0.5f, key, 14, on);
            }
        static const char *const k_wide[3] = { "SPACE", "DEL", "DONE" };
        const int span[3][2] = { { 0, 4 }, { 4, 7 }, { 7, 10 } };
        for (int k = 0; k < 3; ++k) {
            const float x = gx + span[k][0] * kw, w = (span[k][1] - span[k][0]) * kw, yy = gy + 4 * kh;
            const int on = ui->kb_y == 4 && ui->kb_x >= span[k][0] && ui->kb_x < span[k][1];
            if (on) row_focus(x + 1, yy + 1, w - 2, kh - 2);
            else acr_hud_rect(x + 1, yy + 1, w - 2, kh - 2, POP_EDGE, 255, 0);
            ptext_on(x + (w - ptext_w(k_wide[k], 12)) * 0.5f, yy + (kh - 12) * 0.5f, k_wide[k], 12, on);
        }
    }

    if (ui->bld_step == BLD_SHARE) {   /* upload / import: the code, big, and how it went */
        const float mw = 360, mh = 150, mx = x0 + (w0 - mw) * 0.5f, my = y0 + (h0 - mh) * 0.5f;
        acr_hud_rect(mx - 4, my - 4, mw + 8, mh + 8, 0, 0, 0, 160, 1);
        acr_hud_rect(mx, my, mw, mh, 0x03, 0x14, 0x06, 255, 1);
        pane(mx, my, mw, mh);
        ptext(mx + 12, my + 10, ui->share_kind == BSH_UPLOAD ? "UPLOAD BUILD" : "IMPORT BUILD", 12, POP_GB);
        if (ui->share_code[0] && ui->share_state != BSH_FAILED)
            ptext(mx + (mw - ptext_w(ui->share_code, 24)) * 0.5f, my + 38, ui->share_code, 24, POP_GB);
        if (ui->share_state == BSH_FAILED) pwrapped(mx + 12, my + 44, mw - 24, ui->share_msg, 12, 4, POP_AMBER);
        else pwrapped(mx + 12, my + 80, mw - 24, ui->share_msg, 12, 3, POP_G);
    }
}

static const char *builds_hint(const garage_ui *ui) {
    switch (ui->bld_step) {
    case BLD_KEYS: return "A TYPE  B DELETE  Y DONE  X CANCEL";
    case BLD_MOVE: return "UP/DOWN MOVE THE BUILD  A PUT IT DOWN";
    case BLD_LIST: return "A SELECT  START/T LOAD  Y SORT  B BACK  X CLOSE";
    case BLD_SHARE:
        if (ui->share_state == BSH_WAIT) return "B STOP WAITING";
        return ui->share_kind == BSH_UPLOAD && ui->share_code[0] ? "X COPY THE CODE  A OK" : "A OK";
    default: return "UP/DOWN  A CHOOSE  B BACK";
    }
}
