/* Link the real generated tables, owner policy, world adapter and Lua helper.
 * Only game objects, dispatch state and host callbacks are fixtures. */
#define main native_gameplay_cases_main
#include "native_gameplay_fake_harness.c"
#undef main
#include "../src/game/dlw_game_backend.h"
#include "../src/game/dlw_reflection_service.h"
#include "../examples/reflection/describe.c"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);
static DlumaApiRuntime runtime;
static DlumaCapabilityRegistry registry;
static ReflectionFixture fixture;
static unsigned logged, errors;
static const char* mode;
static DlumaStringView view(const char* s)
{
    DlumaStringView v = {s, strlen(s)};
    return v;
}

/* Unrelated subsystems stay unavailable in this offline executable. */
#define EMPTY_CAP(fn) void fn(DlumaCapabilityRegistry* r) { (void)r; }
EMPTY_CAP(dluma_hud_surface_prepare_capabilities)
EMPTY_CAP(dluma_hud_visibility_prepare_capabilities)
EMPTY_CAP(dluma_media_service_track_registry)
EMPTY_CAP(dluma_media_service_prepare_capabilities)
EMPTY_CAP(dluma_mod_handler_service_prepare_capabilities)
EMPTY_CAP(dluma_player_appearance_prepare_capabilities)
EMPTY_CAP(dluma_player_service_prepare_capabilities)
EMPTY_CAP(dluma_quest_phase_service_prepare_capabilities)
#undef EMPTY_CAP
#define STUB_ARGS DlumaModOwner* o, uint32_t id, const void* q, void* r
#define STUB_RETURN (void)o; (void)id; (void)q; (void)r; return DLUMA_STATUS_UNAVAILABLE
#define EMPTY_SERVICE(fn) DlumaStatus fn(STUB_ARGS) { STUB_RETURN; }
EMPTY_SERVICE(dluma_game_document_invoke)
EMPTY_SERVICE(dluma_game_texture_invoke)
EMPTY_SERVICE(dluma_hud_surface_invoke)
EMPTY_SERVICE(dluma_hud_visibility_invoke)
EMPTY_SERVICE(dluma_mod_handler_service_invoke)
EMPTY_SERVICE(dluma_player_service_invoke)
EMPTY_SERVICE(dluma_quest_phase_service_invoke)
DlumaStatus dluma_media_service_invoke(DlumaGameHostContext* ctx, STUB_ARGS)
{ (void)ctx; STUB_RETURN; }
DlumaStatus dluma_player_appearance_invoke(STUB_ARGS, struct DlumaAppearanceDiagnosticState* d)
{ (void)d; STUB_RETURN; }
DlumaStatus dluma_game_host_context_invoke(DlumaGameHostContext* o,
    uint32_t id, const void* q, void* r) { STUB_RETURN; }
#undef EMPTY_SERVICE
#undef STUB_ARGS
#undef STUB_RETURN
struct DlumaAppearanceDiagnosticState* dluma_game_host_context_appearance_diagnostics(
    DlumaGameHostContext* c, const DlumaModOwner* o) { (void)c; (void)o; return NULL; }
int dluma_texture_service_available(void) { return 0; }
int dluma_xui_document_service_available(void) { return 0; }
int dluma_player_actor_binding_infection_flashback_ready(void) { return 0; }
DlumaPlayerInfectionRequestResult dluma_player_actor_binding_request_infection_flashback(void)
{ return DLUMA_PLAYER_INFECTION_UNAVAILABLE; }

static void configure(void)
{
    dluma_game_backend_prepare_capabilities(&registry);
}

static int initialize(void)
{
    DlumaApiBackendV1 backend = {0};
    CHECK(reflection_begin(&fixture));
    fake_init_object(&fixture.world, 0, 10, "Actor", "HumanAI");
    fake_init_object(&fixture.world, 1, 11, "Start", "SpawnPoint");
    fake_change_generation(&fixture.world, 41);
    CHECK(fake_scan_to_terminal());
    dluma_game_backend_initialize(&backend);
    configure();
    CHECK(dluma_api_runtime_initialize(&runtime, &fixture.owner, &registry, &backend) == DLUMA_STATUS_OK);
    return 1;
}

static DlumaStatus find(const char* name, DlumaObjectHandle* out)
{
    const DlumaApiV1* api = dluma_api_runtime_api(&runtime);
    DlumaWorldV1 world = {0};
    DlumaWorldFindRequest req = {0};
    DlumaObjectResult result = {0};
    char object[96], cls[96];
    DlumaStatus status = api->get_service(api->context, view("dluma.world.v1"), 1, &world, sizeof(world));
    if (status != DLUMA_STATUS_OK) return status;
    req.struct_size = sizeof(req);
    req.struct_version = 1;
    req.name = view(name);
    result.struct_size = sizeof(result);
    result.struct_version = 1;
    result.name = (DlumaStringBuffer){object,sizeof(object),0};
    result.class_name = (DlumaStringBuffer){cls,sizeof(cls),0};
    status = world.find(world.context, &req, &result);
    *out = result.handle;
    return status;
}

