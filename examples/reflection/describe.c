/* In a game-thread callback, pass an existing world.find handle and
 * caller-owned storage. This example inspects the field only for AI. */
#include "dluma_api.h"

typedef struct ExampleMetadata {
    char class_name[96];
    uint32_t is_ai;
    char field_type[32];
} ExampleMetadata;

DlumaStatus describe_object(const DlumaApiV1* api, DlumaObjectHandle handle, ExampleMetadata* out)
{
    DlumaReflectionV1 reflection = {0};
    DlumaObjectRequest object = {0};
    DlumaReflectionNameRequest named = {0};
    DlumaReflectionTextResult text = {0};
    DlumaBoolResult match = {0};
    DlumaStringView id = {DLUMA_SERVICE_REFLECTION_V1, sizeof(DLUMA_SERVICE_REFLECTION_V1) - 1};
    DlumaStatus status;
    if (!api || !api->get_service || !out) return DLUMA_STATUS_INVALID_ARGUMENT;
    *out = (ExampleMetadata){0};
    status = api->get_service(api->context, id, 1, &reflection, sizeof(reflection));
    if (status != DLUMA_STATUS_OK || reflection.version != 1 ||
        reflection.struct_size < sizeof(reflection) || !reflection.class_of ||
        !reflection.is_a || !reflection.field_type) return DLUMA_STATUS_UNAVAILABLE;

    object.struct_size = sizeof(object);
    object.struct_version = 1;
    object.handle = handle;
    text.struct_size = sizeof(text);
    text.struct_version = 1;
    text.text.data = out->class_name;
    text.text.capacity = sizeof(out->class_name);
    status = reflection.class_of(reflection.context, &object, &text);
    if (status != DLUMA_STATUS_OK) return status;

    named.struct_size = sizeof(named);
    named.struct_version = 1;
    named.handle = handle;
    named.name = (DlumaStringView){"AI", 2};
    match.struct_size = sizeof(match);
    match.struct_version = 1;
    status = reflection.is_a(reflection.context, &named, &match);
    if (status != DLUMA_STATUS_OK) return status;
    out->is_ai = match.value;
    if (!out->is_ai) return DLUMA_STATUS_OK;

    named.name = (DlumaStringView){"m_CrowdSpawnPlaceId", sizeof("m_CrowdSpawnPlaceId") - 1};
    text.text.data = out->field_type;
    text.text.capacity = sizeof(out->field_type);
    return reflection.field_type(reflection.context, &named, &text);
}
