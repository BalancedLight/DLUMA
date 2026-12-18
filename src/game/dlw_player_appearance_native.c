#include "dlw_player_appearance_native.h"
#include "../dlw_common.h"
#include <string.h>

/* CBC7 standalone Player. These come from the stock MenuStorage, appearance
 * manager and PlayerAppearanceModule paths, not character-preset machinery. */
#define AP_GAME_SLOT 0x01D07F88U
#define AP_GAME_VTABLE 0x0157D5F8U
#define AP_STATE_SLOT 0x01D07698U
#define AP_CHARACTERS_SLOT 0x01C9CA00U
#define AP_CHARACTERS_COUNT 0x01C9CA08U
#define AP_MODULE_VTABLE 0x01805338U
#define AP_LABEL_BY_ID 0x00AF8A90U
#define AP_SET_PRESET 0x00C633C0U
#define AP_PLAYER_MODULE 4968U
#define AP_PLAYER_CHARACTER 9356U
#define AP_DEFINITION_SIZE 216U
#define AP_CHARACTER_SIZE 320U

typedef unsigned char (__fastcall *AppearanceTest)(const void*);
typedef unsigned char (__fastcall *AppearanceSourceTest)(const void*, int32_t);
typedef unsigned char (__fastcall *AppearanceSet)(const void*, int32_t, int32_t);
typedef const BYTE* (__fastcall *AppearanceLabel)(const void*, int32_t, int32_t);

typedef struct NativeAppearanceString {
    const char* data;
    uint32_t size;
    uint32_t capacity;
} NativeAppearanceString;

typedef struct NativeAppearanceView {
    const BYTE* game;
    const BYTE* session;
    const BYTE* unlocks;
    uint32_t unlock_count;
    int32_t character_id;
    AppearanceSourceTest source_available;
    AppearanceSourceTest mode_available;
    AppearanceTest prologue;
} NativeAppearanceView;

static const BYTE* pointer_at(const BYTE* object, size_t offset)
{
    return *(const BYTE* const*)(object + offset);
}

static int32_t int_at(const BYTE* object, size_t offset)
{
    return *(const int32_t*)(object + offset);
}

static uintptr_t method(const DlumaPlayerActorFrame* frame, const BYTE* object,
    size_t slot)
{
    const BYTE* vtable = pointer_at(object, 0);
    uintptr_t address;
    if (!dluma_is_readable(vtable, slot + sizeof(uintptr_t))) return 0;
    address = *(const uintptr_t*)(vtable + slot);
    if (address < frame->gamedll || address - frame->gamedll >= frame->gamedll_size)
        return 0;
    return address;
}

static int copy_string(char output[DLUMA_APPEARANCE_KEY_BYTES], const BYTE* field)
{
    const NativeAppearanceString* value = (const NativeAppearanceString*)field;
    if (!value->size || value->size >= DLUMA_APPEARANCE_KEY_BYTES ||
        value->size > value->capacity || !dluma_is_readable(value->data, value->size))
        return 0;
    for (uint32_t i = 0; i < value->size; ++i) {
        if ((unsigned char)value->data[i] < 0x20U) return 0;
    }
    if (!MultiByteToWideChar(CP_UTF8, 8U /* MB_ERR_INVALID_CHARS */,
            value->data, (int)value->size, 0, 0)) return 0;
    memcpy(output, value->data, value->size);
    output[value->size] = 0;
    return 1;
}

static void copy_labels(const DlumaAppearanceCatalog* catalog, int32_t character_id,
    DlumaAppearanceRow* row)
{
    const BYTE* body;
    const BYTE* base = (const BYTE*)catalog->frame.gamedll;
    const BYTE* grouped_names;
    if (!dluma_is_readable(catalog->manager, 68U)) return;
    grouped_names = pointer_at(catalog->manager, 56U);
    if ((uint32_t)character_id >= (uint32_t)int_at(catalog->manager, 64U) ||
        !dluma_is_readable(grouped_names, ((uint32_t)character_id + 1U) * 24U))
        return;
    body = ((AppearanceLabel)(base + AP_LABEL_BY_ID))(catalog->manager, character_id, row->id);
    /* AF8A90 returns the second label of the exact stock tree row, or a
     * shared empty string. AF8B20 copies the first label from one TTL slot
     * earlier in a matching row. Keep both copies within this frame. */
    if (dluma_is_readable(body, sizeof(NativeAppearanceString)) &&
        copy_string(row->body_key, body) &&
        dluma_is_readable(body - sizeof(NativeAppearanceString), sizeof(NativeAppearanceString)))
        (void)copy_string(row->head_key, body - sizeof(NativeAppearanceString));
}

