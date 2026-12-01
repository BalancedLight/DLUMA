import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def test_combat_coexist_requires_exact_preset_and_silent_native_channel(tmp_path):
    native = (ROOT / "src/game/dlw_music_scr_native.cpp").read_text(encoding="utf-8")
    probe = native[native.index("bool CombatCoexistSafe("):native.index("bool ReadPresetName(")]
    policy_source = (ROOT / "src/game/dlw_music_scr.c").read_text(encoding="utf-8")
    policy = policy_source[policy_source.index("int dluma_music_scr_combat_coexist("):
                           policy_source.index("int32_t dluma_music_scr_output_type(")]
    harness = tmp_path / "coexist.cpp"
    harness.write_text(r'''
#include <cassert>
#include <cstdint>
#include <cstring>
struct Binding { const void* manager; const void* stock; };
static Binding bindings[2];
static unsigned char fixture_manager[192], fixture_preset[1040], fixture_other[1040], fixture_background[112];
static bool in_range(const void* p, unsigned int n, const void* base, size_t size) {
 auto a=reinterpret_cast<uintptr_t>(p), b=reinterpret_cast<uintptr_t>(base);
 return a>=b && a-b<=size && n<=size-(a-b);
}
static int Read(const void* p,void* out,unsigned int n) {
 if(!in_range(p,n,fixture_manager,sizeof(fixture_manager)) && !in_range(p,n,fixture_preset,sizeof(fixture_preset)) &&
    !in_range(p,n,fixture_other,sizeof(fixture_other)) && !in_range(p,n,fixture_background,sizeof(fixture_background))) return 0;
 std::memcpy(out,p,n);return 1;
}
template<class T> static void put(unsigned char* p, size_t off, T value) { std::memcpy(p+off,&value,sizeof(value)); }
''' + policy + probe + r'''
int main() {
 void* p=fixture_preset;void* bg=fixture_background;
 put(fixture_manager,176,p);put(fixture_manager,64,bg);bindings[0]={fixture_manager,fixture_preset};
 assert(CombatCoexistSafe(fixture_manager,fixture_preset));
 assert(!CombatCoexistSafe(fixture_manager,fixture_other));
 put(fixture_manager,176,static_cast<void*>(fixture_other));assert(!CombatCoexistSafe(fixture_manager,fixture_preset));put(fixture_manager,176,p);
 put(fixture_preset,728,1U);assert(!CombatCoexistSafe(fixture_manager,fixture_preset));put(fixture_preset,728,0U);
 put(fixture_preset,1033,static_cast<unsigned char>(1));assert(!CombatCoexistSafe(fixture_manager,fixture_preset));put(fixture_preset,1033,static_cast<unsigned char>(0));
 put(fixture_background,80,23);assert(!CombatCoexistSafe(fixture_manager,fixture_preset));put(fixture_background,80,0);
 put(fixture_background,96,0.5f);assert(!CombatCoexistSafe(fixture_manager,fixture_preset));put(fixture_background,96,0.0f);
 put(fixture_manager,64,static_cast<void*>(nullptr));assert(!CombatCoexistSafe(fixture_manager,fixture_preset));
 put(fixture_manager,64,bg);bindings[0]={nullptr,nullptr};assert(!CombatCoexistSafe(fixture_manager,fixture_preset));
 return 0;
}
''', encoding="utf-8")
    command = tmp_path / "test.cmd"
    command.write_text(
        '@echo off\n'
        f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
        f'cl /nologo /std:c++17 /EHsc /W4 /WX "{harness}" /Fe:coexist.exe || exit /b 1\n'
        'coexist.exe\n', encoding="utf-8")
    subprocess.run(["cmd.exe", "/d", "/c", str(command)], cwd=tmp_path, check=True)


