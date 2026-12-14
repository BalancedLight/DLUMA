#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "../src/core/dlw_boss_scheduler.c"
#include "../src/core/dlw_boss_scheduler_registry.c"

int main(void)
{
    DlumaBossCadence default_cadence, fast, slow, fixed, invalid;
    DlumaBossScheduler s = {0};
    DlumaBossSchedulerRegistry r = {0};
    DlumaBossChoice choice = DLUMA_BOSS_CHOICE_NONE;
    uint64_t token, a, b, c;

    assert(dluma_boss_cadence_parse(NULL, NULL, &default_cadence));
    assert(default_cadence.min_ms == 10000 && default_cadence.max_ms == 30000);
    assert(dluma_boss_cadence_parse("0.1", "3600.000", &fast));
    assert(fast.min_ms == 100 && fast.max_ms == 3600000);
    assert(dluma_boss_cadence_parse("0.225", "0.725", &fast));
    assert(fast.min_ms == 225 && fast.max_ms == 725);
    assert(dluma_boss_cadence_parse("8", "12.5", &slow));
    assert(slow.min_ms == 8000 && slow.max_ms == 12500);
    assert(dluma_boss_cadence_parse("1.25", "1.250", &fixed));
    assert(fixed.min_ms == 1250 && fixed.max_ms == 1250);
    puts("PASS decimal bounds and legacy defaults");
    {
        static const char *const bad_value[] = {
            "", "0", "0.099", "-6", "+6", "6.0000", "6.", ".6", "6e0",
            " 6", "6 ", "6x", "6,25", "nan", "INF", "00000", "3600.001",
            "3601", "999999999999999999999"
        };
        unsigned int i;
        for (i=0; i<sizeof(bad_value)/sizeof(*bad_value); ++i) {
            assert(!dluma_boss_cadence_parse(bad_value[i], "3600", &invalid));
            assert(invalid.min_ms == 0 && invalid.max_ms == 0);
            assert(!dluma_boss_cadence_parse("0.1", bad_value[i], &invalid));
        }
    }
    assert(!dluma_boss_cadence_parse("2", "1", &invalid));
    assert(!dluma_boss_cadence_parse("2", NULL, &invalid));
    assert(!dluma_boss_cadence_parse(NULL, "2", &invalid));
    assert(!dluma_boss_cadence_parse("1", "2", NULL));
    assert(dluma_boss_scheduler_start_cadenced(&s, 0, invalid, 0, &token)==DLUMA_BS_INVALID && !token);
    puts("PASS malformed, reversed and incomplete bounds");

    assert(dluma_boss_scheduler_start_cadenced(&s, 1000, fast, 500, &token)==DLUMA_BS_OK);
    assert(s.deadline_ms==1725);
    assert(dluma_boss_scheduler_tick(&s,token,1724,0,0,&choice)==DLUMA_BS_NOT_DUE && choice==DLUMA_BOSS_CHOICE_NONE);
    assert(dluma_boss_scheduler_tick(&s,token,1725,1,501,&choice)==DLUMA_BS_OK && choice==DLUMA_BOSS_CHOICE_CHATTER);
    assert(s.deadline_ms==1950);
    assert(dluma_boss_scheduler_tick(&s,token,1725,0,0,&choice)==DLUMA_BS_NOT_DUE);
    assert(dluma_boss_scheduler_tick(&s,token,91000,0,500,&choice)==DLUMA_BS_OK && choice==DLUMA_BOSS_CHOICE_FLASHBACK);
    assert(s.deadline_ms==91725);
    assert(dluma_boss_scheduler_tick(&s,token,91000,0,0,&choice)==DLUMA_BS_NOT_DUE);
    assert(dluma_boss_scheduler_reset(&s,token)==DLUMA_BS_OK);
    assert(dluma_boss_scheduler_tick(&s,token,91725,0,0,&choice)==DLUMA_BS_STALE);
    puts("PASS inclusive range for first/repeat, no backlog, reset");

    assert(dluma_boss_registry_start_cadenced(&r,7,0,fast,0,&a)==DLUMA_BS_OK);
    assert(dluma_boss_registry_start_cadenced(&r,8,0,slow,4500,&b)==DLUMA_BS_OK);
    assert(dluma_boss_registry_start_cadenced(&r,9,0,fixed,UINT32_MAX,&c)==DLUMA_BS_OK);
    assert(a < b && b < c);
    assert(dluma_boss_registry_tick(&r,7,a,225,0,0,&choice)==DLUMA_BS_OK);
    assert(dluma_boss_registry_tick(&r,8,b,12499,0,0,&choice)==DLUMA_BS_NOT_DUE);
    assert(dluma_boss_registry_tick(&r,9,c,1249,0,0,&choice)==DLUMA_BS_NOT_DUE);
    assert(dluma_boss_registry_tick(&r,9,c,1250,0,UINT32_MAX,&choice)==DLUMA_BS_OK);
    assert(dluma_boss_registry_tick(&r,9,c,2499,0,0,&choice)==DLUMA_BS_NOT_DUE);
    assert(dluma_boss_registry_tick(&r,9,c,2500,0,0,&choice)==DLUMA_BS_OK);
    assert(dluma_boss_registry_stop(&r,8,b)==DLUMA_BS_OK);
    assert(dluma_boss_registry_tick(&r,8,b,12500,0,0,&choice)==DLUMA_BS_STALE);
    assert(dluma_boss_registry_start(&r,8,12500,20000,&b)==DLUMA_BS_OK);
    assert(dluma_boss_registry_tick(&r,8,b,42499,0,0,&choice)==DLUMA_BS_NOT_DUE);
    assert(dluma_boss_registry_tick(&r,8,b,42500,1,20000,&choice)==DLUMA_BS_OK);
    assert(dluma_boss_registry_tick(&r,8,b,72499,0,0,&choice)==DLUMA_BS_NOT_DUE);
    assert(dluma_boss_registry_tick(&r,8,b,72500,0,20001,&choice)==DLUMA_BS_OK);
    assert(dluma_boss_registry_tick(&r,8,b,82499,0,0,&choice)==DLUMA_BS_NOT_DUE);
    assert(dluma_boss_registry_tick(&r,8,b,82500,0,0,&choice)==DLUMA_BS_OK);
    puts("PASS independent owner ranges, fixed intervals, legacy restart");

    assert(dluma_boss_scheduler_start_cadenced(&s,UINT64_MAX-100,fast,0,&token)==DLUMA_BS_EXHAUSTED && !token);
    assert(dluma_boss_scheduler_start_cadenced(&s,UINT64_MAX-225,fast,0,&token)==DLUMA_BS_OK);
    assert(dluma_boss_scheduler_tick(&s,token,UINT64_MAX,0,0,&choice)==DLUMA_BS_EXHAUSTED && choice==DLUMA_BOSS_CHOICE_NONE);
    puts("PASS monotonic deadline overflow retirement");
    return 0;
}
