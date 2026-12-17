/* The Calder City story: chapters, mail and ending (acr_gen1_story.h,
 * docs/CAMPAIGN.md). Our own story; no characters from the series.
 *
 * Briefing pages follow our mission files' style: lines of at most 36
 * characters, at most 7 lines a page, "@1".."@0" for a highlight, so they
 * read on a 4:3 screen at 480p. Each chapter's own mission pages (the
 * objective and the enemy list) come after these, unchanged. */
#include "acr_gen1_story.h"

#include <stddef.h>

#define HOLLIS "Hollis, Raven's Nest (Calder desk)"

const acr_gen1_story_mail acr_gen1_story_prologue = {
    HOLLIS, "Welcome to Calder City",
    "Raven, your licence is live.\n\n"
    "Calder City sits between Chrome's plants on the dunes and Murakumo's labs under the bay, "
    "and both of them pay well for pilots who fly first and ask later.\n\n"
    "I'm Hollis, your desk at the Nest. I'll pass you work in order. Take it, fly it, and let the "
    "city learn your name.\n\n"
    "Your first job is waiting in MISSIONS > CALDER CITY STORY.",
};

const acr_gen1_story_chapter acr_gen1_story_chapters[] = {
    {   /* 1 */
        "FIRST LIGHT", "C3", NULL, HOLLIS,
        { "A simple one to start, Raven.\n\nChrome has a survey team out in the\nold meteor basin, and something\nkeeps shooting at it.",
          "Clear the sky over the basin and\nChrome will remember who did it.\nIn this city, being remembered is\nworth more than the pay.", NULL },
        { HOLLIS, "Chapter 1: a name on the board",
          "Chrome's survey team is back at work and Chrome has paid in full.\n\n"
          "Murakumo noticed too. Those were their gunships you brought down, and they've already called "
          "the desk. Don't take it personally. Nobody in Calder does." },
    },
    {   /* 2 */
        "BOTH SIDES", "C1", NULL, HOLLIS,
        { "Murakumo saw what you did for\nChrome. Now they're paying more\nfor you to hurt Chrome back.",
          "That's Calder: today's client is\ntomorrow's target. Chrome keeps a\nweapons store in the old caverns.\n@1Murakumo wants it shut.@0", NULL },
        { HOLLIS, "Chapter 2: nothing personal",
          "Chrome has lost a store and doesn't know whom to blame. Let's keep it that way.\n\n"
          "One odd thing from the cavern logs: half the store's racks were booked out to a salvage firm "
          "the week before you hit it. The firm has no office I can find." },
    },
    {   /* 3 */
        "THE CAUSEWAY", "C7", NULL, HOLLIS,
        { "Murakumo wants a foothold on\nChrome's island base, at the end of\nthe long causeway.",
          "Something doesn't add up. The\nisland's manifests list @1salvage\ncrates@0, not ammunition. Chrome\ndoesn't run a scrapyard.\n\nClear the causeway. I'll keep\ndigging.", NULL },
        { HOLLIS, "Chapter 3: empty crates",
          "Murakumo's boats landed. The salvage crates on the island were empty: someone moved them out "
          "before you got there.\n\n"
          "Same salvage firm on the paperwork. Same missing office. I'm starting to think somebody is "
          "picking both corps' pockets while they shoot at each other." },
    },
    {   /* 4 */
        "IRON GIANT", "C26", NULL, HOLLIS,
        { "Chrome's giant tank is rolling\nacross the dunes toward Murakumo's\nplant. Every news feed in Calder is\nwatching.",
          "Break its guns before it gets in\nrange. Fly well: the whole city\nwill see this one.", NULL },
        { "Calder City News", "Giant tank stopped in the dunes",
          "CALDER CITY NEWS: Chrome's land battleship lies dead in the desert tonight, its guns torn off "
          "by a single Raven. Murakumo has thanked 'a contractor'. Chrome has said nothing.\n\n"
          "Bars across the city are running the footage between arena bouts. The pilot's name is going "
          "round. It's yours." },
    },
    {   /* 5 */
        "SALVAGE RIGHTS", "C2", NULL, HOLLIS,
        { "Someone is already picking at the\ntank you broke: a squad of three\nRavens, @1M45@0, @1Seven Sisters@0 and\n@1Red Star F@0. TAURUA leads them.",
          "Their contract on file says Chrome\nhired them. Murakumo wants the\nwreck for itself.\n\nThey're good. Don't let them\nsurround you.", NULL },
        { HOLLIS, "Chapter 5: a dead account",
          "TAURUA's squad limped home. Good flying.\n\n"
          "Here's the odd part. Their contract was paid from a Chrome account that Chrome closed a year "
          "ago. Chrome swears it never hired them. Someone is using Chrome's name to send Ravens after "
          "that wreck.\n\nI'm looking into it. Keep your head down." },
    },
    {   /* 6 */
        "DEEP WATER", "C5", NULL, HOLLIS,
        { "Murakumo's marine lab on the sea\nfloor is under attack. The raiders\nfly @1Chrome colours@0.",
          "After what we found last time, I\nwouldn't bet on them being Chrome.\nHold the lab's gun. An AC comes in\nat the end: I want a good look at\nit.", NULL },
        { "Murakumo marine lab", "Chapter 6: thank you, and a warning",
          "The lab is safe and its gun is fixed. Thank you, Raven.\n\n"
          "Our engineers went over the AC you brought down. It had no Chrome registry. Its frame was "
          "patched with armour plate cut from the giant tank in the desert.\n\n"
          "Whoever is salvaging that wreck is building something." },
    },
    {   /* 7 */
        "AIR BASE", "C28", NULL, HOLLIS,
        { "Chrome's turn to ask. Murakumo\nunits have taken the hall at\nChrome's air base.",
          "Or units painted Murakumo. Both\ncorps are being hit by the same\nhand, and neither will believe it\nof the other.\n\nClear the hall, then look at\n@1what's missing from the bays@0.", NULL },
        { HOLLIS, "Chapter 7: ASHGATE",
          "The bays were stripped: generators, boosters, fire control units. Enough to build six ACs.\n\n"
          "And I finally have a name for our salvage firm with no office: ASHGATE. On paper it's three "
          "trucks and a licence. In the desert it's a raider band, and it's arming itself with both "
          "corps' parts." },
    },
    {   /* 8 */
        "OLD FRIENDS", "C34", NULL, HOLLIS,
        { "TAURUA's squad is back, in the\nmeteor basin this time, on another\npaper contract from Chrome's dead\naccount.",
          "They know you now and they'll work\ntogether: one presses in, two hang\nback. Bring them down and maybe\nthey'll talk.", NULL },
        { "TAURUA", "Chapter 8: now we're square",
          "You fly better than they told us.\n\n"
          "So you know: we never worked for Chrome. ASHGATE paid us, through Chrome's old account, to "
          "keep you busy and to bring them the tank's parts.\n\n"
          "They have a relay at Chrome's fort on the grey plain. That's where the fake contracts come "
          "from. We're leaving Calder. Good hunting, Raven." },
    },
    {   /* 9 */
        "THE GREY FORT", "C4", NULL, HOLLIS,
        { "TAURUA's tip checks out. The fort\non the grey plain has a radio relay\nthat sent every fake contract.",
          "Murakumo wants the fort anyway, so\nthey're paying. Silence its guns\nand Murakumo's team pulls the\nrelay's logs. Then we'll know\nwhere ASHGATE sleeps.", NULL },
        { HOLLIS, "Chapter 9: we know where they are",
          "The logs give us ASHGATE's camp: out in the desert, by the wreck of the giant tank. Six ACs, "
          "every one stolen or built from stolen parts.\n\n"
          "Chrome and Murakumo are both paying to end this, which may be a first. The Nest is sending "
          "three more Ravens to fly beside you: KESTREL, WREN and TERN.\n\nRest up. Next job is the last one." },
    },
    {   /* 10 */
        "ASHGATE", "C35", NULL, HOLLIS,
        { "This is it, Raven. ASHGATE's six\nACs are dug in by the tank wreck.",
          "@1KESTREL@0, @1WREN@0 and @1TERN@0 fly with\nyou. Both corps have put up the\npay, and the whole city is\nlistening on the radio.\n\nEnd it.", NULL },
        { HOLLIS, "Chapter 10: Calder City",
          "It's done. ASHGATE's machines are scrap in the sand, and the parts go back to whoever can "
          "prove they own them. That will keep the lawyers busy for a year.\n\n"
          "Thank you, Raven." },
    },
};
const int acr_gen1_story_count = (int)(sizeof acr_gen1_story_chapters / sizeof acr_gen1_story_chapters[0]);

