/* The production Lua helper runs against controlled host times, UPDATE
 * samples and lifecycle notifications; no game or native host required. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);
enum { unknown=0, running=1, paused=2 };

typedef struct Fixture {
    const char* mode;
    const char* map;
    uint32_t generation;
    uint64_t now;
    int ok, errors, owner_not_fired, chooser_warnings;
} Fixture;

static uint64_t clock_ms(void* u) { return ((Fixture*)u)->now; }
static void log_text(void* u,const char* level,const char* msg)
{
    Fixture* f=u;
    if (!strcmp(level,"error")) { fprintf(stderr,"%s\n",msg); ++f->errors; }
    if (!strcmp(level,"warn") && !strncmp(msg,"periodic_choice:",16)) ++f->chooser_warnings;
    if (!strcmp(msg,"fixture-ok")) f->ok=1;
    if (!strcmp(msg,"owner-not-fired")) ++f->owner_not_fired;
}
static uint32_t caps(void* u) { return DLUMA_LUA54_CAP_LUA_RUNTIME; }
static int no_cap(void* u,uint32_t id,uint32_t* c,uint32_t* r,char* s,
                  uint32_t size,DlumaLua54Error* e) { return 0; }
static int no_api(void* u,uint32_t id,const void* q,uint32_t qn,void* r,
                  uint32_t rn,DlumaLua54Error* e) { return 0; }
static int no_config(void* u,const char* k,uint32_t* t,char* v,uint32_t cap,
                     DlumaLua54Error* e) { return 0; }
static int no_module(void* u,const char* k,const char** s,size_t* n,
                     void** token,DlumaLua54Error* e) { return 0; }
static void no_release(void* u,void* token) {}

static int pump(const DlumaLua54Api* api,void* script,Fixture* f,uint32_t kind,int state,const char* name,int ms,double delta)
{
    DlumaLua54Event e={0};
    if (ms>=0) f->now+=(uint64_t)ms;
    else f->now-=(uint64_t)(-ms);
    e.struct_size=sizeof(e);
    e.kind=kind;
    e.map_generation=f->generation;
    e.project=f->mode;
    e.map=f->map;
    e.name=name;
    e.state=state;
    e.number=delta;
    (void)api->begin_pump(script);
    if (!strcmp(f->mode,"old_host") && kind==DLUMA_LUA54_EVENT_UPDATE) {
        DlumaLua54Event* short_event;
        int result;
        e.struct_size=offsetof(DlumaLua54Event, handler_source_kind);
        short_event=malloc(e.struct_size);
        if (!short_event) return -1;
        memcpy(short_event,&e,e.struct_size);
        result=api->dispatch(script,short_event);
        free(short_event);
        return result;
    }
    return api->dispatch(script,&e);
}

static void* create_script(const DlumaLua54Api* api,Fixture* f,uint64_t owner_id)
{
    const char* mode=f->mode;
    DlumaLua54ScriptConfig c={0};
    c.struct_size=sizeof(c);
    c.scope=(!strcmp(mode,"lifecycle") || !strcmp(mode,"chooser_global"))
        ? DLUMA_LUA54_SCOPE_GLOBAL : DLUMA_LUA54_SCOPE_PROJECT;
    c.max_timers=(!strcmp(mode,"chooser_cancel") || !strcmp(mode,"chooser_rearm_limit") ||
        !strcmp(mode,"chooser_quota") || !strcmp(mode,"debounce_latest") || !strcmp(mode,"cooldown_quota")) ? 1 :
        (!strcmp(mode,"quota") || !strcmp(mode,"lifecycle") || !strcmp(mode,"debounce_faults") || !strcmp(mode,"cooldown_faults")) ? 2 : 32;
    c.map_generation=f->generation;
    c.approved_permissions=(!strcmp(mode,"blocked") || !strcmp(mode,"chooser_denied") || !strcmp(mode,"debounce_denied") ||
        !strcmp(mode,"cooldown_denied"))
        ? 0 : DLUMA_LUA54_PERMISSION_GAME_READ;
    c.capabilities=caps(NULL);
    c.owner_id=owner_id;
    c.source_fingerprint=456;
    c.instruction_limit=200000;
    c.memory_limit_bytes=512*1024;
    c.wall_clock_limit_ms=100;
    c.id="test.game.timer";
    c.name="Game timer regression";
    c.version="1.0.0";
    c.permissions="game.read";
    c.file_path="game_timer.lua";
    c.project=mode;
    c.map=f->map;
    c.workshop_id="";
    c.loader_version="0.6.0pre";
    c.is_player=strcmp(mode,"editor") && strcmp(mode,"chooser_editor");
    c.is_editor=!c.is_player;
    c.host_user=f;
    c.host.struct_size=sizeof(c.host);
    c.host.clock_ms=clock_ms;
    c.host.log=log_text;
    c.host.capabilities=caps;
    c.host.capability_query=no_cap;
    c.host.api_invoke=no_api;
    c.host.config_get=no_config;
    c.host.module_load=no_module;
    c.host.module_release=no_release;
    return api->create_script(&c);
}

static int run(const DlumaLua54Api* api,const char* source,size_t length,const char* mode)
{
    Fixture f={mode,"DemoMap",17,1000,0,0,0,0};
    DlumaLua54Status status={0};
    void* script;
    int ok=1;
    if (!strcmp(mode,"chooser_no_map")) { f.map=""; f.generation=0; }
    script=create_script(api,&f,123U);
    if (!script) return 0;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"failed: %s\n",#expr); ok=0; goto done; } } while (0)
#define UPDATE(state, ms, dt) CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_UPDATE,state,NULL,ms,dt)==0)
#define TICK(state) UPDATE(state,100,0.1)
#define EVENT(kind) (void)pump(api,script,&f,kind,0,NULL,0,0)
#define KEY(code) CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_KEY,1,code,0,0)==1)
    CHECK(api->load_script(script,source,length));
    if (!strcmp(mode,"repeat")) {
        TICK(running); TICK(running); TICK(paused);
        UPDATE(paused,50000,50.0); TICK(running); KEY("117");
        TICK(running); KEY("118");
        TICK(running); TICK(running);
    } else if (!strcmp(mode,"initial")) {
        TICK(paused); TICK(paused); TICK(unknown); TICK(running);
        KEY("117"); TICK(running);
    } else if (!strcmp(mode,"unknown")) {
        TICK(running); TICK(running); TICK(unknown); UPDATE(99,3000,3.0);
        TICK(running); KEY("117"); TICK(running);
        UPDATE(running,-100,0.1); UPDATE(running,100,-0.1); KEY("118");
        TICK(running);
    } else if (!strcmp(mode,"lifecycle")) {
        TICK(running); EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD); KEY("117");
        TICK(running); TICK(running); KEY("117");
        ++f.generation;
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        KEY("118"); TICK(running); TICK(running);
    } else if (!strcmp(mode,"same_generation_load")) {
        TICK(running);
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(running); TICK(running);
    } else if (!strcmp(mode,"different_initial_map") || !strcmp(mode,"different_initial_project")) {
        if (!strcmp(mode,"different_initial_map")) f.map="DifferentMap";
        else f.mode="DifferentProject";
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(running); TICK(running);
    } else if (!strcmp(mode,"second_announcement")) {
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(running); TICK(running);
    } else if (!strcmp(mode,"generation")) {
        TICK(running);
        ++f.generation;
        TICK(running); TICK(running);
    } else if (!strcmp(mode,"unload")) {
        TICK(running); EVENT(DLUMA_LUA54_EVENT_UNLOAD); TICK(running); TICK(running);
        KEY("117");
    } else if (!strcmp(mode,"schedule_midframe")) {
        TICK(running); f.now+=95; KEY("117");
        UPDATE(running,5,0.1); KEY("118");
        UPDATE(running,5,0.005);
    } else if (!strcmp(mode,"hitch")) {
        TICK(running);
        UPDATE(running,3000,3.0); KEY("117");
        UPDATE(running,3000,3.0); KEY("118");
        UPDATE(running,100,0.1);
    } else if (!strcmp(mode,"replace")) {
        TICK(running); TICK(running); TICK(running);
    } else if (!strcmp(mode,"siblings")) {
        TICK(running); TICK(running); KEY("117"); TICK(running); KEY("118");
    } else if (!strcmp(mode,"same_name_due")) {
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(running); /* Both would be due on the next running update. */
        f.now+=100U;
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(paused); TICK(running); KEY("117"); TICK(running);
    } else if (!strcmp(mode,"legacy")) {
        TICK(unknown); TICK(paused); TICK(paused);
    } else if (!strcmp(mode,"cancel_paused")) {
        TICK(running); TICK(running); TICK(paused);
        KEY("117"); TICK(running); TICK(running);
    } else if (!strcmp(mode,"old_host")) {
        TICK(unknown); TICK(unknown); TICK(unknown);
    } else if (!strcmp(mode,"no_map")) {
        f.map="";
        f.generation=0;
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD); KEY("117");
    } else if (!strcmp(mode,"cooldown_edge")) {
        TICK(running); TICK(running); KEY("117");
        TICK(running); KEY("118"); TICK(running); TICK(running); TICK(running);
    } else if (!strcmp(mode,"cooldown_pause")) {
        TICK(running); TICK(running); TICK(paused);
        UPDATE(paused,50000,50.0); TICK(unknown);
        TICK(running); KEY("117"); TICK(running); KEY("118");
        TICK(running); TICK(running); TICK(running);
    } else if (!strcmp(mode,"cooldown_reload")) {
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD); TICK(running);
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(running); TICK(running);
    } else if (!strcmp(mode,"cooldown_unload")) {
        TICK(running); EVENT(DLUMA_LUA54_EVENT_UNLOAD); TICK(running); TICK(running);
    } else if (!strcmp(mode,"cooldown_faults")) {
        TICK(running); TICK(running); KEY("117");
        TICK(running); KEY("118"); TICK(running);
    } else if (!strcmp(mode,"debounce_latest")) {
        TICK(running); TICK(running); KEY("117");
        TICK(running); KEY("118"); TICK(running); TICK(running);
    } else if (!strcmp(mode,"debounce_pause")) {
        TICK(running); TICK(running); TICK(paused);
        KEY("117"); UPDATE(paused,50000,50.0); TICK(unknown);
        TICK(running); TICK(running); KEY("118"); TICK(running); TICK(running);
    } else if (!strcmp(mode,"debounce_cancel")) {
        TICK(running); TICK(running); KEY("117"); TICK(running); TICK(running);
    } else if (!strcmp(mode,"debounce_reload") || !strcmp(mode,"debounce_reload_same_generation")) {
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD); TICK(running);
        f.now+=100U; EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
        if (!strcmp(mode,"debounce_reload")) ++f.generation;
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(running); TICK(running); TICK(running);
    } else if (!strcmp(mode,"debounce_unload")) {
        TICK(running); EVENT(DLUMA_LUA54_EVENT_UNLOAD); TICK(running); TICK(running);
    } else if (!strcmp(mode,"debounce_faults")) {
        TICK(running); TICK(running); TICK(running); TICK(running);
    } else if (!strcmp(mode,"chooser_pause")) {
        TICK(paused); UPDATE(paused,50000,50.0); TICK(unknown);
        TICK(running); TICK(running); TICK(paused); UPDATE(paused,50000,50.0);
        TICK(running); KEY("117"); TICK(running); KEY("118");
        TICK(running); KEY("118"); UPDATE(running,3000,3.0);
    } else if (!strcmp(mode,"chooser_range")) {
        unsigned i;
        for (i=0; i<400; ++i) UPDATE(running,1,0.001);
        KEY("117");
    } else if (!strcmp(mode,"chooser_cancel") || !strcmp(mode,"chooser_faults") ||
               !strcmp(mode,"chooser_log") || !strcmp(mode,"chooser_rearm_limit")) {
        TICK(running); TICK(running); TICK(running); TICK(running);
    } else if (!strcmp(mode,"chooser_reload")) {
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD); TICK(running);
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
        ++f.generation; EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(paused); TICK(running); KEY("117"); TICK(running);
    } else if (!strcmp(mode,"chooser_script_unload")) {
        TICK(running); EVENT(DLUMA_LUA54_EVENT_UNLOAD);
        TICK(running); TICK(running);
    } else if (strcmp(mode,"blocked") && strcmp(mode,"editor") &&
               strcmp(mode,"quota") && strcmp(mode,"validation") &&
               strcmp(mode,"chooser_invalid") && strcmp(mode,"chooser_denied") &&
               strcmp(mode,"chooser_quota") && strcmp(mode,"chooser_no_map") &&
               strcmp(mode,"chooser_global") && strcmp(mode,"chooser_editor") &&
               strcmp(mode,"debounce_denied") && strcmp(mode,"debounce_invalid") &&
               strcmp(mode,"cooldown_denied") && strcmp(mode,"cooldown_invalid") && strcmp(mode,"cooldown_quota")) {
        CHECK(0);
    }
    KEY("119");
    CHECK(f.ok && !f.errors && f.chooser_warnings==(!strcmp(mode,"chooser_log") ? 2 : 0));
