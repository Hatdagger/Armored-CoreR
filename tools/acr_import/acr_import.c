#include "acr_import.h"
#include "acr_disc.h"
#include "acr_parts_moa.h"
#include "acr_motion_moa.h"
#include "acr_models_moa.h"
#include "acr_stages_moa.h"
#include "acr_units_moa.h"
#include "acr_enemy_ac_moa.h"
#include "acr_hud_moa.h"
#include "acr_sfx_moa.h"
#include "acr_arena_moa.h"
#include "acr_arena_pp.h"
#include "acr_ac1_ranking.h"
#include "acr_kitbash.h"
#include "acr_missions_moa.h"
#include "acr_models_ac2.h"
#include "acr_moa_region.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define acr_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define acr_mkdir(p) mkdir((p), 0755)
#endif

#define ACR_PATH_MAX 1024
#define ACR_ARCHIVE_MAX_ENTRIES 1022   /* what fits after the count in one sector */

static void set_err(char *err, size_t n, const char *msg, const char *detail) {
    if (err && n) snprintf(err, n, "%s%s%s", msg, detail ? ": " : "", detail ? detail : "");
}

/* mkdir -p for the directory part of `path` (or all of it when `whole`). */
static int make_dirs(const char *path, int whole) {
    char buf[ACR_PATH_MAX];
    size_t len = strlen(path);
    if (len >= sizeof buf) return 0;
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i <= len; ++i) {
        if (buf[i] == '/' || buf[i] == '\\' || (whole && buf[i] == '\0')) {
            const char saved = buf[i];
            buf[i] = '\0';
            if (acr_mkdir(buf) != 0 && errno != EEXIST) return 0;
            buf[i] = saved;
        }
    }
    return 1;
}

static int write_file(const char *path, const void *data, size_t bytes) {
    if (!make_dirs(path, 0)) return 0;
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    const int ok = fwrite(data, 1, bytes, f) == bytes;
    return fclose(f) == 0 && ok;
}

static int ends_with_t(const char *s) {
    const size_t n = strlen(s);
    return n > 2 && s[n - 2] == '.' && toupper((unsigned char)s[n - 1]) == 'T';
}

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

uint32_t acr_moa_archive_table(const uint8_t *data, size_t bytes, uint16_t *offsets,
                               uint32_t max_entries) {
    if (!data || bytes < ACR_SECTOR_USER) return 0;
    const uint32_t count = le16(data);
    if (count == 0 || count > max_entries || count > ACR_ARCHIVE_MAX_ENTRIES) return 0;
    const uint32_t sectors = (uint32_t)((bytes + ACR_SECTOR_USER - 1) / ACR_SECTOR_USER);
    for (uint32_t i = 0; i <= count; ++i) {
        offsets[i] = le16(data + 2 + 2 * i);
        if (i == 0 && offsets[0] < 1) return 0;               /* sector 0 is the table */
        if (i > 0 && offsets[i] < offsets[i - 1]) return 0;   /* must not go backwards */
    }
    if (offsets[count] > sectors) return 0;
    return count;
}

typedef struct import_ctx {
    acr_disc *disc;
    const char *out;
    acr_import_stats *stats;
    char *err;
    size_t err_size;
    int archives_only;   /* launcher install: unpack the .T archives, copy nothing else */
} import_ctx;

static int unpack_archive(import_ctx *c, const char *disc_path, const uint8_t *data, size_t bytes) {
    uint16_t off[ACR_ARCHIVE_MAX_ENTRIES + 1];
    const uint32_t count = acr_moa_archive_table(data, bytes, off, ACR_ARCHIVE_MAX_ENTRIES);
    if (!count) { c->stats->archives_skipped++; return 1; }
    char dir[ACR_PATH_MAX], path[ACR_PATH_MAX + 32];
    const int n = snprintf(dir, sizeof dir, "%s/unpacked/%s", c->out, disc_path);
    if (n <= 2 || (size_t)n >= sizeof dir) return 0;
    dir[n - 2] = '\0';   /* drop ".T" */
    const size_t index_cap = ACR_PATH_MAX + 96u * (size_t)count;
    char *index = malloc(index_cap);
    if (!index) return 0;
    size_t at = (size_t)snprintf(index, index_cap, "# %s: %u entries, offsets in 2048-byte sectors\n",
                                 disc_path, (unsigned)count);
    for (uint32_t i = 0; i < count; ++i) {
        const size_t start = (size_t)off[i] * ACR_SECTOR_USER;
        size_t size = (size_t)(off[i + 1] - off[i]) * ACR_SECTOR_USER;
        if (start + size > bytes) size = bytes > start ? bytes - start : 0;
        snprintf(path, sizeof path, "%s/%03u.bin", dir, (unsigned)i);
        if (!write_file(path, data + start, size)) { free(index); return 0; }
        at += (size_t)snprintf(index + at, index_cap - at,
                               "[[entry]]\nindex = %u\nsector = %u\nsectors = %u\n",
                               (unsigned)i, (unsigned)off[i], (unsigned)(off[i + 1] - off[i]));
        c->stats->archive_entries++;
    }
    snprintf(path, sizeof path, "%s/archive.toml", dir);
    const int ok = write_file(path, index, at);
    free(index);
    if (ok) c->stats->archives++;
    return ok;
}