const acr_gen1_story_mail acr_gen1_story_epilogue = {
    HOLLIS, "Story clear",
    "Chrome and Murakumo are back at each other's throats, as if nothing happened. That's Calder.\n\n"
    "But both of them know your name now, and so does every bar that shows the arena. The Nest "
    "has paid your bonus.\n\n"
    "Every chapter can be flown again from the story folder, and the job boards are still full. "
    "Keep flying, Raven.",
};

const char *const acr_gen1_story_ending[ACR_GEN1_STORY_ENDING_PAGES] = {
    "ASHGATE'S BAND IS BROKEN.\n\nTHE STOLEN MACHINES LIE IN THE SAND\nBESIDE THE GIANT TANK THEY WERE\nBUILT FROM.",
    "CHROME AND MURAKUMO GO ON FIGHTING,\nAS THEY ALWAYS HAVE.\n\nBUT NOW BOTH KNOW THE NAME OF THE\nRAVEN WHO STOPPED THEM BEING PLAYED.",
    "\"CALDER CITY HAS A NEW NAME ON ITS\nLIPS. KEEP FLYING, RAVEN. THERE'S\nALWAYS MORE WORK.\"\n\n- HOLLIS, RAVEN'S NEST",
    "CALDER CITY\n\nSTORY CLEAR",
    NULL,
};

