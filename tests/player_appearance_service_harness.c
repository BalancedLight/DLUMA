#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/game/dlw_player_appearance.c"

DlumaRuntime g_dluma;
static uint32_t generation = 1;
static uint32_t writes;
static int active = 1;
static int uncertain;
static int unlocked;
static int duplicate_name;
static int32_t selected = 1;
static DlumaAppearanceReason forced_capture_reason;
static uint32_t log_pairs, log_reasons;
static uint64_t last_reason;

int dluma_engine_game_frame_dispatch_active_on_current_thread(const DlumaEngineState* state)
{ (void)state; return active; }
unsigned int dluma_lua_runtime_current_map_generation(void) { return generation; }
int dluma_is_readable(const void* data, SIZE_T size) { return data != NULL && size != 0; }
void* dluma_alloc(SIZE_T size) { return malloc(size); }
void dluma_free(void* data) { free(data); }
void dluma_log_pair(const char* level, const char* label, const char* value)
{ (void)level; (void)label; (void)value; ++log_pairs; }
void dluma_log_u64(const char* level, const char* label, ULONGLONG value)
{
    (void)level;
    if (!strcmp(label, "appearance_reason")) {
        ++log_reasons;
        last_reason = value;
    }
}
unsigned int dluma_u64_to_text(ULONGLONG value, char* out, unsigned int capacity)
{ return (unsigned int)snprintf(out, capacity, "%llu", value); }
int dluma_player_actor_binding_frame_ready(void) { return 1; }
int dluma_player_appearance_write_ready(void) { return 1; }
DlumaStatus dluma_capability_registry_set(DlumaCapabilityRegistry* registry,
    uint32_t capability_id, int configured, int ready, DlumaStringView status)
{ (void)registry; (void)capability_id; (void)configured; (void)ready; (void)status; return DLUMA_STATUS_OK; }

DlumaAppearanceReason dluma_player_appearance_capture(DlumaAppearanceCatalog* catalog)
{
    if (forced_capture_reason) return forced_capture_reason;
    catalog->count = 36;
    catalog->rows = calloc(catalog->count, sizeof(*catalog->rows));
    assert(catalog->rows);
    strcpy_s(catalog->character, sizeof(catalog->character), "PlayerMan1");
    catalog->selected = selected;
    catalog->resolved = 1;
    catalog->accessory = 0;
    catalog->resolved_accessory = 0;
    for (uint32_t i = 0; i < catalog->count; ++i) {
        catalog->rows[i].id = (int32_t)i + 1000;
        (void)snprintf(catalog->rows[i].name, sizeof(catalog->rows[i].name), "test%u", i);
    }
    catalog->rows[0].id = 1;
    strcpy_s(catalog->rows[0].name, sizeof(catalog->rows[0].name), "Training");
    catalog->rows[1].id = 176;
    strcpy_s(catalog->rows[1].name, sizeof(catalog->rows[1].name), "mesmer_normal");
    catalog->rows[2].reason = unlocked ? DLUMA_APPEARANCE_OK : DLUMA_APPEARANCE_LOCKED;
    catalog->rows[3].id = catalog->rows[4].id;
    strcpy_s(catalog->rows[5].body_key, sizeof(catalog->rows[5].body_key), "Quote\"Key");
    if (duplicate_name)
        strcpy_s(catalog->rows[34].name, sizeof(catalog->rows[34].name), "mesmer_normal");
    return DLUMA_APPEARANCE_OK;
}

DlumaAppearanceReason dluma_player_appearance_select(const DlumaAppearanceCatalog* catalog,
    uint32_t index, uint32_t* changed)
{
    if (uncertain) return DLUMA_APPEARANCE_UNCERTAIN;
    *changed = selected != catalog->rows[index].id;
    if (*changed) {
        ++writes;
        selected = catalog->rows[index].id;
    }
    return DLUMA_APPEARANCE_OK;
}