static int get_character(DlumaAppearanceCatalog* catalog, int32_t id)
{
    const BYTE* base = (const BYTE*)catalog->frame.gamedll;
    const BYTE* registry = pointer_at(base, AP_CHARACTERS_SLOT);
    uint32_t count = (uint32_t)int_at(base, AP_CHARACTERS_COUNT);
    int found = 0;
    if (!count || count > DLUMA_APPEARANCE_MAX_ROWS ||
        !dluma_is_readable(registry, count * AP_CHARACTER_SIZE)) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        const BYTE* row = registry + AP_CHARACTER_SIZE * i;
        if (int_at(row, 0) == id) {
            if (found || !copy_string(catalog->character, row + 8U)) return 0;
            found = 1;
        }
    }
    return found;
}

static int view_session(const DlumaPlayerActorFrame* frame, NativeAppearanceView* view)
{
    const BYTE* base;
    const BYTE* logical;
    if (!frame || !frame->player || !frame->gamedll ||
        frame->gamedll_size <= AP_GAME_SLOT + sizeof(void*)) return 0;
    base = (const BYTE*)frame->gamedll;
    if (!dluma_is_readable(base + AP_GAME_SLOT, sizeof(void*))) return 0;
    view->game = pointer_at(base, AP_GAME_SLOT);
    if (!dluma_is_readable(view->game, 2736U) ||
        pointer_at(view->game, 0) != base + AP_GAME_VTABLE) return 0;
    view->session = pointer_at(view->game, 1288U);
    if (!dluma_is_readable(view->session, 192U)) return 0;
    logical = pointer_at(view->session, 184U);
    return dluma_is_readable(logical, 96U) && pointer_at(logical, 80U) &&
        pointer_at(logical, 88U) == frame->player;
}

static int open_session(DlumaPlayerActorFrame* frame, NativeAppearanceView* view)
{
    return dluma_player_actor_binding_current_frame(frame) && view_session(frame, view);
}

static int open_view(DlumaAppearanceCatalog* catalog, NativeAppearanceView* view)
{
    const BYTE* base;
    const BYTE* player;
    const BYTE* module;
    const BYTE* state;
    const BYTE* manager;
    const BYTE* vectors;
    const BYTE* definitions;
    const BYTE* unlock_context;
    AppearanceTest use_player_unlocks;
    uint32_t vector_count, count;

    if (!open_session(&catalog->frame, view) ||
        catalog->frame.gamedll_size <= AP_STATE_SLOT + sizeof(void*)) return 0;
    base = (const BYTE*)catalog->frame.gamedll;
    player = catalog->frame.player;
    if (!dluma_is_readable(base + AP_STATE_SLOT, sizeof(void*)) ||
        !dluma_is_readable(base + AP_CHARACTERS_SLOT, sizeof(void*) + sizeof(int32_t)) ||
        !dluma_is_readable(player, AP_PLAYER_CHARACTER + sizeof(int32_t)))
        return 0;
    module = pointer_at(player, AP_PLAYER_MODULE);
    state = pointer_at(base, AP_STATE_SLOT);
    manager = pointer_at(view->game, 2728U);
    if (!dluma_is_readable(module, 40U) || pointer_at(module, 0) != base + AP_MODULE_VTABLE ||
        pointer_at(module, 8U) != player || !player[80U] ||
        !dluma_is_readable(state, 1072U) || !dluma_is_readable(manager, 44U)) return 0;
    view->character_id = int_at(player, AP_PLAYER_CHARACTER);
    vector_count = (uint32_t)int_at(manager, 40U);
    if (view->character_id < 0 || (uint32_t)view->character_id >= vector_count ||
        vector_count > DLUMA_APPEARANCE_MAX_ROWS ||
        int_at(state, 1056U) != view->character_id) return 0;
    vectors = pointer_at(manager, 32U);
    if (!dluma_is_readable(vectors, vector_count * 24U)) return 0;
    vectors += (uint32_t)view->character_id * 24U;
    definitions = pointer_at(vectors, 0);
    count = (uint32_t)int_at(vectors, 8U);
    if (count > DLUMA_APPEARANCE_MAX_ROWS ||
        (count && !dluma_is_readable(definitions, count * AP_DEFINITION_SIZE))) return 0;
    use_player_unlocks = (AppearanceTest)method(&catalog->frame, player, 2504U);
    view->source_available = (AppearanceSourceTest)method(&catalog->frame, view->game, 1096U);
    view->mode_available = (AppearanceSourceTest)method(&catalog->frame, view->game, 2304U);
    view->prologue = (AppearanceTest)method(&catalog->frame, view->game, 2144U);
    if (!use_player_unlocks || !view->source_available ||
        !view->mode_available || !view->prologue) return 0;
    unlock_context = use_player_unlocks(player) ? pointer_at(player, 3704U) : state;
    if (!dluma_is_readable(unlock_context, 108U)) return 0;
    view->unlock_count = (uint32_t)int_at(unlock_context, 104U);
    view->unlocks = pointer_at(unlock_context, 96U);
    if (view->unlock_count > DLUMA_APPEARANCE_MAX_ROWS ||
        (view->unlock_count && !dluma_is_readable(view->unlocks, view->unlock_count * 4U))) return 0;
    catalog->manager = manager;
    catalog->session = view->session;
    catalog->module = module;
    catalog->player_state = state;
    catalog->definitions = definitions;
    catalog->count = count;
    catalog->selected = int_at(state, 1060U);
    catalog->resolved = int_at(module, 24U);
    catalog->accessory = int_at(state, 1068U);
    catalog->resolved_accessory = int_at(module, 32U);
    return get_character(catalog, view->character_id);
}

