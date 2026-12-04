/* The written profile of an AI pilot (acr_gen1_profile.h, docs/AI-PILOT.md). */
#include "acr_gen1_profile.h"

#include <stdio.h>
#include <string.h>

/* ---- the traits: what a pilot's numbers show it is good at ----
 *
 * A trait holds when every one of its rules does. Fields are the pilot's
 * own numbers (acr_gen1_pilot.c's names) plus two read from it:
 *   range     the distance it fights at: dist_blade with a blade habit, else dist
 *   blade_on  1 when it has a blade habit (weapon_blade: the AI build has a
 *             blade the player fought with)
 * The thresholds sit past the balanced pilot's numbers (react_ms 220,
 * aim_err 60, dodge 35, strafe_ms 1700, lock_wait 50, missile_locks 50,
 * fire_gun 65, fire_missile 70, band 450, dash 46, reserve 27, blade 21,
 * hop 4; the rest 0), so a number the fights never moved is no strength.
 *
 * KEEP IN STEP with relay/worker.js TRAIT_RULES (relay/test.mjs reads this
 * table from this file and compares). Format 1: never change a rule; a
 * changed rule is a new ACR_GEN1_PROFILE_FORMAT. */
enum { LE, GE, EQ };
typedef struct rule { int trait; const char *field; int op; int value; } rule;
#define RULE(t, f, o, v) { t, f, o, v }
static const rule k_rule[] = {
    RULE(1, "range", LE, 1300),         /* close range */
    RULE(2, "range", GE, 1301),         /* mid range */
    RULE(2, "range", LE, 3199),
    RULE(3, "range", GE, 3200),         /* long range */
    RULE(4, "hop", GE, 15),             /* in the air */
    RULE(5, "blade", GE, 45),           /* the blade */
    RULE(5, "blade_on", EQ, 1),
    RULE(6, "react_ms", LE, 170),       /* quick reactions */
    RULE(7, "aim_err", LE, 40),         /* sharp aim */
    RULE(8, "dodge", GE, 55),           /* dodges fire */
    RULE(9, "strafe_ms", LE, 1100),     /* footwork */
    RULE(10, "lock_wait", GE, 100),     /* waits for a lock */
    RULE(11, "missile_locks", GE, 75),  /* full missile volleys */
    RULE(12, "fire_gun", GE, 80),       /* steady fire */
    RULE(13, "fire_missile", GE, 85),   /* missile pressure */
    RULE(14, "ahead_push", LE, -400),   /* presses when ahead */
    RULE(15, "behind_push", LE, -400),  /* fights back when behind */
    RULE(16, "behind_push", GE, 400),   /* calm when behind */
    RULE(17, "band", LE, 250),          /* holds its distance */
    RULE(18, "dash", GE, 65),           /* boost dashes */
    RULE(19, "reserve", GE, 40),        /* energy kept */
    RULE(19, "overdrain", LE, 10),
    RULE(20, "retreat_ap", GE, 1),      /* backs off when hurt */
    RULE(21, "cover", GE, 20),          /* uses cover */
    RULE(22, "open_move", EQ, 1),       /* opens on the attack */
    RULE(22, "open_ms", GE, 1500),
    /* 23: well-rounded, always (the strength line of a pilot with no standout one) */
};
#define TRAITS 24   /* trait numbers 1..23 */
#define T_ROUNDED 23

/* ---- the phrases ----
 * PH(number, trait, kind, text): kind 0 a style line (first), 1 a strength
 * line. Three wordings of each, in the order the samples use them.
 * Numbers are forever (acr_gen1_profile.h). Style lines at most 50
 * characters, strength lines at most 48 (tests/test_gen1_profile.c). */
