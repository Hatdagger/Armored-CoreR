/* The Japanese Master of Arena disc's lookups (2026-12-04): table moves,
 * Shift-JIS text and the radio letters. Values checked against both discs. */
#include "acr_moa_region.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main(void) {
    acr_moa_set_region(ACR_MOA_US);
    CHECK(acr_moa_off(206, 0x7D8B8u) == 0x7D8B8u);                 /* US: unchanged */
    CHECK(acr_moa_info()->engine_base == 0x80050DD8u);
    acr_moa_set_region(ACR_MOA_JP);
    CHECK(acr_moa_info()->engine_base == 0x80050DF8u);
    CHECK(acr_moa_off(206, 0x7D8B8u) == 0x7C628u);                 /* head table, 0x1290 lower */
    CHECK(acr_moa_off(206, 0x800D4A64u - 0x80050DD8u) == 0x829FCu); /* body sets (models matched the US import) */
    CHECK(acr_moa_engine_off(209, 0x80091198u) == 0x403E4u);       /* shot table A */
    CHECK(acr_moa_engine_off(207, 0x800968B8u) == 0x45AC8u);       /* cannon table */
    CHECK(acr_moa_off(ACR_MOA_EXE, 0x80036C74u - 0x80011000u + 0x800u) ==
          0x80036C98u - 0x80011000u + 0x800u);                     /* XA table */
    char out[64];
    static const uint8_t ana[] = { 0x83, 0x41, 0x83, 0x8A, 0x81, 0x5B, 0x83, 0x69, '>', 0 };   /* アリーナ> */
    acr_moa_clean_text(ana, sizeof ana, 1, 0, out, sizeof out);
    CHECK(!strcmp(out, "\xE3\x82\xA2\xE3\x83\xAA\xE3\x83\xBC\xE3\x83\x8A"));
    static const uint8_t so[] = { 0x83, 0x5C, 0 };                  /* ソ: second byte is '\\' */
    acr_moa_clean_text(so, sizeof so, 1, 0, out, sizeof out);
    CHECK(!strcmp(out, "\xE3\x82\xBD"));
    CHECK(!strcmp(acr_moa_jp_letter(7), "\xE3\x80\x90"));          /* 【 */
    CHECK(!strcmp(acr_moa_jp_letter(127), "\xE3\x83\xA9"));        /* ラ */
    CHECK(acr_moa_jp_letter(395) == NULL);
    acr_moa_set_region(ACR_MOA_US);
    static const uint8_t us[] = { 'H', 'i', 0x0A, '"', 'x', 0 };
    acr_moa_clean_text(us, sizeof us, 1, 1, out, sizeof out);
    CHECK(!strcmp(out, "Hi x"));
    printf(fails ? "moa_region: %d failed\n" : "moa_region: ok\n", fails);
    return fails != 0;
}
