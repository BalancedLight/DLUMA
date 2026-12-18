/* Included by dlw_native_gameplay.c so the scoped handle and its receiver
 * stay private to the existing index. No separate object registry. */
#include "dlw_object_reflection.h"
#include "../dlw_frontend_level.h"

typedef struct DlumaFieldDeclaration {
    const char* field_class;
    const char* name;
    const char* type;
} DlumaFieldDeclaration;

/* Sorted by class and name. The public v1 subset has unique field names. */
static const DlumaFieldDeclaration g_dluma_v1_fields[] = {
    {"AI", "m_CrowdSpawnPlaceId", "ushort"},
    {"HumanAI", "m_Boss", "bool"},
    {"ModelObject", "m_sMeshName", "string"},
    {"SpawnPoint", "m_LEnableState", "bool"},
};

#if defined(DLUMA_REFLECTION_PRIVATE_DICTIONARY)
static const DlumaFieldDeclaration g_dluma_field_declarations[] = {
#include <dluma_reflection_dictionary.inc>
};
#else
#define g_dluma_field_declarations g_dluma_v1_fields
#endif

static const DlumaFieldDeclaration* dluma_reflect_declaration(
    const char* field_class, const char* name)
{
    size_t lo = 0, hi = DLUMA_ARRAY_COUNT(g_dluma_field_declarations);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const DlumaFieldDeclaration* row = &g_dluma_field_declarations[mid];
        int order = strcmp(field_class, row->field_class);
        if (!order) order = strcmp(name, row->name);
        if (!order) return row;
        if (order < 0) hi = mid;
        else lo = mid + 1;
    }
    return NULL;
}

/* One identifier, optionally qualified with namespace separators for a
 * class or spaces for a dictionary type. Never parse paths or expressions. */
static int dluma_reflect_name(const char* text, size_t capacity, char separator)
{
    size_t i;
    int start = 1;
    for (i = 0; i < capacity; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (!c) return !start;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' ||
            (!start && c >= '0' && c <= '9')) {
            start = 0;
        } else if (!start && c == separator) {
            if (c == ':' && (++i == capacity || text[i] != ':')) return 0;
            start = 1;
        } else return 0;
    }
    return 0;
}

static int dluma_reflect_query_valid(const DlumaReflectionQuery* q)
{
    if (!q->handle.handle_id || !q->handle.owner_id || !q->handle.generation ||
        q->handle.kind != 1U) return 0;
    if (q->ancestor[0] && !dluma_reflect_name(q->ancestor, sizeof(q->ancestor), ':'))
        return 0;
    if (!q->field_name[0]) return !q->field_class[0] && !q->expected_type[0];
    return dluma_reflect_name(q->field_name, sizeof(q->field_name), 0) &&
        (!q->field_class[0] || dluma_reflect_name(q->field_class, sizeof(q->field_class), ':')) &&
        (!q->expected_type[0] || dluma_reflect_name(q->expected_type, sizeof(q->expected_type), ' '));
}

static DlumaReflectionStatus dluma_reflect_access(
    const DlumaModOwner* owner, DlumaObjectHandle handle)
{
    DlumaStatus status;
    if (!owner || owner->struct_size < sizeof(*owner) ||
        owner->struct_version != DLUMA_MOD_OWNER_STRUCT_VERSION ||
        owner->access_count > DLUMA_MOD_OWNER_MAX_ACCESS || !owner->generation)
        return DLUMA_REFLECT_INVALID;
    /* world.find permits global, project and map owners on the game thread. */
    status = dluma_mod_owner_require(
        owner, 7U, DLUMA_ACCESS_WORLD_QUERY, 1U, GetCurrentThreadId());
    if (status == DLUMA_STATUS_WRONG_THREAD) return DLUMA_REFLECT_WRONG_THREAD;
    if (status != DLUMA_STATUS_OK) return DLUMA_REFLECT_DENIED;
    if (owner->owner_id != handle.owner_id) return DLUMA_REFLECT_FOREIGN_HANDLE;
    if (owner->map_generation != handle.generation) return DLUMA_REFLECT_STALE;
    if (!dluma_engine_game_frame_dispatch_active_on_current_thread(&g_dluma.engine))
        return DLUMA_REFLECT_WRONG_THREAD;
    /* This cached gate covers the classified Player executable and exact
     * module hashes. Never hash files or borrow a local actor per query. */
    if (!dluma_player_actor_binding_frame_ready()) return DLUMA_REFLECT_UNSUPPORTED_BUILD;
    return DLUMA_REFLECT_OK;
}

