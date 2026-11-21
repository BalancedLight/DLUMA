#define DLUMA_BOSS_FACTORY_LATE_TEST 1
#include "boss_actions_loader_fake_harness.c"

int main(void)
{
    void *cells[3];
    unsigned int i;
    /* Ordinary availability is independent of private project consent, but
     * never independent of successful exact-profile receiver installation. */
    assert(g_dluma_boss_periodic_reviewed);
    assert(!dluma_boss_periodic_available());
    for (i = 0; i < 3; ++i) {
        cells[i] = (void *)g_dluma_boss_route_hooks[i];
        g_dluma_boss_route.binding.cells[i] = &cells[i];
    }
    g_dluma_boss_route.ready = 1;
    assert(dluma_boss_periodic_available());
    g_dluma_boss.stopping = 1;
    assert(!dluma_boss_periodic_available());
    g_dluma_boss.stopping = 0;
    g_dluma_boss_route.stopping = 1;
    assert(!dluma_boss_periodic_available());
    g_dluma_boss_route.stopping = 0;
    assert(dluma_boss_periodic_available());
    cells[1] = NULL;
    assert(!dluma_boss_periodic_available());
    cells[1] = (void *)g_dluma_boss_route_hooks[1];
    g_dluma_boss_route.stopping = 0;
    assert(dluma_boss_periodic_available());
    g_dluma_boss_route.ready = 0;
    assert(!dluma_boss_periodic_available());
    /* An arbitrary host cannot enter the native route through the new gate. */
    assert(!dluma_boss_periodic_native_start(GetModuleHandleW(NULL)));
    puts("PASS: boss ordinary periodic availability");
    return 0;
}
