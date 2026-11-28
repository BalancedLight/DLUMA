/* Drives the compiled Lua bridge; no game or disk access. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"
#include "../../sdk/c/dluma_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct TestHost {
    const char* mode;
    unsigned reads, bad_call;
} TestHost;

static uint64_t clock_ms(void* user) { return 1000U; }
static void log_text(void* user, const char* level, const char* message)
{
    if (!strcmp(level, "error")) fprintf(stderr, "%s\n", message);
}
static uint32_t caps(void* user) { return DLUMA_LUA54_CAP_PLAYER_VITALS; }
static int no_cap(void* user, uint32_t id, uint32_t* configured, uint32_t* ready,
    char* status, uint32_t size, DlumaLua54Error* error) { return 0; }
static int no_config(void* user, const char* key, uint32_t* type, char* value,
    uint32_t cap, DlumaLua54Error* error) { return 0; }
static int no_module(void* user, const char* key, const char** source,
    size_t* size, void** token, DlumaLua54Error* error) { return 0; }
static void no_release(void* user, void* token) {}

static int read_vitals(void* user, uint32_t id, const void* q, uint32_t qn,
    void* r, uint32_t rn, DlumaLua54Error* error)
{
    TestHost* host = user;
    const DlumaNoRequest* request = q;
    DlumaPlayerVitalsResult* result = r;
    ++host->reads;
    if (id != 3016U || qn != sizeof(*request) || rn != sizeof(*result) ||
        request->struct_size != qn || result->struct_size != rn ||
        request->struct_version != 1U || result->struct_version != 1U) {
        host->bad_call = 1;
        return 0;
    }
    if (!strcmp(host->mode, "legacy")) {
        strcpy(error->code, "invalid_argument");
        return 0;
    }
    if (!strcmp(host->mode, "unsupported")) {
        strcpy(error->code, "unsupported_capability");
        error->retryable = 1U;
        return 0;
    }
    if (!strcmp(host->mode, "stale_owner_map")) {
        strcpy(error->code, "stale_handle");
        return 0;
    }
    if (!strcmp(host->mode, "retired")) {
        strcpy(error->code, "script_owner_inactive");
        return 0;
    }
    result->health = 75.5F;
    result->max_health = 140.0F;
    result->alive = 1U;
    result->map_generation = 17U;
    if (!strcmp(host->mode, "acting_dead")) {
        result->health = 10.0F;
        result->alive = 0U;
    } else if (!strcmp(host->mode, "zero")) {
        result->health = 0.0F;
        result->alive = 0U;
    } else if (!strcmp(host->mode, "stale")) {
        result->map_generation = 16U;
    } else if (!strcmp(host->mode, "invalid_bool")) {
        result->alive = 2U;
    } else if (!strcmp(host->mode, "invalid_health")) {
        result->health = NAN;
    } else if (!strcmp(host->mode, "invalid_max")) {
        result->max_health = 0.0F;
    } else if (!strcmp(host->mode, "invalid_size")) {
        --result->struct_size;
    }
    return 1;
}

static int run(const DlumaLua54Api* api, const char* source, size_t length, const char* mode)
{
    TestHost host = {mode, 0, 0};
    DlumaLua54ScriptConfig c = {0};
    unsigned reads = strcmp(mode, "denied") && strcmp(mode, "editor") && strcmp(mode, "no_map");
    void* script;
    int ok;
    c.struct_size = sizeof(c);
    c.scope = DLUMA_LUA54_SCOPE_MAP;
    c.map_generation = 17U;
    c.approved_permissions = strcmp(mode, "denied") ? DLUMA_LUA54_PERMISSION_PLAYER_READ : 0U;
    c.capabilities = caps(NULL);
    c.owner_id = 123U;
    c.source_fingerprint = 456U;
    c.instruction_limit = 200000U;
    c.memory_limit_bytes = 512U * 1024U;
    c.wall_clock_limit_ms = 100U;
    c.id = "test.player.vitals";
    c.name = "Player vitals snapshot regression";
    c.version = "1.0.0";
    c.permissions = "player.read";
    c.file_path = "player_vitals_snapshot.lua";
    c.project = mode;
    c.map = strcmp(mode, "no_map") ? "DemoMap" : "";
    c.workshop_id = "";
    c.loader_version = "0.6.0pre";
    c.is_editor = !strcmp(mode, "editor");
    c.is_player = !c.is_editor;
    c.host_user = &host;
    c.host.struct_size = sizeof(c.host);
    c.host.clock_ms = clock_ms;
    c.host.log = log_text;
    c.host.capabilities = caps;
    c.host.capability_query = no_cap;
    c.host.api_invoke = read_vitals;
    c.host.config_get = no_config;
    c.host.module_load = no_module;
    c.host.module_release = no_release;
    script = api->create_script(&c);
    if (!script) return 0;
    ok = api->load_script(script, source, length);
    api->destroy_script(script);
    if (!ok || host.bad_call || host.reads != reads) {
        fprintf(stderr, "%s: reads %u, expected %u\n", mode, host.reads, reads);
        return 0;
    }
    printf("PASS %s\n", mode);
    return 1;
}

int main(int argc, char** argv)
{
    static const char* const modes[] = {
        "alive", "acting_dead", "zero", "denied", "legacy", "unsupported", "editor", "no_map",
        "stale", "stale_owner_map", "retired", "invalid_bool", "invalid_health", "invalid_max", "invalid_size"
    };
    DlumaLua54Api api = {0};
    FILE* fixture;
    char source[4096];
    size_t length, i;
    int ok;
    if (argc != 2 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION, &api, sizeof(api))) return 2;
    fixture = fopen(argv[1], "rb");
    if (!fixture) return 2;
    length = fread(source, 1, sizeof(source), fixture);
    ok = length < sizeof(source) && feof(fixture) && !ferror(fixture);
    fclose(fixture);
    if (!ok) return 2;
    for (i = 0; i < sizeof(modes) / sizeof(*modes); ++i)
        if (!run(&api, source, length, modes[i])) return 1;
    return 0;
}
