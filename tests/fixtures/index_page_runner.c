/* Actual Lua runtime bridge; host supplies a synthetic published index. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct Fixture {
    const char* mode;
    const char* map;
    uint32_t generation;
    uint64_t now, index_epoch;
    int ok, errors;
    unsigned calls;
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

static int fixture_error(DlumaLua54Error* e, const char* code)
{
    strcpy(e->code, code);
    strcpy(e->message, code);
    e->retryable=1;
    return 0;
}

static int list_indexed(void* user, uint32_t generation, const char* class_name,
    uint64_t epoch, uint32_t start, uint32_t limit, DlumaLua54WorldIndexPage* result,
    DlumaLua54Error* error)
{
    Fixture* f=user;
    static const char* names[]={"North", "Unmatched", "East", "South"};
    unsigned int i;
    ++f->calls;
    if (generation != f->generation || (epoch && epoch!=f->index_epoch))
        return fixture_error(error, "world_index_stale");
    if (!strcmp(f->mode,"not_ready"))
        return fixture_error(error, "world_index_not_ready");
    if (!strcmp(f->mode,"bad_generation"))
        --generation;
    result->map_generation=generation;
    result->index_epoch=f->index_epoch;
    if (!strcmp(f->mode,"overflow")) {
        result->count=limit+1;
        return 1;
    }
    if (!strcmp(class_name,"ExampleAI")) {
        for (i=start;i<sizeof(names)/sizeof(*names);++i) {
            DlumaLua54WorldIndexRow* row;
            if (i==1) continue;
            if (result->count==limit) { result->next_index=i; break; }
            row=&result->rows[result->count++];
            row->object_id=(int32_t)i+100;
            strcpy(row->name,names[i]);
            strcpy(row->class_name,class_name);
        }
    }
    if (!strcmp(f->mode,"bad_class") && result->count)
        strcpy(result->rows[0].class_name,"Other");
    if (!strcmp(f->mode,"bad_name") && result->count)
        memset(result->rows[0].name,'x',sizeof(result->rows[0].name));
    return 1;
}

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
    Fixture f={mode,"DemoMap",17,1000,9,0,0,0};
    DlumaLua54ScriptConfig c={0};
    DlumaLua54Status status={0};
    void* script;
    int ok=1;
    c.struct_size=sizeof(c);
    c.scope=DLUMA_LUA54_SCOPE_PROJECT;
    c.map_generation=f.generation;
    c.approved_permissions=!strcmp(mode,"blocked") ? 0 : DLUMA_LUA54_PERMISSION_WORLD_QUERY;
    c.capabilities=caps(NULL);
    c.owner_id=123;
    c.source_fingerprint=456;
    c.instruction_limit=200000;
    c.memory_limit_bytes=512*1024;
    c.wall_clock_limit_ms=100;
    c.id="test.world.index";
    c.name="World index page regression";
    c.version="1.0.0";
    c.permissions="world.query";
    c.file_path="index_page.lua";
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
    c.host.world_list_indexed=!strcmp(mode,"unavailable") ? NULL : list_indexed;
    if (!strcmp(mode,"legacy") || !strcmp(mode,"short_host")) {
        const size_t prefix=offsetof(DlumaLua54HostCallbacks, world_list_indexed);
        if (!strcmp(mode,"legacy")) {
            DlumaLua54ScriptConfig* old;
            c.struct_size=(uint32_t)(offsetof(DlumaLua54ScriptConfig, host)+prefix);
            c.host.struct_size=(uint32_t)prefix;
            old=malloc(c.struct_size);
            if (!old) return 0;
            memcpy(old,&c,c.struct_size);
            script=api->create_script(old);
            free(old);
        } else {
            c.host.struct_size=(uint32_t)prefix;
            script=api->create_script(&c);
        }
    } else {
        if (!strcmp(mode,"no_map")) { c.map=""; c.map_generation=0; }
        script=api->create_script(&c);
    }
    if (!script) return 0;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"failed: %s\n",#expr); ok=0; goto done; } } while (0)
    CHECK(api->load_script(script,source,length));
    if (!strcmp(mode,"reload")) {
        ++f.generation;
        ++f.index_epoch;
        (void)pump(api,script,&f,DLUMA_LUA54_EVENT_MAP_LOAD,0,NULL);
    }
    if (!strcmp(mode,"rebuild")) ++f.index_epoch;
    if (!strcmp(mode,"no_map")) { f.generation=0; f.map=""; }
    CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_KEY,1,"119")==1);
    CHECK(f.ok && !f.errors);
    if (!strcmp(mode,"blocked") || !strcmp(mode,"unavailable") ||
        !strcmp(mode,"legacy") || !strcmp(mode,"short_host") ||
        !strcmp(mode,"invalid") || !strcmp(mode,"no_map"))
        CHECK(!f.calls);
    if (!strcmp(mode,"reload")) CHECK(f.calls==2);
    if (!strcmp(mode,"rebuild")) CHECK(f.calls==3);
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
        "paged", "exact_class", "reload", "rebuild", "not_ready", "invalid",
        "blocked", "unavailable", "legacy", "short_host", "no_map",
        "overflow", "bad_generation", "bad_class", "bad_name"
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
