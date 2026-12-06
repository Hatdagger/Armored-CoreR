/* A stage's preview picture for the stage pickers (ARENA's challenge window,
 * MULTIPLAYER > VERSUS): the imported stage itself, drawn live in a box on
 * the HUD from a high camera inside it that circles the middle slowly.
 * Nothing is shipped: it is the disc's stage from the import, as the fight
 * draws it (owner, 2026-12-02: "add the preview images to map selections
 * for vs and arena"). docs/CHANGELOG.md has the way back. */
#ifndef STAGE_PREVIEW_H
#define STAGE_PREVIEW_H

/* The import folder the stages are read from (kept as given, not copied). */
void stage_preview_set_dir(const char *import_dir);
/* The window's size in pixels for the HUD now in use (480 HUD units high). */
void stage_preview_set_screen(int pixel_w, int pixel_h);
/* Draws stage `id` into the HUD box (x, y, w, h), with a frame. Stage 0 (the
 * open test floor) gets a drawn grid; a stage the import lacks, a note. The
 * stage is loaded the first time it is shown and kept for later. Leaves the
 * HUD set up for the text drawn after it. */
void stage_preview_draw(int id, float x, float y, float w, float h);

#endif
