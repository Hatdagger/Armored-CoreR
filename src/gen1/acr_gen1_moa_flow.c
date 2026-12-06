/* Master of Arena's story flow (acr_gen1_moa_flow.h has the disc addresses). */
#include "acr_gen1_moa_flow.h"

#include <string.h>

enum { DONE = 2, FAILED = 4 };   /* ACR_GEN1_MISSION_DONE_BIT / _FAILED_BIT, the game's T+20 bits */

void acr_gen1_moa_story_new(acr_gen1_moa_story *s) { memset(s, 0, sizeof *s); }

int acr_gen1_moa_offered(const acr_gen1_moa_story *s, const acr_gen1_moa_tables *t, const acr_gen1_moa_marks m, int slot) {
    if (slot < 0 || slot >= ACR_GEN1_MOA_SLOTS) return 0;
    if (s->finished) return 1;
    const int lo = t->window[slot][0], hi = t->window[slot][1], ch = s->chapter;
    if (m[slot] & DONE) return 0;
    if (ch == 8) return lo == 8 && hi == 8;            /* 0x800942E0 */
    return lo != -1 && lo <= ch && ch <= hi;          /* 0x80094334 (255 reads as -1: never) */
}

/* 0x80093E1C-0x80093F7C and 0x800BC830-0x800BC968: one jump at most. */
static int rank_reached(int rank, int need) { return rank >= 1 && rank <= need; }
static int gates(acr_gen1_moa_story *s, int rank, int with_points) {
    const int ch = s->chapter;
    if (with_points && ch >= 5 && ch <= 7 && s->points >= 32) { s->chapter = 8; return 1; }
    if (with_points && ch >= 9 && ch <= 12 && s->points >= 54) { s->chapter = 13; return 1; }
    static const int8_t k_gate[4][3] = { { 14, 10, 15 }, { 16, 7, 17 }, { 18, 4, 19 }, { 20, 2, 21 } };
    for (int i = 0; i < 4; ++i)
        if (ch == k_gate[i][0] && rank_reached(rank, k_gate[i][1])) { s->chapter = k_gate[i][2]; return 1; }
    return 0;
}

void acr_gen1_moa_after_mission(acr_gen1_moa_story *s, int success, int rank, acr_gen1_moa_gift *gift) {
    if (gift) { gift->credits = 0; gift->owned_part = -1; }
    if (s->finished) return;
    if (success) {                                    /* 0x80093D74 */
        s->chapter = (int8_t)(s->chapter + 1);
        s->points = (uint8_t)(s->points + 4);
        if (gift && (s->chapter == 5 || s->chapter == 14)) {
            gift->credits = ACR_GEN1_MOA_GIFT_CREDITS;
            gift->owned_part = s->chapter == 5 ? 247 : 241;   /* 0x80036FEC + 0xF7 / + 0xF1 */
        }
    }
    gates(s, rank, 1);
}

int acr_gen1_moa_after_arena(acr_gen1_moa_story *s, int rank, int first_win) {
    if (s->finished) return 0;
    if (first_win) s->points = (uint8_t)(s->points + 2);   /* 0x800BBFC8 */
    return gates(s, rank, 1);
}

int acr_gen1_moa_chain(int slot, int success) {
    return slot == ACR_GEN1_MOA_FACTORY && success ? ACR_GEN1_MOA_FINAL : -1;
}

int acr_gen1_moa_has_report(int slot) { return slot < ACR_GEN1_MOA_FACTORY; }

int acr_gen1_moa_ending_due(const acr_gen1_moa_story *s, const acr_gen1_moa_marks m) {
    return !s->finished && (m[ACR_GEN1_MOA_FACTORY] & DONE);
}

void acr_gen1_moa_finish(acr_gen1_moa_story *s) { s->finished = 1; }

static int due(const acr_gen1_moa_story *s, const acr_gen1_moa_tables *t, const acr_gen1_moa_marks m, int k) {
    const int v = t->mail_value[k];
    switch (t->mail_kind[k]) {
    case 0: return s->chapter >= v;
    case 1: return v < ACR_GEN1_MOA_SLOTS && (m[v] & DONE);
    case 2: return v < ACR_GEN1_MOA_SLOTS && (m[v] & (DONE | FAILED));
    default: return 0;
    }
}

int acr_gen1_moa_mail_deliver(acr_gen1_moa_story *s, const acr_gen1_moa_tables *t, const acr_gen1_moa_marks m,
                              int *out, int max) {
    int n = 0;
    for (int k = 0; k < ACR_GEN1_MOA_MAILS; ++k) {
        if ((s->mail[k] & 1) || !due(s, t, m, k)) continue;
        s->mail[k] = (uint8_t)(1 | (s->mails & 0x3F) << 2);
        if (s->mails < 255) ++s->mails;
        if (out && n < max) out[n] = k;
        ++n;
    }
    return n;
}

int acr_gen1_moa_mail_list(const acr_gen1_moa_story *s, int *out, int max) {
    int n = 0;
    for (int order = 63; order >= 0; --order)
        for (int k = 0; k < ACR_GEN1_MOA_MAILS; ++k)
            if ((s->mail[k] & 1) && (s->mail[k] >> 2) == order && n < max) out[n++] = k;
    return n;
}
