#ifndef DLUMA_POSITIONAL_AUDIO_H
#define DLUMA_POSITIONAL_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#define DLUMA_PRIVATE_LUA_AUDIO_PLAY_3D 0xFFFF0006U
#define DLUMA_POSITIONAL_AUDIO_NAME_BYTES 127U
#define DLUMA_POSITIONAL_AUDIO_COORD_LIMIT 1000000.0
#define DLUMA_POSITIONAL_AUDIO_GAIN_LIMIT 2.0

typedef struct DlumaPositionalAudioPoint {
    float x, y, z;
} DlumaPositionalAudioPoint;

typedef struct DlumaPositionalAudioRequest {
    uint32_t map_generation;
    DlumaPositionalAudioPoint point;
    float volume;
    char event[DLUMA_POSITIONAL_AUDIO_NAME_BYTES + 1U];
} DlumaPositionalAudioRequest;

typedef enum DlumaPositionalAudioStatus {
    DLUMA_POSITIONAL_AUDIO_ACCEPTED = 1,
    DLUMA_POSITIONAL_AUDIO_NOT_READY = 0,
    DLUMA_POSITIONAL_AUDIO_INVALID = -1,
    DLUMA_POSITIONAL_AUDIO_CUE_UNAVAILABLE = -2,
    DLUMA_POSITIONAL_AUDIO_UNCONFIRMED = -3
} DlumaPositionalAudioStatus;

typedef struct DlumaPositionalAudioNameView {
    const char* data;
    uint32_t size;
    uint32_t capacity;
} DlumaPositionalAudioNameView;

#if defined(_MSC_VER)
#define DLUMA_POSITIONAL_AUDIO_CALL __fastcall
#else
#define DLUMA_POSITIONAL_AUDIO_CALL
#endif

typedef int (DLUMA_POSITIONAL_AUDIO_CALL *DlumaPositionalAudioPlayFn)(
    void* emitter, const DlumaPositionalAudioNameView* name,
    const DlumaPositionalAudioPoint* point, unsigned char loop,
    float volume, float near_distance, float pitch, unsigned int flags);

/* Stock CSB names may end in .wav; these are identifiers, not paths.
 * One segment only, and no traversal or DOS-path characters. */
static inline int dluma_positional_audio_name_valid(const char* name, size_t size)
{
    size_t i;
    if (!name || !size || size > DLUMA_POSITIONAL_AUDIO_NAME_BYTES ||
        name[0] == '.' || name[size - 1U] == '.') return 0;
    for (i = 0; i < size; ++i) {
        unsigned char c = (unsigned char)name[i];
        if (c == '.' && i && name[i - 1U] == '.') return 0;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
    }
    return 1;
}

static inline size_t dluma_positional_audio_name_size(const DlumaPositionalAudioRequest* request)
{
    size_t n = 0;
    if (!request) return 0;
    while (n < sizeof(request->event) && request->event[n]) ++n;
    return n < sizeof(request->event) ? n : 0;
}

static inline int dluma_positional_audio_request_valid(const DlumaPositionalAudioRequest* r)
{
    return r && r->map_generation &&
        r->point.x >= -DLUMA_POSITIONAL_AUDIO_COORD_LIMIT && r->point.x <= DLUMA_POSITIONAL_AUDIO_COORD_LIMIT &&
        r->point.y >= -DLUMA_POSITIONAL_AUDIO_COORD_LIMIT && r->point.y <= DLUMA_POSITIONAL_AUDIO_COORD_LIMIT &&
        r->point.z >= -DLUMA_POSITIONAL_AUDIO_COORD_LIMIT && r->point.z <= DLUMA_POSITIONAL_AUDIO_COORD_LIMIT &&
        r->volume >= 0.0f && r->volume <= DLUMA_POSITIONAL_AUDIO_GAIN_LIMIT &&
        dluma_positional_audio_name_valid(r->event, dluma_positional_audio_name_size(r));
}

static inline DlumaPositionalAudioStatus dluma_positional_audio_submit(
    const DlumaPositionalAudioRequest* request, void* emitter, DlumaPositionalAudioPlayFn play)
{
    DlumaPositionalAudioNameView view;
    uint32_t size;
    if (!dluma_positional_audio_request_valid(request)) return DLUMA_POSITIONAL_AUDIO_INVALID;
    if (!emitter || !play) return DLUMA_POSITIONAL_AUDIO_NOT_READY;
    size = (uint32_t)dluma_positional_audio_name_size(request);
    view.data = request->event;
    view.size = size;
    view.capacity = size;
    /* Same defaults as the proven project route. Not a selectable bus. */
    if (play(emitter, &view, &request->point, 0, request->volume, 5.0f, 1.0f, 0) <= 0)
        return DLUMA_POSITIONAL_AUDIO_CUE_UNAVAILABLE;
    return DLUMA_POSITIONAL_AUDIO_ACCEPTED;
}

#endif
