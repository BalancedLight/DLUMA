/* Exercises the actual private helper, which gets copied UPDATE states from
 * the existing engine route in production. This fixture requires no game. */
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);
enum { unknown=0, running=1, paused=2, direct_pause_event=0xD101u };

typedef struct Fixture {
    const char* mode;
    const char* map;
    uint32_t generation;
    uint64_t now;
    int ok, errors;
} Fixture;

static uint64_t clock_ms(void* u) { return ((Fixture*)u)->now; }
static void log_text(void* u,const char* level,const char* msg)
{
    Fixture* f=u;
    if (!strcmp(level,"error")) { fprintf(stderr,"%s\n",msg); ++f->errors; }
    if (!strcmp(msg,"fixture-ok")) f->ok=1;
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

static int pump(const DlumaLua54Api* api,void* script,Fixture* f,uint32_t kind,int state,const char* name)
{
    DlumaLua54Event e={0};
    f->now+=100;
    e.struct_size=sizeof(e);
    e.kind=kind;
    e.map_generation=f->generation;
    e.project=f->mode;
    e.map=f->map;
    e.name=name;
    e.state=state;
    e.number=0.1;
    (void)api->begin_pump(script);
    return api->dispatch(script,&e);
}

static int run(const DlumaLua54Api* api,const char* source,size_t length,const char* mode)
{
    Fixture f={mode,"DemoMap",17,1000,0,0};
    DlumaLua54ScriptConfig c={0};
    DlumaLua54Status status={0};
    void* script;
    int ok=1;
    c.struct_size=sizeof(c);
    c.scope=DLUMA_LUA54_SCOPE_PROJECT;
    c.map_generation=f.generation;
    c.approved_permissions=!strcmp(mode,"blocked") ? 0 : DLUMA_LUA54_PERMISSION_GAME_READ;
    c.capabilities=caps(NULL);
    c.owner_id=123;
    c.source_fingerprint=456;
    c.instruction_limit=200000;
    c.memory_limit_bytes=512*1024;
    c.wall_clock_limit_ms=100;
    c.id="test.game.pause";
    c.name="Game pause regression";
    c.version="1.0.0";
    c.permissions="game.read";
    c.file_path="game_pause.lua";
    c.project=mode;
    c.map=f.map;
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
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"failed: %s\n",#expr); ok=0; goto done; } } while (0)
#define UPDATE(state) CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_UPDATE,state,NULL)==(strcmp(mode,"edge_only") ? 1 : 0))
#define EVENT(kind) (void)pump(api,script,&f,kind,0,NULL)
    CHECK(api->load_script(script,source,length));
    if (!strcmp(mode,"normal")) {
        UPDATE(running); UPDATE(running); UPDATE(paused); UPDATE(paused); UPDATE(running);
    } else if (!strcmp(mode,"unknown")) {
        UPDATE(running); UPDATE(paused); UPDATE(unknown); UPDATE(running);
        UPDATE(paused); UPDATE(99); UPDATE(running);
    } else if (!strcmp(mode,"map")) {
        UPDATE(running);
        ++f.generation;
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        UPDATE(paused); UPDATE(running);
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
        f.map="";
        UPDATE(paused);
        ++f.generation;
        f.map="DemoMap";
        EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        UPDATE(running); UPDATE(paused);
    } else if (!strcmp(mode,"generation")) {
        UPDATE(running);
        ++f.generation;
        UPDATE(paused); UPDATE(running);
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD);
        UPDATE(paused); UPDATE(running);
    } else if (!strcmp(mode,"blocked") || !strcmp(mode,"timer")) {
        UPDATE(running); UPDATE(paused);
    } else if (!strcmp(mode,"mutation") || !strcmp(mode,"edge_only")) {
        UPDATE(running); UPDATE(paused); UPDATE(running);
    } else if (!strcmp(mode,"old_host")) {
        UPDATE(unknown); UPDATE(unknown);
    } else if (!strcmp(mode,"spoof")) {
        UPDATE(running);
        CHECK(pump(api,script,&f,direct_pause_event,paused,NULL)==0);
        UPDATE(paused);
    } else {
        CHECK(0);
    }
    CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_KEY,1,"119")==1);
    CHECK(f.ok && !f.errors);
done:
    if (!ok) {
        status.struct_size=sizeof(status);
        if (api->get_status(script,&status)) fprintf(stderr,"%s: %s\n",mode,status.last_error);
    }
    if (!api->destroy_script(script)) ok=0;
    if (ok) printf("PASS %s\n",mode);
    return ok;
}

int main(int argc,char** argv)
{
    DlumaLua54Api api={0};
    static const char* const modes[]={
        "normal","unknown","map","blocked","timer","mutation","old_host","spoof","edge_only","generation"
    };
    FILE* fixture;
    char source[8192];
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
