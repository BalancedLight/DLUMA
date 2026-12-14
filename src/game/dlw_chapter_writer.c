#include "dlw_chapter_writer.h"
#include "dlw_chapter_context.h"
#include "dlw_checkpoint_store.h"
#include "../dlw_path_security.h"
#include "../dlw_project_owner_identity.h"
#include "../dlw_quest_phase_runtime.h"
#include <string.h>

#define CHAPTER_QUEUE_CAPACITY 4U
#define CHAPTER_PATH_DEPTH 40U
#define CHAPTER_ALREADY_EXISTS 183UL
#define CHAPTER_ENV_NOT_FOUND 203UL

__declspec(dllimport) void WINAPI SetLastError(DWORD error);

typedef LONG (WINAPI *ChapterGetFolderPath)(HWND, int, HANDLE, DWORD, WCHAR *);
#ifdef DLUMA_CHAPTER_WRITER_TEST_ROOT
extern int dluma_chapter_writer_test_local_root(WCHAR *out, unsigned int capacity);
#endif
typedef struct ChapterWriter {
    volatile LONG lock, running, stopping, generation, failed, dropped;
    HANDLE thread, wake;
    unsigned int head, count;
    DlumaChapterWriteEvent queue[CHAPTER_QUEUE_CAPACITY];
} ChapterWriter;
static ChapterWriter g_chapter_writer;
static char g_chapter_slot[DLUMA_CHECKPOINT_SLOT_CAPACITY];
static int g_chapter_slot_captured;

static int chapter_lock(void)
{
    unsigned int i;
    for (i = 0; i < 64U; ++i)
        if (dluma_atomic_compare_exchange(&g_chapter_writer.lock, 1, 0) == 0) return 1;
    return 0;
}
static void chapter_unlock(void) { dluma_atomic_exchange(&g_chapter_writer.lock, 0); }
static int bounded(const char *s, size_t n, int required)
{ const char *end = (const char*)memchr(s, 0, n); return end && (!required || end != s); }
static int wbounded(const WCHAR *s, size_t n)
{ size_t i; for (i = 0; i < n; ++i) if (!s[i]) return i != 0; return 0; }

