/* Exercise the same borrowed-frame composition called by the Windows adapter. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../../src/game/dlw_player_control_forward.h"

typedef struct Fixture {
    DlumaPlayerActorFrame frame;
    uint32_t generation;
    DlumaGameVec3 direction;
    unsigned frames, native_reads, current_calls, scenario;
    int actor, control, level, replacement;
} Fixture;

static int capture(void* user, DlumaPlayerActorFrame* out)
{
    Fixture* f = user;
    ++f->frames;
    *out = f->frame;
    if (f->scenario == 1) return 0;
    if (f->frames == 2) {
        if (f->scenario == 3) out->player = &f->replacement;
        if (f->scenario == 4) out->level = &f->replacement;
        if (f->scenario == 5) ++out->token;
        if (f->scenario == 6) ++out->gamedll;
        if (f->scenario == 7) ++out->gamedll_size;
    }
    return 1;
}

static int current(void* user, uint32_t generation, void* level)
{
    Fixture* f = user;
    ++f->current_calls;
    return generation == f->generation && level == &f->level;
}

static void* control(void* user, void* object)
{
    Fixture* f = user;
    return object == &f->actor && f->scenario != 2 ? &f->control : NULL;
}

static int forward(void* user, void* receiver, DlumaGameVec3* out)
{
    Fixture* f = user;
    ++f->native_reads;
    if (receiver != &f->control || f->scenario == 8) return 0;
    if (f->scenario == 9) ++f->generation;
    *out = f->direction;
    return 1;
}

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %u: %s\n",__LINE__,#x); return 1; } } while (0)

int main(void)
{
    Fixture f = {0};
    const DlumaPlayerControlForwardBackend b = {&f, &f, capture, current, control, forward};
    DlumaGameVec3 result = {0};
    unsigned mode;
    f.frame.gamedll = 1;
    f.frame.gamedll_size = 4096;
    f.frame.player = &f.actor;
    f.frame.level = &f.level;
    f.frame.token = 7;
    f.generation = 27;
    f.direction.struct_size = sizeof(f.direction);
    f.direction.x = 0.6f;
    f.direction.y = -0.8f;

    CHECK(dluma_player_control_forward_read(&b,27,1,4096,&f.level,&result));
    CHECK(result.x == 0.6f && result.y == -0.8f && result.z == 0);
    CHECK(f.frames == 2 && f.native_reads == 1 && f.current_calls == 2);
    puts("PASS validated actor/frame, copied unit vector");

    for (mode=1; mode<=9; ++mode) {
        f.scenario = mode;
        f.generation = 27;
        f.frames = f.native_reads = f.current_calls = 0;
        result.x = 99.0f;
        CHECK(!dluma_player_control_forward_read(&b,27,1,4096,&f.level,&result));
        CHECK(result.x == 99.0f);
        CHECK(f.native_reads == (mode>2 ? 1U : 0U));
        printf("PASS rejected changed or unavailable context %u\n",mode);
    }
    f.scenario = 0;
    f.generation = 27;
    f.frames = f.native_reads = f.current_calls = 0;
    CHECK(!dluma_player_control_forward_read(&b,28,1,4096,&f.level,&result));
    CHECK(!dluma_player_control_forward_read(&b,27,2,4096,&f.level,&result));
    CHECK(!dluma_player_control_forward_read(&b,27,1,8192,&f.level,&result));
    CHECK(!dluma_player_control_forward_read(&b,27,1,4096,&f.replacement,&result));
    CHECK(f.native_reads == 0 && result.x == 99.0f);
    puts("PASS rejects stale generation and wrong initial image/level before native read");

    f.frame.token = 0;
    CHECK(!dluma_player_control_forward_read(&b,27,1,4096,&f.level,&result));
    CHECK(f.native_reads == 0 && result.x == 99.0f);
    f.frame.token = 7;
    puts("PASS requires authoritative frame token");

    f.direction.x = 0;
    f.direction.y = 0;
    CHECK(!dluma_player_control_forward_read(&b,27,1,4096,&f.level,&result));
    f.direction.x = NAN;
    CHECK(!dluma_player_control_forward_read(&b,27,1,4096,&f.level,&result));
    f.direction.x = 1.0f;
    f.direction.y = 1.0f;
    CHECK(!dluma_player_control_forward_read(&b,27,1,4096,&f.level,&result));
    f.direction.y = 0;
    --f.direction.struct_size;
    CHECK(!dluma_player_control_forward_read(&b,27,1,4096,&f.level,&result));
    CHECK(result.x == 99.0f);
    puts("PASS rejects zero, nonfinite, nonunit and wrong-sized copies");
    return 0;
}