typedef struct phrase { int num, trait, kind; const char *text; } phrase;
#define PH(n, t, k, s) { n, t, k, s }
static const phrase k_ph[] = {
    /* style */
    PH(1, 1, 0, "A CLOSE-QUARTERS FIGHTER WHO CROWDS THE ENEMY."),
    PH(2, 1, 0, "PREFERS TO FIGHT UP CLOSE AND PERSONAL."),
    PH(3, 1, 0, "CLOSES THE DISTANCE AND STAYS THERE."),
    PH(4, 2, 0, "A MID-RANGE PILOT WHO TAKES ON ALL COMERS."),
    PH(5, 2, 0, "FAVOURS MID-RANGE WORK, NEVER TOO NEAR OR FAR."),
    PH(6, 2, 0, "KEEPS THE FIGHT AT A STEADY MIDDLE DISTANCE."),
    PH(7, 3, 0, "A LONG-RANGE SPECIALIST WHO STRIKES FROM AFAR."),
    PH(8, 3, 0, "WEARS ENEMIES DOWN FROM LONG RANGE."),
    PH(9, 3, 0, "KEEPS ENEMIES AT A DISTANCE AND PICKS THEM APART."),
    PH(10, 4, 0, "AN AERIAL FIGHTER, HAPPIEST ABOVE THE ENEMY."),
    PH(11, 4, 0, "TAKES THE FIGHT TO THE SKIES AT EVERY CHANCE."),
    PH(12, 4, 0, "FIGHTS FROM THE AIR, HOPPING OVER INCOMING FIRE."),
    PH(13, 5, 0, "A BLADE SPECIALIST WHO HUNTS FOR THE CLOSE KILL."),
    PH(14, 5, 0, "LIVES FOR THE MOMENT THE LASER BLADE CONNECTS."),
    PH(15, 5, 0, "A SWORDSMAN AT HEART, ALWAYS SEEKING AN OPENING."),
    /* strengths */
    PH(16, 4, 1, "TAKES TO THE AIR WITH EASE."),
    PH(17, 4, 1, "AT HOME IN THE AIR."),
    PH(18, 4, 1, "OFTEN STRIKES FROM ABOVE."),
    PH(19, 5, 1, "DEADLY WITH THE BLADE UP CLOSE."),
    PH(20, 5, 1, "NEVER SHY OF A BLADE SWING."),
    PH(21, 5, 1, "A REAL THREAT IN BLADE RANGE."),
    PH(22, 6, 1, "REACTS IN AN INSTANT."),
    PH(23, 6, 1, "LIGHTNING-FAST REFLEXES."),
    PH(24, 6, 1, "NEVER CAUGHT NAPPING."),
    PH(25, 7, 1, "A SHARPSHOOTER WITH A STEADY AIM."),
    PH(26, 7, 1, "RARELY LETS A TARGET SLIP OUT OF SIGHT."),
    PH(27, 7, 1, "KEEPS ENEMIES SQUARELY IN THE SIGHTS."),
    PH(28, 8, 1, "BOOSTS CLEAR OF INCOMING FIRE ON INSTINCT."),
    PH(29, 8, 1, "SLIPPERY UNDER FIRE."),
    PH(30, 8, 1, "HARD TO PIN DOWN WHEN THE SHOTS FLY."),
    PH(31, 9, 1, "NEVER STAYS IN ONE SPOT FOR LONG."),
    PH(32, 9, 1, "CONSTANTLY SHIFTS FROM SIDE TO SIDE."),
    PH(33, 9, 1, "RESTLESS FOOTWORK KEEPS FOES GUESSING."),
    PH(34, 10, 1, "WAITS FOR A CLEAN LOCK BEFORE FIRING."),
    PH(35, 10, 1, "DOES NOT WASTE SHOTS WITHOUT A LOCK."),
    PH(36, 10, 1, "DISCIPLINED ON THE TRIGGER."),
    PH(37, 11, 1, "HOLDS FIRE FOR FULL MISSILE VOLLEYS."),
    PH(38, 11, 1, "LETS MISSILES FLY ONLY ON A FULL LOCK."),
    PH(39, 11, 1, "BUILDS UP MULTI-LOCKS FOR BIG VOLLEYS."),
    PH(40, 12, 1, "KEEPS UP A RELENTLESS STREAM OF FIRE."),
    PH(41, 12, 1, "NEVER LETS UP ON THE TRIGGER."),
    PH(42, 12, 1, "BURIES TARGETS UNDER CONSTANT FIRE."),
    PH(43, 13, 1, "KEEPS THE MISSILES COMING."),
    PH(44, 13, 1, "FLOODS THE ARENA WITH MISSILES."),
    PH(45, 13, 1, "NEVER SHORT OF A MISSILE TO SEND."),
    PH(46, 14, 1, "PRESSES HARD ONCE AHEAD."),
    PH(47, 14, 1, "SMELLS BLOOD AND MOVES IN FOR THE FINISH."),
    PH(48, 14, 1, "TAKES A LEAD AND DOES NOT LET GO."),
    PH(49, 15, 1, "FIGHTS HARDEST WHEN BEHIND."),
    PH(50, 15, 1, "NEVER GIVES UP, HOWEVER BAD IT LOOKS."),
    PH(51, 15, 1, "A DANGEROUS OPPONENT WHEN CORNERED."),
    PH(52, 16, 1, "STAYS CALM WHEN BEHIND AND WAITS FOR AN OPENING."),
    PH(53, 16, 1, "REGROUPS PATIENTLY AFTER TAKING DAMAGE."),
    PH(54, 16, 1, "NEVER RUSHES A COMEBACK."),
    PH(55, 17, 1, "HOLDS THE CHOSEN DISTANCE WITH DISCIPLINE."),
    PH(56, 17, 1, "DICTATES THE DISTANCE OF EVERY FIGHT."),
    PH(57, 17, 1, "KEEPS THE GAP EXACTLY WHERE IT WANTS IT."),
    PH(58, 18, 1, "CLOSES THE GAP IN A FLASH."),
    PH(59, 18, 1, "BOOST-DASHES IN WITHOUT WARNING."),
    PH(60, 18, 1, "COVERS GROUND FAST ON THE BOOSTER."),
    PH(61, 19, 1, "MANAGES ENERGY WITH CARE."),
    PH(62, 19, 1, "RARELY CAUGHT OUT OF ENERGY."),
    PH(63, 19, 1, "ALWAYS KEEPS ENERGY IN RESERVE."),
    PH(64, 20, 1, "KNOWS WHEN TO BACK OFF AND RECOVER."),
    PH(65, 20, 1, "PULLS BACK WISELY WHEN HURT."),
    PH(66, 20, 1, "LIVES TO FIGHT ANOTHER MINUTE."),
    PH(67, 21, 1, "MAKES GOOD USE OF COVER."),
    PH(68, 21, 1, "USES THE STAGE AS A SHIELD."),
    PH(69, 21, 1, "KNOWS EVERY CORNER TO HIDE BEHIND."),
    PH(70, 22, 1, "CHARGES IN FROM THE FIRST SECOND."),
    PH(71, 22, 1, "OPENS EVERY FIGHT ON THE ATTACK."),
    PH(72, 22, 1, "WASTES NO TIME AT THE START."),
    PH(73, 23, 1, "A STEADY, WELL-ROUNDED PILOT."),
    PH(74, 23, 1, "AN ALL-ROUNDER, READY FOR ANYTHING."),
    PH(75, 23, 1, "ADAPTS TO WHATEVER THE FIGHT BRINGS."),
};
#define PHRASES ((int)(sizeof k_ph / sizeof k_ph[0]))
#define RULES ((int)(sizeof k_rule / sizeof k_rule[0]))

