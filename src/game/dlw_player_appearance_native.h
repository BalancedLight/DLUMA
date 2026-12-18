#ifndef DLUMA_PLAYER_APPEARANCE_NATIVE_H
#define DLUMA_PLAYER_APPEARANCE_NATIVE_H

#include "../bindings/dlw_player_actor_binding.h"

#define DLUMA_APPEARANCE_KEY_BYTES 128U
#define DLUMA_APPEARANCE_MAX_ROWS 4096U

typedef enum DlumaAppearanceReason {
    DLUMA_APPEARANCE_OK,
    DLUMA_APPEARANCE_NOT_READY,
    DLUMA_APPEARANCE_MALFORMED_KEY,
    DLUMA_APPEARANCE_NOT_FOUND,
    DLUMA_APPEARANCE_WRONG_CHARACTER,
    DLUMA_APPEARANCE_AMBIGUOUS,
    DLUMA_APPEARANCE_LOCKED,
    DLUMA_APPEARANCE_UNAVAILABLE,
    DLUMA_APPEARANCE_UNSUPPORTED_SESSION,
    DLUMA_APPEARANCE_STALE_CATALOG,
    DLUMA_APPEARANCE_UNCERTAIN
} DlumaAppearanceReason;

typedef struct DlumaAppearanceRow {
    char name[DLUMA_APPEARANCE_KEY_BYTES];
    char head_key[DLUMA_APPEARANCE_KEY_BYTES];
    char body_key[DLUMA_APPEARANCE_KEY_BYTES];
    int32_t id;
    DlumaAppearanceReason reason;
} DlumaAppearanceRow;

typedef struct DlumaAppearanceCatalog {
    /* Borrowed only while the serialized API call is active. */
    DlumaPlayerActorFrame frame;
    const void* session;
    const void* manager;
    const void* module;
    const void* player_state;
    const void* definitions;
    char character[DLUMA_APPEARANCE_KEY_BYTES];
    uint32_t count;
    int32_t selected;
    int32_t resolved;
    int32_t accessory;
    int32_t resolved_accessory;
    DlumaAppearanceRow* rows; /* Owned copy. */
} DlumaAppearanceCatalog;

DlumaAppearanceReason dluma_player_appearance_capture(DlumaAppearanceCatalog* catalog);
int dluma_player_appearance_write_ready(void);
/* Current Player frame only. -1 means no current session sample. */
int dluma_player_session_networked(void);
int dluma_player_frame_networked(const DlumaPlayerActorFrame* frame);
DlumaAppearanceReason dluma_player_appearance_select(const DlumaAppearanceCatalog* catalog,
    uint32_t index, uint32_t* changed);

#endif
