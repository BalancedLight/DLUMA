/* Drives real Lua userdata and existing host callbacks, with fake world state. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct World {
    const char* mode;
    uint32_t generation;
    unsigned finds, infos, positions;
    int reload_ok, errors;
} World;

static uint64_t clock_ms(void* u) { return 1000; }
static void log_text(void* u, const char* level, const char* msg)
{
    World* w = u;
    if (strcmp(level, "error") == 0) { ++w->errors; fprintf(stderr, "%s\n", msg); }
    if (strcmp(msg, "reload-fixture-ok") == 0 || strcmp(msg, "inspect-reload-ok") == 0) w->reload_ok = 1;
}
static uint32_t caps(void* u) { return DLUMA_LUA54_CAP_WORLD_POSITION | DLUMA_LUA54_CAP_WORLD_FIND; }
static int no_cap(void* u, uint32_t id, uint32_t* c, uint32_t* r,
                  char* s, uint32_t size, DlumaLua54Error* e) { return 0; }
static int no_api(void* u, uint32_t id, const void* q, uint32_t qn,
                  void* r, uint32_t rn, DlumaLua54Error* e) { return 0; }
static int no_config(void* u, const char* k, uint32_t* t, char* v,
                     uint32_t cap, DlumaLua54Error* e) { return 0; }
static int no_module(void* u, const char* k, const char** s,
                     size_t* n, void** token, DlumaLua54Error* e) { return 0; }
static void no_release(void* u, void* token) {}
static const char* const names[] = {"near", "far", "decoy", "tie"};

static int fill(World* w, uint64_t id, DlumaLua54Object* o)
{
    if (id < 1 || id > 4) return 0;
    o->struct_size = sizeof(*o);
    o->handle_id = id;
    o->owner_id = 123;
    o->map_generation = w->generation;
    o->object_id = (int32_t)id;
    strcpy(o->name, names[id-1]);
    strcpy(o->class_name, id == 3 ? "Locator" :
        (!strcmp(w->mode,"inspect_ai_class") ? "AI" : "HumanAI"));
    return 1;
}
static int find(void* u, const char* name, const char* cls,
                DlumaLua54Object* o, DlumaLua54Error* e)
{
    World* w = u;
    unsigned i;
    ++w->finds;
    for (i=0; i<4; ++i)
        if (strcmp(name,names[i]) == 0) {
            if (!fill(w,i+1,o)) return 0;
            o->object_id = 0; /* The generated-contract find result omits this field. */
            return 1;
        }
    return 0;
}
static int info(void* u, uint64_t id, uint64_t owner, uint32_t gen,
                DlumaLua54Object* o, DlumaLua54Error* e)
{
    World* w = u;
    ++w->infos;
    if (owner != 123 || gen != w->generation ||
        (!strcmp(w->mode, "retired_during_read") && w->positions)) {
        strcpy(e->code, "stale_object_handle");
        e->retryable = 1;
        return 0;
    }
    if (!strcmp(w->mode,"inspect_lost") || !strcmp(w->mode,"inspect_unknown") ||
        !strcmp(w->mode,"inspect_host_stale")) {
        const int lost=!strcmp(w->mode,"inspect_lost");
        strcpy(e->code, lost ? "stale_object_handle" : (!strcmp(w->mode,"inspect_unknown")
            ? "unknown_object_handle" : "stale_map_generation"));
        e->retryable=(uint32_t)lost;
        return 0;
    }
    if (!fill(w,id,o)) return 0;
    if (!strcmp(w->mode,"inspect_foreign_snapshot")) ++o->owner_id;
    if (!strcmp(w->mode,"inspect_changed_name")) strcpy(o->name,"replacement");
    if (!strcmp(w->mode,"inspect_changed_class")) strcpy(o->class_name,"AI");
    if (!strcmp(w->mode,"inspect_bad_size")) --o->struct_size;
    if (!strcmp(w->mode,"inspect_negative_id")) o->object_id=-1;
    if (!strcmp(w->mode,"inspect_bad_stamp")) ++o->map_generation;
    if (!strcmp(w->mode,"inspect_zero")) o->object_id=0;
    if (!strcmp(w->mode,"inspect_changed_id") && w->infos==2) ++o->object_id;
    if (!strcmp(w->mode, "changed_identity")) ++o->map_generation;
    if (!strcmp(w->mode, "reused_id") && w->positions) ++o->object_id;
    return 1;
}
static int pos(void* u, uint64_t id, uint64_t owner, uint32_t gen,
               DlumaLua54Vec3* p, DlumaLua54Error* e)
{
    World* w = u;
    ++w->positions;
    if (owner != 123 || gen != w->generation || id == 3 ||
        (!strcmp(w->mode, "unreadable") && id == 2)) {
        strcpy(e->code, "world_position_unavailable");
        e->retryable = 1;
        return 0;
    }
    p->struct_size = sizeof(*p);
    /* "tie" is 3 units away in 3D, but closer if Y or Z is ignored. */
    p->x = id == 1 ? 3.0f : id == 2 ? 6.0f : -1.0f;
    p->y = p->z = id == 4 ? 2.0f : 0.0f;
    if (!strcmp(w->mode, "invalid_position")) p->x = NAN;
    return 1;
}
static int run(const DlumaLua54Api* api, const char* source, size_t n, const char* mode)
{
    World w = {0};
    DlumaLua54ScriptConfig c = {0};
    DlumaLua54Status status = {0};
    void* script;
    int ok;
    w.mode = mode;
    w.generation = strcmp(mode,"not_ready") == 0 ? 0 : 17;
    c.struct_size = sizeof(c);
    c.scope = DLUMA_LUA54_SCOPE_MAP;
    c.map_generation = w.generation;
    c.approved_permissions = (!strcmp(mode,"blocked") || !strcmp(mode,"inspect_denied"))
        ? 0 : DLUMA_LUA54_PERMISSION_WORLD_QUERY;
    c.capabilities = caps(NULL);
    if (!strcmp(mode, "unsupported")) c.capabilities &= ~DLUMA_LUA54_CAP_WORLD_POSITION;
    c.owner_id = 123;
    c.source_fingerprint = 456;
    c.instruction_limit = 200000;
    c.memory_limit_bytes = 512 * 1024;
    c.wall_clock_limit_ms = 100;
    c.id = "test.tracked.class";
    c.name = "Tracked class regression";
    c.version = "1.0.0";
    c.permissions = "world.query";
    c.file_path = "tracked_class.lua";
    c.project = mode;
    c.map = "SameRoom";
    c.workshop_id = "";
    c.loader_version = "0.6.0pre";
    c.is_player = 1;
    c.host_user = &w;
    c.host.struct_size = sizeof(c.host);
    c.host.clock_ms = clock_ms;
    c.host.log = log_text;
    c.host.capabilities = caps;
    c.host.capability_query = no_cap;
    c.host.api_invoke = no_api;
    c.host.config_get = no_config;
    c.host.module_load = no_module;
    c.host.module_release = no_release;
    c.host.world_find = find;
    if (strcmp(mode,"inspect_no_host")) c.host.world_get_info = info;
    c.host.world_get_position = pos;
    script = api->create_script(&c);
    if (!script) return 0;
    ok = api->load_script(script, source, n);
    if (ok && !strcmp(mode,"reload")) {
        DlumaLua54Event event = {0};
        event.struct_size = sizeof(event);
        event.kind = DLUMA_LUA54_EVENT_MAP_LOAD;
        event.map_generation = ++w.generation;
        event.map = "SameRoom";
        ok = api->begin_pump(script) && api->dispatch(script, &event) && w.reload_ok;
    }
    if (ok && (!strcmp(mode,"inspect_reload") || !strcmp(mode,"inspect_same_generation"))) {
        DlumaLua54Event event={0};
        event.struct_size=sizeof(event);
        event.kind=DLUMA_LUA54_EVENT_MAP_UNLOAD;
        event.map_generation=w.generation;
        event.map="SameRoom";
        event.project=mode;
        ok=api->begin_pump(script) && api->dispatch(script,&event)==1;
        event.kind=DLUMA_LUA54_EVENT_MAP_LOAD;
        if (!strcmp(mode,"inspect_reload")) event.map_generation=++w.generation;
        ok=ok && api->begin_pump(script) && api->dispatch(script,&event)==1 && w.reload_ok;
    }
    if (!ok) {
        status.struct_size = sizeof(status);
        if (api->get_status(script, &status))
            fprintf(stderr, "%s: %s\n", mode, status.last_error);
    }
    api->destroy_script(script);
    if ((!strcmp(mode,"invalid") || !strcmp(mode,"blocked") ||
         !strcmp(mode,"unsupported") || !strcmp(mode,"not_ready")) && (w.infos || w.positions))
        return 0;
    if (!strncmp(mode,"inspect_",8)) {
        unsigned finds=1, infos=1;
        if (!strcmp(mode,"inspect_reload") || !strcmp(mode,"inspect_same_generation"))
            finds=infos=2;
        else if (!strcmp(mode,"inspect_invalid") || !strcmp(mode,"inspect_denied"))
            finds=infos=0;
        else if (!strcmp(mode,"inspect_no_host")) infos=0;
        else if (!strcmp(mode,"inspect_changed_id")) infos=2;
        if (w.finds!=finds || w.infos!=infos || w.positions || w.errors) {
            fprintf(stderr,"%s: finds=%u/%u, infos=%u/%u, position reads=%u, errors=%d\n",
                mode,w.finds,finds,w.infos,infos,w.positions,w.errors);
            return 0;
        }
    }
    if (ok) printf("PASS %s\n", mode);
    return ok;
}

