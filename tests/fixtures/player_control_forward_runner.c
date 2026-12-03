/* Use the compiled Lua helper with the exact copied request/result shape. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct TestHost {
    const char* mode;
    unsigned reads, bad_call, errors;
    uint32_t generation;
    int use_position;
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
    const uint32_t* generation = q;
    DlumaLua54Vec3* out = r;
    ++t->reads;
    if (id != (t->use_position ? 0xFFFF0008U : 0xFFFF0007U) || qn != sizeof(*generation) || rn != sizeof(*out) ||
        !generation || !out || *generation != t->generation || !error ||
        error->struct_size != sizeof(*error)) { t->bad_call=1; return 0; }
    if (!strcmp(t->mode,"retired") || !strcmp(t->mode,"missing")) {
        strcpy(error->code,!strcmp(t->mode,"retired") ?
            "stale_map_generation" : (t->use_position ?
                "player_position_unavailable" : "player_control_forward_unavailable"));
        error->retryable=1;
        return 0;
    }
    if (!strcmp(t->mode,"legacy") || !strcmp(t->mode,"unsupported")) {
        strcpy(error->code,!strcmp(t->mode,"legacy") ? "invalid_argument" : "unsupported_capability");
        return 0;
    }
    out->struct_size = sizeof(*out);
    out->x = t->use_position ? 23.5f : 0.0f;
    out->y = t->use_position ? -42.0f : -0.6f;
    out->z = t->use_position ? 5.25f : 0.8f;
    if (!strcmp(t->mode,"origin")) out->x = out->y = out->z = 0;
    if (!strcmp(t->mode,"malformed_range")) out->z = -1000001.0f;
    if (!strcmp(t->mode,"malformed_size")) --out->struct_size;
    if (!strcmp(t->mode,"malformed_nan")) out->y = NAN;
    if (!strcmp(t->mode,"malformed_norm")) out->x = 1.0f;
    return 1;
}

static int event(const DlumaLua54Api* api, void* script, uint32_t kind, const TestHost* t)
{
    DlumaLua54Event e={0};
    e.struct_size=sizeof(e);
    e.kind=kind;
    e.map_generation=t->generation;
    /* Per-frame fixture context retains the position/direction selector. */
    e.project=NULL;
    e.map="DemoMap";
    return api->begin_pump(script) && api->dispatch(script,&e)==1;
}

static int run(const DlumaLua54Api* api, const char* src, size_t length, const char* mode, int use_position)
{
    TestHost t={mode,0,0,0,17,use_position};
    DlumaLua54ScriptConfig c={0};
    char project[64];
    void* script;
    int ok;
    unsigned reads=strcmp(mode,"denied") && strcmp(mode,"editor") &&
        strcmp(mode,"no_map") && strcmp(mode,"invalid_argument");
    c.struct_size=sizeof(c);
    c.scope=DLUMA_LUA54_SCOPE_MAP;
    c.map_generation=t.generation;
    if (strcmp(mode,"denied")) c.approved_permissions=DLUMA_LUA54_PERMISSION_PLAYER_READ;
    c.owner_id=5; c.source_fingerprint=6;
    c.instruction_limit=200000; c.memory_limit_bytes=512U*1024U; c.wall_clock_limit_ms=100;
    c.id="test.player.control_forward"; c.name="Control forward fixture"; c.version="1.0.0";
    c.permissions="game.read,player.read"; c.file_path="player_control_forward.lua";
    snprintf(project,sizeof(project),"%s%s",use_position ? "position__" : "",mode);
    c.project=project; c.map=strcmp(mode,"no_map") ? "DemoMap" : ""; c.workshop_id="";
    c.loader_version="0.6.0pre"; c.is_editor=!strcmp(mode,"editor"); c.is_player=!c.is_editor;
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
    printf("PASS %s %s\n",use_position ? "position" : "forward",mode);
    return 1;
}

int main(int argc, char** argv)
{
    static const char* const modes[]={
        "success","denied","editor","no_map","invalid_argument","retired","missing","legacy",
        "unsupported","malformed_size","malformed_nan","malformed_norm","lifecycle"
    };
    DlumaLua54Api api={0};
    FILE* fixture;
    char src[32768];
    size_t length,i;
    if (argc!=2 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION,&api,sizeof(api))) return 2;
    fixture=fopen(argv[1],"rb");
    if (!fixture) return 2;
    length=fread(src,1,sizeof(src),fixture);
    if (length==sizeof(src) || !feof(fixture) || ferror(fixture)) {
        fprintf(stderr,"Could not read the complete Lua fixture (limit %zu bytes)\n",sizeof(src)-1);
        fclose(fixture);
        return 2;
    }
    fclose(fixture);
    for (i=0;i<sizeof(modes)/sizeof(*modes);++i)
        if (!run(&api,src,length,modes[i],0)) return 1;
    for (i=0;i<sizeof(modes)/sizeof(*modes);++i)
        if (strcmp(modes[i],"malformed_norm") && !run(&api,src,length,modes[i],1)) return 1;
    if (!run(&api,src,length,"malformed_range",1) || !run(&api,src,length,"origin",1)) return 1;
    return 0;
}