static int visit(void *ctx, const char *disc_path, uint32_t lba, uint32_t bytes, int is_dir) {
    import_ctx *c = (import_ctx *)ctx;
    if (is_dir) return 1;
    /* The launcher's install keeps the .T archives, and (2026-12-02) Master
     * of Arena's boot program for its voice lengths (radio-ticks-moa.txt). */
    const int moa_exe = strcmp(disc_path, "SLUS_010.30") == 0 || strcmp(disc_path, "SLPS_018.55") == 0;
    if (c->archives_only && !ends_with_t(disc_path) && !moa_exe) return 1;
    const uint32_t sectors = (bytes + ACR_SECTOR_USER - 1) / ACR_SECTOR_USER;
    uint8_t *data = malloc((size_t)sectors * ACR_SECTOR_USER + 1);
    if (!data) { set_err(c->err, c->err_size, "out of memory reading", disc_path); return 0; }
    int has_form2 = 0;
    for (uint32_t s = 0; s < sectors; ++s) {
        int form2 = 0;
        if (!acr_disc_read_user(c->disc, lba + s, data + (size_t)s * ACR_SECTOR_USER, &form2)) {
            free(data);
            set_err(c->err, c->err_size, "cannot read", disc_path);
            return 0;
        }
        has_form2 |= form2;
    }
    char path[ACR_PATH_MAX];
    int ok;
    if (has_form2) {
        /* XA audio and video: keep every raw sector so nothing is lost. */
        free(data);
        data = malloc((size_t)sectors * ACR_SECTOR_RAW + 1);
        if (!data) { set_err(c->err, c->err_size, "out of memory reading", disc_path); return 0; }
        for (uint32_t s = 0; s < sectors; ++s)
            if (!acr_disc_read_raw(c->disc, lba + s, data + (size_t)s * ACR_SECTOR_RAW)) {
                free(data);
                set_err(c->err, c->err_size, "cannot read", disc_path);
                return 0;
            }
        snprintf(path, sizeof path, "%s/disc/%s.raw2352", c->out, disc_path);
        ok = write_file(path, data, (size_t)sectors * ACR_SECTOR_RAW);
        if (ok) c->stats->raw_files++;
    } else if (c->archives_only && !moa_exe) {
        snprintf(path, sizeof path, "%s/unpacked/%s", c->out, disc_path);
        ok = unpack_archive(c, disc_path, data, bytes);
    } else {
        snprintf(path, sizeof path, "%s/disc/%s", c->out, disc_path);
        ok = write_file(path, data, bytes);
        if (ok) c->stats->files++;
        if (ok && ends_with_t(disc_path)) ok = unpack_archive(c, disc_path, data, bytes);
    }
    free(data);
    if (!ok) set_err(c->err, c->err_size, "cannot write", path);
    return ok;
}

/* Which game a disc is: its boot program's name. */
typedef struct probe_ctx { int phantasma, moa, moa_jp, ac1; } probe_ctx;
static int probe_visit(void *ctx, const char *disc_path, uint32_t lba, uint32_t bytes, int is_dir) {
    probe_ctx *p = (probe_ctx *)ctx;
    (void)lba; (void)bytes;
    if (is_dir) return 1;
    char up[64];
    size_t n = 0;
    for (const char *q = disc_path; *q && n + 1 < sizeof up; ++q) up[n++] = (char)toupper((unsigned char)*q);
    up[n] = 0;
    if (strstr(up, "SLUS_006.70")) p->phantasma = 1;               /* Project Phantasma USA */
    if (strstr(up, "SLUS_010.30")) p->moa = 1;                      /* Master of Arena USA */
    if (strstr(up, "SLPS_018.55")) p->moa = p->moa_jp = 1;          /* Master of Arena Japan (2026-12-04) */
    if (strstr(up, "SCUS_941.82")) p->ac1 = 1;                      /* Armored Core USA (2026-12-04) */
    return 1;
}

/* Project Phantasma's missions (2026-11-27): its 17 mission maps as stages
 * 50-66, the units of both discs (MoA's keep their numbers), and its
 * briefings. Needs both discs' archives unpacked. Returns 1 done, 0 failed,
 * -1 not both there. */
static int export_pp_missions(const char *out_dir, char *err, size_t err_size) {
    char moa[ACR_PATH_MAX + 16], pp[ACR_PATH_MAX + 16], probe[ACR_PATH_MAX + 64];
    snprintf(moa, sizeof moa, "%s/unpacked", out_dir);
    snprintf(pp, sizeof pp, "%s/pp/unpacked", out_dir);
    snprintf(probe, sizeof probe, "%s/GG/COM/FDAT/206.bin", moa);
    FILE *f = fopen(probe, "rb");
    if (!f) return -1;
    fclose(f);
    snprintf(probe, sizeof probe, "%s/GG/MS/MIS/000.bin", pp);
    if (!(f = fopen(probe, "rb"))) return -1;
    fclose(f);
    char stages[ACR_PATH_MAX + 16], units[ACR_PATH_MAX + 16], missions[ACR_PATH_MAX + 16];
    snprintf(stages, sizeof stages, "%s/stages", out_dir);
    snprintf(units, sizeof units, "%s/units", out_dir);
    snprintf(missions, sizeof missions, "%s/missions", out_dir);
    uint32_t n = 0;
    if (!make_dirs(stages, 1) || !acr_export_pp_mission_stages(pp, moa, stages, &n, err, err_size)) return 0;
    char ac1[ACR_PATH_MAX + 32];
    snprintf(ac1, sizeof ac1, "%s/" ACR_AC1_FOLDER "/unpacked/GG/COM/RTIM/001.bin", out_dir);
    FILE *af = fopen(ac1, "rb");
    if (af) fclose(af);
    snprintf(ac1, sizeof ac1, "%s/" ACR_AC1_FOLDER "/unpacked", out_dir);
    if (!acr_export_gen1_units(moa, pp, af ? ac1 : NULL, units, stages, &n, err, err_size)) return 0;
    if (!make_dirs(missions, 1) || !acr_export_pp_missions(pp, missions, &n, err, err_size)) return 0;
    return 1;
}

/* Armored Core's (AC1) mission maps (2026-12-08) as stages 101-160, for
 * Armored-CoreR's own missions, then every mission map's units again with
 * AC1's last (U-numbers of MoA's and Phantasma's stay put). Needs MoA's
 * archives (light sets) and AC1's RTIM.T. Returns 1 done, 0 failed, -1 not
 * all there. */
