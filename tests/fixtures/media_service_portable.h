/* Minimal Linux fake for Win32 declarations. Production media service and
 * sequence use actual headers; stop, play and state are fake engine calls. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>
#define DLUMA_WIN32_H
#define DLUMA_WIN32_EXTENSIONS_H
#define WINAPI
#define __fastcall
#define __cdecl
#define _stricmp strcasecmp
typedef unsigned char BYTE;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef uintptr_t UINT_PTR, ULONG_PTR, WPARAM;
typedef intptr_t LPARAM;
typedef uint16_t WCHAR;
typedef uint64_t ULONGLONG;
typedef size_t SIZE_T;
typedef void *HANDLE, *HMODULE, *HWND, *LPVOID;
typedef struct { DWORD value[13]; } BY_HANDLE_FILE_INFORMATION;
static inline ULONGLONG GetTickCount64(void) { return 0; }
static inline DWORD GetCurrentThreadId(void) { return 1U; }
static inline LONG dluma_atomic_compare_exchange(volatile LONG* p, LONG next, LONG expected)
{
    __atomic_compare_exchange_n(p, &expected, next, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return expected;
}
static inline LONG dluma_atomic_exchange(volatile LONG* p, LONG next)
{ return __atomic_exchange_n(p, next, __ATOMIC_SEQ_CST); }
static inline LONG dluma_atomic_increment(volatile LONG* p)
{ return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
static inline int strcpy_s(char* dest, size_t capacity, const char* text)
{
    size_t size = strlen(text) + 1;
    if (size > capacity) abort();
    memcpy(dest, text, size);
    return 0;
}
