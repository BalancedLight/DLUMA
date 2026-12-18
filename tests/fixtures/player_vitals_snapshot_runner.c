/* Drives the compiled Lua bridge; no game or disk access. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"
#include "../../sdk/c/dluma_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

enum { unknown=0, running=1, paused=2 };
enum { living, dead, unavailable, terminal };

typedef struct TestHost {
    const char* mode;
    unsigned reads, bad_call, complete, errors;
    uint64_t now;
    uint32_t generation;
    int observation;
    float health, maximum;
} TestHost;

static uint64_t clock_ms(void* user) { return ((TestHost*)user)->now; }
static void log_text(void* user, const char* level, const char* message)
{
    TestHost* host = user;
    if (!strcmp(level, "error")) {
        fprintf(stderr, "%s\n", message);
        ++host->errors;
    }
    if (!strcmp(message,"fixture-ok")) ++host->complete;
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
    if (id == 3017U) {
        const DlumaNamedRequest* skill = q;
        DlumaPlayerSkillRankResult* rank = r;
        if (qn != sizeof(*skill) || rn != sizeof(*rank) ||
            skill->struct_size != qn || rank->struct_size != rn ||
            skill->struct_version != 1U || rank->struct_version != 1U ||
            skill->name.size != 4U || memcmp(skill->name.data, "step", 4U)) {
            host->bad_call = 1;
            return 0;
        }
        if (!strcmp(host->mode, "skill_missing")) {
            strcpy(error->code, "not_found");
            return 0;
        }
        if (!strcmp(host->mode, "skill_unavailable")) {
            strcpy(error->code, "unsupported_capability");
            return 0;
        }
        rank->rank = !strcmp(host->mode, "skill_learned") ? 1U : 0U;
        rank->map_generation = !strcmp(host->mode, "skill_stale") ? 16U : host->generation;
        return 1;
    }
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
    result->health = host->health;
    result->max_health = host->maximum;
    result->alive = 1U;
    result->map_generation = host->generation;
    if (host->observation == unavailable || host->observation == terminal) {
        strcpy(error->code,host->observation == unavailable ? "unsupported_capability" : "script_owner_inactive");
        error->retryable = host->observation == unavailable ? 1U : 0U;
        return 0;
    }
    if (host->observation == dead) {
        result->health = 10.0F; /* Stock alive can be false with positive health. */
        result->alive = 0U;
    }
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

static int event(const DlumaLua54Api* api, void* script, TestHost* host,
    uint32_t kind, int state, const char* name, unsigned elapsed)
{
    DlumaLua54Event e = {0};
    host->now += elapsed;
    e.struct_size = sizeof(e);
    e.kind = kind;
    e.map_generation = host->generation;
    e.project = host->mode;
    e.map = "DemoMap";
    e.name = name;
    e.state = state;
    e.number = elapsed/1000.0;
    if (!api->begin_pump(script)) return -1;
    return api->dispatch(script,&e);
}

