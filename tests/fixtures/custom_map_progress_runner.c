/* Exercise the compiled helper, with no game, profile or disk storage. */
#include <stdio.h>
#include <string.h>
#include "dlw_lua54_api.h"

extern int DLUMA_Lua54_GetApi(uint32_t, DlumaLua54Api*, uint32_t);

typedef struct TestStorage {
    char value[16384];
    unsigned reads, writes, fail_read, fail_write;
    unsigned errors, registrations;
    char receipt[160];
} TestStorage;

static const char* const key_name = "dlw.progress.slots";
static uint64_t clock_ms(void* u) { return 1000; }
static void log_text(void* u, const char* level, const char* msg)
{
    TestStorage* bank = u;
    const char prefix[] = "checkpoint sample: ";
    if (strcmp(level,"error") == 0) { ++bank->errors; fprintf(stderr,"%s\n",msg); }
    if (strncmp(msg,prefix,sizeof(prefix)-1) == 0)
        snprintf(bank->receipt,sizeof(bank->receipt),"%s",msg+sizeof(prefix)-1);
}
static uint32_t caps(void* u) { return DLUMA_LUA54_CAP_STORAGE_MOD; }
static int no_cap(void* u, uint32_t id, uint32_t* c, uint32_t* r,
                  char* s, uint32_t size, DlumaLua54Error* e) { return 0; }
static int no_api(void* u, uint32_t id, const void* q, uint32_t qn,
                  void* r, uint32_t rn, DlumaLua54Error* e) { return 0; }
static int no_config(void* u, const char* key, uint32_t* t, char* v,
                     uint32_t cap, DlumaLua54Error* e) { return 0; }
static int no_module(void* u, const char* key, const char** s,
                     size_t* n, void** token, DlumaLua54Error* e) { return 0; }
static void no_release(void* u, void* token) {}

static int read_bank(void* u, const char* k, uint32_t* type, char* v, uint32_t cap)
{
    TestStorage* s = u;
    size_t n = strlen(s->value);
    ++s->reads;
    if (strcmp(k, key_name) || s->fail_read || n >= cap) return 0;
    *type = n ? DLUMA_LUA54_VALUE_STRING : DLUMA_LUA54_VALUE_NONE;
    memcpy(v, s->value, n + 1);
    return 1;
}
static int write_bank(void* u, const char* k, uint32_t type, const char* v)
{
    TestStorage* s = u;
    size_t n = strlen(v);
    ++s->writes;
    if (strcmp(k, key_name) || type != DLUMA_LUA54_VALUE_STRING ||
        s->fail_write || n >= sizeof(s->value)) return 0;
    memcpy(s->value, v, n + 1);
    return 1;
}
static void configure(DlumaLua54ScriptConfig* c, TestStorage* bank, const char* mode,
    uint32_t scope, const char* project, uint32_t permission)
{
    c->struct_size = sizeof(*c);
    c->scope = scope;
    c->map_generation = 17;
    c->approved_permissions = permission;
    c->capabilities = strcmp(mode, "unsupported") && strcmp(mode, "summary_unsupported") &&
        strcmp(mode, "resume_unsupported") ? DLUMA_LUA54_CAP_STORAGE_MOD : 0;
    c->owner_id = 123;
    c->source_fingerprint = 456;
    c->instruction_limit = 200000;
    c->memory_limit_bytes = 512 * 1024;
    c->wall_clock_limit_ms = 100;
    c->id = "test.progress.slots";
    c->name = "Progress slot regression";
    c->version = "1.0.0";
    c->permissions = "storage.mod";
    c->file_path = "custom_map_progress.lua";
    c->project = project;
    c->map = mode;
    c->workshop_id = "";
    c->loader_version = "0.6.0pre";
    c->is_player = 1;
    c->host_user = bank;
    c->host.struct_size = sizeof(c->host);
    c->host.clock_ms = clock_ms;
    c->host.log = log_text;
    c->host.storage_get = read_bank;
    c->host.storage_set = write_bank;
    c->host.capabilities = caps;
    c->host.capability_query = no_cap;
    c->host.api_invoke = no_api;
    c->host.config_get = no_config;
    c->host.module_load = no_module;
    c->host.module_release = no_release;
}

