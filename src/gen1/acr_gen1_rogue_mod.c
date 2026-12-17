/* Rogue Arena variety: conditions, elite rivals, bests. See acr_gen1_rogue_mod.h. */
#include "acr_gen1_rogue_mod.h"

#include <stdio.h>
#include <string.h>

#include "acr_gen1_rogue.h"

static const char *const k_cond_name[ACR_GEN1_COND_COUNT] = {
    "", "LOW GRAVITY", "DENSE FOG", "AMMO SHORTAGE", "OVERCHARGE", "HEAVY ARMOR", "GLASS ARMOR",
};
static const char *const k_cond_about[ACR_GEN1_COND_COUNT] = {
    "",
    "JUMPS GO HIGH AND FALL SLOW.",
    "YOU SEE LITTLE BEYOND MID RANGE.",
    "HALF AMMUNITION FOR BOTH SIDES.",
    "ENERGY REFILLS MUCH FASTER.",
    "BOTH ACS HAVE MORE AP.",
    "BOTH ACS HAVE LESS AP.",
};

const char *acr_gen1_rogue_cond_name(int c) { return c > 0 && c < ACR_GEN1_COND_COUNT ? k_cond_name[c] : ""; }
const char *acr_gen1_rogue_cond_about(int c) { return c > 0 && c < ACR_GEN1_COND_COUNT ? k_cond_about[c] : ""; }

int acr_gen1_rogue_rival_at(int slots, int rung) {
    const int rank = slots - rung, step = slots / 5;
    if (rung < 1 || rank < 1) return ACR_GEN1_RIVAL_PLAIN;
    if (rank == 1) return ACR_GEN1_RIVAL_CHAMPION;
    if (step >= 2 && rank % step == step / 2) return ACR_GEN1_RIVAL_ELITE;
    return ACR_GEN1_RIVAL_PLAIN;
}

const char *acr_gen1_rogue_rival_name(int r) {
    return r == ACR_GEN1_RIVAL_ELITE ? "ELITE" : r == ACR_GEN1_RIVAL_CHAMPION ? "CHAMPION" : "";
}

int acr_gen1_rogue_cond_at(uint64_t seed, int slots, int rung) {
    if (rung < ACR_GEN1_ROGUE_COND_FROM || rung >= slots) return ACR_GEN1_COND_NONE;
    if (acr_gen1_rogue_rival_at(slots, rung) != ACR_GEN1_RIVAL_PLAIN) return ACR_GEN1_COND_NONE;
    uint64_t s = seed ^ 0x434F4E44ull ^ (0x9E3779B97F4A7C15ull * (uint64_t)rung);   /* "COND" */
    if (acr_gen1_rogue_below(&s, 3) != 0) return ACR_GEN1_COND_NONE;
    return 1 + (int)acr_gen1_rogue_below(&s, ACR_GEN1_COND_COUNT - 1);
}

static uint16_t pct16(uint32_t v, uint32_t pct) {
    const uint64_t x = (uint64_t)v * pct / 100u;
    return (uint16_t)(x > 65535u ? 65535u : x);
}

void acr_gen1_rogue_cond_def(acr_gen1_ac_def *d, int cond) {
    if (cond == ACR_GEN1_COND_LOW_GRAVITY) d->gravity_pct = 45;
    if (cond == ACR_GEN1_COND_OVERCHARGE) {
        d->stats.refill_standing = pct16(d->stats.refill_standing, 160);
        d->stats.refill_moving = pct16(d->stats.refill_moving, 160);
    }
}

void acr_gen1_rogue_cond_weapon(acr_gen1_weapon *w, int cond) {
    if (cond != ACR_GEN1_COND_AMMO || w->kind == ACR_GEN1_BLADE || !w->ammo) return;
    w->ammo = (uint16_t)(w->ammo > 1 ? (w->ammo + 1) / 2 : 1);
}

int acr_gen1_rogue_ap_pct(int cond, int rival, int is_rival) {
    int pct = cond == ACR_GEN1_COND_HEAVY_ARMOR ? 160 : cond == ACR_GEN1_COND_GLASS ? 60 : 100;
    if (is_rival && rival == ACR_GEN1_RIVAL_ELITE) pct = pct * 130 / 100;
    if (is_rival && rival == ACR_GEN1_RIVAL_CHAMPION) pct = pct * 160 / 100;
    return pct;
}

uint8_t acr_gen1_rogue_rival_plus(int rival, uint8_t plus) {
    if (rival == ACR_GEN1_RIVAL_CHAMPION) return 9;
    if (rival == ACR_GEN1_RIVAL_ELITE && plus < 5) return 5;
    return plus;
}

