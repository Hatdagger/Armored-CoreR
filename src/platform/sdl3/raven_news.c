/* RAVEN NET news: the hub's ticker, the daily RAVEN NEWS mail, rival taunts
 * and challenges (raven_news.h, docs/RAVEN-NEWS.md). */
#include "raven_news.h"

#include <SDL3/SDL.h>

#include "arena.h"
#include "challenges.h"
#include "mail.h"
#include "missions.h"
#include "net_relay.h"
#include "pref_path.h"
#include "ui_motion.h"
#include "../../gen1/acr_gen1_arena.h"
#include "../../render/acr_render.h"

/* ACR ARENA's roster (data/arena/acr-arena.txt, built in): the pilots the
 * ticker and the rivals' mail talk about. */
extern const char *const acr_arena_list;

enum { NK_LIVE, NK_SIM, NK_ARENA, NK_CITY, NK_YOU, NK_KINDS };
static const char *const k_tag[NK_KINDS] = { "LIVE", "SIM", "ARENA", "CITY", "YOU" };
static const uint8_t k_tag_rgb[NK_KINDS][3] = {
    { 0x3a, 0xc8, 0x6a },   /* LIVE: green, real players */
    { 0x6a, 0x6e, 0x76 },   /* SIM: grey, made up */
    { 0xd8, 0x96, 0x2a },   /* ARENA: amber, the leagues' pilots */
    { 0x4a, 0x86, 0xc8 },   /* CITY: blue, headlines */
    { 0xe8, 0xd2, 0x3a },   /* YOU: yellow */
};

#define ITEMS_MAX 40
#define ITEM_LEN 100
typedef struct item { int kind; char text[ITEM_LEN]; } item;

#define POOL_MAX 128
#define ROSTER_MAX 100
typedef struct pilot { char pilot[24], ac[24], team[24]; int league, cls; char cls_letter; } pilot;

static struct {
    int on, inited;
    char pilot[24];                          /* the save's pilot, upper case */
    raven_news_mission pool[POOL_MAX];
    int npool;
    pilot roster[ROSTER_MAX];
    int nroster;
    /* the relay's news */
    relay_req *req;
    int got;                                 /* 1 answered, 2 no relay / failed */
    int ravens, flights;
    struct { int age_s; char mission[12]; int time_ms; char pilot[24]; } clear[12];
    int nclear;
    struct { char mission[12]; int time_ms; char pilot[24]; } best[POOL_MAX];
    int nbest;
    /* the ticker */
    item items[ITEMS_MAX];
    int nitems;
    float scroll;                            /* how far the band has moved (HUD units) */
    uint64_t last_ms;
    uint32_t seed;
    /* raven-news.txt */
    char day[16];
    int ch_on;                               /* a challenge is open */
    char ch_mission[12], ch_name[40], ch_from[24];
    int ch_kind;                             /* 1: AP left at least ch_target %, 2: clear under ch_target ms */
    int ch_target, ch_prize, ch_until;       /* ch_until: the last day (days since 1970) */
    char you[4][ITEM_LEN];                   /* your own news, newest first */
    int welcomed;
} N;

/* ---- small helpers ---- */

static uint32_t rnd(void) { N.seed = N.seed * 1664525u + 1013904223u; return N.seed >> 8; }
static int pick(int n) { return n > 0 ? (int)(rnd() % (uint32_t)n) : 0; }
static void upper(char *s) { for (; *s; ++s) if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 32); }
/* Printable for the HUD font, no field breaks. */
static void clean(char *out, size_t size, const char *in) {
    size_t k = 0;
    for (; in && *in && k + 1 < size; ++in) {
        const char c = *in;
        out[k++] = (c >= 32 && c < 127 && c != '|') ? c : ' ';
    }
    out[k] = 0;
    upper(out);
}
static void mmss(int ms, char *out, size_t size) {
    const int s = ms / 1000;
    SDL_snprintf(out, size, "%d:%02d", s / 60, s % 60);
}
static void coam(int v, char *out, size_t size) {
    char d[16];
    SDL_snprintf(d, sizeof d, "%d", v < 0 ? -v : v);
    const int n = (int)SDL_strlen(d);
    size_t o = 0;
    if (v < 0 && o + 1 < size) out[o++] = '-';
    for (int i = 0; i < n && o + 2 < size; ++i) {
        out[o++] = d[i];
        if ((n - 1 - i) % 3 == 0 && i != n - 1) out[o++] = ',';
    }
    out[o] = 0;
}
static int days_now(void) {
    SDL_Time t = 0;
    SDL_GetCurrentTime(&t);
    return (int)(t / SDL_NS_PER_SECOND / 86400);
}
static void day_text(int days, char out[16]) {
    SDL_DateTime d;
    if (SDL_TimeToDateTime((SDL_Time)days * 86400 * SDL_NS_PER_SECOND + 12 * 3600 * SDL_NS_PER_SECOND, &d, false))
        SDL_snprintf(out, 16, "%04d-%02d-%02d", d.year, d.month, d.day);
    else out[0] = 0;
}
static void today(char out[16]) {
    SDL_Time t = 0;
    SDL_DateTime d;
    SDL_GetCurrentTime(&t);
    if (SDL_TimeToDateTime(t, &d, true)) SDL_snprintf(out, 16, "%04d-%02d-%02d", d.year, d.month, d.day);
    else out[0] = 0;
}
static const raven_news_mission *pool_find(const char *id) {
    for (int i = 0; i < N.npool; ++i) if (!SDL_strcmp(N.pool[i].id, id)) return &N.pool[i];
    return NULL;
}

