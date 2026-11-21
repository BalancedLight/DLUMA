#include <windows.h>
#include <stdint.h>

__declspec(dllexport) int ExportData = 17;
static unsigned calls;
__declspec(dllexport) unsigned CallCount(void) { return calls; }
__declspec(dllexport) void ResetCount(void) { calls = 0; }
__declspec(dllexport) void Void0(void) { ++calls; }
__declspec(dllexport) void Void4(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{ calls += (unsigned)(a + b + c + d); }
__declspec(dllexport) uint64_t Integer0(void) { ++calls; return UINT64_C(0xfedcba9876543210); }
__declspec(dllexport) uint64_t Integer1(uint64_t a) { ++calls; return a; }
__declspec(dllexport) uint64_t Integer2(uint64_t a, uint64_t b) { ++calls; return a + 10*b; }
__declspec(dllexport) uint64_t Integer3(uint64_t a, uint64_t b, uint64_t c) { ++calls; return a + 10*b + 100*c; }
__declspec(dllexport) uint64_t Integer4(uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{ ++calls; return a + 10*b + 100*c + 1000*d; }
__declspec(dllexport) int32_t Signed32(int32_t a) { ++calls; return a; }
__declspec(dllexport) uint32_t Unsigned32(uint32_t a) { ++calls; return a; }
__declspec(dllexport) unsigned char Boolean(unsigned char a) { ++calls; return a; }
#define FLOATING_EXPORTS(P,T) \
__declspec(dllexport) T P##0(void) { ++calls; return (T)1.25; } \
__declspec(dllexport) T P##1(T a) { ++calls; return a; } \
__declspec(dllexport) T P##2(T a,T b) { ++calls; return a+10*b; } \
__declspec(dllexport) T P##3(T a,T b,T c) { ++calls; return a+10*b+100*c; } \
__declspec(dllexport) T P##4(T a,T b,T c,T d) { ++calls; return a+10*b+100*c+1000*d; }
FLOATING_EXPORTS(Single,float)
FLOATING_EXPORTS(Double,double)
__declspec(dllexport) float IntegerToSingle(uint64_t a) { ++calls; return (float)a + 0.5f; }
__declspec(dllexport) double SingleToDouble(float a) { ++calls; return (double)a + 0.5; }
__declspec(dllexport) uint64_t DoubleToInteger(double a) { ++calls; return (uint64_t)a; }
__declspec(dllexport) void SingleToVoid(float a) { calls += (unsigned)a; }
__declspec(dllexport) void DoubleToVoid(double a) { calls += (unsigned)a; }
__declspec(dllexport) double Mixed4(float a, int32_t b, double c, uint64_t d)
{ ++calls; return (double)a + 10.0 * b + 100.0 * c + 1000.0 * (double)d; }
__declspec(dllexport) float MixedWidths(double a, float b)
{ ++calls; return (float)a + 10.0f * b; }
__declspec(dllexport) void MixedVoid(uint64_t a, double b, float c)
{ calls += (unsigned)a + (unsigned)b * 10 + (unsigned)c * 100; }
__declspec(dllexport) void FaultAfterEffect(void) { ++calls; RaiseException(0xe0424242U, 0, 0, 0); }
#pragma comment(linker, "/export:ForwardedExport=dluma_nonexistent_fixture_module.Unavailable")
#pragma comment(linker, "/export:?Global@@YAXXZ=Void0")
#pragma comment(linker, "/export:?Static@Class@@SAXXZ=Void0")
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{ (void)instance; (void)reason; (void)reserved; return TRUE; }
