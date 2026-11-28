#include "dlw_player_appearance.h"
#include "../dlw_common.h"
#include "../dlw_lua_project_exit.h"
#include <string.h>

#define DLUMA_APPEARANCE_PAGE_ROWS 32U
#define DLUMA_APPEARANCE_OUTPUT_BYTES 65536U

typedef struct DlumaAppearanceJson {
    char* text;
    size_t size;
    size_t capacity;
    int overflow;
} DlumaAppearanceJson;

static void append(DlumaAppearanceJson* json, const char* text)
{
    size_t length = strlen(text);
    if (json->overflow || length >= json->capacity - json->size) {
        json->overflow = 1;
        return;
    }
    memcpy(json->text + json->size, text, length + 1U);
    json->size += length;
}

static void string_value(DlumaAppearanceJson* json, const char* value)
{
    static const char digits[] = "0123456789abcdef";
    const unsigned char* cursor = (const unsigned char*)value;
    if (!cursor) {
        append(json, "null");
        return;
    }
    append(json, "\"");
    for (; *cursor && !json->overflow; ++cursor) {
        char encoded[7] = {0};
        if (*cursor == '"' || *cursor == '\\') {
            encoded[0] = '\\';
            encoded[1] = (char)*cursor;
        } else if (*cursor < 0x20U) {
            encoded[0] = '\\';
            encoded[1] = 'u';
            encoded[2] = encoded[3] = '0';
            encoded[4] = digits[*cursor >> 4U];
            encoded[5] = digits[*cursor & 0xFU];
        } else {
            encoded[0] = (char)*cursor;
        }
        append(json, encoded);
    }
    append(json, "\"");
}

static void number(DlumaAppearanceJson* json, int32_t value)
{
    char text[24];
    if (value < 0) append(json, "-");
    dluma_u64_to_text(value < 0 ? (uint64_t)-(int64_t)value : (uint64_t)value,
        text, sizeof(text));
    append(json, text);
}

static DlumaStatus publish(DlumaStringBuffer* output, const DlumaAppearanceJson* json)
{
    if (json->overflow) return DLUMA_STATUS_LIMIT_EXCEEDED;
    output->required = json->size + 1U;
    if (!output->data || output->capacity < output->required)
        return DLUMA_STATUS_INSUFFICIENT_BUFFER;
    __try {
        memcpy(output->data, json->text, json->size + 1U);
    } __except (1) {
        return DLUMA_STATUS_INVALID_ARGUMENT;
    }
    return DLUMA_STATUS_OK;
}