/* ---- made-up content: every piece of it is tagged SIM, ARENA or CITY ---- */

/* Simulated Ravens' call signs (SIM): nobody real. */
static const char *const k_sim[] = {
    "KESTREL-9", "DUSTWALKER", "HALF MOON", "IRON PSALM", "RUST ORCHID", "LOW TIDE", "PALE COURIER", "NIGHT LADDER",
    "STATIC SAINT", "GREY HERON", "BOX CANYON", "COLD CHAPEL", "SLAG ANGEL", "TIN WOLF", "LAMPLIGHTER", "SECOND SUN",
    "MUD LARK", "QUIET RIOT", "HOLLOW POINT", "SPARROWHAWK", "BLUE FUSE", "WIRE SAINT", "DRY CREEK", "OLD GLASS",
    "SALT LICK", "FERRYMAN", "CINDER BOX", "LATE FROST", "PIKE", "VESPER", "MILEPOST", "SNOWBLIND",
};
/* Calder City headlines (CITY): the world the leagues live in. */
static const char *const k_city[] = {
    "CALDER CITY: POWER RATIONING ON THE EAST GRID UNTIL FRIDAY",
    "CHROME AND MURAKUMO DENY TALKS ON THE OLD RAIL YARD",
    "RAVEN'S NEST REMINDS PILOTS: REPAIR BILLS ARE DUE ON LANDING",
    "SAND STORM WARNING FOR THE OUTER DUNES. SORTIES MAY RUN LONG",
    "GARAGE STRIKE ENDS: AMMO PRICES BACK TO NORMAL",
    "SECTOR 7 RESIDENTS COMPLAIN OF NIGHT-TIME BOOSTER NOISE",
    "UNDERGROUND TRAM LINE 3 SHUT AFTER 'UNSCHEDULED SORTIE'",
    "ACR ARENA BROADCAST HITS A RECORD AUDIENCE IN THE BAR DISTRICT",
    "CITY COUNCIL VOTES AGAIN ON BANNING ACS FROM THE HARBOUR",
    "BLACK MARKET LASER BLADES SEIZED AT THE NORTH GATE",
    "MURAKUMO POSTS RECORD PROFITS. NOBODY IS SURPRISED",
    "CHROME OPENS A NEW TEST RANGE. NEIGHBOURS ASK WHY IT GLOWS",
    "WEATHER: ACID RAIN OVER THE OLD CITY. KEEP YOUR JOINTS SEALED",
    "BOOKMAKERS SHORTEN THE ODDS ON A NEW NAME IN CLASS A",
    "A RAVEN'S AC SPOTTED PARKED OUTSIDE A NOODLE BAR. AGAIN",
    "LOST: ONE BAZOOKA, LAST SEEN IN THE SCRAPYARD. REWARD OFFERED",
    "REFINERY FIRE OUT AFTER THREE DAYS. CAUSE 'UNDER REVIEW'",
    "MECHANICS' GUILD: 'PLEASE STOP KICKING DOORS'",
    "NEW HIGHWAY BRIDGE OPENS. RAVENS ASKED NOT TO STAND ON IT",
    "THE DEEP LEAGUE STILL DOES NOT EXIST, SAYS THE POLICE CHIEF",
    "FOG ON THE HARBOUR. PILOTS ASKED TO TRUST THEIR RADAR",
    "SCRAP PRICES UP: ONE PILOT'S LOSS IS A DEALER'S GAIN",
    "CITY ZOO'S ROBOT ELEPHANT RETIRED AFTER 40 YEARS",
    "LOCAL BAR RENAMES DRINK AFTER THE ACR ARENA'S NUMBER ONE",
    "NIGHT CURFEW LIFTED IN THE CANAL WARDS",
    "SPARE PARTS SHORTAGE: GENERATORS ON BACK ORDER",
    "RAVEN NET MAINTENANCE TONIGHT. EXPECT STATIC",
    "MISSING CARGO TRAIN FOUND HALF BURIED IN THE DUNES",
};
static const char *const k_taunt[] = {
    "I WATCHED YOUR LAST SORTIE, %s. MY MECHANIC LAUGHED. I DIDN'T. NOT YET.",
    "THEY SAY YOU'RE CLIMBING, %s. THE LADDER GETS NARROW UP HERE.",
    "%s. NICE PAINT. SHAME ABOUT THE PILOT.",
    "ONE RANK BETWEEN US, %s. I'D ENJOY IT WHILE IT LASTS.",
    "MY AC HAS MORE HOURS ON IT THAN YOU HAVE SLEEP, %s.",
    "THE CROWD CHANTS YOUR NAME, %s. THEY CHANT MINE LOUDER.",
    "COME TO THE ARENA, %s. BRING SPARE ARMOUR. BRING TWO.",
    "I'D OFFER YOU A RIDE HOME AFTER OUR FIGHT, %s. YOUR AC WON'T BE ABLE TO WALK.",
    "%s, I LEFT A DENT IN THE WALL WHERE MY LAST CHALLENGER STOOD. COME SEE IT.",
    "YOU'RE GOOD, %s. GOOD ISN'T ENOUGH.",
    "I HEAR YOU TAKE EVERY JOB THE CLIENTS THROW YOU, %s. TAKE THIS ONE TOO.",
    "NO HARD FEELINGS WHEN I BEAT YOU, %s. ACTUALLY, A FEW.",
};
static const char *const k_dare[] = {
    "THINK YOU'RE FASTER THAN ME? PROVE IT.",
    "THE BOOKMAKERS SAY YOU CAN'T. I SAY THEY'RE RIGHT.",
    "I DID IT LAST WEEK WITHOUT BREAKING A SWEAT.",
    "DO THIS AND I'LL STOP CALLING YOU A ROOKIE.",
    "THE CROWD WANTS A SHOW. GIVE THEM ONE.",
};