uint8_t acr_gen1_rogue_rival_skill(int rival, uint8_t skill) {
    const unsigned add = rival == ACR_GEN1_RIVAL_CHAMPION ? 25u : rival == ACR_GEN1_RIVAL_ELITE ? 15u : 0u;
    const unsigned v = skill + add;
    return (uint8_t)(v > 100u ? 100u : v);
}

/* ---- personal bests ---- */

unsigned acr_gen1_rogue_bests_add(acr_gen1_rogue_bests *b, const acr_gen1_rogue_tally *t) {
    unsigned broke = 0;
    const int rank = t->cleared ? 1 : t->slots - t->wins;
    if (b->runs < 65535u) ++b->runs;
    if (rank >= 1 && (b->best_rank == 0 || rank < b->best_rank)) {
        if (b->best_rank) broke |= ACR_GEN1_BEST_RANK;
        b->best_rank = (uint8_t)rank;
    }
    b->total_wins = (uint16_t)(b->total_wins + t->wins > 65535 ? 65535 : b->total_wins + t->wins);
    b->elites = (uint16_t)(b->elites + t->elites > 65535 ? 65535 : b->elites + t->elites);
    b->cond_wins = (uint16_t)(b->cond_wins + t->cond_wins > 65535 ? 65535 : b->cond_wins + t->cond_wins);
    if (t->points > b->most_p) {
        if (b->most_p) broke |= ACR_GEN1_BEST_P;
        b->most_p = (uint16_t)(t->points > 65535 ? 65535 : t->points);
    }
    if (t->upgrades > b->most_upgrades) {
        if (b->most_upgrades) broke |= ACR_GEN1_BEST_UPGRADES;
        b->most_upgrades = (uint8_t)(t->upgrades > 255 ? 255 : t->upgrades);
    }
    if (t->cleared) {
        if (!b->clears) broke |= ACR_GEN1_BEST_FIRST_CLEAR;
        ++b->clears;
        const int tries = t->attempt + 1;
        if (b->fewest_attempts == 0 || tries < b->fewest_attempts) {
            if (b->fewest_attempts) broke |= ACR_GEN1_BEST_FEWEST;
            b->fewest_attempts = (uint8_t)(tries > 255 ? 255 : tries);
        }
    }
    return broke;
}

static const struct { const char *key; size_t off, size; } k_keys[] = {
#define K(f) { #f, offsetof(acr_gen1_rogue_bests, f), sizeof(((acr_gen1_rogue_bests *)0)->f) }
    K(runs), K(clears), K(best_rank), K(total_wins), K(most_p), K(elites), K(cond_wins), K(most_upgrades),
    K(fewest_attempts),
#undef K
};
#define NKEYS (sizeof k_keys / sizeof k_keys[0])

size_t acr_gen1_rogue_bests_write(const acr_gen1_rogue_bests *b, char *buf, size_t size) {
    size_t len = 0;
    int n = snprintf(buf, size, "# Armored-CoreR Rogue Arena personal bests\n");
    if (n > 0) len += (size_t)n;
    for (size_t i = 0; i < NKEYS; ++i) {
        const uint8_t *p = (const uint8_t *)b + k_keys[i].off;
        unsigned v = k_keys[i].size == 1 ? *p : (unsigned)*(const uint16_t *)(const void *)p;
        n = snprintf(len < size ? buf + len : NULL, len < size ? size - len : 0, "%s = %u\n", k_keys[i].key, v);
        if (n > 0) len += (size_t)n;
    }
    return len;
}

int acr_gen1_rogue_bests_read(acr_gen1_rogue_bests *b, const char *text) {
    memset(b, 0, sizeof *b);
    if (!text || !strstr(text, "personal bests")) return 0;
    for (size_t i = 0; i < NKEYS; ++i) {
        const size_t kl = strlen(k_keys[i].key);
        for (const char *p = text; (p = strstr(p, k_keys[i].key)) != NULL; p += kl) {
            if (p != text && p[-1] != '\n') continue;
            const char *q = p + kl;
            while (*q == ' ' || *q == '=') ++q;
            if (*q < '0' || *q > '9') continue;
            unsigned long v = 0;
            while (*q >= '0' && *q <= '9') { v = v * 10 + (unsigned long)(*q - '0'); if (v > 65535) v = 65535; ++q; }
            uint8_t *dst = (uint8_t *)b + k_keys[i].off;
            if (k_keys[i].size == 1) *dst = (uint8_t)(v > 255 ? 255 : v);
            else *(uint16_t *)(void *)dst = (uint16_t)v;
            break;
        }
    }
    return 1;
}