static int export_ac1_maps(const char *out_dir, char *err, size_t err_size) {
    char moa[ACR_PATH_MAX + 16], pp[ACR_PATH_MAX + 16], ac1[ACR_PATH_MAX + 32], probe[ACR_PATH_MAX + 64];
    snprintf(moa, sizeof moa, "%s/unpacked", out_dir);
    snprintf(pp, sizeof pp, "%s/pp/unpacked", out_dir);
    snprintf(ac1, sizeof ac1, "%s/" ACR_AC1_FOLDER "/unpacked", out_dir);
    snprintf(probe, sizeof probe, "%s/GG/COM/FDAT/206.bin", moa);
    FILE *f = fopen(probe, "rb");
    if (!f) return -1;
    fclose(f);
    snprintf(probe, sizeof probe, "%s/GG/COM/RTIM/001.bin", ac1);
    if (!(f = fopen(probe, "rb"))) return -1;
    fclose(f);
    snprintf(probe, sizeof probe, "%s/GG/MS/MIS/000.bin", pp);
    const int have_pp = (f = fopen(probe, "rb")) != NULL;
    if (f) fclose(f);
    char stages[ACR_PATH_MAX + 16], units[ACR_PATH_MAX + 16];
    snprintf(stages, sizeof stages, "%s/stages", out_dir);
    snprintf(units, sizeof units, "%s/units", out_dir);
    uint32_t n = 0;
    if (!make_dirs(stages, 1) || !acr_export_ac1_mission_stages(ac1, moa, stages, &n, err, err_size)) return 0;
    if (!acr_export_gen1_units(moa, have_pp ? pp : NULL, ac1, units, stages, &n, err, err_size)) return 0;
    return 1;
}

/* Project Phantasma: its archives into <out>/pp/unpacked (beside Master
 * of Arena's, which it would otherwise overwrite: the two discs share file
 * names), then its arena into <out>/arena (acr_arena_pp.c). */
static int import_phantasma(acr_disc *disc, const char *out_dir, acr_import_stats *stats, char *err, size_t err_size) {
    char pp[ACR_PATH_MAX];
    snprintf(pp, sizeof pp, "%s/pp", out_dir);
    if (!make_dirs(pp, 1)) { set_err(err, err_size, "cannot create", pp); return 0; }
    import_ctx c = { disc, pp, stats, err, err_size, 1 };
    if (!acr_iso_walk(disc, visit, &c)) {
        if (err && !err[0]) set_err(err, err_size, "the disc's file system could not be read", NULL);
        return 0;
    }
    stats->phantasma = 1;
    char unpacked[ACR_PATH_MAX + 16], arena_dir[ACR_PATH_MAX];
    snprintf(unpacked, sizeof unpacked, "%s/unpacked", pp);
    snprintf(arena_dir, sizeof arena_dir, "%s/arena", out_dir);
    if (!acr_export_pp_arena(unpacked, arena_dir, &stats->opponents, err, err_size)) return 0;
    char stages_dir[ACR_PATH_MAX + 16];
    snprintf(stages_dir, sizeof stages_dir, "%s/stages", out_dir);
    uint32_t fights = 0;   /* its arena / VS / link stages (2026-12-03) */
    if (!make_dirs(stages_dir, 1) || !acr_export_pp_fight_stages(unpacked, stages_dir, &fights, err, err_size)) return 0;
    acr_moa_set_region(acr_moa_region_of_import(out_dir));   /* the MoA disc already in, if any */
    return export_pp_missions(out_dir, err, err_size) != 0;   /* its missions, once MoA's disc is in too */
}

/* Armored Core (AC1, 2026-12-04): only its Raven ranking (acr_ac1_ranking.h).
 * Its two archives go to <out>/ac1/unpacked (AC1 shares every archive name
 * with Master of Arena, whose unpacked/ it would otherwise overwrite). */
static int visit_ac1(void *ctx, const char *disc_path, uint32_t lba, uint32_t bytes, int is_dir) {
    if (is_dir) return 1;
    char up[64];
    size_t n = 0;
    for (const char *q = disc_path; *q && n + 1 < sizeof up; ++q) up[n++] = (char)toupper((unsigned char)*q);
    up[n] = 0;
    /* RTIM.T since 2026-12-08: its mission maps' textures (stages 101-160). */
    if (!strstr(up, "GG/COM/FDAT.T") && !strstr(up, "GG/MS/MENU_TIM.T") && !strstr(up, "GG/COM/RTIM.T")) return 1;
    return visit(ctx, disc_path, lba, bytes, is_dir);
}
static int import_ac1(acr_disc *disc, const char *out_dir, acr_import_stats *stats, char *err, size_t err_size) {
    char ac1[ACR_PATH_MAX];
    snprintf(ac1, sizeof ac1, "%s/" ACR_AC1_FOLDER, out_dir);
    if (!make_dirs(ac1, 1)) { set_err(err, err_size, "cannot create", ac1); return 0; }
    import_ctx c = { disc, ac1, stats, err, err_size, 1 };
    if (!acr_iso_walk(disc, visit_ac1, &c)) {
        if (err && !err[0]) set_err(err, err_size, "the disc's file system could not be read", NULL);
        return 0;
    }
    char unpacked[ACR_PATH_MAX + 16], file[ACR_PATH_MAX + 16];
    snprintf(unpacked, sizeof unpacked, "%s/unpacked", ac1);
    snprintf(file, sizeof file, "%s/ranking.toml", ac1);
    if (!acr_export_ac1_ranking(unpacked, file, &stats->ac1_ravens, err, err_size)) return 0;
    stats->ac1 = 1;
    return export_ac1_maps(out_dir, err, err_size) != 0;   /* its mission maps, once MoA's disc is in */
}