static void test_repeated_optional_failure_diagnostics(void)
{
    DlumaModOwner owner = {0};
    DlumaAppearanceSetRequest set = {0};
    DlumaAppearanceSetResult result = {0};
    DlumaAppearanceDiagnosticState diagnostics = {0};
    DlumaAppearanceDiagnosticState distinct_owner = {0};
    uncertain = 0;
    active = 1;
    owner.owner_id = 17U;
    owner.language = DLUMA_MOD_LANGUAGE_LUA;
    owner.scope = DLUMA_SCOPE_PROJECT;
    owner.state = DLUMA_MOD_OWNER_ACTIVE;
    owner.generation = 1U;
    owner.map_generation = generation;
    set.character = (DlumaStringView){"PlayerMan1", 10};
    set.name = (DlumaStringView){"MissingOutfit", 13};
    log_pairs = log_reasons = 0;
    for (uint32_t i = 0; i < 240U; ++i) {
        result.changed = 1U;
        assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &diagnostics) == DLUMA_STATUS_NOT_FOUND);
        assert(result.reason == DLUMA_APPEARANCE_NOT_FOUND && !result.changed);
    }
    printf("same refused outfit for 240 calls: %u text lines + %u reason lines\n",
        log_pairs, log_reasons);
    fflush(stdout);
    assert(log_pairs == 3U && log_reasons == 1U &&
        last_reason == DLUMA_APPEARANCE_NOT_FOUND);
    puts("[PASS] first project Lua refusal retained; 239 repeats keep full caller errors");
    set.name = (DlumaStringView){"MissingOther", 12};
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &diagnostics) == DLUMA_STATUS_NOT_FOUND);
    set.name = (DlumaStringView){"MissingOutfit", 13};
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &diagnostics) == DLUMA_STATUS_NOT_FOUND);
    assert(log_pairs == 6U && log_reasons == 2U);
    forced_capture_reason = DLUMA_APPEARANCE_NOT_READY;
    for (uint32_t i = 0; i < 2U; ++i) {
        assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &diagnostics) == DLUMA_STATUS_UNAVAILABLE);
        assert(result.reason == DLUMA_APPEARANCE_NOT_READY && !result.changed);
    }
    assert(log_pairs == 9U && log_reasons == 3U && last_reason == DLUMA_APPEARANCE_NOT_READY);
    forced_capture_reason = DLUMA_APPEARANCE_NOT_FOUND;
    set.character = (DlumaStringView){"PlayerMan2", 10};
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &diagnostics) == DLUMA_STATUS_NOT_FOUND);
    assert(log_pairs == 12U && log_reasons == 4U && last_reason == DLUMA_APPEARANCE_NOT_FOUND);
    forced_capture_reason = DLUMA_APPEARANCE_OK;
    set.character = (DlumaStringView){"PlayerMan1", 10};
    puts("[PASS] exact character, name and reason are independent; alternating keys do not relog");

    owner.owner_id = 20U;
    owner.scope = DLUMA_SCOPE_MAP;
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    assert(log_pairs == 15U && log_reasons == 5U);
    owner.map_generation = ++generation;
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    assert(log_pairs == 18U && log_reasons == 6U);
    ++owner.generation;
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    assert(log_pairs == 21U && log_reasons == 7U);
    memset(&distinct_owner, 0, sizeof(distinct_owner)); /* newly allocated host context */
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    assert(log_pairs == 24U && log_reasons == 8U);
    puts("[PASS] map generation, owner generation and new host context retain the first failure");

    owner.map_generation = generation + 1U;
    for (uint32_t i = 0; i < 2U; ++i)
        assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    owner.map_generation = generation;
    owner.scope = DLUMA_SCOPE_GLOBAL;
    for (uint32_t i = 0; i < 2U; ++i)
        assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    owner.scope = DLUMA_SCOPE_MAP;
    owner.language = DLUMA_MOD_LANGUAGE_NATIVE;
    for (uint32_t i = 0; i < 2U; ++i)
        assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    assert(log_pairs == 42U && log_reasons == 14U);
    owner.language = DLUMA_MOD_LANGUAGE_LUA;
    uncertain = 1;
    set.name = (DlumaStringView){"mesmer_normal", 13};
    for (uint32_t i = 0; i < 2U; ++i)
        assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_INTERNAL_ERROR);
    assert(log_pairs == 48U && log_reasons == 16U && last_reason == DLUMA_APPEARANCE_UNCERTAIN);
    uncertain = 0;
    for (uint32_t i = 0; i < 2U; ++i)
        assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_OK);
    assert(log_pairs == 54U && log_reasons == 18U && last_reason == DLUMA_APPEARANCE_OK);
    puts("[PASS] stale context, global/native, successes and uncertain writes remain diagnostic");

    log_pairs = log_reasons = 0;
    for (uint32_t i = 0; i < 2U; ++i) {
        set.name = (DlumaStringView){"", 0};
        assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_INVALID_ARGUMENT);
    }
    assert(log_pairs == 1U && log_reasons == 1U && last_reason == DLUMA_APPEARANCE_MALFORMED_KEY);

    for (uint32_t i = 0; i < DLUMA_APPEARANCE_FAILURE_HISTORY + 1U; ++i) {
        char missing[32];
        int length = snprintf(missing, sizeof(missing), "Missing%u", i);
        assert(length > 0 && (size_t)length < sizeof(missing));
        set.name = (DlumaStringView){missing, (uint64_t)length};
        assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, &distinct_owner) == DLUMA_STATUS_NOT_FOUND);
    }
    assert(log_reasons == DLUMA_APPEARANCE_FAILURE_HISTORY + 2U);
    puts("[PASS] unprintable input is not retained; new printable keys still log at capacity");
}

