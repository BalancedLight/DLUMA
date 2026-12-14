/* Compile the real Lua owner and lifecycle dispatch, not a map API double. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dlw_lua54_api.h"

#define CHECK(q) do { if (!(q)) { fprintf(stderr, "%s:%d: %s\n", f->mode, __LINE__, #q); exit(1); } } while (0)
extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct Fixture {
    const char* mode;
    unsigned host_calls, completed;
} Fixture;

static uint64_t clock_ms(void* user) { return 1000U; }
static void log_text(void* user, const char* level, const char* message)
{
    Fixture* f = user;
    if (!strcmp(level, "error")) { fprintf(stderr, "%s\n", message); CHECK(0); }
    if (!strcmp(message, "fixture-ok")) ++f->completed;
}
static uint32_t caps(void* user) { return DLUMA_LUA54_CAP_LUA_RUNTIME; }
static int no_cap(void* user, uint32_t id, uint32_t* configured, uint32_t* ready,
    char* status, uint32_t size, DlumaLua54Error* error) { return 0; }
static int no_api(void* user, uint32_t id, const void* q, uint32_t qn,
    void* r, uint32_t rn, DlumaLua54Error* error)
{
    ++((Fixture*)user)->host_calls;
    return 0;
}
static int no_config(void* user, const char* key, uint32_t* type, char* value,
    uint32_t cap, DlumaLua54Error* error) { return 0; }
static int no_module(void* user, const char* key, const char** source,
    size_t* size, void** token, DlumaLua54Error* error) { return 0; }
static void no_release(void* user, void* token) {}

static void event(const DlumaLua54Api* api, void* script, Fixture* f, uint32_t kind, uint32_t generation)
{
    DlumaLua54Event e = {0};
    e.struct_size = sizeof(e);
    e.kind = kind;
    e.map_generation = generation;
    e.project = f->mode;
    e.map = "DemoMap"; /* Outgoing callbacks still see the original name. */
    CHECK(api->begin_pump(script));
    (void)api->dispatch(script, &e);
}

static void run(const DlumaLua54Api* api, const char* source, size_t length, const char* mode)
{
    Fixture fixture = {mode, 0, 0}, *f = &fixture;
    DlumaLua54ScriptConfig c = {0};
    void* script;
    c.struct_size = sizeof(c);
    c.scope = !strcmp(mode, "stock") ? DLUMA_LUA54_SCOPE_GLOBAL : DLUMA_LUA54_SCOPE_MAP;
    c.map_generation = !strcmp(mode, "zero-generation") ? 0U : 17U;
    c.approved_permissions = 0; /* The owner already receives this metadata. */
    c.capabilities = caps(NULL);
    c.owner_id = !strcmp(mode, "ownerless") ? 0U : 123U;
    c.source_fingerprint = 456U;
    c.instruction_limit = 200000U;
    c.memory_limit_bytes = 512U * 1024U;
    c.wall_clock_limit_ms = 100U;
    c.id = "test.map.context";
    c.name = "Map identity regression";
    c.version = "1.0.0";
    c.permissions = "";
    c.file_path = "map_context.lua";
    c.project = !strcmp(mode, "stock") ? "" : mode;
    c.map = !strcmp(mode, "frontend") ? "" : "DemoMap";
    c.workshop_id = "";
    c.loader_version = "0.6.0pre";
    c.is_editor = !strcmp(mode, "editor");
    c.is_player = !c.is_editor;
    c.host_user = f;
    c.host.struct_size = sizeof(c.host);
    c.host.clock_ms = clock_ms;
    c.host.log = log_text;
    c.host.capabilities = caps;
    c.host.capability_query = no_cap;
    c.host.api_invoke = no_api;
    c.host.config_get = no_config;
    c.host.module_load = no_module;
    c.host.module_release = no_release;
    script = api->create_script(&c);
    CHECK(script && api->load_script(script, source, length));
    if (!strcmp(mode, "lifecycle")) {
        event(api, script, f, DLUMA_LUA54_EVENT_MAP_LOAD, 17U);
        event(api, script, f, DLUMA_LUA54_EVENT_MAP_UNLOAD, 17U);
        event(api, script, f, DLUMA_LUA54_EVENT_UPDATE, 17U);
        event(api, script, f, DLUMA_LUA54_EVENT_MAP_LOAD, 18U);
        event(api, script, f, DLUMA_LUA54_EVENT_UNLOAD, 18U);
        CHECK(f->completed == 1);
    }
    CHECK(!f->host_calls);
    CHECK(api->destroy_script(script));
    printf("PASS map-context-%s\n", mode);
}

int main(int argc, char** argv)
{
    static const char* const modes[] = {
        "lifecycle", "stock", "editor", "ownerless", "frontend", "zero-generation", "invalid"
    };
    DlumaLua54Api api = {0};
    FILE* file;
    char source[8192];
    size_t length, i;
    int ok;
    if (argc != 2 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION, &api, sizeof(api))) return 2;
    file = fopen(argv[1], "rb");
    if (!file) return 2;
    length = fread(source, 1, sizeof(source), file);
    ok = length < sizeof(source) && feof(file) && !ferror(file);
    fclose(file);
    if (!ok) return 2;
    for (i = 0; i < sizeof(modes) / sizeof(*modes); ++i) run(&api, source, length, modes[i]);
    return 0;
}
