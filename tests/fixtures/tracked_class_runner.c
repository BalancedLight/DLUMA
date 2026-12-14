/* Drives real Lua userdata and existing host callbacks, with fake world state. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct World {
    const char* mode;
    uint32_t generation;
    unsigned finds, infos, positions, nearby_reads;
    int reload_ok, errors;
} World;

static uint64_t clock_ms(void* u) { return 1000; }
static void log_text(void* u, const char* level, const char* msg)
{
    World* w = u;
    if (strcmp(level, "error") == 0) { ++w->errors; fprintf(stderr, "%s\n", msg); }
    if (strcmp(msg, "reload-fixture-ok") == 0 || strcmp(msg, "inspect-reload-ok") == 0 ||
        strcmp(msg, "nearby-reload-ok") == 0 || strcmp(msg, "nearest-reload-ok") == 0) w->reload_ok = 1;
}
static uint32_t caps(void* u) { return DLUMA_LUA54_CAP_WORLD_POSITION | DLUMA_LUA54_CAP_WORLD_FIND; }
static int no_cap(void* u, uint32_t id, uint32_t* c, uint32_t* r,
                  char* s, uint32_t size, DlumaLua54Error* e) { return 0; }
static int no_api(void* u, uint32_t id, const void* q, uint32_t qn,
                  void* r, uint32_t rn, DlumaLua54Error* e)
{
    const DlumaLua54IndexedAiRequest* request = q;
    DlumaLua54IndexedAiResult* result = r;
    World* w = u;
    unsigned i;
    if (id != DLUMA_PRIVATE_LUA_AI_NEARBY_INDEXED) return 0;
    ++w->nearby_reads;
    if (qn != sizeof(*request) || rn != sizeof(*result) ||
        request->map_generation != w->generation) {
        ++w->errors;
        return 0;
    }
    if (!strcmp(w->mode,"nearby_old_host")) {
        strcpy(e->code,"invalid_argument"); return 0;
    }
    if (!strcmp(w->mode,"nearby_budget")) {
        strcpy(e->code,"ai_index_query_limit"); return 0;
    }
    if (!strcmp(w->mode,"nearby_stale")) {
        strcpy(e->code,"stale_map_generation"); e->retryable=1; return 0;
    }
    if (!strcmp(w->mode,"nearby_player_pending")) {
        strcpy(e->code,"player_position_unavailable"); e->retryable=1; return 0;
    }
    result->struct_size=sizeof(*result);
    result->map_generation=w->generation;
    if (!strcmp(w->mode,"nearby_empty")) return 1;
    if (!strncmp(w->mode,"nearest_",8)) {
        DlumaLua54IndexedAiRow* row = &result->rows[0];
        const uint32_t cls = !strcmp(w->mode,"nearest_ai") ? DLUMA_LUA54_AI_INDEX_AI :
            (!strcmp(w->mode,"nearest_unfiltered") ? DLUMA_LUA54_AI_INDEX_ANY : DLUMA_LUA54_AI_INDEX_HUMAN);
        if (request->radius != 20.0 || request->exact_class != cls || request->limit != 1u) {
            ++w->errors; return 0;
        }
        if (!strcmp(w->mode,"nearest_empty")) return 1;
        if (!strcmp(w->mode,"nearest_pending")) {
            strcpy(e->code,"world_index_not_ready"); e->retryable=1; return 0;
        }
        if (!strcmp(w->mode,"nearest_unsupported")) {
            strcpy(e->code,"invalid_argument"); return 0;
        }
        result->count = 1;
        row->object_id = 1;
        row->exact_class = cls == DLUMA_LUA54_AI_INDEX_AI ? cls : DLUMA_LUA54_AI_INDEX_HUMAN;
        row->position.struct_size = sizeof(row->position);
        row->position.x = 3.0f;
        row->position.y = 4.0f;
        row->distance_squared = 25.0;
        strcpy(row->name,"near");
        return 1;
    }
    if (!strcmp(w->mode,"nearby_defaults")) {
        const unsigned call=w->nearby_reads;
        const uint32_t cls=call==1 ? DLUMA_LUA54_AI_INDEX_ANY : DLUMA_LUA54_AI_INDEX_AI;
        if (request->exact_class!=cls || request->limit!=(call==1 ? 8u : 1u) ||
            request->radius!=(call==1 ? 200.0 : 10.0)) {
            ++w->errors; return 0;
        }
        return 1;
    }
    if (request->radius!=20.0 || request->limit!=3 ||
        request->exact_class!=DLUMA_LUA54_AI_INDEX_HUMAN) {
        ++w->errors; return 0;
    }
    result->count=2;
    for (i=0; i<result->count; ++i) {
        DlumaLua54IndexedAiRow* row=&result->rows[i];
        row->object_id=(int32_t)(10+i);
        row->exact_class=DLUMA_LUA54_AI_INDEX_HUMAN;
        row->position.struct_size=sizeof(row->position);
        row->position.x=i ? -3.0f : 3.0f;
        row->position.y=4.0f;
        row->distance_squared=25.0;
        strcpy(row->name,"RepeatName");
    }
    if (!strcmp(w->mode,"nearby_bad_order")) result->rows[1].object_id=9;
    if (!strcmp(w->mode,"nearby_bad_count")) result->count=17;
    if (!strcmp(w->mode,"nearby_bad_shape")) --result->struct_size;
    if (!strcmp(w->mode,"nearby_bad_generation")) ++result->map_generation;
    if (!strcmp(w->mode,"nearby_bad_name")) memset(result->rows[0].name,'x',sizeof(result->rows[0].name));
    if (!strcmp(w->mode,"nearby_bad_class")) result->rows[0].exact_class=DLUMA_LUA54_AI_INDEX_AI;
    if (!strcmp(w->mode,"nearby_bad_position")) result->rows[0].position.y=NAN;
    if (!strcmp(w->mode,"nearby_bad_distance")) result->rows[0].distance_squared=401;
    return 1;
}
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
        (!strcmp(w->mode,"inspect_ai_class") || !strcmp(w->mode,"nearest_ai") ||
         !strcmp(w->mode,"nearest_replacement_class") ? "AI" : "HumanAI"));
    return 1;
}
static int find(void* u, const char* name, const char* cls,
                DlumaLua54Object* o, DlumaLua54Error* e)
{
    World* w = u;
    unsigned i;
    ++w->finds;
    if (!strncmp(w->mode,"nearest_",8)) {
        if (strcmp(name,"near") || strcmp(cls,!strcmp(w->mode,"nearest_ai") ? "AI" : "HumanAI")) {
            ++w->errors; return 0;
        }
        if (!strcmp(w->mode,"nearest_ambiguous")) {
            /* The current generated world.find bridge maps a duplicate exact
             * name to its generic lookup error, and returns no handle. */
            strcpy(e->code,"host_error"); return 0;
        }
        if (!strcmp(w->mode,"nearest_disappeared")) {
            strcpy(e->code,"not_found"); return 0;
        }
    }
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
    if (!strcmp(w->mode,"nearest_lost")) {
        strcpy(e->code,"stale_object_handle"); e->retryable=1; return 0;
    }
    if (!fill(w,id,o)) return 0;
    if (!strcmp(w->mode,"nearest_reused_id")) o->object_id=91;
    if (!strcmp(w->mode,"nearest_replacement_name")) strcpy(o->name,"replacement");
    if (!strcmp(w->mode,"nearest_foreign_snapshot")) ++o->owner_id;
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
    if (!strncmp(mode,"nearby_",7)) {
        if (strcmp(mode,"nearby_no_player_permission")) c.approved_permissions |= DLUMA_LUA54_PERMISSION_PLAYER_READ;
        if (!strcmp(mode,"nearby_no_world_permission")) c.approved_permissions &= ~DLUMA_LUA54_PERMISSION_WORLD_QUERY;
        if (!strcmp(mode,"nearby_global")) c.scope=DLUMA_LUA54_SCOPE_GLOBAL;
        if (!strcmp(mode,"nearby_no_map")) c.map_generation=w.generation=0;
    }
    if (!strncmp(mode,"nearest_",8)) {
        if (strcmp(mode,"nearest_denied")) c.approved_permissions |= DLUMA_LUA54_PERMISSION_PLAYER_READ;
        if (!strcmp(mode,"nearest_no_map")) c.map_generation=w.generation=0;
    }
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
    c.permissions = !strncmp(mode,"nearby_",7) || !strncmp(mode,"nearest_",8)
        ? "world.query player.read" : "world.query";
    c.file_path = "tracked_class.lua";
    c.project = mode;
    c.map = "SameRoom";
    c.workshop_id = "";
    c.loader_version = "0.6.0pre";
    c.is_player = strcmp(mode,"nearby_editor")!=0;
    c.is_editor = !strcmp(mode,"nearby_editor");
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
    if (ok && (!strcmp(mode,"nearby_reload") || !strcmp(mode,"nearest_reload"))) {
        DlumaLua54Event event={0};
        event.struct_size=sizeof(event);
        event.kind=DLUMA_LUA54_EVENT_MAP_UNLOAD;
        event.map_generation=w.generation;
        event.map="SameRoom";
        event.project=mode;
        ok=api->begin_pump(script) && api->dispatch(script,&event)==1 && w.nearby_reads==1;
        event.kind=DLUMA_LUA54_EVENT_MAP_LOAD;
        event.map_generation=++w.generation;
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
    if (!strncmp(mode,"nearby_",7)) {
        unsigned expected=1;
        if (!strcmp(mode,"nearby_invalid") || !strcmp(mode,"nearby_no_world_permission") ||
            !strcmp(mode,"nearby_no_player_permission") || !strcmp(mode,"nearby_global") ||
            !strcmp(mode,"nearby_editor") || !strcmp(mode,"nearby_no_map")) expected=0;
        if (!strcmp(mode,"nearby_defaults") || !strcmp(mode,"nearby_reload")) expected=2;
        if (w.finds || w.infos || w.positions || w.nearby_reads!=expected || w.errors) {
            fprintf(stderr,"%s: invoke=%u/%u, finds=%u, infos=%u, individual positions=%u, errors=%d\n",
                mode,w.nearby_reads,expected,w.finds,w.infos,w.positions,w.errors);
            return 0;
        }
    }
    if (!strncmp(mode,"nearest_",8)) {
        unsigned reads=1, finds=1, infos=1;
        if (!strcmp(mode,"nearest_denied") || !strcmp(mode,"nearest_invalid") ||
            !strcmp(mode,"nearest_no_map")) reads=finds=infos=0;
        else if (!strcmp(mode,"nearest_empty") || !strcmp(mode,"nearest_pending") ||
                 !strcmp(mode,"nearest_unsupported")) finds=infos=0;
        else if (!strcmp(mode,"nearest_ambiguous") || !strcmp(mode,"nearest_disappeared")) infos=0;
        else if (!strcmp(mode,"nearest_reload")) reads=finds=infos=2;
        if (w.finds!=finds || w.infos!=infos || w.nearby_reads!=reads || w.positions || w.errors) {
            fprintf(stderr,"%s: finds=%u/%u, infos=%u/%u, nearby=%u/%u, positions=%u, errors=%d\n",
                mode,w.finds,finds,w.infos,infos,w.nearby_reads,reads,w.positions,w.errors);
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
    static const char* const nearby_modes[] = {
        "nearby_success", "nearby_invalid", "nearby_no_world_permission", "nearby_no_player_permission",
        "nearby_global", "nearby_editor", "nearby_no_map", "nearby_old_host", "nearby_budget",
        "nearby_stale", "nearby_player_pending", "nearby_empty", "nearby_defaults", "nearby_bad_order",
        "nearby_bad_count", "nearby_bad_shape", "nearby_bad_generation", "nearby_bad_name",
        "nearby_bad_class", "nearby_bad_position", "nearby_bad_distance", "nearby_reload"
    };
    static const char* const nearest_modes[] = {
        "nearest_ok", "nearest_ai", "nearest_unfiltered", "nearest_invalid", "nearest_empty",
        "nearest_pending", "nearest_unsupported", "nearest_no_map", "nearest_denied",
        "nearest_ambiguous", "nearest_disappeared", "nearest_lost", "nearest_reused_id",
        "nearest_replacement_class", "nearest_replacement_name", "nearest_foreign_snapshot", "nearest_reload"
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
    if (argc==3 && strcmp(argv[2],"inspect") && strcmp(argv[2],"nearby") && strcmp(argv[2],"nearest")) return 2;
    if (argc==3 && !strcmp(argv[2],"nearest")) {
        for (i=0;i<sizeof(nearest_modes)/sizeof(nearest_modes[0]);++i)
            if (!run(&api,source,n,nearest_modes[i])) return 1;
        return 0;
    }
    if (argc==3 && !strcmp(argv[2],"nearby")) {
        for (i=0;i<sizeof(nearby_modes)/sizeof(nearby_modes[0]);++i)
            if (!run(&api,source,n,nearby_modes[i])) return 1;
        return 0;
    }
    selected=argc==3 ? inspect_modes : modes;
    cases=argc==3 ? sizeof(inspect_modes)/sizeof(inspect_modes[0]) : sizeof(modes)/sizeof(modes[0]);
    for (i=0;i<cases;++i)
        if (!run(&api,source,n,selected[i])) return 1;
    return 0;
}