/* ---- ACR ARENA's roster ---- */

static void roster_read(void) {
    N.nroster = 0;
    int league = 1, cls = -1;
    char letter = '?';
    for (const char *l = acr_arena_list; l && *l;) {
        const char *eol = SDL_strchr(l, '\n');
        const size_t len = eol ? (size_t)(eol - l) : SDL_strlen(l);
        char line[256];
        SDL_strlcpy(line, l, len + 1 < sizeof line ? len + 1 : sizeof line);
        char *eq = SDL_strchr(line, '=');
        if (line[0] != '#' && eq) {
            *eq = 0;
            char *v = eq + 1;
            while (*v == ' ') ++v;
            char *f[3] = { v, NULL, NULL };
            for (int k = 1; k < 3; ++k) { char *b = f[k - 1] ? SDL_strchr(f[k - 1], '|') : NULL; if (b) { *b = 0; f[k] = b + 1; } }
            for (int k = 0; k < 3; ++k) {
                if (!f[k]) continue;
                while (*f[k] == ' ') ++f[k];
                char *e = f[k] + SDL_strlen(f[k]);
                while (e > f[k] && (e[-1] == ' ' || e[-1] == '\r')) *--e = 0;
            }
            if (!SDL_strncmp(line, "league", 6)) { league = SDL_atoi(v); cls = -1; }
            else if (!SDL_strncmp(line, "class", 5)) { ++cls; letter = v[0]; }
            else if (!SDL_strncmp(line, "ac ", 3) && N.nroster < ROSTER_MAX) {
                pilot *p = &N.roster[N.nroster++];
                clean(p->pilot, sizeof p->pilot, f[0]);
                clean(p->ac, sizeof p->ac, f[1] ? f[1] : "");
                clean(p->team, sizeof p->team, f[2] && SDL_strcmp(f[2], "-") ? f[2] : "");
                p->league = league;
                p->cls = cls < 0 ? 0 : cls;
                p->cls_letter = letter;
            }
        }
        l = eol ? eol + 1 : l + len;
    }
}
/* League l's pilot at disc rank r (its place in the file), NULL none. */
static const pilot *roster_at(int league, int r) {
    int k = 0;
    for (int i = 0; i < N.nroster; ++i)
        if (N.roster[i].league == league && ++k == r) return &N.roster[i];
    return NULL;
}
/* Your rival: the ACR ARENA pilot one rank above you; at the top, the
 * DEEP LEAGUE's number one. *rank = their rank (0 the Deep League's). */
static const pilot *rival(int *rank) {
    int above = 0;
    const int mine = arena_league_place(ACR_GEN1_ARENA_ACR, &above);
    if (mine > 1 && above > 0) { *rank = mine - 1; return roster_at(1, above); }
    *rank = 0;
    return mine == 1 ? roster_at(2, 1) : roster_at(1, 49) ? roster_at(1, 49) : roster_at(1, 1);
}

/* ---- raven-news.txt ---- */

static void path_of(char *out, size_t size) {
    char *pref = acr_pref_path();
    SDL_snprintf(out, size, "%sraven-news.txt", pref ? pref : "");
    SDL_free(pref);
}
static void save(void) {
    char path[512];
    path_of(path, sizeof path);
    SDL_IOStream *io = SDL_IOFromFile(path, "wb");
    if (!io) return;
    SDL_IOprintf(io, "day=%s\nwelcomed=%d\n", N.day, N.welcomed);
    if (N.ch_on)
        SDL_IOprintf(io, "ch=%s|%s|%s|%d|%d|%d|%d\n", N.ch_mission, N.ch_name, N.ch_from, N.ch_kind, N.ch_target, N.ch_prize, N.ch_until);
    for (int i = 0; i < 4; ++i) if (N.you[i][0]) SDL_IOprintf(io, "you=%s\n", N.you[i]);
    SDL_CloseIO(io);
}
static void load(void) {
    char path[512];
    path_of(path, sizeof path);
    char *t = (char *)SDL_LoadFile(path, NULL);
    if (!t) return;
    int nyou = 0;
    for (char *l = t; l && *l;) {
        char *nl = SDL_strchr(l, '\n');
        if (nl) *nl = 0;
        if (!SDL_strncmp(l, "day=", 4)) SDL_strlcpy(N.day, l + 4, sizeof N.day);
        else if (!SDL_strncmp(l, "welcomed=", 9)) N.welcomed = SDL_atoi(l + 9);
        else if (!SDL_strncmp(l, "you=", 4) && nyou < 4) clean(N.you[nyou++], ITEM_LEN, l + 4);
        else if (!SDL_strncmp(l, "ch=", 3)) {
            char *f[7] = { l + 3 };
            int k = 1;
            for (char *p = l + 3; *p && k < 7; ++p) if (*p == '|') { *p = 0; f[k++] = p + 1; }
            if (k == 7) {
                SDL_strlcpy(N.ch_mission, f[0], sizeof N.ch_mission);
                SDL_strlcpy(N.ch_name, f[1], sizeof N.ch_name);
                SDL_strlcpy(N.ch_from, f[2], sizeof N.ch_from);
                N.ch_kind = SDL_atoi(f[3]);
                N.ch_target = SDL_atoi(f[4]);
                N.ch_prize = SDL_atoi(f[5]);
                N.ch_until = SDL_atoi(f[6]);
                N.ch_on = (N.ch_kind == 1 || N.ch_kind == 2) && N.ch_mission[0];
            }
        }
        l = nl ? nl + 1 : NULL;
    }
    SDL_free(t);
}
static void you_add(const char *text) {
    SDL_memmove(N.you[1], N.you[0], sizeof N.you[0] * 3);
    clean(N.you[0], ITEM_LEN, text);
}

