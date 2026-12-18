#include "dlw_combat_service.h"
#include "../dlw_native_gameplay.h"

typedef struct DlumaBoundCombat {
    const DlumaCombatBackend *backend;
    const DlumaModOwner *owner;
    float radius;
} DlumaBoundCombat;

static int bound_current(void *context)
{
    DlumaBoundCombat *b = (DlumaBoundCombat *)context;
    return b->owner->state == DLUMA_MOD_OWNER_ACTIVE &&
        b->backend->current(b->backend->context);
}
static int bound_target(const DlumaBoundCombat *b, DlumaObjectHandle h)
{
    return h.handle_id && h.owner_id == b->owner->owner_id &&
        h.generation == b->owner->map_generation;
}
static int bound_local_origin(void *context, DlumaVec3 *origin)
{
    DlumaBoundCombat *b = (DlumaBoundCombat *)context;
    return bound_current(context) && b->backend->local_origin &&
        b->backend->local_origin(b->backend->context, origin);
}
static DlumaStatus bound_enumerate(void *context, DlumaVec3 origin, float radius,
    DlumaObjectHandle *targets, uint32_t capacity, uint32_t *count)
{
    DlumaBoundCombat *b = (DlumaBoundCombat *)context;
    DlumaStatus status = b->backend->enumerate(b->backend->context, origin, radius,
        targets, capacity, count);
    uint32_t i;
    if (status != DLUMA_STATUS_OK) return status;
    if (*count > capacity) return DLUMA_STATUS_LIMIT_EXCEEDED;
    for (i = 0; i < *count; ++i)
        if (!bound_target(b, targets[i])) return DLUMA_STATUS_FOREIGN_HANDLE;
    return DLUMA_STATUS_OK;
}
static DlumaCombatCheck bound_inspect(void *context, DlumaVec3 origin, DlumaObjectHandle target, DlumaVec3 *position)
{
    DlumaBoundCombat *b = (DlumaBoundCombat *)context;
    if (!bound_current(context) || !bound_target(b, target)) return DLUMA_COMBAT_CHECK_FAILED;
    return b->backend->inspect(b->backend->context, origin, target, position);
}

/* The provider still owns live hostile-infected eligibility. Only an admitted
 * target can reach the local scene query. Use its exact sight endpoint for
 * both radial falloff and direction, never the ray's clipped endpoint. */
static DlumaCombatCheck radial_inspect(void *context, DlumaVec3 origin,
    DlumaObjectHandle target, DlumaVec3 *position)
{
    const DlumaBoundCombat *binding = (const DlumaBoundCombat *)context;
    DlumaGameVec3 from = {sizeof(DlumaGameVec3), origin.x, origin.y, origin.z};
    DlumaGameVec3 center = {0};
    DlumaRadialSight sight;
    DlumaCombatCheck check;
    if (target.kind != 1U) return DLUMA_COMBAT_CHECK_FAILED;
    check = bound_inspect(context, origin, target, position);
    if (check != DLUMA_COMBAT_CHECK_ELIGIBLE) return check;
    if (!bound_current(context)) return DLUMA_COMBAT_CHECK_FAILED;
    sight = dluma_native_radial_sight(
        target.owner_id, target.handle_id, target.generation, &from, binding->radius, &center);
    if (sight == DLUMA_RADIAL_SIGHT_BLOCKED) return DLUMA_COMBAT_CHECK_BLOCKED;
    if (sight != DLUMA_RADIAL_SIGHT_CLEAR || !bound_current(context))
        return DLUMA_COMBAT_CHECK_FAILED;
    position->x = center.x;
    position->y = center.y;
    position->z = center.z;
    return DLUMA_COMBAT_CHECK_ELIGIBLE;
}
static DlumaCombatOutcome bound_submit(void *context, DlumaVec3 origin, DlumaObjectHandle target,
    DlumaVec3 direction, float health, float physics, DlumaCombatReaction reaction, uint64_t impact_id)
{
    DlumaBoundCombat *b = (DlumaBoundCombat *)context;
    if (!bound_current(context) || !bound_target(b, target)) return DLUMA_COMBAT_FAILED;
    return b->backend->submit(b->backend->context, origin, target, direction, health, physics, reaction, impact_id);
}

