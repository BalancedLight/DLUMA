/* Use the compiled Lua helper with the named marker request/result shape. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct TestHost {
    const char* mode;
    unsigned reads, bad_call, errors;
    uint32_t generation;
} TestHost;

static uint64_t no_clock(void* user) { return 0; }
static void log_text(void* user, const char* level, const char* message)
{
    TestHost* host = user;
    if (!strcmp(level,"error")) { ++host->errors; fprintf(stderr,"%s\n",message); }
}
static uint32_t no_caps(void* user) { return 0; }
static int no_cap(void* user, uint32_t id, uint32_t* configured, uint32_t* ready,
    char* status, uint32_t size, DlumaLua54Error* error) { return 0; }
static int no_config(void* user, const char* key, uint32_t* type, char* value,
    uint32_t cap, DlumaLua54Error* error) { return 0; }
static int no_module(void* user, const char* key, const char** bytes,
    size_t* size, void** token, DlumaLua54Error* error) { return 0; }
static void no_release(void* user, void* token) {}

static int invoke(void* user, uint32_t id, const void* q, uint32_t qn,
    void* r, uint32_t rn, DlumaLua54Error* error)
{
    TestHost* t = user;
    const DlumaLua54MarkerPositionRequest* request = q;
    DlumaLua54Vec3* out = r;
    const char* mode = t->mode;
    const char* problem = NULL;
    const char* name = !strcmp(mode,"missing") ? "finalearrival" : "FinaleArrival";
    const char* filter = !strcmp(mode,"match") || !strcmp(mode,"ambiguous") ? "ModelObject" :
        (!strcmp(mode,"wrong_class") ? "SensorArea" : "");
    unsigned int retryable = 0;
    ++t->reads;
    if (id != DLUMA_PRIVATE_LUA_WORLD_MARKER_POSITION || qn != sizeof(*request) ||
        rn != sizeof(*out) || !request || !out || request->map_generation != t->generation ||
        !error || error->struct_size != sizeof(*error) ||
        strcmp(request->exact_name,name) || strcmp(request->expected_class,filter)) {
        t->bad_call=1;
        return 0;
    }
    if (!strcmp(mode,"legacy")) problem="invalid_argument";
    else if (!strcmp(mode,"wrong_thread")) { problem="wrong_thread"; retryable=1; }
    else if (!strcmp(mode,"missing")) { problem="not_found"; retryable=1; }
    else if (!strcmp(mode,"ambiguous")) problem="ambiguous";
    else if (!strcmp(mode,"wrong_class")) problem="wrong_object_class";
    else if (!strcmp(mode,"no_receiver")) { problem="world_position_unavailable"; retryable=1; }
    else if (!strcmp(mode,"indexing")) { problem="world_index_not_ready"; retryable=1; }
    else if (!strcmp(mode,"stale")) { problem="stale_map_generation"; retryable=1; }
    if (problem) {
        strcpy(error->code,problem);
        error->retryable=retryable;
        return 0;
    }
    out->struct_size=sizeof(*out);
    out->x=14.5f; out->y=-6.0f; out->z=32.25f;
    if (!strcmp(mode,"malformed")) out->x=NAN;
    return 1;
}

static int event(const DlumaLua54Api* api, void* script, uint32_t kind, const TestHost* t)
{
    DlumaLua54Event e={0};
    e.struct_size=sizeof(e);
    e.kind=kind;
    e.map_generation=t->generation;
    e.project=t->mode;
    e.map="DemoMap";
    return api->begin_pump(script) && api->dispatch(script,&e)==1;
}

static int run(const DlumaLua54Api* api, const char* src, size_t length, const char* mode)
{
    TestHost t={mode,0,0,0,17};
    DlumaLua54ScriptConfig c={0};
    void* script;
    int ok;
    unsigned reads=strcmp(mode,"denied") && strcmp(mode,"no_map") && strcmp(mode,"invalid");
    c.struct_size=sizeof(c);
    c.scope=DLUMA_LUA54_SCOPE_MAP;
    c.map_generation=t.generation;
    if (strcmp(mode,"denied")) c.approved_permissions=DLUMA_LUA54_PERMISSION_WORLD_QUERY;
    c.owner_id=5; c.source_fingerprint=6;
    c.instruction_limit=200000; c.memory_limit_bytes=512U*1024U; c.wall_clock_limit_ms=100;
    c.id="test.world.marker_position"; c.name="Named marker position fixture"; c.version="1.0.0";
    c.permissions="world.query"; c.file_path="world_marker_position.lua";
    c.project=mode; c.map=strcmp(mode,"no_map") ? "DemoMap" : ""; c.workshop_id="";
    c.loader_version="0.6.0pre"; c.is_player=1;
    c.host_user=&t; c.host.struct_size=sizeof(c.host);
    c.host.clock_ms=no_clock; c.host.log=log_text; c.host.capabilities=no_caps;
    c.host.capability_query=no_cap; c.host.config_get=no_config;
    c.host.module_load=no_module; c.host.module_release=no_release; c.host.api_invoke=invoke;
    script=api->create_script(&c);
    if (!script) return 0;
    ok=api->load_script(script,src,length);
    if (ok && !strcmp(mode,"lifecycle")) {
        reads=2;
        ok=event(api,script,DLUMA_LUA54_EVENT_MAP_LOAD,&t) &&
           event(api,script,DLUMA_LUA54_EVENT_MAP_UNLOAD,&t);
        ++t.generation;
        ok=ok && event(api,script,DLUMA_LUA54_EVENT_MAP_LOAD,&t);
    }
    api->destroy_script(script);
    if (!ok || t.bad_call || t.errors || t.reads!=reads) {
        fprintf(stderr,"%s: reads %u expected %u, errors %u, bad call %u\n",mode,t.reads,reads,t.errors,t.bad_call);
        return 0;
    }
    printf("PASS marker %s\n",mode);
    return 1;
}

int main(int argc, char** argv)
{
    static const char* const modes[]={
        "success","match","denied","no_map","invalid","legacy","wrong_thread","missing",
        "ambiguous","wrong_class","no_receiver","indexing","stale","malformed","lifecycle"
    };
    DlumaLua54Api api={0};
    FILE* fixture;
    char src[8192];
    size_t length,i;
    if (argc!=2 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION,&api,sizeof(api))) return 2;
    fixture=fopen(argv[1],"rb");
    if (!fixture) return 2;
    length=fread(src,1,sizeof(src),fixture);
    if (length==sizeof(src) || !feof(fixture) || ferror(fixture)) { fclose(fixture); return 2; }
    fclose(fixture);
    for (i=0;i<sizeof(modes)/sizeof(*modes);++i)
        if (!run(&api,src,length,modes[i])) return 1;
    return 0;
}
