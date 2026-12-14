#include "dlw_character_state_store.h"
#include "../dlw_common.h"
#include <string.h>

/* The zero-filled fixed-width disk image is versioned independently from the
 * coordinator journal. Padding is canonicalized and authenticated on read. */
typedef struct StateDisk {
    unsigned char magic[8];
    uint32_t version, phase, boundary_open, source_size, target_size, world_size;
    uint64_t id, scope, source_profile, target_profile;
    unsigned char save_identity[32];
    unsigned char source[DLUMA_CHARACTER_STATE_SECTION_MAX];
    unsigned char target[DLUMA_CHARACTER_STATE_SECTION_MAX];
    unsigned char world[DLUMA_CHARACTER_STATE_SECTION_MAX];
    unsigned char digest[32];
} StateDisk;

static int valid(const DlumaCharacterStateRecord *r, int archive)
{
    unsigned i; int nonzero = 0;
    if (!r || r->journal.version != 2 || !r->journal.id ||
        !r->journal.request.scope_id || !r->journal.request.source_profile ||
        !r->journal.request.target_profile ||
        r->journal.request.source_profile == r->journal.request.target_profile ||
        r->journal.phase < DLUMA_CHARACTER_PREPARED || r->journal.phase > DLUMA_CHARACTER_RESTORED ||
        r->boundary_open > 1 || !r->source_size || !r->target_size ||
        (archive ? (r->boundary_open || r->world_size || r->journal.phase != DLUMA_CHARACTER_RESTORED)
                 : (!r->world_size || (r->journal.phase == DLUMA_CHARACTER_RESTORED && r->boundary_open) ||
                    (r->journal.phase >= DLUMA_CHARACTER_APPLYING && r->journal.phase <= DLUMA_CHARACTER_RESTORING &&
                     r->journal.phase != DLUMA_CHARACTER_ACTIVE && !r->boundary_open))) ||
        r->source_size > DLUMA_CHARACTER_STATE_SECTION_MAX ||
        r->target_size > DLUMA_CHARACTER_STATE_SECTION_MAX || r->world_size > DLUMA_CHARACTER_STATE_SECTION_MAX) return 0;
    for (i = 0; i < 32; ++i) nonzero |= r->save_identity[i];
    return nonzero != 0;
}
static void pack(const DlumaCharacterStateRecord *r, StateDisk *d, int archive)
{
    DlumaSha256Context hash;
    memset(d, 0, sizeof(*d)); memcpy(d->magic, archive ? "DLCSP02" : "DLCST02", 7);
    d->version = 2; d->phase = (uint32_t)r->journal.phase; d->boundary_open = r->boundary_open;
    d->source_size = r->source_size; d->target_size = r->target_size; d->world_size = r->world_size;
    d->id = r->journal.id; d->scope = r->journal.request.scope_id;
    d->source_profile = r->journal.request.source_profile; d->target_profile = r->journal.request.target_profile;
    memcpy(d->save_identity, r->save_identity, 32); memcpy(d->source, r->source, r->source_size);
    memcpy(d->target, r->target, r->target_size); memcpy(d->world, r->world, r->world_size);
    dluma_sha256_init(&hash); dluma_sha256_update(&hash, d, offsetof(StateDisk, digest));
    dluma_sha256_final(&hash, d->digest);
}
static int unpack(const StateDisk *d, const unsigned char identity[32], DlumaCharacterStateRecord *r, int archive)
{
    DlumaSha256Context hash; unsigned char digest[32];
    dluma_sha256_init(&hash); dluma_sha256_update(&hash, d, offsetof(StateDisk, digest)); dluma_sha256_final(&hash, digest);
    if (memcmp(d->magic, archive ? "DLCSP02\0" : "DLCST02\0", 8) || d->version != 2 || memcmp(digest, d->digest, 32) || memcmp(identity, d->save_identity, 32) ||
        d->source_size > DLUMA_CHARACTER_STATE_SECTION_MAX || d->target_size > DLUMA_CHARACTER_STATE_SECTION_MAX || d->world_size > DLUMA_CHARACTER_STATE_SECTION_MAX) return 0;
    memset(r, 0, sizeof(*r)); r->journal.version = 2; r->journal.id = d->id;
    r->journal.phase = (DlumaCharacterPhase)d->phase; r->journal.request.scope_id = d->scope;
    r->journal.request.source_profile = d->source_profile; r->journal.request.target_profile = d->target_profile;
    r->boundary_open = d->boundary_open; r->source_size = d->source_size; r->target_size = d->target_size; r->world_size = d->world_size;
    memcpy(r->save_identity, d->save_identity, 32); memcpy(r->source, d->source, r->source_size);
    memcpy(r->target, d->target, r->target_size); memcpy(r->world, d->world, r->world_size);
    return valid(r, archive);
}
static int load(const WCHAR *path, const unsigned char identity[32], DlumaCharacterStateRecord *out, int archive)
{
    HANDLE f; DWORD read = 0; LARGE_INTEGER size; int ok = 0;
    StateDisk *d; DlumaCharacterStateRecord *tmp;
    if (!path || !identity || !out) return 0;
    d = (StateDisk*)HeapAlloc(GetProcessHeap(), 0, sizeof(*d));
    tmp = (DlumaCharacterStateRecord*)HeapAlloc(GetProcessHeap(), 0, sizeof(*tmp));
    if (!d || !tmp) goto done;
    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) goto done;
    if (GetFileSizeEx(f, &size) && size.QuadPart == sizeof(*d) && ReadFile(f, d, sizeof(*d), &read, NULL) && read == sizeof(*d))
        ok = unpack(d, identity, tmp, archive);
    CloseHandle(f); if (ok) memcpy(out, tmp, sizeof(*out));