static int run(const DlumaLua54Api* api, const char* source, size_t n,
               TestStorage* bank, const char* mode, uint32_t scope,
               const char* project, uint32_t permission, unsigned reads, unsigned writes)
{
    DlumaLua54ScriptConfig c = {0};
    DlumaLua54Status status = {0};
    unsigned before_r = bank->reads, before_w = bank->writes;
    void* script;
    int ok;
    configure(&c,bank,mode,scope,project,permission);
    script = api->create_script(&c);
    if (!script) return 0;
    ok = api->load_script(script, source, n);
    if (!ok) {
        status.struct_size = sizeof(status);
        if (api->get_status(script, &status))
            fprintf(stderr, "%s: %s\n", mode, status.last_error);
    }
    api->destroy_script(script);
    if (bank->reads - before_r != reads || bank->writes - before_w != writes) {
        fprintf(stderr, "%s: storage calls %u/%u, expected %u/%u\n", mode,
                bank->reads - before_r, bank->writes - before_w, reads, writes);
        return 0;
    }
    if (ok) printf("PASS %s\n", mode);
    return ok;
}

static const char sample_id[] = "example.workshop.checkpoint";
static const char sample_project[] = "CheckpointFixture";
static const char sample_map[] = "CheckpointRoom";

static int sample_add(void* u, uint32_t token, uint32_t kind,
                      const char* name, DlumaLua54Error* error)
{
    TestStorage* bank = u;
    if (!token || kind != DLUMA_LUA54_EVENT_MOD_HANDLER ||
        (strcmp(name,"record") && strcmp(name,"suggest") &&
         strcmp(name,"restore") && strcmp(name,"state"))) return 0;
    ++bank->registrations;
    return 1;
}

static int sample_remove(void* u, uint32_t token, uint32_t kind,
                         const char* name, DlumaLua54Error* error)
{
    return token && kind == DLUMA_LUA54_EVENT_MOD_HANDLER && name && *name;
}

static DlumaLua54ByteView view(const char* text)
{
    DlumaLua54ByteView result = {text, strlen(text)};
    return result;
}

static int sample_lifecycle(const DlumaLua54Api* api, void* script, TestStorage* bank,
    uint32_t generation, uint32_t kind)
{
    DlumaLua54Event event = {0};
    unsigned reads = bank->reads, writes = bank->writes;
    event.struct_size = sizeof(event);
    event.kind = kind;
    event.map_generation = generation;
    event.map = sample_map;
    event.project = sample_project;
    if (!api->begin_pump(script) || api->dispatch(script,&event) != 1 ||
        bank->reads != reads || bank->writes != writes || bank->errors) {
        fprintf(stderr,"sample lifecycle %u did not remain read/write-free\n",kind);
        return 0;
    }
    return 1;
}

static int sample_action(const DlumaLua54Api* api, void* script, TestStorage* bank,
    uint32_t generation, const char* name, const char* args, const char* expected,
    unsigned reads, unsigned writes)
{
    DlumaLua54Event event = {0};
    unsigned read_before = bank->reads, write_before = bank->writes;
    bank->receipt[0] = 0;
    event.struct_size = sizeof(event);
    event.kind = DLUMA_LUA54_EVENT_MOD_HANDLER;
    event.map_generation = generation;
    event.name = name;
    event.map = sample_map;
    event.project = sample_project;
    event.handler_source_kind = 1;
    event.quest_phase.struct_size = sizeof(event.quest_phase);
    event.quest_phase.map_generation = generation;
    event.quest_phase.provider = view(sample_id);
    event.quest_phase.handler = view(name);
    event.quest_phase.quest_id = view("CheckpointQuest");
    event.quest_phase.phase_id = view("Demo");
    event.quest_phase.arguments_json = view(args);
    if (!api->begin_pump(script) || api->dispatch(script,&event) != 1 ||
        strcmp(bank->receipt,expected) || bank->reads-read_before != reads ||
        bank->writes-write_before != writes || bank->errors) {
        fprintf(stderr,"%s %s: log '%s' (expected '%s'), reads=%u/%u writes=%u/%u errors=%u\n",
            name,args,bank->receipt,expected,bank->reads-read_before,reads,
            bank->writes-write_before,writes,bank->errors);
        return 0;
    }
    return 1;
}

