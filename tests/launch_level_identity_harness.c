#include "../src/core/dlw_launch_level_identity.h"

int main(void)
{
    /* A new stock or cancelled attempt invalidates an older selected root.
     * A nested attempt also prevents its caller from publishing stale data. */
    if (!dluma_launch_record_is_current(1, 1)) return 7;
    if (dluma_launch_record_is_current(1, 2)) return 8;
    if (dluma_launch_record_is_current(0, 2)) return 9;
    if (!dluma_launch_record_is_current(2, 2)) return 10;
    if (dluma_launch_workshop_outgoing_level(1, 5, 10, 40000) != 1) return 12;
    if (dluma_launch_workshop_outgoing_level(0, 5, 10, 40000)) return 13;
    if (dluma_launch_workshop_outgoing_level(1, 12, 10, 40000)) return 14;
    if (dluma_launch_workshop_outgoing_level(1, 5, 10, 9)) return 15;
    if (dluma_launch_workshop_outgoing_level(1, 5, 10, 120011)) return 16;
    /* Two project launches may have the same map name but distinct levels. */
    if (!dluma_launch_matches_new_level(1, 0, 1, 2, 1, 10, 11)) return 1;
    if (dluma_launch_matches_new_level(1, 1, 1, 2, 1, 10, 11)) return 2;
    if (dluma_launch_matches_new_level(2, 1, 2, 2, 1, 10, 11)) return 3;
    if (!dluma_launch_matches_new_level(2, 1, 2, 3, 1, 10, 11)) return 4;
    if (dluma_launch_matches_new_level(2, 1, 2, 3, 0, 10, 11)) return 5;
    if (dluma_launch_matches_new_level(2, 1, 0, 3, 1, 10, 11)) return 6;
    if (dluma_launch_matches_new_level(2, 1, 2, 3, 1, 10, 9)) return 11;
    {
        const unsigned int direct_static =
            DLUMA_LAUNCH_DIRECT_WORKSHOP | DLUMA_LAUNCH_STATIC_NO_FRONTEND |
            DLUMA_LAUNCH_STATIC_START_VALIDATED;
        if (!dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 1, 0, 42, 1, 100, 101, 101)) return 17;
        if (dluma_launch_matches_static_workshop_level(
                4, 4, direct_static, 1, 0, 42, 1, 100, 101, 101)) return 18;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, DLUMA_LAUNCH_DIRECT_WORKSHOP, 1, 0, 42, 1, 100, 101, 101)) return 19;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 0, 0, 42, 1, 100, 101, 101)) return 20;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 1, 7, 42, 1, 100, 101, 101)) return 21;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 1, 0, 0, 1, 100, 101, 101)) return 22;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 1, 0, 42, 0, 100, 101, 101)) return 23;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 1, 0, 42, 1, 100, 100, 101)) return 24;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 1, 0, 42, 1, 100, 120101, 120101)) return 25;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 1, 0, 42, 1, 100, 101, 100)) return 26;
        if (!dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 1, 0, 42, 1, 100, 120100, 120100)) return 27;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, DLUMA_LAUNCH_DIRECT_WORKSHOP |
                DLUMA_LAUNCH_STATIC_NO_FRONTEND,
                1, 0, 42, 1, 100, 101, 101)) return 28;
        if (dluma_launch_matches_static_workshop_level(
                4, 3, direct_static, 1, 0, 42, 1, 100, 101, 120101)) return 29;
    }
    return 0;
}
