#ifndef DLUMA_LUA54_STDLIB_H
#define DLUMA_LUA54_STDLIB_H

#include <stddef.h>

/* Private, read-only text buffer; size excludes the trailing NUL. */
extern const char* const g_dluma_lua54_stdlib_source;
extern const size_t g_dluma_lua54_stdlib_source_size;

/* Private bootstrap modules, numbered 1 through 5. */
int dluma_lua54_stdlib_module(unsigned int index, const char** source, size_t* size);

#endif
