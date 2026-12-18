#ifndef DLUMA_ASSET_MOD_RUNTIME_H
#define DLUMA_ASSET_MOD_RUNTIME_H

#include <stdint.h>
#include "dlw_asset_mods.h"
#include "dlw_process_lifetime_sources.h"

/* The exact filesystem adapter owns native entry-point validation. All calls
 * occur at the serialized transition boundary, after outgoing consumers drain. */
typedef struct DlumaAssetModNativeAdapter {
    int (*mount_directory)(const char *path, unsigned int flags,
                           void **source_out);
    int (*bind_inventory)(void);
    int (*refresh_namespace)(const char *path);
} DlumaAssetModNativeAdapter;

#ifdef __cplusplus
extern "C" {
#endif

void dluma_asset_mod_runtime_set_adapter(
    const DlumaAssetModNativeAdapter *adapter);
/* Install one immutable set for this Player process, then select its map at
 * the pre-mount boundary. Passing NULL or an empty name clears selection. */
int dluma_asset_mod_runtime_set_map_scripts(const char *spawn,
    const char *events, const char *night_horde, const char *invoke);
void dluma_asset_mod_runtime_select_map(const char *name);
/* Call with the captured selected-project root before its assets are read. */
void dluma_asset_mod_runtime_select_project(const WCHAR *root);
typedef struct DlumaAssetRouteDiagnostics {
    uint32_t selected_absolute_matches;
    uint32_t replacements_opened;
    uint32_t replacements_failed;
    uint32_t bypasses;
} DlumaAssetRouteDiagnostics;
void dluma_asset_mod_runtime_route_diagnostics(DlumaAssetRouteDiagnostics *out);
void dluma_asset_mod_runtime_note_open(int route, int succeeded);
int dluma_asset_mod_runtime_script_alias(const char *alias);
typedef struct DlumaAssetRouteSample {
    char path[512];
    int32_t route;
    uint32_t kind; /* 1 public open, 2 native open, 3 full path */
    uint32_t mode;
    uint32_t flags;
} DlumaAssetRouteSample;
void dluma_asset_mod_runtime_note_path(const char *path, int route,
    uint32_t kind, uint32_t mode, uint32_t flags);
int dluma_asset_mod_runtime_take_sample(DlumaAssetRouteSample *out);
/* Successful spawn, event, horde, and invoke resolutions, in that order. */
void dluma_asset_mod_runtime_script_hits(uint32_t out[4]);
void dluma_asset_mod_runtime_hidden_hits(uint32_t out[2]);
int dluma_asset_mod_runtime_prepare(void);
int dluma_asset_mod_runtime_apply(int consumers_released);
int dluma_asset_mod_runtime_validate_source(
    const DlumaProcessLifetimeSourceRecord *record);
int dluma_asset_mod_runtime_source_owned(void *source);
int dluma_asset_mod_runtime_pending(void);
int dluma_asset_mod_runtime_has_overrides(void);
/* Returns 1 for a replacement, -1 for an intentionally unavailable file,
 * and 0 when the ordinary provider must handle the request. */
int dluma_asset_mod_runtime_resolve_open(const char *path,
    char *alias_out, unsigned int alias_capacity,
    char *physical_out, unsigned int physical_capacity, void **source_out);
int dluma_asset_mod_runtime_resolve_native(const char *path, const char *source_root,
    char *physical_out, unsigned int physical_capacity, void **source_out);
void *dluma_asset_mod_runtime_source_for_path(const char *physical_path);

#ifdef __cplusplus
}
#endif
#endif
