/* Real embedded helper/timers; add only test copied readers to its build. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lua.h"
#include "dlw_lua54_api.h"

#define CHECK(q) do { if (!(q)) { fprintf(stderr,"%s:%d: %s\n",f->mode,__LINE__,#q); exit(1); } } while(0)
enum { unknown=0, running=1, paused=2 };
enum { good=0, no_player, no_marker, stale_marker, wrong_class };
typedef struct Fixture {
    const char* mode;
    uint64_t now;
    uint32_t generation;
    double x,y,z;
    unsigned fault,reads,marks,enters,exits,reported,unrelated,warnings,ok;
} Fixture;
static Fixture* pending_setup;
extern int DLUMA_Lua54_GetApi(uint32_t,DlumaLua54Api*,uint32_t);

static void sample(lua_State* s,double x,double y,double z,uint32_t generation)
{
    lua_newtable(s);
    lua_pushnumber(s,x); lua_setfield(s,-2,"x");
    lua_pushnumber(s,y); lua_setfield(s,-2,"y");
    lua_pushnumber(s,z); lua_setfield(s,-2,"z");
    lua_pushinteger(s,generation); lua_setfield(s,-2,"map_generation");
}
static Fixture* data(lua_State* s) { return lua_touserdata(s,lua_upvalueindex(1)); }
static int scope_now(lua_State* s)
{
    Fixture* f=data(s);
    lua_newtable(s);
    lua_pushinteger(s,f->generation); lua_setfield(s,-2,"map_generation");
    return 1;
}
static int scope_current(lua_State* s)
{
    Fixture* f=data(s);
    lua_pushboolean(s,lua_tointeger(s,1)==f->generation);
    return 1;
}
static int issue(lua_State* s,const char* code)
{
    lua_pushnil(s); lua_newtable(s);
    lua_pushstring(s,code); lua_setfield(s,-2,"code");
    return 2;
}
static int player_position(lua_State* s)
{
    Fixture* f=data(s); ++f->reads;
    if (f->fault==no_player) return issue(s,"local_player_unavailable");
    sample(s,f->x,f->y,f->z,f->generation);
    return 1;
}
static int marker_position(lua_State* s)
{
    Fixture* f=data(s);
    const char* name=lua_tostring(s,1),*kind=lua_tostring(s,2);
    ++f->marks;
    CHECK(name && kind && !strcmp(name,"Bridge") && !strcmp(kind,"ModelObject"));
    if (f->fault==no_marker) return issue(s,"not_found");
    if (f->fault==wrong_class) return issue(s,"wrong_object_class");
    sample(s,0,0,0,f->generation-(f->fault==stale_marker));
    return 1;
}
static void set_reader(lua_State* s,const char* name,lua_CFunction reader)
{
    lua_pushlightuserdata(s,pending_setup);
    lua_pushcclosure(s,reader,1); lua_setfield(s,-2,name);
}
/* Compile-time test alias on the helper translation unit only. Insert copied
 * endpoints into the mutable bootstrap root, never into the frozen Lua API. */