int main(int argc, char** argv)
{
    DlumaLua54Api api = {0};
    static const char* const modes[] = {
        "selection", "invalid", "blocked", "unsupported", "not_ready", "unreadable",
        "invalid_position", "changed_identity", "reused_id", "retired_during_read", "reload"
    };
    static const char* const inspect_modes[] = {
        "inspect_success", "inspect_ai_class", "inspect_zero", "inspect_invalid", "inspect_denied",
        "inspect_wrong_class", "inspect_lost", "inspect_unknown", "inspect_foreign_snapshot",
        "inspect_changed_name", "inspect_changed_class", "inspect_bad_size", "inspect_negative_id",
        "inspect_bad_stamp", "inspect_changed_id", "inspect_no_host", "inspect_host_stale",
        "inspect_reload", "inspect_same_generation"
    };
    const char* const* selected;
    size_t cases;
    FILE* fixture;
    char source[8192];
    size_t n, i;
    int ok;
    if ((argc != 2 && argc != 3) || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION, &api, sizeof(api))) return 2;
    fixture = fopen(argv[1], "rb");
    if (!fixture) return 2;
    n = fread(source, 1, sizeof(source), fixture);
    ok = n < sizeof(source) && feof(fixture) && !ferror(fixture);
    fclose(fixture);
    if (!ok) return 2;
    if (argc==3 && strcmp(argv[2],"inspect")) return 2;
    selected=argc==3 ? inspect_modes : modes;
    cases=argc==3 ? sizeof(inspect_modes)/sizeof(inspect_modes[0]) : sizeof(modes)/sizeof(modes[0]);
    for (i=0;i<cases;++i)
        if (!run(&api,source,n,selected[i])) return 1;
    return 0;
}