static unsigned run_watch(const DlumaLua54Api* api, void* script, TestHost* host)
{
    const char* mode = host->mode;
    unsigned expected = 0;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s: %s\n",mode,#x); return 0xFFFFFFFFU; } } while (0)
#define EVENT(k) CHECK(event(api,script,host,(k),0,NULL,0)>=0)
#define STEP(s,ms) CHECK(event(api,script,host,DLUMA_LUA54_EVENT_UPDATE,(s),NULL,(ms))>=0)
#define TICK() STEP(running,100)
#define KEY(k) CHECK(event(api,script,host,DLUMA_LUA54_EVENT_KEY,1,(k),0)==1)
    EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
    if (!strcmp(mode,"watch_edges")) {
        TICK(); TICK();
        host->observation=dead; TICK(); TICK();
        host->observation=living; TICK();
        expected=4;
    } else if (!strcmp(mode,"watch_gap")) {
        host->observation=unavailable; TICK(); TICK();
        host->observation=dead; TICK();
        host->observation=unavailable; TICK();
        host->observation=living; TICK(); /* Fresh baseline, not recovery edge. */
        host->observation=dead; TICK();
        host->observation=unavailable; TICK();
        host->observation=dead; TICK();
        host->observation=living; TICK();
        expected=8;
    } else if (!strcmp(mode,"health_edges")) {
        TICK(); TICK(); /* Quiet 75.5 baseline. */
        host->health=72.5F; TICK(); /* Under 5 points, updates baseline. */
        host->health=67.5F; TICK(); /* Threshold boundary. */
        host->health=70.0F; TICK(); /* Heal. */
        host->health=63.0F; TICK(); TICK(); /* Equal health not another loss. */
        host->health=56.0F; TICK(); /* Callback cannot mutate next baseline. */
        expected=7;
    } else if (!strcmp(mode,"health_default")) {
        TICK(); TICK(); host->health=75.0F; TICK(); TICK();
        expected=3;
    } else if (!strcmp(mode,"health_rebaseline")) {
        TICK(); TICK(); host->observation=unavailable; TICK();
        host->observation=living; host->health=60.0F; TICK();
        host->observation=dead; TICK();
        host->observation=living; host->health=50.0F; TICK();
        host->maximum=120.0F; host->health=40.0F; TICK();
        host->health=35.0F; TICK();
        expected=7;
    } else if (!strcmp(mode,"health_reset")) {
        TICK(); TICK(); KEY("117");
        host->health=50.0F; TICK();
        host->health=45.0F; TICK();
        expected=3;
    } else if (!strcmp(mode,"health_pause")) {
        TICK(); TICK(); host->health=70.0F;
        STEP(paused,100); STEP(paused,50000); STEP(unknown,50000);
        TICK(); KEY("117"); TICK();
        expected=2;
    } else if (!strcmp(mode,"health_reload")) {
        TICK(); TICK(); host->health=70.0F; TICK();
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD); TICK(); TICK();
        /* Identical name and numeric generation, new Lua map lifetime. */
        host->health=60.0F; EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(); TICK(); host->health=55.0F; TICK();
        expected=4;
    } else if (!strcmp(mode,"health_unload")) {
        TICK(); TICK(); EVENT(DLUMA_LUA54_EVENT_UNLOAD);
        host->health=70.0F; TICK(); TICK();
        expected=1;
    } else if (!strcmp(mode,"health_cancel") || !strcmp(mode,"health_fault") ||
               !strcmp(mode,"health_return")) {
        TICK(); TICK(); host->health=70.0F; TICK();
        host->health=60.0F; TICK(); TICK();
        expected=2;
    } else if (!strcmp(mode,"health_terminal") || !strcmp(mode,"health_denied")) {
        host->observation=terminal; TICK(); TICK(); TICK();
        expected=!strcmp(mode,"health_terminal") ? 1U : 0U;
    } else if (!strcmp(mode,"watch_pause")) {
        TICK(); TICK();
        host->observation=dead;
        STEP(paused,100); STEP(paused,50000); STEP(unknown,50000);
        TICK(); KEY("117"); TICK();
        expected=2;
    } else if (!strcmp(mode,"watch_reload")) {
        TICK(); TICK(); host->observation=dead; TICK();
        EVENT(DLUMA_LUA54_EVENT_MAP_UNLOAD); TICK(); TICK();
        ++host->generation;
        host->observation=living; EVENT(DLUMA_LUA54_EVENT_MAP_LOAD);
        TICK(); TICK(); host->observation=dead; TICK();
        expected=4;
    } else if (!strcmp(mode,"watch_unload")) {
        TICK(); TICK(); EVENT(DLUMA_LUA54_EVENT_UNLOAD);
        host->observation=dead; TICK(); TICK();
        expected=1;
    } else if (!strcmp(mode,"watch_cancel") || !strcmp(mode,"watch_fault") || !strcmp(mode,"watch_return")) {
        TICK(); TICK(); host->observation=dead; TICK();
        host->observation=living; TICK(); TICK();
        expected=2;
    } else if (!strcmp(mode,"watch_terminal") || !strcmp(mode,"watch_denied")) {
        host->observation=terminal;
        TICK(); TICK(); TICK(); TICK();
        expected=!strcmp(mode,"watch_terminal") ? 1U : 0U;
    } else {
        TICK(); TICK();
    }
    KEY("119");
    CHECK(host->complete==1U);
    return expected;
