#include "rumble.h"

rumble_out rumble_for_hit(int32_t prev_ap, int32_t ap, int32_t ap_max, int level) {
    rumble_out r = { 0, 0, 0 };
    if (level <= 0 || prev_ap <= 0 || ap >= prev_ap || ap_max <= 0) return r;
    if (level > 10) level = 10;
    if (ap < 0) ap = 0;
    const int32_t lost = prev_ap - ap;
    /* how big the hit is: a twentieth of full AP or more is a full shake */
    int32_t part = (int32_t)((int64_t)lost * 20 * 1000 / ap_max);   /* 0..1000+ */
    if (part > 1000) part = 1000;
    if (part < 250) part = 250;                                     /* even chip damage is felt */
    const uint32_t top = 0xFFFFu * (uint32_t)level / 10u;
    if (ap == 0) {   /* down: one long, full shake */
        r.low = (uint16_t)top;
        r.high = (uint16_t)(top / 2);
        r.ms = 700;
        return r;
    }
    r.low = (uint16_t)(top * (uint32_t)part / 1000u);
    r.high = (uint16_t)(top * (uint32_t)part / 2000u);
    r.ms = 90 + (uint32_t)part * 160u / 1000u;                      /* 130..250 ms */
    return r;
}
