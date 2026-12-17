/* A Gen 2 AC as acr-import writes it: <import>/gen2/ac2/<folder>/build.toml.
 *
 * acr-import assembles an Armored Core 2 AC from its parts (one per slot,
 * by their shop records on the disc) and writes, next to the AC's model
 * (ac.glb) and gait (gait.toml), every number the Gen 2 rules read from
 * those parts: the movement and energy compile (acr_gen2_compile.h), what
 * a hit does to it (acr_gen2_body.h) and the Gen 1 parts its right-arm
 * weapon, laser blade and back units were written as. This reads that file back, so each AC2 opponent
 * moves, drains, overheats and takes hits as its own build, not as the
 * test AC.
 *
 * The list of ACs is <import>/gen2/ac2/acs.toml (acr_gen2_roster_parse).
 *
 * Gen 2 PR (project "Gen 2 Research", roadmap step 2). */
#ifndef ACR_GEN2_ACFILE_H
#define ACR_GEN2_ACFILE_H

#include "acr_gen2_compile.h"
#include "acr_gen2_body.h"
#include "acr_gen2_fcs.h"

typedef struct acr_gen2_acfile {
    char name[48];              /* shown in GEN 2 TEST, e.g. "TEST AC" */
    acr_gen2_build build;
    acr_gen2_armour armour;     /* total_weight 0: the caller sets it from the compile */
    int hand_part;              /* Gen 1 hand part index of the right-arm weapon, -1 none */
    int blade_part;             /* Gen 1 blade part of its laser blade, -1 none */
    int back_l_part, back_r_part;   /* Gen 1 back parts of its back units, -1 none */
    int arms_part;              /* Gen 1 weapon arms part of its weapon arms (their gun), -1 none */
    acr_gen2_fcs fcs;           /* its FCS's lock classes (fcs.ok 0: an import from before) */
    /* [Gen2] its head's computer (head w13 low byte, build.toml
     * head_computer): low nibble the type (0 rough, 1 standard, 2 detailed),
     * bit 4 a male voice; -1: an import from before (the voice is then the
     * standard female one). acr_gen2_acfile_voice gives the voice bank. */
    int head_computer;
} acr_gen2_acfile;

/* [Gen2] The computer voice an AC's head speaks with, 0-5 (gen2/ac2/voice/N,
 * AC2DATA.BIN 2906 + N): type x 2 + male, as the game picks it (0x108200). */
int acr_gen2_acfile_voice(const acr_gen2_acfile *a);

/* Reads build.toml's text. 1 when every number the compile and the body
 * need was there; 0 leaves *out zeroed apart from what was read. */
int acr_gen2_acfile_parse(const char *text, acr_gen2_acfile *out);

/* acs.toml: one `ac = "folder"` line per AC, folders under gen2/ac2/, in
 * the order GEN 2 TEST lists them; `name = "..."` lines follow each. */
#define ACR_GEN2_ROSTER_MAX 72   /* the seven test builds, then the AC2 arena's Ravens (step 3) */
typedef struct acr_gen2_roster {
    int count;
    char dir[ACR_GEN2_ROSTER_MAX][48];
    char name[ACR_GEN2_ROSTER_MAX][48];
} acr_gen2_roster;
int acr_gen2_roster_parse(const char *text, acr_gen2_roster *out);

#endif
