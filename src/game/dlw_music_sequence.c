#include "dlw_music_sequence.h"

#define DLUMA_MUSIC_ACQUIRE_TIMEOUT_MS 5000U
#define DLUMA_MUSIC_MAX_FADE_MS 60000U

static const DlumaMusicTrack* music_track(
    const DlumaMusicSequence* sequence, DlumaMusicPhase phase)
{
    switch (phase) {
    case DLUMA_MUSIC_INTRO: return &sequence->preset.intro;
    case DLUMA_MUSIC_MAIN: return &sequence->preset.main;
    case DLUMA_MUSIC_END: return &sequence->preset.ending;
    case DLUMA_MUSIC_ONE_SHOT: return &sequence->one_shot;
    default: return 0;
    }
}

static int music_track_valid(const DlumaMusicTrack* track)
{
    return track->asset && track->duration_ms &&
        track->duration_ms <= UINT32_MAX &&
        track->fade_in_ms <= DLUMA_MUSIC_MAX_FADE_MS &&
        track->fade_out_ms <= DLUMA_MUSIC_MAX_FADE_MS &&
        track->repeats >= -1 && track->loop_delay_ms >= -1 &&
        track->gain >= 0.0f && track->gain <= 4.0f &&
        track->random_start <= 1;
}

static void music_state(
    DlumaMusicSequence* sequence, DlumaMusicPhase phase,
    DlumaMusicPlayback playback)
{
    if (sequence->current.phase != phase ||
        sequence->current.playback != playback)
        ++sequence->revision;
    sequence->current.phase = phase;
    sequence->current.playback = playback;
}

static void music_queue(
    DlumaMusicSequence* sequence, DlumaMusicPhase phase,
    DlumaMusicPlayback playback)
{
    music_state(sequence, phase, playback);
    sequence->current.position_ms = 0;
    sequence->current.wake_ms = 0;
    sequence->current.repeats = music_track(sequence, phase)->repeats;
    sequence->current.restore_position = 0;
}

static int music_stop_wave(
    const DlumaMusicSequenceBackend* backend, uint64_t* wave,
    uint32_t fade_ms)
{
    if (*wave && !backend->stop(backend->context, *wave, fade_ms))
        return 0;
    *wave = 0;
    return 1;
}

static int music_retire(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    uint32_t fade_ms)
{
    uint64_t wave = sequence->wave;
    if (!music_stop_wave(backend, &sequence->fading_wave, 0) ||
        !music_stop_wave(backend, &sequence->wave, fade_ms))
        return 0;
    if (fade_ms)
        sequence->fading_wave = wave;
    return 1;
}

static DlumaMusicSequenceResult music_release(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend)
{
    if (sequence->wave || sequence->fading_wave ||
        (sequence->lease && !backend->release(backend->context, sequence->lease)))
        return DLUMA_SEQUENCE_FAILED;
    sequence->lease = 0;
    sequence->current.position_ms = 0;
    music_state(sequence, DLUMA_MUSIC_IDLE, DLUMA_MUSIC_STOPPED);
    return sequence->outcome;
}

static DlumaMusicSequenceResult music_finish(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    DlumaMusicSequenceResult outcome, uint32_t fade_ms)
{
    sequence->one_shot_deadline_ms = 0;
    sequence->suspended.phase = DLUMA_MUSIC_IDLE;
    sequence->outcome = outcome;
    music_state(sequence, DLUMA_MUSIC_IDLE, DLUMA_MUSIC_RELEASING);
    if (!music_retire(sequence, backend, fade_ms))
        return DLUMA_SEQUENCE_FAILED;
    if (sequence->fading_wave)
        return outcome;
    return music_release(sequence, backend);
}

DlumaMusicSequenceResult dluma_music_sequence_stop(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    uint32_t fade_ms)
{
    if (fade_ms > DLUMA_MUSIC_MAX_FADE_MS)
        return DLUMA_SEQUENCE_INVALID;
    if (sequence->current.playback == DLUMA_MUSIC_STOPPED)
        return DLUMA_SEQUENCE_OK;
    return music_finish(sequence, backend, DLUMA_SEQUENCE_OK, fade_ms);
}

