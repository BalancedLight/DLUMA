#ifndef DLUMA_GAME_EXPORT_CALL_H
#define DLUMA_GAME_EXPORT_CALL_H

#include <stdint.h>

#define DLUMA_GAME_EXPORT_MAX_ARGUMENTS 4U
#define DLUMA_GAME_EXPORT_NAME_CAPACITY 512U

enum DlumaGameExportModule {
    DLUMA_GAME_EXPORT_MODULE_GAME = 1,
    DLUMA_GAME_EXPORT_MODULE_ENGINE = 2
};
enum DlumaGameExportScalarType {
    DLUMA_GAME_EXPORT_SCALAR_VOID = 0,
    DLUMA_GAME_EXPORT_SCALAR_BOOL,
    DLUMA_GAME_EXPORT_SCALAR_I32,
    DLUMA_GAME_EXPORT_SCALAR_U32,
    DLUMA_GAME_EXPORT_SCALAR_I64,
    DLUMA_GAME_EXPORT_SCALAR_U64,
    DLUMA_GAME_EXPORT_SCALAR_F32,
    DLUMA_GAME_EXPORT_SCALAR_F64
};
typedef struct DlumaGameExportScalar {
    uint32_t type;
    union { uint64_t u64; int64_t i64; float f32; double f64; } value;
} DlumaGameExportScalar;
typedef struct DlumaGameExportCallRequest {
    uint32_t module, return_type, argument_count;
    char export_name[DLUMA_GAME_EXPORT_NAME_CAPACITY];
    DlumaGameExportScalar arguments[DLUMA_GAME_EXPORT_MAX_ARGUMENTS];
} DlumaGameExportCallRequest;

/* Internal trusted context only: handles from the already validated game host
 * profile. Never fill these fields from mod input. The owner must admit the
 * current game-frame dispatch, permissions, Developer Mode and explicit opt-in
 * before calling. This helper does not establish those authorities. */
typedef struct DlumaGameExportCallContext {
    uintptr_t game_module, engine_module;
} DlumaGameExportCallContext;
enum DlumaGameExportCallOutcome {
    DLUMA_GAME_EXPORT_CALL_REFUSED = 0,
    DLUMA_GAME_EXPORT_CALL_RETURNED = 1,
    DLUMA_GAME_EXPORT_CALL_UNCERTAIN = 2
};
enum DlumaGameExportCallReason {
    DLUMA_GAME_EXPORT_REASON_NONE = 0,
    DLUMA_GAME_EXPORT_REASON_INVALID_REQUEST,
    DLUMA_GAME_EXPORT_REASON_UNSUPPORTED_SIGNATURE,
    DLUMA_GAME_EXPORT_REASON_MODULE_UNAVAILABLE,
    DLUMA_GAME_EXPORT_REASON_INVALID_IMAGE,
    DLUMA_GAME_EXPORT_REASON_EXPORT_MISSING,
    DLUMA_GAME_EXPORT_REASON_FORWARDED_EXPORT,
    DLUMA_GAME_EXPORT_REASON_NONEXECUTABLE_EXPORT,
    DLUMA_GAME_EXPORT_REASON_NATIVE_EXCEPTION,
    DLUMA_GAME_EXPORT_REASON_UNSUPPORTED_PLATFORM
};
typedef struct DlumaGameExportCallResult {
    uint32_t outcome, reason, exception_code, win32_error;
    DlumaGameExportScalar value;
} DlumaGameExportCallResult;

#ifdef __cplusplus
extern "C" {
#endif
/* Declared Microsoft Windows x64 scalar ABI only. At most four scalar
 * arguments, in any combination. Any scalar/void return is supported.
 * No pointers, receivers, strings, structs, variadics, ordinals or forwarders.
 * A declaration is not evidence that an export actually has that signature:
 * its author must verify the exact export/build ABI and semantic prerequisites.
 * RETURNED means the call returned, not that its intended effect succeeded.
 * UNCERTAIN means execution began and faulted: effects may have occurred;
 * never automatically retry. SEH cannot undo effects or guarantee recovery
 * from a wrong signature, corruption, nonreturning calls or process fail-fast.
 * REFUSED guarantees that this helper did not enter the selected export. */
uint32_t dluma_game_export_call(const DlumaGameExportCallContext* context,
    const DlumaGameExportCallRequest* request, DlumaGameExportCallResult* result);
const char* dluma_game_export_call_reason_name(uint32_t reason);
#ifdef __cplusplus
}
#endif
#endif
