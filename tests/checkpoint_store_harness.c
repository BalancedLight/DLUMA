#include "../src/dlw_common.h"
#include "../src/game/dlw_checkpoint_store.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d\n", __LINE__); return 1; } } while (0)

int wmain(int argc, wchar_t **argv)
{
    DlumaCheckpointRecord r, out, sentinel; DlumaCheckpointIdentity expected;
    WCHAR lock_path[DLUMA_MAX_WPATH]; HANDLE f; DWORD count; LARGE_INTEGER offset;
    unsigned char bytes[665]; DlumaSha256Context sha;
    CHECK(argc == 2 || argc == 3);
    memset(&r, 0, sizeof(r)); strcpy(r.identity.project, "example.project");
    strcpy(r.identity.map, "level_a"); strcpy(r.identity.slot, "slot_1");
    memset(r.identity.content_revision, 0x3A, 32);
    strcpy(r.checkpoint, "intro_complete"); strcpy(r.chapter, "First chapter"); r.revision = 1;
    expected = r.identity;
    if (argc == 3 && !wcscmp(argv[2], L"seed"))
        return dluma_checkpoint_create(argv[1], &r) == DLUMA_CHECKPOINT_OK ? 0 : 12;
    if (argc == 3 && !wcscmp(argv[2], L"probe"))
        return dluma_checkpoint_load(argv[1], &expected, &out) == DLUMA_CHECKPOINT_IO_ERROR ? 0 : 12;
    if (argc == 3 && !wcscmp(argv[2], L"read")) {
        DlumaCheckpointResult status = dluma_checkpoint_load(argv[1], &expected, &out);
        return status == DLUMA_CHECKPOINT_OK ? 10 : status == DLUMA_CHECKPOINT_CONFLICT ? 11 : 12;
    }
    if (argc == 3 && !wcscmp(argv[2], L"hold")) {
        CHECK(wcslen(argv[1]) + 6 < DLUMA_ARRAY_COUNT(lock_path));
        wcscpy(lock_path, argv[1]); wcscat(lock_path, L".lock");
        f = CreateFileW(lock_path, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
        CHECK(f != INVALID_HANDLE_VALUE); puts("READY"); fflush(stdout);
        CHECK(getchar() != EOF); CHECK(CloseHandle(f)); return 0;
    }
    if (argc == 3 && !wcscmp(argv[2], L"race")) {
        DlumaCheckpointResult status;
        r.revision = 2; strcpy(r.checkpoint, "raced_stage");
        status = dluma_checkpoint_update(argv[1], 1, &r);
        return status == DLUMA_CHECKPOINT_OK ? 10 : status == DLUMA_CHECKPOINT_CONFLICT ? 11 : 12;
    }
    memset(&sentinel, 0xA5, sizeof(sentinel)); out = sentinel;
    CHECK(dluma_checkpoint_load(argv[1], &expected, &out) == DLUMA_CHECKPOINT_NOT_FOUND);
    CHECK(memcmp(&out, &sentinel, sizeof(out)) == 0);
    CHECK(dluma_checkpoint_create(argv[1], &r) == DLUMA_CHECKPOINT_OK);
    CHECK(dluma_checkpoint_create(argv[1], &r) == DLUMA_CHECKPOINT_CONFLICT);
    CHECK(dluma_checkpoint_load(argv[1], &expected, &out) == DLUMA_CHECKPOINT_OK);
    CHECK(out.revision == 1 && !strcmp(out.checkpoint, "intro_complete"));
    expected.map[0] = 'X'; out = sentinel;
    CHECK(dluma_checkpoint_load(argv[1], &expected, &out) == DLUMA_CHECKPOINT_IDENTITY_MISMATCH);
    CHECK(!memcmp(&out, &sentinel, sizeof(out))); expected = r.identity;
    expected.slot[0] = 'X'; out = sentinel;
    CHECK(dluma_checkpoint_load(argv[1], &expected, &out) == DLUMA_CHECKPOINT_IDENTITY_MISMATCH);
    CHECK(!memcmp(&out, &sentinel, sizeof(out))); expected = r.identity;
    expected.content_revision[0] ^= 1; out = sentinel;
    CHECK(dluma_checkpoint_load(argv[1], &expected, &out) == DLUMA_CHECKPOINT_INCOMPATIBLE);
    CHECK(!memcmp(&out, &sentinel, sizeof(out))); expected = r.identity;
    r.revision = 2; strcpy(r.checkpoint, "chapter_2_start");
    CHECK(dluma_checkpoint_update(argv[1], 1, &r) == DLUMA_CHECKPOINT_OK);
    CHECK(dluma_checkpoint_update(argv[1], 1, &r) == DLUMA_CHECKPOINT_CONFLICT);
    CHECK(dluma_checkpoint_load(argv[1], &expected, &out) == DLUMA_CHECKPOINT_OK);
    CHECK(out.revision == 2 && !strcmp(out.checkpoint, "chapter_2_start"));
    r.revision = 3; r.identity.project[0] = 'X';
    CHECK(dluma_checkpoint_update(argv[1], 2, &r) == DLUMA_CHECKPOINT_IDENTITY_MISMATCH);
    r.identity = expected;
    r.checkpoint[0] = '\x01';
    CHECK(dluma_checkpoint_update(argv[1], 2, &r) == DLUMA_CHECKPOINT_INVALID);
    strcpy(r.checkpoint, "chapter_2_start");
    CHECK(wcslen(argv[1]) + 6 < DLUMA_ARRAY_COUNT(lock_path));
    wcscpy(lock_path, argv[1]); wcscat(lock_path, L".lock");
    f = CreateFileW(lock_path, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    CHECK(f != INVALID_HANDLE_VALUE);
    CHECK(dluma_checkpoint_update(argv[1], 2, &r) == DLUMA_CHECKPOINT_CONFLICT);
    CHECK(CloseHandle(f));
    f = CreateFileW(argv[1], GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    CHECK(f != INVALID_HANDLE_VALUE);
    CHECK(ReadFile(f, bytes, sizeof(bytes), &count, 0) && count == sizeof(bytes));
    CHECK(!memcmp(bytes, "DLCPBOOK", 8) && bytes[8] == 1 && bytes[12] == 2);
    bytes[20] ^= 1; offset.QuadPart = 0; CHECK(SetFilePointerEx(f, offset, 0, FILE_BEGIN));
    CHECK(WriteFile(f, bytes, sizeof(bytes), &count, 0) && count == sizeof(bytes)); CHECK(CloseHandle(f));
    out = sentinel; CHECK(dluma_checkpoint_load(argv[1], &expected, &out) == DLUMA_CHECKPOINT_CORRUPT);
    CHECK(!memcmp(&out, &sentinel, sizeof(out)));
    CHECK(dluma_checkpoint_update(argv[1], 2, &r) == DLUMA_CHECKPOINT_CORRUPT);
    bytes[20] ^= 1; bytes[8] = 2;
    dluma_sha256_init(&sha); dluma_sha256_update(&sha, bytes, 633); dluma_sha256_final(&sha, bytes + 633);
    f = CreateFileW(argv[1], GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    CHECK(f != INVALID_HANDLE_VALUE && WriteFile(f, bytes, sizeof(bytes), &count, 0) && count == sizeof(bytes));
    CHECK(CloseHandle(f));
    CHECK(dluma_checkpoint_load(argv[1], &expected, &out) == DLUMA_CHECKPOINT_INCOMPATIBLE);
    CHECK(dluma_checkpoint_update(argv[1], 2, &r) == DLUMA_CHECKPOINT_INCOMPATIBLE);
    puts("PASS: checkpoint store"); return 0;
}
