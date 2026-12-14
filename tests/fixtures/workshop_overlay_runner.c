/* Dispatches the shipped Workshop Lua sample through the compiled helper. */
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"
#include "../../sdk/c/dluma_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

static const char sample_id[]="example.workshop.overlay";
static const char other_id[]="test.workshop.unrelated";
static const char project[]="OverlayFixture", map_name[]="SameRoom";
static const char other_source[]=
    "local m=dluma.mod(); assert(m:handle('continue',function() "
    "dluma.log('info','unrelated action ran') end)); return m";

typedef struct Fixture {
    char trace[12], log[320];
    unsigned trace_size, registrations, errors, invalid;
    uint64_t now;
    char fail_op;
    const char* fail_code;
    int fail_reset;
} Fixture;

static uint64_t clock_ms(void* user) { return ((Fixture*)user)->now; }
static uint32_t caps(void* user) { return DLUMA_LUA54_CAP_LUA_RUNTIME; }
static int no_cap(void* u,uint32_t id,uint32_t* c,uint32_t* r,char* s,
                  uint32_t size,DlumaLua54Error* e) { return 0; }
static int no_config(void* u,const char* k,uint32_t* t,char* v,uint32_t cap,DlumaLua54Error* e) { return 0; }
static int no_module(void* u,const char* k,const char** s,size_t* n,void** token,DlumaLua54Error* e) { return 0; }
static void no_release(void* u,void* token) {}
static void log_text(void* user,const char* level,const char* message)
{
    Fixture* f=user;
    size_t a=strlen(f->log), b=strlen(message);
    if (!strcmp(level,"error")) { ++f->errors; fprintf(stderr,"%s\n",message); }
    if (a+b+2>sizeof(f->log)) { ++f->invalid; return; }
    if (a) f->log[a++]='\n';
    memcpy(f->log+a,message,b+1);
}
static int subscribe(void* user,uint32_t token,uint32_t kind,const char* name,DlumaLua54Error* error)
{
    Fixture* f=user;
    static const char* const names[]={"show-static","play","hide","release","continue"};
    unsigned i;
    if (!token || kind!=DLUMA_LUA54_EVENT_MOD_HANDLER) return 0;
    for (i=0;i<sizeof(names)/sizeof(names[0]);++i) {
        if (!strcmp(name,names[i]) && !(f->registrations&(1U<<i))) {
            f->registrations|=1U<<i;
            return 1;
        }
    }
    return 0;
}
static int unsubscribe(void* user,uint32_t token,uint32_t kind,const char* name,DlumaLua54Error* error)
{ return token && kind==DLUMA_LUA54_EVENT_MOD_HANDLER && name && *name; }

static int matches(DlumaStringView view,const char* text)
{ return view.data && view.size==strlen(text) && !memcmp(view.data,text,(size_t)view.size); }

static int invoke(void* user,uint32_t op,const void* request,uint32_t qn,
                  void* result,uint32_t rn,DlumaLua54Error* error)
{
    Fixture* f=user;
    const DlumaHudVisibilityRequest* q=request;
    DlumaBoolResult* out=result;
    DlumaStringView screen,target;
    char mark;
    if (op==14008U && qn==sizeof(DlumaHudNamedRequest)) {
        const DlumaHudNamedRequest* named=request;
        if (named->struct_size!=qn || named->struct_version!=1U ||
            !matches(named->name,"ShowOverlay")) goto invalid;
        screen=named->screen; target=named->target; mark='P';
    } else if (op>=14001U && op<=14003U && qn==sizeof(*q)) {
        if (q->struct_size!=qn || q->struct_version!=1U) goto invalid;
        screen=q->screen; target=q->target; mark="SHR"[op-14001U];
    } else goto invalid;
    if (!matches(screen,"HUD.xui") || !matches(target,"/WorkshopEffects/OverlayGroup/I_Overlay") ||
        rn!=sizeof(*out) || out->struct_size!=rn || out->struct_version!=1U ||
        f->trace_size+1U>=sizeof(f->trace)) goto invalid;
    f->trace[f->trace_size++]=mark;
    f->trace[f->trace_size]=0;
    if (mark==f->fail_op || (mark=='R' && f->fail_reset)) {
        strcpy(error->code,mark==f->fail_op ? f->fail_code : "not_ready");
        return 0;
    }
    out->value=1U;
    return 1;
invalid:
    ++f->invalid;
    return 0;
}

static DlumaLua54ByteView view(const char* text)
{
    DlumaLua54ByteView result={text,strlen(text)};
    return result;
}

static int step(const DlumaLua54Api* api,void* script,Fixture* f,uint32_t kind,
                const char* id,const char* name,const char* trace,const char* message)
{
    DlumaLua54Event e={0};
    f->trace_size=0;
    f->trace[0]=f->log[0]=0;
    e.struct_size=sizeof(e);
    e.kind=kind;
    e.map_generation=17;
    e.project=project;
    e.map=map_name;
    f->now+=50;
    if (kind==DLUMA_LUA54_EVENT_MOD_HANDLER) {
        e.name=name;
        e.handler_source_kind=1;
        e.quest_phase.struct_size=sizeof(e.quest_phase);
        e.quest_phase.map_generation=e.map_generation;
        e.quest_phase.provider=view(id);
        e.quest_phase.handler=view(name);
        e.quest_phase.quest_id=view("WorkshopOverlayQuest");
        e.quest_phase.phase_id=view("Demo");
        e.quest_phase.arguments_json=view("{}");
    }
    if (!api->begin_pump(script) || api->dispatch(script,&e)!=1 ||
        f->invalid || f->errors || strcmp(f->trace,trace) || strcmp(f->log,message)) {
        fprintf(stderr,"%s: operations '%s' (expected '%s'), log '%s' (expected '%s')\n",
                name ? name : "lifecycle",f->trace,trace,f->log,message);
        return 0;
    }
    return 1;
}

