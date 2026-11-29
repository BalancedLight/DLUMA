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

typedef struct WorkshopAudio {
    uint32_t generation;
    unsigned subscriptions, invalid, errors, count;
    char trace[8], log[96];
    const char *marker, *cue, *marker_issue, *audio_issue;
    float x, gain;
} WorkshopAudio;

static void workshop_log(void* user,const char* level,const char* text)
{
    WorkshopAudio* f=user;
    if (!strcmp(level,"error")) { ++f->errors; fprintf(stderr,"%s\n",text); }
    if (f->log[0] || strlen(text)>=sizeof(f->log)) { ++f->invalid; return; }
    strcpy(f->log,text);
}
static int workshop_subscription(void* user,uint32_t token,uint32_t kind,
                                 const char* name,DlumaLua54Error* error)
{
    WorkshopAudio* f=user;
    if (!token || kind!=DLUMA_LUA54_EVENT_MOD_HANDLER || strcmp(name,"play-at-marker"))
        return 0;
    ++f->subscriptions;
    return 1;
}
static int workshop_unsubscribe(void* user,uint32_t token,uint32_t kind,
                                const char* name,DlumaLua54Error* error)
{
    WorkshopAudio* f=user;
    if (!token || kind!=DLUMA_LUA54_EVENT_MOD_HANDLER || strcmp(name,"play-at-marker") || f->subscriptions!=1)
        return 0;
    --f->subscriptions;
    return 1;
}

static int workshop_invoke(void* user,uint32_t op,const void* q,uint32_t qn,
                           void* r,uint32_t rn,DlumaLua54Error* error)
{
    WorkshopAudio* f=user;
    const char* problem=NULL;
    if (f->count+1U>=sizeof(f->trace) || error->struct_size!=sizeof(*error)) goto bad;
    if (op==DLUMA_PRIVATE_LUA_WORLD_MARKER_POSITION) {
        const DlumaLua54MarkerPositionRequest* req=q;
        DlumaLua54Vec3* value=r;
        f->trace[f->count++]='M';
        if (qn!=sizeof(*req) || rn!=sizeof(*value) || req->map_generation!=f->generation ||
            strcmp(req->exact_name,f->marker) || strcmp(req->expected_class,"ModelObject")) goto bad;
        problem=f->marker_issue;
        if (!problem) {
            value->struct_size=sizeof(*value);
            value->x=f->x; value->y=8.0f; value->z=25.0f;
        }
    } else if (op==DLUMA_PRIVATE_LUA_AUDIO_PLAY_3D) {
        const DlumaPositionalAudioRequest* req=q;
        uint32_t* accepted=r;
        f->trace[f->count++]='P';
        if (qn!=sizeof(*req) || rn!=sizeof(*accepted) || req->map_generation!=f->generation ||
            *accepted || !dluma_positional_audio_request_valid(req) ||
            strcmp(req->event,f->cue) || req->volume!=f->gain || req->point.x!=f->x ||
            req->point.y!=8.0f || req->point.z!=25.0f) goto bad;
        problem=f->audio_issue;
        if (!problem) *accepted=1U;
    } else goto bad; /* Any attempted 2D fallback or unrelated call fails the fixture. */
    f->trace[f->count]=0;
    if (problem) { strcpy(error->code,problem); return 0; }
    return 1;
bad:
    ++f->invalid;
    return 0;
}

static DlumaLua54ByteView workshop_view(const char* text)
{
    DlumaLua54ByteView value={text,strlen(text)};
    return value;
}

static int workshop_dispatch(const DlumaLua54Api* api,void* script,WorkshopAudio* f,
                             uint32_t kind,const char* args,const char* trace,const char* message)
{
    DlumaLua54Event e={0};
    int result;
    f->count=0; f->trace[0]=f->log[0]=0;
    e.struct_size=sizeof(e);
    e.kind=kind;
    e.map_generation=f->generation;
    e.project="WorkshopAudioFixture";
    e.map="SameRoom";
    if (kind==DLUMA_LUA54_EVENT_MOD_HANDLER) {
        e.name="play-at-marker";
        e.handler_source_kind=1;
        e.quest_phase.struct_size=sizeof(e.quest_phase);
        e.quest_phase.map_generation=f->generation;
        e.quest_phase.provider=workshop_view("example.workshop.marker.audio");
        e.quest_phase.handler=workshop_view(e.name);
        e.quest_phase.quest_id=workshop_view("MarkerAudioQuest");
        e.quest_phase.phase_id=workshop_view("PlayCue");
        e.quest_phase.arguments_json=workshop_view(args);
    }
    if (!api->begin_pump(script)) return 0;
    result=api->dispatch(script,&e);
    if (result<0 || (args && result!=1) || f->invalid || f->errors ||
        strcmp(f->trace,trace) || strcmp(f->log,message)) {
        fprintf(stderr,"Workshop event %u result %d: trace '%s' (wanted '%s'), log '%s' (wanted '%s')\n",
                kind,result,f->trace,trace,f->log,message);
        return 0;
    }
    return 1;
}