static int run_sample(const DlumaLua54Api* api, const char* path)
{
    DlumaLua54ScriptConfig c = {0};
    TestStorage bank = {0};
    char source[8192];
    FILE* file = fopen(path,"rb");
    void* script;
    uint32_t generation = 17;
    size_t n;
    int ok;
    if (!file) { fprintf(stderr,"missing Workshop checkpoint example\n"); return 0; }
    n = fread(source,1,sizeof(source),file);
    ok = n < sizeof(source) && feof(file) && !ferror(file);
    fclose(file);
    if (!ok) return 0;
    configure(&c,&bank,sample_map,DLUMA_LUA54_SCOPE_PROJECT,sample_project,
        DLUMA_LUA54_PERMISSION_STORAGE_MOD | DLUMA_LUA54_PERMISSION_QUEST_PHASE_HANDLE);
    c.id = sample_id;
    c.file_path = path;
    c.permissions = "storage.mod quest.phase.handle";
    c.host.subscription_added = sample_add;
    c.host.subscription_removed = sample_remove;
    script = api->create_script(&c);
    if (!script) return 0;
    ok = api->load_script(script,source,n) && bank.registrations == 4 &&
        !bank.reads && !bank.writes && !bank.errors;
#define SAMPLE(name,args,out,r,w) do { \
    if (ok) ok = sample_action(api,script,&bank,generation,name,args,out,r,w); \
} while (0)
    if (ok) ok = sample_lifecycle(api,script,&bank,generation,DLUMA_LUA54_EVENT_MAP_LOAD);
    SAMPLE("suggest","{}","suggestion=none",1,0);
    SAMPLE("restore","{}","restore refused: invalid_progress_slot",0,0);
    SAMPLE("record","{\"slot\":\"slot-a\",\"checkpoint\":\"missing\",\"route\":\"left\"}",
        "record refused: invalid checkpoint or route",0,0);
    SAMPLE("record","{\"slot\":\"slot-a\",\"checkpoint\":\"arrival\",\"route\":\"wrong\"}",
        "record refused: invalid checkpoint or route",0,0);
    SAMPLE("record","{\"slot\":\"slot-a\",\"checkpoint\":\"arrival\",\"route\":\"left\"}",
        "recorded slot-a at arrival",1,1);
    SAMPLE("record","{\"slot\":\"slot-z\",\"checkpoint\":\"after_bridge\",\"route\":\"right\"}",
        "recorded slot-z at after_bridge",1,1);
    SAMPLE("suggest","{}","suggestion=slot-z at after_bridge",1,0);
    SAMPLE("state","{}","applied=none",0,0);
    SAMPLE("restore","{\"slot\":\"slot-a\"}","applied=arrival/left",1,0);
    SAMPLE("restore","{\"slot\":\"missing\"}","restore refused: slot is empty",1,0);
    SAMPLE("state","{}","applied=arrival/left",0,0);
    if (ok) ok = sample_lifecycle(api,script,&bank,generation,DLUMA_LUA54_EVENT_MAP_UNLOAD);
    ++generation;
    if (ok) ok = sample_lifecycle(api,script,&bank,generation,DLUMA_LUA54_EVENT_MAP_LOAD);
    SAMPLE("suggest","{}","suggestion=slot-z at after_bridge",1,0);
    SAMPLE("state","{}","applied=none",0,0);
    SAMPLE("restore","{\"slot\":\"slot-z\"}","applied=after_bridge/right",1,0);
    bank.fail_read = 1;
    SAMPLE("restore","{\"slot\":\"slot-z\"}","restore refused: storage_read_failed",1,0);
    bank.fail_read = 0;
    strcpy(bank.value,"DLP1\n1\nbad:2:7:4:arrivalleft");
    SAMPLE("restore","{\"slot\":\"bad\"}","restore refused: incompatible checkpoint record",1,0);
    strcpy(bank.value,"DLP1\n1\nbad:1:7:4:unknownleft");
    SAMPLE("restore","{\"slot\":\"bad\"}","restore refused: incompatible checkpoint record",1,0);
    strcpy(bank.value,"DLP1\n1\nbad:1:7:5:arrivalwrong");
    SAMPLE("restore","{\"slot\":\"bad\"}","restore refused: incompatible checkpoint record",1,0);
    SAMPLE("state","{}","applied=after_bridge/right",0,0);
