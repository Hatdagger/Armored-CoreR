/* Which Master of Arena disc 1 an import comes from: the US disc
 * (SLUS-01030, the one every address in this importer was read from) or
 * the Japanese disc (SLPS-01855, 2026-12-04).
 *
 * The Japanese disc holds the same models, stages and data tables, byte for
 * byte, but its program code differs, so the tables sit at other places:
 *   - every engine module (FDAT 206 menu, 207 missions, 208 link, 209 VS,
 *     210 arena) loads 0x20 higher (0x80050DF8, US 0x80050DD8);
 *   - a mission's own code (FDAT 5m) at 0x800A0DD8 (US 0x800A0DD0);
 *   - a stage's arena code (FDAT 5s+2) at 0x8009F008 (US 0x8009EFE8), its
 *     link code (5s) at 0x80098E50 (US 0x80098E40);
 *   - inside the modules, data moves by different amounts in different
 *     places: acr_moa_off() looks it up in a table made by
 *     moa_jp_shifts.py from both discs (acr_moa_jp_shifts.inc).
 * Its text (briefings, option descriptions, pilot profiles) is Shift-JIS;
 * acr_moa_text() turns it into UTF-8.
 *
 * Usage: anything that reads a fixed US place calls acr_moa_off(module,
 * US offset) or acr_moa_addr(module, US address). An address read from the
 * disc's own data is already the region's own: convert it with the
 * region's base (acr_moa_base), never through acr_moa_off. */
#ifndef ACR_MOA_REGION_H
#define ACR_MOA_REGION_H

#include <stddef.h>
#include <stdint.h>

enum { ACR_MOA_US = 0, ACR_MOA_JP = 1 };

typedef struct acr_moa_region_info {
    const char *name;          /* "USA" / "Japan" */
    const char *exe;           /* boot program on the disc: "SLUS_010.30" / "SLPS_018.55" */
    uint32_t engine_base;      /* FDAT 205-211 load address */
    uint32_t mission_base;     /* FDAT 5m (a mission's code) */
    uint32_t stage_code_base;  /* FDAT 5s+2 (a stage's arena code) */
    uint32_t link_base;        /* FDAT 5s (a link-only stage's code) */
    uint32_t box_add;          /* out-of-area handler: addiu s0, s0, <players' base> */
    uint32_t box_link_lw;      /* link handler: lw a0, <player 1 pointer>(v0) */
    uint32_t jal_object;       /* a mission's object creators: jal to the engine's object spawn */
    uint32_t jal_send;         /* a gimmick handler's jal that sends its event */
    uint32_t xa_table;         /* boot program: the XA files' table (voice lengths) */
} acr_moa_region_info;

/* The region the importer works on now (US until set). */
int acr_moa_region(void);
void acr_moa_set_region(int region);
const acr_moa_region_info *acr_moa_info(void);

/* The region an import folder holds: <out>/region.txt if written ("JP"),
 * else the boot program found in <out>/disc. Returns ACR_MOA_US when it
 * can't tell (every import before 2026-12-04 was the US disc). */
int acr_moa_region_of_import(const char *out_dir);
/* Records the region in <out>/region.txt. 1 written, 0 failed. */
int acr_moa_write_region(const char *out_dir, int region);

/* A US file offset inside FDAT `module` (206, 207 or 209) or the boot
 * program (module ACR_MOA_EXE, offsets counted from its 0x800-byte
 * header's end, i.e. address - 0x80011000), moved to the region's. */
#define ACR_MOA_EXE 1000u
uint32_t acr_moa_off(unsigned module, uint32_t us_off);
/* The same for an address in an engine module (US address, base
 * 0x80050DD8): the file offset in the region's module. */
uint32_t acr_moa_engine_off(unsigned module, uint32_t us_addr);

/* Disc text to UTF-8: plain ASCII stays as is; on the Japanese disc,
 * Shift-JIS (JIS X 0208) becomes UTF-8, a byte pair it doesn't know
 * becomes '?'. Stops at a 0 byte or after `len` bytes. `out` is always
 * terminated. Returns the bytes written. */
size_t acr_moa_text(const uint8_t *src, size_t len, char *out, size_t out_size);

/* Disc text as a TOML string body (2026-12-04, for both discs): stops at a
 * 0 byte, at `len`, or (when `stop_marks`) at the game's end marks '>' and
 * ^Z. Quotes and backslashes are dropped, control bytes become one space
 * (when `controls_as_space`, else they are dropped) and trailing spaces go.
 * On the Japanese disc a Shift-JIS character becomes UTF-8 (its second
 * byte may look like '\\' or '"': it is part of the character); on the US
 * disc a byte above 0x7E is treated as a control byte, as before. */
size_t acr_moa_clean_text(const uint8_t *src, size_t len, int stop_marks, int controls_as_space,
                          char *out, size_t out_size);

/* A letter of the Japanese disc's radio font (two-byte code F0+h, 0x80+l
 * is index h * 128 + l) as UTF-8, or NULL past its 395 letters. The
 * returned text is overwritten by the next call. */
const char *acr_moa_jp_letter(unsigned index);

#endif
