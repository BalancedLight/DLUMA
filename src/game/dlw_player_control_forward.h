#ifndef DLUMA_PLAYER_CONTROL_FORWARD_H
#define DLUMA_PLAYER_CONTROL_FORWARD_H

#include "../bindings/dlw_player_actor_binding.h"
#include "dlw_game_types.h"

typedef struct DlumaPlayerControlForwardBackend {
    void* frame_user;
    void* control_user;
    int (*capture_frame)(void* user, DlumaPlayerActorFrame* frame);
    int (*is_current)(void* user, uint32_t generation, void* level);
    void* (*resolve_control)(void* user, void* player);
    int (*read_forward)(void* user, void* control, DlumaGameVec3* value);
} DlumaPlayerControlForwardBackend;

static inline int dluma_player_control_forward_read(
    const DlumaPlayerControlForwardBackend* backend,
    uint32_t expected_generation, uintptr_t gamedll, uint32_t gamedll_size,
    void* level, DlumaGameVec3* output)
{
    DlumaPlayerActorFrame before = {0}, after = {0};
    DlumaGameVec3 value = {0};
    void* control;
    double squared;
    if (!backend || !output || !expected_generation || !gamedll || !gamedll_size ||
        !level || !backend->capture_frame || !backend->is_current ||
        !backend->resolve_control || !backend->read_forward ||
        !backend->is_current(backend->frame_user, expected_generation, level) ||
        !backend->capture_frame(backend->frame_user, &before) || !before.player ||
        !before.token || before.level != level || before.gamedll != gamedll ||
        before.gamedll_size != gamedll_size)
        return 0;
    control = backend->resolve_control(backend->control_user, before.player);
    if (!control || !backend->read_forward(backend->control_user, control, &value) ||
        value.struct_size != sizeof(value))
        return 0;
    squared = (double)value.x * value.x + (double)value.y * value.y + (double)value.z * value.z;
    if (!(squared >= 0.999 && squared <= 1.001) ||
        !backend->capture_frame(backend->frame_user, &after) ||
        after.player != before.player || after.level != before.level ||
        after.token != before.token || after.gamedll != before.gamedll ||
        after.gamedll_size != before.gamedll_size ||
        !backend->is_current(backend->frame_user, expected_generation, level))
        return 0;
    *output = value;
    return 1;
}

#endif
