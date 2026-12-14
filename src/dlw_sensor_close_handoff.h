#ifndef DLW_SENSOR_CLOSE_HANDOFF_H
#define DLW_SENSOR_CLOSE_HANDOFF_H

#define DLUMA_SENSOR_CLOSE_IDLE 0L
#define DLUMA_SENSOR_CLOSE_REQUESTED 1L
#define DLUMA_SENSOR_CLOSE_CLAIMED 2L
#define DLUMA_SENSOR_CLOSE_FINISHED 3L
#define DLUMA_SENSOR_CLOSE_CANCELLED 4L
#define DLUMA_SENSOR_CLOSE_REFUSED 5L

/* Caller supplies an atomic compare-exchange with the Windows argument order. */
static int dluma_sensor_close_claim(volatile LONG *state)
{
    return dluma_atomic_compare_exchange(state, DLUMA_SENSOR_CLOSE_CLAIMED,
        DLUMA_SENSOR_CLOSE_REQUESTED) == DLUMA_SENSOR_CLOSE_REQUESTED;
}

static void dluma_sensor_close_frame_exited(volatile LONG *state, int drained)
{
    (void)dluma_atomic_compare_exchange(state,
        drained < 0 ? DLUMA_SENSOR_CLOSE_REQUESTED :
            drained ? DLUMA_SENSOR_CLOSE_FINISHED : DLUMA_SENSOR_CLOSE_REFUSED,
        DLUMA_SENSOR_CLOSE_CLAIMED);
}

/* Only an unclaimed request may expire. A claimed frame must leave first. */
static int dluma_sensor_close_take(volatile LONG *state, LONG observed, int expired)
{
    if (observed != DLUMA_SENSOR_CLOSE_FINISHED &&
        observed != DLUMA_SENSOR_CLOSE_REFUSED &&
        !(observed == DLUMA_SENSOR_CLOSE_REQUESTED && expired)) return 0;
    return dluma_atomic_compare_exchange(state, DLUMA_SENSOR_CLOSE_CANCELLED,
        observed) == observed;
}

#endif