static void build_items(void);

/* ---- the challenge ---- */

static void challenge_text(char *out, size_t size) {
    char t[16];
    if (N.ch_kind == 2) { mmss(N.ch_target, t, sizeof t); SDL_snprintf(out, size, "CLEAR %s IN UNDER %s", N.ch_mission, t); }
    else SDL_snprintf(out, size, "CLEAR %s WITH %d%% AP OR MORE LEFT", N.ch_mission, N.ch_target);
}

/* A new challenge from `from` on a mission on offer; 1 if one was made. */
static int challenge_new(const pilot *from) {
    int open[POOL_MAX], n = 0;
    for (int i = 0; i < N.npool; ++i) if (N.pool[i].open) open[n++] = i;
    if (!n || !from) return 0;
    const raven_news_mission *m = &N.pool[open[pick(n)]];
    SDL_strlcpy(N.ch_mission, m->id, sizeof N.ch_mission);
    clean(N.ch_name, sizeof N.ch_name, m->name);
    SDL_strlcpy(N.ch_from, from->pilot, sizeof N.ch_from);
    /* a time to beat when real players have one (their record plus a third,
     * so it can be done), else AP left */
    int rec = 0;
    for (int i = 0; i < N.nbest; ++i) if (!SDL_strcmp(N.best[i].mission, m->id)) rec = N.best[i].time_ms;
    if (rec >= 10000 && pick(2)) { N.ch_kind = 2; N.ch_target = (rec * 4 / 3 + 4999) / 5000 * 5000; }
    else { N.ch_kind = 1; N.ch_target = 40 + 5 * pick(9); }   /* 40..80 % */
    int prize = m->reward > 0 ? m->reward / 2 : 10000;
    prize += prize * (N.ch_kind == 1 ? N.ch_target - 40 : 20) / 100;
    prize = (prize + 999) / 1000 * 1000;
    N.ch_prize = SDL_clamp(prize, 5000, 60000);
    N.ch_until = days_now() + 3;
    N.ch_on = 1;
    return 1;
}

int32_t raven_news_mission_done(const char *id, int cleared, int time_ms, int ap_pct) {
    if (!N.on || !N.ch_on || !id || SDL_strcmp(id, N.ch_mission)) return 0;
    char goal[80], line[ITEM_LEN], body[900], prize[24];
    challenge_text(goal, sizeof goal);
    coam(N.ch_prize, prize, sizeof prize);
    const int met = cleared && (N.ch_kind == 1 ? ap_pct >= N.ch_target : time_ms > 0 && time_ms < N.ch_target);
    if (!met) {
        SDL_snprintf(line, sizeof line, "%s: NOT THIS TIME. %s'S CHALLENGE STAYS OPEN", N.ch_mission, N.ch_from);
        you_add(line);
        save();
        build_items();
        return 0;
    }
    const int32_t pay = N.ch_prize;
    char what[32];
    if (N.ch_kind == 1) SDL_snprintf(what, sizeof what, "%d%% AP LEFT", ap_pct);
    else mmss(time_ms, what, sizeof what);
    SDL_snprintf(line, sizeof line, "YOU MET %s'S CHALLENGE ON %s (%s): +%s COAM", N.ch_from, N.ch_mission, what, prize);
    you_add(line);
    SDL_snprintf(body, sizeof body,
                 "CHALLENGE MET.\n\n%s.\nYOU DID IT: %s.\n\n%s COAM HAS BEEN PAID INTO YOUR ACCOUNT BY THE CALDER BOOKMAKERS.\n\n"
                 "%s HAS BEEN TOLD. EXPECT A NEW CHALLENGE TOMORROW.",
                 goal, what, prize, N.ch_from);
    mail_news("CALDER BOOKMAKERS", "CHALLENGE MET", body, 0);
    N.ch_on = 0;
    save();
    build_items();
    SDL_Log("raven news: challenge on %s met, %d COAM", id, (int)pay);
    return pay;
}

/* ---- the ticker's items ---- */

