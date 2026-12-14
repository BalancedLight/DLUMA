#include <assert.h>
#include <stdio.h>
#include "../src/game/dlw_music_sequence.h"

typedef struct FakeMusic {
    uint64_t next_wave;
    uint64_t position;
    uint64_t started_asset;
    uint64_t started_position;
    uint64_t active_wave;
    uint64_t fading_wave;
    unsigned int acquisitions;
    unsigned int releases;
    unsigned int starts;
    int acquired;
    int ready;
    int playing;
    int looping;
    int release_failed;
    int stop_failed;
    uint64_t missing_asset;
} FakeMusic;

static int acquire(void* context, uint64_t* token)
{
    FakeMusic* fake = context;
    assert(!fake->acquired);
    ++fake->acquisitions;
    fake->acquired = 1;
    *token = 1;
    return 1;
}

static int ready(void* context, uint64_t token)
{
    FakeMusic* fake = context;
    assert(token == 1 && fake->acquired);
    return fake->ready;
}

static int release(void* context, uint64_t token)
{
    FakeMusic* fake = context;
    assert(token == 1 && fake->acquired);
    assert(!fake->playing && !fake->fading_wave);
    if (fake->release_failed)
        return 0;
    ++fake->releases;
    fake->acquired = 0;
    return 1;
}

static int play(void* context, const DlumaMusicTrack* track,
                uint64_t position, int loop, uint64_t* wave)
{
    FakeMusic* fake = context;
    assert(fake->acquired && !fake->playing);
    if (track->asset == fake->missing_asset)
        return 0;
    assert(position < track->duration_ms);
    ++fake->starts;
    fake->position = position;
    fake->started_asset = track->asset;
    fake->started_position = position;
    fake->playing = 1;
    fake->looping = loop;
    *wave = fake->active_wave = ++fake->next_wave;
    return 1;
}

static int state(void* context, uint64_t wave, uint64_t* position)
{
    FakeMusic* fake = context;
    if (wave == fake->fading_wave)
        return 1;
    if (wave != fake->active_wave)
        return 0;
    *position = fake->position;
    return fake->playing;
}

static int stop(void* context, uint64_t wave, uint32_t fade)
{
    FakeMusic* fake = context;
    if (fake->stop_failed)
        return 0;
    if (wave == fake->fading_wave)
        fake->fading_wave = 0;
    if (wave == fake->active_wave) {
        fake->active_wave = 0;
        fake->playing = 0;
        if (fade)
            fake->fading_wave = wave;
    }
    return 1;
}

static const DlumaMusicPresetTracks preset = {
    {1, 1000, 20, 0, -1, 0, 1.0f, 0},
    {2, 2000, 0, 0, 0, -1, 0.8f, 0},
    {3, 500, 0, 50, 0, -1, 1.0f, 0},
};
static const DlumaMusicTrack cue = {4, 500, 0, 0, 0, 0, 1.0f, 0};

static void test_sensor_and_end(void)
{
    DlumaMusicSequence music = {0};
    FakeMusic fake = {0};
    DlumaMusicSequenceBackend backend = {&fake, acquire, ready, release, play, state, stop, 0};
    assert(dluma_music_sequence_start(&music, &backend, &preset, DLUMA_MUSIC_INTRO, 1, 10) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 99) == DLUMA_SEQUENCE_OK);
    assert(fake.starts == 0);
    fake.ready = 1;
    assert(dluma_music_sequence_tick(&music, &backend, 100) == DLUMA_SEQUENCE_OK);
    assert(fake.starts == 1 && fake.started_asset == 1);
    assert(dluma_music_sequence_start(&music, &backend, &preset, DLUMA_MUSIC_INTRO, 1, 110) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_start(&music, &backend, &preset, DLUMA_MUSIC_MAIN, 0, 110) == DLUMA_SEQUENCE_BUSY);
    fake.playing = 0;
    assert(dluma_music_sequence_tick(&music, &backend, 1110) == DLUMA_SEQUENCE_OK);
    assert(fake.starts == 2 && fake.started_asset == 2 && fake.looping);
    assert(dluma_music_sequence_leave(&music, &backend) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_leave(&music, &backend) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 1120) == DLUMA_SEQUENCE_OK);
    assert(fake.starts == 3 && fake.started_asset == 3 && fake.looping);
    assert(dluma_music_sequence_start(&music, &backend, &preset, DLUMA_MUSIC_INTRO, 1, 1200) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 1210) == DLUMA_SEQUENCE_OK);
    assert(fake.starts == 4 && fake.started_asset == 1 && fake.acquisitions == 1);
    assert(dluma_music_sequence_phase(&music, &backend, DLUMA_MUSIC_END) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 1230) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_stop(&music, &backend, 50) == DLUMA_SEQUENCE_OK);
    assert(fake.fading_wave && !fake.releases);
    fake.fading_wave = 0;
    assert(dluma_music_sequence_tick(&music, &backend, 1280) == DLUMA_SEQUENCE_OK);
    assert(fake.releases == 1 && music.current.phase == DLUMA_MUSIC_IDLE);
    assert(dluma_music_sequence_leave(&music, &backend) == DLUMA_SEQUENCE_OK && !music.inside);
}