static int chapter_env_slug(const WCHAR *name, char *out)
{
    WCHAR text[26]; DWORD n, i;
    SetLastError(0); n = GetEnvironmentVariableW(name, text, DLUMA_ARRAY_COUNT(text));
    if (!n) {
        if (GetLastError() != CHAPTER_ENV_NOT_FOUND) return 0;
        memcpy(out, "default", 8); return 1;
    }
    if (n > 24U || n >= DLUMA_ARRAY_COUNT(text)) return 0;
    for (i = 0; i < n; ++i) {
        WCHAR c = text[i];
        if (c >= L'A' && c <= L'Z') c = (WCHAR)(c + (L'a' - L'A'));
        if (!((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'-')) return 0;
        out[i] = (char)c;
    }
    out[n] = 0; return 1;
}

static int chapter_capture_slot(void)
{
    char profile[25], slot[25];
    if (g_chapter_slot_captured) return 1;
    if (!chapter_env_slug(L"DLUMA_CHAPTER_PROFILE", profile) ||
        !chapter_env_slug(L"DLUMA_CHAPTER_SLOT", slot)) return 0;
    if (!strcmp(profile, "default") && !strcmp(slot, "default"))
        memcpy(g_chapter_slot, "default", 8);
    else {
        dluma_str_copy(g_chapter_slot, sizeof(g_chapter_slot), "p-");
        dluma_str_append(g_chapter_slot, sizeof(g_chapter_slot), profile);
        dluma_str_append(g_chapter_slot, sizeof(g_chapter_slot), ".");
        dluma_str_append(g_chapter_slot, sizeof(g_chapter_slot), slot);
    }
    g_chapter_slot_captured = 1; return 1;
}

static int chapter_get_local_root(WCHAR *out)
{
#ifdef DLUMA_CHAPTER_WRITER_TEST_ROOT
    return dluma_chapter_writer_test_local_root(out, DLUMA_MAX_WPATH);
#else
    HMODULE shell; ChapterGetFolderPath fn; LONG status;
    shell = LoadLibraryW(L"shell32.dll"); if (!shell) return 0;
    fn = (ChapterGetFolderPath)(void*)GetProcAddress(shell, "SHGetFolderPathW");
    status = fn ? fn(0, 0x001c, 0, 0, out) : -1;
    FreeLibrary(shell);
    return status == 0 && wbounded(out, DLUMA_MAX_WPATH);
#endif
}

/* Keep every directory handle open without FILE_SHARE_DELETE until publish;
 * this prevents an ancestor from being swapped after verification. */
static int chapter_open_directory(const WCHAR *path, HANDLE *out)
{
    HANDLE h; BY_HANDLE_FILE_INFORMATION info;
    h = CreateFileW(path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
        0, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    memset(&info, 0, sizeof(info));
    if (!GetFileInformationByHandle(h, &info) || !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) { CloseHandle(h); return 0; }
    *out = h; return 1;
}
static int chapter_component_valid(const WCHAR *s, size_t n)
{
    size_t i;
    if (!n || n > 255 || (n == 1 && s[0] == L'.') ||
        (n == 2 && s[0] == L'.' && s[1] == L'.') || s[n-1] == L'.' || s[n-1] == L' ') return 0;
    for (i = 0; i < n; ++i)
        if (s[i] < 32 || s[i] == L':' || s[i] == L'/' || s[i] == L'*' || s[i] == L'?' ||
            s[i] == L'"' || s[i] == L'<' || s[i] == L'>' || s[i] == L'|') return 0;
    return 1;
}
static int chapter_safe_path(const DlumaCheckpointIdentity *id, WCHAR *file,
    HANDLE *held, unsigned int *held_count)
{
    WCHAR root[DLUMA_MAX_WPATH], path[DLUMA_MAX_WPATH], segment[DLUMA_MAX_WPATH];
    WCHAR project[65], map[129], filename[80]; size_t at, begin, n; unsigned int i; DWORD error;
    const WCHAR *parts[4];
    *held_count = 0;
    if (!chapter_get_local_root(root) || !((root[0] >= L'A' && root[0] <= L'Z') ||
        (root[0] >= L'a' && root[0] <= L'z')) || root[1] != L':' || root[2] != L'\\') return 0;
    for (i = 0; i < 64U; ++i) {
        char c = id->project[i]; if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0;
        project[i] = (WCHAR)c;
    }
    if (id->project[64] || !dluma_valid_map_segment(id->map) ||
        !dluma_utf8_to_wide(id->map, map, DLUMA_ARRAY_COUNT(map)) || strcmp(id->slot, g_chapter_slot) ||
        !dluma_utf8_to_wide(g_chapter_slot, filename, DLUMA_ARRAY_COUNT(filename))) return 0;
    n = wcslen(filename);
    if (n + 6U > DLUMA_ARRAY_COUNT(filename)) return 0;
    memcpy(filename + n, L".dlcp", 6U * sizeof(WCHAR));
    project[64] = 0;
    path[0] = root[0]; path[1] = L':'; path[2] = L'\\'; path[3] = 0;
    if (!chapter_open_directory(path, &held[(*held_count)++])) { *held_count = 0; return 0; }
    at = 3;
    while (root[at]) {
        begin = at; while (root[at] && root[at] != L'\\') ++at; n = at - begin;
        if (!chapter_component_valid(root + begin, n) || n >= DLUMA_ARRAY_COUNT(segment) ||
            *held_count >= CHAPTER_PATH_DEPTH) return 0;
        memcpy(segment, root + begin, n * sizeof(WCHAR)); segment[n] = 0;
        if (!dluma_checked_path_join(path, DLUMA_ARRAY_COUNT(path), path, segment) ||
            !chapter_open_directory(path, &held[*held_count])) return 0;
        ++*held_count; if (root[at]) ++at;
    }
    parts[0] = L"DLUMA"; parts[1] = L"CustomMapSaves"; parts[2] = project; parts[3] = map;
    for (i = 0; i < DLUMA_ARRAY_COUNT(parts); ++i) {
        WCHAR next[DLUMA_MAX_WPATH];
        if (*held_count >= CHAPTER_PATH_DEPTH ||
            !dluma_checked_path_join(next, DLUMA_ARRAY_COUNT(next), path, parts[i])) return 0;
        if (!CreateDirectoryW(next, 0)) { error = GetLastError(); if (error != CHAPTER_ALREADY_EXISTS) return 0; }
        if (!chapter_open_directory(next, &held[*held_count])) return 0;
        ++*held_count; dluma_wstr_copy(path, DLUMA_ARRAY_COUNT(path), next);
    }
    return dluma_checked_path_join(file, DLUMA_MAX_WPATH, path, filename);
}
static void chapter_close_directories(HANDLE *held, unsigned int count)
{ while (count) CloseHandle(held[--count]); }

static int chapter_output_matches(const DlumaChapterContext *context,
    const DlumaQuestPhaseBindingSnapshot *binding)
{
    WCHAR directory[DLUMA_MAX_WPATH], tmp[DLUMA_MAX_WPATH], wmap[129], final[DLUMA_MAX_WPATH];
    const WCHAR *name; size_t n, root_len; HANDLE f; BY_HANDLE_FILE_INFORMATION info;
    char hash[65]; int ok = 0;
    if (!dluma_utf8_to_wide(context->identity.map, wmap, DLUMA_ARRAY_COUNT(wmap)) ||
        !dluma_checked_path_join(tmp, DLUMA_ARRAY_COUNT(tmp), context->project_root, L"data") ||
        !dluma_checked_path_join(directory, DLUMA_ARRAY_COUNT(directory), tmp, L"quests") ||
        !dluma_checked_path_join(tmp, DLUMA_ARRAY_COUNT(tmp), directory, wmap)) return 0;
    root_len = wcslen(tmp);
    if (!dluma_final_path_equal_or_under(binding->output_path, tmp) ||
        binding->output_path[root_len] != L'\\') return 0;
    name = binding->output_path + root_len + 1U;
    n = wcslen(name);
    if (n < 10U || wcschr(name, L'\\') || wcschr(name, L'/') ||
        dluma_wstricmp(name + n - 10U, L"_quest.xml") != 0) return 0;
    f = CreateFileW(binding->output_path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT, 0);
    if (f == INVALID_HANDLE_VALUE) return 0;
    memset(&info, 0, sizeof(info));
    if (GetFileInformationByHandle(f, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
        info.nNumberOfLinks == 1U && dluma_get_final_path_checked(f, final, DLUMA_ARRAY_COUNT(final)) &&
        dluma_wstricmp(final, binding->output_path) == 0 &&
        dluma_sha256_handle_hex(f, DLUMA_CHAPTER_MAX_XML_BYTES, hash) &&
        !dluma_stricmp(hash, binding->output_sha256)) ok = 1;
    CloseHandle(f); return ok;
}

static const WCHAR *chapter_without_extended_prefix(const WCHAR *path)
{ return path[0] == L'\\' && path[1] == L'\\' && path[2] == L'?' && path[3] == L'\\' ? path + 4 : path; }

static HANDLE chapter_pin_binding_file(const WCHAR *path, const WCHAR *root, const char *expected_hash)
{
    WCHAR final[DLUMA_MAX_WPATH]; BY_HANDLE_FILE_INFORMATION info; char hash[65];
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING,
                           FILE_FLAG_OPEN_REPARSE_POINT, 0);
    if (f == INVALID_HANDLE_VALUE) return INVALID_HANDLE_VALUE;
    memset(&info, 0, sizeof(info));
    if (!GetFileInformationByHandle(f, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nNumberOfLinks != 1U || !dluma_get_final_path_checked(f, final, DLUMA_ARRAY_COUNT(final)) ||
        !dluma_final_path_equal_or_under(final, root) ||
        dluma_wstricmp(chapter_without_extended_prefix(final), chapter_without_extended_prefix(path)) ||
        !dluma_sha256_handle_hex(f, DLUMA_CHAPTER_MAX_XML_BYTES, hash) || dluma_stricmp(hash, expected_hash)) {
        CloseHandle(f); return INVALID_HANDLE_VALUE;
    }
    return f;
}

static int chapter_binding_matches(const DlumaChapterWriteEvent *event,
    const DlumaChapterContext *context, HANDLE *proof, const char **reason)
{
    DlumaQuestPhaseBindingSet bindings; unsigned int i; int match = 0;
    memset(&bindings, 0, sizeof(bindings));
    *reason = "binding_inventory_failed";
    if (!dluma_quest_phase_load_project_bindings(event->project_root, event->generation, &bindings)) return 0;
    *reason = "binding_identity_mismatch";
    for (i = 0; i < bindings.binding_count; ++i) {
        const DlumaQuestPhaseBindingSnapshot *b = &bindings.bindings[i];
        if (!strcmp(b->quest_id, event->quest_id) && !strcmp(b->phase_id, event->phase_id) &&
            !strcmp(b->provider_mod, "dluma.chapters") && !strcmp(b->handler_id, "save") &&
            !strcmp(b->binding_hash, event->binding_hash) && b->arguments_size == event->arguments_size &&
            !memcmp(b->arguments, event->arguments, event->arguments_size)) {
            if (!chapter_output_matches(context, b)) { *reason = "binding_output_invalid"; break; }
            HANDLE sidecar = chapter_pin_binding_file(b->sidecar_path, context->project_root, b->sidecar_sha256);
            HANDLE source = sidecar != INVALID_HANDLE_VALUE
                ? chapter_pin_binding_file(b->source_path, context->project_root, b->source_sha256)
                : INVALID_HANDLE_VALUE;
            if (sidecar != INVALID_HANDLE_VALUE && source != INVALID_HANDLE_VALUE) {
                match = 1;
                if (proof) { proof[0] = sidecar; proof[1] = source; }
                else { CloseHandle(sidecar); CloseHandle(source); }
            } else {
                *reason = sidecar == INVALID_HANDLE_VALUE ? "binding_sidecar_invalid" : "binding_source_invalid";
                if (sidecar != INVALID_HANDLE_VALUE) CloseHandle(sidecar);
                if (source != INVALID_HANDLE_VALUE) CloseHandle(source);
            }
            break;
        }
    }
    dluma_quest_phase_release_bindings(&bindings); return match;
}

static void chapter_persist(const DlumaChapterWriteEvent *event)
{
    DlumaChapterContext *first = 0, *last = 0; DlumaCheckpointRecord record, old;
    DlumaChapterProof proof = {0};
    WCHAR path[DLUMA_MAX_WPATH]; HANDLE held[CHAPTER_PATH_DEPTH];
    HANDLE binding_proof[2] = { INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE }; unsigned int count = 0, attempt;
    char key[129], chapter[129]; DlumaCheckpointResult result;
    const char *outcome = "rejected_context", *reason = "unspecified";
    if ((unsigned int)dluma_atomic_compare_exchange(&g_chapter_writer.generation, 0, 0) != event->generation) {
        dluma_log_pair("INFO", "chapter_save", "rejected_context");
        dluma_log_pair("INFO", "chapter_save_reason", "generation_changed"); return;
    }
    first = (DlumaChapterContext*)dluma_alloc(sizeof(*first));
    last = (DlumaChapterContext*)dluma_alloc(sizeof(*last));
    if (!first || !last) { reason = "allocation_failed"; goto done; }
    if (!dluma_chapter_parse_arguments(event->arguments, event->arguments_size,
            key, sizeof(key), chapter, sizeof(chapter))) { reason = "arguments_invalid"; goto done; }
    if (!dluma_chapter_context_prepare(event->project_root, event->map, event->generation, first)) {
        reason = "initial_context_invalid"; goto done;
    }
    dluma_str_copy(first->identity.slot, sizeof(first->identity.slot), g_chapter_slot);
    if (dluma_chapter_stage_index(&first->stages, key, event->quest_id) < 0) { reason = "stage_not_in_quest"; goto done; }
    if (!chapter_binding_matches(event, first, 0, &reason)) goto done;
    if (!dluma_chapter_context_prepare_held(event->project_root, event->map, event->generation, last, &proof)) {
        reason = "final_context_invalid"; goto done;
    }
    dluma_str_copy(last->identity.slot, sizeof(last->identity.slot), g_chapter_slot);
    if (memcmp(&first->identity, &last->identity, sizeof(first->identity)) ||
        memcmp(&first->stages, &last->stages, sizeof(first->stages)) ||
        dluma_wstricmp(first->project_root, last->project_root)) { reason = "context_changed"; goto done; }
    if (!chapter_binding_matches(event, last, binding_proof, &reason)) goto done;
    if ((unsigned int)dluma_atomic_compare_exchange(&g_chapter_writer.generation, 0, 0) != event->generation) {
        reason = "generation_changed"; goto done;
    }
    /* The validated event now owns its immutable old-project slot. */
    if (!chapter_safe_path(&last->identity, path, held, &count)) { outcome = "store_error"; goto done; }
    memset(&record, 0, sizeof(record)); record.identity = last->identity;
    dluma_str_copy(record.checkpoint, sizeof(record.checkpoint), key);
    dluma_str_copy(record.chapter, sizeof(record.chapter), chapter);
    for (attempt = 0; attempt < 3U; ++attempt) {
        result = dluma_checkpoint_load(path, &record.identity, &old);
        if (result == DLUMA_CHECKPOINT_NOT_FOUND) {
            record.revision = 1; result = dluma_checkpoint_create(path, &record);
        } else if (result == DLUMA_CHECKPOINT_OK) {
            int advance = dluma_chapter_should_advance(&last->stages, old.checkpoint, key, event->quest_id);
            if (advance <= 0 || old.revision == UINT64_MAX) {
                outcome = advance == 0 ? "unchanged" : "store_error";
                break;
            }
            record.revision = old.revision + 1U;
            result = dluma_checkpoint_update(path, old.revision, &record);
        }
        if (result != DLUMA_CHECKPOINT_CONFLICT) {
            outcome = result == DLUMA_CHECKPOINT_OK ? "persisted" : "store_error";
            break;
        }
        outcome = "store_error";
    }
done:
    chapter_close_directories(held, count);
    if (binding_proof[0] != INVALID_HANDLE_VALUE) CloseHandle(binding_proof[0]);
    if (binding_proof[1] != INVALID_HANDLE_VALUE) CloseHandle(binding_proof[1]);
    dluma_chapter_context_release_proof(&proof);
    if (first) dluma_free(first);
    if (last) dluma_free(last);
    dluma_log_pair("INFO", "chapter_save", outcome);
    if (!strcmp(outcome, "rejected_context")) dluma_log_pair("INFO", "chapter_save_reason", reason);
    if (!strcmp(outcome, "persisted") || !strcmp(outcome, "unchanged"))
        dluma_log_pair("INFO", "chapter_stage", key);
}

static DWORD WINAPI chapter_worker(void *unused)
{
    DlumaChapterWriteEvent event; int have, stopping;
    (void)unused;
    for (;;) {
        if (WaitForSingleObject(g_chapter_writer.wake, INFINITE) != WAIT_OBJECT_0) {
            dluma_atomic_exchange(&g_chapter_writer.failed, 1); return 1;
        }
        if (dluma_atomic_exchange(&g_chapter_writer.dropped, 0))
            dluma_log_pair("WARN", "chapter_save", "queue_full");
        for (;;) {
            while (!chapter_lock()) Sleep(0);
            have = g_chapter_writer.count != 0;
            stopping = g_chapter_writer.stopping != 0;
            if (have) {
                event = g_chapter_writer.queue[g_chapter_writer.head];
                g_chapter_writer.head = (g_chapter_writer.head + 1U) % CHAPTER_QUEUE_CAPACITY;
                --g_chapter_writer.count;
            }
            chapter_unlock();
            if (!have) { if (stopping) return 0; break; }
            chapter_persist(&event);
        }
    }
}

int dluma_chapter_writer_start(void)
{
    DWORD id; LONG state;
    state = dluma_atomic_compare_exchange(&g_chapter_writer.running, 1, 0);
    if (state != 0)
        return state == 2 && !dluma_atomic_compare_exchange(&g_chapter_writer.stopping, 0, 0);
    if (!chapter_capture_slot()) { dluma_atomic_exchange(&g_chapter_writer.running, 0); return 0; }
    dluma_atomic_exchange(&g_chapter_writer.stopping, 0);
    dluma_atomic_exchange(&g_chapter_writer.generation, 0);
    dluma_atomic_exchange(&g_chapter_writer.failed, 0);
    dluma_atomic_exchange(&g_chapter_writer.dropped, 0);
    g_chapter_writer.head = 0; g_chapter_writer.count = 0;
    g_chapter_writer.wake = CreateEventW(0, FALSE, FALSE, 0);
    if (!g_chapter_writer.wake) { dluma_atomic_exchange(&g_chapter_writer.running, 0); return 0; }
    g_chapter_writer.thread = CreateThread(0, 0, chapter_worker, 0, 0, &id);
    if (!g_chapter_writer.thread) {
        CloseHandle(g_chapter_writer.wake); g_chapter_writer.wake = 0;
        dluma_atomic_exchange(&g_chapter_writer.running, 0); return 0;
    }
    dluma_atomic_exchange(&g_chapter_writer.running, 2);
    return 1;
}
void dluma_chapter_writer_set_generation(unsigned int generation)
{
    dluma_atomic_exchange(&g_chapter_writer.generation, (LONG)generation);
}

int dluma_chapter_writer_submit(const DlumaChapterWriteEvent *event)
{
    unsigned int index; int accepted = 0;
    if (!event || !event->generation || !wbounded(event->project_root, DLUMA_ARRAY_COUNT(event->project_root)) ||
        !bounded(event->map, sizeof(event->map), 1) || !bounded(event->quest_id, sizeof(event->quest_id), 1) ||
        !bounded(event->phase_id, sizeof(event->phase_id), 1) || !bounded(event->binding_hash, sizeof(event->binding_hash), 1) ||
        event->arguments_size > DLUMA_QUEST_PHASE_MAX_ARGUMENT_BYTES ||
        event->arguments[event->arguments_size] != 0 ||
        memchr(event->arguments, 0, event->arguments_size) || !chapter_lock()) return 0;
    if (g_chapter_writer.running == 2 && !g_chapter_writer.stopping &&
        (unsigned int)dluma_atomic_compare_exchange(&g_chapter_writer.generation, 0, 0) == event->generation &&
        g_chapter_writer.count < CHAPTER_QUEUE_CAPACITY) {
        index = (g_chapter_writer.head + g_chapter_writer.count) % CHAPTER_QUEUE_CAPACITY;
        g_chapter_writer.queue[index] = *event; ++g_chapter_writer.count;
        if (SetEvent(g_chapter_writer.wake)) accepted = 1;
        else --g_chapter_writer.count;
    } else if (g_chapter_writer.count == CHAPTER_QUEUE_CAPACITY) {
        dluma_atomic_increment(&g_chapter_writer.dropped);
        (void)SetEvent(g_chapter_writer.wake);
    }
    chapter_unlock();
    return accepted;
}

int dluma_chapter_writer_stop(void)
{
    DWORD result;
    if (!dluma_atomic_compare_exchange(&g_chapter_writer.running, 0, 0)) return 1;
    dluma_atomic_exchange(&g_chapter_writer.stopping, 1);
    SetEvent(g_chapter_writer.wake);
    result = WaitForSingleObject(g_chapter_writer.thread, 5000);
    if (result != WAIT_OBJECT_0) return 0;
    CloseHandle(g_chapter_writer.thread); CloseHandle(g_chapter_writer.wake);
    g_chapter_writer.thread = 0; g_chapter_writer.wake = 0;
    dluma_atomic_exchange(&g_chapter_writer.running, 0);
    return dluma_atomic_compare_exchange(&g_chapter_writer.failed, 0, 0) == 0;
}
