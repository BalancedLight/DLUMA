#include "dlw_game_export_call.h"
#include <string.h>

#if defined(_WIN32) && defined(_M_X64) && defined(_MSC_VER)
#include <windows.h>
/* The Windows legacy SEH alias would otherwise rewrite our result member. */
#ifdef exception_code
#undef exception_code
#endif

static int dluma_export_range(uint32_t rva, uint64_t bytes, uint32_t image_size)
{
    return rva && rva < image_size && bytes <= (uint64_t)image_size - rva;
}

/* Read only the selected image's PE export tables. Resolving manually avoids
 * GetProcAddress following a forwarder and loading another library. */
static uintptr_t dluma_export_resolve(uintptr_t module, const char* name,
    uint32_t* reason)
{
    const unsigned char* base = (const unsigned char*)module;
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_EXPORT_DIRECTORY* exports;
    IMAGE_DATA_DIRECTORY dir;
    const DWORD *names, *functions;
    const WORD* ordinals;
    uint32_t size, lo = 0, hi, index, rva;
    MEMORY_BASIC_INFORMATION memory;
    *reason = DLUMA_GAME_EXPORT_REASON_INVALID_IMAGE;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
        dos->e_lfanew > 1024 * 1024) return 0;
    nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER64) ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT)
        return 0;
    size = nt->OptionalHeader.SizeOfImage;
    if (!dluma_export_range((uint32_t)dos->e_lfanew, sizeof(*nt), size)) return 0;
    dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress || !dir.Size) {
        *reason = DLUMA_GAME_EXPORT_REASON_EXPORT_MISSING; return 0;
    }
    if (dir.Size < sizeof(*exports) ||
        !dluma_export_range(dir.VirtualAddress, dir.Size, size)) return 0;
    exports = (const IMAGE_EXPORT_DIRECTORY*)(base + dir.VirtualAddress);
    if (!exports->NumberOfNames) {
        *reason = DLUMA_GAME_EXPORT_REASON_EXPORT_MISSING; return 0;
    }
    if (exports->NumberOfNames > 65536U || exports->NumberOfFunctions > 65536U ||
        !dluma_export_range(exports->AddressOfNames, (uint64_t)exports->NumberOfNames * 4, size) ||
        !dluma_export_range(exports->AddressOfNameOrdinals, (uint64_t)exports->NumberOfNames * 2, size) ||
        !dluma_export_range(exports->AddressOfFunctions, (uint64_t)exports->NumberOfFunctions * 4, size))
        return 0;
    names = (const DWORD*)(base + exports->AddressOfNames);
    ordinals = (const WORD*)(base + exports->AddressOfNameOrdinals);
    functions = (const DWORD*)(base + exports->AddressOfFunctions);
    hi = exports->NumberOfNames;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2, j;
        int comparison = 0;
        rva = names[mid];
        for (j = 0; j < DLUMA_GAME_EXPORT_NAME_CAPACITY; ++j) {
            unsigned char actual, wanted = (unsigned char)name[j];
            if (!dluma_export_range(rva, (uint64_t)j + 1, size)) return 0;
            actual = base[rva + j];
            if (wanted != actual) { comparison = wanted < actual ? -1 : 1; break; }
            if (!wanted) break;
        }
        if (j == DLUMA_GAME_EXPORT_NAME_CAPACITY) return 0;
        if (comparison < 0) hi = mid;
        else if (comparison > 0) lo = mid + 1;
        else {
            index = ordinals[mid];
            if (index >= exports->NumberOfFunctions) return 0;
            rva = functions[index];
            if (!dluma_export_range(rva, 1, size)) return 0;
            if (rva >= dir.VirtualAddress && rva - dir.VirtualAddress < dir.Size) {
                *reason = DLUMA_GAME_EXPORT_REASON_FORWARDED_EXPORT; return 0;
            }
            *reason = DLUMA_GAME_EXPORT_REASON_NONEXECUTABLE_EXPORT;
            if (VirtualQuery(base + rva, &memory, sizeof(memory)) != sizeof(memory) ||
                memory.AllocationBase != (void*)module || memory.Type != MEM_IMAGE ||
                memory.State != MEM_COMMIT || (memory.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
                !(memory.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
                return 0;
            *reason = DLUMA_GAME_EXPORT_REASON_NONE;
            return module + rva;
        }
    }
    *reason = DLUMA_GAME_EXPORT_REASON_EXPORT_MISSING;
    return 0;
}

/* The compiler assigns positional GP/XMM registers from each argument's
 * concrete type. Windows x64 integer callees read only their declared bits. */
template<class Result, class... Args>
static Result dluma_export_dispatch(uintptr_t address,
    const DlumaGameExportCallRequest* request, Args... args)
{
    constexpr unsigned index = sizeof...(Args);
    if constexpr (index < DLUMA_GAME_EXPORT_MAX_ARGUMENTS) {
        if (index < request->argument_count) {
            const auto& argument = request->arguments[index];
            switch (argument.type) {
            case DLUMA_GAME_EXPORT_SCALAR_F32:
                return dluma_export_dispatch<Result>(address, request, args..., argument.value.f32);
            case DLUMA_GAME_EXPORT_SCALAR_F64:
                return dluma_export_dispatch<Result>(address, request, args..., argument.value.f64);
            default:
                return dluma_export_dispatch<Result>(address, request, args..., argument.value.u64);
            }
        }
    }
    return reinterpret_cast<Result (__cdecl*)(Args...)>(address)(args...);
}
#endif

static uint32_t dluma_export_validate(const DlumaGameExportCallRequest* request)
{
    unsigned i;
    const char* decoration;
    if (!request || (request->module != DLUMA_GAME_EXPORT_MODULE_GAME &&
        request->module != DLUMA_GAME_EXPORT_MODULE_ENGINE) ||
        request->argument_count > DLUMA_GAME_EXPORT_MAX_ARGUMENTS || !request->export_name[0] ||
        !memchr(request->export_name, 0, sizeof(request->export_name)))
        return DLUMA_GAME_EXPORT_REASON_INVALID_REQUEST;
    for (i = 0; request->export_name[i]; ++i)
        if ((unsigned char)request->export_name[i] < 33 ||
            (unsigned char)request->export_name[i] > 126 || request->export_name[i] == '#')
            return DLUMA_GAME_EXPORT_REASON_INVALID_REQUEST;
    /* Conservative admission of ordinary MSVC free/static functions only.
     * Complex template decorations require a future explicit ABI decoder. */
    if (request->export_name[0] == '?') {
        decoration = strstr(request->export_name, "@@");
        if (!decoration || (decoration[2] != 'Y' && decoration[2] != 'S'))
            return DLUMA_GAME_EXPORT_REASON_UNSUPPORTED_SIGNATURE;
    }
    if (request->return_type > DLUMA_GAME_EXPORT_SCALAR_F64)
        return DLUMA_GAME_EXPORT_REASON_UNSUPPORTED_SIGNATURE;
    for (i = 0; i < request->argument_count; ++i) {
        const DlumaGameExportScalar* argument = &request->arguments[i];
        if (!argument->type || argument->type > DLUMA_GAME_EXPORT_SCALAR_F64)
            return DLUMA_GAME_EXPORT_REASON_UNSUPPORTED_SIGNATURE;
        if ((argument->type == DLUMA_GAME_EXPORT_SCALAR_BOOL && argument->value.u64 > 1) ||
            (argument->type == DLUMA_GAME_EXPORT_SCALAR_I32 &&
                (argument->value.i64 < INT32_MIN || argument->value.i64 > INT32_MAX)) ||
            (argument->type == DLUMA_GAME_EXPORT_SCALAR_U32 && argument->value.u64 > UINT32_MAX))
            return DLUMA_GAME_EXPORT_REASON_INVALID_REQUEST;
    }
    return DLUMA_GAME_EXPORT_REASON_NONE;
}

uint32_t dluma_game_export_call(const DlumaGameExportCallContext* context,
    const DlumaGameExportCallRequest* request, DlumaGameExportCallResult* result)
{
    uint32_t reason;
    if (!result) return DLUMA_GAME_EXPORT_CALL_REFUSED;
    memset(result, 0, sizeof(*result));
    reason = dluma_export_validate(request);
    if (!context || reason) {
        result->reason = reason ? reason : DLUMA_GAME_EXPORT_REASON_INVALID_REQUEST;
        return result->outcome;
    }
#if defined(_WIN32) && defined(_M_X64) && defined(_MSC_VER)
    {
        HMODULE held = 0;
        uintptr_t address = 0, module = request->module == DLUMA_GAME_EXPORT_MODULE_GAME ?
            context->game_module : context->engine_module;
        if (!module || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            (LPCWSTR)module, &held)) {
            result->reason = DLUMA_GAME_EXPORT_REASON_MODULE_UNAVAILABLE;
            if (module) result->win32_error = GetLastError();
            return result->outcome;
        }
        if ((uintptr_t)held != module) {
            FreeLibrary(held);
            result->reason = DLUMA_GAME_EXPORT_REASON_MODULE_UNAVAILABLE;
            return result->outcome;
        }
        __try {
            address = dluma_export_resolve(module, request->export_name, &result->reason);
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            result->exception_code = GetExceptionCode();
            result->reason = DLUMA_GAME_EXPORT_REASON_INVALID_IMAGE;
        }
        if (address) {
            result->value.type = request->return_type;
            /* Publish uncertainty before entry; never retry a faulting call. */
            result->outcome = DLUMA_GAME_EXPORT_CALL_UNCERTAIN;
            __try {
                switch (request->return_type) {
                case DLUMA_GAME_EXPORT_SCALAR_VOID:
                    dluma_export_dispatch<void>(address, request); break;
                case DLUMA_GAME_EXPORT_SCALAR_F32:
                    result->value.value.f32 = dluma_export_dispatch<float>(address, request); break;
                case DLUMA_GAME_EXPORT_SCALAR_F64:
                    result->value.value.f64 = dluma_export_dispatch<double>(address, request); break;
                default:
                    result->value.value.u64 = dluma_export_dispatch<uint64_t>(address, request);
                    if (request->return_type == DLUMA_GAME_EXPORT_SCALAR_BOOL)
                        result->value.value.u64 = (unsigned char)result->value.value.u64 != 0;
                    else if (request->return_type == DLUMA_GAME_EXPORT_SCALAR_I32)
                        result->value.value.i64 = (int32_t)result->value.value.u64;
                    else if (request->return_type == DLUMA_GAME_EXPORT_SCALAR_U32)
                        result->value.value.u64 = (uint32_t)result->value.value.u64;
                    break;
                }
                result->outcome = DLUMA_GAME_EXPORT_CALL_RETURNED;
            } __except(EXCEPTION_EXECUTE_HANDLER) {
                result->exception_code = GetExceptionCode();
                result->reason = DLUMA_GAME_EXPORT_REASON_NATIVE_EXCEPTION;
                memset(&result->value, 0, sizeof(result->value));
            }
        }
        FreeLibrary(held);
    }
#else
    result->reason = DLUMA_GAME_EXPORT_REASON_UNSUPPORTED_PLATFORM;
#endif
    return result->outcome;
}

const char* dluma_game_export_call_reason_name(uint32_t reason)
{
    switch (reason) {
    case DLUMA_GAME_EXPORT_REASON_NONE: return "none";
    case DLUMA_GAME_EXPORT_REASON_INVALID_REQUEST: return "invalid_request";
    case DLUMA_GAME_EXPORT_REASON_UNSUPPORTED_SIGNATURE: return "unsupported_signature";
    case DLUMA_GAME_EXPORT_REASON_MODULE_UNAVAILABLE: return "module_unavailable";
    case DLUMA_GAME_EXPORT_REASON_INVALID_IMAGE: return "invalid_image";
    case DLUMA_GAME_EXPORT_REASON_EXPORT_MISSING: return "export_missing";
    case DLUMA_GAME_EXPORT_REASON_FORWARDED_EXPORT: return "forwarded_export";
    case DLUMA_GAME_EXPORT_REASON_NONEXECUTABLE_EXPORT: return "nonexecutable_export";
    case DLUMA_GAME_EXPORT_REASON_NATIVE_EXCEPTION: return "native_exception";
    case DLUMA_GAME_EXPORT_REASON_UNSUPPORTED_PLATFORM: return "unsupported_platform";
    default: return "unknown";
    }
}