static void add(int kind, const char *text) {
    if (N.nitems >= ITEMS_MAX) return;
    N.items[N.nitems].kind = kind;
    clean(N.items[N.nitems].text, ITEM_LEN, text);
    ++N.nitems;
}
static const char *mission_name(const char *id) {
    const raven_news_mission *m = pool_find(id);
    return m && m->name[0] ? m->name : "";
}
static void age_text(int s, char *out, size_t size) {
    if (s < 3600) SDL_snprintf(out, size, "%d MIN AGO", SDL_max(1, s / 60));
    else if (s < 86400) SDL_snprintf(out, size, "%d H AGO", s / 3600);
    else SDL_snprintf(out, size, "%d DAYS AGO", s / 86400);
}

static void build_items(void) {
    item cat[NK_KINDS][16];
    int nc[NK_KINDS] = { 0 };
    char t[ITEM_LEN], a[24], b[24];
#define PUT(k) do { if (nc[k] < 16) { cat[k][nc[k]].kind = k; SDL_strlcpy(cat[k][nc[k]].text, t, ITEM_LEN); ++nc[k]; } } while (0)
    /* YOU: the open challenge, then your own news */
    if (N.ch_on) {
        char goal[80], prize[24];
        challenge_text(goal, sizeof goal);
        coam(N.ch_prize, prize, sizeof prize);
        const int left = N.ch_until - days_now();
        char lt[16];
        if (left <= 0) SDL_strlcpy(lt, "LAST DAY", sizeof lt);
        else SDL_snprintf(lt, sizeof lt, "%d DAY%s LEFT", left, left == 1 ? "" : "S");
        SDL_snprintf(t, sizeof t, "%s'S CHALLENGE: %s. PRIZE %s COAM, %s", N.ch_from, goal, prize, lt);
        PUT(NK_YOU);
    }
    for (int i = 0; i < 4; ++i) if (N.you[i][0]) { SDL_strlcpy(t, N.you[i], sizeof t); PUT(NK_YOU); }
    /* the arena season (docs/SEASONS.md): days left, your ACR ARENA rank */
    { arena_season_headline(t, sizeof t); if (t[0]) PUT(NK_YOU); }
    /* today's daily challenge (MISSION > CHALLENGES, docs/CHALLENGES.md) */
    { const char *h = challenges_headline(); if (h) { SDL_snprintf(t, sizeof t, "%s. MISSION > CHALLENGES", h); PUT(NK_YOU); } }
    /* LIVE: real players, from the relay */
    if (N.got == 1 && N.ravens > 0) {
        SDL_snprintf(t, sizeof t, "%d RAVEN%s FLEW %d SORTIE%s ON RAVEN NET THIS WEEK", N.ravens, N.ravens == 1 ? "" : "S",
                     N.flights, N.flights == 1 ? "" : "S");
        PUT(NK_LIVE);
    }
    for (int i = 0; i < N.nclear; ++i) {
        mmss(N.clear[i].time_ms, a, sizeof a);
        age_text(N.clear[i].age_s, b, sizeof b);
        const char *nm = mission_name(N.clear[i].mission);
        SDL_snprintf(t, sizeof t, "RAVEN %s CLEARED %s%s%s IN %s, %s", N.clear[i].pilot, N.clear[i].mission, nm[0] ? " " : "", nm, a, b);
        PUT(NK_LIVE);
    }
    for (int k = 0; k < 3 && N.nbest; ++k) {
        const int i = pick(N.nbest);
        mmss(N.best[i].time_ms, a, sizeof a);
        SDL_snprintf(t, sizeof t, "RECORD: %s IN %s BY %s. CAN YOU BEAT IT?", N.best[i].mission, a, N.best[i].pilot);
        PUT(NK_LIVE);
    }
    /* SIM: made-up Ravens, only to fill a quiet board */
    const int want_sim = N.nclear >= 6 ? 0 : 6 - N.nclear;
    int open[POOL_MAX], no = 0;
    for (int i = 0; i < N.npool; ++i) if (N.pool[i].open || no < 4) open[no++] = i;
    for (int k = 0; k < want_sim && no; ++k) {
        const raven_news_mission *m = &N.pool[open[pick(no)]];
        const int limit = m->time_ms > 0 ? m->time_ms : 360000;
        const int ms = limit * (35 + pick(50)) / 100;
        mmss(ms, a, sizeof a);
        const char *who = k_sim[pick((int)SDL_arraysize(k_sim))];
        if (pick(4) == 0) SDL_snprintf(t, sizeof t, "RAVEN %s FAILED %s %s. RECOVERY TEAM SENT", who, m->id, m->name);
        else SDL_snprintf(t, sizeof t, "RAVEN %s CLEARED %s %s IN %s WITH %d%% AP", who, m->id, m->name, a, 15 + pick(80));
        PUT(NK_SIM);
    }
    /* ARENA: the leagues' own pilots */
    for (int k = 0; k < 4 && N.nroster > 1; ++k) {
        const pilot *p = &N.roster[pick(N.nroster)];
        const pilot *q = NULL;
        for (int tries = 0; tries < 20 && !q; ++tries) {
            const pilot *c = &N.roster[pick(N.nroster)];
            if (c != p && c->league == p->league && c->cls == p->cls) q = c;
        }
        const char *lg = p->league == 2 ? "DEEP LEAGUE" : "ACR ARENA";
        if (q && pick(3)) SDL_snprintf(t, sizeof t, "%s CLASS %c: %s (%s) BEAT %s IN A PRACTICE BOUT", lg, p->cls_letter, p->pilot, p->ac, q->pilot);
        else if (p->team[0]) SDL_snprintf(t, sizeof t, "%s: %s SIGNS A NEW SPONSOR FOR %s", lg, p->team, p->ac);
        else SDL_snprintf(t, sizeof t, "%s: %s REFITS %s AFTER A ROUGH WEEK", lg, p->pilot, p->ac);
        PUT(NK_ARENA);
    }
    {
        int r = 0;
        const pilot *rv = rival(&r);
        if (rv && r) { SDL_snprintf(t, sizeof t, "ACR ARENA: YOUR RIVAL %s HOLDS RANK %d. ONE WIN AWAY", rv->pilot, r); PUT(NK_ARENA); }
    }
    /* CITY */
    for (int k = 0; k < 4; ++k) { SDL_strlcpy(t, k_city[pick((int)SDL_arraysize(k_city))], sizeof t); PUT(NK_CITY); }
#undef PUT
    /* interleave: YOU first, then one of each kind in turn */
    N.nitems = 0;
    for (int i = 0; i < nc[NK_YOU]; ++i) add(NK_YOU, cat[NK_YOU][i].text);
    static const int order[4] = { NK_LIVE, NK_CITY, NK_SIM, NK_ARENA };
    for (int round = 0; round < 16; ++round)
        for (int o = 0; o < 4; ++o)
            if (round < nc[order[o]]) add(order[o], cat[order[o]][round].text);
}

