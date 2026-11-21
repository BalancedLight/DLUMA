#ifndef DLW_RESTART_EXIT_H
#define DLW_RESTART_EXIT_H
#include <stdint.h>

/* UI-thread only. Address tokens are compared with newly resolved objects
 * and are never used to dereference a previously borrowed object. */
typedef struct DlumaRestartReturn {
 unsigned long long owner_generation;
 uintptr_t level_token;
 uintptr_t owner_token;
 int owner_screen_id;
 int settings_screen_id;
} DlumaRestartReturn;

typedef struct DlumaRestartExit {
 DlumaRestartReturn destination;
 unsigned long long owner_generation;
 unsigned long long queued_ms;
 unsigned int queued_frame;
 unsigned int revision;
 unsigned char queued;
} DlumaRestartExit;
static void dluma_restart_exit_queue(DlumaRestartExit *q,
 unsigned long long generation, unsigned int frame, unsigned int revision)
{
 q->owner_generation=generation;q->queued_frame=frame;q->revision=revision;q->queued=1;
}
/* Call on the next positively established UI owner. Defer through child
 * screens/modals and asynchronous ShowNextUI. A changed owner cancels, never
 * shows a stale notice on a different map. Returning 1 does not acknowledge
 * pending configuration: caller clears queued only once presentation succeeds. */
static int dluma_restart_exit_ready(DlumaRestartExit *q,
 unsigned long long generation, unsigned int frame, int pending,
 int destination_ready, int nested_or_modal)
{
 if(!q || !q->queued) return 0;
 if(q->owner_generation!=generation || !pending) {q->queued=0;return 0;}
 if(frame==q->queued_frame || !destination_ready || nested_or_modal) return 0;
 return 1;
}
#endif
