#include "../src/game/dlw_audio_positional.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fake_result;
static unsigned calls;
static int emitter;

static int DLUMA_POSITIONAL_AUDIO_CALL submit(void* receiver,
    const DlumaPositionalAudioNameView* name,
    const DlumaPositionalAudioPoint* point, unsigned char loop,
    float gain, float near_distance, float pitch, unsigned int flags)
{
    assert(receiver == &emitter);
    assert(name->size == sizeof("sample_impact.wav") - 1U && name->capacity == name->size);
    assert(memcmp(name->data, "sample_impact.wav", sizeof("sample_impact.wav")) == 0);
    assert(point->x == 1.0f && point->y == -2.0f && point->z == 3.0f);
    assert(!loop && gain == 0.75f && near_distance == 5.0f && pitch == 1.0f && !flags);
    ++calls;
    return fake_result;
}

int main(void)
{
    DlumaPositionalAudioRequest r = {17U, {1.0f, -2.0f, 3.0f}, 0.75f, "sample_impact.wav"};
    DlumaPositionalAudioRequest invalid;

    fake_result = 203;
    assert(dluma_positional_audio_submit(&r, &emitter, submit) == DLUMA_POSITIONAL_AUDIO_ACCEPTED);
    fake_result = 0;
    assert(dluma_positional_audio_submit(&r, &emitter, submit) == DLUMA_POSITIONAL_AUDIO_CUE_UNAVAILABLE);
    fake_result = -2;
    assert(dluma_positional_audio_submit(&r, &emitter, submit) == DLUMA_POSITIONAL_AUDIO_CUE_UNAVAILABLE);
    assert(dluma_positional_audio_submit(&r, NULL, submit) == DLUMA_POSITIONAL_AUDIO_NOT_READY);
    assert(dluma_positional_audio_submit(&r, &emitter, NULL) == DLUMA_POSITIONAL_AUDIO_NOT_READY);
    invalid = r;
    invalid.map_generation = 0;
    assert(dluma_positional_audio_submit(&invalid, &emitter, submit) == DLUMA_POSITIONAL_AUDIO_INVALID);
    invalid = r;
    invalid.point.z = NAN;
    assert(dluma_positional_audio_submit(&invalid, &emitter, submit) == DLUMA_POSITIONAL_AUDIO_INVALID);
    invalid = r;
    invalid.point.x = INFINITY;
    assert(dluma_positional_audio_submit(&invalid, &emitter, submit) == DLUMA_POSITIONAL_AUDIO_INVALID);
    invalid = r;
    invalid.volume = 2.5f;
    assert(dluma_positional_audio_submit(&invalid, &emitter, submit) == DLUMA_POSITIONAL_AUDIO_INVALID);
    invalid = r;
    memset(invalid.event, 'x', sizeof(invalid.event));
    assert(dluma_positional_audio_submit(&invalid, &emitter, submit) == DLUMA_POSITIONAL_AUDIO_INVALID);
    assert(!dluma_positional_audio_name_valid("../vial.wav", 11U));
    assert(!dluma_positional_audio_name_valid("drive:vial.wav", 14U));
    assert(!dluma_positional_audio_name_valid("hello\0world", 11U));
    assert(calls == 3U);
    puts("positional audio native argument contract passed (fake backend)");
    return 0;
}