done:
    if (!ok) {
        status.struct_size=sizeof(status);
        if (api->get_status(script,&status)) fprintf(stderr,"%s: %s\n",mode,status.last_error);
    }
    if (!api->destroy_script(script)) ok=0;
    if (ok) printf("PASS %s\n",mode);
    return ok;
}

static int run_owner_swap(const DlumaLua54Api* api,const char* source,size_t length)
{
    Fixture f={"owner_swap","DemoMap",17,1000,0,0,0,0};
    DlumaLua54Status status={0};
    void* script=create_script(api,&f,123U);
    int ok=1;
    if (!script) return 0;
    CHECK(api->load_script(script,source,length));
    CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_LOAD,0,NULL,0,0)==1);
    CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_MAP_LOAD,0,NULL,0,0)==1);
    TICK(running);
    f.now+=100U;
    CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_MAP_UNLOAD,0,NULL,0,0)==1);
    EVENT(DLUMA_LUA54_EVENT_UNLOAD);
    TICK(running);
    KEY("117");
    CHECK(f.owner_not_fired==1 && !f.ok && !f.errors);
    CHECK(api->destroy_script(script));
    script=NULL;
    ++f.generation; /* Same authored project, script ID and map; new owner. */
    script=create_script(api,&f,124U);
    CHECK(script);
    CHECK(api->load_script(script,source,length));
    CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_LOAD,0,NULL,0,0)==1);
    CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_MAP_LOAD,0,NULL,0,0)==1);
    TICK(paused); UPDATE(paused,5000,5.0);
    TICK(running); KEY("117");
    CHECK(f.owner_not_fired==2 && !f.ok && !f.errors);
    TICK(running); KEY("118");
    CHECK(f.ok && !f.errors);
