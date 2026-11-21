#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "game/dlw_game_export_call.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
static void request_init(DlumaGameExportCallRequest* request, const char* name,
    unsigned type, unsigned count)
{
    unsigned i;
    memset(request, 0, sizeof(*request));
    request->module = DLUMA_GAME_EXPORT_MODULE_GAME;
    request->return_type = type;
    request->argument_count = count;
    strcpy_s(request->export_name, sizeof(request->export_name), name);
    for (i = 0; i < count && i < DLUMA_GAME_EXPORT_MAX_ARGUMENTS; ++i) {
        request->arguments[i].type = type;
        if (type == DLUMA_GAME_EXPORT_SCALAR_F32) request->arguments[i].value.f32 = (float)i + 1;
        else if (type == DLUMA_GAME_EXPORT_SCALAR_F64) request->arguments[i].value.f64 = (double)i + 1;
        else request->arguments[i].value.u64 = i + 1;
    }
}

int main(int argc, char** argv)
{
    HMODULE fixture;
    DlumaGameExportCallContext context;
    DlumaGameExportCallRequest request;
    DlumaGameExportCallResult result;
    unsigned (__cdecl* count)(void);
    void (__cdecl* reset)(void);
    unsigned n, family;
    const unsigned expected[] = {0, 1, 21, 321, 4321};
    CHECK(argc == 2);
    fixture = LoadLibraryA(argv[1]); CHECK(fixture);
    context.game_module = context.engine_module = (uintptr_t)fixture;
#pragma warning(push)
#pragma warning(disable:4191)
    count = (unsigned (__cdecl*)(void))GetProcAddress(fixture, "CallCount");
    reset = (void (__cdecl*)(void))GetProcAddress(fixture, "ResetCount");
#pragma warning(pop)
    CHECK(count && reset);
    for (family = 0; family < 3; ++family) {
        for (n = 0; n <= 4; ++n) {
            char name[32];
            unsigned type = family == 0 ? DLUMA_GAME_EXPORT_SCALAR_U64 :
                family == 1 ? DLUMA_GAME_EXPORT_SCALAR_F32 : DLUMA_GAME_EXPORT_SCALAR_F64;
            sprintf_s(name, sizeof(name), "%s%u", family == 0 ? "Integer" : family == 1 ? "Single" : "Double", n);
            request_init(&request, name, type, n); reset();
            CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED);
            CHECK(count() == 1 && result.reason == DLUMA_GAME_EXPORT_REASON_NONE && result.value.type == type);
            if (!family) CHECK(result.value.value.u64 == (n ? expected[n] : UINT64_C(0xfedcba9876543210)));
            else if (family == 1) CHECK(result.value.value.f32 == (n ? (float)expected[n] : 1.25f));
            else CHECK(result.value.value.f64 == (n ? (double)expected[n] : 1.25));
        }
    }
    request_init(&request, "Signed32", DLUMA_GAME_EXPORT_SCALAR_I32, 1);
    request.arguments[0].value.i64 = INT32_MIN;
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED);
    CHECK(result.value.value.i64 == INT32_MIN);
    request.arguments[0].value.i64 = (int64_t)INT32_MIN - 1; reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED && count() == 0);
    request_init(&request, "Unsigned32", DLUMA_GAME_EXPORT_SCALAR_U32, 1);
    request.arguments[0].value.u64 = UINT32_MAX;
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && result.value.value.u64 == UINT32_MAX);
    request.arguments[0].value.u64 = (uint64_t)UINT32_MAX + 1; reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED && count() == 0);
    request_init(&request, "Boolean", DLUMA_GAME_EXPORT_SCALAR_BOOL, 1);
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && result.value.value.u64 == 1);
    request.arguments[0].value.u64 = 2; reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED && count() == 0);
    request_init(&request, "Integer4", DLUMA_GAME_EXPORT_SCALAR_U64, 4);
    request.arguments[0].type = DLUMA_GAME_EXPORT_SCALAR_BOOL;
    request.arguments[1].type = DLUMA_GAME_EXPORT_SCALAR_I32;
    request.arguments[2].type = DLUMA_GAME_EXPORT_SCALAR_U32;
    request.arguments[3].type = DLUMA_GAME_EXPORT_SCALAR_I64;
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && result.value.value.u64 == 4321);
    request_init(&request, "Mixed4", DLUMA_GAME_EXPORT_SCALAR_U64, 4);
    request.return_type = DLUMA_GAME_EXPORT_SCALAR_F64;
    request.arguments[0].type = DLUMA_GAME_EXPORT_SCALAR_F32;
    request.arguments[0].value.f32 = 1.25f;
    request.arguments[1].type = DLUMA_GAME_EXPORT_SCALAR_I32;
    request.arguments[1].value.i64 = -2;
    request.arguments[2].type = DLUMA_GAME_EXPORT_SCALAR_F64;
    request.arguments[2].value.f64 = 3.5;
    reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED);
    CHECK(result.value.value.f64 == 4331.25 && count() == 1);
    request_init(&request, "Integer1", DLUMA_GAME_EXPORT_SCALAR_I64, 1);
    request.arguments[0].value.i64 = INT64_MIN;
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && result.value.value.i64 == INT64_MIN);
    request_init(&request, "MixedWidths", DLUMA_GAME_EXPORT_SCALAR_F32, 2);
    request.arguments[0].type = DLUMA_GAME_EXPORT_SCALAR_F64;
    request.arguments[0].value.f64 = 1.5;
    reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED);
    CHECK(result.value.value.f32 == 21.5f && count() == 1);
    request_init(&request, "MixedVoid", DLUMA_GAME_EXPORT_SCALAR_U64, 3);
    request.return_type = DLUMA_GAME_EXPORT_SCALAR_VOID;
    request.arguments[1].type = DLUMA_GAME_EXPORT_SCALAR_F64;
    request.arguments[1].value.f64 = 2.0;
    request.arguments[2].type = DLUMA_GAME_EXPORT_SCALAR_F32;
    request.arguments[2].value.f32 = 3.0f;
    reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && count() == 321);
    request_init(&request, "IntegerToSingle", DLUMA_GAME_EXPORT_SCALAR_U64, 1);
    request.return_type = DLUMA_GAME_EXPORT_SCALAR_F32;
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && result.value.value.f32 == 1.5f);
    request_init(&request, "SingleToDouble", DLUMA_GAME_EXPORT_SCALAR_F32, 1);
    request.return_type = DLUMA_GAME_EXPORT_SCALAR_F64;
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && result.value.value.f64 == 1.5);
    request_init(&request, "DoubleToInteger", DLUMA_GAME_EXPORT_SCALAR_F64, 1);
    request.return_type = DLUMA_GAME_EXPORT_SCALAR_U64;
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && result.value.value.u64 == 1);
    request_init(&request, "Void0", DLUMA_GAME_EXPORT_SCALAR_VOID, 0); reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && count() == 1);
    request_init(&request, "Void4", DLUMA_GAME_EXPORT_SCALAR_U64, 4); request.return_type = DLUMA_GAME_EXPORT_SCALAR_VOID; reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && count() == 10);
    for (family = 0; family < 2; ++family) {
        request_init(&request, family ? "DoubleToVoid" : "SingleToVoid", family ? DLUMA_GAME_EXPORT_SCALAR_F64 : DLUMA_GAME_EXPORT_SCALAR_F32, 1);
        request.return_type = DLUMA_GAME_EXPORT_SCALAR_VOID; reset();
        CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && count() == 1);
    }
    request_init(&request, "FaultAfterEffect", DLUMA_GAME_EXPORT_SCALAR_VOID, 0); reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_UNCERTAIN);
    CHECK(result.reason == DLUMA_GAME_EXPORT_REASON_NATIVE_EXCEPTION && result.exception_code == 0xe0424242U && count() == 1);
    request_init(&request, "NoSuchExport", DLUMA_GAME_EXPORT_SCALAR_VOID, 0); reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED && result.reason == DLUMA_GAME_EXPORT_REASON_EXPORT_MISSING && count() == 0);
    request_init(&request, "ForwardedExport", DLUMA_GAME_EXPORT_SCALAR_VOID, 0);
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED && result.reason == DLUMA_GAME_EXPORT_REASON_FORWARDED_EXPORT);
    CHECK(!GetModuleHandleA("dluma_nonexistent_fixture_module.dll"));
    request_init(&request, "ExportData", DLUMA_GAME_EXPORT_SCALAR_VOID, 0);
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED && result.reason == DLUMA_GAME_EXPORT_REASON_NONEXECUTABLE_EXPORT);
    request_init(&request, "?Member@Class@@QEAAXXZ", DLUMA_GAME_EXPORT_SCALAR_VOID, 0);
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED && result.reason == DLUMA_GAME_EXPORT_REASON_UNSUPPORTED_SIGNATURE);
    request_init(&request, "?Global@@YAXXZ", DLUMA_GAME_EXPORT_SCALAR_VOID, 0); reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && count() == 1);
    request_init(&request, "?Static@Class@@SAXXZ", DLUMA_GAME_EXPORT_SCALAR_VOID, 0); reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && count() == 1);
    request_init(&request, "#12", DLUMA_GAME_EXPORT_SCALAR_VOID, 0);
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED);
    request_init(&request, "Void0", DLUMA_GAME_EXPORT_SCALAR_VOID, 0);
    memset(request.export_name, 'x', sizeof(request.export_name));
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED);
    request_init(&request, "Void0", DLUMA_GAME_EXPORT_SCALAR_VOID, 5);
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED);
    request_init(&request, "Void0", DLUMA_GAME_EXPORT_SCALAR_VOID, 0);
    request.module = 3;
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED);
    request.module = DLUMA_GAME_EXPORT_MODULE_ENGINE; reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_RETURNED && count() == 1);
    context.engine_module = 0; reset();
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED && result.reason == DLUMA_GAME_EXPORT_REASON_MODULE_UNAVAILABLE && count() == 0);
    context.engine_module = (uintptr_t)fixture + 1;
    CHECK(dluma_game_export_call(&context, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED && count() == 0);
    CHECK(dluma_game_export_call(0, &request, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED);
    CHECK(dluma_game_export_call(&context, 0, &result) == DLUMA_GAME_EXPORT_CALL_REFUSED);
    CHECK(dluma_game_export_call(&context, &request, 0) == DLUMA_GAME_EXPORT_CALL_REFUSED);
    CHECK(!strcmp(dluma_game_export_call_reason_name(DLUMA_GAME_EXPORT_REASON_NATIVE_EXCEPTION), "native_exception"));
    CHECK(FreeLibrary(fixture));
    CHECK(!GetModuleHandleA("game_export_call_fixture.dll"));
    puts("game export call isolated scalar ABI scenarios passed");
    return 0;
}