void dluma_fixture_setglobal(lua_State* s,const char* name)
{
    if (pending_setup && strcmp(name,"dluma")==0 && lua_istable(s,-1) &&
        strcmp(pending_setup->mode,"unsupported")!=0) {
        int bootstrap;
        lua_getfield(s,-1,"_readiness_generation");
        bootstrap=lua_isfunction(s,-1); lua_pop(s,1);
        if (bootstrap) {
            lua_newtable(s); set_reader(s,"current",scope_now);
            set_reader(s,"is_current",scope_current); lua_setfield(s,-2,"map");
            lua_newtable(s); set_reader(s,"position",player_position); lua_setfield(s,-2,"player");
            lua_newtable(s); set_reader(s,"marker_position",marker_position); lua_setfield(s,-2,"world");
        }
    }
    lua_setglobal(s,name);
}
static uint64_t clock_ms(void* v) { return ((Fixture*)v)->now; }
static void log_text(void* v,const char* level,const char* msg)
{
    Fixture* f=v;
    if (!strcmp(level,"error")) { fprintf(stderr,"%s\n",msg); CHECK(0); }
    if (!strcmp(level,"warn")) ++f->warnings;
    if (!strcmp(msg,"fixture-enter")) ++f->enters;
    if (!strcmp(msg,"fixture-exit")) ++f->exits;
    if (!strcmp(msg,"fixture-reported")) ++f->reported;
    if (!strcmp(msg,"fixture-unrelated")) ++f->unrelated;
    if (!strcmp(msg,"fixture-ok")) ++f->ok;
}
static uint32_t caps(void* u) { return DLUMA_LUA54_CAP_LUA_RUNTIME; }
static int no_cap(void* u,uint32_t id,uint32_t* c,uint32_t* r,char* s,uint32_t n,DlumaLua54Error* e) { return 0; }
static int no_api(void* u,uint32_t id,const void* q,uint32_t qn,void* r,uint32_t rn,DlumaLua54Error* e) { return 0; }
static int no_config(void* u,const char* k,uint32_t* t,char* v,uint32_t n,DlumaLua54Error* e) { return 0; }
static int no_module(void* u,const char* k,const char** s,size_t* n,void** token,DlumaLua54Error* e) { return 0; }
static void no_release(void* u,void* token) {}

static void dispatch(const DlumaLua54Api* api,void* script,Fixture* f,uint32_t kind,int state,
                     unsigned elapsed,const char* key)
{
    DlumaLua54Event e={0};
    f->now+=elapsed;
    e.struct_size=sizeof(e); e.kind=kind; e.state=state;
    e.map_generation=f->generation; e.number=elapsed/1000.0;
    e.project=f->mode; e.map="DemoMap"; e.name=key;
    CHECK(api->begin_pump(script));
    if (kind==DLUMA_LUA54_EVENT_KEY) CHECK(api->dispatch(script,&e)==1);
    else (void)api->dispatch(script,&e);
}

