/* AI pilot training, step 4 (owner, 2026-12-03; docs/AI-PILOT.md "The
 * written profile"): the Community Arena profile text of a player's AI
 * pilot, built from PHRASE LISTS. No OS calls, no free text, no text AI.
 *
 *  - Strengths only (owner): every line says something the pilot is good
 *    at, or its style in a good light. Weak areas show only in the player's
 *    own PILOT REPORT graphs, never in words.
 *  - Each line belongs to a TRAIT read from the pilot's own numbers
 *    (acr_gen1_pilot: react_ms <= 170 is quick reactions, and so on). The
 *    rules are in acr_gen1_profile.c's k_rule table; the relay keeps the
 *    same table (relay/worker.js TRAIT_RULES; relay/test.mjs compares them)
 *    and refuses picks the uploaded pilot doesn't have. Every copy of the
 *    game checks them again when it reads the list.
 *  - The upload carries PHRASE NUMBERS, not text: every copy builds the
 *    text from its own list, so there is nothing typed for the word filter
 *    to miss. Numbers are forever: a line is never renumbered or reworded
 *    under its number (a new wording gets a new number). Removing or
 *    changing one means a new ACR_GEN1_PROFILE_FORMAT.
 *  - A text is one STYLE line (what kind of fighter) and one to three
 *    STRENGTH lines: third person, short, dossier-like, like the disc's
 *    arena profiles (58 to 103 characters there). At most
 *    ACR_GEN1_PROFILE_CHARS characters, and it must wrap into the arena
 *    profile box: ACR_GEN1_PROFILE_ROWS lines of ACR_GEN1_PROFILE_COLS
 *    characters (the box beside an emblem at 480p, arena.c draw_profile).
 *  - THREE SAMPLES from different picks and wordings; the player chooses one
 *    on GARAGE > AI PILOT > PROFILE TEXT, or sample 1 stands. */
#ifndef ACR_GEN1_PROFILE_H
#define ACR_GEN1_PROFILE_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_pilot.h"

#define ACR_GEN1_PROFILE_FORMAT  1     /* the phrase list's version (an entry's phrase_format) */
#define ACR_GEN1_PROFILE_MAX     4     /* lines in one text (ACR_GEN1_ARENA_PHRASES) */
#define ACR_GEN1_PROFILE_SAMPLES 3
#define ACR_GEN1_PROFILE_CHARS   100
#define ACR_GEN1_PROFILE_COLS    30
#define ACR_GEN1_PROFILE_ROWS    4

/* One text: its phrase numbers, the style line first. */
typedef struct acr_gen1_profile_pick {
    uint8_t  n;
    uint16_t phrase[ACR_GEN1_PROFILE_MAX];
} acr_gen1_profile_pick;

/* The three samples for pilot `p` (always three, each different; sample 1
 * is the default). */
void   acr_gen1_profile_samples(const acr_gen1_pilot *p, acr_gen1_profile_pick out[ACR_GEN1_PROFILE_SAMPLES]);

/* The text of `n` phrase numbers, lines joined by a space ("" when a number
 * isn't in this game's list). Returns its length. */
size_t acr_gen1_profile_text(const uint16_t *phrase, int n, char *buf, size_t size);

/* 1 when the picks are a text this game would write for `p`: 1 to
 * ACR_GEN1_PROFILE_MAX known numbers, a style line first and strength lines
 * after it, every trait one the pilot has, no trait twice, and the text
 * fits the box. */
int    acr_gen1_profile_check(const acr_gen1_pilot *p, const uint16_t *phrase, int n);

/* 1 when `text` wraps into `rows` lines of `cols` characters (the arena
 * box's word wrap: a word that doesn't fit goes to the next line). */
int    acr_gen1_profile_fits(const char *text, int cols, int rows);

/* For tests and tools: the traits pilot `p` has (bit t = trait t), how
 * many phrases the list has and phrase i's number, trait, kind (0 style,
 * 1 strength) and text. */
uint32_t    acr_gen1_profile_traits(const acr_gen1_pilot *p);
int         acr_gen1_profile_phrases(void);
int         acr_gen1_profile_phrase(int i, int *trait, int *kind, const char **text);   /* returns its number */

#endif