static int run_workshop(const DlumaLua54Api* api,const char* source,size_t length)
{
    static const char bell[]="{\"marker\":\"WorkshopBellMarker\",\"cue\":\"Workshop_Bell\",\"volume\":0.75}";
    static const char gate[]="{\"marker\":\"WorkshopGateMarker\",\"cue\":\"Workshop_Gate\"}";
    WorkshopAudio f={0};
    DlumaLua54ScriptConfig c={0};
    static const char* const marker_failures[]={"not_found","ambiguous","wrong_object_class",
        "world_index_not_ready","stale_map_generation","unsupported_capability"};
    static const char* const audio_failures[]={"audio_cue_unavailable","audio_not_ready","audio_start_unconfirmed"};
    unsigned i;
    void* script;
    int ok=0;
    char error_line[96];
    f.generation=17; f.marker="WorkshopBellMarker"; f.cue="Workshop_Bell"; f.x=-12.5f; f.gain=0.75f;
    c.struct_size=sizeof(c); c.scope=DLUMA_LUA54_SCOPE_PROJECT; c.map_generation=f.generation;
    c.approved_permissions=DLUMA_LUA54_PERMISSION_WORLD_QUERY | DLUMA_LUA54_PERMISSION_AUDIO_PLAY |
        DLUMA_LUA54_PERMISSION_QUEST_PHASE_HANDLE;
    c.owner_id=91U; c.source_fingerprint=12U; c.instruction_limit=200000U;
    c.memory_limit_bytes=512U*1024U; c.wall_clock_limit_ms=100U;
    c.id="example.workshop.marker.audio"; c.name="Workshop Marker Audio Example";
    c.version="1.0.0"; c.permissions="world.query,audio.play,quest.phase.handle";
    c.project="WorkshopAudioFixture"; c.map="SameRoom"; c.file_path="main.lua";
    c.workshop_id=""; c.loader_version="0.6.0pre"; c.is_player=1;
    c.host_user=&f; c.host.struct_size=sizeof(c.host);
    c.host.clock_ms=no_clock; c.host.log=workshop_log; c.host.capabilities=caps;
    c.host.capability_query=no_cap; c.host.config_get=no_config; c.host.module_load=no_module;
    c.host.module_release=no_release; c.host.api_invoke=workshop_invoke;
    c.host.subscription_added=workshop_subscription; c.host.subscription_removed=workshop_unsubscribe;
    script=api->create_script(&c);
    if (!script) return 0;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"workshop: %s\n",#expr); goto done; } } while(0)
#define MAP(k) CHECK(workshop_dispatch(api,script,&f,(k),NULL,"",""))
#define ACTION(a,t,m) CHECK(workshop_dispatch(api,script,&f,DLUMA_LUA54_EVENT_MOD_HANDLER,(a),(t),(m)))
    CHECK(api->load_script(script,source,length) && f.subscriptions==1);
    MAP(DLUMA_LUA54_EVENT_MAP_LOAD);
    ACTION(bell,"MP","marker audio: positional submission accepted");
    puts("PASS Workshop quest reads the exact class and submits its copied XYZ and gain");
    ACTION("{\"marker\":\"WorkshopBellMarker\",\"cue\":\"Workshop_Bell\",\"bus\":\"ui\"}",
        "","marker audio: arguments skipped (invalid_argument)");
    for (i=0;i<sizeof(marker_failures)/sizeof(marker_failures[0]);++i) {
        f.marker_issue=marker_failures[i];
        snprintf(error_line,sizeof(error_line),"marker audio: marker skipped (%s)",f.marker_issue);
        ACTION(bell,"M",error_line);
    }
    f.marker_issue=NULL;
    puts("PASS Workshop quest never starts audio for refused markers or unexpected arguments");
    for (i=0;i<sizeof(audio_failures)/sizeof(audio_failures[0]);++i) {
        f.audio_issue=audio_failures[i];
        snprintf(error_line,sizeof(error_line),"marker audio: audio skipped (%s)",f.audio_issue);
        ACTION(bell,"MP",error_line);
    }
    f.audio_issue=NULL;
    puts("PASS Workshop quest reports audio failure without retry or 2D fallback");
    MAP(DLUMA_LUA54_EVENT_MAP_UNLOAD);
    ACTION(bell,"","marker audio: map skipped (not_ready)");
    ++f.generation;
    f.x=32.0f; /* The same named marker moved in the same-name reload. */
    MAP(DLUMA_LUA54_EVENT_MAP_LOAD);
    ACTION(bell,"MP","marker audio: positional submission accepted");
    f.marker="WorkshopGateMarker"; f.cue="Workshop_Gate"; f.x=64.0f; f.gain=1.0f;
    ACTION(gate,"MP","marker audio: positional submission accepted");
    MAP(DLUMA_LUA54_EVENT_UNLOAD);
    puts("PASS Workshop quest uses a fresh marker and default gain after same-name reload");
    ok=1;
done:
#undef ACTION
#undef MAP
#undef CHECK
    if (!api->destroy_script(script) || f.subscriptions) {
        fputs("Workshop fixture subscription teardown failed\n",stderr);
        ok=0;
    }
    return ok;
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
    if (argc<2 || argc>3 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION,&api,sizeof(api))) return 2;
    fixture=fopen(argv[1],"rb");
    if (!fixture) return 2;
    length=fread(src,1,sizeof(src),fixture);
    if (length==sizeof(src) || !feof(fixture) || ferror(fixture)) { fclose(fixture); return 2; }
    fclose(fixture);
    for (i=0;i<sizeof(modes)/sizeof(*modes);++i)
        if (!run(&api,src,length,modes[i])) return 1;
    if (argc==3) {
        fixture=fopen(argv[2],"rb");
        if (!fixture) return 2;
        length=fread(src,1,sizeof(src),fixture);
        if (length==sizeof(src) || !feof(fixture) || ferror(fixture)) { fclose(fixture); return 2; }
        fclose(fixture);
        if (!run_workshop(&api,src,length)) return 1;
    }
    return 0;
}
