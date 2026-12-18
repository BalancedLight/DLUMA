#ifndef DLUMA_OBJECT_REFLECTION_H
#define DLUMA_OBJECT_REFLECTION_H

#include "../core/dlw_mod_owner.h"
#include "dlw_game_types.h"

typedef enum DlumaReflectionStatus {
    DLUMA_REFLECT_OK,
    DLUMA_REFLECT_INVALID,
    DLUMA_REFLECT_DENIED,
    DLUMA_REFLECT_WRONG_THREAD,
    DLUMA_REFLECT_UNSUPPORTED_BUILD,
    DLUMA_REFLECT_UNAVAILABLE,
    DLUMA_REFLECT_FOREIGN_HANDLE,
    DLUMA_REFLECT_UNKNOWN_HANDLE,
    DLUMA_REFLECT_STALE,
    DLUMA_REFLECT_WRONG_CLASS,
    DLUMA_REFLECT_UNKNOWN_FIELD,
    DLUMA_REFLECT_WRONG_TYPE
} DlumaReflectionStatus;

enum { DLUMA_REFLECT_TYPE_CAPACITY = 32 };

/* Initialize to zero. Names are exact and case-sensitive. Supply field_class
 * to inspect a base declaration. An empty field_class selects the dynamic
 * class. The optional ancestry question is independent of field selection. */
typedef struct DlumaReflectionQuery {
    DlumaObjectHandle handle;
    char ancestor[DLUMA_LUA54_MAX_CLASS_NAME];
    char field_class[DLUMA_LUA54_MAX_CLASS_NAME];
    char field_name[DLUMA_LUA54_MAX_CLASS_NAME];
    char expected_type[DLUMA_REFLECT_TYPE_CAPACITY];
} DlumaReflectionQuery;

typedef struct DlumaReflectionReply {
    uint32_t map_generation;
    char class_name[DLUMA_LUA54_MAX_CLASS_NAME];
    char ancestor[DLUMA_LUA54_MAX_CLASS_NAME];
    uint32_t is_a;
    char field_class[DLUMA_LUA54_MAX_CLASS_NAME];
    char field_name[DLUMA_LUA54_MAX_CLASS_NAME];
    char dictionary_type[DLUMA_REFLECT_TYPE_CAPACITY];
} DlumaReflectionReply;

typedef struct DlumaReflectionUShortReply {
    DlumaReflectionReply metadata;
    uint16_t value;
} DlumaReflectionUShortReply;

#ifdef __cplusplus
extern "C" {
#endif

/* Internal game-thread API. The dispatcher supplies its own active owner.
 * All results are copies. Every failure clears the entire reply. */
DlumaReflectionStatus dluma_native_gameplay_reflect(
    const DlumaModOwner* owner, const DlumaReflectionQuery* query,
    DlumaReflectionReply* reply);

/* Explicit opt-in. OK means the native getter produced a verified copy,
 * including when value is zero. Currently limited to AI.m_CrowdSpawnPlaceId. */
DlumaReflectionStatus dluma_native_gameplay_reflect_ushort(
    const DlumaModOwner* owner, const DlumaReflectionQuery* query,
    DlumaReflectionUShortReply* reply);

#ifdef __cplusplus
}
#endif
#endif
