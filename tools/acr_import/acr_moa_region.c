#include "acr_moa_region.h"

#include <stdio.h>
#include <string.h>

typedef struct acr_moa_shift { uint32_t from, to; int32_t shift; } acr_moa_shift;
#include "acr_moa_jp_shifts.inc"
#include "acr_sjis_table.inc"

/* The Japanese disc's radio / COM letters (2026-12-04): a two-byte code
 * F0+h, 0x80+l is letter (h * 128 + l) of the font in RTIM 61's 4-bit
 * picture at VRAM (832, 256): 12 x 12 cells, 21 a row, letters 0-293 in
 * bit plane 0 from y = 72, 294-394 in bit plane 1 from y = 0 (hud/font.png
 * is plane 0). Read off the font by eye and checked: the kanji 135-391 run
 * in JIS order (their Shift-JIS codes rise), and every line of FDAT 205
 * block 4 reads as Japanese ("【ラナ・ニールセン】|予定ポイントはあの駅付近だ").
 * Each letter is 3 bytes of UTF-8. */
#define JP_LETTERS 395u
static const char k_jp_letters[] =
    /*   0 　、・？！々ー【】１２３４ＡＣあいうえおか */
    "\xE3\x80\x80\xE3\x80\x81\xE3\x83\xBB\xEF\xBC\x9F\xEF\xBC\x81\xE3\x80\x85\xE3\x83\xBC\xE3\x80\x90\xE3\x80\x91\xEF\xBC\x91\xEF\xBC\x92\xEF\xBC\x93\xEF\xBC\x94\xEF\xBC\xA1\xEF\xBC\xA3\xE3\x81\x82\xE3\x81\x84\xE3\x81\x86\xE3\x81\x88\xE3\x81\x8A\xE3\x81\x8B"
    /*  21 がきぎくぐけげこさしじすずせぜそぞただちっ */
    "\xE3\x81\x8C\xE3\x81\x8D\xE3\x81\x8E\xE3\x81\x8F\xE3\x81\x90\xE3\x81\x91\xE3\x81\x92\xE3\x81\x93\xE3\x81\x95\xE3\x81\x97\xE3\x81\x98\xE3\x81\x99\xE3\x81\x9A\xE3\x81\x9B\xE3\x81\x9C\xE3\x81\x9D\xE3\x81\x9E\xE3\x81\x9F\xE3\x81\xA0\xE3\x81\xA1\xE3\x81\xA3"
    /*  42 つてでとどなにのはびへべほぼまみめもゃやよ */
    "\xE3\x81\xA4\xE3\x81\xA6\xE3\x81\xA7\xE3\x81\xA8\xE3\x81\xA9\xE3\x81\xAA\xE3\x81\xAB\xE3\x81\xAE\xE3\x81\xAF\xE3\x81\xB3\xE3\x81\xB8\xE3\x81\xB9\xE3\x81\xBB\xE3\x81\xBC\xE3\x81\xBE\xE3\x81\xBF\xE3\x82\x81\xE3\x82\x82\xE3\x82\x83\xE3\x82\x84\xE3\x82\x88"
    /*  63 らりるれろわをんアィイウェエオカキギクグゲ */
    "\xE3\x82\x89\xE3\x82\x8A\xE3\x82\x8B\xE3\x82\x8C\xE3\x82\x8D\xE3\x82\x8F\xE3\x82\x92\xE3\x82\x93\xE3\x82\xA2\xE3\x82\xA3\xE3\x82\xA4\xE3\x82\xA6\xE3\x82\xA7\xE3\x82\xA8\xE3\x82\xAA\xE3\x82\xAB\xE3\x82\xAD\xE3\x82\xAE\xE3\x82\xAF\xE3\x82\xB0\xE3\x82\xB2"
    /*  84 コゴサシジスズセソタダチッツテデトドナニネ */
    "\xE3\x82\xB3\xE3\x82\xB4\xE3\x82\xB5\xE3\x82\xB7\xE3\x82\xB8\xE3\x82\xB9\xE3\x82\xBA\xE3\x82\xBB\xE3\x82\xBD\xE3\x82\xBF\xE3\x83\x80\xE3\x83\x81\xE3\x83\x83\xE3\x83\x84\xE3\x83\x86\xE3\x83\x87\xE3\x83\x88\xE3\x83\x89\xE3\x83\x8A\xE3\x83\x8B\xE3\x83\x8D"
    /* 105 ノハバパヒビピフブプベホボポマミムメモャュ */
    "\xE3\x83\x8E\xE3\x83\x8F\xE3\x83\x90\xE3\x83\x91\xE3\x83\x92\xE3\x83\x93\xE3\x83\x94\xE3\x83\x95\xE3\x83\x96\xE3\x83\x97\xE3\x83\x99\xE3\x83\x9B\xE3\x83\x9C\xE3\x83\x9D\xE3\x83\x9E\xE3\x83\x9F\xE3\x83\xA0\xE3\x83\xA1\xE3\x83\xA2\xE3\x83\xA3\xE3\x83\xA5"
    /* 126 ョラリルレロワンヴ悪以意移違域一員衛駅越援 */
    "\xE3\x83\xA7\xE3\x83\xA9\xE3\x83\xAA\xE3\x83\xAB\xE3\x83\xAC\xE3\x83\xAD\xE3\x83\xAF\xE3\x83\xB3\xE3\x83\xB4\xE6\x82\xAA\xE4\xBB\xA5\xE6\x84\x8F\xE7\xA7\xBB\xE9\x81\x95\xE5\x9F\x9F\xE4\xB8\x80\xE5\x93\xA1\xE8\xA1\x9B\xE9\xA7\x85\xE8\xB6\x8A\xE6\x8F\xB4"
    /* 147 応俺下何可解回壊海界開確完艦還間関顔願企器 */
    "\xE5\xBF\x9C\xE4\xBF\xBA\xE4\xB8\x8B\xE4\xBD\x95\xE5\x8F\xAF\xE8\xA7\xA3\xE5\x9B\x9E\xE5\xA3\x8A\xE6\xB5\xB7\xE7\x95\x8C\xE9\x96\x8B\xE7\xA2\xBA\xE5\xAE\x8C\xE8\x89\xA6\xE9\x82\x84\xE9\x96\x93\xE9\x96\xA2\xE9\xA1\x94\xE9\xA1\x98\xE4\xBC\x81\xE5\x99\xA8"
    /* 168 期棄機帰気貴起脚急救給供強業近空君撃決肩見 */
    "\xE6\x9C\x9F\xE6\xA3\x84\xE6\xA9\x9F\xE5\xB8\xB0\xE6\xB0\x97\xE8\xB2\xB4\xE8\xB5\xB7\xE8\x84\x9A\xE6\x80\xA5\xE6\x95\x91\xE7\xB5\xA6\xE4\xBE\x9B\xE5\xBC\xB7\xE6\xA5\xAD\xE8\xBF\x91\xE7\xA9\xBA\xE5\x90\x9B\xE6\x92\x83\xE6\xB1\xBA\xE8\x82\xA9\xE8\xA6\x8B"
    /* 189 現言故雇後御護向攻港絞航荒行高合今査再最細 */
    "\xE7\x8F\xBE\xE8\xA8\x80\xE6\x95\x85\xE9\x9B\x87\xE5\xBE\x8C\xE5\xBE\xA1\xE8\xAD\xB7\xE5\x90\x91\xE6\x94\xBB\xE6\xB8\xAF\xE7\xB5\x9E\xE8\x88\xAA\xE8\x8D\x92\xE8\xA1\x8C\xE9\xAB\x98\xE5\x90\x88\xE4\xBB\x8A\xE6\x9F\xBB\xE5\x86\x8D\xE6\x9C\x80\xE7\xB4\xB0"
    /* 210 際在作三産残仕使四始子思施止私至視事持時次 */
    "\xE9\x9A\x9B\xE5\x9C\xA8\xE4\xBD\x9C\xE4\xB8\x89\xE7\x94\xA3\xE6\xAE\x8B\xE4\xBB\x95\xE4\xBD\xBF\xE5\x9B\x9B\xE5\xA7\x8B\xE5\xAD\x90\xE6\x80\x9D\xE6\x96\xBD\xE6\xAD\xA2\xE7\xA7\x81\xE8\x87\xB3\xE8\xA6\x96\xE4\xBA\x8B\xE6\x8C\x81\xE6\x99\x82\xE6\xAC\xA1"
    /* 231 失実射邪取守手首収修終重出巡初所助序除勝少 */
    "\xE5\xA4\xB1\xE5\xAE\x9F\xE5\xB0\x84\xE9\x82\xAA\xE5\x8F\x96\xE5\xAE\x88\xE6\x89\x8B\xE9\xA6\x96\xE5\x8F\x8E\xE4\xBF\xAE\xE7\xB5\x82\xE9\x87\x8D\xE5\x87\xBA\xE5\xB7\xA1\xE5\x88\x9D\xE6\x89\x80\xE5\x8A\xA9\xE5\xBA\x8F\xE9\x99\xA4\xE5\x8B\x9D\xE5\xB0\x91"
    /* 252 消詳障上場常食信慎新人垂数世性正生切接設絶 */
    "\xE6\xB6\x88\xE8\xA9\xB3\xE9\x9A\x9C\xE4\xB8\x8A\xE5\xA0\xB4\xE5\xB8\xB8\xE9\xA3\x9F\xE4\xBF\xA1\xE6\x85\x8E\xE6\x96\xB0\xE4\xBA\xBA\xE5\x9E\x82\xE6\x95\xB0\xE4\xB8\x96\xE6\x80\xA7\xE6\xAD\xA3\xE7\x94\x9F\xE5\x88\x87\xE6\x8E\xA5\xE8\xA8\xAD\xE7\xB5\xB6"
    /* 273 先戦潜船前全狙組相装増足速属続存他多体対待 */
    "\xE5\x85\x88\xE6\x88\xA6\xE6\xBD\x9C\xE8\x88\xB9\xE5\x89\x8D\xE5\x85\xA8\xE7\x8B\x99\xE7\xB5\x84\xE7\x9B\xB8\xE8\xA3\x85\xE5\xA2\x97\xE8\xB6\xB3\xE9\x80\x9F\xE5\xB1\x9E\xE7\xB6\x9A\xE5\xAD\x98\xE4\xBB\x96\xE5\xA4\x9A\xE4\xBD\x93\xE5\xAF\xBE\xE5\xBE\x85"
    /* 294 退隊大第叩達脱誰弾断知置秩中注調長直追通低 */
    "\xE9\x80\x80\xE9\x9A\x8A\xE5\xA4\xA7\xE7\xAC\xAC\xE5\x8F\xA9\xE9\x81\x94\xE8\x84\xB1\xE8\xAA\xB0\xE5\xBC\xBE\xE6\x96\xAD\xE7\x9F\xA5\xE7\xBD\xAE\xE7\xA7\xA9\xE4\xB8\xAD\xE6\xB3\xA8\xE8\xAA\xBF\xE9\x95\xB7\xE7\x9B\xB4\xE8\xBF\xBD\xE9\x80\x9A\xE4\xBD\x8E"
    /* 315 停定敵的撤奴投到逃頭闘動同内二入認能破廃排 */
    "\xE5\x81\x9C\xE5\xAE\x9A\xE6\x95\xB5\xE7\x9A\x84\xE6\x92\xA4\xE5\xA5\xB4\xE6\x8A\x95\xE5\x88\xB0\xE9\x80\x83\xE9\xA0\xAD\xE9\x97\x98\xE5\x8B\x95\xE5\x90\x8C\xE5\x86\x85\xE4\xBA\x8C\xE5\x85\xA5\xE8\xAA\x8D\xE8\x83\xBD\xE7\xA0\xB4\xE5\xBB\x83\xE6\x8E\x92"
    /* 336 敗爆発反彼扉非飛備必標不付負武部分片保放方 */
    "\xE6\x95\x97\xE7\x88\x86\xE7\x99\xBA\xE5\x8F\x8D\xE5\xBD\xBC\xE6\x89\x89\xE9\x9D\x9E\xE9\xA3\x9B\xE5\x82\x99\xE5\xBF\x85\xE6\xA8\x99\xE4\xB8\x8D\xE4\xBB\x98\xE8\xB2\xA0\xE6\xAD\xA6\xE9\x83\xA8\xE5\x88\x86\xE7\x89\x87\xE4\xBF\x9D\xE6\x94\xBE\xE6\x96\xB9"
    /* 357 砲防本魔末味未無命明滅面目戻予様洋用要来絡 */
    "\xE7\xA0\xB2\xE9\x98\xB2\xE6\x9C\xAC\xE9\xAD\x94\xE6\x9C\xAB\xE5\x91\xB3\xE6\x9C\xAA\xE7\x84\xA1\xE5\x91\xBD\xE6\x98\x8E\xE6\xBB\x85\xE9\x9D\xA2\xE7\x9B\xAE\xE6\x88\xBB\xE4\xBA\x88\xE6\xA7\x98\xE6\xB4\x8B\xE7\x94\xA8\xE8\xA6\x81\xE6\x9D\xA5\xE7\xB5\xA1"
    /* 378 落乱理離立了両量領力類礼連話制探ぁ */
    "\xE8\x90\xBD\xE4\xB9\xB1\xE7\x90\x86\xE9\x9B\xA2\xE7\xAB\x8B\xE4\xBA\x86\xE4\xB8\xA1\xE9\x87\x8F\xE9\xA0\x98\xE5\x8A\x9B\xE9\xA1\x9E\xE7\xA4\xBC\xE9\x80\xA3\xE8\xA9\xB1\xE5\x88\xB6\xE6\x8E\xA2\xE3\x81\x81";

