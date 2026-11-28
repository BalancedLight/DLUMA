/* Runs the actual sandbox and world userdata over fake supported adapters. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct World {
    const char* mode;
    uint32_t generation;
    unsigned finds, infos, positions, forwards;
    int reload_ok;
} World;

static uint64_t clock_ms(void* u) { return 1000; }
static void log_text(void* u, const char* level, const char* msg)
{
    World* w = u;
    if (strcmp(level, "error") == 0) fprintf(stderr, "%s\n", msg);
    if (strcmp(msg, "reload-fixture-ok") == 0) w->reload_ok = 1;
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
static const char* const names[] = {"north", "east", "diagonal", "vertical"};

static int fill(World* w, uint64_t id, DlumaLua54Object* o)
{
    if (id < 1 || id > 4) return 0;
    o->struct_size = sizeof(*o);
    o->handle_id = id;
    o->owner_id = 123;
    o->map_generation = w->generation;
    o->object_id = (int32_t)id;
    strcpy(o->name, names[id-1]);
    strcpy(o->class_name, "ModelObject");
    return 1;
}
static int find(void* u, const char* name, const char* cls,
                DlumaLua54Object* o, DlumaLua54Error* e)
{
    World* w = u;
    unsigned i;
    ++w->finds;
    if (*cls && strcmp(cls,"ModelObject")) {
        strcpy(e->code,"wrong_object_class");
        return 0;
    }
    for (i=0; i<4; ++i)
        if (!strcmp(name,names[i])) {
            if (!fill(w,i+1,o)) return 0;
            o->object_id = 0; /* ID becomes known on the real info refresh, too. */
            return 1;
        }
    strcpy(e->code,"object_not_found");
    return 0;
}
static int info(void* u, uint64_t id, uint64_t owner, uint32_t gen,
                DlumaLua54Object* o, DlumaLua54Error* e)
{
    World* w = u;
    ++w->infos;
    if (owner != 123 || gen != w->generation) {
        strcpy(e->code,"stale_object_handle");
        e->retryable = 1;
        return 0;
    }
    if (!fill(w,id,o)) return 0;
    if (!strcmp(w->mode,"changed") && w->positions) ++o->object_id;
    return 1;
}
static int pos(void* u, uint64_t id, uint64_t owner, uint32_t gen,
               DlumaLua54Vec3* p, DlumaLua54Error* e)
{
    World* w = u;
    ++w->positions;
    if (owner != 123 || gen != w->generation) return 0;
    p->struct_size = sizeof(*p);
    p->x = gen == 18 ? 11.0f : 1.0f;
    p->y = 2.0f;
    p->z = 3.0f;
    return 1;
}
static int forward(void* u, uint64_t id, uint64_t owner, uint32_t gen,
                   DlumaLua54Vec3* p, DlumaLua54Error* e)
{
    World* w = u;
    ++w->forwards;
    if (owner != 123 || gen != w->generation || !strcmp(w->mode,"read_failed")) {
        strcpy(e->code,"world_forward_unavailable");
        e->retryable=1;
        return 0;
    }
    p->struct_size=sizeof(*p);
    p->x=id==2 ? 0.6f : id==3 ? 1.0f : 0.0f;
    p->y=id==2 ? 0.8f : id==4 ? 1.0f : 0.0f;
    p->z=id==1 || id==3 ? 1.0f : 0.0f;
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
    w.generation = 17;
    c.struct_size = sizeof(c);
    c.scope = DLUMA_LUA54_SCOPE_MAP;
    c.map_generation = w.generation;
    c.approved_permissions = strcmp(mode,"blocked") == 0 ? 0 : DLUMA_LUA54_PERMISSION_WORLD_QUERY;
    c.capabilities = caps(NULL);
    c.owner_id = 123;
    c.source_fingerprint = 456;
    c.instruction_limit = 200000;
    c.memory_limit_bytes = 512 * 1024;
    c.wall_clock_limit_ms = 100;
    c.id = "test.anchor.frame";
    c.name = "Anchor frame regression";
    c.version = "1.0.0";
    c.permissions = "world.query";
    c.file_path = "anchor_frame.lua";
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
    c.host.world_get_info = info;
    c.host.world_get_position = pos;
    c.host.world_get_forward = forward;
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
    if (!ok) {
        status.struct_size = sizeof(status);
        if (api->get_status(script, &status))
            fprintf(stderr, "%s: %s\n", mode, status.last_error);
    }
    api->destroy_script(script);
    if ((!strcmp(mode,"blocked") && (w.finds || w.infos || w.positions || w.forwards)) ||
        (!strcmp(mode,"invalid") && (w.finds!=1 || w.positions!=1 || w.forwards!=1)) ||
        (!strcmp(mode,"class_missing") && (w.positions || w.forwards))) return 0;
    if (ok) printf("PASS %s\n", mode);
    return ok;
}

int main(int argc, char** argv)
{
    DlumaLua54Api api = {0};
    static const char* const modes[] = {
        "axis","rotation","invalid","class_missing","vertical","blocked",
        "read_failed","changed","reload"
    };
    FILE* fixture;
    char source[8192];
    size_t n, i;
    int ok;
    if (argc != 2 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION, &api, sizeof(api))) return 2;
    fixture = fopen(argv[1], "rb");
    if (!fixture) return 2;
    n = fread(source, 1, sizeof(source), fixture);
    ok = n < sizeof(source) && feof(fixture) && !ferror(fixture);
    fclose(fixture);
    if (!ok) return 2;
    for (i=0; i<sizeof(modes)/sizeof(modes[0]); ++i)
        if (!run(&api,source,n,modes[i])) return 1;
    return 0;
}