static int dluma_reflect_bindings_ready(const DlumaNativeGameplayBackend* b)
{
#if !defined(DLUMA_NATIVE_FAKE_TESTS)
    const DlumaNativeProductionBackend* p = &g_dluma_native.production;
    if (!g_dluma_native.production_backend || b->user != p ||
        p->engine != GetModuleHandleW(L"engine_x64_rwdi.dll") ||
        p->gamedll != GetModuleHandleW(L"gamedll_x64_rwdi.dll") ||
        !p->get_class_name || !p->from_class_name ||
        b->object_class != dluma_native_prod_object_class ||
        b->object_is_a != dluma_native_prod_object_is_a) return 0;
#endif
    return (g_dluma_native.static_readiness & DLUMA_NATIVE_READY_WORLD_FIND) &&
        b->active_level && b->object_by_id && b->object_level && b->object_id &&
        b->complete_object && b->object_name && b->object_class && b->object_is_a;
}

/* Stack-local proof of the dispatch, owner and published world being read. */
typedef struct DlumaReflectionScope {
    const DlumaModOwner* owner;
    uint32_t owner_generation;
    DlumaObjectHandle key;
    uint64_t frame;
    uint64_t epoch;
    void* level;
} DlumaReflectionScope;

static int dluma_reflect_current(const DlumaReflectionScope* scope)
{
    return scope->owner->generation == scope->owner_generation &&
        scope->owner->state == DLUMA_MOD_OWNER_ACTIVE &&
        scope->owner->map_generation == scope->key.generation &&
        scope->owner->owner_id == scope->key.owner_id &&
        dluma_lua_runtime_context_transition_available() &&
        dluma_native_position_context_current(scope->epoch, scope->key.generation, scope->level) &&
        dluma_engine_game_frame_route_token(&g_dluma.engine) == scope->frame &&
        (dluma_native_gameplay_readiness() & DLUMA_NATIVE_READY_WORLD_FIND);
}

static int dluma_reflect_level_current(const DlumaReflectionScope* scope)
{
    const DlumaNativeGameplayBackend* b = &g_dluma_native.backend;
    char map[DLUMA_MAX_MAP_NAME] = {0};
    return dluma_reflect_current(scope) &&
        b->active_level(b->user, map, DLUMA_ARRAY_COUNT(map)) == scope->level &&
        !map[sizeof(map) - 1] && !dluma_stricmp(map, g_dluma_native.map) &&
        dluma_reflect_current(scope);
}

static DlumaReflectionStatus dluma_reflect_resolve(
    const DlumaReflectionScope* scope, DlumaNativeHandle* handle)
{
    const DlumaNativeGameplayBackend* b = &g_dluma_native.backend;
    DlumaObjectHandle key = scope->key;
    DlumaNativeIndexEntry* entry = &handle->entry;
    DlumaGameError error = {0};
    char actual[DLUMA_LUA54_MAX_CLASS_NAME] = {0};

    if (!dluma_reflect_level_current(scope)) return DLUMA_REFLECT_STALE;
    if (!dluma_native_find_handle(key.owner_id, key.handle_id, key.generation, handle, &error)) {
        if (dluma_native_streq(error.code, "foreign_object_handle")) return DLUMA_REFLECT_FOREIGN_HANDLE;
        if (dluma_native_streq(error.code, "unknown_object_handle")) return DLUMA_REFLECT_UNKNOWN_HANDLE;
        return DLUMA_REFLECT_STALE;
    }
    /* Restrict this first reader to root-owned receivers for which find_handle
     * proves the ID round trip. A same-name child level is insufficient. */
    if (!handle->active || entry->level != scope->level || entry->index_epoch != scope->epoch ||
        !dluma_reflect_current(scope) ||
        b->object_level(b->user, entry->object) != scope->level ||
        !dluma_reflect_current(scope) ||
        b->object_id(b->user, entry->object) != entry->object_id ||
        !dluma_reflect_current(scope) ||
        !b->object_class(b->user, entry->object, actual, DLUMA_ARRAY_COUNT(actual)) ||
        !dluma_reflect_name(actual, sizeof(actual), ':') ||
        !dluma_native_streq(actual, entry->class_name) ||
        !dluma_reflect_current(scope)) return DLUMA_REFLECT_STALE;
    return DLUMA_REFLECT_OK;
}

static int dluma_reflect_same_receiver(
    const DlumaReflectionScope* scope, const DlumaNativeIndexEntry* before)
{
    DlumaNativeHandle after;
    return dluma_reflect_resolve(scope, &after) == DLUMA_REFLECT_OK &&
        after.entry.object == before->object && after.entry.complete == before->complete &&
        after.entry.object_id == before->object_id &&
        dluma_native_streq(after.entry.class_name, before->class_name) &&
        dluma_native_streq(after.entry.name, before->name);
}

#include "dlw_reflection_ushort.inc"

