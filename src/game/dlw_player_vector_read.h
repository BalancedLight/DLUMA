#ifndef DLUMA_PLAYER_VECTOR_READ_H
#define DLUMA_PLAYER_VECTOR_READ_H

#include "../bindings/dlw_player_actor_binding.h"
#include "dlw_game_types.h"

typedef struct DlumaPlayerVectorReadBackend {
    void* frame_user;
    void* control_user;
    int (*capture_frame)(void* user, DlumaPlayerActorFrame* frame);
    int (*is_current)(void* user, uint32_t generation, void* level);
    void* (*resolve_control)(void* user, void* player);
    int (*read_vector)(void* user, void* control, DlumaGameVec3* value);
    int (*value_valid)(const DlumaGameVec3* value);
} DlumaPlayerVectorReadBackend;

static inline int dluma_player_forward_vector_valid(const DlumaGameVec3* value)
{
    double squared = (double)value->x * value->x + (double)value->y * value->y +
        (double)value->z * value->z;
    return squared >= 0.999 && squared <= 1.001;
}

static inline int dluma_player_position_vector_valid(const DlumaGameVec3* value)
{
    return value->x >= -1000000.0f && value->x <= 1000000.0f &&
        value->y >= -1000000.0f && value->y <= 1000000.0f &&
        value->z >= -1000000.0f && value->z <= 1000000.0f;
}

static inline int dluma_player_vector_read(
    const DlumaPlayerVectorReadBackend* backend,
    uint32_t expected_generation, uintptr_t gamedll, uint32_t gamedll_size,
    void* level, DlumaGameVec3* output)
{
    DlumaPlayerActorFrame before = {0}, after = {0};
    DlumaGameVec3 value = {0};
    void* control;
    if (!backend || !output || !expected_generation || !gamedll || !gamedll_size ||
        !level || !backend->capture_frame || !backend->is_current ||
        !backend->resolve_control || !backend->read_vector || !backend->value_valid ||
        !backend->is_current(backend->frame_user, expected_generation, level) ||
        !backend->capture_frame(backend->frame_user, &before) || !before.player ||
        !before.token || before.level != level || before.gamedll != gamedll ||
        before.gamedll_size != gamedll_size)
        return 0;
    control = backend->resolve_control(backend->control_user, before.player);
    if (!control || !backend->read_vector(backend->control_user, control, &value) ||
        value.struct_size != sizeof(value) || !backend->value_valid(&value))
        return 0;
    if (!backend->capture_frame(backend->frame_user, &after) ||
        after.player != before.player || after.level != before.level ||
        after.token != before.token || after.gamedll != before.gamedll ||
        after.gamedll_size != before.gamedll_size ||
        !backend->is_current(backend->frame_user, expected_generation, level))
        return 0;
    *output = value;
    return 1;
}

#endif
