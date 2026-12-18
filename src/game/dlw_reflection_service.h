#ifndef DLUMA_REFLECTION_SERVICE_H
#define DLUMA_REFLECTION_SERVICE_H

#include "../core/dlw_mod_owner.h"
#include "../generated/dluma_api_catalog.generated.h"

int dluma_game_reflection_supported(void);
DlumaStatus dluma_game_reflection_invoke(
    const DlumaModOwner* owner, uint32_t operation, const void* request, void* result);

#endif