int acr_gen1_story_current(const acr_gen1_story_progress *p) {
    return p->cleared < acr_gen1_story_count ? p->cleared : -1;
}

int acr_gen1_story_reached(const acr_gen1_story_progress *p) {
    return p->cleared < acr_gen1_story_count ? p->cleared + 1 : acr_gen1_story_count;
}

int acr_gen1_story_won(acr_gen1_story_progress *p, int c) {
    if (c < 0 || c != p->cleared || c >= acr_gen1_story_count) return 0;
    ++p->cleared;
    return p->cleared == acr_gen1_story_count ? 2 : 1;
}

int32_t acr_gen1_story_finish(acr_gen1_story_progress *p) {
    if (p->finished || p->cleared < acr_gen1_story_count) return 0;
    p->finished = 1;
    return ACR_GEN1_STORY_BONUS;
}

int acr_gen1_story_mail_count(const acr_gen1_story_progress *p) {
    const int ch = p->cleared < acr_gen1_story_count ? p->cleared : acr_gen1_story_count;
    return 1 + ch + (p->finished ? 1 : 0);
}

const acr_gen1_story_mail *acr_gen1_story_mail_at(const acr_gen1_story_progress *p, int i, uint32_t *bit) {
    const int n = acr_gen1_story_mail_count(p);
    if (bit) *bit = 0;
    if (i < 0 || i >= n) return NULL;
    if (p->finished) {
        if (i == 0) { if (bit) *bit = 1u << 31; return &acr_gen1_story_epilogue; }
        --i;
    }
    const int ch = n - 1 - (p->finished ? 1 : 0);   /* chapter mails, newest first */
    if (i < ch) {
        const int c = ch - 1 - i;
        if (bit) *bit = 1u << (1 + c);
        return &acr_gen1_story_chapters[c].mail;
    }
    if (bit) *bit = 1u;
    return &acr_gen1_story_prologue;
}

int acr_gen1_story_unread(const acr_gen1_story_progress *p) {
    int u = 0;
    const int n = acr_gen1_story_mail_count(p);
    for (int i = 0; i < n; ++i) {
        uint32_t b;
        if (acr_gen1_story_mail_at(p, i, &b) && !(p->read & b)) ++u;
    }
    return u;
}
