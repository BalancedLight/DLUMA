#ifndef DLUMA_MUSIC_SEQUENCE_H
#define DLUMA_MUSIC_SEQUENCE_H

#include <stdint.h>

typedef enum DlumaMusicPhase {
    DLUMA_MUSIC_IDLE = 0,
    DLUMA_MUSIC_INTRO = 1,
    DLUMA_MUSIC_MAIN = 2,
    DLUMA_MUSIC_END = 3,
    DLUMA_MUSIC_ONE_SHOT = 4
} DlumaMusicPhase;

typedef enum DlumaMusicPlayback {
    DLUMA_MUSIC_STOPPED = 0,
    DLUMA_MUSIC_ACQUIRING = 1,
    DLUMA_MUSIC_PENDING = 2,
    DLUMA_MUSIC_PLAYING = 3,
    DLUMA_MUSIC_LOOP_DELAY = 4,
    DLUMA_MUSIC_RELEASING = 5
} DlumaMusicPlayback;

typedef enum DlumaMusicSequenceResult {
    DLUMA_SEQUENCE_OK,
    DLUMA_SEQUENCE_INVALID,
    DLUMA_SEQUENCE_BUSY,
    DLUMA_SEQUENCE_FAILED
} DlumaMusicSequenceResult;

typedef struct DlumaMusicTrack {
    uint64_t asset;
    uint64_t duration_ms;
    uint32_t fade_in_ms;
    uint32_t fade_out_ms;
    int32_t loop_delay_ms;
    int32_t repeats;
    float gain;
    uint32_t random_start;
} DlumaMusicTrack;

typedef struct DlumaMusicPresetTracks {
    DlumaMusicTrack intro;
    DlumaMusicTrack main;
    DlumaMusicTrack ending;
} DlumaMusicPresetTracks;

typedef struct DlumaMusicSequenceBackend {
    void* context;
    int (*acquire)(void* context, uint64_t* lease);
    /* 1 means owned, 0 means acquiring, -1 means the acquisition failed. */
    int (*ready)(void* context, uint64_t lease);
    int (*release)(void* context, uint64_t lease);
    int (*play)(void* context, const DlumaMusicTrack* track,
                uint64_t position_ms, int loop, uint64_t* wave);
    /* 1 means playing, 0 means completed, -1 means playback state failed. */
    int (*state)(void* context, uint64_t wave, uint64_t* position_ms);
    int (*stop)(void* context, uint64_t wave, uint32_t fade_ms);
    uint32_t (*random)(void* context, uint32_t upper_bound);
} DlumaMusicSequenceBackend;

typedef struct DlumaMusicSequenceCursor {
    DlumaMusicPhase phase;
    DlumaMusicPlayback playback;
    uint64_t position_ms;
    uint64_t wake_ms;
    int32_t repeats;
    int restore_position;
} DlumaMusicSequenceCursor;

typedef struct DlumaMusicSequence {
    DlumaMusicPresetTracks preset;
    DlumaMusicTrack one_shot;
    DlumaMusicSequenceCursor current;
    DlumaMusicSequenceCursor suspended;
    uint64_t lease;
    uint64_t wave;
    uint64_t fading_wave;
    uint64_t acquire_deadline_ms;
    uint64_t one_shot_deadline_ms;
    uint32_t revision;
    int inside;
    int sensor_started;
    int resumed_by_seek;
    DlumaMusicSequenceResult outcome;
} DlumaMusicSequence;

/* The caller serializes all operations on the game thread. A zeroed sequence
 * starts idle. The caller retains every referenced asset through cleanup. */
DlumaMusicSequenceResult dluma_music_sequence_start(
    DlumaMusicSequence*, const DlumaMusicSequenceBackend*,
    const DlumaMusicPresetTracks*, DlumaMusicPhase, int sensor, uint64_t now);
DlumaMusicSequenceResult dluma_music_sequence_leave(
    DlumaMusicSequence*, const DlumaMusicSequenceBackend*);
DlumaMusicSequenceResult dluma_music_sequence_phase(
    DlumaMusicSequence*, const DlumaMusicSequenceBackend*, DlumaMusicPhase);
DlumaMusicSequenceResult dluma_music_sequence_one_shot(
    DlumaMusicSequence*, const DlumaMusicSequenceBackend*,
    const DlumaMusicTrack*, uint64_t now, uint32_t timeout_ms);
DlumaMusicSequenceResult dluma_music_sequence_cancel_one_shot(
    DlumaMusicSequence*, const DlumaMusicSequenceBackend*, uint64_t now);
DlumaMusicSequenceResult dluma_music_sequence_stop(
    DlumaMusicSequence*, const DlumaMusicSequenceBackend*, uint32_t fade_ms);
DlumaMusicSequenceResult dluma_music_sequence_suspend(
    DlumaMusicSequence*, const DlumaMusicSequenceBackend*);
DlumaMusicSequenceResult dluma_music_sequence_tick(
    DlumaMusicSequence*, const DlumaMusicSequenceBackend*, uint64_t now);

#endif
