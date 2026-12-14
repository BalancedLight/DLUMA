#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../src/game/dlw_character_state_store.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d\n", __LINE__); return 1; } } while (0)

typedef struct RecoveryFixture {
    const wchar_t *journal, *archive;
    unsigned char identity[32];
    int inventory, equipped, xp, world;
    int enters, leaves, finishes, live_calls;
} RecoveryFixture;
static int recovery_enter(void *u, const DlumaCharacterRequest *r, uint64_t id)
{ RecoveryFixture *f = u; (void)r; (void)id; ++f->enters; return 1; }
static void recovery_leave(void *u) { ++((RecoveryFixture *)u)->leaves; }
static int unexpected_prepare(void *u, const DlumaCharacterRequest *r, uint64_t *id)
{ (void)r; (void)id; ++((RecoveryFixture *)u)->live_calls; return 0; }
static int unexpected_phase(void *u, uint64_t id, DlumaCharacterPhase p)
{ (void)id; (void)p; ++((RecoveryFixture *)u)->live_calls; return 0; }
static int unexpected_action(void *u, uint64_t id)
{ (void)id; ++((RecoveryFixture *)u)->live_calls; return 0; }
static int unexpected_verify(void *u, uint64_t id, int target)
{ (void)target; return unexpected_action(u, id); }
static int unexpected_boundary(void *u, uint64_t id, int begin)
{ (void)begin; return unexpected_action(u, id); }
static DlumaCharacterTargetReadiness unexpected_readiness(void *u, const DlumaCharacterRequest *r)
{ (void)r; ++((RecoveryFixture *)u)->live_calls; return DLUMA_CHARACTER_TARGET_CONFIGURATION_REQUIRED; }
static int recovery_finish(void *u, uint64_t id)
{
    RecoveryFixture *f = u; ++f->finishes;
    return dluma_character_state_archive_commit(f->journal, f->archive, f->identity, id, 0) &&
        DeleteFileW(f->journal);
}
static int recovery_load(void *u, uint64_t id, DlumaCharacterJournal *journal)
{
    RecoveryFixture *f = u; DlumaCharacterStateRecord record;
    if (!dluma_character_state_store_load(f->journal, f->identity, &record) || record.journal.id != id) return 0;
    *journal = record.journal; return 1;
}
static int sealed_recovery(const wchar_t *journal, const wchar_t *archive,
    const unsigned char identity[32], const DlumaCharacterRequest *request)
{
    RecoveryFixture f = {0}; DlumaCharacterTransition first = {0}, second = {0};
    DlumaCharacterStateRecord loaded; HANDLE guard;
    DlumaCharacterBackend b = {4, DLUMA_CHARACTER_REQUIRED_COMPONENTS, &f,
        recovery_enter, recovery_leave, unexpected_prepare, unexpected_phase,
        unexpected_action, unexpected_verify, unexpected_action, unexpected_action,
        recovery_finish, recovery_load, unexpected_boundary, unexpected_readiness, unexpected_phase};
    f.journal = journal; f.archive = archive; memcpy(f.identity, identity, 32);
    f.inventory = 101; f.equipped = 202; f.xp = 303; f.world = 404;
    guard = CreateFileW(journal, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(guard != INVALID_HANDLE_VALUE);
    CHECK(dluma_character_transition_recover(&first, &b, 7) == DLUMA_CHARACTER_STORAGE_FAILED);
    CHECK(dluma_character_state_store_load(journal, identity, &loaded));
    CHECK(loaded.journal.phase == DLUMA_CHARACTER_RESTORED);
    CHECK(dluma_character_state_archive_load(archive, identity, request, &loaded));
    CHECK(!memcmp(loaded.source, "src", 3) && !memcmp(loaded.target, "new", 3));
    CHECK(CloseHandle(guard));
    CHECK(dluma_character_transition_recover(&second, &b, 7) == DLUMA_CHARACTER_OK);
    CHECK(GetFileAttributesW(journal) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND);
    CHECK(dluma_character_state_archive_load(archive, identity, request, &loaded));
    CHECK(loaded.journal.id == 7 && !memcmp(loaded.source, "src", 3) && !memcmp(loaded.target, "new", 3));
    CHECK(f.enters == 2 && f.leaves == 2 && f.finishes == 2 && f.live_calls == 0);
    CHECK(f.inventory == 101 && f.equipped == 202 && f.xp == 303 && f.world == 404);
    return 0;
}
int wmain(int argc, wchar_t **argv)
{
    DlumaCharacterStateRecord record, loaded;
    HANDLE f; DWORD written; unsigned char byte = 0; wchar_t temp[MAX_PATH], archive[MAX_PATH];
    DlumaCharacterRequest foreign;
    CHECK(argc == 2);
    memset(&record, 0, sizeof(record));
    record.journal.version = 2; record.journal.id = 7;
    record.journal.request.scope_id = 9; record.journal.request.source_profile = 10;
    record.journal.request.target_profile = 11; record.journal.phase = DLUMA_CHARACTER_PREPARED;
    memset(record.save_identity, 0x42, sizeof(record.save_identity));
    record.source_size = 3; memcpy(record.source, "src", 3);
    record.target_size = 3; memcpy(record.target, "old", 3);
    record.world_size = 5; memcpy(record.world, "world", 5);
    CHECK(swprintf_s(archive, MAX_PATH, L"%ls.characters", argv[1]) > 0);
    CHECK(dluma_character_state_store_create(argv[1], &record));
    CHECK(!dluma_character_state_archive_commit(argv[1], archive, record.save_identity, 7, 0));
    CHECK(!dluma_character_state_store_create(argv[1], &record));
    CHECK(swprintf_s(temp, MAX_PATH, L"%ls.tmp", argv[1]) > 0);
    f = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    CHECK(f != INVALID_HANDLE_VALUE); CloseHandle(f);
    record.boundary_open = 1;
    CHECK(!dluma_character_state_store_update(argv[1], &record));
    CHECK(dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    CHECK(loaded.journal.phase == DLUMA_CHARACTER_PREPARED);
    /* Test controls this deliberately empty file; real pending staging data
     * must be reconciled, not discarded by the store automatically. */
    CHECK(DeleteFileW(temp));
    f = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(f != INVALID_HANDLE_VALUE);
    CHECK(!dluma_character_state_store_update(argv[1], &record));
    CloseHandle(f);
    CHECK(dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    CHECK(loaded.journal.phase == DLUMA_CHARACTER_PREPARED);
    CHECK(dluma_character_state_store_update(argv[1], &record));
    record.journal.phase = DLUMA_CHARACTER_APPLYING;
    record.target[0] = 'X'; CHECK(!dluma_character_state_store_update(argv[1], &record));
    record.target[0] = 'o';
    CHECK(dluma_character_state_store_update(argv[1], &record));
    record.journal.phase = DLUMA_CHARACTER_ACTIVE; record.boundary_open = 0;
    CHECK(!dluma_character_state_store_update(argv[1], &record));
    CHECK(!dluma_character_state_store_seal(argv[1], record.save_identity, 99, DLUMA_CHARACTER_ACTIVE));
    CHECK(dluma_character_state_store_seal(argv[1], record.save_identity, record.journal.id, DLUMA_CHARACTER_ACTIVE));
    CHECK(dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    CHECK(loaded.journal.phase == DLUMA_CHARACTER_ACTIVE && !loaded.boundary_open);
    record.boundary_open = 1;
    CHECK(dluma_character_state_store_update(argv[1], &record));
    record.journal.phase = DLUMA_CHARACTER_RETURNING;
    memcpy(record.target, "new", 3); record.boundary_open = 1;
    CHECK(dluma_character_state_store_update(argv[1], &record));
    memset(&loaded, 0, sizeof(loaded));
    CHECK(dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    CHECK(loaded.journal.phase == DLUMA_CHARACTER_RETURNING && loaded.boundary_open);
    CHECK(!memcmp(loaded.target, "new", 3) && !memcmp(loaded.source, "src", 3));
    record.world[0] = 'X'; CHECK(!dluma_character_state_store_update(argv[1], &record));
    record.world[0] = 'w';
    record.source[0] = 'X';
    CHECK(!dluma_character_state_store_update(argv[1], &record));
    record.source[0] = 's'; record.save_identity[0] ^= 1;
    CHECK(!dluma_character_state_store_update(argv[1], &record));
    CHECK(!dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    record.save_identity[0] ^= 1;
    CHECK(dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    record.journal.phase = DLUMA_CHARACTER_RESTORING;
    CHECK(dluma_character_state_store_update(argv[1], &record));
    CHECK(!dluma_character_state_archive_commit(argv[1], archive, record.save_identity, 7, 0));
    record.boundary_open = 0;
    CHECK(!dluma_character_state_store_update(argv[1], &record));
    record.journal.phase = DLUMA_CHARACTER_RESTORED;
    CHECK(!dluma_character_state_store_update(argv[1], &record));
    f = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    CHECK(f != INVALID_HANDLE_VALUE); CloseHandle(f);
    CHECK(!dluma_character_state_store_seal(argv[1], record.save_identity, 7, DLUMA_CHARACTER_RESTORED));
    CHECK(dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    CHECK(loaded.journal.phase == DLUMA_CHARACTER_RESTORING && loaded.boundary_open &&
          !memcmp(loaded.world, "world", 5) && !memcmp(loaded.target, "new", 3));
    CHECK(!dluma_character_state_archive_commit(argv[1], archive, record.save_identity, 7, 0));
    CHECK(DeleteFileW(temp)); /* Created only by this test. */
    CHECK(dluma_character_state_store_seal(argv[1], record.save_identity, 7, DLUMA_CHARACTER_RESTORED));
    CHECK(!dluma_character_state_store_seal(argv[1], record.save_identity, 7, DLUMA_CHARACTER_RESTORED));
    CHECK(!dluma_character_state_store_update(argv[1], &record)); /* Sealed evidence immutable. */
    CHECK(dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    CHECK(loaded.journal.phase == DLUMA_CHARACTER_RESTORED && !loaded.boundary_open &&
          !memcmp(loaded.world, "world", 5) && !memcmp(loaded.target, "new", 3));
    CHECK(sealed_recovery(argv[1], archive, record.save_identity, &record.journal.request) == 0);
    record.journal.phase = DLUMA_CHARACTER_PREPARED; record.boundary_open = 0;
    CHECK(dluma_character_state_store_create(argv[1], &record));
    record.boundary_open = 1; CHECK(dluma_character_state_store_update(argv[1], &record));
    record.journal.phase = DLUMA_CHARACTER_RESTORING; CHECK(dluma_character_state_store_update(argv[1], &record));
    CHECK(dluma_character_state_store_seal(argv[1], record.save_identity, 7, DLUMA_CHARACTER_RESTORED));
    record.journal.phase = DLUMA_CHARACTER_RESTORED; record.boundary_open = 0;
    CHECK(!dluma_character_state_archive_commit(argv[1], archive, record.save_identity, 8, 0));
    CHECK(dluma_character_state_archive_commit(argv[1], archive, record.save_identity, 7, 0));
    CHECK(dluma_character_state_archive_commit(argv[1], archive, record.save_identity, 7, 0));
    CHECK(!dluma_character_state_store_load(archive, record.save_identity, &loaded));
    CHECK(dluma_character_state_archive_load(archive, record.save_identity, &record.journal.request, &loaded));
    CHECK(!loaded.world_size && !loaded.boundary_open && !loaded.world[0] &&
          !memcmp(loaded.target, "new", 3) && !memcmp(loaded.source, "src", 3));
    foreign=record.journal.request; foreign.target_profile++;
    CHECK(!dluma_character_state_archive_load(archive, record.save_identity, &foreign, &loaded));
    CHECK(!dluma_character_state_archive_commit(argv[1], argv[1], record.save_identity, 7, 0));
    /* Only the synthetic harness retires its file; production owns the lease. */
    CHECK(DeleteFileW(argv[1]));
    record.journal.id = 8; record.journal.phase = DLUMA_CHARACTER_PREPARED;
    memcpy(record.source, "S+1", 3);
    CHECK(dluma_character_state_store_create(argv[1], &record));
    record.boundary_open = 1;
    CHECK(dluma_character_state_store_update(argv[1], &record));
    record.journal.phase = DLUMA_CHARACTER_APPLYING;
    CHECK(dluma_character_state_store_update(argv[1], &record));
    record.journal.phase = DLUMA_CHARACTER_ACTIVE; record.boundary_open = 0;
    CHECK(!dluma_character_state_store_update(argv[1], &record));
    CHECK(!dluma_character_state_store_seal(argv[1], record.save_identity, 99, DLUMA_CHARACTER_ACTIVE));
    CHECK(dluma_character_state_store_seal(argv[1], record.save_identity, record.journal.id, DLUMA_CHARACTER_ACTIVE));
    CHECK(dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    CHECK(loaded.journal.phase == DLUMA_CHARACTER_ACTIVE && !loaded.boundary_open);
    record.boundary_open = 1;
    CHECK(dluma_character_state_store_update(argv[1], &record));
    record.journal.phase = DLUMA_CHARACTER_RETURNING; record.boundary_open = 1;
    memcpy(record.target, "T+2", 3);
    CHECK(dluma_character_state_store_update(argv[1], &record));
    record.journal.phase = DLUMA_CHARACTER_RESTORING;
    CHECK(dluma_character_state_store_update(argv[1], &record));
    CHECK(dluma_character_state_store_seal(argv[1], record.save_identity, 8, DLUMA_CHARACTER_RESTORED));
    CHECK(!dluma_character_state_archive_commit(argv[1], archive, record.save_identity, 8, 0));
    CHECK(dluma_character_state_archive_commit(argv[1], archive, record.save_identity, 8, 7));
    CHECK(dluma_character_state_archive_load(archive, record.save_identity, &record.journal.request, &loaded));
    CHECK(!loaded.world_size && !memcmp(loaded.target, "T+2", 3) && !memcmp(loaded.source, "S+1", 3));
    f = CreateFileW(argv[1], GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(f != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(f, &byte, 1, &written, NULL) && written == 1); CloseHandle(f);
    CHECK(!dluma_character_state_store_load(argv[1], record.save_identity, &loaded));
    puts("PASS: durable character store"); return 0;
}
