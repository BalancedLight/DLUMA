#ifndef DLUMA_ANIMATION_PACK_RUNTIME_H
#define DLUMA_ANIMATION_PACK_RUNTIME_H

#include "dlw_common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum DlumaProjectPackRegistration {
    DLUMA_PROJECT_PACK_REFUSED,
    DLUMA_PROJECT_PACK_REGISTERED,
    DLUMA_PROJECT_PACK_NAME_IN_USE,
    DLUMA_PROJECT_PACK_UNAVAILABLE
} DlumaProjectPackRegistration;

/* Append only, for an admitted project and a held absolute archive path. */
DlumaProjectPackRegistration dluma_animation_pack_runtime_register_project(
    const WCHAR* absolute_pack_path, const char* name_key);

int dluma_animation_pack_runtime_editor_registry_ready(void);

typedef struct DlumaAnimationPackSwap {
    char requested_path[DLUMA_MAX_WPATH];
    char previous_path[DLUMA_MAX_WPATH];
    void* requested_handle;
    void* previous_handle;
    unsigned int changed;
    unsigned int registered;
    unsigned int previous_unmounted;
    unsigned int rollback_attempted;
    unsigned int rollback_succeeded;
} DlumaAnimationPackSwap;

int dluma_animation_pack_runtime_swap(
    const WCHAR* absolute_pack_path,
    DlumaAnimationPackSwap* swap);
int dluma_animation_pack_runtime_rollback(DlumaAnimationPackSwap* swap);
int dluma_animation_pack_runtime_retained(void);
void dluma_animation_pack_runtime_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
