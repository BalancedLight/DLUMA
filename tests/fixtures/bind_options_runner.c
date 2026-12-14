#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct Fixture {
    const char* mode;
    unsigned phase, gets;
    int ok, errors;
} Fixture;

static uint64_t clock_ms(void* u) { return 1000; }
static void log_text(void* u, const char* level, const char* msg)
{
    Fixture* f = u;
    if (!strcmp(level,"error")) { fprintf(stderr,"%s\n",msg); ++f->errors; }
    if (!strcmp(msg,"fixture-ok")) f->ok=1;
}
static uint32_t caps(void* u) { return DLUMA_LUA54_CAP_LUA_RUNTIME; }
static int no_cap(void* u, uint32_t id, uint32_t* c, uint32_t* r,
                  char* s, uint32_t size, DlumaLua54Error* e) { return 0; }
static int no_api(void* u, uint32_t id, const void* q, uint32_t qn,
                  void* r, uint32_t rn, DlumaLua54Error* e) { return 0; }
static int no_module(void* u, const char* k, const char** s,
                     size_t* n, void** token, DlumaLua54Error* e) { return 0; }
static void no_release(void* u, void* token) {}

static int get_config(void* u, const char* key, uint32_t* kind,
                      char* value, uint32_t cap, DlumaLua54Error* e)
{
    Fixture* f=u;
    const char* text;
    ++f->gets;
    if (!strcmp(key,"speed")) {
        *kind=DLUMA_LUA54_VALUE_INTEGER;
        if (!strcmp(f->mode,"failure") && f->phase==1) {
            strcpy(e->code,"config_read_failed");
            e->retryable=1;
            return 0;
        }
        text=f->phase ? (!strcmp(f->mode,"failure") ? "7" : "5") : "0";
    } else if (!strcmp(key,"label")) {
        *kind=DLUMA_LUA54_VALUE_STRING;
        text="";
    } else if (!strcmp(key,"effects")) {
        *kind=DLUMA_LUA54_VALUE_BOOLEAN;
        text=f->phase>=3 ? "false" : "true";
    } else {
        strcpy(e->code,"config_key_unknown");
        return 0;
    }
    if (strlen(text)>=cap) return 0;
    strcpy(value,text);
    return 1;
}

static void pump(const DlumaLua54Api* api, void* script, Fixture* f,
                 unsigned phase, const char* key, uint32_t kind,
                 const char* old, const char* value)
{
    DlumaLua54Event event={0};
    f->phase=phase;
    event.struct_size=sizeof(event);
    event.kind=key ? DLUMA_LUA54_EVENT_CONFIG_CHANGED : DLUMA_LUA54_EVENT_UPDATE;
    event.project=f->mode;
    event.map="";
    if (key) {
        event.config_changed.struct_size=sizeof(event.config_changed);
        event.config_changed.old_value_type=kind;
        event.config_changed.value_type=kind;
        strcpy(event.config_changed.key,key);
        strcpy(event.config_changed.old_value,old);
        strcpy(event.config_changed.value,value);
    }
    (void)api->begin_pump(script);
    (void)api->dispatch(script,&event);
}

static int run(const DlumaLua54Api* api, const char* source, size_t length,
               const char* mode, unsigned expected_gets)
{
    Fixture f={mode,0,0,0,0};
    DlumaLua54ScriptConfig c={0};
    DlumaLua54Status status={0};
    void* script;
    int ok;
    c.struct_size=sizeof(c);
    c.scope=!strcmp(mode,"scope") ? DLUMA_LUA54_SCOPE_MAP : DLUMA_LUA54_SCOPE_GLOBAL;
    c.capabilities=caps(NULL);
    c.owner_id=123;
    c.source_fingerprint=456;
    c.instruction_limit=200000;
    c.memory_limit_bytes=512*1024;
    c.wall_clock_limit_ms=100;
    c.max_callbacks=!strcmp(mode,"callback_limit") ? 1 : !strcmp(mode,"cancel") ? 2 : 10;
    c.id="test.bind.options";
    c.name="Bind-options regression";
    c.version="1.0.0";
    c.permissions="configuration.read";
    c.file_path="bind_options.lua";
    c.project=mode;
    c.map="";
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
    c.host.config_get=get_config;
    c.host.module_load=no_module;
    c.host.module_release=no_release;
    script=api->create_script(&c);
    if (!script) return 0;
    ok=api->load_script(script,source,length);
    if (ok) {
        if (strcmp(mode,"legacy")) pump(api,script,&f,0,"unrelated",DLUMA_LUA54_VALUE_INTEGER,"0","4");
        pump(api,script,&f,1,"speed",DLUMA_LUA54_VALUE_INTEGER,"0","2");
        if (strcmp(mode,"legacy")) {
            pump(api,script,&f,2,"speed",DLUMA_LUA54_VALUE_INTEGER,"2","8");
            pump(api,script,&f,3,"effects",DLUMA_LUA54_VALUE_BOOLEAN,"true","false");
        }
        pump(api,script,&f,4,NULL,0,NULL,NULL);
    }
    ok=ok && f.ok && !f.errors && f.gets==expected_gets;
    if (!ok) {
        status.struct_size=sizeof(status);
        if (api->get_status(script,&status)) fprintf(stderr,"%s: %s\n",mode,status.last_error);
        fprintf(stderr,"%s: %u config reads (expected %u)\n",mode,f.gets,expected_gets);
    }
    api->destroy_script(script);
    if (ok) printf("PASS %s\n",mode);
    return ok;
}

int main(int argc, char** argv)
{
    DlumaLua54Api api={0};
    static const struct { const char* mode; unsigned gets; } entries[]={
        {"live",6},{"failure",3},{"cancel",2},{"invalid",0},
        {"scope",0},{"initial_failure",2},{"callback_limit",1},{"legacy",1}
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
        if (!run(&api,source,length,entries[i].mode,entries[i].gets)) return 1;
    return 0;
}