#undef KEY
#undef TICK
#undef STEP
#undef EVENT
#undef CHECK
}

static int run(const DlumaLua54Api* api, const char* source, size_t length, const char* mode)
{
    TestHost host = {mode, 0, 0, 0, 0, 1000U, 17U, living, 75.5F, 140.0F};
    int watch = !strncmp(mode,"watch_",6) || !strncmp(mode,"health_",7);
    DlumaLua54ScriptConfig c = {0};
    unsigned reads = strcmp(mode, "denied") && strcmp(mode, "editor") && strcmp(mode, "no_map") &&
        strcmp(mode, "skill_denied") && strcmp(mode, "skill_invalid");
    void* script;
    int ok;
    c.struct_size = sizeof(c);
    c.scope = !strcmp(mode, "health_scope") ? DLUMA_LUA54_SCOPE_GLOBAL :
              !strcmp(mode, "health_reload") ? DLUMA_LUA54_SCOPE_PROJECT : DLUMA_LUA54_SCOPE_MAP;
    c.map_generation = 17U;
    c.approved_permissions = strcmp(mode, "denied") && strcmp(mode,"watch_denied") && strcmp(mode,"health_denied") && strcmp(mode,"skill_denied")
        ? DLUMA_LUA54_PERMISSION_PLAYER_READ : 0U;
    if (watch && strcmp(mode,"watch_timer_denied") && strcmp(mode,"health_timer_denied"))
        c.approved_permissions |= DLUMA_LUA54_PERMISSION_GAME_READ;
    c.capabilities = caps(NULL);
    c.owner_id = 123U;
    c.source_fingerprint = 456U;
    c.instruction_limit = 200000U;
    c.memory_limit_bytes = 512U * 1024U;
    c.wall_clock_limit_ms = 100U;
    c.id = "test.player.vitals";
    c.name = "Player vitals snapshot regression";
    c.version = "1.0.0";
    c.permissions = watch ? "game.read,player.read" : "player.read";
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
    if (ok && watch) reads = run_watch(api,script,&host);
    api->destroy_script(script);
    if (!ok || host.bad_call || host.errors || host.reads != reads) {
        fprintf(stderr, "%s: reads %u, expected %u\n", mode, host.reads, reads);
        return 0;
    }
    printf("PASS %s\n", mode);
    return 1;
}

int main(int argc, char** argv)
{
    static const char* const modes[] = {
        "skill_zero", "skill_learned", "skill_missing", "skill_unavailable", "skill_stale", "skill_denied", "skill_invalid",
        "alive", "acting_dead", "zero", "denied", "legacy", "unsupported", "editor", "no_map",
        "stale", "stale_owner_map", "retired", "invalid_bool", "invalid_health", "invalid_max", "invalid_size",
        "watch_edges", "watch_gap", "watch_pause", "watch_reload", "watch_unload", "watch_cancel", "watch_fault",
        "watch_return", "watch_terminal", "watch_denied", "watch_timer_denied", "watch_invalid",
        "health_edges", "health_default", "health_rebaseline", "health_reset", "health_pause", "health_reload",
        "health_unload", "health_cancel", "health_fault", "health_return", "health_terminal", "health_denied",
        "health_timer_denied", "health_invalid", "health_scope"
    };
    DlumaLua54Api api = {0};
    FILE* fixture;
    char source[16384];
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