static void* load(const DlumaLua54Api* api,Fixture* f,const char* id,
                  const char* source,size_t length)
{
    DlumaLua54ScriptConfig c={0};
    void* script;
    c.struct_size=sizeof(c);
    c.scope=DLUMA_LUA54_SCOPE_PROJECT;
    c.map_generation=17U;
    c.approved_permissions=DLUMA_LUA54_PERMISSION_UI_OVERLAY | DLUMA_LUA54_PERMISSION_QUEST_PHASE_HANDLE;
    c.capabilities=caps(NULL);
    c.owner_id=!strcmp(id,sample_id) ? 123U : 124U;
    c.source_fingerprint=456U;
    c.instruction_limit=200000U;
    c.memory_limit_bytes=512U*1024U;
    c.wall_clock_limit_ms=100U;
    c.id=id; c.name="Workshop overlay fixture"; c.version="1.0.0";
    c.permissions="ui.overlay,quest.phase.handle";
    c.file_path="main.lua"; c.project=project; c.map=map_name;
    c.workshop_id=""; c.loader_version="0.6.0pre"; c.is_player=1;
    c.host_user=f;
    c.host.struct_size=sizeof(c.host);
    c.host.clock_ms=clock_ms; c.host.log=log_text; c.host.capabilities=caps;
    c.host.api_invoke=invoke; c.host.capability_query=no_cap;
    c.host.config_get=no_config; c.host.module_load=no_module; c.host.module_release=no_release;
    c.host.subscription_added=subscribe; c.host.subscription_removed=unsubscribe;
    script=api->create_script(&c);
    if (script && !api->load_script(script,source,length)) {
        api->destroy_script(script);
        script=NULL;
    }
    return script;
}

int main(int argc,char** argv)
{
    DlumaLua54Api api={0};
    Fixture f={0};
    void* sample=NULL,*other=NULL;
    char source[8192];
    FILE* file;
    size_t length;
    int ok=0;
    if (argc!=2 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION,&api,sizeof(api))) return 2;
    file=fopen(argv[1],"rb");
    if (!file) { fprintf(stderr,"missing Workshop overlay example\n"); return 2; }
    length=fread(source,1,sizeof(source),file);
    ok=length<sizeof(source) && feof(file) && !ferror(file);
    fclose(file);
    if (!ok) return 2;
    ok=0;
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"failed: %s\n",#expr); goto done; } } while(0)
#define ACTION(n,t,m) CHECK(step(&api,sample,&f,DLUMA_LUA54_EVENT_MOD_HANDLER,sample_id,(n),(t),"workshop overlay: " m))
#define REST() CHECK(step(&api,other,&f,DLUMA_LUA54_EVENT_MOD_HANDLER,other_id,"continue","","unrelated action ran"))
#define MAP(k) CHECK(step(&api,sample,&f,(k),NULL,NULL,"",""))
    sample=load(&api,&f,sample_id,source,length);
    CHECK(sample);
    other=load(&api,&f,other_id,other_source,sizeof(other_source)-1U);
    CHECK(other && f.registrations==31U);
    MAP(DLUMA_LUA54_EVENT_MAP_LOAD);
    ACTION("show-static","S","show accepted");
    ACTION("play","SP","play accepted");
    ACTION("hide","H","hide accepted");
    ACTION("release","R","release accepted");
    ACTION("release","","nothing to release");
    puts("PASS show, authored leaf play, hide and caller-only release");

    f.fail_op='S'; f.fail_code="not_found";
    ACTION("play","S","show skipped (not_found)");
    REST();
    f.fail_op=0;
    ACTION("show-static","S","show accepted");
    f.fail_op='S'; f.fail_code="invalid_argument";
    ACTION("play","SR","show skipped (invalid_argument)\nworkshop overlay: release accepted");
    REST();
    f.fail_op=0;
    puts("PASS absent and ambiguous routes fail locally without fuzzy retry");

    f.fail_op='P'; f.fail_code="unsupported_capability";
    ACTION("play","SPR","play skipped (unsupported_capability)\nworkshop overlay: release accepted");
    REST();
    ACTION("show-static","S","show accepted");
    f.fail_code="xui_result_uncertain"; f.fail_reset=1;
    ACTION("play","SPR","play skipped (xui_result_uncertain)\nworkshop overlay: release skipped (not_ready)");
    REST();
    f.fail_reset=0; f.fail_op=0;
    ACTION("release","R","release accepted");
    puts("PASS playback failures release only the sample rule when available; other action continues");

    ACTION("play","SP","play accepted");
    MAP(DLUMA_LUA54_EVENT_MAP_UNLOAD);
    MAP(DLUMA_LUA54_EVENT_MAP_LOAD);
    ACTION("release","","nothing to release");
    ACTION("show-static","S","show accepted");
    MAP(DLUMA_LUA54_EVENT_UNLOAD);
    puts("PASS same-name map reload and script unload make no stale HUD call");
    ok=1;
done:
    if (sample && !api.destroy_script(sample)) ok=0;
    if (other && !api.destroy_script(other)) ok=0;
    return ok ? 0 : 1;
}