/* ---- reading the pilot ---- */

static int field_value(const acr_gen1_pilot *p, const char *name, int *lo, int *hi) {
    const int blade_on = p->weapon[ACR_GEN1_PILOT_W_BLADE].on != 0;
    if (!strcmp(name, "range")) { *lo = 300; *hi = 9000; return blade_on ? p->dist_blade : p->dist; }
    if (!strcmp(name, "blade_on")) { *lo = 0; *hi = 1; return blade_on; }
    for (int i = 0; i < ACR_GEN1_PILOT_FIELDS; ++i)
        if (!strcmp(acr_gen1_pilot_field_name(i), name)) {
            *lo = acr_gen1_pilot_field_min(i);
            *hi = acr_gen1_pilot_field_max(i);
            return *acr_gen1_pilot_field((acr_gen1_pilot *)p, i);
        }
    *lo = *hi = 0;
    return 0;
}

static int rule_holds(const acr_gen1_pilot *p, const rule *r) {
    int lo, hi;
    const int v = field_value(p, r->field, &lo, &hi);
    return r->op == LE ? v <= r->value : r->op == GE ? v >= r->value : v == r->value;
}

static int trait_holds(const acr_gen1_pilot *p, int t) {
    if (t == T_ROUNDED) return 1;
    int any = 0;
    for (int i = 0; i < RULES; ++i)
        if (k_rule[i].trait == t) {
            if (!rule_holds(p, &k_rule[i])) return 0;
            any = 1;
        }
    return any;
}