/* ---- the relay ---- */

int raven_news_parse(const char *text) {
    N.ravens = N.flights = N.nclear = N.nbest = 0;
    int got = 0;
    for (const char *l = text; l && *l;) {
        const char *nl = SDL_strchr(l, '\n');
        char line[128];
        const size_t n = nl ? (size_t)(nl - l) : SDL_strlen(l);
        SDL_strlcpy(line, l, n + 1 < sizeof line ? n + 1 : sizeof line);
        char key[12] = "", a[16] = "", b[16] = "", c[16] = "";
        const int f = SDL_sscanf(line, "%11s %15s %15s %15s", key, a, b, c);
        /* the pilot: the rest of the line after `skip` words */
        const char *rest = line;
        const int skip = !SDL_strcmp(key, "clear") ? 4 : 3;
        for (int w = 0; w < skip && *rest; ++w) { while (*rest && *rest != ' ') ++rest; while (*rest == ' ') ++rest; }
        if (f >= 2 && !SDL_strcmp(key, "ravens")) { N.ravens = SDL_atoi(a); got = 1; }
        else if (f >= 2 && !SDL_strcmp(key, "flights")) N.flights = SDL_atoi(a);
        else if (f >= 4 && !SDL_strcmp(key, "clear") && N.nclear < 12) {
            N.clear[N.nclear].age_s = SDL_atoi(a);
            clean(N.clear[N.nclear].mission, sizeof N.clear[0].mission, b);
            N.clear[N.nclear].time_ms = SDL_atoi(c);
            clean(N.clear[N.nclear].pilot, sizeof N.clear[0].pilot, *rest ? rest : "RAVEN");
            if (N.clear[N.nclear].time_ms > 0) ++N.nclear;
        } else if (f >= 3 && !SDL_strcmp(key, "best") && N.nbest < POOL_MAX) {
            clean(N.best[N.nbest].mission, sizeof N.best[0].mission, a);
            N.best[N.nbest].time_ms = SDL_atoi(b);
            clean(N.best[N.nbest].pilot, sizeof N.best[0].pilot, *rest ? rest : "RAVEN");
            if (N.best[N.nbest].time_ms > 0) ++N.nbest;
        }
        l = nl ? nl + 1 : NULL;
    }
    return got ? 1 + N.nclear + N.nbest : 0;
}

/* ---- the day's mail ---- */

