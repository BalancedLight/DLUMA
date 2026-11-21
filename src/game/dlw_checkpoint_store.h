#ifndef DLW_CHECKPOINT_STORE_H
#define DLW_CHECKPOINT_STORE_H

#include <stdint.h>
#include <stddef.h>

#define DLUMA_CHECKPOINT_NAME_CAPACITY 129U
#define DLUMA_CHECKPOINT_SLOT_CAPACITY 65U

typedef struct DlumaCheckpointIdentity {
    char project[DLUMA_CHECKPOINT_NAME_CAPACITY];
    char map[DLUMA_CHECKPOINT_NAME_CAPACITY];
    char slot[DLUMA_CHECKPOINT_SLOT_CAPACITY];
    unsigned char content_revision[32];
} DlumaCheckpointIdentity;

typedef struct DlumaCheckpointRecord {
    DlumaCheckpointIdentity identity;
    char checkpoint[DLUMA_CHECKPOINT_NAME_CAPACITY];
    char chapter[DLUMA_CHECKPOINT_NAME_CAPACITY];
    uint64_t revision;
} DlumaCheckpointRecord;

typedef enum DlumaCheckpointResult {
    DLUMA_CHECKPOINT_OK = 0,
    DLUMA_CHECKPOINT_INVALID,
    DLUMA_CHECKPOINT_NOT_FOUND,
    DLUMA_CHECKPOINT_IO_ERROR,
    DLUMA_CHECKPOINT_CORRUPT,
    DLUMA_CHECKPOINT_INCOMPATIBLE,
    DLUMA_CHECKPOINT_IDENTITY_MISMATCH,
    DLUMA_CHECKPOINT_CONFLICT
} DlumaCheckpointResult;

/* Caller supplies a trusted loader-private path. A sibling lock file
 * serializes cooperating Player processes. This store never resolves project
 * paths, opens Steam files, or touches engine state. Hashes detect damage,
 * not malicious tampering. Failed reads leave *out unchanged. */
DlumaCheckpointResult dluma_checkpoint_load(const wchar_t *path,
    const DlumaCheckpointIdentity *expected, DlumaCheckpointRecord *out);
DlumaCheckpointResult dluma_checkpoint_create(const wchar_t *path,
    const DlumaCheckpointRecord *record);
DlumaCheckpointResult dluma_checkpoint_update(const wchar_t *path,
    uint64_t previous_revision, const DlumaCheckpointRecord *record);

#endif