static const acr_moa_region_info k_regions[2] = {
    { "USA",   "SLUS_010.30", 0x80050DD8u, 0x800A0DD0u, 0x8009EFE8u, 0x80098E40u,
      0x26105198u /* addiu s0, s0, 0x5198 */, 0x8C44EAA4u /* lw a0, -0x155C(v0) */,
      0x0C01DF4Au /* jal 0x80077D28 */, 0x0C02424Du /* jal 0x80090934 */, 0x80036C74u },
    { "Japan", "SLPS_018.55", 0x80050DF8u, 0x800A0DD8u, 0x8009F008u, 0x80098E50u,
      0x261051B8u /* addiu s0, s0, 0x51B8 */, 0x8C44EAC4u /* lw a0, -0x153C(v0) */,
      0x0C01DF52u /* jal 0x80077D48 */, 0x0C02424Fu /* jal 0x8009093C */, 0x80036C98u },
};

static int g_region = ACR_MOA_US;

int acr_moa_region(void) { return g_region; }
void acr_moa_set_region(int region) { g_region = region == ACR_MOA_JP ? ACR_MOA_JP : ACR_MOA_US; }
const acr_moa_region_info *acr_moa_info(void) { return &k_regions[g_region]; }

static int exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

int acr_moa_region_of_import(const char *out_dir) {
    char path[1400];
    snprintf(path, sizeof path, "%s/region.txt", out_dir);
    FILE *f = fopen(path, "rb");
    if (f) {
        char line[16] = "";
        const size_t n = fread(line, 1, sizeof line - 1, f);
        fclose(f);
        line[n] = 0;
        return strncmp(line, "JP", 2) == 0 ? ACR_MOA_JP : ACR_MOA_US;
    }
    snprintf(path, sizeof path, "%s/disc/%s", out_dir, k_regions[ACR_MOA_JP].exe);
    return exists(path) ? ACR_MOA_JP : ACR_MOA_US;
}

