/* Private ABI fixture: no game hook or production data is loaded. */
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct Fixture {
    const char* mode;
    uint32_t generation, token;
    uint64_t now;
    unsigned added, removed;
    int ok, errors, raw_observed, wrong_subscription;
} Fixture;
static const char* const tracked = "example.quest:start_intro";

static uint64_t clock_ms(void* u) { return ((Fixture*)u)->now; }
static void log_text(void* u, const char* level, const char* msg)
{
    Fixture* f=u;
    if (!strcmp(level,"error")) { fprintf(stderr,"%s\n",msg); ++f->errors; }
    if (!strcmp(msg,"fixture-ok")) f->ok=1;
    if (!strcmp(msg,"raw-observed")) f->raw_observed=1;
}
static uint32_t caps(void* u) { return DLUMA_LUA54_CAP_QUEST_PHASE_HANDLERS; }
static int no_cap(void* u, uint32_t id, uint32_t* c, uint32_t* r,
                  char* s, uint32_t size, DlumaLua54Error* e) { return 0; }
static int no_api(void* u, uint32_t id, const void* q, uint32_t qn,
                  void* r, uint32_t rn, DlumaLua54Error* e) { return 0; }
static int no_config(void* u, const char* k, uint32_t* t, char* v,
                     uint32_t cap, DlumaLua54Error* e) { return 0; }
static int no_module(void* u, const char* k, const char** s,
                     size_t* n, void** token, DlumaLua54Error* e) { return 0; }
static void no_release(void* u, void* token) {}

static int add(void* u,uint32_t token,uint32_t kind,const char* key,DlumaLua54Error* e)
{
    Fixture* f=u;
    if (kind!=DLUMA_LUA54_EVENT_QUEST_PHASE_OBSERVER || strcmp(key,tracked) || f->token) {
        f->wrong_subscription=1;
        return 0;
    }
    f->token=token;
    ++f->added;
    return 1;
}
static int remove_sub(void* u,uint32_t token,uint32_t kind,const char* key,DlumaLua54Error* e)
{
    Fixture* f=u;
    if (kind!=DLUMA_LUA54_EVENT_QUEST_PHASE_OBSERVER || strcmp(key,tracked) || f->token!=token) {
        f->wrong_subscription=1;
        return 0;
    }
    f->token=0;
    ++f->removed;
    return 1;
}
static DlumaLua54ByteView view(const char* s)
{
    DlumaLua54ByteView v={s,strlen(s)};
    return v;
}
static void pump(const DlumaLua54Api* api,void* script,Fixture* f,uint32_t kind,
                 const char* name,const char* payload_contract,uint64_t sequence)
{
    DlumaLua54Event event={0};
    static const char hash[]="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    event.struct_size=sizeof(event);
    event.kind=kind;
    event.map_generation=f->generation;
    event.project=f->mode;
    event.map="SameRoom";
    event.name=name;
    if (kind==DLUMA_LUA54_EVENT_QUEST_PHASE_OBSERVER) {
        DlumaLua54QuestPhaseEvent* p=&event.quest_phase;
        int shared=sequence==43;
        if (shared) event.state=DLUMA_LUA54_QUEST_PHASE_SHARED_CONTEXT;
        p->struct_size=sizeof(*p);
        p->map_generation=f->generation+(sequence==100);
        p->runtime_kind=shared ? 2 : 1;
        p->completion=shared ? 1 : 2;
        p->sequence=sequence;
        p->wait_seconds=shared ? 0.0 : 2.5;
        p->local_peer=1;
        p->quest_id=view(shared ? "" : "DemoQuest");
        p->phase_id=view(shared ? "" : "DemoPhase");
        p->contract_id=view(payload_contract);
        p->provider=view("example.quest");
        p->handler=view("start_intro");
        p->binding_hash=view(shared ? "" : hash);
        p->arguments_json=view("{\"sample\":true}");
    }
    (void)api->begin_pump(script);
    (void)api->dispatch(script,&event);
}

