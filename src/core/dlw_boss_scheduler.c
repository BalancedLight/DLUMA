#include "dlw_boss_scheduler.h"
#include <stddef.h>

#define DLUMA_BS_MIN_DELAY_MS 100u
#define DLUMA_BS_MAX_DELAY_MS 3600000u

static int dluma_bs_valid_cadence(DlumaBossCadence cadence)
{
    return cadence.min_ms >= DLUMA_BS_MIN_DELAY_MS &&
        cadence.max_ms >= cadence.min_ms && cadence.max_ms <= DLUMA_BS_MAX_DELAY_MS;
}

static int dluma_bs_parse_duration(const char *text, uint32_t *ms)
{
    uint32_t whole = 0, fraction = 0;
    unsigned int digits = 0, scale = 100;
    if (!text || *text < '0' || *text > '9') return 0;
    while (*text >= '0' && *text <= '9') {
        if (++digits > 4) return 0;
        whole = whole * 10 + (uint32_t)(*text++ - '0');
    }
    if (*text == '.') {
        ++text;
        if (*text < '0' || *text > '9') return 0;
        while (*text >= '0' && *text <= '9') {
            if (!scale) return 0;
            fraction += scale * (uint32_t)(*text++ - '0');
            scale /= 10;
        }
    }
    if (*text) return 0;
    *ms = whole * 1000 + fraction;
    return 1;
}

int dluma_boss_cadence_parse(const char *minimum, const char *maximum, DlumaBossCadence *out)
{
    DlumaBossCadence parsed;
    if (!out) return 0;
    out->min_ms = out->max_ms = 0;
    if (!minimum && !maximum) {
        out->min_ms = DLUMA_BOSS_DEFAULT_DELAY_MIN_MS;
        out->max_ms = DLUMA_BOSS_DEFAULT_DELAY_MAX_MS;
        return 1;
    }
    if (!dluma_bs_parse_duration(minimum, &parsed.min_ms) ||
        !dluma_bs_parse_duration(maximum, &parsed.max_ms) ||
        !dluma_bs_valid_cadence(parsed)) return 0;
    *out = parsed;
    return 1;
}

static uint32_t dluma_bs_sample_delay(DlumaBossCadence cadence, uint32_t sample)
{
    return cadence.min_ms + sample % (cadence.max_ms - cadence.min_ms + 1u);
}

static DlumaBossSchedulerResult dluma_bs_current(DlumaBossScheduler *s, uint64_t token)
{
    if (!s || !token) return DLUMA_BS_INVALID;
    return s->active_token == token ? DLUMA_BS_OK : DLUMA_BS_STALE;
}

DlumaBossSchedulerResult dluma_boss_scheduler_start(DlumaBossScheduler *s, uint64_t now, uint32_t random, uint64_t *token)
{
    const DlumaBossCadence cadence = {
        DLUMA_BOSS_DEFAULT_DELAY_MIN_MS, DLUMA_BOSS_DEFAULT_DELAY_MAX_MS
    };
    if (random > cadence.max_ms - cadence.min_ms) {
        if (token) *token = 0;
        return DLUMA_BS_INVALID;
    }
    return dluma_boss_scheduler_start_cadenced(s, now, cadence, random, token);
}

DlumaBossSchedulerResult dluma_boss_scheduler_start_cadenced(
    DlumaBossScheduler *s, uint64_t now, DlumaBossCadence cadence, uint32_t random, uint64_t *token)
{
    uint32_t delay;
    if (token) *token = 0;
    if (!s || !token || !dluma_bs_valid_cadence(cadence)) return DLUMA_BS_INVALID;
    if (s->active_token) return DLUMA_BS_BUSY;
    delay = dluma_bs_sample_delay(cadence, random);
    if (s->next_token == UINT64_MAX || now > UINT64_MAX - delay) return DLUMA_BS_EXHAUSTED;
    if (now < s->last_ms) return DLUMA_BS_INVALID_TIME;
    s->active_token = ++s->next_token;
    s->last_ms = now;
    s->deadline_ms = now + delay;
    s->cadence = cadence;
    *token = s->active_token;
    return DLUMA_BS_OK;
}

DlumaBossSchedulerResult dluma_boss_scheduler_phase(DlumaBossScheduler *s, uint64_t token)
{
    return dluma_bs_current(s, token);
}

DlumaBossSchedulerResult dluma_boss_scheduler_tick(DlumaBossScheduler *s, uint64_t token, uint64_t now, uint32_t choice_random, uint32_t delay_random, DlumaBossChoice *choice)
{
    DlumaBossSchedulerResult result;
    uint32_t delay;
    if (choice) *choice = DLUMA_BOSS_CHOICE_NONE;
    if (!choice || choice_random > 1) return DLUMA_BS_INVALID;
    result = dluma_bs_current(s, token);
    if (result != DLUMA_BS_OK) return result;
    if (now < s->last_ms) return DLUMA_BS_INVALID_TIME;
    s->last_ms = now;
    if (now < s->deadline_ms) return DLUMA_BS_NOT_DUE;
    delay = dluma_bs_sample_delay(s->cadence, delay_random);
    if (now > UINT64_MAX - delay) {
        s->active_token = 0;
        return DLUMA_BS_EXHAUSTED;
    }
    s->deadline_ms = now + delay;
    *choice = choice_random ? DLUMA_BOSS_CHOICE_CHATTER : DLUMA_BOSS_CHOICE_FLASHBACK;
    return DLUMA_BS_OK;
}

DlumaBossSchedulerResult dluma_boss_scheduler_stop(DlumaBossScheduler *s, uint64_t token)
{
    DlumaBossSchedulerResult result = dluma_bs_current(s, token);
    if (result == DLUMA_BS_OK) s->active_token = 0;
    return result;
}
DlumaBossSchedulerResult dluma_boss_scheduler_finish(DlumaBossScheduler *s, uint64_t token) { return dluma_boss_scheduler_stop(s, token); }
DlumaBossSchedulerResult dluma_boss_scheduler_reset(DlumaBossScheduler *s, uint64_t token) { return dluma_boss_scheduler_stop(s, token); }
DlumaBossSchedulerResult dluma_boss_scheduler_retire(DlumaBossScheduler *s, uint64_t token) { return dluma_boss_scheduler_stop(s, token); }
