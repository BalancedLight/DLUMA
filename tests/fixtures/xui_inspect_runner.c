/* Exercises the actual Lua helper and its typed HUD marshalling against a fake host. */
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"
#include "../../sdk/c/dluma_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct Fixture {
    const char* mode;
    unsigned calls, generation;
    int rebuild_ok, routing_failed;
} Fixture;

static uint64_t clock_ms(void* u) { return 1000; }
static void log_text(void* u, const char* level, const char* msg)
{
    Fixture* fixture = u;
    if (strcmp(level, "error") == 0) fprintf(stderr, "%s\n", msg);
    if (strcmp(msg, "xui-rebuild-ok") == 0) fixture->rebuild_ok = 1;
}
static uint32_t caps(void* u) { return DLUMA_LUA54_CAP_LUA_RUNTIME; }
static int no_cap(void* u, uint32_t id, uint32_t* c, uint32_t* r,
                  char* s, uint32_t size, DlumaLua54Error* e) { return 0; }
static int no_config(void* u, const char* k, uint32_t* t, char* v,
                     uint32_t cap, DlumaLua54Error* e) { return 0; }
static int no_module(void* u, const char* k, const char** s,
                     size_t* n, void** token, DlumaLua54Error* e) { return 0; }
static void no_release(void* u, void* token) {}

static int matches(DlumaStringView s, const char* value)
{
    return s.data && s.size == strlen(value) && !memcmp(s.data, value, (size_t)s.size);
}
static int invoke(void* u, uint32_t op, const void* request, uint32_t request_size,
                  void* result, uint32_t result_size, DlumaLua54Error* error)
{
    Fixture* f = u;
    const DlumaHudVisibilityRequest* visibility = request;
    const DlumaHudNamedRequest* named = request;
    DlumaStringView screen, path;
    int right;
    ++f->calls;
    if (op == 14021 && request_size == sizeof(DlumaHudVisibilityRequest) &&
        result_size == sizeof(DlumaXuiTextResult)) {
        screen = visibility->screen;
        path = visibility->target;
    } else if (request_size == sizeof(DlumaHudNamedRequest) &&
               ((op == 14016 && result_size == sizeof(DlumaScalarResult)) ||
                (op == 14017 && result_size == sizeof(DlumaVec3Result)))) {
        screen = named->screen;
        path = named->target;
    } else {
        f->routing_failed = 1;
        return 0;
    }
    right = matches(path, "/Right/Shared/T_Label");
    if (!(matches(screen, "MyHud.xui") ||
          (!strcmp(f->mode,"compatible") && matches(screen,"HUD.xui")))) {
        f->routing_failed = 1;
        return 0;
    }
    if (!strcmp(f->mode, "ambiguous") && matches(path,"/Left/Twin")) {
        strcpy(error->code,"invalid_argument");
        return 0;
    }
    if (!strcmp(f->mode, "missing") && matches(path,"/Missing/T_Label")) {
        strcpy(error->code,"not_found");
        return 0;
    }
    if (!right && !matches(path,"/Left/Shared/T_Label") &&
        (strcmp(f->mode,"compatible") ||
         !(matches(path,"T_Label") || matches(path,"/Panel") || matches(path,"/screen")))) {
        f->routing_failed = 1;
        return 0;
    }
    if (!strcmp(f->mode, "unsupported")) {
        strcpy(error->code,"unsupported_capability");
        return 0;
    }
    if (!strcmp(f->mode, "retired") && f->calls == 2) {
        strcpy(error->code,"xui_document_retired");
        strcpy(error->message,"retired during the property read");
        error->retryable = 1;
        return 0;
    }
    if (op == 14021) {
        const char* text = right ? "&Right_label&" : "";
        DlumaXuiTextResult* out = result;
        size_t n = strlen(text) + 1;
        if (n > out->text.capacity) return 0;
        memcpy(out->text.data, text, n);
        out->text.required = (uint32_t)n;
        return 1;
    }
    if (op == 14017) {
        DlumaVec3Result* out = result;
        if (matches(named->name,"position")) {
            out->value.x = right ? 9.0f : f->generation == 18 ? 14.0f : 4.0f;
            out->value.y = 2.0f;
            out->value.z = 3.0f;
            return 1;
        }
        if (matches(named->name,"color")) {
            out->value.x = 0.25f;
            out->value.y = 0.5f;
            out->value.z = 0.75f;
            return 1;
        }
    } else if (op == 14016) {
        DlumaScalarResult* out = result;
        if (matches(named->name,"visible") || matches(named->name,"animation_playing")) {
            out->value.kind = DLUMA_SCALAR_BOOLEAN;
            out->value.integer_value = 0;
            return 1;
        }
        if (matches(named->name,"animation_time") || matches(named->name,"animation_speed") ||
            matches(named->name,"opacity")) {
            out->value.kind = DLUMA_SCALAR_NUMBER;
            out->value.number_value = matches(named->name,"animation_speed") ? 1.0 : 0.0;
            return 1;
        }
    }
    f->routing_failed = 1;
    return 0;
}

