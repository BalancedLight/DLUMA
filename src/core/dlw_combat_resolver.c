#include "dlw_combat_resolver.h"

/* Scaling before the Newton iteration keeps the input between one and three.
 * No CRT math function is needed on the native loader path. */
static double root_unit_range(double value)
{
    double root = value > 1.0 ? value : 1.0;
    unsigned int i;
    for (i = 0; i < 7U; ++i) root = 0.5 * (root + value / root);
    return root;
}

static int finite_float(float value)
{
    return value == value && value <= 3.402823466e+38F && value >= -3.402823466e+38F;
}

static int valid_vector(DlumaVec3 value)
{
    return finite_float(value.x) && finite_float(value.y) && finite_float(value.z);
}

static int valid_damage(float value)
{
    return finite_float(value) && value >= 0.0F && value <= 10000.0F;
}

static int valid_target(DlumaObjectHandle target)
{
    return target.owner_id && target.handle_id && target.generation && target.kind;
}

static int same_target(DlumaObjectHandle a, DlumaObjectHandle b)
{
    return a.owner_id == b.owner_id && a.handle_id == b.handle_id &&
           a.generation == b.generation && a.kind == b.kind;
}

static double absolute(double value) { return value < 0.0 ? -value : value; }

static int direction_between(DlumaVec3 from, DlumaVec3 to, DlumaVec3 *direction, double *distance)
{
    double x = (double)to.x - from.x, y = (double)to.y - from.y, z = (double)to.z - from.z;
    double largest = absolute(x);
    double length;
    if (absolute(y) > largest) largest = absolute(y);
    if (absolute(z) > largest) largest = absolute(z);
    if (!(largest > 0.0)) return 0;
    x /= largest; y /= largest; z /= largest;
    length = root_unit_range(x*x + y*y + z*z);
    direction->x = (float)(x / length);
    direction->y = (float)(y / length);
    direction->z = (float)(z / length);
    *distance = largest * length;
    return 1;
}

static int backend_valid(const DlumaCombatBackend *backend, int radial)
{
    return backend && backend->current && backend->inspect && backend->submit &&
        (radial ? backend->enumerate != 0 : backend->local_origin != 0);
}

static void clear_counts(DlumaCombatCounts *counts)
{
    counts->affected = 0; counts->blocked = 0;
    counts->failed = 0; counts->uncertain = 0;
}

static void tally(DlumaCombatCounts *counts, DlumaCombatOutcome outcome)
{
    switch (outcome) {
    case DLUMA_COMBAT_APPLIED: ++counts->affected; break;
    case DLUMA_COMBAT_BLOCKED: ++counts->blocked; break;
    case DLUMA_COMBAT_FAILED: ++counts->failed; break;
    default: ++counts->uncertain; break;
    }
}

DlumaStatus dluma_combat_resolve_direct(const DlumaCombatBackend *backend,
    const DlumaDealDamageRequest *request, DlumaCombatCounts *counts)
{
    DlumaVec3 direction, zero = {0,0,0}, position, origin;
    DlumaCombatCheck check;
    double length;
    if (!counts) return DLUMA_STATUS_INVALID_ARGUMENT;
    clear_counts(counts);
    if (!backend_valid(backend, 0) || !request ||
        request->struct_size < sizeof(*request) || request->struct_version != 1U ||
        !valid_target(request->target) || !valid_vector(request->direction) ||
        !valid_damage(request->health_damage) || !valid_damage(request->physics_damage) ||
        (request->health_damage == 0.0F && request->physics_damage == 0.0F) ||
        !direction_between(zero, request->direction, &direction, &length))
        return DLUMA_STATUS_INVALID_ARGUMENT;
    if (!backend->current(backend->context)) return DLUMA_STATUS_UNAVAILABLE;
    if (!backend->local_origin(backend->context, &origin) || !valid_vector(origin))
        return DLUMA_STATUS_UNAVAILABLE;
    check = backend->inspect(backend->context, origin, request->target, &position);
    if (check == DLUMA_COMBAT_CHECK_BLOCKED) { ++counts->blocked; return DLUMA_STATUS_OK; }
    if (check != DLUMA_COMBAT_CHECK_ELIGIBLE || !valid_vector(position)) {
        ++counts->failed; return DLUMA_STATUS_OK;
    }
    if (!backend->current(backend->context)) return DLUMA_STATUS_UNAVAILABLE;
    tally(counts, backend->submit(backend->context, origin, request->target, direction,
        request->health_damage, request->physics_damage,
        request->physics_damage > 0.0F ? DLUMA_COMBAT_STAGGER : DLUMA_COMBAT_NO_REACTION, request->impact_id));
    return DLUMA_STATUS_OK;
}

