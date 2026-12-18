#ifndef DLUMA_COMBAT_SERVICE_H
#define DLUMA_COMBAT_SERVICE_H

#include "../core/dlw_combat_resolver.h"
#include "../core/dlw_mod_owner.h"

/* Internal, owner-bound host port. The host must bind only an exact-build
 * provider whose callbacks enforce the resolver's documented contract.
 * No pointer in this structure is exposed through the mod API. */
typedef struct DlumaCombatProvider {
    DlumaCombatBackend backend;
    int projectile_events_ready;
} DlumaCombatProvider;

typedef struct DlumaCombatReceipt {
    uint64_t impact_id;
    uint32_t map_generation;
    uint32_t active;
    uint32_t consumed;
    DlumaVec3 position;
    DlumaObjectHandle target;
} DlumaCombatReceipt;

int dluma_combat_service_direct_ready(const DlumaCombatProvider *provider);
int dluma_combat_service_radial_ready(const DlumaCombatProvider *provider);
int dluma_combat_service_impact_ready(const DlumaCombatProvider *provider);
DlumaStatus dluma_combat_service_invoke(const DlumaCombatProvider *provider,
    const DlumaModOwner *owner, DlumaCombatReceipt *receipt,
    uint32_t operation_id, const void *request, DlumaDamageResult *result);
#endif
