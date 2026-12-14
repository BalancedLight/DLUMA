#include <windows.h>
#include <stdio.h>

static LONG dluma_atomic_compare_exchange(volatile LONG *state, LONG desired, LONG expected)
{
    return InterlockedCompareExchange(state, desired, expected);
}
#include "../src/dlw_sensor_close_handoff.h"

#define CHECK(x) do { if (!(x)) { printf("failed line %d\n", __LINE__); return 1; } } while (0)
int main(void)
{
    volatile LONG state = DLUMA_SENSOR_CLOSE_REQUESTED;
    CHECK(!dluma_sensor_close_take(&state, state, 0));
    CHECK(dluma_sensor_close_claim(&state));
    CHECK(!dluma_sensor_close_claim(&state));
    CHECK(!dluma_sensor_close_take(&state, state, 1));
    dluma_sensor_close_frame_exited(&state, -1);
    CHECK(state == DLUMA_SENSOR_CLOSE_REQUESTED);
    CHECK(dluma_sensor_close_claim(&state));
    dluma_sensor_close_frame_exited(&state, 1);
    CHECK(dluma_sensor_close_take(&state, DLUMA_SENSOR_CLOSE_FINISHED, 0));
    CHECK(!dluma_sensor_close_take(&state, DLUMA_SENSOR_CLOSE_FINISHED, 1));
    state = DLUMA_SENSOR_CLOSE_REQUESTED;
    CHECK(dluma_sensor_close_take(&state, state, 1));
    CHECK(!dluma_sensor_close_claim(&state));
    state = DLUMA_SENSOR_CLOSE_REQUESTED;
    CHECK(dluma_sensor_close_claim(&state));
    dluma_sensor_close_frame_exited(&state, 0);
    CHECK(state == DLUMA_SENSOR_CLOSE_REFUSED);
    CHECK(dluma_sensor_close_take(&state, state, 0));
    state = DLUMA_SENSOR_CLOSE_CLAIMED;
    InterlockedExchange(&state, DLUMA_SENSOR_CLOSE_CANCELLED);
    dluma_sensor_close_frame_exited(&state, 1);
    CHECK(state == DLUMA_SENSOR_CLOSE_CANCELLED);
    puts("sensor close handoff: ok");
    return 0;
}