done:
    if (script && !ok) {
        status.struct_size=sizeof(status);
        if (api->get_status(script,&status)) fprintf(stderr,"owner swap: %s\n",status.last_error);
    }
    if (script && !api->destroy_script(script)) ok=0;
    if (ok) puts("PASS owner_swap");
    return ok;
}

int main(int argc,char** argv)
{
    DlumaLua54Api api={0};
    static const char* const modes[]={
        "repeat", "initial", "unknown", "lifecycle", "same_generation_load",
        "different_initial_map", "different_initial_project", "second_announcement",
        "generation", "unload", "schedule_midframe", "hitch", "replace",
        "siblings", "same_name_due", "legacy", "cancel_paused", "old_host", "no_map",
        "blocked", "editor", "quota", "validation",
        "chooser_pause", "chooser_range", "chooser_cancel", "chooser_reload",
        "chooser_script_unload", "chooser_faults", "chooser_log", "chooser_rearm_limit",
        "chooser_invalid", "chooser_denied", "chooser_quota", "chooser_no_map",
        "chooser_global", "chooser_editor", "debounce_latest", "debounce_pause", "debounce_cancel",
        "debounce_reload", "debounce_reload_same_generation", "debounce_unload", "debounce_faults",
        "debounce_invalid", "debounce_denied", "cooldown_edge", "cooldown_pause",
        "cooldown_reload", "cooldown_unload", "cooldown_faults", "cooldown_invalid", "cooldown_denied", "cooldown_quota"
    };
    FILE* fixture;
    char source[32768];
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
    return run_owner_swap(&api,source,length) ? 0 : 1;
}