/* How far past its threshold the trait's first rule is, 1..100 (0: it
 * doesn't hold; the well-rounded line 0 too: it's only the filler). */
static int trait_score(const acr_gen1_pilot *p, int t) {
    if (t == T_ROUNDED || !trait_holds(p, t)) return 0;
    for (int i = 0; i < RULES; ++i) {
        const rule *r = &k_rule[i];
        if (r->trait != t) continue;
        int lo, hi;
        const int v = field_value(p, r->field, &lo, &hi);
        if (r->op == EQ) return 30;
        const int span = r->op == LE ? r->value - lo : hi - r->value;
        const int past = r->op == LE ? r->value - v : v - r->value;
        return span > 0 ? 1 + 99 * (past > span ? span : past) / span : 1;
    }
    return 0;
}

uint32_t acr_gen1_profile_traits(const acr_gen1_pilot *p) {
    uint32_t m = 0;
    for (int t = 1; t < TRAITS; ++t) if (trait_holds(p, t)) m |= 1u << t;
    return m;
}

int acr_gen1_profile_phrases(void) { return PHRASES; }
int acr_gen1_profile_phrase(int i, int *trait, int *kind, const char **text) {
    if (i < 0 || i >= PHRASES) return 0;
    if (trait) *trait = k_ph[i].trait;
    if (kind) *kind = k_ph[i].kind;
    if (text) *text = k_ph[i].text;
    return k_ph[i].num;
}

static const phrase *by_num(int num) {
    for (int i = 0; i < PHRASES; ++i) if (k_ph[i].num == num) return &k_ph[i];
    return NULL;
}
/* Wording w (0..2) of trait t's lines of `kind`. */
static const phrase *wording(int t, int kind, int w) {
    const phrase *first = NULL;
    int k = 0;
    for (int i = 0; i < PHRASES; ++i) {
        if (k_ph[i].trait != t || k_ph[i].kind != kind) continue;
        if (!first) first = &k_ph[i];
        if (k++ == w) return &k_ph[i];
    }
    return first;
}

/* ---- the text ---- */

size_t acr_gen1_profile_text(const uint16_t *ph, int n, char *buf, size_t size) {
    size_t len = 0;
    if (size) buf[0] = 0;
    for (int i = 0; i < n; ++i) {
        const phrase *x = by_num(ph[i]);
        if (!x) { if (size) buf[0] = 0; return 0; }
        const int w = snprintf(len < size ? buf + len : NULL, len < size ? size - len : 0, "%s%s", i ? " " : "", x->text);
        if (w > 0) len += (size_t)w;
    }
    if (size && len >= size) buf[size - 1] = 0;
    return len;
}