done:
    if (d) HeapFree(GetProcessHeap(), 0, d); if (tmp) HeapFree(GetProcessHeap(), 0, tmp); return ok;
}
int dluma_character_state_store_load(const WCHAR *path, const unsigned char identity[32], DlumaCharacterStateRecord *out)
{
    return load(path, identity, out, 0);
}
static int publish(const WCHAR *path, const DlumaCharacterStateRecord *r, int replace, int archive)
{
    WCHAR temp[32768]; size_t n; HANDLE f; DWORD written; int ok = 0; StateDisk *d;
    if (!path || !valid(r, archive)) return 0; n = wcslen(path); if (!n || n + 5 >= 32768) return 0;
    memcpy(temp, path, n * sizeof(WCHAR)); memcpy(temp + n, L".tmp", 5 * sizeof(WCHAR));
    d = (StateDisk*)HeapAlloc(GetProcessHeap(), 0, sizeof(*d)); if (!d) return 0; pack(r, d, archive);
    f = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        ok = WriteFile(f, d, sizeof(*d), &written, NULL) && written == sizeof(*d) && FlushFileBuffers(f);
        if (!CloseHandle(f)) ok = 0;
        if (ok) ok = MoveFileExW(temp, path, MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)) != 0;
        if (!ok) DeleteFileW(temp);
    }
    HeapFree(GetProcessHeap(), 0, d); return ok;
}
int dluma_character_state_store_create(const WCHAR *path, const DlumaCharacterStateRecord *r)
{
    return r && r->journal.phase == DLUMA_CHARACTER_PREPARED && !r->boundary_open && publish(path, r, 0, 0);
}
int dluma_character_state_store_update(const WCHAR *path, const DlumaCharacterStateRecord *r)
{
    DlumaCharacterStateRecord *old; int ok = 0; int phase_ok;
    if (!valid(r, 0)) return 0;
    old = (DlumaCharacterStateRecord*)HeapAlloc(GetProcessHeap(), 0, sizeof(*old)); if (!old) return 0;
    if (!dluma_character_state_store_load(path, r->save_identity, old)) goto done;
    /* Only seal() may publish either completed mutation with a closed
     * world fence. Same-phase ACTIVE close unwinds a refused capture. */
    if (old->journal.phase == DLUMA_CHARACTER_RESTORED) goto done;
    phase_ok = r->journal.phase == old->journal.phase ||
        (old->boundary_open && (
            (old->journal.phase == DLUMA_CHARACTER_PREPARED && r->journal.phase == DLUMA_CHARACTER_APPLYING) ||
            (old->journal.phase == DLUMA_CHARACTER_ACTIVE && r->journal.phase == DLUMA_CHARACTER_RETURNING) ||
            (old->journal.phase <= DLUMA_CHARACTER_RETURNING &&
             old->journal.phase != DLUMA_CHARACTER_ACTIVE && r->journal.phase == DLUMA_CHARACTER_RESTORING)));
    if (old->boundary_open && !r->boundary_open &&
        (old->journal.phase != DLUMA_CHARACTER_ACTIVE || r->journal.phase != DLUMA_CHARACTER_ACTIVE)) goto done;
    if (!phase_ok || old->journal.id != r->journal.id || memcmp(&old->journal.request, &r->journal.request, sizeof(r->journal.request)) ||
        old->source_size != r->source_size || memcmp(old->source, r->source, r->source_size) ||
        ((old->journal.phase != DLUMA_CHARACTER_ACTIVE || r->journal.phase != DLUMA_CHARACTER_RETURNING) &&
         (old->target_size != r->target_size || memcmp(old->target, r->target, r->target_size))) ||
        (old->boundary_open && (old->world_size != r->world_size || memcmp(old->world, r->world, r->world_size)))) goto done;
    ok = publish(path, r, 1, 0);
done:
    HeapFree(GetProcessHeap(), 0, old); return ok;
}