int acr_moa_write_region(const char *out_dir, int region) {
    char path[1400];
    snprintf(path, sizeof path, "%s/region.txt", out_dir);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "%s\n# Master of Arena disc 1 this import came from (US = SLUS-01030, JP = SLPS-01855)\n",
            region == ACR_MOA_JP ? "JP" : "US");
    return fclose(f) == 0;
}

/* The shift for a US offset: the range holding it, else the last range
 * before it (the space between ranges is code that changed, or fill). */
static uint32_t shifted(const acr_moa_shift *t, size_t n, uint32_t us_off) {
    int32_t shift = 0;
    for (size_t i = 0; i < n && t[i].from <= us_off; ++i) shift = t[i].shift;
    return (uint32_t)((int64_t)us_off + shift);
}

#define SHIFTS(t) shifted(t, sizeof t / sizeof t[0], us_off)

uint32_t acr_moa_off(unsigned module, uint32_t us_off) {
    if (g_region != ACR_MOA_JP) return us_off;
    switch (module) {
    case 206: return SHIFTS(k_jp_fdat206);
    case 207: return SHIFTS(k_jp_fdat207);
    case 209: return SHIFTS(k_jp_fdat209);
    case ACR_MOA_EXE: return SHIFTS(k_jp_exe);
    default: return us_off;
    }
}