static void daily_mail(void) {
    char body[1600], line[200], subj[48];
    int r = 0;
    const pilot *rv = rival(&r);
    const char *you = N.pilot[0] ? N.pilot : "RAVEN";
    if (!N.welcomed) {
        mail_news("RAVEN NET NEWS", "WELCOME TO RAVEN NEWS",
                  "THE BAND ACROSS THE TOP OF YOUR HANGAR SCREEN IS RAVEN NET'S NEWS. WHAT THE TAGS MEAN:\n\n"
                  "LIVE  - REAL PLAYERS' CLEARS AND RECORDS, FROM RAVEN NET (ONLINE ONLY).\n"
                  "SIM   - SIMULATED RAVENS. MADE UP TO KEEP THE BOARD BUSY WHEN FEW PILOTS ARE ABOUT. NOT REAL PLAYERS.\n"
                  "ARENA - THE ACR ARENA AND DEEP LEAGUE PILOTS (THE GAME'S OWN CHARACTERS).\n"
                  "CITY  - CALDER CITY HEADLINES.\n"
                  "YOU   - YOUR OWN NEWS AND YOUR OPEN CHALLENGE.\n\n"
                  "ONCE A DAY YOUR RIVAL, THE ACR ARENA PILOT ONE RANK ABOVE YOU, MAY SEND YOU A CHALLENGE: CLEAR A MISSION "
                  "TO A MARK FOR A COAM PRIZE, PAID WHEN YOU LAND.",
                  0);
        N.welcomed = 1;
    }
    /* the digest */
    body[0] = 0;
    if (N.got == 1 && N.ravens > 0) {
        SDL_snprintf(line, sizeof line, "LIVE: %d RAVEN%s FLEW %d SORTIE%s THIS WEEK.\n", N.ravens, N.ravens == 1 ? "" : "S", N.flights,
                     N.flights == 1 ? "" : "S");
        SDL_strlcat(body, line, sizeof body);
        for (int i = 0; i < N.nclear && i < 3; ++i) {
            char t[16];
            mmss(N.clear[i].time_ms, t, sizeof t);
            SDL_snprintf(line, sizeof line, "LIVE: %s CLEARED %s IN %s.\n", N.clear[i].pilot, N.clear[i].mission, t);
            SDL_strlcat(body, line, sizeof body);
        }
    } else SDL_strlcat(body, "RAVEN NET IS QUIET TODAY (OR YOU ARE OFFLINE). THE BOARD IS RUNNING ON SIMULATED RAVENS.\n", sizeof body);
    SDL_strlcat(body, "\nCITY: ", sizeof body);
    SDL_strlcat(body, k_city[pick((int)SDL_arraysize(k_city))], sizeof body);
    SDL_strlcat(body, ".\nCITY: ", sizeof body);
    SDL_strlcat(body, k_city[pick((int)SDL_arraysize(k_city))], sizeof body);
    SDL_strlcat(body, ".\n", sizeof body);
    if (rv) {
        SDL_snprintf(line, sizeof line, "\nARENA: YOUR RIVAL IS %s (%s), %s.\n", rv->pilot, rv->ac,
                     r ? "ONE RANK ABOVE YOU IN THE ACR ARENA" : "NUMBER ONE OF THE DEEP LEAGUE");
        SDL_strlcat(body, line, sizeof body);
    }
    mail_news("RAVEN NET NEWS", "DAILY DIGEST", body, 0);
    /* the rival: a challenge when none is open, else a taunt */
    if (!rv) return;
    if (N.ch_on && N.ch_until < days_now()) {   /* run out */
        SDL_snprintf(line, sizeof line, "%s'S CHALLENGE ON %s RAN OUT", N.ch_from, N.ch_mission);
        you_add(line);
        N.ch_on = 0;
    }
    char taunt[200];
    SDL_snprintf(taunt, sizeof taunt, k_taunt[pick((int)SDL_arraysize(k_taunt))], you);
    if (!N.ch_on && challenge_new(rv)) {
        char goal[80], prize[24], until[16];
        challenge_text(goal, sizeof goal);
        coam(N.ch_prize, prize, sizeof prize);
        day_text(N.ch_until, until);
        SDL_snprintf(body, sizeof body,
                     "%s\n\n%s\n\nCHALLENGE: %s (%s).\nPRIZE: %s COAM, PAID BY THE CALDER BOOKMAKERS WHEN YOU LAND.\nOPEN UNTIL %s.\n\n"
                     "FLY IT FROM MISSION > MISSIONS. ONE CLEAR THAT MAKES THE MARK IS ENOUGH.\n\n- %s, %s",
                     taunt, k_dare[pick((int)SDL_arraysize(k_dare))], goal, N.ch_name, prize, until, rv->pilot, rv->ac);
        SDL_snprintf(subj, sizeof subj, "CHALLENGE: %s", N.ch_mission);
        mail_news(rv->pilot, subj, body, 1);
    } else {
        SDL_snprintf(body, sizeof body, "%s\n\n- %s, %s", taunt, rv->pilot, rv->ac);
        mail_news(rv->pilot, "A WORD FROM YOUR RIVAL", body, 0);
    }
}

/* ---- start-up and every frame ---- */

void raven_news_init(const char *pilot) {
    const char *off = SDL_getenv("ACR_NO_NEWS");
    N.on = !(off && *off && *off != '0');
    if (!N.on) return;
    N.inited = 1;
    clean(N.pilot, sizeof N.pilot, pilot ? pilot : "");
    N.seed = (uint32_t)days_now() * 2654435761u ^ (uint32_t)SDL_GetTicks();
    N.npool = missions_news_list(N.pool, POOL_MAX);
    roster_read();
    load();
    N.req = relay_url()[0] ? relay_start("GET", "/v1/news", NULL, NULL) : NULL;
    N.got = N.req ? 0 : 2;
    build_items();
    if (!N.req) {   /* offline: the day's mail now */
        char d[16];
        today(d);
        const char *now = SDL_getenv("ACR_NEWS_NOW");
        if (SDL_strcmp(d, N.day) || (now && *now == '1')) { SDL_strlcpy(N.day, d, sizeof N.day); daily_mail(); build_items(); }
        save();
    }
}

void raven_news_poll(void) {
    if (!N.on || !N.req) return;
    int status = 0;
    const char *body = NULL;
    if (!relay_done(N.req, &status, &body)) return;
    N.got = status == 200 && body && raven_news_parse(body) ? 1 : 2;
    relay_free(N.req);
    N.req = NULL;
    SDL_Log("raven news: %s (%d ravens, %d clears, %d records)", N.got == 1 ? "the relay's news" : "no news from the relay",
            N.ravens, N.nclear, N.nbest);
    char d[16];
    today(d);
    const char *now = SDL_getenv("ACR_NEWS_NOW");
    if (SDL_strcmp(d, N.day) || (now && *now == '1')) { SDL_strlcpy(N.day, d, sizeof N.day); daily_mail(); }
    build_items();
    save();
}

