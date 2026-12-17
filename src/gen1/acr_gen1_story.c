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
    /* ---- Arc 2: The Winter Line (2026-12-17). The corps' war moves to the
     * freight line north of the city (our own maps 177-180) and both hire
     * named aces (the boss ACs). ---- */
    {   /* 11 */
        "THE WINTER LINE", "C55", NULL, HOLLIS,
        { "The quiet's over, Raven. Chrome\ntook the Rail Depot last night,\nand the depot feeds every plant\nnorth of Calder.",
          "Murakumo wants the yard back\nbefore the morning freight.\n\nOne more thing. The Nest counted\nsix wrecks at ASHGATE's camp.\n@1One was an empty shell@0: no core,\nno pilot.", NULL },
        { HOLLIS, "Chapter 11: fresh paint",
          "The yard is Murakumo's again and the freight is moving.\n\n"
          "In one of the sheds their crew found crates with a stencil I know: three trucks and a "
          "licence. ASHGATE's mark, in fresh paint.\n\n"
          "The band is scrap. I watched the footage. But its licence names a founder, ASHEN, and his "
          "was the empty shell." },
    },
    {   /* 12 */
        "LAST TRAIN OUT", "C56", NULL, HOLLIS,
        { "Chrome's turn to pay. Its last\nfreight trucks are stuck at the\ndepot you just took from it, and\nMurakumo is closing in.",
          "Hold the yard until the train\ncomes.\n\nAnd Raven: Chrome is paying a lot\nto save @1three trucks of scrap@0.\nI'd like to know why.", NULL },
        { HOLLIS, "Chapter 12: LAZARUS",
          "Chrome paid, and told me the cargo was none of my business. So I asked the train crew.\n\n"
          "Armour plate, cut to size, the same alloy as the giant tank you broke. Consigned to a Chrome "
          "project called LAZARUS.\n\n"
          "Chrome isn't just buying ASHGATE's leftovers. It's building something with them." },
    },
    {   /* 13 */
        "COASTAL GUNS", "C57", NULL, HOLLIS,
        { "Murakumo has dug heavy MTs into\nthe Battery Isles as coastal\nguns. Nothing sails north past\nthem, and Chrome's convoy is due.",
          "Seven guns, seven islands. Break\nthem and the sea lane opens.\n\nI'm still chasing @1LAZARUS@0. Chrome\nwon't say the word out loud.", NULL },
        { HOLLIS, "Chapter 13: a war of names",
          "The sea lane is open. Murakumo's answer came within the hour: it has hired a sniper called "
          "GLINT to shut the desert road instead.\n\n"
          "Chrome has aces on its payroll too: SOLSTICE on the cannon plateau, MARSHAL in the "
          "underground city. This winter is turning into a war of names, and yours is in both corps' "
          "books." },
    },
    {   /* 14 */
        "LONG SHOT", "C63", NULL, HOLLIS,
        { "GLINT has shut the desert road:\nthree convoys lost to one rifle.\nThe Nest itself is paying. No\nroad, no work for any of us.",
          "Its AC is @1Peregrine@0. It will see\nyou long before you see it.\n\nIf GLINT walks away from this,\nask who sold it that rifle.", NULL },
        { "GLINT", "Chapter 14: about the rifle",
          "Good shooting. Better than mine, on the day.\n\n"
          "You asked about the rifle. I didn't get it from Murakumo. A broker sells to aces on both "
          "sides: the best parts in Calder, no serial numbers, cash only. He calls himself ASHEN.\n\n"
          "I never saw his face. I only know he delivers out of the Battery Isles." },
    },
    {   /* 15 */
        "ISLE HUNTERS", "C58", NULL, HOLLIS,
        { "GLINT's tip was good. A Chrome AC\nsquad is camped on the Battery\nIsles, and it isn't there for the\nview.",
          "Murakumo is paying to clear it\nout. I think it's guarding\n@1ASHEN's drop point@0.\n\nThree ACs, one of them a sniper.\nOne friendly AC goes in with you.", NULL },
        { HOLLIS, "Chapter 15: the drop point",
          "Under the north island: a dry store, emptied in a hurry. They left the paperwork.\n\n"
          "ASHEN founded ASHGATE. The desert was the third time he has been reported destroyed, and the "
          "third time the wreck was empty. He was already selling the band's stock to the highest "
          "bidder, and that was Chrome.\n\n"
          "Chrome didn't arrest the thief. It hired him. LAZARUS is his machine, and Chrome's aces "
          "stand in front of it. SOLSTICE is the first." },
    },
    {   /* 16 */
        "HAILSTORM", "C52", NULL, HOLLIS,
        { "SOLSTICE has dug in on the cannon\nplateau and is shelling\nMurakumo's supply road. Her AC is\n@1Hailstone@0.",
          "She's the first of the aces\nChrome has put between us and\nASHEN. She fights at range, with\ntwo spotters.\n\nGet in under the hail.", NULL },
        { "SOLSTICE", "Chapter 16: from one Raven",
          "You got in under it. Nobody has before.\n\n"
          "I fly for whoever pays, same as you, so take this as from one Raven to another. The man who "
          "armed us doesn't work for Chrome. Chrome only thinks he does.\n\n"
          "Every part he sells an ace has a tracker of his own in it. He knows where all of us are, "
          "all winter. Ask yourself what a salvage man does with a map like that." },
    },
    {   /* 17 */
        "TWIN COMMAND", "C59", NULL, HOLLIS,
        { "Chrome wants Murakumo's two\ncommand posts gone before the\nsnow closes the passes. Plain\nwork, good pay.",
          "But look at the pattern. Each\ntime a line breaks this winter,\n@1someone strips the wrecks@0 before\nthe corps' own crews arrive.\n\nFly it. I'll be watching the\nfield afterwards.", NULL },
        { HOLLIS, "Chapter 17: farming the war",
          "The posts are down, and I watched. Unmarked trucks were on the field twenty minutes after you "
          "left, and gone before Chrome's recovery crew arrived.\n\n"
          "That's what the trackers are for. ASHEN arms both sides' aces, follows them to every fight, "
          "and salvages what's left. ASHGATE never died, Raven. It stopped robbing warehouses and "
          "started farming the war.\n\n"
          "Both corps meet at the Frost Crossing next. He'll be watching that one." },
    },
    {   /* 18 */
        "FROST LINE", "C61", NULL, HOLLIS,
        { "The big one. Chrome's AC squad\nholds the Frost Crossing, with\ntwo more ACs on the hills.\nMurakumo sends three: you and two\nof theirs.",
          "That's five ACs flying ASHEN's\nparts in one place. When they\nfall, the Nest will be on the\nwrecks @1before his trucks are@0.\n\nWin it, and we have his trackers.", NULL },
        { HOLLIS, "Chapter 18: under the city",
          "We got there first. Five trackers, all reporting to one receiver: under Calder, in the old "
          "underground quarter, inside Chrome's own garrison.\n\n"
          "Chrome's commander down there, MARSHAL, has been told he's guarding a research project. He's "
          "guarding ASHEN's workshop.\n\n"
          "Murakumo will pay to open that door. So will the Nest." },
    },
    {   /* 19 */
        "THE WARDEN", "C65", NULL, HOLLIS,
        { "MARSHAL holds the underground\ncity for Chrome in his AC,\n@1Castellan@0, with reserves on every\nstreet.",
          "He's a soldier, not a thief. He\ndoesn't know what's behind the\ndoor he guards, and he won't\nstep aside for us.\n\nPress him. The longer he stands,\nthe more help he calls.", NULL },
        { "MARSHAL", "Chapter 19: the door is open",
          "I have seen what was behind my own lines: parts from my dead pilots' machines, sorted on "
          "shelves.\n\n"
          "Chrome command isn't answering me, so I'm answering you. The sealed hall, at the end of the "
          "east tunnel. He's in there with the machine. Its name is Lazarus.\n\n"
          "It has been reported destroyed three times. Don't leave room for a fourth report." },
    },
    {   /* 20 */
        "REVENANT", "C66", NULL, HOLLIS,
        { "The sealed hall. ASHEN is inside\nwith @1Lazarus@0, built from the\ngiant tank's armour and the best\nof everything he stole.",
          "Chrome has disowned him. Murakumo\nwants him gone. The Nest is\npaying, because a man who farms\nRavens for parts is our problem.\n\nHe's been buried three times.\n@1Make it four.@0", NULL },
        { HOLLIS, "Chapter 20: winter's end",
          "It's over. Lazarus is in pieces, and this time there's a pilot in the wreck.\n\n"
          "The Nest has the workshop and the tracker map. The parts go back to the pilots they were "
          "taken from, or to their families, where we can find them.\n\n"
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

/* Arc 2's first mail (arrives with arc 1's ending), its epilogue and ending. */
const acr_gen1_story_mail acr_gen1_story_winter_opener = {
    HOLLIS, "Winter work",
    "Raven, the quiet didn't last.\n\n"
    "With ASHGATE gone the corps are back to their own war, and this winter it's all about the "
    "freight line north of the city: the Rail Depot, the Battery Isles, the Frost Crossing. Whoever "
    "holds the line feeds their plants until spring.\n\n"
    "Both are hiring aces by name, and both are asking for you.\n\n"
    "New chapters are waiting in MISSIONS > CALDER CITY STORY.",
};

const acr_gen1_story_mail acr_gen1_story_winter_epilogue = {
    HOLLIS, "The Winter Line: story clear",
    "Spring. The freight is running and the corps are hiring again, as if nothing happened. That's "
    "still Calder.\n\n"
    "GLINT and SOLSTICE have both asked the desk how you're doing. I told them to look for you in "
    "the arena. The Nest has paid your bonus.\n\n"
    "Every chapter can be flown again from the story folder. Keep flying, Raven.",
};

const char *const acr_gen1_story_winter_ending[ACR_GEN1_STORY_ENDING_PAGES] = {
    "LAZARUS DOES NOT RISE AGAIN.\n\nTHE WORKSHOP UNDER THE CITY IS\nEMPTY, AND THE LAST OF ASHGATE\nIS GONE WITH IT.",
    "THE SNOW MELTS ON THE FREIGHT LINE.\n\nCHROME AND MURAKUMO COUNT THEIR\nLOSSES AND BLAME EACH OTHER,\nAS THEY ALWAYS HAVE.",
    "\"THE ACES ARE GOING HOME, RAVEN.\nMOST OF THEM OWE YOU A DRINK.\nONE OR TWO OWE YOU MORE.\"\n\n- HOLLIS, RAVEN'S NEST",
    "THE WINTER LINE\n\nSTORY CLEAR",
    NULL,
};

const char *const acr_gen1_story_ending[ACR_GEN1_STORY_ENDING_PAGES] = {
    "ASHGATE'S BAND IS BROKEN.\n\nTHE STOLEN MACHINES LIE IN THE SAND\nBESIDE THE GIANT TANK THEY WERE\nBUILT FROM.",
    "CHROME AND MURAKUMO GO ON FIGHTING,\nAS THEY ALWAYS HAVE.\n\nBUT NOW BOTH KNOW THE NAME OF THE\nRAVEN WHO STOPPED THEM BEING PLAYED.",
    "\"CALDER CITY HAS A NEW NAME ON ITS\nLIPS. KEEP FLYING, RAVEN. THERE'S\nALWAYS MORE WORK.\"\n\n- HOLLIS, RAVEN'S NEST",
    "CALDER CITY\n\nSTORY CLEAR",
    NULL,
};

/* The arcs, in order. Chapters only ever get added at the end, so a save's
 * count of chapters cleared keeps its meaning. */
const acr_gen1_story_arc acr_gen1_story_arcs[ACR_GEN1_STORY_ARCS] = {
    { "CALDER CITY", 0, 10, NULL, &acr_gen1_story_epilogue, acr_gen1_story_ending, ACR_GEN1_STORY_BONUS, 1u << 31, 0 },
    { "THE WINTER LINE", 10, 10, &acr_gen1_story_winter_opener, &acr_gen1_story_winter_epilogue,
      acr_gen1_story_winter_ending, ACR_GEN1_STORY_BONUS_2, 1u << 30, 1u << 29 },
};

int acr_gen1_story_arc_of(int c) {
    for (int a = ACR_GEN1_STORY_ARCS - 1; a > 0; --a)
        if (c >= acr_gen1_story_arcs[a].first) return a;
    return 0;
}

int acr_gen1_story_current(const acr_gen1_story_progress *p) {
    return p->cleared < acr_gen1_story_count ? p->cleared : -1;
}

int acr_gen1_story_reached(const acr_gen1_story_progress *p) {
    return p->cleared < acr_gen1_story_count ? p->cleared + 1 : acr_gen1_story_count;
}

int acr_gen1_story_won(acr_gen1_story_progress *p, int c) {
    if (c < 0 || c != p->cleared || c >= acr_gen1_story_count) return 0;
    ++p->cleared;
    const acr_gen1_story_arc *k = &acr_gen1_story_arcs[acr_gen1_story_arc_of(c)];
    return p->cleared == k->first + k->count ? 2 : 1;
}

int acr_gen1_story_ending_due(const acr_gen1_story_progress *p) {
    if (p->finished >= ACR_GEN1_STORY_ARCS) return -1;
    const acr_gen1_story_arc *k = &acr_gen1_story_arcs[p->finished];
    return p->cleared >= k->first + k->count ? p->finished : -1;
}

int32_t acr_gen1_story_finish(acr_gen1_story_progress *p) {
    const int a = acr_gen1_story_ending_due(p);
    if (a < 0) return 0;
    ++p->finished;
    return acr_gen1_story_arcs[a].bonus;
}

/* The inbox in the order it arrived: the prologue, then for each arc its
 * opener (arc 2 on: with the ending before it), its cleared chapters' mail,
 * and its epilogue once its ending was seen. */
#define STORY_MAIL_MAX (1 + 32 + 2 * ACR_GEN1_STORY_ARCS)
static int story_inbox(const acr_gen1_story_progress *p, const acr_gen1_story_mail **m, uint32_t *bit) {
    int n = 0;
    m[n] = &acr_gen1_story_prologue; bit[n++] = 1u;
    for (int a = 0; a < ACR_GEN1_STORY_ARCS; ++a) {
        const acr_gen1_story_arc *k = &acr_gen1_story_arcs[a];
        if (k->opener && p->finished >= a) { m[n] = k->opener; bit[n++] = k->opener_bit; }
        for (int c = k->first; c < k->first + k->count && c < p->cleared && c < acr_gen1_story_count; ++c) {
            m[n] = &acr_gen1_story_chapters[c].mail; bit[n++] = 1u << (1 + c);
        }
        if (p->finished > a) { m[n] = k->epilogue; bit[n++] = k->epilogue_bit; }
    }
    return n;
}

int acr_gen1_story_mail_count(const acr_gen1_story_progress *p) {
    const acr_gen1_story_mail *m[STORY_MAIL_MAX];
    uint32_t bit[STORY_MAIL_MAX];
    return story_inbox(p, m, bit);
}

const acr_gen1_story_mail *acr_gen1_story_mail_at(const acr_gen1_story_progress *p, int i, uint32_t *bit) {
    const acr_gen1_story_mail *m[STORY_MAIL_MAX];
    uint32_t b[STORY_MAIL_MAX];
    const int n = story_inbox(p, m, b);
    if (bit) *bit = 0;
    if (i < 0 || i >= n) return NULL;
    if (bit) *bit = b[n - 1 - i];   /* newest first */
    return m[n - 1 - i];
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