static int native_checks(void)
{
    DlumaObjectHandle actor, point;
    DlumaReflectionV1 r = {0};
    DlumaReflectionNameRequest q = {0};
    DlumaReflectionTextResult text = {0};
    DlumaBoolResult yes = {0};
    DlumaObjectRequest plain = {0};
    ExampleMetadata info;
    char buf[96];
    const DlumaApiV1* api;
    CHECK(initialize());
    api = dluma_api_runtime_api(&runtime);
    CHECK(api->abi_version == 0x00010000u);
    {
        DlumaCoreV1 core = {0};
        DlumaCapabilityQueryRequest request = {0};
        DlumaCapabilityQueryResult response = {0};
        char state[128];
        request.struct_size = sizeof(request);
        request.struct_version = 1;
        request.capability_id = DLUMA_CAPABILITY_REFLECTION_METADATA;
        response.struct_size = sizeof(response);
        response.struct_version = 1;
        response.status = (DlumaStringBuffer){state,sizeof(state),0};
        CHECK(api->get_service(api->context,view(DLUMA_SERVICE_CORE_V1),1,&core,sizeof(core)) == DLUMA_STATUS_OK);
        CHECK(core.capability_query(core.context,&request,&response) == DLUMA_STATUS_OK &&
              response.configured && response.ready);
    }
    CHECK(api->get_service(api->context, view(DLUMA_SERVICE_REFLECTION_V1), 2, &r, sizeof(r))
          == DLUMA_STATUS_INVALID_ARGUMENT);
    CHECK(api->get_service(api->context, view(DLUMA_SERVICE_REFLECTION_V1), 1, &r, sizeof(r))
          == DLUMA_STATUS_OK && r.version == 1 && r.struct_size == sizeof(r));
    CHECK(find("Actor", &actor) == DLUMA_STATUS_OK && find("Start", &point) == DLUMA_STATUS_OK);
    CHECK(describe_object(api, actor, &info) == DLUMA_STATUS_OK && info.is_ai &&
          !strcmp(info.class_name, "HumanAI") && !strcmp(info.field_type, "ushort"));
    CHECK(describe_object(api, point, &info) == DLUMA_STATUS_OK &&
          !info.is_ai && !strcmp(info.class_name,"SpawnPoint"));
    plain.struct_size = sizeof(plain); plain.struct_version = 1; plain.handle = actor;
    q.struct_size = sizeof(q); q.struct_version = 1; q.handle = point;
    yes.struct_size = sizeof(yes); yes.struct_version = 1;
    text.struct_size = sizeof(text); text.struct_version = 1;
    text.text = (DlumaStringBuffer){buf,2,0};
    CHECK(r.class_of(r.context,&plain,&text) == DLUMA_STATUS_INSUFFICIENT_BUFFER &&
          text.text.required == 8 && !buf[0]);
    q.name = view("m_LEnableState");
    CHECK(r.field_type(r.context,&q,&text) == DLUMA_STATUS_INSUFFICIENT_BUFFER && text.text.required == 5);
    text.text.capacity = sizeof(buf);
    CHECK(r.field_type(r.context,&q,&text) == DLUMA_STATUS_OK && !strcmp(buf,"bool"));
    q.name = view("AI");
    CHECK(r.is_a(r.context,&q,&yes) == DLUMA_STATUS_OK && !yes.value);
    q.name = view("Missing");
    CHECK(r.is_a(r.context,&q,&yes) == DLUMA_STATUS_NOT_FOUND && !yes.value);
    CHECK(r.field_type(r.context,&q,&text) == DLUMA_STATUS_NOT_FOUND && !buf[0]);
    q.name = (DlumaStringView){"AI\0x",4};
    CHECK(r.is_a(r.context,&q,&yes) == DLUMA_STATUS_INVALID_ARGUMENT);
    q.handle.kind = 2;
    CHECK(r.field_type(r.context,&q,&text) == DLUMA_STATUS_INVALID_ARGUMENT);
    q.handle.kind = 1;
    ++q.handle.owner_id;
    q.name = view("AI");
    CHECK(r.is_a(r.context,&q,&yes) == DLUMA_STATUS_FOREIGN_HANDLE);
    q.handle = actor;
    fixture.owner.access_count = 0;
    CHECK(r.class_of(r.context,&plain,&text) == DLUMA_STATUS_ACCESS_DENIED);
    fixture.owner.access_count = 1;
    fixture.owner.game_thread_id = 0;
    CHECK(r.class_of(r.context,&plain,&text) == DLUMA_STATUS_WRONG_THREAD);
    fixture.owner.game_thread_id = GetCurrentThreadId();
    g_fake_authoritative_frame = 0;
    CHECK(r.class_of(r.context,&plain,&text) == DLUMA_STATUS_WRONG_THREAD);
    g_fake_authoritative_frame = 1;
    g_fake_exact_player = 0;
    CHECK(r.class_of(r.context,&plain,&text) == DLUMA_STATUS_UNAVAILABLE);
    configure();
    CHECK(!dluma_capability_registry_ready(&registry,DLUMA_CAPABILITY_REFLECTION_METADATA));
    CHECK(find("Actor",&point) == DLUMA_STATUS_OK);
    CHECK(r.class_of(r.context,&plain,&text) == DLUMA_STATUS_UNAVAILABLE);
    g_fake_exact_player = 1;
    configure();
    fake_change_generation(&fixture.world,41);
    CHECK(fake_scan_to_terminal());
    CHECK(r.is_a(r.context,&q,&yes) == DLUMA_STATUS_STALE_HANDLE);
    fake_change_generation(&fixture.world,42);
    dluma_mod_owner_advance_scope(&fixture.owner,42);
    CHECK(fake_scan_to_terminal());
    CHECK(r.class_of(r.context,&plain,&text) == DLUMA_STATUS_STALE_HANDLE);
    CHECK(find("Actor",&actor) == DLUMA_STATUS_OK && describe_object(api,actor,&info) == DLUMA_STATUS_OK);
    dluma_mod_owner_begin_revoke(&fixture.owner);
    CHECK(r.class_of(r.context,&plain,&text) == DLUMA_STATUS_OWNER_REVOKED);
    reflection_end();
    return 1;
}