void raven_news_ticker(float hud_w, uint64_t now_ms) {
    if (!N.on || !N.nitems) return;
    const float size = 10, h = 20, y = 3;   /* 10-unit letters: readable on a 480-line CRT */
    float dt = N.last_ms ? (float)(now_ms - N.last_ms) / 1000.0f : 0;
    if (dt > 0.25f) dt = 0.25f;
    N.last_ms = now_ms;
    N.scroll += dt * 62.0f;
    /* the band */
    acr_hud_rect(0, y, hud_w, h, 6, 10, 12, 200, 1);
    acr_hud_rect(0, y + h, hud_w, 1, 0x2f, 0x6b, 0x54, 255, 1);
    /* the whole loop's width: each item = tag box + text + gap */
    float total = 0;
    for (int i = 0; i < N.nitems; ++i) total += ((float)SDL_strlen(k_tag[N.items[i].kind]) + 1.5f + (float)SDL_strlen(N.items[i].text) + 4) * size;
    if (total <= 0) return;
    const float label_w = 12 * size + 12;
    while (N.scroll > total) N.scroll -= total;
    float x = label_w + 8 - N.scroll;
    /* screen motion (ui_motion.h): every few seconds the feed glitches for a
     * moment (the line jumps a few units, a ghost beside it, a streak of static),
     * and the label's edge flashes as each item comes out from under it. */
    const int live = ui_motion_on();
    const uint64_t gp = 5200 + (now_ms / 5200 * 2654435761u >> 7) % 3600;   /* the gap changes each time */
    const int gt = live ? (int)(now_ms % gp) : 1000;
    const int glitch = gt < 150;
    const float jx = glitch ? (gt < 50 ? 4.0f : gt < 100 ? -3.0f : 2.0f) : 0.0f;
    x += jx;
    float edge = 0;   /* 0..1: an item's tag has just come out from under the label */
    for (int pass = 0; pass < 2 && x < hud_w; ++pass)
        for (int i = 0; i < N.nitems && x < hud_w; ++i) {
            const item *it = &N.items[i];
            const float tw = (float)SDL_strlen(k_tag[it->kind]) * size;
            const float w = tw + 1.5f * size + (float)SDL_strlen(it->text) * size + 4 * size;
            if (x + w > label_w) {
                const uint8_t *c = k_tag_rgb[it->kind];
                acr_hud_rect(x - 3, y + 3, tw + 6, h - 6, c[0], c[1], c[2], 255, 1);
                acr_hud_text_size(x, y + 5, k_tag[it->kind], size, 8, 10, 12, 255);
                const int you = it->kind == NK_YOU;
                if (glitch)   /* the ghost: the same line, off to the side */
                    acr_hud_text_size(x + tw + 1.5f * size + (jx > 0 ? -6.0f : 6.0f), y + 5, it->text, size, 0x4a, 0xd8, 0xc8, 110);
                acr_hud_text_size(x + tw + 1.5f * size, y + 5, it->text, size, you ? 0xff : 0xd8, you ? 0xe6 : 0xe4, you ? 0x8a : 0xdc, 255);
                /* the item entering at the right edge: its tag is lit for a moment */
                if (live && x > hud_w - 90) acr_hud_rect(x - 3, y + 3, tw + 6, h - 6, 255, 255, 255, (uint8_t)(120.0f * (x - (hud_w - 90)) / 90.0f), 1);
            }
            if (live && x > label_w - 40 && x <= label_w) edge = 1.0f - (label_w - x) / 40.0f;
            x += w;
        }
    /* the label on the left, over the moving text */
    acr_hud_rect(0, y, label_w, h, 10, 30, 24, 255, 1);
    acr_hud_rect(label_w, y, 2, h, 0x2f, 0x6b, 0x54, 255, 1);
    if (edge > 0) acr_hud_rect(label_w, y, 2, h, 0xc8, 0xff, 0xd0, (uint8_t)(255.0f * edge), 1);
    if (glitch) {   /* static: two short streaks across the band */
        const float sx = label_w + 10 + (float)((now_ms / 50 * 97u) % 1000u) / 1000.0f * (hud_w - label_w - 140);
        acr_hud_rect(sx, y + 4 + (float)((now_ms / 50) % 3u) * 5, 120, 1, 0x7f, 0xe4, 0xb6, 170, 1);
        acr_hud_rect(hud_w - sx * 0.5f, y + 15, 60, 1, 0x7f, 0xe4, 0xb6, 120, 1);
    }
    if (live) {   /* a glint runs along the band's lower edge */
        const float gx = (float)(now_ms % 4200u) / 4200.0f * (hud_w + 80) - 80;
        acr_hud_rect(gx, y + h, 80, 1, 0x7f, 0xe4, 0xb6, 255, 1);
    }
    const int pulse = (now_ms / 600) % 2;
    acr_hud_rect(6, y + 7, 6, 6, pulse ? 0x3a : 0x1a, pulse ? 0xc8 : 0x60, pulse ? 0x6a : 0x34, 255, 1);
    acr_hud_text_size(16, y + 5, "RAVEN NEWS", size, 0x7f, 0xe4, 0xb6, 255);
}