int dluma_combat_service_direct_ready(const DlumaCombatProvider *p)
{
    return p && p->backend.current && p->backend.local_origin && p->backend.inspect && p->backend.submit &&
        p->backend.current(p->backend.context);
}

int dluma_combat_service_radial_ready(const DlumaCombatProvider *p)
{
    return p && p->backend.current && p->backend.enumerate &&
        p->backend.inspect && p->backend.submit && p->backend.current(p->backend.context) &&
        dluma_native_radial_sight_ready();
}

int dluma_combat_service_impact_ready(const DlumaCombatProvider *p)
{
    return p && p->projectile_events_ready && p->backend.current &&
        p->backend.current(p->backend.context);
}

DlumaStatus dluma_combat_service_invoke(const DlumaCombatProvider *p,
    const DlumaModOwner *owner, DlumaCombatReceipt *receipt,
    uint32_t operation_id, const void *request, DlumaDamageResult *result)
{
    DlumaCombatCounts counts;
    DlumaBoundCombat binding;
    DlumaCombatBackend backend;
    DlumaStatus status;
    uint64_t impact_id;
    if (!owner || owner->state != DLUMA_MOD_OWNER_ACTIVE || !request || !result)
        return DLUMA_STATUS_UNAVAILABLE;
    if (operation_id == 16001U) {
        const DlumaDealDamageRequest *r = (const DlumaDealDamageRequest *)request;
        if (!dluma_combat_service_direct_ready(p)) return DLUMA_STATUS_UNAVAILABLE;
        if (r->target.owner_id != owner->owner_id) return DLUMA_STATUS_FOREIGN_HANDLE;
        if (r->target.generation != owner->map_generation) return DLUMA_STATUS_STALE_HANDLE;
        impact_id = r->impact_id;
        if (impact_id && (!receipt || !receipt->target.handle_id ||
            r->target.owner_id != receipt->target.owner_id ||
            r->target.handle_id != receipt->target.handle_id ||
            r->target.generation != receipt->target.generation ||
            r->target.kind != receipt->target.kind)) return DLUMA_STATUS_ACCESS_DENIED;
    } else if (operation_id == 16002U) {
        const DlumaRadialDamageRequest *r = (const DlumaRadialDamageRequest *)request;
        if (!dluma_combat_service_radial_ready(p)) return DLUMA_STATUS_UNAVAILABLE;
        impact_id = r->impact_id;
        if (impact_id && (!receipt || r->origin.x != receipt->position.x ||
            r->origin.y != receipt->position.y || r->origin.z != receipt->position.z))
            return DLUMA_STATUS_ACCESS_DENIED;
    } else return DLUMA_STATUS_UNAVAILABLE;
    if (receipt && receipt->active && (!impact_id || impact_id != receipt->impact_id))
        return DLUMA_STATUS_ACCESS_DENIED;
    if (impact_id) {
        if (!receipt || !receipt->active || receipt->consumed ||
            receipt->impact_id != impact_id || receipt->map_generation != owner->map_generation)
            return DLUMA_STATUS_ACCESS_DENIED;
        /* Consume before entering a host call: even uncertain results cannot
         * be replayed. Receipt authority exists only in the callback stack. */
        receipt->consumed = 1U;
    }
    binding.backend = &p->backend;
    binding.owner = owner;
    binding.radius = operation_id == 16002U ? ((const DlumaRadialDamageRequest*)request)->radius : 0.0F;
    backend.context = &binding;
    backend.current = bound_current;
    backend.local_origin = bound_local_origin;
    backend.enumerate = p->backend.enumerate ? bound_enumerate : 0;
    backend.inspect = operation_id == 16002U ? radial_inspect : bound_inspect;
    backend.submit = bound_submit;
    if (operation_id == 16001U)
        status = dluma_combat_resolve_direct(&backend, (const DlumaDealDamageRequest *)request, &counts);
    else
        status = dluma_combat_resolve_radial(&backend, (const DlumaRadialDamageRequest *)request, &counts);
    result->affected = counts.affected;
    result->blocked = counts.blocked;
    result->failed = counts.failed;
    result->uncertain = counts.uncertain;
    return status;
}
