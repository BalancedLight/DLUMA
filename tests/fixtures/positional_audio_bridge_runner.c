/* Use the compiled Lua helper with the positional one-shot request/result shape. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"
#include "game/dlw_audio_positional.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct TestHost {
    const char* mode;
    unsigned reads, bad_call, errors;
    uint32_t generation;
    unsigned radio_reads;
} TestHost;

static uint64_t no_clock(void* user) { return 0; }
static void log_text(void* user, const char* level, const char* message)
{
    TestHost* host = user;
    if (!strcmp(level,"error")) { ++host->errors; fprintf(stderr,"%s\n",message); }
}
static uint32_t caps(void* user) { return DLUMA_LUA54_CAP_AUDIO_RADIO_DIALOG; }
static int radio(void* user, const DlumaLua54RadioDialogRequest* req, DlumaLua54Error* error)
{
    TestHost* t=user;
    ++t->radio_reads;
    if (!req || req->struct_size!=sizeof(*req) || strcmp(req->speaker,"Announcer") ||
        strcmp(req->group,"scene_test") || strcmp(t->mode,"radio")) {
        t->bad_call=1;
        return 0;
    }
    return 1;
}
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
    TestHost* t=user;
    const DlumaPositionalAudioRequest* req=q;
    uint32_t* result=r;
    const char* problem=NULL;
    const char* event=!strcmp(t->mode,"missing") ? "nothing_here" : "known.wav";
    unsigned retryable=0;
    float gain=1.0f;
    ++t->reads;
    if (id!=DLUMA_PRIVATE_LUA_AUDIO_PLAY_3D || qn!=sizeof(*req) || rn!=sizeof(*result) ||
        !req || !result || req->map_generation!=t->generation ||
        !error || error->struct_size!=sizeof(*error) || strcmp(req->event,event))
        goto unexpected;
    if (!strcmp(t->mode,"coords")) {
        if (req->point.x!=-1000000.0f || req->point.y!=1000000.0f || req->point.z!=0) goto unexpected;
    } else if (req->point.x!=-12.5f || req->point.y!=0 || req->point.z!=25.0f) goto unexpected;
    if (!strcmp(t->mode,"authored")) gain=0.75f;
    if (!strcmp(t->mode,"gain_edges")) gain=t->reads==1 ? 0.0f : 2.0f;
    if (req->volume!=gain || *result!=0 || !dluma_positional_audio_request_valid(req)) goto unexpected;
    if (!strcmp(t->mode,"legacy")) problem="invalid_argument";
    else if (!strcmp(t->mode,"missing")) problem="audio_cue_unavailable";
    else if (!strcmp(t->mode,"not_ready")) { problem="audio_not_ready"; retryable=1; }
    else if (!strcmp(t->mode,"wrong_thread")) { problem="wrong_thread"; retryable=1; }
    else if (!strcmp(t->mode,"stale")) problem="stale_map_generation";
    else if (!strcmp(t->mode,"uncertain")) problem="audio_start_unconfirmed";
    if (problem) {
        strcpy(error->code,problem);
        error->retryable=retryable;
        return 0;
    }
    if (strcmp(t->mode,"no_ack")) *result=1;
    return 1;
unexpected:
    t->bad_call=1;
    return 0;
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
    TestHost t={mode,0,0,0,17,0};
    DlumaLua54ScriptConfig c={0};
    void* script;
    int ok;
    unsigned reads=strcmp(mode,"denied") && strcmp(mode,"no_map") && strcmp(mode,"invalid") &&
        strcmp(mode,"global") && strcmp(mode,"editor");
    if (!strcmp(mode,"gain_edges")) reads=2;
    c.struct_size=sizeof(c);
    c.scope=!strcmp(mode,"map_scope") ? DLUMA_LUA54_SCOPE_MAP :
        (!strcmp(mode,"global") ? DLUMA_LUA54_SCOPE_GLOBAL : DLUMA_LUA54_SCOPE_PROJECT);
    c.map_generation=t.generation;
    if (strcmp(mode,"denied")) c.approved_permissions=DLUMA_LUA54_PERMISSION_AUDIO_PLAY;
    c.owner_id=5; c.source_fingerprint=6;
    c.instruction_limit=200000; c.memory_limit_bytes=512U*1024U; c.wall_clock_limit_ms=100;
    c.id="test.audio.play_3d"; c.name="Positional one-shot fixture"; c.version="1.0.0";
    c.permissions="audio.play"; c.file_path="positional_audio_bridge.lua";
    c.project=mode; c.map=strcmp(mode,"no_map") ? "DemoMap" : ""; c.workshop_id="";
    c.loader_version="0.6.0pre"; c.is_editor=!strcmp(mode,"editor"); c.is_player=!c.is_editor;
    c.host_user=&t; c.host.struct_size=sizeof(c.host);
    c.host.clock_ms=no_clock; c.host.log=log_text; c.host.capabilities=caps; c.capabilities=caps(NULL);
    c.host.capability_query=no_cap; c.host.config_get=no_config;
    c.host.module_load=no_module; c.host.module_release=no_release; c.host.api_invoke=invoke; c.host.radio_dialog=radio;
    script=api->create_script(&c);
    if (!script) return 0;
    ok=api->load_script(script,src,length);
    if (ok && !strcmp(mode,"lifecycle")) {
        reads=2;
        ok=event(api,script,DLUMA_LUA54_EVENT_MAP_LOAD,&t) &&
           event(api,script,DLUMA_LUA54_EVENT_MAP_UNLOAD,&t);
        ++t.generation;
        ok=ok && event(api,script,DLUMA_LUA54_EVENT_MAP_LOAD,&t) &&
            event(api,script,DLUMA_LUA54_EVENT_UNLOAD,&t);
        ++t.generation;
        /* Even a malformed host reannouncing a map cannot reopen an owner. */
        ok=ok && event(api,script,DLUMA_LUA54_EVENT_MAP_LOAD,&t);
    }
    api->destroy_script(script);
    if (!ok || t.bad_call || t.errors || t.reads!=reads ||
        t.radio_reads!=(unsigned)(!strcmp(mode,"radio"))) {
        fprintf(stderr,"%s: reads %u expected %u, errors %u, bad call %u\n",mode,t.reads,reads,t.errors,t.bad_call);
        return 0;
    }
    printf("PASS audio %s\n",mode);
    return 1;
}

int main(int argc, char** argv)
{
    static const char* const modes[]={
        "success","map_scope","authored","gain_edges","coords","missing","invalid","no_map","denied",
        "global","editor","legacy","not_ready","wrong_thread","stale","uncertain","no_ack","radio","lifecycle"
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