static int import_disc(const char *disc_path, const char *out_dir, acr_import_stats *stats,
                       int archives_only, char *err, size_t err_size) {
    acr_disc disc;
    memset(stats, 0, sizeof *stats);
    if (!acr_disc_open(&disc, disc_path, err, err_size)) return 0;
    if (acr_disc_is_aa(&disc)) {         /* [Gen2] Another Age: its new parts beside AC2's (AC2 imported first) */
        const int ok = acr_export_aa_parts(&disc, out_dir, &stats->aa_parts, err, err_size);
        acr_disc_close(&disc);
        return ok;
    }
    if (acr_disc_is_ac2(&disc)) {        /* Armored Core 2 (Gen 2): part models beside the Gen 1 import */
        const int ok = make_dirs(out_dir, 1) && acr_export_ac2_models(&disc, out_dir, &stats->ac2_parts, err, err_size);
        if (!ok && err && !err[0]) set_err(err, err_size, "cannot create", out_dir);
        acr_disc_close(&disc);
        return ok;
    }
    probe_ctx probe_kind = { 0, 0, 0, 0 };
    acr_iso_walk(&disc, probe_visit, &probe_kind);
    if (probe_kind.ac1 && !probe_kind.moa && !probe_kind.phantasma) {
        const int ok = make_dirs(out_dir, 1) && import_ac1(&disc, out_dir, stats, err, err_size);
        if (!ok && err && !err[0]) set_err(err, err_size, "cannot create", out_dir);
        acr_disc_close(&disc);
        return ok;
    }
    if (probe_kind.phantasma && !probe_kind.moa) {
        if (!make_dirs(out_dir, 1)) {
            acr_disc_close(&disc);
            set_err(err, err_size, "cannot create", out_dir);
            return 0;
        }
        const int ok = import_phantasma(&disc, out_dir, stats, err, err_size);
        acr_disc_close(&disc);
        return ok;
    }
    if (!make_dirs(out_dir, 1)) {
        acr_disc_close(&disc);
        set_err(err, err_size, "cannot create", out_dir);
        return 0;
    }
    /* US or Japanese Master of Arena (2026-12-04): every reader below
     * looks its tables up for this disc; region.txt keeps it for refreshes. */
    acr_moa_set_region(probe_kind.moa_jp ? ACR_MOA_JP : ACR_MOA_US);
    if (probe_kind.moa && !acr_moa_write_region(out_dir, acr_moa_region())) {
        acr_disc_close(&disc);
        set_err(err, err_size, "cannot write", out_dir);
        return 0;
    }
    import_ctx c = { &disc, out_dir, stats, err, err_size, archives_only };
    const int ok = acr_iso_walk(&disc, visit, &c);
    if (!ok && err && !err[0]) set_err(err, err_size, "the disc's file system could not be read", NULL);
    acr_disc_close(&disc);
    if (!ok) return 0;
    /* Master of Arena: export the part tables when the menu module is there. */
    char menu[ACR_PATH_MAX], parts_dir[ACR_PATH_MAX];
    snprintf(menu, sizeof menu, "%s/unpacked/GG/COM/FDAT/206.bin", out_dir);
    FILE *probe = fopen(menu, "rb");
    if (probe) {
        fclose(probe);
        snprintf(parts_dir, sizeof parts_dir, "%s/parts", out_dir);
        if (!acr_export_moa_parts(menu, parts_dir, &stats->parts, err, err_size)) return 0;
        char motion_dir[ACR_PATH_MAX], unpacked[ACR_PATH_MAX];
        snprintf(motion_dir, sizeof motion_dir, "%s/motion", out_dir);
        snprintf(unpacked, sizeof unpacked, "%s/unpacked", out_dir);
        if (!make_dirs(motion_dir, 1) ||
            !acr_export_moa_motion(menu, unpacked, motion_dir, &stats->motion_sets, err, err_size))
            return 0;
        char models_dir[ACR_PATH_MAX];
        snprintf(models_dir, sizeof models_dir, "%s/models", out_dir);
        if (!make_dirs(models_dir, 1) ||
            !acr_export_moa_models(menu, unpacked, models_dir, &stats->model_parts, &stats->model_sets,
                                   err, err_size))
            return 0;
        char stages_dir[ACR_PATH_MAX];
        snprintf(stages_dir, sizeof stages_dir, "%s/stages", out_dir);
        if (!make_dirs(stages_dir, 1) ||
            !acr_export_moa_stages(unpacked, stages_dir, &stats->stages, err, err_size))
            return 0;
        char units_dir[ACR_PATH_MAX];
        snprintf(units_dir, sizeof units_dir, "%s/units", out_dir);
        if (!acr_export_moa_units(unpacked, NULL, units_dir, stages_dir, &stats->units, err, err_size)) return 0;
        {   /* the mission enemy ACs' records (2026-12-03) */
            uint32_t acs = 0;
            if (!acr_export_moa_enemy_acs(unpacked, stages_dir, &acs, err, err_size)) return 0;
        }
        char hud_dir[ACR_PATH_MAX];
        snprintf(hud_dir, sizeof hud_dir, "%s/hud", out_dir);
        if (!make_dirs(hud_dir, 1) || !acr_export_moa_hud(unpacked, hud_dir, err, err_size)) return 0;
        char fx_dir[ACR_PATH_MAX];
        snprintf(fx_dir, sizeof fx_dir, "%s/fx", out_dir);
        if (!make_dirs(fx_dir, 1) || !acr_export_moa_fx(unpacked, fx_dir, err, err_size)) return 0;
        char sfx_dir[ACR_PATH_MAX];
        snprintf(sfx_dir, sizeof sfx_dir, "%s/sfx", out_dir);
        if (!make_dirs(sfx_dir, 1) || !acr_export_moa_sfx(unpacked, sfx_dir, err, err_size) ||
            !acr_export_moa_menu_sfx(unpacked, sfx_dir, err, err_size))
            return 0;
        char arena_dir[ACR_PATH_MAX];
        snprintf(arena_dir, sizeof arena_dir, "%s/arena", out_dir);
        if (!acr_export_moa_arena(menu, unpacked, arena_dir, &stats->opponents, err, err_size)) return 0;
        char missions_dir[ACR_PATH_MAX];
        snprintf(missions_dir, sizeof missions_dir, "%s/missions", out_dir);
        if (!acr_export_moa_missions(unpacked, missions_dir, &stats->missions, err, err_size)) return 0;
        /* Project Phantasma imported before Master of Arena: its missions now. */
        if (!export_pp_missions(out_dir, err, err_size)) return 0;
    }
    return 1;
}

