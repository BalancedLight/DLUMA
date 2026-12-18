/* Compare exact compiled bytes, then run the real DLUMA helper bootstrap. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dlw_lua54_api.h"
#include "dlw_lua54_stdlib.h"

#define CHECK(ok) do { if (!(ok)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#ok); exit(1); } } while (0)
extern int DLUMA_Lua54_GetApi(uint32_t,DlumaLua54Api*,uint32_t);
static uint64_t clock_ms(void* user) { return 1000; }
static uint32_t capabilities(void* user) { return DLUMA_LUA54_CAP_LUA_RUNTIME; }
static void log_text(void* user,const char* level,const char* message)
{
    if (!strcmp(level,"error")) fprintf(stderr,"%s\n",message);
}
static int no_cap(void* u,uint32_t id,uint32_t* c,uint32_t* r,char* s,uint32_t n,DlumaLua54Error* e) { return 0; }
static int no_api(void* u,uint32_t id,const void* q,uint32_t qn,void* r,uint32_t rn,DlumaLua54Error* e) { return 0; }
static int no_config(void* u,const char* k,uint32_t* t,char* v,uint32_t n,DlumaLua54Error* e) { return 0; }
static int no_module(void* u,const char* k,const char** s,size_t* n,void** token,DlumaLua54Error* e) { return 0; }
static void no_release(void* u,void* token) {}

static void compare(const char* path)
{
    char buffer[4096];
    size_t total=0,n;
    FILE* input=fopen(path,"rb");
    CHECK(input);
    while ((n=fread(buffer,1,sizeof(buffer),input))!=0) {
        CHECK(total<=g_dluma_lua54_stdlib_source_size && n<=g_dluma_lua54_stdlib_source_size-total);
        CHECK(!memcmp(g_dluma_lua54_stdlib_source+total,buffer,n));
        total+=n;
    }
    CHECK(feof(input) && !ferror(input));
    fclose(input);
    CHECK(total==g_dluma_lua54_stdlib_source_size);
    CHECK(!memchr(g_dluma_lua54_stdlib_source,0,total));
    CHECK(g_dluma_lua54_stdlib_source[total]=='\0');
}

int main(int argc,char** argv)
{
    DlumaLua54ScriptConfig c={0};
    DlumaLua54Api api={0};
    const char* probe;
    void* script;
    CHECK(argc==3);
    compare(argv[1]);
    if (!strcmp(argv[2],"large")) {
        CHECK(g_dluma_lua54_stdlib_source_size>65535u);
        probe="local mod=dluma.mod(); assert(dluma.std.packaging_fixture() == string.char(195,169,240,159,142,181)); return mod";
    } else {
        CHECK(!strcmp(argv[2],"canonical"));
        probe="local mod=dluma.mod(); assert(type(dluma.std.watch_marker_range)=='function'); "
              "assert(type(dluma.std.periodic_choice)=='function'); "
              "assert(type(dluma.std.wait_ready)=='function'); "
              "assert(type(dluma.std.new_owned_secondary_inventory)=='function'); "
              "assert(type(dluma.xui.action_status)=='function'); "
              "assert(type(dluma.xui.bind_action)=='function'); "
              "local status=assert(dluma.xui.action_status('packaging')); "
              "assert(status.available==false and status.reason=='unsupported'); return mod";
    }
    CHECK(DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION,&api,sizeof(api)));
    c.struct_size=sizeof(c);
    c.scope=DLUMA_LUA54_SCOPE_MAP;
    c.owner_id=123;
    c.source_fingerprint=456;
    c.capabilities=capabilities(NULL);
    c.map_generation=17;
    c.memory_limit_bytes=2u*1024u*1024u;
    c.wall_clock_limit_ms=100;
    c.instruction_limit=200000;
    c.is_player=1;
    c.id="test.stdlib.packaging"; c.name="Compiled stdlib packaging";
    c.version="1.0.0"; c.file_path="stdlib_packaging_fixture.lua";
    c.permissions=""; c.project="Fixture"; c.map="Demo"; c.workshop_id=""; c.loader_version="0.6.0pre";
    c.host.struct_size=sizeof(c.host);
    c.host.clock_ms=clock_ms; c.host.log=log_text; c.host.capabilities=capabilities;
    c.host.capability_query=no_cap; c.host.api_invoke=no_api; c.host.config_get=no_config;
    c.host.module_load=no_module; c.host.module_release=no_release;
    script=api.create_script(&c);
    CHECK(script && api.load_script(script,probe,strlen(probe)));
    CHECK(api.destroy_script(script));
    printf("PASS %s: exact %zu bytes, one excluded NUL, real Lua helper bootstrap\n",
           argv[2],g_dluma_lua54_stdlib_source_size);
    return 0;
}