DlumaMusicSequenceResult dluma_music_sequence_start(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    const DlumaMusicPresetTracks* preset, DlumaMusicPhase phase, int sensor,
    uint64_t now)
{
    if (phase < DLUMA_MUSIC_INTRO || phase > DLUMA_MUSIC_END ||
        !music_track_valid(&preset->main) || preset->main.loop_delay_ms < 0 ||
        (preset->intro.asset && !music_track_valid(&preset->intro)) ||
        (preset->ending.asset && (!music_track_valid(&preset->ending) ||
                                  preset->ending.loop_delay_ms < 0)))
        return DLUMA_SEQUENCE_INVALID;
    if (phase == DLUMA_MUSIC_INTRO && !preset->intro.asset)
        phase = DLUMA_MUSIC_MAIN;
    if (phase == DLUMA_MUSIC_END && !preset->ending.asset)
        return DLUMA_SEQUENCE_INVALID;
    if (sensor && sequence->inside)
        return DLUMA_SEQUENCE_OK;
    if (sensor && sequence->sensor_started &&
        sequence->current.phase == DLUMA_MUSIC_ONE_SHOT &&
        (sequence->suspended.phase == DLUMA_MUSIC_END ||
         sequence->suspended.phase == DLUMA_MUSIC_IDLE)) {
        sequence->preset = *preset;
        sequence->inside = 1;
        sequence->suspended.phase = phase;
        sequence->suspended.playback = DLUMA_MUSIC_PENDING;
        sequence->suspended.position_ms = 0;
        sequence->suspended.repeats = music_track(sequence, phase)->repeats;
        sequence->suspended.restore_position = 0;
        return DLUMA_SEQUENCE_OK;
    }
    if (sequence->current.playback != DLUMA_MUSIC_STOPPED) {
        if (!sensor || !sequence->sensor_started ||
            sequence->current.phase != DLUMA_MUSIC_END)
            return DLUMA_SEQUENCE_BUSY;
        if (!music_retire(sequence, backend, 0))
            return DLUMA_SEQUENCE_FAILED;
    }
    if (!sequence->lease && !backend->acquire(backend->context, &sequence->lease))
        return DLUMA_SEQUENCE_FAILED;
    sequence->preset = *preset;
    sequence->inside = sensor != 0;
    sequence->sensor_started = sensor != 0;
    sequence->resumed_by_seek = 0;
    sequence->outcome = DLUMA_SEQUENCE_OK;
    sequence->acquire_deadline_ms = now + DLUMA_MUSIC_ACQUIRE_TIMEOUT_MS;
    music_queue(sequence, phase, DLUMA_MUSIC_ACQUIRING);
    return DLUMA_SEQUENCE_OK;
}

DlumaMusicSequenceResult dluma_music_sequence_phase(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    DlumaMusicPhase phase)
{
    const DlumaMusicTrack* current = music_track(sequence, sequence->current.phase);
    const DlumaMusicTrack* next = music_track(sequence, phase);
    DlumaMusicPlayback playback = sequence->current.playback;
    if (phase < DLUMA_MUSIC_INTRO || phase > DLUMA_MUSIC_END ||
        !next || !next->asset || !current)
        return DLUMA_SEQUENCE_INVALID;
    if (sequence->current.phase == DLUMA_MUSIC_ONE_SHOT)
        return DLUMA_SEQUENCE_BUSY;
    if (phase == sequence->current.phase)
        return DLUMA_SEQUENCE_OK;
    if (!music_retire(sequence, backend, current->fade_out_ms))
        return DLUMA_SEQUENCE_FAILED;
    music_queue(sequence, phase, playback == DLUMA_MUSIC_ACQUIRING
        ? playback : DLUMA_MUSIC_PENDING);
    return DLUMA_SEQUENCE_OK;
}

DlumaMusicSequenceResult dluma_music_sequence_leave(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend)
{
    DlumaMusicSequenceResult result;
    if (!sequence->inside)
        return DLUMA_SEQUENCE_OK;
    if (sequence->current.phase == DLUMA_MUSIC_IDLE) {
        sequence->inside = 0;
        return DLUMA_SEQUENCE_OK;
    }
    if (sequence->current.phase == DLUMA_MUSIC_ONE_SHOT) {
        sequence->inside = 0;
        sequence->suspended.phase = sequence->preset.ending.asset
            ? DLUMA_MUSIC_END : DLUMA_MUSIC_IDLE;
        sequence->suspended.playback = DLUMA_MUSIC_PENDING;
        sequence->suspended.wake_ms = 0;
        sequence->suspended.position_ms = 0;
        sequence->suspended.repeats = sequence->preset.ending.repeats;
        sequence->suspended.restore_position = 0;
        return DLUMA_SEQUENCE_OK;
    }
    if (sequence->preset.ending.asset)
        result = dluma_music_sequence_phase(sequence, backend, DLUMA_MUSIC_END);
    else {
        const DlumaMusicTrack* track = music_track(sequence, sequence->current.phase);
        result = dluma_music_sequence_stop(
            sequence, backend, track ? track->fade_out_ms : 0);
    }
    if (result == DLUMA_SEQUENCE_OK)
        sequence->inside = 0;
    return result;
}

