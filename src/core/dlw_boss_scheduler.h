#ifndef DLW_BOSS_SCHEDULER_H
#define DLW_BOSS_SCHEDULER_H

#include <stdint.h>

typedef enum DlumaBossSchedulerResult {
    DLUMA_BS_OK, DLUMA_BS_NOT_DUE, DLUMA_BS_STALE, DLUMA_BS_BUSY,
    DLUMA_BS_INVALID, DLUMA_BS_INVALID_TIME, DLUMA_BS_EXHAUSTED
} DlumaBossSchedulerResult;
typedef enum DlumaBossChoice {
    DLUMA_BOSS_CHOICE_NONE, DLUMA_BOSS_CHOICE_FLASHBACK, DLUMA_BOSS_CHOICE_CHATTER
} DlumaBossChoice;
typedef struct DlumaBossCadence {
    uint32_t min_ms, max_ms;
} DlumaBossCadence;
#define DLUMA_BOSS_DEFAULT_DELAY_MIN_MS 10000u
#define DLUMA_BOSS_DEFAULT_DELAY_MAX_MS 30000u
#define DLUMA_BOSS_CADENCE_TEXT_CAPACITY 9u /* "3600.000" and NUL */

typedef struct DlumaBossScheduler {
    uint64_t next_token, active_token, deadline_ms, last_ms;
    DlumaBossCadence cadence;
} DlumaBossScheduler;

/* Either two decimal seconds strings (0.100..3600.000, inclusive), or
 * both NULL for the legacy default. Reject partial/reversed bounds. */
int dluma_boss_cadence_parse(const char *minimum, const char *maximum, DlumaBossCadence *);

/* Zero initialize once per process lifetime; the serialized host owns this
 * copied-data state. Never clear it to reuse tokens. Inputs are monotonic
 * milliseconds and caller-supplied random values: choice 0..1 and a full-width
 * delay sample (reduced to a cadence offset here). The legacy Start entry
 * continues to accept only a 0..20000 millisecond offset. No native pointer is stored.
 * A successful tick consumes the choice and schedules from now before the
 * caller attempts an effect. Failure or uncertain acceptance must not cause
 * automatic retry or fallback. Output does not mean an effect was applied. */
DlumaBossSchedulerResult dluma_boss_scheduler_start(DlumaBossScheduler *, uint64_t now_ms, uint32_t delay_random, uint64_t *token);
DlumaBossSchedulerResult dluma_boss_scheduler_start_cadenced(DlumaBossScheduler *, uint64_t now_ms, DlumaBossCadence, uint32_t delay_random, uint64_t *token);
DlumaBossSchedulerResult dluma_boss_scheduler_phase(DlumaBossScheduler *, uint64_t token);
DlumaBossSchedulerResult dluma_boss_scheduler_tick(DlumaBossScheduler *, uint64_t token, uint64_t now_ms, uint32_t choice_random, uint32_t delay_random, DlumaBossChoice *choice);
DlumaBossSchedulerResult dluma_boss_scheduler_stop(DlumaBossScheduler *, uint64_t token);
DlumaBossSchedulerResult dluma_boss_scheduler_finish(DlumaBossScheduler *, uint64_t token);
DlumaBossSchedulerResult dluma_boss_scheduler_reset(DlumaBossScheduler *, uint64_t token);
DlumaBossSchedulerResult dluma_boss_scheduler_retire(DlumaBossScheduler *, uint64_t token);
#endif
