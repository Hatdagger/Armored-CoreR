/* The ACR Ranker (owner, 2026-12-03; docs/RANKINGS.md): the owner's app that
 * ranks the Community Arena's builds. Opened as `armored-corer --ranker` (the
 * acr-ranker launcher does that). One window, no command line:
 *
 *  1. The first time, it asks for the relay's admin key (copied, then pasted
 *     with A / Enter) and checks it with the relay; it is kept in the
 *     ranker's own folder (ranker/key.txt beside the saves).
 *  2. It fetches the Community Arena list from the relay.
 *  3. It fights every pair of builds without a result yet (results kept in
 *     ranker/results.txt, so closing it mid-run loses nothing), one hidden
 *     copy of the game a CPU core (--rank-pairs, with their own save folder).
 *  4. It works out the standings and uploads the ranks to the relay, which
 *     puts them at the top of the list the game fetches.
 *
 * Runs its own loop and returns the program's exit code. */
#ifndef RANKER_H
#define RANKER_H

#include <SDL3/SDL.h>

int ranker_run(SDL_Window *window, const char *import_dir, const char *exe);

#endif