int acr_disc_is_phantasma(const char *disc_path) {
    acr_disc disc;
    char err[256];
    if (!acr_disc_open(&disc, disc_path, err, sizeof err)) return -1;
    probe_ctx p = { 0, 0, 0, 0 };
    acr_iso_walk(&disc, probe_visit, &p);
    acr_disc_close(&disc);
    return p.phantasma && !p.moa;
}

int acr_import_disc(const char *disc_path, const char *out_dir, acr_import_stats *stats,
                    char *err, size_t err_size) {
    return import_disc(disc_path, out_dir, stats, 0, err, err_size);
}

int acr_import_disc_models(const char *disc_path, const char *out_dir, acr_import_stats *stats,
                           char *err, size_t err_size) {
    return import_disc(disc_path, out_dir, stats, 1, err, err_size);
}

/* Told once, just before the refresh first reads the disc's files, so the
 * game can show the player what is happening (2026-11-30). */
static void (*g_refresh_before)(void *);
static void *g_refresh_ctx;
static int begin(void) {
    if (g_refresh_before) { g_refresh_before(g_refresh_ctx); g_refresh_before = NULL; }
    return 1;
}

int acr_import_refresh(const char *out_dir) { return acr_import_refresh_notify(out_dir, NULL, NULL); }

int acr_import_refresh_notify(const char *out_dir, void (*before)(void *ctx), void *ctx) {
    g_refresh_before = before;
    g_refresh_ctx = ctx;
    char unpacked[ACR_PATH_MAX], menu[ACR_PATH_MAX + 32], probe[ACR_PATH_MAX + 64], dir[ACR_PATH_MAX + 16];
    snprintf(unpacked, sizeof unpacked, "%s/unpacked", out_dir);
    snprintf(menu, sizeof menu, "%s/GG/COM/FDAT/206.bin", unpacked);
    FILE *f = fopen(menu, "rb");
    if (!f) return 0;                         /* no unpacked disc to read from */
    fclose(f);
    acr_moa_set_region(acr_moa_region_of_import(out_dir));   /* US or Japanese disc (2026-12-04) */
    int done = 0;
    char err[256];
    snprintf(probe, sizeof probe, "%s/sfx/menu-ok.wav", out_dir);
    snprintf(dir, sizeof dir, "%s/sfx", out_dir);
    if (!(f = fopen(probe, "rb")) && begin() && make_dirs(dir, 1) && acr_export_moa_menu_sfx(unpacked, dir, err, sizeof err)) done |= 1;
    if (f) fclose(f);
    /* The fight's own sounds (boost, shots, hits; sfx.c loads NN.wav): an
     * import missing them had silent fights (owner, 2026-12-08: no sound in
     * arena or missions). Written again whenever 01.wav is not there. */
    snprintf(probe, sizeof probe, "%s/sfx/01.wav", out_dir);
    if (!(f = fopen(probe, "rb")) && begin() && make_dirs(dir, 1) && acr_export_moa_sfx(unpacked, dir, err, sizeof err)) done |= 1;
    if (f) fclose(f);
    snprintf(probe, sizeof probe, "%s/arena/00-arena/01-emblem.tim", out_dir);
    snprintf(dir, sizeof dir, "%s/arena", out_dir);
    uint32_t n = 0;
    if (!(f = fopen(probe, "rb")) && begin() && acr_export_moa_arena(menu, unpacked, dir, &n, err, sizeof err)) done |= 2;
    if (f) fclose(f);
    {   /* Project Phantasma's arena (2026-11-27), when its disc was imported */
        char pp[ACR_PATH_MAX + 32], pp_menu[ACR_PATH_MAX + 64];
        snprintf(pp, sizeof pp, "%s/pp/unpacked", out_dir);
        snprintf(pp_menu, sizeof pp_menu, "%s/GG/MS/MENU_TIM/482.bin", pp);
        snprintf(probe, sizeof probe, "%s/arena/" ACR_ARENA_PP_FOLDER "/01.toml", out_dir);
        FILE *have_pp = fopen(pp_menu, "rb");
        if (have_pp) {
            fclose(have_pp);
            if (!(f = fopen(probe, "rb"))) {
                snprintf(dir, sizeof dir, "%s/arena", out_dir);
                if (begin() && acr_export_pp_arena(pp, dir, &n, err, sizeof err)) done |= 16;
            } else fclose(f);
            /* Its arena / VS / link stages (2026-12-03): imports without stage 75 get them. */
            snprintf(probe, sizeof probe, "%s/stages/75/stage.toml", out_dir);
            if (!(f = fopen(probe, "rb"))) {
                snprintf(dir, sizeof dir, "%s/stages", out_dir);
                if (begin() && make_dirs(dir, 1) && acr_export_pp_fight_stages(pp, dir, &n, err, sizeof err)) done |= 64;
            } else { fclose(f); f = NULL; }
        }
    }
    /* The mission maps' moving parts (2026-11-27: breakables, lifts and
     * call buttons, ships in gimmicks.txt): older imports get their stages again,
     * then their units (which write into the stages). */
    int stages_again = 0;
    {
        snprintf(probe, sizeof probe, "%s/stages/18/gimmicks.txt", out_dir);
        char head[1024] = "";
        if ((f = fopen(probe, "rb"))) { head[fread(head, 1, sizeof head - 1, f)] = 0; fclose(f); }
        if (head[0] && !strstr(head, "# ship ")) {
            snprintf(dir, sizeof dir, "%s/stages", out_dir);
            if (begin() && acr_export_moa_stages(unpacked, dir, &n, err, sizeof err)) { stages_again = 1; done |= 64; }
        }
    }
    snprintf(probe, sizeof probe, "%s/units/U00/unit.toml", out_dir);
    char stages[ACR_PATH_MAX + 16];
    snprintf(dir, sizeof dir, "%s/units", out_dir);
    snprintf(stages, sizeof stages, "%s/stages", out_dir);
    /* Units, and (from 2026-11-24) the objects' body boxes and AP. */
    int have = (f = fopen(probe, "rb")) != NULL;
    if (f) fclose(f);
    if (have) {
        snprintf(probe, sizeof probe, "%s/stages/06/objects.toml", out_dir);
        char head[4096] = "";
        if ((f = fopen(probe, "rb"))) { head[fread(head, 1, sizeof head - 1, f)] = 0; fclose(f); }
        have = !head[0] || strstr(head, "box      = [") != NULL;
    }
    f = NULL;
    if (stages_again) have = 0;
    if (!have && begin() && acr_export_moa_units(unpacked, NULL, dir, stages, &n, err, sizeof err) && n) done |= 4;
    /* Missions (2026-11-25): the list, briefings and the report pictures. */
    snprintf(probe, sizeof probe, "%s/missions/report-digits.png", out_dir);
    snprintf(dir, sizeof dir, "%s/missions", out_dir);
    if (!(f = fopen(probe, "rb")) && begin() && acr_export_moa_missions(unpacked, dir, &n, err, sizeof err)) done |= 8;
    if (f) fclose(f);
    /* Mission specs (2026-11-30): the radio lines, and the maps' sections
     * (stages again, then their units, which write into the stages). */
    snprintf(probe, sizeof probe, "%s/missions/radio-moa.txt", out_dir);
    if (!(f = fopen(probe, "rb")) && begin() && acr_export_moa_radio(unpacked, dir, err, sizeof err)) done |= 8;
    if (f) { fclose(f); f = NULL; }
    /* How long each line stays (2026-12-02, chat 4f; needs the boot program). */
    snprintf(probe, sizeof probe, "%s/missions/radio-ticks-moa.txt", out_dir);
    if ((f = fopen(probe, "rb"))) { fclose(f); f = NULL; }
    else {
        snprintf(probe, sizeof probe, "%s/disc/%s", out_dir, acr_moa_info()->exe);
        if ((f = fopen(probe, "rb"))) {
            fclose(f); f = NULL;
            if (begin() && acr_export_moa_radio_ticks(unpacked, dir, err, sizeof err)) done |= 8;
        }
    }
    /* Master of Arena's mail (2026-12-02, chat 4d). */
    snprintf(probe, sizeof probe, "%s/missions/mail-moa.toml", out_dir);
    if (!(f = fopen(probe, "rb")) && begin() && acr_export_moa_mail(unpacked, dir, NULL, err, sizeof err)) done |= 8;
    if (f) { fclose(f); f = NULL; }
    snprintf(probe, sizeof probe, "%s/stages/00/sections.txt", out_dir);
    f = fopen(probe, "rb");
    if (f) {   /* 2026-11-30: imports from before the event points have none: stages again */
        char chunk_buf[8192];
        int has_points = 0;
        size_t got;
        while (!has_points && (got = fread(chunk_buf, 1, sizeof chunk_buf - 1, f)) > 0) {
            chunk_buf[got] = 0;
            has_points = strstr(chunk_buf, "\npoint ") != NULL || strncmp(chunk_buf, "point ", 6) == 0;
        }
        fclose(f);
        f = has_points ? fopen(probe, "rb") : NULL;   /* NULL: stages again */
    }
    if (f) {   /* 2026-11-30 (chat 4b): imports from before the breakables' whole event (their line, the
                * mission hook: map 2's production line) have no "<event c>" in gimmicks.txt: stages again */
        fclose(f);
        char gpath[1200], head[4096] = "";
        snprintf(gpath, sizeof gpath, "%s/stages/00/gimmicks.txt", out_dir);
        FILE *gf = fopen(gpath, "rb");
        if (gf) { head[fread(head, 1, sizeof head - 1, gf)] = 0; fclose(gf); }
        f = strstr(head, "<event c>") ? fopen(probe, "rb") : NULL;
    }
    if (f) {   /* 2026-12-07: imports from before the stages' lights.txt (the light set each area
                * lights its ACs with; SETTINGS > GRAPHICS > AC LIGHTING): stages again */
        fclose(f);
        char sp[ACR_PATH_MAX + 32], lp[ACR_PATH_MAX + 32];
        snprintf(sp, sizeof sp, "%s/stages/39/stage.toml", out_dir);
        snprintf(lp, sizeof lp, "%s/stages/39/lights.txt", out_dir);
        FILE *sf = fopen(sp, "rb"), *lf = fopen(lp, "rb");
        const int again = sf && !lf;
        if (sf) fclose(sf);
        if (lf) fclose(lf);
        f = again ? NULL : fopen(probe, "rb");
    }
    if (f) {   /* 2026-12-07: imports from before the breakables' wrecks (map 4's crater: the
                * eight ground pieces the meteorite breaks become their wreck models) have no
                * "(wreck area: " note in gimmicks.txt: stages again */
        fclose(f);
        char gpath[ACR_PATH_MAX + 32], head[4096] = "";
        snprintf(gpath, sizeof gpath, "%s/stages/04/gimmicks.txt", out_dir);
        FILE *gf = fopen(gpath, "rb");
        if (gf) { head[fread(head, 1, sizeof head - 1, gf)] = 0; fclose(gf); }
        f = !head[0] || strstr(head, "(wreck area: ") ? fopen(probe, "rb") : NULL;
    }
    if (!f) {
        snprintf(dir, sizeof dir, "%s/stages", out_dir);
        snprintf(probe, sizeof probe, "%s/units", out_dir);
        if (begin() && acr_export_moa_stages(unpacked, dir, &n, err, sizeof err)) {
            done |= 64;
            if (acr_export_moa_units(unpacked, NULL, probe, dir, &n, err, sizeof err) && n) done |= 4;
        }
    } else { fclose(f); f = NULL; }
    /* Project Phantasma's missions (2026-11-27), when both discs are in. */
    snprintf(probe, sizeof probe, "%s/missions/missions-pp.toml", out_dir);
    if (!(f = fopen(probe, "rb")) && begin() && export_pp_missions(out_dir, err, sizeof err) == 1) done |= 32;
    if (f) { fclose(f); f = NULL;
        /* 2026-11-29: PP maps 1 and 10 drew floating placeholder triangles;
         * imports from before the fix (no "placeholder" note in map 51's
         * visual.obj) get Phantasma's maps, units and missions again. */
        snprintf(probe, sizeof probe, "%s/stages/51/visual.obj", out_dir);
        char head[2048] = "";
        if ((f = fopen(probe, "rb"))) { head[fread(head, 1, sizeof head - 1, f)] = 0; fclose(f); f = NULL; }
        if (head[0] && !strstr(head, "placeholder") && begin() && export_pp_missions(out_dir, err, sizeof err) == 1) done |= 32;
    }
    /* Armored Core's (AC1) mission maps (2026-12-08): imports with AC1's
     * RTIM.T and no stage 101 get them (an AC1 disc imported before this
     * date has no RTIM.T: import it again). */
    snprintf(probe, sizeof probe, "%s/stages/101/stage.toml", out_dir);
    if ((f = fopen(probe, "rb"))) { fclose(f); f = NULL; }
    else {
        snprintf(probe, sizeof probe, "%s/" ACR_AC1_FOLDER "/unpacked/GG/COM/RTIM/001.bin", out_dir);
        if ((f = fopen(probe, "rb"))) {   /* checked first, so imports without AC1 show no refresh card */
            fclose(f); f = NULL;
            if (begin() && export_ac1_maps(out_dir, err, sizeof err) == 1) done |= 64;
        }
    }
    /* 2026-12-01: blades' garage models all wore blade 5's skin (each
     * blade's own is the second TIM in its WEL_T entry, which older imports
     * didn't read): imports without "textures" in blade 00's part.toml get
     * the part models again. */
    snprintf(probe, sizeof probe, "%s/models/menu/blade/00/part.toml", out_dir);
    {
        char head[2048] = "";
        if ((f = fopen(probe, "rb"))) { head[fread(head, 1, sizeof head - 1, f)] = 0; fclose(f); f = NULL; }
        if (head[0] && !strstr(head, "\ntextures")) {
            uint32_t parts = 0, sets = 0;
            snprintf(dir, sizeof dir, "%s/models", out_dir);
            if (begin() && acr_export_moa_models(menu, unpacked, dir, &parts, &sets, err, sizeof err)) done |= 128;
        }
    }
    /* 2026-12-07: the XCL-01 sets' own one-booster copy (boosters' part.toml
     * gains variant_NN lines): imports whose booster 00 has none get the part
     * models again. */
    snprintf(probe, sizeof probe, "%s/models/booster/00/part.toml", out_dir);
    {
        char head[4096] = "";
        if ((f = fopen(probe, "rb"))) { head[fread(head, 1, sizeof head - 1, f)] = 0; fclose(f); f = NULL; }
        if (head[0] && !strstr(head, "\nvariant_")) {
            uint32_t parts = 0, sets = 0;
            snprintf(dir, sizeof dir, "%s/models", out_dir);
            if (begin() && acr_export_moa_models(menu, unpacked, dir, &parts, &sets, err, sizeof err)) done |= 128;
        }
    }
    /* 2026-12-01: the explosion sphere (and the other effect models) from
     * FDAT 205: imports without fx/model-50.txt get the effect pictures
     * again, which writes them. */
    snprintf(probe, sizeof probe, "%s/fx/model-50.txt", out_dir);
    snprintf(dir, sizeof dir, "%s/fx", out_dir);
    if (!(f = fopen(probe, "rb")) && begin() && make_dirs(dir, 1) && acr_export_moa_fx(unpacked, dir, err, sizeof err)) {
        if ((f = fopen(probe, "rb"))) done |= 256;
    }
    if (f) { fclose(f); f = NULL; }
    /* 2026-12-01: missiles' body model and exhaust flares, and how model
     * shots are drawn (fx/shots.txt): imports without it get the effect
     * pictures again, which writes it. */
    snprintf(probe, sizeof probe, "%s/fx/shots.txt", out_dir);
    if (!(f = fopen(probe, "rb")) && begin() && make_dirs(dir, 1) && acr_export_moa_fx(unpacked, dir, err, sizeof err)) {
        if ((f = fopen(probe, "rb"))) done |= 512;
    }
    if (f) { fclose(f); f = NULL; }
    /* 2026-12-03: blade waves draw as their C records' model (6, 7, 11) with
     * the light, hit flash and flare in shots.txt's "c v2" lines: imports
     * with the older 4-number lines get the effect pictures again. (The
     * model alone already draws from the old lines.) Later the same day,
     * "c v3": effect models take the picture of their own palette (model
     * 61, MOONLIGHT's blue explosion, was drawn red). */
    {
        char head[4096] = "";
        if ((f = fopen(probe, "rb"))) { head[fread(head, 1, sizeof head - 1, f)] = 0; fclose(f); f = NULL; }
        if (head[0] && !strstr(head, "(c v3)") && begin() && make_dirs(dir, 1) && acr_export_moa_fx(unpacked, dir, err, sizeof err))
            done |= 4096;
    }
    /* 2026-12-02: missiles leave along their launcher's own tubes
     * (tubes_left / tubes_right): imports without them in WM-PS-2's file
     * get the part tables again. */
    snprintf(probe, sizeof probe, "%s/parts/back/missile/011-WM-PS-2.toml", out_dir);
    {
        char head[8192] = "";
        if ((f = fopen(probe, "rb"))) { head[fread(head, 1, sizeof head - 1, f)] = 0; fclose(f); f = NULL; }
        /* (later the same day: "tubes v2", the selected launcher's raise) */
        /* (2026-12-11: "lead", the missiles' aim-ahead, flight +0x14) */
        if (head[0] && (!strstr(head, "tubes v2") || !strstr(head, "\nlead "))) {
            uint32_t parts = 0;
            snprintf(dir, sizeof dir, "%s/parts", out_dir);
            if (begin() && acr_export_moa_parts(menu, dir, &parts, err, sizeof err)) done |= 1024;
        }
    }
    /* 2026-12-02: the launch tubes in the launcher pieces' meshes ("#tube"
     * lines), posed by the game as it draws: imports without them in
     * WM-PS-2's back-left piece get the part models again. */
    snprintf(probe, sizeof probe, "%s/models/back-left/11/piece0.obj", out_dir);
    {
        char *text = NULL;
        if ((f = fopen(probe, "rb"))) {
            text = malloc(1u << 20);
            if (text) text[fread(text, 1, (1u << 20) - 1, f)] = 0;
            fclose(f); f = NULL;
        }
        if (text && text[0] && !strstr(text, "\n#tube ")) {
            uint32_t parts = 0, sets = 0;
            snprintf(dir, sizeof dir, "%s/models", out_dir);
            if (begin() && acr_export_moa_models(menu, unpacked, dir, &parts, &sets, err, sizeof err)) done |= 1024;
        }
        free(text);
    }
    /* 2026-12-02: the missile interceptor's point ("#intercept" in the
     * core's piece 0): imports without it in XCA-00's get the part models
     * again (XCH-01 and XXL-D0 have none, so XCA-00 is the probe). */
    snprintf(probe, sizeof probe, "%s/models/core/00/piece0.obj", out_dir);
    {
        char *text = NULL;
        if ((f = fopen(probe, "rb"))) {
            text = malloc(1u << 20);
            if (text) text[fread(text, 1, (1u << 20) - 1, f)] = 0;
            fclose(f); f = NULL;
        }
        if (text && text[0] && !strstr(text, "\n#intercept ")) {
            uint32_t parts = 0, sets = 0;
            snprintf(dir, sizeof dir, "%s/models", out_dir);
            if (begin() && acr_export_moa_models(menu, unpacked, dir, &parts, &sets, err, sizeof err)) done |= 2048;
        }
        free(text);
    }
    /* 2026-12-03: guns fire from their own barrels, the point lists of the
     * hand weapons' pieces too ("#tube" lines; the piece files' header says
     * "(points v2)"): imports without it in WG-XW11's piece get the part
     * models again. */
    snprintf(probe, sizeof probe, "%s/models/hand/22/piece0.obj", out_dir);
    {
        char head[512] = "";
        if ((f = fopen(probe, "rb"))) { head[fread(head, 1, sizeof head - 1, f)] = 0; fclose(f); f = NULL; }
        if (head[0] && !strstr(head, "(points v2)")) {
            uint32_t parts = 0, sets = 0;
            snprintf(dir, sizeof dir, "%s/models", out_dir);
            if (begin() && acr_export_moa_models(menu, unpacked, dir, &parts, &sets, err, sizeof err)) done |= 8192;
        }
    }
    /* 2026-12-03 (evening): the firing layers ("layer N" blocks at the end of
     * each set's anims, the recoil of WG-RF35, WG-PB26, WC-GN230, WC-IR24,
     * WX-ED2 and WX-C/4): imports without them in set 0 get the part models
     * again. */
    snprintf(probe, sizeof probe, "%s/models/sets/set-00-anims.txt", out_dir);
    {
        char *text = NULL;
        if ((f = fopen(probe, "rb"))) {
            text = malloc(1u << 20);
            if (text) text[fread(text, 1, (1u << 20) - 1, f)] = 0;
            fclose(f); f = NULL;
        }
        if (text && text[0] && !strstr(text, "\nlayer ")) {
            uint32_t parts = 0, sets = 0;
            snprintf(dir, sizeof dir, "%s/models", out_dir);
            if (begin() && acr_export_moa_models(menu, unpacked, dir, &parts, &sets, err, sizeof err)) done |= 16384;
        }
        free(text);
    }
    /* 2026-12-03 (chat 4k): the mission enemy ACs' records (stages/MM/enemy-acs.toml);
     * chat 4m: their cannons' table numbers (cannon_reload: map 11's Super Bow has one). */
    snprintf(probe, sizeof probe, "%s/stages/11/enemy-acs.toml", out_dir);
    char *eacs = NULL;
    if ((f = fopen(probe, "rb"))) {
        eacs = malloc(1u << 20);
        if (eacs) eacs[fread(eacs, 1, (1u << 20) - 1, f)] = 0;
        fclose(f);
        f = NULL;
    }
    const int eacs_ok = eacs && strstr(eacs, "cannon_reload");
    free(eacs);
    if (!eacs_ok) {   /* only where the stages are imported */
        snprintf(dir, sizeof dir, "%s/stages", out_dir);
        uint32_t acs = 0;
        char maps[ACR_PATH_MAX + 64];
        snprintf(maps, sizeof maps, "%s/stages/11/objects.toml", out_dir);
        if ((f = fopen(maps, "rb"))) {
            fclose(f); f = NULL;
            if (begin() && acr_export_moa_enemy_acs(unpacked, dir, &acs, err, sizeof err)) done |= 64;
        }
    }
    /* 2026-12-09: Armored-CoreR's own maps (data/maps/acr, stages 170-189),
     * put together from the mission maps' tiles written above; built again
     * whenever a recipe's version changes (acr_kitbash.h). */
    snprintf(dir, sizeof dir, "%s/stages", out_dir);
    if (acr_kitbash_stale(dir) && begin()) {
        int failed = 0;
        if (acr_kitbash_build_all(dir, 0, &failed, err, sizeof err) > 0) done |= 32768;
        if (failed) fprintf(stderr, "acr-import: %d own map(s) not built: %s\n", failed, err);
    }
    g_refresh_before = NULL;
    return done;
}
