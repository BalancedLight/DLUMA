/* Actual Lua runtime bridge; host supplies synthetic approved settings. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct Fixture {
    const char* mode;
    const char* map;
    uint32_t generation;
    uint64_t now;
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
static int get_config(void* u,const char* k,uint32_t* t,char* v,uint32_t cap,
                      DlumaLua54Error* e)
{
    if (strcmp(k,"enabled") || cap < 6) return 0;
    *t=DLUMA_LUA54_VALUE_BOOLEAN;
    strcpy(v,"false");
    return 1;
}
static int no_module(void* u,const char* k,const char** s,size_t* n,
                     void** token,DlumaLua54Error* e) { return 0; }
static void no_release(void* u,void* token) {}

static int fixture_error(DlumaLua54Error* e, const char* code, const char* key)
{
    strcpy(e->code, code);
    strcpy(e->message, code);
    strcpy(e->permission, "configuration.read");
    strcpy(e->object_name, key);
    return 0;
}

static void enum_options(DlumaLua54ConfigOptionDescription* d)
{
    static const char label[]="V" "\xC3\xA9" "locit" "\xC3\xA9";
    d->kind=DLUMA_LUA54_CONFIG_ENUM;
    d->option_count=2;
    strcpy(d->options[0].value,"steady"); strcpy(d->options[0].label,"Steady");
    strcpy(d->options[1].value,"fast"); strcpy(d->options[1].label,label);
    strcpy(d->value,"fast"); strcpy(d->default_value,"steady");
    d->has_saved_override=1;
}

static int describe(void* user, const char* key, DlumaLua54ConfigOptionDescription* d,
    DlumaLua54Error* e)
{
    Fixture* f=user;
    ++f->calls;
    if (!strcmp(f->mode,"denied"))
        return fixture_error(e,"permission_denied",key);
    if (!strcmp(f->mode,"read_error"))
        return fixture_error(e,"config_value_invalid",key);
    if (!strcmp(f->mode,"schema_stale"))
        return fixture_error(e,"config_schema_stale",key);
    strcpy(d->label,"Show overlay");
    if (!strcmp(key,"enabled")) {
        d->kind=DLUMA_LUA54_CONFIG_BOOLEAN;
        strcpy(d->value,f->now>1000 && !strcmp(f->mode,"refresh") ? "true" : "false");
        strcpy(d->default_value,"false");
        d->has_saved_override=!strcmp(f->mode,"saved_same") || !strcmp(f->mode,"refresh");
    } else if (!strcmp(key,"level") || !strcmp(key,"bad_integer")) {
        d->kind=DLUMA_LUA54_CONFIG_INTEGER;
        strcpy(d->label,"Intensity"); strcpy(d->description,"Overlay intensity");
        strcpy(d->default_value,"-50");
        strcpy(d->value,!strcmp(key,"bad_integer") ? "1" : "0");
        d->has_saved_override=1;
        d->minimum=-50; d->maximum=100; d->step=5;
    } else if (!strcmp(key,"shortcut")) {
        d->kind=DLUMA_LUA54_CONFIG_KEYBIND;
        strcpy(d->default_value,"119"); strcpy(d->value,"120");
        d->has_saved_override=1;
        d->minimum=1; d->maximum=254; d->step=1;
    } else if (!strcmp(key,"notes")) {
        d->kind=DLUMA_LUA54_CONFIG_TEXT;
        d->max_length=!strcmp(f->mode,"multibyte") ? 2u : 12u;
        strcpy(d->default_value,"");
        strcpy(d->value,!strcmp(f->mode,"long_text") ? "0123456789012" :
            !strcmp(f->mode,"multibyte") ? "\xC3\xA9\xE2\x98\xBA" : "");
        d->has_saved_override=!strcmp(f->mode,"multibyte");
    } else if (!strcmp(key,"choice")) {
        enum_options(d);
        if (!strcmp(f->mode,"bad_enum")) strcpy(d->value,"missing");
        if (!strcmp(f->mode,"duplicate_enum")) strcpy(d->options[1].value,"steady");
        if (!strcmp(f->mode,"overflow")) d->option_count=100;
    } else {
        return fixture_error(e,"config_key_unknown",key);
    }
    if (!strcmp(f->mode,"unterminated")) memset(d->description, 'x', sizeof(d->description));
    if (!strcmp(f->mode,"bad_utf8")) strcpy(d->label,"\xFF");
    if (!strcmp(f->mode,"bad_record")) d->struct_size=8;
    return 1;
}

static int index_page(void* user, uint32_t generation, const char* class_name,
    uint64_t epoch, uint32_t start, uint32_t limit,
    DlumaLua54WorldIndexPage* page, DlumaLua54Error* e)
{
    page->map_generation=generation;
    page->index_epoch=11;
    page->count=0;
    page->next_index=0;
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
    Fixture f={mode,"DemoMap",17,1000,0,0,0};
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
    c.id="test.config.describe";
    c.name="Configuration description regression";
    c.version="1.0.0";
    c.permissions="world.query";
    c.file_path="config_describe.lua";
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
    c.host.config_get=get_config;
    c.host.module_load=no_module;
    c.host.module_release=no_release;
    c.host.world_list_indexed=index_page;
    c.host.config_describe=!strcmp(mode,"no_adapter") ? NULL : describe;
    if (!strcmp(mode,"legacy") || !strcmp(mode,"index_only")) {
        const size_t prefix=(!strcmp(mode,"legacy"))
            ? offsetof(DlumaLua54HostCallbacks, world_list_indexed)
            : offsetof(DlumaLua54HostCallbacks, config_describe);
        DlumaLua54ScriptConfig* old;
        c.struct_size=(uint32_t)(offsetof(DlumaLua54ScriptConfig, host)+prefix);
        c.host.struct_size=(uint32_t)prefix;
        old=malloc(c.struct_size);
        if (!old) return 0;
        memcpy(old,&c,c.struct_size);
        script=api->create_script(old);
        free(old);
    } else {
        if (!strcmp(mode,"short_host"))
            c.host.struct_size=(uint32_t)offsetof(DlumaLua54HostCallbacks, config_describe);
        script=api->create_script(&c);
    }
    if (!script) return 0;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"failed: %s\n",#expr); ok=0; goto done; } } while (0)
    CHECK(api->load_script(script,source,length));
    if (!strcmp(mode,"refresh")) {
        DlumaLua54Event e={0};
        e.struct_size=sizeof(e);
        e.kind=DLUMA_LUA54_EVENT_CONFIG_CHANGED;
        e.map_generation=f.generation;
        e.map=f.map;
        e.project=f.mode;
        e.config_changed.struct_size=sizeof(e.config_changed);
        strcpy(e.config_changed.key,"enabled");
        e.config_changed.old_value_type=e.config_changed.value_type=DLUMA_LUA54_VALUE_BOOLEAN;
        strcpy(e.config_changed.old_value,"false");
        strcpy(e.config_changed.value,"true");
        f.now+=100;
        (void)api->begin_pump(script);
        CHECK(api->dispatch(script,&e)==1);
    }
    CHECK(pump(api,script,&f,DLUMA_LUA54_EVENT_KEY,1,"119")==1);
    CHECK(f.ok && !f.errors);
    if (!strcmp(mode,"invalid") || !strcmp(mode,"legacy") ||
        !strcmp(mode,"index_only") || !strcmp(mode,"short_host") || !strcmp(mode,"no_adapter"))
        CHECK(!f.calls);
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
        "boolean", "integer", "keybind", "enum", "text", "multibyte", "saved_same",
        "refresh", "unknown", "denied", "read_error", "schema_stale", "invalid",
        "bad_integer", "bad_enum", "overflow", "duplicate_enum", "bad_utf8",
        "bad_record", "unterminated", "long_text", "legacy", "index_only", "short_host",
        "no_adapter"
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