static int run(const DlumaLua54Api* api, const char* source, size_t n,
               const char* mode, unsigned expected_calls)
{
    Fixture f = {0};
    DlumaLua54ScriptConfig c = {0};
    DlumaLua54Status status = {0};
    void* script;
    int ok;
    f.mode = mode;
    f.generation = 17;
    c.struct_size = sizeof(c);
    c.scope = DLUMA_LUA54_SCOPE_MAP;
    c.map_generation = f.generation;
    c.approved_permissions = strcmp(mode,"blocked") ? DLUMA_LUA54_PERMISSION_UI_OVERLAY : 0;
    c.capabilities = caps(NULL);
    c.owner_id = 123;
    c.source_fingerprint = 456;
    c.instruction_limit = 200000;
    c.memory_limit_bytes = 512 * 1024;
    c.wall_clock_limit_ms = 100;
    c.id = "test.xui.inspect";
    c.name = "XUI inspect regression";
    c.version = "1.0.0";
    c.permissions = "ui.overlay";
    c.file_path = "xui_inspect.lua";
    c.project = mode;
    c.map = "SameRoom";
    c.workshop_id = "";
    c.loader_version = "0.6.0pre";
    c.is_player = 1;
    c.host_user = &f;
    c.host.struct_size = sizeof(c.host);
    c.host.clock_ms = clock_ms;
    c.host.log = log_text;
    c.host.capabilities = caps;
    c.host.capability_query = no_cap;
    c.host.api_invoke = invoke;
    c.host.config_get = no_config;
    c.host.module_load = no_module;
    c.host.module_release = no_release;
    script = api->create_script(&c);
    if (!script) return 0;
    ok = api->load_script(script, source, n);
    if (ok && !strcmp(mode,"rebuild")) {
        DlumaLua54Event event = {0};
        event.struct_size = sizeof(event);
        event.kind = DLUMA_LUA54_EVENT_MAP_LOAD;
        event.map_generation = ++f.generation;
        event.map = "SameRoom";
        ok = api->begin_pump(script) && api->dispatch(script, &event) && f.rebuild_ok;
    }
    if (!ok) {
        status.struct_size = sizeof(status);
        if (api->get_status(script, &status)) fprintf(stderr, "%s: %s\n", mode, status.last_error);
    }
    api->destroy_script(script);
    if (f.routing_failed || f.calls != expected_calls) {
        fprintf(stderr, "%s: host calls %u, expected %u; routing_failed=%d\n",
                mode, f.calls, expected_calls, f.routing_failed);
        return 0;
    }
    if (ok) printf("PASS %s\n",mode);
    return ok;
}

int main(int argc, char** argv)
{
    DlumaLua54Api api = {0};
    static const struct { const char* mode; unsigned calls; } entries[] = {
        {"batch",11},{"invalid",0},{"ambiguous",1},{"blocked",0},{"unsupported",1},
        {"missing",1},{"retired",2},{"rebuild",2},{"compatible",4}
    };
    FILE* fixture;
    char source[8192];
    size_t length, i;
    int ok;
    if (argc != 2 || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION, &api, sizeof(api))) return 2;
    fixture = fopen(argv[1], "rb");
    if (!fixture) return 2;
    length = fread(source,1,sizeof(source),fixture);
    ok = length < sizeof(source) && feof(fixture) && !ferror(fixture);
    fclose(fixture);
    if (!ok) return 2;
    for (i=0; i<sizeof(entries)/sizeof(entries[0]); ++i)
        if (!run(&api,source,length,entries[i].mode,entries[i].calls)) return 1;
    return 0;
}