int dluma_character_state_store_seal(const WCHAR *path, const unsigned char identity[32],
    uint64_t id, DlumaCharacterPhase next)
{
    DlumaCharacterStateRecord *r;
    DlumaCharacterPhase previous;
    int ok = 0;
    if (next == DLUMA_CHARACTER_ACTIVE) previous = DLUMA_CHARACTER_APPLYING;
    else if (next == DLUMA_CHARACTER_RESTORED) previous = DLUMA_CHARACTER_RESTORING;
    else return 0;
    if (!path || !identity || !id) return 0;
    r = (DlumaCharacterStateRecord*)HeapAlloc(GetProcessHeap(), 0, sizeof(*r));
    if (!r) return 0;
    if (load(path, identity, r, 0) && r->journal.id == id &&
        r->journal.phase == previous && r->boundary_open) {
        r->journal.phase = next;
        r->boundary_open = 0;
        ok = publish(path, r, 1, 0);
    }
    HeapFree(GetProcessHeap(), 0, r);
    return ok;
}

static int same_scope(const DlumaCharacterRequest *a, const DlumaCharacterRequest *b)
{
    return a->scope_id == b->scope_id && a->source_profile == b->source_profile &&
        a->target_profile == b->target_profile;
}

int dluma_character_state_archive_load(const WCHAR *path,
    const unsigned char identity[32], const DlumaCharacterRequest *scope,
    DlumaCharacterStateRecord *out)
{
    DlumaCharacterStateRecord *r; int ok;
    if (!path || !identity || !scope || !out) return 0;
    r = (DlumaCharacterStateRecord*)HeapAlloc(GetProcessHeap(), 0, sizeof(*r));
    if (!r) return 0;
    ok = load(path, identity, r, 1) && same_scope(&r->journal.request, scope);
    if (ok) memcpy(out, r, sizeof(*r));
    HeapFree(GetProcessHeap(), 0, r); return ok;
}

int dluma_character_state_archive_commit(const WCHAR *journal_path, const WCHAR *archive_path,
    const unsigned char identity[32], uint64_t completed_id, uint64_t previous_id)
{
    DlumaCharacterStateRecord *r, *old; DWORD attrs; int ok = 0, replace = 0;
    if (!journal_path || !archive_path || !identity || !completed_id ||
        !*journal_path || !*archive_path) return 0;
    r = (DlumaCharacterStateRecord*)HeapAlloc(GetProcessHeap(), 0, sizeof(*r));
    old = (DlumaCharacterStateRecord*)HeapAlloc(GetProcessHeap(), 0, sizeof(*old));
    if (!r || !old || !load(journal_path, identity, r, 0) || r->journal.id != completed_id ||
        r->journal.phase != DLUMA_CHARACTER_RESTORED || r->boundary_open) goto done;
    attrs = GetFileAttributesW(archive_path);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND || previous_id) goto done;
    } else {
        if ((attrs & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
            !load(archive_path, identity, old, 1) || !same_scope(&r->journal.request, &old->journal.request)) goto done;
        if (completed_id == old->journal.id) {
            ok = r->source_size == old->source_size && r->target_size == old->target_size &&
                !memcmp(r->source, old->source, r->source_size) &&
                !memcmp(r->target, old->target, r->target_size);
            goto done;
        }
        if (old->journal.id != previous_id) goto done;
        replace = 1;
    }
    r->world_size = 0; /* pack() zeroes the entire saved image. */
    ok = publish(archive_path, r, replace, 1);
done:
    if (old) HeapFree(GetProcessHeap(), 0, old);
    if (r) HeapFree(GetProcessHeap(), 0, r);
    return ok;
}
