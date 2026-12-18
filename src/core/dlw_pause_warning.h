#ifndef DLUMA_PAUSE_WARNING_H
#define DLUMA_PAUSE_WARNING_H

#include <stdint.h>

typedef enum DlumaPauseAction {
    DLUMA_PAUSE_NONE,
    DLUMA_PAUSE_SHOW,
    DLUMA_PAUSE_RESUME,
    DLUMA_PAUSE_CANCEL
} DlumaPauseAction;

typedef struct DlumaPauseWarning {
    uint64_t since_ms;
    unsigned int generation;
    unsigned int visible;
    unsigned int resuming;
} DlumaPauseWarning;

/* The serialized UI tick owns this state. Record a monotonic timestamp on
 * real pause-menu entry. Do not count focus loss or the simulation clock. */
static inline DlumaPauseAction dluma_pause_warning_step(
    DlumaPauseWarning* timer, uint64_t now_ms, unsigned int generation,
    int pause_menu_open, int developer_mode, int dismissed)
{
    const int eligible = generation != 0 && pause_menu_open && !developer_mode;
    if (!eligible || generation != timer->generation || now_ms < timer->since_ms) {
        const int cancel = timer->visible != 0;
        timer->since_ms = now_ms;
        timer->generation = eligible ? generation : 0;
        timer->visible = timer->resuming = 0;
        return cancel ? DLUMA_PAUSE_CANCEL : DLUMA_PAUSE_NONE;
    }
    if (timer->resuming) return DLUMA_PAUSE_NONE;
    if (!timer->visible)
        return now_ms - timer->since_ms >= 30000U ? DLUMA_PAUSE_SHOW : DLUMA_PAUSE_NONE;
    if (!dismissed && now_ms - timer->since_ms < 10000U) return DLUMA_PAUSE_NONE;
    timer->visible = 0;
    timer->resuming = 1;
    return DLUMA_PAUSE_RESUME;
}

/* Inventory inactivity is independent of the continuous pause timer. */
static inline DlumaPauseAction dluma_inventory_warning_step(
    DlumaPauseWarning* timer, uint64_t now, unsigned generation, int open,
    int developer_mode, int keyboard_activity, int dismissed)
{
    if (keyboard_activity && !timer->visible && !timer->resuming)
        timer->since_ms=now;
    return dluma_pause_warning_step(timer,now,generation,open,developer_mode,dismissed);
}

/* A pending stock dialog may defer presentation. Grant ten full seconds
 * from actual display, even if the player spent longer in another prompt. */
static inline void dluma_pause_warning_shown(DlumaPauseWarning* timer, uint64_t now_ms)
{
    if (!timer->generation || timer->resuming || timer->visible) return;
    timer->since_ms = now_ms;
    timer->visible = 1;
}

typedef struct DlumaResumeRequest {
    unsigned generation, attempts;
    uint64_t next_ms, expires_ms;
} DlumaResumeRequest;

typedef enum DlumaResumeResult {
    DLUMA_RESUME_WAIT, DLUMA_RESUME_DISPATCH, DLUMA_RESUME_LEFT, DLUMA_RESUME_EXPIRED
} DlumaResumeResult;

static inline void dluma_resume_queue(DlumaResumeRequest* r,unsigned generation,uint64_t now)
{
    r->generation=generation;
    r->attempts=0;
    r->next_ms=now+175U;
    r->expires_ms=now+5000U;
}

static inline DlumaResumeResult dluma_resume_step(DlumaResumeRequest* r,uint64_t now,
    unsigned generation,int menu,int allowed)
{
    if (!generation || generation!=r->generation) {
        r->generation=0;
        return DLUMA_RESUME_WAIT;
    }
    if (!menu) {
        r->generation=0;
        return DLUMA_RESUME_LEFT;
    }
    if (now>=r->expires_ms) {
        r->generation=0;
        return DLUMA_RESUME_EXPIRED;
    }
    if (!allowed || now<r->next_ms || r->attempts>=5) return DLUMA_RESUME_WAIT;
    r->next_ms=now+500U;
    ++r->attempts;
    return DLUMA_RESUME_DISPATCH;
}

/* The rail expands around its center, then the label fades in. */
#define DLUMA_HINT_OPEN_MS 360U
#define DLUMA_HINT_CLOSE_MS 240U
static inline float dluma_hint_reveal(uint64_t elapsed,int closing)
{
    unsigned duration=closing ? DLUMA_HINT_CLOSE_MS : DLUMA_HINT_OPEN_MS;
    float t=elapsed>=duration ? 1.0f : (float)elapsed/(float)duration;
    t=t*t*(3.0f-2.0f*t);
    return closing ? 1.0f-t : t;
}

static inline float dluma_hint_label_alpha(float reveal)
{
    return reveal<=0.72f ? 0.0f : (reveal-0.72f)/0.28f;
}

#endif
