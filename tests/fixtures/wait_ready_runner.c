/* Drives real Lua timers and API lifecycle events under a manual clock. */
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct Fixture {
    uint64_t now;
    uint32_t generation;
    const char* mode;
    int verified, errors, expected_budget_errors;
} Fixture;

static int budget_reload(const char* mode)
{
    return !strcmp(mode,"reload_budget_timer") || !strcmp(mode,"reload_budget_callback");
}

static uint64_t clock_ms(void* u) { return ((Fixture*)u)->now; }
static void log_text(void* u, const char* level, const char* msg)
{
    Fixture* f = u;

    if (!strcmp(level,"error")) {
        fprintf(stderr,"%s\n",msg);
        if (budget_reload(f->mode) && strstr(msg,"aggregate pump instruction budget exceeded"))
            ++f->expected_budget_errors;
        else
            ++f->errors;
    }
    if (!strcmp(msg,"fixture-ok")) f->verified=1;
}
static uint32_t caps(void* u) { return DLUMA_LUA54_CAP_LUA_RUNTIME; }
static int no_cap(void* u, uint32_t id, uint32_t* c, uint32_t* r,
                  char* s, uint32_t size, DlumaLua54Error* e) { return 0; }
static int no_api(void* u, uint32_t id, const void* q, uint32_t qn,
                  void* r, uint32_t rn, DlumaLua54Error* e) { return 0; }
static int no_config(void* u, const char* k, uint32_t* t, char* v,
                     uint32_t cap, DlumaLua54Error* e) { return 0; }
static int no_module(void* u, const char* k, const char** s,
                     size_t* n, void** token, DlumaLua54Error* e) { return 0; }
static void no_release(void* u, void* token) {}

static void dispatch_no_reset(const DlumaLua54Api* api, void* script, Fixture* f, uint32_t kind)
{
    DlumaLua54Event event = {0};
    event.struct_size=sizeof(event);
    event.kind=kind;
    event.map_generation=f->generation;
    event.project=f->mode;
    event.map="SameRoom";
    (void)api->dispatch(script,&event);
}

static void dispatch(const DlumaLua54Api* api, void* script, Fixture* f, uint32_t kind)
{
    (void)api->begin_pump(script);
    dispatch_no_reset(api,script,f,kind);
}