#undef SAMPLE
    if (!api->destroy_script(script)) ok = 0;
    if (ok) puts("PASS workshop-checkpoint-example");
    return ok;
}

int main(int argc, char** argv)
{
    DlumaLua54Api api = {0};
    TestStorage shared = {0}, separate = {0}, empty = {0};
    TestStorage summary = {0}, summary_other = {0};
    TestStorage resume = {0}, resume_other = {0};
    static const char resume_records[] = "DLP1\n6\nroute-0:2:5:0:Finalz-middle:1:4:0:Camp"
        "z-roof:1:4:0:Roofa-roof:1:4:6:Roofsecreta-entry:1:5:0:Entrynot-authored:1:7:0:Unknown";
    FILE* fixture;
    char source[16384];
    size_t n;
    int ok;
    if ((argc != 2 && argc != 3) || !DLUMA_Lua54_GetApi(DLUMA_LUA54_ABI_VERSION, &api, sizeof(api)))
        return 2;
    fixture = fopen(argv[1], "rb");
    if (!fixture) return 2;
    n = fread(source, 1, sizeof(source), fixture);
    ok = n < sizeof(source) && feof(fixture) && !ferror(fixture);
    fclose(fixture);
    if (!ok) return 2;
#define MAP DLUMA_LUA54_SCOPE_MAP
#define PROJECT DLUMA_LUA54_SCOPE_PROJECT
#define GLOBAL DLUMA_LUA54_SCOPE_GLOBAL
#define STORAGE DLUMA_LUA54_PERMISSION_STORAGE_MOD
#define RUN(b,m,s,p,g,r,w) do { if (!run(&api, source, n, &b, m, s, p, g, r, w)) return 1; } while (0)
    RUN(shared, "write", MAP, "Fixture", STORAGE, 9, 2);
    RUN(separate, "isolated", MAP, "Other Fixture", STORAGE, 4, 1);
    RUN(shared, "read", MAP, "Fixture", STORAGE, 15, 3);
    RUN(empty, "invalid", MAP, "Fixture", STORAGE, 0, 0);
    RUN(empty, "blocked", MAP, "Fixture", 0, 0, 0);
    RUN(empty, "unsupported", MAP, "Fixture", STORAGE, 0, 0);
    RUN(empty, "global", GLOBAL, "Fixture", STORAGE, 0, 0);
    RUN(empty, "noproject", MAP, "", STORAGE, 0, 0);
    RUN(empty, "limit", PROJECT, "Fixture", STORAGE, 11, 8);
    RUN(empty, "limit_after_reload", PROJECT, "Fixture", STORAGE, 5, 3);
    shared.fail_read = 1;
    RUN(shared, "readfail", MAP, "Fixture", STORAGE, 3, 0);
    shared.fail_read = 0;
    strcpy(shared.value, "DLP1\n1\nfirst:1:4:0:Test");
    shared.fail_write = 1;
    RUN(shared, "writefail", MAP, "Fixture", STORAGE, 4, 2);
    shared.fail_write = 0;
    strcpy(shared.value, "DLP1\n2\nfirst:1:4:0:Testsecond:1:10:0:truncated");
    RUN(shared, "truncated", MAP, "Fixture", STORAGE, 4, 0);
    strcpy(shared.value, "DLP1\n2\nfirst:1:4:0:Testfirst:1:4:0:Test");
    RUN(shared, "duplicate", MAP, "Fixture", STORAGE, 4, 0);
    strcpy(shared.value, "DLP1\n0\ntrailing data");
    RUN(shared, "trailing", MAP, "Fixture", STORAGE, 4, 0);
    strcpy(shared.value, "DLP2\nfirst:1:4:0:Test");
    RUN(shared, "format", MAP, "Fixture", STORAGE, 4, 0);
    RUN(summary, "summary_empty", MAP, "Fixture", STORAGE, 1, 0);
    strcpy(summary.value, "DLP1\n0\n");
    RUN(summary, "summary_empty", MAP, "Fixture", STORAGE, 1, 0);
    strcpy(summary.value, "DLP1\n2\nslot-z:3:4:6:Roofsecretslot-a:12:4:3:Gate123");
    RUN(summary, "summary_sorted", MAP, "Fixture", STORAGE, 2, 0);
    strcpy(summary_other.value, "DLP1\n1\nslot-a:7:6:0:Tunnel");
    RUN(summary_other, "summary_owner", PROJECT, "Other Fixture", STORAGE, 1, 0);
    RUN(summary, "summary_sorted", MAP, "Fixture", STORAGE, 2, 0);
    if (strcmp(summary.value, "DLP1\n2\nslot-z:3:4:6:Roofsecretslot-a:12:4:3:Gate123")) return 1;
    strcpy(summary.value, "DLP1\n2\nslot-a:12:4:0:Gateslot-z:3:4:1:Roof\xFF");
    RUN(summary, "summary_corrupt", MAP, "Fixture", STORAGE, 1, 0);
    RUN(summary, "summary_denied", MAP, "Fixture", 0, 0, 0);
    RUN(summary, "summary_unsupported", MAP, "Fixture", STORAGE, 0, 0);
    RUN(summary, "summary_global", GLOBAL, "Fixture", STORAGE, 0, 0);
    RUN(summary, "summary_noproject", MAP, "", STORAGE, 0, 0);
    summary.fail_read = 1;
    RUN(summary, "summary_readfail", MAP, "Fixture", STORAGE, 1, 0);
    summary.fail_read = 0;
    strcpy(summary.value, "DLP2\n0\n");
    RUN(summary, "summary_format", MAP, "Fixture", STORAGE, 1, 0);
    RUN(resume, "resume_empty", MAP, "Fixture", STORAGE, 1, 0);
    strcpy(resume.value, resume_records);
    RUN(resume, "resume_rank", MAP, "Fixture", STORAGE, 2, 0);
    RUN(resume, "resume_no_match", MAP, "Fixture", STORAGE, 2, 0);
    RUN(resume, "resume_limit", PROJECT, "Fixture", STORAGE, 1, 0);
    RUN(resume, "resume_invalid", MAP, "Fixture", STORAGE, 0, 0);
    RUN(resume, "resume_denied", MAP, "Fixture", 0, 0, 0);
    RUN(resume, "resume_unsupported", MAP, "Fixture", STORAGE, 0, 0);
    RUN(resume, "resume_global", GLOBAL, "Fixture", STORAGE, 0, 0);
    RUN(resume, "resume_noproject", MAP, "", STORAGE, 0, 0);
    strcpy(resume_other.value, "DLP1\n1\na-roof:1:4:0:Camp");
    RUN(resume_other, "resume_other_owner", PROJECT, "Other Fixture", STORAGE, 1, 0);
    RUN(resume, "resume_rank", MAP, "Fixture", STORAGE, 2, 0);
    if (strcmp(resume.value, resume_records)) return 1;
    resume.fail_read = 1;
    RUN(resume, "resume_readfail", MAP, "Fixture", STORAGE, 1, 0);
    resume.fail_read = 0;
    strcpy(resume.value, "DLP1\n2\nright:1:4:0:Roofwrong:1:4:1:Camp\xFF");
    RUN(resume, "resume_corrupt", MAP, "Fixture", STORAGE, 1, 0);
    strcpy(resume.value, "DLP2\n0\n");
    RUN(resume, "resume_format", MAP, "Fixture", STORAGE, 1, 0);
    if (argc == 3 && !run_sample(&api,argv[2])) return 1;
    return 0;
}
