#ifndef DLUMA_ASSET_MOD_NATIVE_H
#define DLUMA_ASSET_MOD_NATIVE_H
#ifdef __cplusplus
extern "C" {
#endif
int dluma_asset_mod_native_start(void);
typedef enum DlumaAssetStopResult {
    DLUMA_ASSET_STOP_DRAINED,
    DLUMA_ASSET_STOP_TIMED_OUT,
    DLUMA_ASSET_STOP_RESTORE_FAILED
} DlumaAssetStopResult;
DlumaAssetStopResult dluma_asset_mod_native_stop(void);
/* Only poll after stop timed out with all owned routes restored. */
int dluma_asset_mod_native_drained(void);
int dluma_asset_mod_native_ready(void);
/* The shared XUI observer already owns the public and native open hooks. */
int dluma_custom_map_xui_observation_active(void);
#ifdef __cplusplus
}
#endif
#endif