def test_combat_reservation_waits_for_stock_selector_and_preserves_choice(tmp_path):
    native = (ROOT / "src/game/dlw_music_scr_native.cpp").read_text(encoding="utf-8")
    probe = native[native.index("bool CombatCoexistSafe("):native.index("bool ReadPresetName(")]
    choose = native[native.index("int32_t __fastcall ChooseTrack("):native.index("void* __fastcall MusicDebugText(")]
    allowed = native[native.index("int dluma_music_scr_native_allows_playback("):
                     native.index("void dluma_music_scr_native_stock_status(")]
    reserve = native[native.index("int dluma_music_scr_native_reserve_ambient("):
                     native.index("int dluma_music_scr_native_has_presets(")]
    core = (ROOT / "src/game/dlw_music_scr.c").read_text(encoding="utf-8")
    policies = core[core.index("static const char* ambient_name("):
                    core.index("static int append_stock_report(")]
    harness = tmp_path / "reservation.cpp"
    harness.write_text(r'''
#include <cassert>
#include <cstdint>
#include <cstring>
struct Binding { const void* manager; const void* stock; };
struct Callback { ~Callback() {} };
static Binding bindings[1];
static unsigned char fixture_manager[192], fixture_preset[1040], fixture_background[112];
static void* lock; static bool reading=true;
static const void *choice_manager, *ambient_requested_manager, *ambient_requested_preset, *ambient_held_manager;
static int32_t choice=-1, forced_choice=-1;
static uint32_t ambient_request_revision, ambient_held_revision;
static bool ambient_combat_coexisting;
static constexpr unsigned int forced_type_offset=88;
static void AcquireSRWLockExclusive(void**) {} static void ReleaseSRWLockExclusive(void**) {}
static void AcquireSRWLockShared(void**) {} static void ReleaseSRWLockShared(void**) {}
static void dluma_log_pair(const char*,const char*,const char*) {}
static int dluma_music_scr_native_has_presets() { return 1; }
static bool in_range(const void* p,unsigned int n,const void* base,size_t size) {
 auto a=reinterpret_cast<uintptr_t>(p),b=reinterpret_cast<uintptr_t>(base);
 return a>=b && a-b<=size && n<=size-(a-b);
}
static int Read(const void* p,void* out,unsigned int n) {
 if(!in_range(p,n,fixture_manager,sizeof(fixture_manager)) && !in_range(p,n,fixture_preset,sizeof(fixture_preset)) &&
    !in_range(p,n,fixture_background,sizeof(fixture_background))) return 0;
 std::memcpy(out,p,n);return 1;
}
template<class T> static void put(unsigned char* p,size_t off,T v) { std::memcpy(p+off,&v,sizeof(v)); }
static int32_t __fastcall choose_original(const void*,void*) { return 14; }
''' + policies + probe + choose + allowed + reserve + r'''
int main() {
 void* p=fixture_preset;void* bg=fixture_background;
 put(fixture_manager,176,p);put(fixture_manager,64,bg);put(fixture_manager,88,-1);
 bindings[0]={fixture_manager,fixture_preset};
 assert(ChooseTrack(fixture_manager,nullptr)==14);
 assert(dluma_music_scr_native_allows_playback(fixture_manager,fixture_preset));
 assert(!dluma_music_scr_native_reserve_ambient(fixture_manager,fixture_preset,1));
 assert(ChooseTrack(fixture_manager,nullptr)==14);
 assert(dluma_music_scr_native_reserve_ambient(fixture_manager,fixture_preset,1));
 assert(ambient_combat_coexisting);
 put(fixture_background,80,23);
 assert(!dluma_music_scr_native_allows_playback(fixture_manager,fixture_preset));
 assert(ChooseTrack(fixture_manager,nullptr)==14);
 assert(!dluma_music_scr_native_reserve_ambient(fixture_manager,fixture_preset,1));
 put(fixture_background,80,0);put(fixture_manager,88,14);
 assert(ChooseTrack(fixture_manager,nullptr)==14);
 assert(!dluma_music_scr_native_allows_playback(fixture_manager,fixture_preset));
 assert(!dluma_music_scr_native_reserve_ambient(fixture_manager,fixture_preset,1));
 return 0;
}
''', encoding="utf-8")
    command = tmp_path / "test.cmd"
    command.write_text(
        '@echo off\n'
        f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
        f'cl /nologo /std:c++17 /EHsc /W4 /WX "{harness}" /Fe:reservation.exe || exit /b 1\n'
        'reservation.exe\n', encoding="utf-8")
    subprocess.run(["cmd.exe", "/d", "/c", str(command)], cwd=tmp_path, check=True)