static void run(const DlumaLua54Api* api,const char* mode,const char* source,size_t n)
{
    Fixture storage={0},*f=&storage;
    DlumaLua54ScriptConfig c={0};
    void* script;
    f->mode=mode; f->now=1000; f->generation=17; f->x=7;
    c.struct_size=sizeof(c); c.map_generation=f->generation;
    c.scope=!strcmp(mode,"edges") ? DLUMA_LUA54_SCOPE_MAP : DLUMA_LUA54_SCOPE_PROJECT;
    c.approved_permissions=strcmp(mode,"denied") ? DLUMA_LUA54_PERMISSION_GAME_READ : 0;
    c.capabilities=caps(NULL); c.owner_id=123; c.source_fingerprint=456;
    c.memory_limit_bytes=512*1024; c.wall_clock_limit_ms=100; c.instruction_limit=200000;
    c.max_timers=!strcmp(mode,"cancel") ? 1 : 8;
    c.id="test.marker.range"; c.name="Marker range regression"; c.version="1.0.0";
    c.permissions="game.read"; c.file_path="marker_range_watch.lua"; c.project=mode;
    c.map="DemoMap"; c.workshop_id=""; c.loader_version="0.6.0pre"; c.is_player=1;
    c.host_user=f; c.host.struct_size=sizeof(c.host); c.host.clock_ms=clock_ms;
    c.host.log=log_text; c.host.capabilities=caps; c.host.capability_query=no_cap;
    c.host.api_invoke=no_api; c.host.config_get=no_config; c.host.module_load=no_module;
    c.host.module_release=no_release;
    pending_setup=f;
    script=api->create_script(&c);
    pending_setup=NULL;
    CHECK(script && api->load_script(script,source,n));
#define EVENT(k) dispatch(api,script,f,(k),0,0,NULL)
#define STEP(s,ms) dispatch(api,script,f,DLUMA_LUA54_EVENT_UPDATE,(s),(ms),NULL)
#define TICK() STEP(running,100)
    EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
    if (!strcmp(mode,"edges")) {
        TICK(); TICK(); CHECK(!f->enters && !f->exits);
        f->x=4; f->y=1; TICK(); CHECK(f->enters==1);
        f->x=5; f->y=2; TICK(); CHECK(!f->exits);
        f->x=5.01; TICK(); CHECK(f->exits==1);
        f->x=4.5; f->y=0; TICK(); CHECK(f->enters==1);
        f->x=3; f->y=-1; TICK(); CHECK(f->enters==2);
        f->y=-2.01; TICK();
        CHECK(f->reads==7 && f->marks==7);
    } else if (!strcmp(mode,"recover")) {
        f->x=3; f->fault=no_player; TICK(); TICK();
        CHECK(f->reads==1 && !f->marks && !f->enters);
        f->fault=good; TICK(); CHECK(f->enters==1);
        f->fault=no_marker; f->x=7; TICK(); TICK(); CHECK(!f->exits);
        f->fault=stale_marker; TICK(); CHECK(!f->exits);
        f->fault=good; f->x=4.5; TICK(); CHECK(!f->exits && f->enters==1);
        f->x=7; TICK(); f->x=3; TICK();
        CHECK(f->reads==8 && f->marks==7 && !f->reported);
    } else if (!strcmp(mode,"pause")) {
        f->x=3; STEP(paused,100); STEP(paused,50000); STEP(unknown,50000);
        CHECK(!f->reads); TICK(); CHECK(!f->reads);
        STEP(running,5000); CHECK(f->reads==1 && f->enters==1);
    } else if (!strcmp(mode,"reload")) {
        f->x=3; TICK(); TICK(); CHECK(f->enters==1);
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
        f->x=7; TICK(); TICK(); CHECK(f->reads==1 && !f->exits);
        ++f->generation; EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(); TICK(); CHECK(f->reads==2 && !f->exits);
        f->x=3; TICK();
    } else if (!strcmp(mode,"cancel") || !strcmp(mode,"script_unload")) {
        f->x=3; TICK(); TICK(); CHECK(f->enters==1);
        if (!strcmp(mode,"script_unload")) EVENT(DLUMA_LUA54_EVENT_UNLOAD);
        f->x=7; TICK(); TICK(); CHECK(f->reads==1 && !f->exits);
    } else if (!strcmp(mode,"exit_only")) {
        f->x=3; TICK(); TICK(); CHECK(!f->reads);
        TICK(); CHECK(f->reads==1 && !f->enters && !f->exits);
        f->x=7; TICK(); TICK(); CHECK(f->reads==2 && f->exits==1);
    } else if (!strcmp(mode,"terminal_log")) {
        f->fault=wrong_class; TICK(); TICK(); TICK(); TICK();
        CHECK(f->reads==1 && f->warnings==1);
    } else if (!strcmp(mode,"terminal") || !strcmp(mode,"callback_error")) {
        if (!strcmp(mode,"terminal")) f->fault=wrong_class;
        f->x=3; TICK(); TICK(); TICK(); TICK();
        CHECK(f->reads==1 && f->reported==1 && f->unrelated==3);
    } else {
        TICK(); TICK(); CHECK(!f->reads);
    }
    dispatch(api,script,f,DLUMA_LUA54_EVENT_KEY,1,0,"119");
    CHECK(f->ok==1 && f->warnings==(!strcmp(mode,"denied") || !strcmp(mode,"terminal_log") ? 1u : 0u));
    CHECK(api->destroy_script(script));
    printf("PASS marker-watch-%s\n",mode);
#undef TICK
#undef STEP
#undef EVENT
}

int main(int argc,char** argv)
{
    DlumaLua54Api api={0};
    static const char* const modes[]={"edges","recover","pause","reload","cancel","script_unload",
        "terminal","callback_error","terminal_log","exit_only","invalid","unsupported","denied"};
    char source[8192];
    FILE* file;
    size_t n,i;
    if (argc!=2 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION,&api,sizeof(api))) return 2;
    file=fopen(argv[1],"rb"); if (!file) return 2;
    n=fread(source,1,sizeof(source),file);
    if (!feof(file) || ferror(file)) return 2;
    fclose(file);
    for (i=0;i<sizeof(modes)/sizeof(modes[0]);++i) run(&api,modes[i],source,n);
    return 0;
}