static int run(const DlumaLua54Api* api, const char* source, size_t length, const char* mode)
{
    const uint64_t ticks[]={1050,1100,1200,1300,1400,1500,2200};
    const uint64_t hitch_ticks[]={1100,1900,2000,2200};
    Fixture f={1000,17,mode,0,0,0};
    DlumaLua54ScriptConfig c={0};
    DlumaLua54Status status={0};
    void* script;
    int ok;
    size_t i;
    c.struct_size=sizeof(c);
    c.scope=DLUMA_LUA54_SCOPE_PROJECT;
    c.map_generation=f.generation;
    c.capabilities=caps(NULL);
    c.owner_id=123;
    c.source_fingerprint=456;
    c.instruction_limit=budget_reload(mode) ? 10000 : 200000;
    c.memory_limit_bytes=512*1024;
    c.wall_clock_limit_ms=100;
    c.max_callbacks=!strcmp(mode,"reload_budget_callback") ? 8 :
        !strcmp(mode,"callback_limit") ? 2 : !strcmp(mode,"cancel") ? 3 :
        !strcmp(mode,"cancel_during_probe") ? 4 : 10;
    c.max_timers=(!strcmp(mode,"reload_budget_timer") || !strcmp(mode,"reload_normal") ||
        !strcmp(mode,"timer_limit") || !strcmp(mode,"callback_limit")) ? 1 :
        !strcmp(mode,"cancel_during_probe") ? 2 : 10;
    c.id="test.wait.ready";
    c.name="Wait-ready regression";
    c.version="1.0.0";
    c.permissions="";
    c.file_path="wait_ready.lua";
    c.project=mode;
    c.map="SameRoom";
    c.workshop_id="";
    c.loader_version="0.6.0pre";
    c.is_player=1;
    c.host_user=&f;
    c.host.struct_size=sizeof(c.host);
    c.host.clock_ms=clock_ms;
    c.host.log=log_text;
    c.host.capabilities=caps;
    c.host.capability_query=no_cap;
    c.host.api_invoke=no_api;
    c.host.config_get=no_config;
    c.host.module_load=no_module;
    c.host.module_release=no_release;
    script=api->create_script(&c);
    if (!script) return 0;
    ok=api->load_script(script,source,length);
    if (ok) {
        dispatch(api,script,&f,DLUMA_LUA54_EVENT_LOAD);
        dispatch(api,script,&f,DLUMA_LUA54_EVENT_MAP_LOAD);
        if (budget_reload(mode)) {
            f.now=1050;
            dispatch(api,script,&f,DLUMA_LUA54_EVENT_MAP_UNLOAD);
            ++f.generation;
            dispatch_no_reset(api,script,&f,DLUMA_LUA54_EVENT_MAP_LOAD);
            dispatch_no_reset(api,script,&f,DLUMA_LUA54_EVENT_UPDATE);
            for (i=0; i<sizeof(ticks)/sizeof(ticks[0]); ++i) {
                if (ticks[i]<=f.now) continue;
                f.now=ticks[i];
                dispatch(api,script,&f,DLUMA_LUA54_EVENT_UPDATE);
            }
        } else if (!strcmp(mode,"reload_normal")) {
            f.now=1100;
            dispatch(api,script,&f,DLUMA_LUA54_EVENT_UPDATE);
            f.now=1150;
            dispatch(api,script,&f,DLUMA_LUA54_EVENT_MAP_UNLOAD);
            ++f.generation;
            dispatch_no_reset(api,script,&f,DLUMA_LUA54_EVENT_MAP_LOAD);
            dispatch_no_reset(api,script,&f,DLUMA_LUA54_EVENT_UPDATE);
            for (i=0; i<sizeof(ticks)/sizeof(ticks[0]); ++i) {
                if (ticks[i]<=f.now) continue;
                f.now=ticks[i];
                dispatch(api,script,&f,DLUMA_LUA54_EVENT_UPDATE);
            }
        } else if (!strcmp(mode,"hitch")) {
            for (i=0; i<sizeof(hitch_ticks)/sizeof(hitch_ticks[0]); ++i) {
                f.now=hitch_ticks[i];
                dispatch(api,script,&f,DLUMA_LUA54_EVENT_UPDATE);
            }
        } else {
            for (i=0; i<sizeof(ticks)/sizeof(ticks[0]); ++i) {
                f.now=ticks[i];
                dispatch(api,script,&f,DLUMA_LUA54_EVENT_UPDATE);
                if (f.now==1100) {
                    if (!strcmp(mode,"unload"))
                        dispatch(api,script,&f,DLUMA_LUA54_EVENT_MAP_UNLOAD);
                    else if (!strcmp(mode,"generation")) ++f.generation;
                }
            }
        }
    }
    ok=ok && f.verified && !f.errors &&
        f.expected_budget_errors==(budget_reload(mode) ? 1 : 0);
    if (!ok) {
        status.struct_size=sizeof(status);
        if (api->get_status(script,&status)) fprintf(stderr,"%s: %s\n",mode,status.last_error);
    }
    api->destroy_script(script);
    if (ok) printf("PASS %s\n",mode);
    return ok;
}

int main(int argc, char** argv)
{
    DlumaLua54Api api={0};
    static const char* const modes[]={
        "ready","hitch","timeout","terminal","throws","cancel","unload","generation",
        "invalid","callback_limit","timer_limit","legacy","reload_budget_timer",
        "reload_budget_callback","reload_normal","cancel_during_probe"
    };
    FILE* fixture;
    char source[16384];
    size_t length,i;
    int ok;
    if (argc!=2 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION,&api,sizeof(api))) return 2;
    fixture=fopen(argv[1],"rb");
    if (!fixture) return 2;
    length=fread(source,1,sizeof(source),fixture);
    ok=length<sizeof(source) && feof(fixture) && !ferror(fixture);
    fclose(fixture);
    if (!ok) return 2;
    for (i=0;i<sizeof(modes)/sizeof(modes[0]);++i) if (!run(&api,source,length,modes[i])) return 1;
    return 0;
}