static uint64_t clock_ms(void* u) { (void)u; return 1000; }
static uint32_t caps(void* u) { (void)u; return DLUMA_LUA54_CAP_WORLD_FIND; }
static void log_line(void* u, const char* level, const char* line)
{
    (void)u;
    if (!strcmp(level, "error")) { ++errors; fprintf(stderr, "%s\n", line); }
    if (!strcmp(line,"HumanAI / m_CrowdSpawnPlaceId (ushort)") ||
        !strcmp(line,"verified reload")) ++logged;
}
static int no_config(void* u, const char* key, uint32_t* t, char* value, uint32_t size,
    DlumaLua54Error* e)
{ (void)u; (void)key; (void)t; (void)value; (void)size; (void)e; return 0; }
static int no_module(void* u, const char* key, const char** src, size_t* n, void** token,
    DlumaLua54Error* e)
{ (void)u; (void)key; (void)src; (void)n; (void)token; (void)e; return 0; }
static void no_release(void* u, void* token) { (void)u; (void)token; }

static int lua_cap(void* u, uint32_t id, uint32_t* configured, uint32_t* ready,
    char* status, uint32_t size, DlumaLua54Error* e)
{
    DlumaCapabilityQueryResult result = {0};
    (void)u; (void)e;
    result.struct_size = sizeof(result);
    result.struct_version = 1;
    result.status = (DlumaStringBuffer){status,size,0};
    if (dluma_capability_registry_query(&registry,id,&result) != DLUMA_STATUS_OK) return 0;
    *configured = result.configured;
    *ready = result.ready;
    return 1;
}

static int lua_find(void* u, const char* name, const char* cls,
    DlumaLua54Object* obj, DlumaLua54Error* e)
{
    DlumaObjectHandle handle;
    (void)u; (void)cls; (void)e;
    if (find(name,&handle) != DLUMA_STATUS_OK) return 0;
    obj->handle_id = handle.handle_id;
    obj->owner_id = handle.owner_id;
    obj->map_generation = handle.generation;
    return 1;
}

static int lua_invoke(void* u, uint32_t id, const void* q, uint32_t qn,
    void* r, uint32_t rn, DlumaLua54Error* e)
{
    DlumaError error = {0};
    DlumaStatus status;
    (void)u;
    if (!strcmp(mode,"invalid_host_snapshot")) return 1;
    if (!strcmp(mode,"stale_handle")) {
        fake_change_generation(&fixture.world,42);
        dluma_mod_owner_advance_scope(&fixture.owner,42);
    }
    if (!strcmp(mode,"foreign_handle")) fixture.owner.owner_id++;
    if (!strcmp(mode,"wrong_thread")) g_fake_authoritative_frame = 0;
    error.struct_size = sizeof(error);
    error.struct_version = 1;
    error.code.data = e->code;
    error.code.capacity = sizeof(e->code);
    if (id == DLUMA_OP_REFLECTION_IS_A) ((DlumaBoolResult*)r)->call.error = &error;
    else ((DlumaReflectionTextResult*)r)->call.error = &error;
    status = dluma_api_runtime_invoke(&runtime,id,q,qn,r,rn);
    if (!strcmp(mode,"foreign_handle")) fixture.owner.owner_id--;
    return status == DLUMA_STATUS_OK;
}

