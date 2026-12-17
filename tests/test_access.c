/* ACCESSIBILITY (docs/ACCESSIBILITY.md): the COLOR VISION palettes
 * (src/render/acr_vision.h) and AIM ASSIST (src/platform/sdl3/aim_assist.h).
 * Palettes: STANDARD changes nothing, greys and the menus' cream stay, the
 * HUD's green moves away from red for red-green, yellow moves away from
 * blue for blue-yellow. Aim assist: off pulls nothing, a centred target
 * pulls nothing, a target off to the right turns right (up tilts up) no
 * stronger than a part push, the player's own steering always wins, and a
 * target far round the side pulls nothing. */
#include <stdio.h>
#include <stdlib.h>

#include "../src/render/acr_vision.h"
#include "../src/platform/sdl3/aim_assist.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static void map(int mode, int r, int g, int b, uint8_t out[3]) {
    out[0] = (uint8_t)r; out[1] = (uint8_t)g; out[2] = (uint8_t)b;
    acr_vision_map(mode, &out[0], &out[1], &out[2]);
}

int main(void) {
    uint8_t c[3];
    /* STANDARD: as drawn */
    map(ACR_VISION_STANDARD, 58, 214, 58, c); EXPECT(c[0] == 58 && c[1] == 214 && c[2] == 58);
    for (int m = 0; m < ACR_VISION_COUNT; ++m) {
        map(m, 0xe4, 0xe0, 0xd4, c); EXPECT(c[0] == 0xe4 && c[1] == 0xe0 && c[2] == 0xd4);   /* cream text */
        map(m, 128, 128, 128, c); EXPECT(c[0] == 128 && c[1] == 128 && c[2] == 128);         /* grey */
        map(m, 0, 0, 0, c); EXPECT(c[0] == 0 && c[1] == 0 && c[2] == 0);                     /* shadow black */
    }
    /* RED-GREEN: the HUD green turns sky blue (blue strongest), lock red stays red-dominant */
    map(ACR_VISION_RED_GREEN, 58, 214, 58, c); EXPECT(c[2] > c[1] && c[2] > c[0] && c[2] > 200);
    map(ACR_VISION_RED_GREEN, 255, 60, 50, c); EXPECT(c[0] > 200 && c[0] > c[1] && c[0] > c[2]);
    map(ACR_VISION_RED_GREEN, 255, 210, 122, c); EXPECT(c[0] == 255 && c[1] == 210 && c[2] == 122);   /* hint yellow kept */
    /* BLUE-YELLOW: yellow near white, cyan pink, green and red kept */
    map(ACR_VISION_BLUE_YELLOW, 240, 220, 40, c); EXPECT(c[2] > 180 && abs(c[0] - c[2]) < 60);
    map(ACR_VISION_BLUE_YELLOW, 40, 220, 230, c); EXPECT(c[0] > c[1] && c[2] > c[1]);
    map(ACR_VISION_BLUE_YELLOW, 58, 214, 58, c); EXPECT(c[0] == 58 && c[1] == 214 && c[2] == 58);
    map(ACR_VISION_BLUE_YELLOW, 255, 60, 50, c); EXPECT(c[0] == 255 && c[1] == 60 && c[2] == 50);

    /* AIM ASSIST */
    int8_t turn, rx, look, ry;
#define RESET() (turn = 0, rx = 0, look = 0, ry = 0)
    RESET(); EXPECT(!aim_assist_apply(AIM_ASSIST_OFF, 300, 100, 400, 300, &turn, &rx, &look, &ry) && !turn && !rx);
    RESET(); EXPECT(!aim_assist_apply(AIM_ASSIST_HIGH, 10, -10, 400, 300, &turn, &rx, &look, &ry));   /* centred */
    RESET(); EXPECT(aim_assist_apply(AIM_ASSIST_MEDIUM, 300, 0, 400, 300, &turn, &rx, &look, &ry));
    EXPECT(turn == 1 && rx > 0 && rx <= 60 && !look && !ry);
    RESET(); aim_assist_apply(AIM_ASSIST_MEDIUM, -300, 200, 400, 300, &turn, &rx, &look, &ry);
    EXPECT(turn == -1 && rx < 0 && look == 1 && ry > 0);
    for (int l = 1; l < AIM_ASSIST_LEVELS; ++l) {   /* never past a part push, outside the box too */
        RESET(); aim_assist_apply(l, 700, 0, 400, 300, &turn, &rx, &look, &ry);
        EXPECT(rx <= 80);
    }
    {   /* stronger levels pull at least as hard */
        int8_t a, b;
        RESET(); aim_assist_apply(AIM_ASSIST_LOW, 250, 0, 400, 300, &turn, &rx, &look, &ry); a = rx;
        RESET(); aim_assist_apply(AIM_ASSIST_HIGH, 250, 0, 400, 300, &turn, &rx, &look, &ry); b = rx;
        EXPECT(b >= a && a > 0);
    }
    /* the player's own turn wins, either way */
    turn = -1; rx = -100; look = 0; ry = 0;
    aim_assist_apply(AIM_ASSIST_HIGH, 300, 0, 400, 300, &turn, &rx, &look, &ry);
    EXPECT(turn == -1 && rx == -100);
    turn = 0; rx = 0; look = 2; ry = 0;   /* levelling the view: left alone */
    aim_assist_apply(AIM_ASSIST_HIGH, 0, 250, 400, 300, &turn, &rx, &look, &ry);
    EXPECT(look == 2 && ry == 0);
    /* far round the side: nothing */
    RESET(); EXPECT(!aim_assist_apply(AIM_ASSIST_HIGH, 1500, 0, 400, 300, &turn, &rx, &look, &ry));
    /* a blade (no box): stand-in box, still pulls when near */
    RESET(); EXPECT(aim_assist_apply(AIM_ASSIST_MEDIUM, 150, 0, 0, 0, &turn, &rx, &look, &ry) && rx > 0);

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("access: ok\n");
    return 0;
}
