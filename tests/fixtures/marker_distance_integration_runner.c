/* Use the compiled Lua helper with the named marker request/result shape. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct TestHost {
    const char* mode;
    uint32_t generation;
    uint64_t now;
    float player_x, player_y;
    unsigned player_reads, marker_reads, forward_reads, errors, bad_call;
    unsigned enters, exits, nearest_example, arrival_example, single_example;
    unsigned marker_fault, arrival_events, arrival_warnings, arrival_ok;
} TestHost;

typedef struct Case {
    const char* name;
    unsigned player_reads, marker_reads;
} Case;

enum { pause_unknown=0, running=1, paused=2 };

static uint64_t clock_ms(void* user) { return ((TestHost*)user)->now; }
static void log_text(void* user, const char* level, const char* message)
{
    TestHost* t = user;
    if (!strcmp(level,"error")) { ++t->errors; fprintf(stderr,"%s\n",message); }
    if (!strcmp(message,"edge:enter")) ++t->enters;
    if (!strcmp(message,"edge:exit")) ++t->exits;
    if (!strcmp(message,"Nearest marker: BridgeCheckpoint (2.00 world units)")) ++t->nearest_example;
    if (!strcmp(message,"Arrived at BridgeCheckpoint")) ++t->arrival_example;
    if (!strncmp(message,"arrival-result:",15)) ++t->arrival_events;
    if (!strncmp(message,"await_marker_arrival callback failed",36)) ++t->arrival_warnings;
    if (!strcmp(message,"arrival-fixture-ok")) ++t->arrival_ok;
    if (!strcmp(message,"Local player position: 2.00 0.00 0.00 (map 17)") ||
        !strcmp(message,"Finale arrival: 0.00 0.00 0.00") ||
        !strcmp(message,"Control forward: 0.000 0.000 1.000 (map 17)")) ++t->single_example;
}
static uint32_t no_caps(void* user) { return 0; }
static int no_cap(void* user, uint32_t id, uint32_t* configured, uint32_t* ready,
    char* status, uint32_t size, DlumaLua54Error* error) { return 0; }
static int no_config(void* user, const char* key, uint32_t* type, char* value,
    uint32_t cap, DlumaLua54Error* error) { return 0; }
static int no_module(void* user, const char* key, const char** bytes,
    size_t* size, void** token, DlumaLua54Error* error) { return 0; }
static void no_release(void* user, void* token) {}

static int fail(DlumaLua54Error* error, const char* code, unsigned retryable)
{
    strcpy(error->code,code);
    error->retryable=retryable;
    return 0;
}

static int invoke(void* user, uint32_t id, const void* q, uint32_t qn,
    void* r, uint32_t rn, DlumaLua54Error* error)
{
    TestHost* t=user;
    DlumaLua54Vec3* out=r;
    if (!q || !out || rn!=sizeof(*out) || !error || error->struct_size!=sizeof(*error))
        goto unexpected;
    out->struct_size=sizeof(*out);
    if (id==DLUMA_PRIVATE_LUA_PLAYER_POSITION) {
        ++t->player_reads;
        if (qn!=sizeof(uint32_t) || *(const uint32_t*)q!=t->generation) goto unexpected;
        if (!strcmp(t->mode,"player_wait")) return fail(error,"player_position_unavailable",1);
        out->x=t->player_x; out->y=t->player_y; out->z=0;
        return 1;
    }
    if (id==DLUMA_PRIVATE_LUA_PLAYER_CONTROL_FORWARD) {
        ++t->forward_reads;
        if (qn!=sizeof(uint32_t) || *(const uint32_t*)q!=t->generation) goto unexpected;
        out->x=0; out->y=0; out->z=1;
        return 1;
    }
    if (id==DLUMA_PRIVATE_LUA_WORLD_MARKER_POSITION) {
        const DlumaLua54MarkerPositionRequest* req=q;
        ++t->marker_reads;
        if (qn!=sizeof(*req) || req->map_generation!=t->generation || strcmp(req->expected_class,"ModelObject"))
            goto unexpected;
        if (!strcmp(t->mode,"ambiguity")) return fail(error,"ambiguous",0);
        if (!strcmp(t->mode,"index_wait")) return fail(error,"world_index_not_ready",1);
        if (!strcmp(t->mode,"stale")) return fail(error,"stale_map_generation",1);
        if (t->marker_fault==1) return fail(error,"not_found",1);
        if (t->marker_fault==2) return fail(error,"wrong_object_class",0);
        if (!strcmp(req->exact_name,"Missing")) return fail(error,"not_found",1);
        if (!strcmp(req->exact_name,"ArrivalNear")) {
            out->x=3; out->y=4; out->z=12;
        } else if (!strcmp(req->exact_name,"ArrivalTwin")) {
            out->x=-3; out->y=4; out->z=12;
        } else if (!strcmp(req->exact_name,"ArrivalFloor")) {
            out->x=3; out->y=4; out->z=4;
        } else if (!strcmp(req->exact_name,"ArrivalFar") || !strcmp(req->exact_name,"CourtyardCheckpoint")) {
            out->x=30; out->y=0; out->z=0;
        } else if (!strcmp(req->exact_name,"ArrivalFlat") || !strcmp(req->exact_name,"BridgeCheckpoint") ||
                   !strcmp(req->exact_name,"FinaleArrival")) {
            out->x=0; out->y=0; out->z=0;
        } else goto unexpected;
        return 1;
    }
unexpected:
    t->bad_call=1;
    return 0;
}

static int event(const DlumaLua54Api* api, void* script, TestHost* t, uint32_t kind,
    int state, unsigned elapsed)
{
    DlumaLua54Event e={0};
    t->now += elapsed;
    e.struct_size=sizeof(e);
    e.kind=kind;
    e.map_generation=t->generation;
    e.project=t->mode;
    e.map="SameNameMap";
    e.number=elapsed/1000.0;
    e.state=state;
    if (kind==DLUMA_LUA54_EVENT_KEY) e.name="119";
    return api->begin_pump(script) && api->dispatch(script,&e)>=0;
}

static int check_watch(const DlumaLua54Api* api, void* script, TestHost* t)
{
    unsigned before_pause;
#define EVENT(k) if (!event(api,script,t,(k),0,0)) return 0
#define TICK(state, ms) if (!event(api,script,t,DLUMA_LUA54_EVENT_UPDATE,(state),(ms))) return 0
    EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
    t->player_x=8;
    TICK(running,100); TICK(running,100);
    if (t->enters || t->exits) return 0;
    t->player_x=2;
    TICK(running,100);
    if (t->enters!=1 || t->exits!=0) return 0;
    before_pause=t->marker_reads;
    t->player_x=8;
    TICK(paused,10000); TICK(pause_unknown,10000);
    if (t->marker_reads!=before_pause || t->exits) return 0;
    t->player_x=3;
    TICK(running,100); TICK(running,100);
    if (t->marker_reads!=before_pause+1 || t->exits) return 0;
    t->player_x=7;
    TICK(running,100);
    if (t->enters!=1 || t->exits!=1) return 0;
    EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
    before_pause=t->marker_reads;
    TICK(running,1000);
    if (t->marker_reads!=before_pause) return 0;
    ++t->generation;
    t->player_x=2;
    EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
    TICK(running,100); TICK(running,100);
    if (t->enters!=2 || t->exits!=1) return 0;
    EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
    return t->enters==2 && t->exits==1;
#undef TICK
#undef EVENT
}

static int check_arrival(const DlumaLua54Api* api, void* script, TestHost* t)
{
    const char* mode=t->mode;
    unsigned before;
#define EVENT(k) do { if (!event(api,script,t,(k),0,0)) return 0; } while (0)
#define TICK(state, ms) do { if (!event(api,script,t,DLUMA_LUA54_EVENT_UPDATE,(state),(ms))) return 0; } while (0)
    t->player_x=strcmp(mode,"arrival_inside") ? 8.0f : 0.0f;
    if (!strcmp(mode,"arrival_initial_missing")) t->marker_fault=1;
    EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
    if (!strcmp(mode,"arrival_cancelled")) {
        EVENT(DLUMA_LUA54_EVENT_KEY);
        t->player_x=0;
    } else if (!strcmp(mode,"arrival_success")) {
        t->player_x=0; t->player_y=3;
        TICK(running,100); TICK(running,100);
        if (t->arrival_events || t->marker_reads!=2) return 0;
        before=t->marker_reads;
        t->player_x=2; t->player_y=1; /* Both arrival boundaries are inclusive. */
        TICK(paused,10000); TICK(pause_unknown,10000);
        if (t->marker_reads!=before || t->arrival_events) return 0;
        TICK(running,100);
        if (t->marker_reads!=before || t->arrival_events) return 0;
        t->marker_fault=1;
        TICK(running,100);
        if (t->arrival_events || t->marker_reads!=before+1) return 0;
        t->marker_fault=0;
        TICK(running,100);
        if (t->arrival_events!=1) return 0;
    } else if (!strcmp(mode,"arrival_timeout") || !strcmp(mode,"arrival_deadline") ||
               !strcmp(mode,"arrival_unavailable")) {
        t->player_x=0; t->player_y=3;
        if (!strcmp(mode,"arrival_unavailable")) t->marker_fault=1;
        TICK(running,100); TICK(running,200);
        if (t->arrival_events || t->marker_reads!=2) return 0;
        if (!strcmp(mode,"arrival_deadline")) t->player_y=0;
        TICK(running,100);
        if (t->arrival_events!=1) return 0;
    } else if (!strcmp(mode,"arrival_failed")) {
        t->marker_fault=2;
        TICK(running,100); TICK(running,200);
        if (t->arrival_events!=1) return 0;
    } else if (!strcmp(mode,"arrival_same_tick") || !strcmp(mode,"arrival_callback_error")) {
        t->player_x=0;
        TICK(running,100); TICK(running,200);
        if (t->arrival_events!=1) return 0;
    } else if (!strcmp(mode,"arrival_reload") || !strcmp(mode,"arrival_same_generation")) {
        unsigned generation=t->generation;
        TICK(running,100);
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
        t->player_x=0;
        TICK(running,250); TICK(running,250); TICK(running,250);
        if (t->arrival_events || t->marker_reads!=1) return 0;
        t->generation=generation+(unsigned)!strcmp(mode,"arrival_reload");
        t->player_x=8;
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        t->player_x=0;
        TICK(running,100); TICK(running,200);
        if (t->arrival_events!=1) return 0;
    }
    before=t->marker_reads;
    TICK(running,250); TICK(running,250); TICK(running,250); TICK(running,250);
    if (before!=t->marker_reads) return 0;
    EVENT(DLUMA_LUA54_EVENT_KEY);
    if (!strcmp(mode,"arrival_cancelled")) return t->arrival_ok==2 && !t->arrival_warnings;
    return t->arrival_ok==1 &&
        t->arrival_warnings==(unsigned)(!strcmp(mode,"arrival_callback_error"));