static uint64_t fold_revision(uint64_t hash, const void* data, size_t size)
{
    const unsigned char* bytes = data;
    for (size_t index = 0; index < size; ++index) {
        hash ^= bytes[index];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static uint64_t revision(const DlumaAppearanceCatalog* catalog, uint32_t generation,
    uint32_t include_unavailable)
{
    uint64_t hash = fold_revision(UINT64_C(14695981039346656037),
        catalog->character, strlen(catalog->character) + 1U);
    hash = fold_revision(hash, &generation, sizeof(generation));
    hash = fold_revision(hash, &include_unavailable, sizeof(include_unavailable));
    hash = fold_revision(hash, &catalog->frame.player, sizeof(catalog->frame.player));
    hash = fold_revision(hash, &catalog->session, sizeof(catalog->session));
    hash = fold_revision(hash, &catalog->manager, sizeof(catalog->manager));
    hash = fold_revision(hash, catalog->rows, catalog->count * sizeof(*catalog->rows));
    /* The value also travels through a signed Lua integer. */
    hash &= INT64_MAX;
    return hash ? hash : 1U;
}

static DlumaAppearanceReason row_reason(const DlumaAppearanceCatalog* catalog,
    uint32_t index)
{
    const DlumaAppearanceRow* row = &catalog->rows[index];
    for (uint32_t i = 0; i < catalog->count; ++i) {
        if (i != index && (row->id == catalog->rows[i].id ||
                !strcmp(row->name, catalog->rows[i].name)))
            return DLUMA_APPEARANCE_AMBIGUOUS;
    }
    return row->reason;
}

static void append_row(DlumaAppearanceJson* json, const DlumaAppearanceCatalog* catalog,
    uint32_t index, DlumaAppearanceReason reason)
{
    const DlumaAppearanceRow* row = &catalog->rows[index];
    append(json, "{\"character\":");
    string_value(json, catalog->character);
    append(json, ",\"name\":");
    string_value(json, row->name);
    append(json, ",\"native_id\":");
    number(json, row->id);
    append(json, ",\"head_key\":");
    string_value(json, row->head_key);
    append(json, ",\"body_key\":");
    string_value(json, row->body_key);
    append(json, reason == DLUMA_APPEARANCE_OK ? ",\"selectable\":true" : ",\"selectable\":false");
    append(json, ",\"reason\":");
    number(json, reason);
    append(json, "}");
}

static DlumaStatus list_appearances(const DlumaAppearanceCatalog* catalog,
    uint32_t generation, const DlumaAppearanceListRequest* request,
    DlumaAppearanceListResult* result)
{
    uint32_t index, emitted = 0;
    DlumaStatus status;
    DlumaAppearanceJson json = {0};
    if (request->include_unavailable > 1U || (request->offset && !request->revision))
        return DLUMA_STATUS_INVALID_ARGUMENT;
    result->revision = revision(catalog, generation, request->include_unavailable);
    if (request->revision && request->revision != result->revision) {
        result->reason = DLUMA_APPEARANCE_STALE_CATALOG;
        return DLUMA_STATUS_STALE_HANDLE;
    }
    if (request->offset > catalog->count) return DLUMA_STATUS_INVALID_ARGUMENT;
    json.capacity = DLUMA_APPEARANCE_OUTPUT_BYTES;
    json.text = dluma_alloc(json.capacity);
    if (!json.text) return DLUMA_STATUS_LIMIT_EXCEEDED;
    append(&json, "[");
    /* Offsets refer to the loaded definition order. A filtered page advances
     * over skipped rows as well as the copied rows. */
    for (index = request->offset; index < catalog->count && emitted < DLUMA_APPEARANCE_PAGE_ROWS; ++index) {
        DlumaAppearanceReason reason;
        if (!request->include_unavailable && catalog->rows[index].reason != DLUMA_APPEARANCE_OK)
            continue;
        reason = row_reason(catalog, index);
        if (!request->include_unavailable && reason != DLUMA_APPEARANCE_OK)
            continue;
        if (emitted++) append(&json, ",");
        append_row(&json, catalog, index, reason);
    }
    result->next_offset = index;
    result->has_more = index < catalog->count;
    append(&json, "]");
    status = publish(&result->rows, &json);
    dluma_free(json.text);
    return status;
}

static const char* name_for_id(const DlumaAppearanceCatalog* catalog, int32_t id)
{
    const char* name = 0;
    for (uint32_t i = 0; i < catalog->count; ++i) {
        if (catalog->rows[i].id == id) {
            if (name || !catalog->rows[i].name[0] ||
                row_reason(catalog, i) == DLUMA_APPEARANCE_AMBIGUOUS) return 0;
            name = catalog->rows[i].name;
        }
    }
    return name;
}

static DlumaStatus get_appearance(const DlumaAppearanceCatalog* catalog,
    DlumaAppearanceStateResult* result)
{
    char storage[4096];
    DlumaAppearanceJson json = {storage, 0, sizeof(storage), 0};
    append(&json, "{\"character\":");
    string_value(&json, catalog->character);
    append(&json, ",\"selected_name\":");
    string_value(&json, name_for_id(catalog, catalog->selected));
    append(&json, ",\"resolved_name\":");
    string_value(&json, name_for_id(catalog, catalog->resolved));
    append(&json, ",\"native_id\":");
    number(&json, catalog->selected);
    append(&json, ",\"accessory_index\":");
    number(&json, catalog->accessory);
    append(&json, catalog->selected != catalog->resolved ||
        catalog->accessory != catalog->resolved_accessory ? ",\"pending\":true}" : ",\"pending\":false}");
    return publish(&result->state, &json);
}

static int copy_key(char output[DLUMA_APPEARANCE_KEY_BYTES], DlumaStringView view)
{
    if (!view.size || view.size >= DLUMA_APPEARANCE_KEY_BYTES ||
        !dluma_is_readable(view.data, (SIZE_T)view.size)) return 0;
    for (uint64_t i = 0; i < view.size; ++i)
        if ((unsigned char)view.data[i] < 0x20U) return 0;
    if (!MultiByteToWideChar(CP_UTF8, 8U /* MB_ERR_INVALID_CHARS */,
            view.data, (int)view.size, 0, 0)) return 0;
    memcpy(output, view.data, (size_t)view.size);
    output[view.size] = 0;
    return 1;
}

static DlumaAppearanceReason set_appearance(const DlumaAppearanceCatalog* catalog,
    const DlumaAppearanceSetRequest* request, DlumaAppearanceSetResult* result)
{
    char character[DLUMA_APPEARANCE_KEY_BYTES], name[DLUMA_APPEARANCE_KEY_BYTES];
    if (!copy_key(character, request->character) || !copy_key(name, request->name))
        return DLUMA_APPEARANCE_MALFORMED_KEY;
    if (strcmp(character, catalog->character)) return DLUMA_APPEARANCE_WRONG_CHARACTER;
    for (uint32_t i = 0; i < catalog->count; ++i) {
        if (!strcmp(name, catalog->rows[i].name)) {
            DlumaAppearanceReason reason = row_reason(catalog, i);
            if (reason != DLUMA_APPEARANCE_OK) return reason;
            return dluma_player_appearance_select(catalog, i, &result->changed);
        }
    }
    return DLUMA_APPEARANCE_NOT_FOUND;
}

static DlumaStatus status_for_reason(DlumaAppearanceReason reason)
{
    switch (reason) {
    case DLUMA_APPEARANCE_OK: return DLUMA_STATUS_OK;
    case DLUMA_APPEARANCE_MALFORMED_KEY:
    case DLUMA_APPEARANCE_AMBIGUOUS: return DLUMA_STATUS_INVALID_ARGUMENT;
    case DLUMA_APPEARANCE_WRONG_CHARACTER:
    case DLUMA_APPEARANCE_NOT_FOUND: return DLUMA_STATUS_NOT_FOUND;
    case DLUMA_APPEARANCE_STALE_CATALOG: return DLUMA_STATUS_STALE_HANDLE;
    case DLUMA_APPEARANCE_UNCERTAIN: return DLUMA_STATUS_INTERNAL_ERROR;
    default: return DLUMA_STATUS_UNAVAILABLE;
    }
}

void dluma_player_appearance_prepare_capabilities(DlumaCapabilityRegistry* registry)
{
    int ready = dluma_player_actor_binding_frame_ready();
    int writable = ready && dluma_player_appearance_write_ready();
    DlumaStringView read_status = {ready ? "ready" : "exact Player appearance catalog unavailable", 0};
    DlumaStringView write_status = {writable ? "ready" : "qualified local solo appearance setter unavailable", 0};
    read_status.size = strlen(read_status.data);
    write_status.size = strlen(write_status.data);
    (void)dluma_capability_registry_set(registry, DLUMA_CAPABILITY_PLAYER_APPEARANCE,
        1, ready, read_status);
    (void)dluma_capability_registry_set(registry, DLUMA_CAPABILITY_PLAYER_APPEARANCE_WRITE,
        1, writable, write_status);
}

static int should_log_selection(const DlumaModOwner* owner,
    DlumaAppearanceDiagnosticState* diagnostics, DlumaAppearanceReason reason,
    const char* character, const char* name)
{
    DlumaAppearanceFailureDiagnostic* entry;
    uint32_t map_generation;
    /* Preserve every success and uncertain result: that result may mean a
     * mutation reached the engine, unlike an ordinary optional refusal. */
    if (!diagnostics || reason <= DLUMA_APPEARANCE_OK ||
        reason >= DLUMA_APPEARANCE_UNCERTAIN ||
        !owner->owner_id || owner->state != DLUMA_MOD_OWNER_ACTIVE ||
        owner->language != DLUMA_MOD_LANGUAGE_LUA ||
        (owner->scope != DLUMA_SCOPE_MAP && owner->scope != DLUMA_SCOPE_PROJECT))
        return 1;
    map_generation = dluma_lua_runtime_current_map_generation();
    if (!map_generation || map_generation != owner->map_generation)
        return 1;
    if (diagnostics->owner_id != owner->owner_id ||
        diagnostics->owner_generation != owner->generation ||
        diagnostics->map_generation != map_generation) {
        memset(diagnostics, 0, sizeof(*diagnostics));
        diagnostics->owner_id = owner->owner_id;
        diagnostics->owner_generation = owner->generation;
        diagnostics->map_generation = map_generation;
    }
    for (uint32_t i = 0; i < DLUMA_APPEARANCE_FAILURE_HISTORY; ++i) {
        const DlumaAppearanceFailureDiagnostic* prior = &diagnostics->failures[i];
        if (prior->reason == reason && !strcmp(prior->character, character) &&
            !strcmp(prior->name, name))
            return 0;
    }
    /* New keys always log. The oldest entry can be forgotten under churn
     * rather than hiding a first failure when the finite history fills. */
    entry = &diagnostics->failures[diagnostics->next];
    diagnostics->next = (diagnostics->next + 1U) % DLUMA_APPEARANCE_FAILURE_HISTORY;
    entry->reason = reason;
    memcpy(entry->character, character, strlen(character) + 1U);
    memcpy(entry->name, name, strlen(name) + 1U);
    return 1;
}

DlumaStatus dluma_player_appearance_invoke(DlumaModOwner* owner, uint32_t operation,
    const void* request, void* result, DlumaAppearanceDiagnosticState* diagnostics)
{
    DlumaAppearanceCatalog catalog = {0};
    DlumaAppearanceReason reason;
    DlumaStatus status;
    if (!owner || !request || !result || operation < 3013U || operation > 3015U)
        return DLUMA_STATUS_INVALID_ARGUMENT;
    if (!dluma_engine_game_frame_dispatch_active_on_current_thread(&g_dluma.engine))
        return DLUMA_STATUS_WRONG_THREAD;
    reason = dluma_player_appearance_capture(&catalog);
    status = status_for_reason(reason);
    switch (operation) {
    case 3013U:
        ((DlumaAppearanceListResult*)result)->reason = reason;
        if (!reason) status = list_appearances(&catalog, dluma_lua_runtime_current_map_generation(),
            request, result);
        break;
    case 3014U:
        ((DlumaAppearanceStateResult*)result)->reason = reason;
        if (!reason) status = get_appearance(&catalog, result);
        break;
    case 3015U: {
        const DlumaAppearanceSetRequest* query = request;
        DlumaAppearanceSetResult* output = result;
        output->changed = 0;
        if (!reason) reason = set_appearance(&catalog, query, output);
        output->reason = reason;
        status = status_for_reason(reason);
        {
            char character[DLUMA_APPEARANCE_KEY_BYTES], name[DLUMA_APPEARANCE_KEY_BYTES];
            int named = copy_key(character, query->character) && copy_key(name, query->name);
            if (should_log_selection(owner, diagnostics, reason,
                    named ? character : "", named ? name : "")) {
                if (named) {
                    dluma_log_pair("INFO", "appearance_character", character);
                    dluma_log_pair("INFO", "appearance_name", name);
                }
                dluma_log_pair("INFO", "appearance_set", reason == DLUMA_APPEARANCE_UNCERTAIN
                    ? "uncertain" : reason ? "refused" : output->changed ? "selected" : "already_selected");
                dluma_log_u64("INFO", "appearance_reason", reason);
            }
        }
        break;
    }
    }
    dluma_free(catalog.rows);
    return status;
}
