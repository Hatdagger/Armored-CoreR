# Gen 2 release gate (2026-11-29)

Gen 2 (Armored Core 2) test content is hidden from release builds until the
owner decides to show it. CMake option `ACR_GEN2`, **default OFF**.

With it OFF:
- AC TEST's opponent is always Gen 1: `GEN2_ON()` is 0 (main.c), so `--gen2`,
  F10 / BACK+L3, F11, F12 and the Gen 2 readouts/help lines do nothing.
- SETTINGS has no TEST OPPONENT entry (with Gen 2 ON it's its own page, the
  old AI PILOTS slot, 2026-12-03); a saved
  `gen2_test_opponent` is read as 0 (settings.c).
- Imported Gen 2 parts in `parts/<category>/gen2/` (the AC2 rifle from
  acr-import) are skipped by the part search, catalog/shop, Rogue info and
  roster walks (demo_data.c, `gen2_hidden`).

Nothing is deleted: the Gen 2 code, tests and the importer are unchanged.
Gen 2 testing: configure with `-DACR_GEN2=ON`.

Revert: remove the `ACR_GEN2` option in CMakeLists.txt and the `ACR_GEN2`
checks in main.c, settings.c and demo_data.c (or just default the option ON).
