# Armored Core 2 import: size, speed and the tests (Gen 2 project)

What `acr-import` writes for an Armored Core 2 disc (`tools/acr_import/acr_models_ac2.c`,
`acr_stages_ac2.c`, `acr_arena_ac2.c`), and how it is checked. All of it is Gen 2 content: the game only reads it
in builds with `ACR_GEN2` (docs/GEN2-GATE.md).

## Size (2026-12-17)

Measured on the split disc files (USA disc), `<import>/gen2/ac2/`:

| | before | after |
|---|---|---|
| all of `gen2/ac2` (plus `parts/` and `models/` hand weapons) | 358 MB, 3,464 files | 127 MB, 1,731 files |
| `src/` (the garage's disc copies) | 110 MB | 18 MB |
| `arena/` (57 Ravens) | 144 MB | 50 MB |
| `acs/` + `test-ac/` | 17 MB | 6 MB |
| `parts/` (each part on its own) | 44 MB | 14 MB |
| `stages/` | 40 MB | 37 MB |

What changed, with the models, textures and animations the game reads unchanged (every `ac.glb` compared node by
node, mesh by mesh, pixel by pixel and key by key against the old import; every other file byte for byte):

- **Compressed PNGs.** `acr_deflate.c` is a small zlib compressor (LZ77 with hash chains, a dynamic Huffman block
  per 64K symbols). AC2 textures, stage textures, emblems and the Gen 2 hand weapons' textures are written with it
  (`acr_write_png8_packed`); Gen 1 imports still use the old stored PNG writer. The game's reader is
  `acr_png_decode` / `acr_inflate_zlib` (src/model/acr_png.c), which always had a full inflate.
- **Compressed garage sources.** `gen2/ac2/src/<group>/NNNNN.z` = u32 size (little endian), then a zlib stream of
  the disc file. `src_read` inflates it; an older import's plain `NNNNN.bin` still reads, and a re-import removes it.
  The Another Age import, which scans the AC2 import's B and F copies as byte streams (`aa_stream_split`), reads
  `.z` copies too (inflated one file at a time); checked to give the same AA parts as from plain copies.
- **No unused files.** Assembled ACs (test AC, the AI opponents, arena Ravens, the garage's AC) were written as
  `ac.obj` + `ac.mtl` + loose PNGs as well as `ac.glb`; the game reads only `ac.glb` (gen2_ac.c), whose textures are
  inside. Now only `ac.glb` is kept (the PNGs are written, read into it and removed). `parts/<kind>/` keeps
  `NNNN.glb` only. Left-over files from an older import in those folders are removed.
- **Shared animation arrays.** A clip's channels often have identical key times or values (about 3,000 arrays an
  AC, 850 unlike). `g_acc_anim` writes each array once and points every channel that has it at the same accessor.
- Not changed: `stages/*/visual.obj` (the stage loader reads OBJ, the same as Gen 1's stages).

## Speed

- The import used to read about 1 GB from the disc for 215 MB of files (file 10 and the motion sets again for every
  AC). `src_read` now keeps the files read lately (up to 64 MB, least lately used out first): about 470 MB read.
- It writes 230 MB less, in half as many files. On a PC from the split files it takes about 3 s CPU (2 s before:
  compressing costs about 1 s); on a phone the disc reading and file writing are the slow part.

## Tests

- `gen2_deflate` (CI): the compressor against the game's inflate and PNG reader.
- `gen2_import_disc`: the whole import on real disc files, which this public repo never holds. Skipped (exit 77)
  without them, so in CI. With them it checks: 193 part models; 64 assembled ACs (test AC, 6 AI opponents, 57 arena
  Ravens), each `ac.glb` loading through cgltf as gen2_ac.c loads it, with animations and decodable textures; each
  Raven's `raven.toml`, `ai.toml`, `ac2-ai.toml`, `ac2-ai.bin` and a 128x128 `emblem.png`; the 8 arena stages
  (150-157) with their OBJs and textures; 202 shop entries, and a garage AC built with each of them from
  `gen2/ac2/src` that loads and animates; the same garage AC built from the compressed copies and from the disc
  files is byte for byte the same; the 25 Gen 2 hand weapons.

Running it (cloud threads have the split files in the project's knowledge folder):

```
mkdir split && cd split
unzip "AC2 1D.zip" && unzip "AC2 3.zip" && unzip "AC2 F.zip"
mkdir -p D && cd D && unzip "../AC2 2A.zip" && unzip "../AC2 2Ba.zip" && unzip "../AC2 2Bb.zip" && cd ../..
ACR_AC2_SPLIT=$PWD/split ctest --test-dir build -R gen2_import_disc --output-on-failure
```

The counts in it (193, 64, 57, 202, 25) are the USA disc's; a change that adds or drops one should change the test
with it.
