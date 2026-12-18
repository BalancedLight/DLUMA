#ifndef DLUMA_LUA_PROJECT_EXIT_H
#define DLUMA_LUA_PROJECT_EXIT_H
#include "dlw_project_exit_authority.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

struct DlumaModOwner;
struct DlumaProjectileImpact;
/* The impact and its string views are borrowed only for this synchronous call. */
int dluma_lua_runtime_projectile_impact(struct DlumaModOwner *owner,
    uint64_t callback_id, uint64_t token, const struct DlumaProjectileImpact *impact);

typedef struct DlumaLuaProjectExitDrain {
    unsigned int expected_generation;
    unsigned int observed_generation;
    unsigned int owner_thread_confirmed;
    unsigned int accepted;
    unsigned int complete;
    unsigned int local_slots;
    unsigned int remaining_slots;
    unsigned int active_callbacks;
    char blocker[96];
} DlumaLuaProjectExitDrain;

/* Only project/map Lua callback ownership is certified. Managed/native host
 * drains and retained media/provider references require separate proofs.
 * Never runs user unload handlers at a provider-retirement boundary. */
unsigned int dluma_lua_runtime_current_map_generation(void);
/* Copies only the active project's root on its authoritative frame. */
int dluma_lua_runtime_copy_project_root(unsigned int map_generation,WCHAR* out,unsigned int capacity);
int dluma_lua_runtime_revoke_local_scopes_for_exit(
    unsigned int expected_generation, DlumaLuaProjectExitDrain *out);
int dluma_lua_runtime_revoke_local_scopes_for_exit_ex(
    unsigned int expected_generation, const DlumaProjectExitDrainAuthority *authority,
    DlumaLuaProjectExitDrain *out);

#ifdef __cplusplus
}
#endif
#endif
