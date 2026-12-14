#ifndef DLUMA_LAUNCH_LEVEL_IDENTITY_H
#define DLUMA_LAUNCH_LEVEL_IDENTITY_H

#include <stdint.h>

static __inline int dluma_launch_record_is_current(uint64_t record, uint64_t attempt)
{
    return record && record == attempt;
}

/* The lifecycle worker observed a frontend immediately before this destination.
 * The selected launch must fall between those positive samples. */
static __inline uintptr_t dluma_launch_workshop_outgoing_level(
    uintptr_t frontend, uint64_t frontend_ms, uint64_t attempt_ms,
    uint64_t destination_first_ms)
{
    if (!frontend || !frontend_ms || frontend_ms > attempt_ms ||
        destination_first_ms <= attempt_ms ||
        destination_first_ms - attempt_ms > 120000U)
        return 0;
    return frontend;
}

/* A selected project is associated only after the outgoing level changes. */
static __inline int dluma_launch_matches_new_level(
    uint64_t launch, uint64_t consumed, uintptr_t previous_level,
    uintptr_t observed_level, int map_matches, uint64_t attempt_ms,
    uint64_t level_sample_ms)
{
    return launch && launch != consumed && previous_level && observed_level &&
        previous_level != observed_level && map_matches && attempt_ms &&
        level_sample_ms > attempt_ms;
}

#endif