int acr_gen1_profile_fits(const char *text, int cols, int rows) {
    const char *p = text;
    for (int r = 0; r < rows && *p; ++r) {   /* as arena.c's draw_wrapped */
        while (*p == ' ') ++p;
        int n = (int)strlen(p), cut = n;
        if (n > cols) {
            cut = cols;
            while (cut > 0 && p[cut] != ' ') --cut;
            if (cut == 0) cut = cols;
        }
        p += cut;
    }
    while (*p == ' ') ++p;
    return *p == 0;
}

static int text_ok(const uint16_t *ph, int n) {
    char t[256];
    const size_t len = acr_gen1_profile_text(ph, n, t, sizeof t);
    return len > 0 && len <= ACR_GEN1_PROFILE_CHARS &&
           acr_gen1_profile_fits(t, ACR_GEN1_PROFILE_COLS, ACR_GEN1_PROFILE_ROWS);
}

int acr_gen1_profile_check(const acr_gen1_pilot *p, const uint16_t *ph, int n) {
    if (!p || n < 1 || n > ACR_GEN1_PROFILE_MAX) return 0;
    uint32_t seen = 0;
    for (int i = 0; i < n; ++i) {
        const phrase *x = by_num(ph[i]);
        if (!x || x->kind != (i ? 1 : 0)) return 0;   /* the style line first, strengths after */
        if (seen & (1u << x->trait)) return 0;
        seen |= 1u << x->trait;
        if (!trait_holds(p, x->trait)) return 0;
    }
    return text_ok(ph, n);
}

/* ---- the three samples ---- */

/* Traits that hold with lines of `kind`, standout ones first. Style: the
 * blade and the air before the distance (they say more about the pilot). */
static int ranked(const acr_gen1_pilot *p, int kind, int *out) {
    int n = 0, score[TRAITS];
    for (int t = 1; t < TRAITS; ++t) {
        if (t == T_ROUNDED || !trait_holds(p, t) || !wording(t, kind, 0)) continue;
        int s = trait_score(p, t);
        if (kind == 0 && t <= 3) s = 0;   /* the distance: always there, last */
        int at = n++;
        while (at > 0 && score[at - 1] < s) { out[at] = out[at - 1]; score[at] = score[at - 1]; --at; }
        out[at] = t;
        score[at] = s;
    }
    return n;
}

void acr_gen1_profile_samples(const acr_gen1_pilot *p, acr_gen1_profile_pick out[ACR_GEN1_PROFILE_SAMPLES]) {
    int style[TRAITS], strong[TRAITS];
    const int ns = ranked(p, 0, style), nt = ranked(p, 1, strong);
    for (int i = 0; i < ACR_GEN1_PROFILE_SAMPLES; ++i) {
        acr_gen1_profile_pick *k = &out[i];
        memset(k, 0, sizeof *k);
        const int lead = ns ? style[i % ns] : 2;   /* (a pilot always has a distance) */
        k->phrase[k->n++] = (uint16_t)wording(lead, 0, i)->num;
        /* strengths: sample i starts at the i-th standout one, so the three
         * show different sides of the pilot when it has them */
        for (int j = 0; j < nt && k->n < ACR_GEN1_PROFILE_MAX; ++j) {
            const int t = strong[(i + j) % nt];
            if (t == lead) continue;
            k->phrase[k->n] = (uint16_t)wording(t, 1, i)->num;
            if (text_ok(k->phrase, k->n + 1)) ++k->n;
            else if (k->n > 1) break;   /* full: the box holds no more */
        }
        if (k->n == 1) {   /* no standout strength (or none fits): the well-rounded line */
            k->phrase[1] = (uint16_t)wording(T_ROUNDED, 1, i)->num;
            if (text_ok(k->phrase, 2)) k->n = 2;
        }
    }
}