int main(void)
{
    char json[65536];
    DlumaModOwner owner = {0};
    DlumaAppearanceListRequest list = {0};
    DlumaAppearanceListResult page = {0};
    DlumaAppearanceStateResult state = {0};
    DlumaAppearanceSetRequest set = {0};
    DlumaAppearanceSetResult result = {0};
    DlumaNoRequest none = {0};

    page.rows.data = json;
    page.rows.capacity = sizeof(json);
    assert(dluma_player_appearance_invoke(&owner, 3013, &list, &page, NULL) == DLUMA_STATUS_OK);
    assert(page.has_more && page.next_offset == 35 && page.revision);
    assert(strstr(json, "mesmer_normal") && !strstr(json, "\"test2\"") &&
        !strstr(json, "\"test3\"") && strstr(json, "Quote\\\"Key"));
    list.offset = page.next_offset;
    list.revision = page.revision;
    assert(dluma_player_appearance_invoke(&owner, 3013, &list, &page, NULL) == DLUMA_STATUS_OK);
    assert(!page.has_more && page.next_offset == 36 && strstr(json, "\"test35\""));
    unlocked = 1;
    assert(dluma_player_appearance_invoke(&owner, 3013, &list, &page, NULL) == DLUMA_STATUS_STALE_HANDLE);
    assert(page.reason == DLUMA_APPEARANCE_STALE_CATALOG);
    unlocked = 0;
    ++generation;
    assert(dluma_player_appearance_invoke(&owner, 3013, &list, &page, NULL) == DLUMA_STATUS_STALE_HANDLE);
    assert(page.reason == DLUMA_APPEARANCE_STALE_CATALOG);
    list.offset = 0;
    list.revision = 0;
    list.include_unavailable = 1;
    page.rows.capacity = 10;
    assert(dluma_player_appearance_invoke(&owner, 3013, &list, &page, NULL) == DLUMA_STATUS_INSUFFICIENT_BUFFER);
    assert(page.rows.required > 10);
    page.rows.capacity = sizeof(json);
    assert(dluma_player_appearance_invoke(&owner, 3013, &list, &page, NULL) == DLUMA_STATUS_OK);
    assert(strstr(json, "\"selectable\":false,\"reason\":6") &&
        strstr(json, "\"selectable\":false,\"reason\":5"));

    set.character = (DlumaStringView){"Other", 5};
    set.name = (DlumaStringView){"mesmer_normal", 13};
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, NULL) == DLUMA_STATUS_NOT_FOUND);
    assert(result.reason == DLUMA_APPEARANCE_WRONG_CHARACTER && !writes);
    set.character = (DlumaStringView){"PlayerMan1", 10};
    set.name = (DlumaStringView){"test3", 5};
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, NULL) == DLUMA_STATUS_INVALID_ARGUMENT);
    assert(result.reason == DLUMA_APPEARANCE_AMBIGUOUS && !writes);
    set.name = (DlumaStringView){"test2", 5};
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, NULL) == DLUMA_STATUS_UNAVAILABLE);
    assert(result.reason == DLUMA_APPEARANCE_LOCKED && !writes);
    set.name = (DlumaStringView){"mesmer_normal", 13};
    duplicate_name = 1;
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, NULL) == DLUMA_STATUS_INVALID_ARGUMENT);
    assert(result.reason == DLUMA_APPEARANCE_AMBIGUOUS && !writes);
    duplicate_name = 0;
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, NULL) == DLUMA_STATUS_OK);
    assert(result.changed && writes == 1);
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, NULL) == DLUMA_STATUS_OK);
    assert(!result.changed && writes == 1);
    state.state.data = json;
    state.state.capacity = sizeof(json);
    assert(dluma_player_appearance_invoke(&owner, 3014, &none, &state, NULL) == DLUMA_STATUS_OK);
    assert(strstr(json, "\"selected_name\":\"mesmer_normal\"") &&
        strstr(json, "\"resolved_name\":\"Training\"") && strstr(json, "\"pending\":true"));
    uncertain = 1;
    assert(dluma_player_appearance_invoke(&owner, 3015, &set, &result, NULL) == DLUMA_STATUS_INTERNAL_ERROR);
    assert(result.reason == DLUMA_APPEARANCE_UNCERTAIN);
    active = 0;
    assert(dluma_player_appearance_invoke(&owner, 3014, &none, &state, NULL) == DLUMA_STATUS_WRONG_THREAD);
    test_repeated_optional_failure_diagnostics();
    puts("Appearance catalog, safe selection and current-state service contracts passed");
    return 0;
}
