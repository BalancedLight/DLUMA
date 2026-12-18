#include "core/dlw_pause_warning.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    DlumaPauseWarning timer = {0};
    const uint64_t t = UINT64_C(5000000000);
#define STEP(ms, gen, open, dev, pressed) \
    dluma_pause_warning_step(&timer,t+(ms),gen,open,dev,pressed)
    assert(STEP(0,0,1,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(100000,0,1,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(100001,1,1,1,0) == DLUMA_PAUSE_NONE);
    assert(STEP(200001,1,1,1,0) == DLUMA_PAUSE_NONE);
    assert(STEP(200002,1,1,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(230001,1,1,0,1) == DLUMA_PAUSE_NONE);
    assert(STEP(230002,1,1,0,0) == DLUMA_PAUSE_SHOW);
    assert(STEP(244000,1,1,0,0) == DLUMA_PAUSE_SHOW);
    dluma_pause_warning_shown(&timer,t+244000);
    assert(STEP(253999,1,1,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(254000,1,1,0,0) == DLUMA_PAUSE_RESUME);
    assert(STEP(254001,1,1,0,1) == DLUMA_PAUSE_NONE);
    assert(STEP(254002,1,0,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(254003,1,1,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(284003,1,1,0,0) == DLUMA_PAUSE_SHOW);
    dluma_pause_warning_shown(&timer,t+284003);
    assert(STEP(284004,1,1,0,1) == DLUMA_PAUSE_RESUME);
    assert(STEP(285000,1,0,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(286000,1,1,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(306000,1,0,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(320000,1,1,0,0) == DLUMA_PAUSE_NONE);
    assert(STEP(350000,1,1,0,0) == DLUMA_PAUSE_SHOW);
    dluma_pause_warning_shown(&timer,t+350000);
    assert(STEP(351000,2,1,0,1) == DLUMA_PAUSE_CANCEL);
    assert(STEP(381000,2,1,0,0) == DLUMA_PAUSE_SHOW);
    dluma_pause_warning_shown(&timer,t+381000);
    assert(STEP(381001,2,1,1,0) == DLUMA_PAUSE_CANCEL);
    assert(STEP(481000,2,1,1,1) == DLUMA_PAUSE_NONE);
    assert(dluma_inventory_warning_step(&timer,t+500000,3,1,0,0,0)==DLUMA_PAUSE_NONE);
    assert(dluma_inventory_warning_step(&timer,t+529999,3,1,0,1,0)==DLUMA_PAUSE_NONE);
    assert(dluma_inventory_warning_step(&timer,t+559998,3,1,0,0,0)==DLUMA_PAUSE_NONE);
    assert(dluma_inventory_warning_step(&timer,t+559999,3,1,0,0,0)==DLUMA_PAUSE_SHOW);
    dluma_pause_warning_shown(&timer,t+559999);
    assert(dluma_inventory_warning_step(&timer,t+560000,3,1,0,1,0)==DLUMA_PAUSE_NONE);
    assert(dluma_inventory_warning_step(&timer,t+560001,3,1,0,1,1)==DLUMA_PAUSE_RESUME);
    assert(dluma_inventory_warning_step(&timer,t+575000,3,1,0,0,0)==DLUMA_PAUSE_NONE);
    assert(dluma_inventory_warning_step(&timer,t+580000,3,0,0,0,0)==DLUMA_PAUSE_NONE);
    {
        DlumaResumeRequest r={0};
        dluma_resume_queue(&r,3,t);
        assert(dluma_resume_step(&r,t+174,3,1,1)==DLUMA_RESUME_WAIT);
        assert(dluma_resume_step(&r,t+175,3,1,0)==DLUMA_RESUME_WAIT);
        assert(dluma_resume_step(&r,t+190,3,1,1)==DLUMA_RESUME_DISPATCH);
        assert(dluma_resume_step(&r,t+191,3,1,1)==DLUMA_RESUME_WAIT);
        assert(dluma_resume_step(&r,t+690,3,1,1)==DLUMA_RESUME_DISPATCH);
        assert(dluma_resume_step(&r,t+691,3,0,1)==DLUMA_RESUME_LEFT);
        assert(!r.generation);
        dluma_resume_queue(&r,3,t);
        assert(dluma_resume_step(&r,t+1000,4,1,1)==DLUMA_RESUME_WAIT && !r.generation);
        dluma_resume_queue(&r,3,t);
        assert(dluma_resume_step(&r,t+5000,3,1,1)==DLUMA_RESUME_EXPIRED);
        assert(dluma_hint_reveal(0,0)==0 && dluma_hint_reveal(0,1)==1);
        assert(dluma_hint_reveal(DLUMA_HINT_OPEN_MS,0)==1);
        assert(dluma_hint_reveal(DLUMA_HINT_CLOSE_MS,1)==0);
        for (unsigned i=1;i<=DLUMA_HINT_OPEN_MS;++i) {
            assert(dluma_hint_reveal(i-1,0)<=dluma_hint_reveal(i,0));
            assert(dluma_hint_reveal(i-1,1)>=dluma_hint_reveal(i,1));
        }
        assert(dluma_hint_label_alpha(0.7f)==0 && dluma_hint_label_alpha(1.0f)>0.99f);
    }
    puts("Menu exit verification, bounded retries and hint animation passed.");
    puts("Pause warning time, resume, dismissal, generation and Developer Mode checks passed.");
    return 0;
}