static int lua_check(const char* path, const char* scenario)
{
    DlumaLua54Api api = {0};
    DlumaLua54ScriptConfig c = {0};
    DlumaLua54Event event = {0};
    FILE* file;
    char source[8192];
    size_t n;
    void* script;
    int ok;
    CHECK(initialize());
    mode = scenario;
    logged = errors = 0;
    if (!strcmp(mode,"unsupported_capability")) {
        g_fake_exact_player = 0;
        configure();
    }
    CHECK(DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION,&api,sizeof(api)));
    CHECK(fopen_s(&file,path,"rb") == 0);
    n = fread(source,1,sizeof(source),file);
    ok = n && feof(file) && !ferror(file);
    fclose(file);
    CHECK(ok);
    c.struct_size = sizeof(c);
    c.scope = DLUMA_LUA54_SCOPE_MAP;
    c.map_generation = fixture.owner.map_generation;
    c.owner_id = fixture.owner.owner_id;
    c.approved_permissions = !strcmp(mode,"denied") ? 0 : DLUMA_LUA54_PERMISSION_WORLD_QUERY;
    c.capabilities = caps(NULL);
    c.source_fingerprint = 456;
    c.instruction_limit = 200000;
    c.memory_limit_bytes = 512 * 1024;
    c.wall_clock_limit_ms = 100;
    c.id = "test.reflection";
    c.name = "Reflection";
    c.version = "1.0.0";
    c.permissions = "world.query";
    c.file_path = path;
    c.project = mode;
    c.map = fixture.world.map;
    c.workshop_id = "";
    c.loader_version = "0.6.0pre";
    c.is_player = 1;
    c.host_user = &runtime;
    c.host.struct_size = sizeof(c.host);
    c.host.clock_ms = clock_ms;
    c.host.log = log_line;
    c.host.capabilities = caps;
    c.host.capability_query = lua_cap;
    c.host.api_invoke = lua_invoke;
    c.host.config_get = no_config;
    c.host.module_load = no_module;
    c.host.module_release = no_release;
    c.host.world_find = lua_find;
    script = api.create_script(&c);
    CHECK(script);
    ok = api.load_script(script,source,n);
    event.struct_size = sizeof(event);
    event.map_generation = c.map_generation;
    event.map = c.map;
    event.project = mode;
    if (ok && !strcmp(mode,"sample")) {
        event.kind = DLUMA_LUA54_EVENT_UPDATE;
        ok = api.begin_pump(script) && api.dispatch(script,&event) == 1 && logged == 1;
    }
    if (ok && (!strcmp(mode,"ok") || !strcmp(mode,"same_generation"))) {
        event.kind = DLUMA_LUA54_EVENT_MAP_UNLOAD;
        ok = api.begin_pump(script) && api.dispatch(script,&event) == 1;
        event.kind = DLUMA_LUA54_EVENT_MAP_LOAD;
        if (strcmp(mode,"same_generation")) ++event.map_generation;
        fake_change_generation(&fixture.world,event.map_generation);
        dluma_mod_owner_advance_scope(&fixture.owner,event.map_generation);
        ok = ok && fake_scan_to_terminal() && api.begin_pump(script) &&
            api.dispatch(script,&event) == 1 && logged == 1;
    }
    api.destroy_script(script);
    if (!ok || errors) fprintf(stderr,"Lua scenario %s failed\n",mode);
    CHECK(ok && !errors);
    reflection_end();
    return 1;
}

int main(void)
{
    const char* modes[] = {"ok","same_generation","denied","unsupported_capability",
                           "wrong_thread","foreign_handle","stale_handle","invalid_host_snapshot"};
    size_t i;
    if (!native_checks()) return 1;
    puts("PASS native SDK service and example");
    for (i = 0; i < DLUMA_ARRAY_COUNT(modes); ++i) {
        if (!lua_check("tests/fixtures/reflection.lua",modes[i])) return 1;
        printf("PASS Lua reflection %s\n",modes[i]);
    }
    if (!lua_check("examples/reflection/main.lua","sample")) return 1;
    puts("PASS Lua reflection example");
    return 0;
}