DlumaMusicSequenceResult dluma_music_sequence_one_shot(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    const DlumaMusicTrack* track, uint64_t now, uint32_t timeout_ms)
{
    DlumaMusicSequenceCursor suspended = sequence->current;
    if (!music_track_valid(track) || track->repeats != 0 || !timeout_ms)
        return DLUMA_SEQUENCE_INVALID;
    if (suspended.phase == DLUMA_MUSIC_ONE_SHOT ||
        suspended.playback == DLUMA_MUSIC_RELEASING)
        return DLUMA_SEQUENCE_BUSY;
    if (sequence->wave) {
        int playing = backend->state(
            backend->context, sequence->wave, &suspended.position_ms);
        if (playing < 0 || !music_retire(sequence, backend, 0))
            return DLUMA_SEQUENCE_FAILED;
        if (playing) {
            suspended.playback = DLUMA_MUSIC_PENDING;
            suspended.restore_position = 1;
        }
    }
    if (suspended.playback == DLUMA_MUSIC_LOOP_DELAY)
        suspended.wake_ms = suspended.wake_ms > now ? suspended.wake_ms - now : 0;
    if (!sequence->lease) {
        if (!backend->acquire(backend->context, &sequence->lease))
            return DLUMA_SEQUENCE_FAILED;
        sequence->acquire_deadline_ms = now + DLUMA_MUSIC_ACQUIRE_TIMEOUT_MS;
    }
    sequence->suspended = suspended;
    sequence->one_shot = *track;
    sequence->one_shot_deadline_ms = now + timeout_ms;
    sequence->resumed_by_seek = 0;
    sequence->outcome = DLUMA_SEQUENCE_OK;
    music_queue(sequence, DLUMA_MUSIC_ONE_SHOT,
        suspended.playback == DLUMA_MUSIC_STOPPED ||
        suspended.playback == DLUMA_MUSIC_ACQUIRING
        ? DLUMA_MUSIC_ACQUIRING : DLUMA_MUSIC_PENDING);
    return DLUMA_SEQUENCE_OK;
}

static DlumaMusicSequenceResult music_complete(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    uint64_t now);

static DlumaMusicSequenceResult music_restore(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    uint64_t now, DlumaMusicSequenceResult outcome)
{
    DlumaMusicSequenceCursor suspended = sequence->suspended;
    int waiting_for_lease = sequence->current.playback == DLUMA_MUSIC_ACQUIRING;
    sequence->one_shot_deadline_ms = 0;
    sequence->suspended.phase = DLUMA_MUSIC_IDLE;
    sequence->outcome = outcome;
    if (!music_retire(sequence, backend, 0))
        return music_finish(sequence, backend, DLUMA_SEQUENCE_FAILED, 0);
    if (suspended.phase == DLUMA_MUSIC_IDLE)
        return music_finish(sequence, backend, outcome, 0);
    if (waiting_for_lease)
        suspended.playback = DLUMA_MUSIC_ACQUIRING;
    if (suspended.playback == DLUMA_MUSIC_ACQUIRING && !waiting_for_lease)
        suspended.playback = DLUMA_MUSIC_PENDING;
    if (suspended.playback == DLUMA_MUSIC_LOOP_DELAY)
        suspended.wake_ms += now;
    ++sequence->revision;
    sequence->current = suspended;
    if (suspended.playback == DLUMA_MUSIC_PLAYING)
        return music_complete(sequence, backend, now);
    return outcome;
}

static DlumaMusicSequenceResult music_complete(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    uint64_t now)
{
    const DlumaMusicTrack* track = music_track(sequence, sequence->current.phase);
    sequence->wave = 0;
    if (sequence->current.phase == DLUMA_MUSIC_ONE_SHOT)
        return music_restore(sequence, backend, now, DLUMA_SEQUENCE_OK);
    if (sequence->current.repeats && track->loop_delay_ms >= 0) {
        if (sequence->current.repeats > 0)
            --sequence->current.repeats;
        sequence->current.position_ms = 0;
        sequence->current.wake_ms = now + (uint32_t)track->loop_delay_ms;
        music_state(sequence, sequence->current.phase, DLUMA_MUSIC_LOOP_DELAY);
        return DLUMA_SEQUENCE_OK;
    }
    if (sequence->current.phase == DLUMA_MUSIC_INTRO) {
        music_queue(sequence, DLUMA_MUSIC_MAIN, DLUMA_MUSIC_PENDING);
        return DLUMA_SEQUENCE_OK;
    }
    return music_finish(sequence, backend, DLUMA_SEQUENCE_OK, 0);
}

