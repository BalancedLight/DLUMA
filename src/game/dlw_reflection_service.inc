/* Public metadata v1. Only admit names with a defined negative answer.
 * Private dictionary entries never extend the public contract. */
#include "dlw_reflection_service.h"

int dluma_game_reflection_supported(void)
{
    return dluma_player_actor_binding_frame_ready() &&
        dluma_reflect_bindings_ready(&g_dluma_native.backend);
}

static int dluma_reflection_known_class(const char* name)
{
    static const char* const bases[] = {"IGSObject", "PlayerDI", "SensorArea"};
    unsigned i;
    for (i = 0; i < DLUMA_ARRAY_COUNT(bases); ++i)
        if (dluma_native_streq(name, bases[i])) return 1;
    for (i = 0; i < DLUMA_ARRAY_COUNT(g_dluma_v1_fields); ++i)
        if (dluma_native_streq(name, g_dluma_v1_fields[i].field_class)) return 1;
    return 0;
}

static DlumaStatus dluma_reflection_failure(DlumaReflectionStatus status)
{
    switch (status) {
    case DLUMA_REFLECT_INVALID: return DLUMA_STATUS_INVALID_ARGUMENT;
    case DLUMA_REFLECT_DENIED: return DLUMA_STATUS_ACCESS_DENIED;
    case DLUMA_REFLECT_WRONG_THREAD: return DLUMA_STATUS_WRONG_THREAD;
    case DLUMA_REFLECT_FOREIGN_HANDLE: return DLUMA_STATUS_FOREIGN_HANDLE;
    case DLUMA_REFLECT_UNKNOWN_HANDLE:
    case DLUMA_REFLECT_STALE: return DLUMA_STATUS_STALE_HANDLE;
    case DLUMA_REFLECT_WRONG_CLASS:
    case DLUMA_REFLECT_UNKNOWN_FIELD: return DLUMA_STATUS_NOT_FOUND;
    default: return DLUMA_STATUS_UNAVAILABLE;
    }
}

/* Called by the shared API dispatcher after record, text and owner validation. */
DlumaStatus dluma_game_reflection_invoke(
    const DlumaModOwner* owner, uint32_t operation, const void* request, void* result)
{
    DlumaReflectionQuery query = {0};
    DlumaReflectionReply copy;
    DlumaReflectionStatus status;
    DlumaStringBuffer* output;
    const char* text;
    int known = 1;
    char name[DLUMA_LUA54_MAX_CLASS_NAME] = {0};
    if (operation == DLUMA_OP_REFLECTION_CLASS_OF) {
        query.handle = ((const DlumaObjectRequest*)request)->handle;
    } else {
        const DlumaReflectionNameRequest* input = (const DlumaReflectionNameRequest*)request;
        unsigned i;
        query.handle = input->handle;
        if (!input->name.data || !input->name.size || input->name.size >= sizeof(name))
            return DLUMA_STATUS_INVALID_ARGUMENT;
        memcpy(name, input->name.data, (size_t)input->name.size);
        if (!dluma_reflect_name(name, sizeof(name), operation == DLUMA_OP_REFLECTION_IS_A ? ':' : 0))
            return DLUMA_STATUS_INVALID_ARGUMENT;
        if (operation == DLUMA_OP_REFLECTION_IS_A) {
            known = dluma_reflection_known_class(name);
            if (known) memcpy(query.ancestor, name, sizeof(name));
        } else if (operation == DLUMA_OP_REFLECTION_FIELD_TYPE) {
            known = 0;
            for (i = 0; i < DLUMA_ARRAY_COUNT(g_dluma_v1_fields); ++i) {
                const DlumaFieldDeclaration* row = &g_dluma_v1_fields[i];
                if (!dluma_native_streq(name, row->name)) continue;
                dluma_str_copy(query.field_class, sizeof(query.field_class), row->field_class);
                memcpy(query.field_name, name, sizeof(name));
                known = 1;
                break;
            }
        } else return DLUMA_STATUS_INVALID_ARGUMENT;
    }

    /* Even an unknown name must pass current-handle validation first. */
    status = dluma_native_gameplay_reflect(owner, &query, &copy);
    if (status != DLUMA_REFLECT_OK) return dluma_reflection_failure(status);
    if (operation == DLUMA_OP_REFLECTION_IS_A) {
        int exact = dluma_native_streq(name, copy.class_name);
        if (!known && !exact) return DLUMA_STATUS_NOT_FOUND;
        ((DlumaBoolResult*)result)->value = exact || copy.is_a;
        return DLUMA_STATUS_OK;
    }
    if (!known) return DLUMA_STATUS_NOT_FOUND;
    text = operation == DLUMA_OP_REFLECTION_CLASS_OF ? copy.class_name : copy.dictionary_type;
    output = &((DlumaReflectionTextResult*)result)->text;
    output->required = strlen(text) + 1U;
    if (!output->data || output->capacity < output->required)
        return DLUMA_STATUS_INSUFFICIENT_BUFFER;
    memcpy(output->data, text, (size_t)output->required);
    return DLUMA_STATUS_OK;
}