static DlumaAppearanceReason availability(const NativeAppearanceView* view,
    const BYTE* definition)
{
    const int32_t id = int_at(definition, 4U);
    const int32_t source = int_at(definition, 8U);
    uint32_t i;

    if (id < 0 || !view->source_available(view->game, source) ||
        !view->mode_available(view->game, source) ||
        (view->prologue(view->game) && !definition[150U] && id != 1))
        return DLUMA_APPEARANCE_UNAVAILABLE;
    for (i = 0; i < view->unlock_count; ++i)
        if (int_at(view->unlocks, 4U * i) == id) return DLUMA_APPEARANCE_OK;
    return DLUMA_APPEARANCE_LOCKED;
}

static int same_view(const DlumaAppearanceCatalog* previous,
    const DlumaAppearanceCatalog* current)
{
    return previous->frame.token == current->frame.token &&
        previous->frame.level == current->frame.level &&
        previous->frame.player == current->frame.player &&
        previous->session == current->session && previous->manager == current->manager &&
        previous->module == current->module &&
        previous->player_state == current->player_state &&
        previous->definitions == current->definitions && previous->count == current->count &&
        !strcmp(previous->character, current->character);
}

DlumaAppearanceReason dluma_player_appearance_capture(DlumaAppearanceCatalog* catalog)
{
    NativeAppearanceView view = {0}, checked_view = {0};
    DlumaAppearanceCatalog checked = {0};
    DlumaAppearanceReason reason = DLUMA_APPEARANCE_NOT_READY;
    if (!catalog) return reason;
    __try {
        if (!open_view(catalog, &view)) __leave;
        if (catalog->count) {
            catalog->rows = dluma_alloc(catalog->count * sizeof(*catalog->rows));
            if (!catalog->rows) __leave;
            memset(catalog->rows, 0, catalog->count * sizeof(*catalog->rows));
        }
        for (uint32_t i = 0; i < catalog->count; ++i) {
            const BYTE* definition = (const BYTE*)catalog->definitions + i * AP_DEFINITION_SIZE;
            DlumaAppearanceRow* row = &catalog->rows[i];
            row->id = int_at(definition, 4U);
            row->reason = copy_string(row->name, definition + 16U)
                ? availability(&view, definition) : DLUMA_APPEARANCE_UNAVAILABLE;
            if (row->name[0]) copy_labels(catalog, view.character_id, row);
        }
        if (!open_view(&checked, &checked_view) || !same_view(catalog, &checked) ||
            catalog->selected != checked.selected || catalog->resolved != checked.resolved ||
            catalog->accessory != checked.accessory ||
            catalog->resolved_accessory != checked.resolved_accessory ||
            view.unlocks != checked_view.unlocks || view.unlock_count != checked_view.unlock_count)
            __leave;
        reason = DLUMA_APPEARANCE_OK;
    } __except (1) {
        reason = DLUMA_APPEARANCE_NOT_READY;
    }
    return reason;
}

int dluma_player_appearance_write_ready(void)
{
    return dluma_player_actor_binding_frame_ready();
}

static int solo_owner(const NativeAppearanceView* view)
{
    /* CBC7 ED88B0 stores the effective lobby mode here. A18 CLobby creation
     * assigns 0 to Singleplayer, 1 to multiplayer, and 2 to LAN. Workshop
     * uses SessionCooperativeDI even when this mode is Singleplayer. */
    return int_at(view->session, 80U) == 0;
}

