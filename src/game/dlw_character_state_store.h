#ifndef DLW_CHARACTER_STATE_STORE_H
#define DLW_CHARACTER_STATE_STORE_H
#include <stddef.h>
#include "../core/dlw_character_transition.h"

/* Internal Windows journal storage; the owning backend supplies a trusted,
 * serialized, per-scope path and stable save identity. SHA-256 detects damage,
 * not malicious tampering. No engine object or pointer is persisted. */
#define DLUMA_CHARACTER_STATE_SECTION_MAX 65536u
typedef struct DlumaCharacterStateRecord {
    DlumaCharacterJournal journal;
    unsigned char save_identity[32];
    unsigned int boundary_open, source_size, target_size, world_size;
    unsigned char source[DLUMA_CHARACTER_STATE_SECTION_MAX];
    unsigned char target[DLUMA_CHARACTER_STATE_SECTION_MAX];
    unsigned char world[DLUMA_CHARACTER_STATE_SECTION_MAX];
} DlumaCharacterStateRecord;
int dluma_character_state_store_create(const wchar_t*, const DlumaCharacterStateRecord*);
int dluma_character_state_store_update(const wchar_t*, const DlumaCharacterStateRecord*);
int dluma_character_state_store_load(const wchar_t*, const unsigned char save_identity[32], DlumaCharacterStateRecord*);
/* Under the exact save lease, the caller has verified live character state
 * and matched the ORIGINAL open world witness. The store rechecks identity,
 * id, from/to phase and open state, then preserves all evidence while closing
 * the boundary and writing the new phase in a single atomic file replacement.
 * Never invoke this as a substitute for surrounding world/actor verification. */
int dluma_character_state_store_seal(const wchar_t*, const unsigned char save_identity[32],
    uint64_t journal_id, DlumaCharacterPhase sealed_phase);
/* Publish both completed character payloads together, excluding the shared
 * world section. The owner must hold its save lease and call this only after
 * sealing source restoration. This function never touches live state.
 * An initial archive requires previous_id==0; replacement requires the
 * current archive's last journal ID. An exact retry is idempotent.
 * The caller may retire the journal only after a successful publication.
 * The archive uses a distinct on-disk identifier; it is not a game save. */
int dluma_character_state_archive_commit(const wchar_t* journal_path,
    const wchar_t* archive_path, const unsigned char save_identity[32],
    uint64_t completed_id, uint64_t previous_id);
int dluma_character_state_archive_load(const wchar_t* archive_path,
    const unsigned char save_identity[32], const DlumaCharacterRequest* scope,
    DlumaCharacterStateRecord* out);
#endif
