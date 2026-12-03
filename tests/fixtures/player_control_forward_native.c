/* Exercise the same borrowed-frame composition called by the Windows adapter. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../../src/game/dlw_player_vector_read.h"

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

static int check_reader(int position)
{
    Fixture f = {0};
    const DlumaPlayerVectorReadBackend b = {&f, &f, capture, current, control, forward,
        position ? dluma_player_position_vector_valid : dluma_player_forward_vector_valid};
    DlumaGameVec3 result = {0};
    unsigned mode;
    DlumaPlayerVectorReadStage stage = DLUMA_PLAYER_VECTOR_READ_CONTEXT;
    const DlumaPlayerVectorReadStage failed_stage[] = {
        DLUMA_PLAYER_VECTOR_READ_OK, DLUMA_PLAYER_VECTOR_READ_FRAME,
        DLUMA_PLAYER_VECTOR_READ_CONTROL, DLUMA_PLAYER_VECTOR_READ_RECHECK,
        DLUMA_PLAYER_VECTOR_READ_RECHECK, DLUMA_PLAYER_VECTOR_READ_RECHECK,
        DLUMA_PLAYER_VECTOR_READ_RECHECK, DLUMA_PLAYER_VECTOR_READ_RECHECK,
        DLUMA_PLAYER_VECTOR_READ_ACCESSOR, DLUMA_PLAYER_VECTOR_READ_RECHECK
    };
    f.frame.gamedll = 1;
    f.frame.gamedll_size = 4096;
    f.frame.player = &f.actor;
    f.frame.level = &f.level;
    f.frame.token = 7;
    f.generation = 27;
    f.direction.struct_size = sizeof(f.direction);
    f.direction.x = position ? 23.5f : 0.6f;
    f.direction.y = position ? -42.0f : -0.8f;
    f.direction.z = position ? 5.25f : 0.0f;

    CHECK(dluma_player_vector_read(&b,27,1,4096,&f.level,&result));
    f.frames = f.native_reads = f.current_calls = 0;
    CHECK(dluma_player_vector_read_detailed(&b,27,1,4096,&f.level,&result,&stage));
    CHECK(stage == DLUMA_PLAYER_VECTOR_READ_OK);
    CHECK(result.x == f.direction.x && result.y == f.direction.y && result.z == f.direction.z);
    CHECK(f.frames == 2 && f.native_reads == 1 && f.current_calls == 2);
    printf("PASS %s validated actor/frame and copied vector\n", position ? "position" : "forward");

    for (mode=1; mode<=9; ++mode) {
        f.scenario = mode;
        f.generation = 27;
        f.frames = f.native_reads = f.current_calls = 0;
        result.x = 99.0f;
        CHECK(!dluma_player_vector_read_detailed(&b,27,1,4096,&f.level,&result,&stage));
        CHECK(stage == failed_stage[mode]);
        CHECK(result.x == 99.0f);
        CHECK(f.native_reads == (mode>2 ? 1U : 0U));
        printf("PASS %s rejected changed or unavailable context %u\n",position ? "position" : "forward",mode);
    }
    f.scenario = 0;
    f.generation = 27;
    f.frames = f.native_reads = f.current_calls = 0;
    CHECK(!dluma_player_vector_read(&b,28,1,4096,&f.level,&result));
    CHECK(!dluma_player_vector_read(&b,27,2,4096,&f.level,&result));
    CHECK(!dluma_player_vector_read(&b,27,1,8192,&f.level,&result));
    CHECK(!dluma_player_vector_read(&b,27,1,4096,&f.replacement,&result));
    CHECK(f.native_reads == 0 && result.x == 99.0f);
    puts("PASS rejects stale generation and wrong initial image/level before native read");

    f.frame.token = 0;
    CHECK(!dluma_player_vector_read(&b,27,1,4096,&f.level,&result));
    CHECK(f.native_reads == 0 && result.x == 99.0f);
    f.frame.token = 7;
    puts("PASS requires authoritative frame token");

    f.direction.x = 0;
    f.direction.y = 0;
    f.direction.z = 0;
    if (position) {
        CHECK(dluma_player_vector_read(&b,27,1,4096,&f.level,&result));
        CHECK(result.x == 0 && result.y == 0 && result.z == 0);
        result.x = 99.0f;
    } else {
        CHECK(!dluma_player_vector_read_detailed(&b,27,1,4096,&f.level,&result,&stage));
        CHECK(stage == DLUMA_PLAYER_VECTOR_READ_VALUE);
    }
    f.direction.x = NAN;
    CHECK(!dluma_player_vector_read(&b,27,1,4096,&f.level,&result));
    f.direction.x = position ? -1000001.0f : 1.0f;
    f.direction.y = 1.0f;
    CHECK(!dluma_player_vector_read(&b,27,1,4096,&f.level,&result));
    f.direction.x = 1.0f;
    f.direction.y = 0;
    --f.direction.struct_size;
    CHECK(!dluma_player_vector_read(&b,27,1,4096,&f.level,&result));
    CHECK(result.x == 99.0f);
    puts(position ? "PASS position accepts origin; rejects range/nonfinite/size" :
        "PASS forward rejects zero, nonfinite, nonunit and wrong-sized copies");
    return 0;
}

int main(void)
{
    return check_reader(0) || check_reader(1);
}