uint32_t acr_moa_engine_off(unsigned module, uint32_t us_addr) {
    return acr_moa_off(module, us_addr - k_regions[ACR_MOA_US].engine_base);
}

static size_t put_utf8(uint32_t c, char *out, size_t at, size_t size) {
    char b[3];
    size_t n;
    if (c < 0x80) { b[0] = (char)c; n = 1; }
    else if (c < 0x800) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 0x3F)); n = 2; }
    else { b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 0x3F)); b[2] = (char)(0x80 | (c & 0x3F)); n = 3; }
    if (at + n >= size) return at;
    memcpy(out + at, b, n);
    return at + n;
}

size_t acr_moa_text(const uint8_t *src, size_t len, char *out, size_t out_size) {
    size_t at = 0;
    if (!out_size) return 0;
    for (size_t i = 0; i < len && src[i]; ++i) {
        const unsigned c = src[i];
        uint32_t u = '?';
        if (c < 0x80) u = c;
        else if (c >= 0xA1 && c <= 0xDF) u = 0xFF61u + (c - 0xA1u);   /* half-width katakana */
        else if (((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) && i + 1 < len) {
            const unsigned t = src[i + 1];
            if (t >= 0x40 && t <= 0xFC) {
                const unsigned row = c <= 0x9F ? c - 0x81 : c - 0xE0 + 31;
                const uint16_t v = k_sjis[row][t - 0x40];
                u = v ? v : '?';
                ++i;
            }
        }
        at = put_utf8(u, out, at, out_size);
    }
    out[at] = 0;
    return at;
}

size_t acr_moa_clean_text(const uint8_t *src, size_t len, int stop_marks, int controls_as_space,
                          char *out, size_t out_size) {
    size_t o = 0;
    if (!out_size) return 0;
    const int jp = g_region == ACR_MOA_JP;
    for (size_t i = 0; i < len && src[i]; ++i) {
        const unsigned c = src[i];
        if (stop_marks && (c == '>' || c == 0x1A)) break;
        const int lead = jp && ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) && i + 1 < len &&
                         src[i + 1] >= 0x40 && src[i + 1] <= 0xFC;
        if (lead || (jp && c >= 0xA1 && c <= 0xDF)) {
            char u[8];
            const size_t n = acr_moa_text(src + i, lead ? 2u : 1u, u, sizeof u);
            if (o + n + 1 >= out_size) break;
            memcpy(out + o, u, n);
            o += n;
            if (lead) ++i;
        } else if (c < 0x20 || c >= 0x7F) {
            /* (Japanese has no spaces between words: a break after Japanese text joins up.) */
            if (controls_as_space && o && out[o - 1] != ' ' && !(jp && (uint8_t)out[o - 1] >= 0x80) &&
                o + 1 < out_size)
                out[o++] = ' ';
        } else if (c != '"' && c != '\\' && !(c == ' ' && controls_as_space && o && out[o - 1] == ' ')) {
            if (o + 1 >= out_size) break;
            out[o++] = (char)c;
        }
    }
    while (o && out[o - 1] == ' ') --o;
    out[o] = 0;
    return o;
}

const char *acr_moa_jp_letter(unsigned index) {
    static char one[4];
    if (index >= JP_LETTERS) return NULL;
    memcpy(one, k_jp_letters + 3 * index, 3);
    one[3] = 0;
    return one;
}