static void test_interruption(void)
{
    DlumaMusicSequence music = {0};
    FakeMusic fake = {0};
    DlumaMusicSequenceBackend backend = {&fake, acquire, ready, release, play, state, stop, 0};
    fake.ready = 1;
    assert(dluma_music_sequence_start(&music, &backend, &preset, DLUMA_MUSIC_MAIN, 1, 10) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 10) == DLUMA_SEQUENCE_OK);
    fake.position = 400;
    assert(dluma_music_sequence_one_shot(&music, &backend, &cue, 410, 1000) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_one_shot(&music, &backend, &cue, 411, 1000) == DLUMA_SEQUENCE_BUSY);
    assert(dluma_music_sequence_tick(&music, &backend, 420) == DLUMA_SEQUENCE_OK);
    fake.playing = 0;
    assert(dluma_music_sequence_tick(&music, &backend, 920) == DLUMA_SEQUENCE_OK);
    assert(fake.started_asset == 2 && fake.started_position == 400 && music.resumed_by_seek);
    assert(fake.acquisitions == 1 && fake.releases == 0);
    assert(dluma_music_sequence_one_shot(&music, &backend, &cue, 922, 1000) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 923) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_cancel_one_shot(&music, &backend, 924) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 925) == DLUMA_SEQUENCE_OK);
    assert(fake.started_asset == 2 && fake.started_position == 400);
    assert(dluma_music_sequence_one_shot(&music, &backend, &cue, 930, 1000) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_leave(&music, &backend) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 940) == DLUMA_SEQUENCE_OK);
    fake.playing = 0;
    assert(dluma_music_sequence_tick(&music, &backend, 1440) == DLUMA_SEQUENCE_OK);
    assert(fake.started_asset == 3 && fake.started_position == 0);
    fake.stop_failed = 1;
    assert(dluma_music_sequence_stop(&music, &backend, 0) == DLUMA_SEQUENCE_FAILED);
    assert(fake.releases == 0 && music.current.playback == DLUMA_MUSIC_RELEASING);
    fake.stop_failed = 0;
    assert(dluma_music_sequence_tick(&music, &backend, 1460) == DLUMA_SEQUENCE_OK);
    assert(fake.releases == 1 && music.current.playback == DLUMA_MUSIC_STOPPED);
}

static void test_failure_and_repeat(void)
{
    DlumaMusicSequence music = {0};
    FakeMusic fake = {0};
    DlumaMusicSequenceBackend backend = {&fake, acquire, ready, release, play, state, stop, 0};
    DlumaMusicPresetTracks modified = preset;
    modified.main.asset = 0;
    assert(dluma_music_sequence_start(&music, &backend, &modified, DLUMA_MUSIC_MAIN, 0, 0) == DLUMA_SEQUENCE_INVALID);
    assert(fake.acquisitions == 0);
    assert(dluma_music_sequence_one_shot(&music, &backend, &cue, 0, 50) == DLUMA_SEQUENCE_OK);
    fake.release_failed = 1;
    assert(dluma_music_sequence_tick(&music, &backend, 50) == DLUMA_SEQUENCE_FAILED);
    assert(music.current.playback == DLUMA_MUSIC_RELEASING && fake.acquired);
    fake.release_failed = 0;
    assert(dluma_music_sequence_tick(&music, &backend, 51) == DLUMA_SEQUENCE_FAILED);
    assert(music.current.playback == DLUMA_MUSIC_STOPPED && !fake.acquired);
    fake.ready = 1;
    fake.missing_asset = cue.asset;
    assert(dluma_music_sequence_one_shot(&music, &backend, &cue, 60, 50) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 61) == DLUMA_SEQUENCE_FAILED);
    assert(fake.releases == 2 && music.current.playback == DLUMA_MUSIC_STOPPED);

    modified = preset;
    modified.ending.repeats = 1;
    modified.ending.loop_delay_ms = 25;
    assert(dluma_music_sequence_start(&music, &backend, &modified, DLUMA_MUSIC_END, 0, 70) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 71) == DLUMA_SEQUENCE_OK && !fake.looping);
    fake.playing = 0;
    assert(dluma_music_sequence_tick(&music, &backend, 571) == DLUMA_SEQUENCE_OK);
    assert(dluma_music_sequence_tick(&music, &backend, 595) == DLUMA_SEQUENCE_OK && fake.starts == 1);
    assert(dluma_music_sequence_tick(&music, &backend, 596) == DLUMA_SEQUENCE_OK && fake.starts == 2);
    fake.playing = 0;
    assert(dluma_music_sequence_tick(&music, &backend, 1096) == DLUMA_SEQUENCE_OK);
    assert(fake.releases == 3 && music.current.playback == DLUMA_MUSIC_STOPPED);
}

int main(void)
{
    test_sensor_and_end();
    test_interruption();
    test_failure_and_repeat();
    puts("Music sequence lifecycle checks passed");
    return 0;
}