static DlumaReflectionStatus dluma_reflect_read(
    const DlumaModOwner* owner, const DlumaReflectionQuery* q, DlumaReflectionReply* out, uint16_t* value)
{
    const DlumaNativeGameplayBackend* b = &g_dluma_native.backend;
    DlumaNativeHandle first;
    const DlumaNativeIndexEntry* entry = &first.entry;
    const DlumaFieldDeclaration* field = NULL;
    DlumaReflectionStatus status;
    DlumaReflectionScope scope;
    int matches = 1;

    if (!dluma_reflect_query_valid(q) || (value && !q->field_name[0])) return DLUMA_REFLECT_INVALID;
    status = dluma_reflect_access(owner, q->handle);
    if (status != DLUMA_REFLECT_OK) return status;
    if (!dluma_reflect_bindings_ready(b)) return DLUMA_REFLECT_UNAVAILABLE;
    scope.owner = owner;
    scope.owner_generation = owner->generation;
    scope.key = q->handle;
    scope.frame = dluma_engine_game_frame_route_token(&g_dluma.engine);
    scope.epoch = g_dluma_native.index_epoch;
    scope.level = g_dluma_native.level;
    if (!scope.frame || !scope.epoch || !scope.level || !g_dluma_native.map[0] ||
        dluma_frontend_level_name_is_frontend(g_dluma_native.map)) return DLUMA_REFLECT_STALE;
    status = dluma_reflect_resolve(&scope, &first);
    if (status != DLUMA_REFLECT_OK) return status;

    if (q->ancestor[0]) {
        out->is_a = b->object_is_a(b->user, entry->object, q->ancestor) != 0;
        if (!dluma_reflect_current(&scope)) return DLUMA_REFLECT_STALE;
        dluma_str_copy(out->ancestor, DLUMA_ARRAY_COUNT(out->ancestor), q->ancestor);
    }
    if (q->field_name[0]) {
        const char* cls = q->field_class[0] ? q->field_class : entry->class_name;
        field = dluma_reflect_declaration(cls, q->field_name);
        if (field && !dluma_native_streq(cls, entry->class_name)) {
            if (dluma_native_streq(cls, q->ancestor)) {
                matches = out->is_a != 0;
            } else {
                if (q->ancestor[0] && !dluma_reflect_same_receiver(&scope, entry))
                    return DLUMA_REFLECT_STALE;
                matches = b->object_is_a(b->user, entry->object, cls) != 0;
            }
        }
    }

    /* Re-resolve after callbacks. Never refresh a handle by object name. */
    if (!dluma_reflect_same_receiver(&scope, entry) ||
        !dluma_reflect_level_current(&scope) ||
        dluma_reflect_access(owner, q->handle) != DLUMA_REFLECT_OK)
        return DLUMA_REFLECT_STALE;

    if (q->field_name[0]) {
        if (!field) return DLUMA_REFLECT_UNKNOWN_FIELD;
        if (!matches) return DLUMA_REFLECT_WRONG_CLASS;
        if (q->expected_type[0] && !dluma_native_streq(q->expected_type, field->type))
            return DLUMA_REFLECT_WRONG_TYPE;
        if (value) {
            status = dluma_reflect_copy_ushort(&scope, entry, field, value);
            if (status != DLUMA_REFLECT_OK) return status;
        }
        dluma_str_copy(out->field_class, DLUMA_ARRAY_COUNT(out->field_class), field->field_class);
        dluma_str_copy(out->field_name, DLUMA_ARRAY_COUNT(out->field_name), field->name);
        dluma_str_copy(out->dictionary_type, DLUMA_ARRAY_COUNT(out->dictionary_type), field->type);
    }
    out->map_generation = q->handle.generation;
    dluma_str_copy(out->class_name, DLUMA_ARRAY_COUNT(out->class_name), entry->class_name);
    return DLUMA_REFLECT_OK;
}

DlumaReflectionStatus dluma_native_gameplay_reflect(
    const DlumaModOwner* owner, const DlumaReflectionQuery* query, DlumaReflectionReply* reply)
{
    DlumaReflectionReply snapshot = {0};
    DlumaReflectionStatus status;
    if (!reply) return DLUMA_REFLECT_INVALID;
    memset(reply, 0, sizeof(*reply));
    if (!query) return DLUMA_REFLECT_INVALID;
    __try {
        const DlumaReflectionQuery request = *query;
        status = dluma_reflect_read(owner, &request, &snapshot, NULL);
    } __except (1) {
        return DLUMA_REFLECT_UNAVAILABLE;
    }
    if (status == DLUMA_REFLECT_OK) *reply = snapshot;
    return status;
}

DlumaReflectionStatus dluma_native_gameplay_reflect_ushort(
    const DlumaModOwner* owner, const DlumaReflectionQuery* query, DlumaReflectionUShortReply* reply)
{
    DlumaReflectionUShortReply snapshot = {0};
    DlumaReflectionStatus status;
    if (!reply) return DLUMA_REFLECT_INVALID;
    memset(reply, 0, sizeof(*reply));
    if (!query) return DLUMA_REFLECT_INVALID;
    __try {
        const DlumaReflectionQuery request = *query;
        status = dluma_reflect_read(owner, &request, &snapshot.metadata, &snapshot.value);
    } __except (1) {
        return DLUMA_REFLECT_UNAVAILABLE;
    }
    if (status == DLUMA_REFLECT_OK) *reply = snapshot;
    return status;
}

#include "dlw_reflection_service.inc"
