#include "dlw_project_rpack_manifest.h"

#include <string.h>

static char ascii_lower(char ch)
{
    return ch >= 'A' && ch <= 'Z' ? (char)(ch + 'a' - 'A') : ch;
}

static int same_text(const char* left, const char* right)
{
    while (*left && ascii_lower(*left) == ascii_lower(*right)) {
        ++left;
        ++right;
    }
    return *left == *right;
}

static int name_byte(char ch)
{
    ch = ascii_lower(ch);
    return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
        ch == '_' || ch == '-';
}

static int reserved_segment(const char* segment, size_t length)
{
    char base[5] = {0};
    size_t i = 0;
    while (i < length && i < 4 && segment[i] != '.') {
        base[i] = ascii_lower(segment[i]);
        ++i;
    }
    if (i < length && segment[i] != '.') return 0;
    return same_text(base, "con") || same_text(base, "prn") ||
        same_text(base, "aux") || same_text(base, "nul") ||
        (i == 4 && base[3] >= '0' && base[3] <= '9' &&
         (!memcmp(base, "com", 3) || !memcmp(base, "lpt", 3)));
}

int dluma_project_rpack_name_key(
    const char* path, char key[DLUMA_PROJECT_RPACK_KEY])
{
    const char* leaf;
    const char* p;
    size_t length;
    if (!path || !key) return 0;
    key[0] = 0;
    leaf = path;
    for (p = path; *p; ++p)
        if (*p == '/' || *p == '\\') leaf = p + 1;
    length = (size_t)(p - leaf);
    if (length <= 6 || !same_text(leaf + length - 6, ".rpack"))
        return 0;
    length -= 6;
    if (length > 3 && same_text(leaf + length - 3, "_pc.rpack"))
        length -= 3;
    if (length >= DLUMA_PROJECT_RPACK_KEY) return 0;
    for (size_t i = 0; i < length; ++i)
        if (!name_byte(leaf[i])) return 0;
    if (reserved_segment(leaf, length)) return 0;
    for (size_t i = 0; i < length; ++i) key[i] = ascii_lower(leaf[i]);
    key[length] = 0;
    return length != 0;
}

static int canonical_pack_path(const char* path)
{
    size_t depth = 0;
    const char* first = path;
    if (memcmp(path, "data/", 5)) return 0;
    for (const char* p = path;; ++p) {
        char ch = *p;
        if (ch == '/' || !ch) {
            size_t length = (size_t)(p - first);
            if (!length || first[0] == '.' || first[0] == ' ' ||
                p[-1] == '.' || p[-1] == ' ' ||
                reserved_segment(first, length) ||
                ++depth > DLUMA_PROJECT_RPACK_DEPTH) return 0;
            if (!ch) return depth > 1;
            first = p + 1;
        } else if (!name_byte(ch) && ch != '.' && ch != ' ') return 0;
    }
}

typedef struct Input {
    const char* cursor;
    const char* end;
} Input;

static void skip_layout(Input* in)
{
    while (in->cursor < in->end) {
        char ch = *in->cursor;
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            ++in->cursor;
        } else if (in->end - in->cursor >= 2 &&
                   in->cursor[0] == '/' && in->cursor[1] == '/') {
            in->cursor += 2;
            while (in->cursor < in->end && *in->cursor != '\n')
                ++in->cursor;
        } else return;
    }
}

static int take(Input* in, const char* token, size_t length)
{
    skip_layout(in);
    if ((size_t)(in->end - in->cursor) < length ||
        memcmp(in->cursor, token, length)) return 0;
    in->cursor += length;
    return 1;
}

static int read_path(Input* in, DlumaProjectRPackEntry* entry)
{
    const char* start;
    size_t length;
    if (!take(in, "\"", 1)) return 0;
    start = in->cursor;
    while (in->cursor < in->end && *in->cursor != '"')
        ++in->cursor;
    length = (size_t)(in->cursor - start);
    if (in->cursor == in->end || length < 12 ||
        length >= sizeof(entry->path)) return 0;
    memcpy(entry->path, start, length);
    entry->path[length] = 0;
    ++in->cursor;
    return canonical_pack_path(entry->path) &&
        dluma_project_rpack_name_key(entry->path, entry->key);
}

DlumaProjectRPackParse dluma_project_rpack_parse(
    const char* bytes, size_t length, DlumaProjectRPackManifest* manifest)
{
    Input in;
    if (!manifest) return DLUMA_PROJECT_RPACK_BAD_MANIFEST;
    memset(manifest, 0, sizeof(*manifest));
    if (!bytes || length > DLUMA_PROJECT_RPACK_MAX_MANIFEST ||
        memchr(bytes, 0, length)) return DLUMA_PROJECT_RPACK_BAD_MANIFEST;
    in.cursor = bytes;
    in.end = bytes + length;
    if (length >= 3 && !memcmp(bytes, "\xef\xbb\xbf", 3))
        in.cursor += 3;
    skip_layout(&in);
    while (in.cursor < in.end) {
        DlumaProjectRPackEntry* entry;
        if (manifest->count == DLUMA_PROJECT_RPACK_LIMIT)
            return DLUMA_PROJECT_RPACK_BAD_MANIFEST;
        entry = &manifest->entries[manifest->count];
        if (!take(&in, "RPack", 5) || !take(&in, "(", 1) ||
            !read_path(&in, entry) || !take(&in, ")", 1) ||
            !take(&in, ";", 1)) return DLUMA_PROJECT_RPACK_BAD_MANIFEST;
        for (unsigned int i = 0; i < manifest->count; ++i) {
            if (same_text(entry->key, manifest->entries[i].key)) {
                entry->conflict = 1;
                manifest->entries[i].conflict = 1;
                manifest->conflict = 1;
            }
        }
        ++manifest->count;
        skip_layout(&in);
    }
    return manifest->conflict ? DLUMA_PROJECT_RPACK_NAME_CONFLICT
                              : DLUMA_PROJECT_RPACK_MANIFEST_OK;
}