DlumaMusicSequenceResult dluma_music_sequence_suspend(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend)
{
    uint64_t position = 0;
    int playing = 0;
    if (sequence->wave)
        playing = backend->state(backend->context, sequence->wave, &position);
    if (playing < 0 || !music_stop_wave(backend, &sequence->fading_wave, 0))
        return DLUMA_SEQUENCE_FAILED;
    if (playing) {
        if (!music_stop_wave(backend, &sequence->wave, 0))
            return DLUMA_SEQUENCE_FAILED;
        sequence->current.position_ms = position;
        sequence->current.restore_position = 1;
        music_state(sequence, sequence->current.phase, DLUMA_MUSIC_PENDING);
    }
    return DLUMA_SEQUENCE_OK;
}

DlumaMusicSequenceResult dluma_music_sequence_cancel_one_shot(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    uint64_t now)
{
    if (sequence->current.phase != DLUMA_MUSIC_ONE_SHOT)
        return DLUMA_SEQUENCE_INVALID;
    return music_restore(sequence, backend, now, DLUMA_SEQUENCE_OK);
}

DlumaMusicSequenceResult dluma_music_sequence_tick(
    DlumaMusicSequence* sequence, const DlumaMusicSequenceBackend* backend,
    uint64_t now)
{
    const DlumaMusicTrack* track;
    uint64_t position = 0;
    int status;
    DlumaMusicSequenceResult result;
    if (sequence->fading_wave) {
        status = backend->state(backend->context, sequence->fading_wave, &position);
        if (status == 0)
            sequence->fading_wave = 0;
        if (status < 0 && !music_stop_wave(backend, &sequence->fading_wave, 0))
            return DLUMA_SEQUENCE_FAILED;
    }
    if (sequence->current.playback == DLUMA_MUSIC_RELEASING) {
        if (!music_stop_wave(backend, &sequence->wave, 0))
            return DLUMA_SEQUENCE_FAILED;
        return sequence->fading_wave ? sequence->outcome : music_release(sequence, backend);
    }
    if (sequence->current.playback == DLUMA_MUSIC_STOPPED)
        return DLUMA_SEQUENCE_OK;
    if (sequence->one_shot_deadline_ms && now >= sequence->one_shot_deadline_ms)
        return music_restore(sequence, backend, now, DLUMA_SEQUENCE_FAILED);
    status = backend->ready(backend->context, sequence->lease);
    if (status < 0 || (!status && now >= sequence->acquire_deadline_ms))
        return music_finish(sequence, backend, DLUMA_SEQUENCE_FAILED, 0);
    if (!status)
        return DLUMA_SEQUENCE_OK;
    if (sequence->current.playback == DLUMA_MUSIC_ACQUIRING)
        music_state(sequence, sequence->current.phase, DLUMA_MUSIC_PENDING);
    if (sequence->current.playback == DLUMA_MUSIC_PLAYING) {
        status = backend->state(backend->context, sequence->wave, &position);
        if (status < 0) {
            if (sequence->current.phase == DLUMA_MUSIC_ONE_SHOT)
                return music_restore(sequence, backend, now, DLUMA_SEQUENCE_FAILED);
            return music_finish(sequence, backend, DLUMA_SEQUENCE_FAILED, 0);
        }
        if (status) {
            sequence->current.position_ms = position;
            return DLUMA_SEQUENCE_OK;
        }
        result = music_complete(sequence, backend, now);
        if (sequence->current.playback != DLUMA_MUSIC_PENDING)
            return result;
    }
    if (sequence->current.playback == DLUMA_MUSIC_LOOP_DELAY &&
        now < sequence->current.wake_ms)
        return DLUMA_SEQUENCE_OK;
    track = music_track(sequence, sequence->current.phase);
    position = sequence->current.position_ms;
    if (!sequence->current.restore_position && !position &&
        track->random_start && backend->random)
        position = backend->random(backend->context, (uint32_t)track->duration_ms);
    if (!backend->play(backend->context, track, position,
            track->repeats == -1 && track->loop_delay_ms == 0, &sequence->wave)) {
        if (sequence->current.phase == DLUMA_MUSIC_ONE_SHOT)
            return music_restore(sequence, backend, now, DLUMA_SEQUENCE_FAILED);
        return music_finish(sequence, backend, DLUMA_SEQUENCE_FAILED, 0);
    }
    if (sequence->current.restore_position)
        sequence->resumed_by_seek = 1;
    sequence->current.restore_position = 0;
    sequence->current.position_ms = position;
    music_state(sequence, sequence->current.phase, DLUMA_MUSIC_PLAYING);
    return DLUMA_SEQUENCE_OK;
}