int dluma_player_frame_networked(const DlumaPlayerActorFrame* frame)
{
    NativeAppearanceView view = {0};
    __try {
        if (view_session(frame, &view)) return !solo_owner(&view);
    } __except (1) {
        return -1;
    }
    return -1;
}

int dluma_player_session_networked(void)
{
    DlumaPlayerActorFrame frame = {0};
    __try {
        if (dluma_player_actor_binding_current_frame(&frame))
            return dluma_player_frame_networked(&frame);
    } __except (1) { return -1; }
    return -1;
}

static DlumaAppearanceReason validate_definition(const DlumaAppearanceCatalog* current,
    const NativeAppearanceView* view, uint32_t index, const DlumaAppearanceRow* expected)
{
    const BYTE* definition = (const BYTE*)current->definitions + AP_DEFINITION_SIZE * index;
    char name[DLUMA_APPEARANCE_KEY_BYTES];
    if (int_at(definition, 4U) != expected->id ||
        !copy_string(name, definition + 16U) || strcmp(name, expected->name))
        return DLUMA_APPEARANCE_STALE_CATALOG;
    return availability(view, definition);
}

DlumaAppearanceReason dluma_player_appearance_select(const DlumaAppearanceCatalog* catalog,
    uint32_t index, uint32_t* changed)
{
    static const BYTE prefix[] = {
        0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20
    };
    NativeAppearanceView view = {0}, after_view = {0};
    DlumaAppearanceCatalog current = {0}, after = {0};
    DlumaPlayerVitalsSnapshot vitals;
    DlumaAppearanceReason reason = DLUMA_APPEARANCE_NOT_READY;
    volatile int entered = 0;
    if (!changed || !catalog || index >= catalog->count) return DLUMA_APPEARANCE_NOT_FOUND;
    *changed = 0;
    if (!dluma_player_appearance_write_ready()) return DLUMA_APPEARANCE_UNSUPPORTED_SESSION;
    __try {
        const BYTE* setter;
        const DlumaAppearanceRow* row = &catalog->rows[index];
        if (!open_view(&current, &view) || !same_view(catalog, &current) ||
            current.selected != catalog->selected || current.accessory != catalog->accessory)
            __leave;
        if (!solo_owner(&view)) {
            reason = DLUMA_APPEARANCE_UNSUPPORTED_SESSION;
            __leave;
        }
        if (current.selected == row->id) {
            reason = validate_definition(&current, &view, index, row);
            __leave;
        }
        if (!dluma_player_actor_binding_read_vitals(&vitals) || !vitals.alive ||
            !dluma_is_readable(pointer_at(current.module, 16U), 16U) ||
            !open_view(&after, &after_view) || !same_view(&current, &after) ||
            after.selected != current.selected || after.accessory != current.accessory)
            __leave;
        if (!solo_owner(&after_view)) {
            reason = DLUMA_APPEARANCE_UNSUPPORTED_SESSION;
            __leave;
        }
        /* Check identity and availability on the fresh view immediately
         * before issuing the write, after the native vitals queries. */
        reason = validate_definition(&after, &after_view, index, row);
        if (reason != DLUMA_APPEARANCE_OK) __leave;
        setter = (const BYTE*)current.frame.gamedll + AP_SET_PRESET;
        if (!dluma_is_readable(setter, sizeof(prefix)) || memcmp(setter, prefix, sizeof(prefix))) {
            reason = DLUMA_APPEARANCE_NOT_READY;
            __leave;
        }
        /* Stash uses accessory index zero. The native update owns rendering. */
        entered = 1;
        if (!((AppearanceSet)setter)(after.module, row->id, 0)) {
            reason = DLUMA_APPEARANCE_UNAVAILABLE;
            __leave;
        }
        reason = DLUMA_APPEARANCE_UNCERTAIN;
        if (!open_view(&after, &after_view) || !same_view(&current, &after) ||
            !solo_owner(&after_view) ||
            after.selected != row->id || after.accessory != 0 ||
            int_at(after.module, 28U) != row->id || int_at(after.module, 36U) != 0 ||
            validate_definition(&after, &after_view, index, row) != DLUMA_APPEARANCE_OK)
            __leave;
        dluma_log_u64("INFO", "appearance_native_id", (uint32_t)row->id);
        *changed = 1;
        reason = DLUMA_APPEARANCE_OK;
    } __except (1) {
        reason = entered ? DLUMA_APPEARANCE_UNCERTAIN : DLUMA_APPEARANCE_NOT_READY;
    }
    return reason;
}