static int run(const DlumaLua54Api* api,const char* source,size_t length,
               const char* mode,unsigned expected_add,unsigned retire_early)
{
    Fixture f={0};
    DlumaLua54ScriptConfig c={0};
    DlumaLua54Status status={0};
    void* script;
    int ok;
    f.mode=mode;
    f.now=1000;
    f.generation=17;
    c.struct_size=sizeof(c);
    c.scope=DLUMA_LUA54_SCOPE_PROJECT;
    c.map_generation=f.generation;
    c.approved_permissions=!strcmp(mode,"blocked") ? 0 : DLUMA_LUA54_PERMISSION_QUEST_PHASE_OBSERVE;
    c.capabilities=!strcmp(mode,"unsupported") ? 0 : caps(NULL);
    c.owner_id=123;
    c.source_fingerprint=456;
    c.instruction_limit=200000;
    c.memory_limit_bytes=512*1024;
    c.wall_clock_limit_ms=100;
    c.max_callbacks=!strcmp(mode,"quota") ? 3 : !strcmp(mode,"quota_second") ? 4 : 10;
    c.id="test.phase.trace";
    c.name="Phase trace regression";
    c.version="1.0.0";
    c.permissions="quest.phase.observe";
    c.file_path="phase_trace.lua";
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
    c.host.subscription_added=add;
    c.host.subscription_removed=remove_sub;
    script=api->create_script(&c);
    if (!script) return 0;
    ok=api->load_script(script,source,length);
    if (ok) {
        pump(api,script,&f,DLUMA_LUA54_EVENT_MAP_LOAD,NULL,NULL,0);
        pump(api,script,&f,DLUMA_LUA54_EVENT_QUEST_PHASE_OBSERVER,tracked,tracked,42);
        if (!strcmp(mode,"live")) {
            pump(api,script,&f,DLUMA_LUA54_EVENT_QUEST_PHASE_OBSERVER,tracked,"other.mod:handler",99);
            pump(api,script,&f,DLUMA_LUA54_EVENT_QUEST_PHASE_OBSERVER,tracked,tracked,100);
        }
        f.now=1100;
        pump(api,script,&f,DLUMA_LUA54_EVENT_UPDATE,NULL,NULL,0);
        if (!strcmp(mode,"unload"))
            pump(api,script,&f,DLUMA_LUA54_EVENT_MAP_UNLOAD,NULL,NULL,0);
        if (!strcmp(mode,"reload")) {
            ++f.generation;
            pump(api,script,&f,DLUMA_LUA54_EVENT_MAP_LOAD,NULL,NULL,0);
        }
        if (strcmp(mode,"legacy"))
            pump(api,script,&f,DLUMA_LUA54_EVENT_QUEST_PHASE_OBSERVER,tracked,tracked,43);
        f.now=1200;
        pump(api,script,&f,DLUMA_LUA54_EVENT_UPDATE,NULL,NULL,0);
    }
    ok=ok && f.ok && !f.errors && !f.wrong_subscription && f.added==expected_add
        && f.removed==retire_early && (strcmp(mode,"legacy") || f.raw_observed);
    if (!ok) {
        status.struct_size=sizeof(status);
        if (api->get_status(script,&status)) fprintf(stderr,"%s: %s\n",mode,status.last_error);
        fprintf(stderr,"%s: %u registered, %u removed\n",mode,f.added,f.removed);
    }
    if (!api->destroy_script(script) || f.removed!=expected_add || f.wrong_subscription) ok=0;
    if (ok) printf("PASS %s\n",mode);
    return ok;
}

int main(int argc,char** argv)
{
    DlumaLua54Api api={0};
    static const struct { const char* mode; unsigned add, retire; } entries[]={
        {"live",1,0},{"invalid",0,0},{"blocked",0,0},{"unsupported",0,0},
        {"unload",1,1},{"reload",1,1},{"cancel",1,1},{"quota",1,1},{"quota_second",1,1},{"legacy",1,0}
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
    for (i=0;i<sizeof(entries)/sizeof(entries[0]);++i)
        if (!run(&api,source,length,entries[i].mode,entries[i].add,entries[i].retire)) return 1;
    return 0;
}
