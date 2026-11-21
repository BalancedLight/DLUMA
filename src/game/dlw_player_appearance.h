#ifndef DLUMA_PLAYER_APPEARANCE_H
#define DLUMA_PLAYER_APPEARANCE_H

#include "../core/dlw_capability_registry.h"
#include "../core/dlw_mod_owner.h"

void dluma_player_appearance_prepare_capabilities(DlumaCapabilityRegistry* registry);
DlumaStatus dluma_player_appearance_invoke(DlumaModOwner* owner, uint32_t operation,
    const void* request, void* result);

#endif