#undef TICK
#undef EVENT
}

static int run(const DlumaLua54Api* api, const char* src, size_t length, const Case* sample)
{
    TestHost t={0};
    DlumaLua54ScriptConfig c={0};
    void* script;
    int ok;
    const char* mode=sample->name;
    t.mode=mode; t.generation=17;
    c.struct_size=sizeof(c);
    c.scope=DLUMA_LUA54_SCOPE_PROJECT;
    c.map_generation=t.generation;
    if (strcmp(mode,"arrival_game_denied")) c.approved_permissions=DLUMA_LUA54_PERMISSION_GAME_READ;
    if (!strcmp(mode,"arrival_quota")) c.max_timers=1;
    if (strcmp(mode,"denied_player")) c.approved_permissions|=DLUMA_LUA54_PERMISSION_PLAYER_READ;
    if (strcmp(mode,"denied_world")) c.approved_permissions|=DLUMA_LUA54_PERMISSION_WORLD_QUERY;
    c.owner_id=5; c.source_fingerprint=6;
    c.instruction_limit=200000; c.memory_limit_bytes=512U*1024U; c.wall_clock_limit_ms=100;
    c.id="test.world.marker_distance"; c.name="Marker integration fixture"; c.version="1.0.0";
    c.permissions="game.read,player.read,world.query"; c.file_path="marker_distance_integration.lua";
    c.project=mode; c.map=strcmp(mode,"no_map") ? "SameNameMap" : ""; c.workshop_id="";
    c.loader_version="0.6.0pre"; c.is_player=1;
    c.host_user=&t; c.host.struct_size=sizeof(c.host);
    c.host.clock_ms=clock_ms; c.host.log=log_text; c.host.capabilities=no_caps;
    c.host.capability_query=no_cap; c.host.config_get=no_config;
    c.host.module_load=no_module; c.host.module_release=no_release; c.host.api_invoke=invoke;
    script=api->create_script(&c);
    if (!script) return 0;
    ok=api->load_script(script,src,length);
    if (ok && !strcmp(mode,"reload")) {
        ok=event(api,script,&t,DLUMA_LUA54_EVENT_MAP_LOAD,0,0) &&
            event(api,script,&t,DLUMA_LUA54_EVENT_MAP_UNLOAD,0,0);
        ++t.generation;
        t.player_x=3; t.player_y=4;
        ok=ok && event(api,script,&t,DLUMA_LUA54_EVENT_MAP_LOAD,0,0);
    } else if (ok && !strcmp(mode,"watch")) {
        ok=check_watch(api,script,&t);
    } else if (ok && !strncmp(mode,"arrival_",8)) {
        ok=check_arrival(api,script,&t);
    } else if (ok && strstr(mode,"example")) {
        t.player_x=2;
        ok=event(api,script,&t,DLUMA_LUA54_EVENT_MAP_LOAD,0,0) &&
            event(api,script,&t,DLUMA_LUA54_EVENT_UPDATE,running,250) &&
            event(api,script,&t,DLUMA_LUA54_EVENT_UPDATE,running,250) &&
            event(api,script,&t,DLUMA_LUA54_EVENT_UPDATE,running,250) &&
            event(api,script,&t,DLUMA_LUA54_EVENT_MAP_UNLOAD,0,0);
        if (!strcmp(mode,"example")) ok=ok && t.nearest_example==1 && t.arrival_example==1;
        else ok=ok && t.single_example==1;
    }
    api->destroy_script(script);
    if (!ok || t.bad_call || t.errors || t.player_reads!=sample->player_reads || t.marker_reads!=sample->marker_reads ||
        t.forward_reads!=(unsigned)(!strcmp(mode,"forward_example"))) {
        fprintf(stderr,"%s: player %u expected %u, marker %u expected %u, errors %u, invalid calls %u; edges %u/%u, example %u/%u\n",
            mode,t.player_reads,sample->player_reads,t.marker_reads,sample->marker_reads,t.errors,t.bad_call,
            t.enters,t.exits,t.nearest_example,t.arrival_example);
        return 0;
    }
    printf("PASS integrated-marker %s\n",mode);
    return 1;
}

