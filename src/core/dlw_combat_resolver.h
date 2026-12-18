#ifndef DLUMA_COMBAT_RESOLVER_H
#define DLUMA_COMBAT_RESOLVER_H

#include "../../sdk/c/dluma_api.h"

#define DLUMA_COMBAT_MAX_TARGETS 64U

typedef enum DlumaCombatCheck {
    DLUMA_COMBAT_CHECK_ELIGIBLE = 0,
    DLUMA_COMBAT_CHECK_BLOCKED,
    DLUMA_COMBAT_CHECK_FAILED
} DlumaCombatCheck;

typedef enum DlumaCombatOutcome {
    DLUMA_COMBAT_APPLIED = 0,
    DLUMA_COMBAT_BLOCKED,
    DLUMA_COMBAT_FAILED,
    DLUMA_COMBAT_UNCERTAIN
} DlumaCombatOutcome;

typedef enum DlumaCombatReaction {
    DLUMA_COMBAT_STAGGER = 0,
    DLUMA_COMBAT_KNOCKDOWN,
    DLUMA_COMBAT_NO_REACTION
} DlumaCombatReaction;

typedef struct DlumaCombatCounts {
    uint32_t affected, blocked, failed, uncertain;
} DlumaCombatCounts;

/* All callbacks run synchronously under one owner-bound Player game-frame.
 * current must reject loss of player, map, capability or host authority.
 * enumerate returns a complete copied set of canonical owner-bound handles,
 * or a failure without applying any damage. Never return a partial set.
 * inspect revalidates this exact handle on the same frame, excluding the local
 * player, friendly and dead actors, and checks line of sight. On ELIGIBLE it
 * also copies a finite world-space position.
 * submit revalidates the same authority, handle and LOS immediately before
 * one native hit. Its impact ID is provenance, never a requested target ID.
 * It must return UNCERTAIN if a hit may have occurred before failure.
 * The caller validates ownership and replay of nonzero impact IDs separately. */
typedef struct DlumaCombatBackend {
    void *context;
    int (*current)(void *context);
    int (*local_origin)(void *context, DlumaVec3 *origin);
    DlumaStatus (*enumerate)(void *context, DlumaVec3 origin, float radius,
        DlumaObjectHandle *targets, uint32_t capacity, uint32_t *count);
    DlumaCombatCheck (*inspect)(void *context, DlumaVec3 origin, DlumaObjectHandle target,
        DlumaVec3 *position);
    DlumaCombatOutcome (*submit)(void *context, DlumaVec3 origin, DlumaObjectHandle target,
        DlumaVec3 direction, float health, float physics,
        DlumaCombatReaction reaction, uint64_t impact_id);
} DlumaCombatBackend;

#ifdef __cplusplus
extern "C" {
#endif
DlumaStatus dluma_combat_resolve_direct(const DlumaCombatBackend *backend,
    const DlumaDealDamageRequest *request, DlumaCombatCounts *counts);
DlumaStatus dluma_combat_resolve_radial(const DlumaCombatBackend *backend,
    const DlumaRadialDamageRequest *request, DlumaCombatCounts *counts);
#ifdef __cplusplus
}
#endif
#endif