DlumaStatus dluma_combat_resolve_radial(const DlumaCombatBackend *backend,
    const DlumaRadialDamageRequest *request, DlumaCombatCounts *counts)
{
    DlumaObjectHandle targets[DLUMA_COMBAT_MAX_TARGETS];
    uint32_t count = 0, i, j;
    DlumaStatus status;
    if (!counts) return DLUMA_STATUS_INVALID_ARGUMENT;
    clear_counts(counts);
    if (!backend_valid(backend, 1) || !request ||
        request->struct_size < sizeof(*request) || request->struct_version != 1U ||
        !valid_vector(request->origin) || !finite_float(request->radius) ||
        request->radius <= 0.0F || request->radius > 64.0F ||
        !finite_float(request->knockdown_radius) || request->knockdown_radius < 0.0F ||
        request->knockdown_radius > request->radius ||
        !valid_damage(request->health_damage) || !valid_damage(request->physics_damage) ||
        !valid_damage(request->edge_health_damage) || !valid_damage(request->edge_physics_damage))
        return DLUMA_STATUS_INVALID_ARGUMENT;
    if (!backend->current(backend->context)) return DLUMA_STATUS_UNAVAILABLE;
    status = backend->enumerate(backend->context, request->origin, request->radius,
        targets, DLUMA_COMBAT_MAX_TARGETS, &count);
    if (status != DLUMA_STATUS_OK) return status;
    if (count > DLUMA_COMBAT_MAX_TARGETS) return DLUMA_STATUS_LIMIT_EXCEEDED;
    if (!backend->current(backend->context)) return DLUMA_STATUS_UNAVAILABLE;
    for (i = 0; i < count; ++i) {
        DlumaVec3 position, direction;
        DlumaCombatCheck check;
        DlumaCombatReaction reaction;
        DlumaCombatOutcome outcome;
        double distance, fraction;
        float health, physics;
        if (!valid_target(targets[i])) { ++counts->failed; continue; }
        for (j = 0; j < i; ++j) if (same_target(targets[i], targets[j])) break;
        if (j != i) continue;
        if (!backend->current(backend->context)) {
            /* Some hits may already be committed. Do not signal a retryable
             * whole-request failure after partial execution. */
            ++counts->uncertain;
            break;
        }
        check = backend->inspect(backend->context, request->origin, targets[i], &position);
        if (check == DLUMA_COMBAT_CHECK_BLOCKED) { ++counts->blocked; continue; }
        if (check != DLUMA_COMBAT_CHECK_ELIGIBLE || !valid_vector(position)) {
            ++counts->failed; continue;
        }
        if (!direction_between(request->origin, position, &direction, &distance)) {
            ++counts->failed; continue;
        }
        if (distance > request->radius) { ++counts->blocked; continue; }
        fraction = distance / request->radius;
        health = (float)((1.0 - fraction) * request->health_damage + fraction * request->edge_health_damage);
        physics = (float)((1.0 - fraction) * request->physics_damage + fraction * request->edge_physics_damage);
        reaction = physics <= 0.0F ? DLUMA_COMBAT_NO_REACTION :
            (distance <= request->knockdown_radius ? DLUMA_COMBAT_KNOCKDOWN : DLUMA_COMBAT_STAGGER);
        if (!backend->current(backend->context)) { ++counts->uncertain; break; }
        outcome = backend->submit(backend->context, request->origin, targets[i], direction,
            health, physics, reaction, request->impact_id);
        tally(counts, outcome);
    }
    return DLUMA_STATUS_OK;
}

