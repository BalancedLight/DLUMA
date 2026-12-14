#ifndef DLUMA_PLAYER_APPEARANCE_H
#define DLUMA_PLAYER_APPEARANCE_H

#include "../core/dlw_capability_registry.h"
#include "../core/dlw_mod_owner.h"
#include "dlw_player_appearance_native.h"

#define DLUMA_APPEARANCE_FAILURE_HISTORY 8U

typedef struct DlumaAppearanceFailureDiagnostic {
    DlumaAppearanceReason reason;
    char character[DLUMA_APPEARANCE_KEY_BYTES];
    char name[DLUMA_APPEARANCE_KEY_BYTES];
} DlumaAppearanceFailureDiagnostic;

/* A private, bounded diagnostic history embedded in one owner's game host
 * context. It neither admits a selection nor caches a selection result. */
typedef struct DlumaAppearanceDiagnosticState {
    uint64_t owner_id;
    uint32_t owner_generation;
    uint32_t map_generation;
    uint32_t next;
    DlumaAppearanceFailureDiagnostic failures[DLUMA_APPEARANCE_FAILURE_HISTORY];
} DlumaAppearanceDiagnosticState;

void dluma_player_appearance_prepare_capabilities(DlumaCapabilityRegistry* registry);
DlumaStatus dluma_player_appearance_invoke(DlumaModOwner* owner, uint32_t operation,
    const void* request, void* result, DlumaAppearanceDiagnosticState* diagnostics);

#endif