static size_t read_fixture(const char* filename, char* out, size_t size)
{
    FILE* fixture=fopen(filename,"rb");
    size_t n;
    if (!fixture) return 0;
    n=fread(out,1,size,fixture);
    if (n==size || !feof(fixture) || ferror(fixture)) n=0;
    fclose(fixture);
    return n;
}

int main(int argc, char** argv)
{
    static const Case cases[]={
        {"distance",1,1}, {"nearest",1,3}, {"tie",1,2}, {"empty",1,1},
        {"ambiguity",1,1}, {"player_wait",1,0}, {"index_wait",1,1}, {"stale",1,1},
        {"no_map",0,0}, {"denied_world",1,0}, {"denied_player",0,0},
        {"floor",3,3}, {"proximity_missing",1,1}, {"reload",2,2}, {"watch",5,5}
    };
    static const Case examples[]={
        {"example",2,3}, {"position_example",1,0}, {"marker_example",0,1}, {"forward_example",0,0}
    };
    static const Case arrivals[]={
        {"arrival_success",4,4}, {"arrival_inside",1,1}, {"arrival_invalid",0,0},
        {"arrival_initial_missing",1,1}, {"arrival_quota",1,1}, {"arrival_game_denied",1,1},
        {"arrival_timeout",3,3}, {"arrival_deadline",3,3}, {"arrival_unavailable",3,3},
        {"arrival_failed",2,2}, {"arrival_same_tick",2,2}, {"arrival_callback_error",2,2},
        {"arrival_cancelled",1,1}, {"arrival_reload",3,3}, {"arrival_same_generation",3,3}
    };
    DlumaLua54Api api={0};
    char src[8192];
    size_t length,i;
    if ((argc!=6 && argc!=7) || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION,&api,sizeof(api))) return 2;
    length=read_fixture(argv[1],src,sizeof(src)); if (!length) return 2;
    for (i=0;i<sizeof(cases)/sizeof(*cases);++i)
        if (!run(&api,src,length,&cases[i])) return 1;
    for (i=0;i<sizeof(examples)/sizeof(*examples);++i) {
        length=read_fixture(argv[2+i],src,sizeof(src)); if (!length) return 2;
        if (!run(&api,src,length,&examples[i])) return 1;
    }
    if (argc==7) {
        length=read_fixture(argv[6],src,sizeof(src)); if (!length) return 2;
        for (i=0;i<sizeof(arrivals)/sizeof(*arrivals);++i)
            if (!run(&api,src,length,&arrivals[i])) return 1;
    }
    return 0;
}
