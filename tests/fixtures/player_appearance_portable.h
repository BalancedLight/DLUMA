/* Minimal Linux shim for fixture-only compilation of the stock appearance
 * service. Tests exercise ASCII request keys, not UTF-8 conversion or SEH. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define DLUMA_WIN32_H
#define DLUMA_WIN32_EXTENSIONS_H
#define WINAPI
#define __fastcall
#define __cdecl
#define __try if (1)
#define __except(condition) else
#define CP_UTF8 65001U
typedef unsigned char BYTE;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef uintptr_t UINT_PTR, ULONG_PTR, WPARAM;
typedef intptr_t LPARAM;
typedef uint16_t WCHAR;
typedef unsigned long long ULONGLONG;
typedef size_t SIZE_T;
typedef void *HANDLE, *HMODULE, *HWND, *LPVOID;
static inline DWORD GetCurrentThreadId(void) { return 1U; }
static inline int MultiByteToWideChar(unsigned int codepage, DWORD flags, const char* bytes,
    int length, WCHAR* wide, int capacity)
{
    (void)codepage; (void)flags; (void)wide; (void)capacity;
    return bytes ? length : 0;
}
static inline int strcpy_s(char* dest, size_t capacity, const char* text)
{
    size_t size = strlen(text) + 1U;
    if (size > capacity) abort();
    memcpy(dest, text, size);
    return 0;
}
