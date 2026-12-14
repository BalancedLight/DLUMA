"""Compile the exact native sampling block against a controlled resolver.

The portable fixture verifies grouping and commit behavior, not Windows
qualification or a real engine getter. The Windows HUD fake covers the
full resolver when an MSVC build is available.
"""
import os
from pathlib import Path
import subprocess


def test_native_sampling_body(tmp_path):
    root = Path(__file__).resolve().parents[1]
    body = (root / "src/game/dlw_hud_visibility_backend.c").read_text()
    start = body.index("static int dluma_hud_read_timeline_sample(")
    end = body.index("static int dluma_hud_write_animation_speed(", start)
    fixture = r"""
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "game/dlw_hud_visibility_backend.h"

static int fixture_element, visits, reads, visit_status = 1, retire;
static float speed = 0.5f;
static unsigned char playing(void* p) { assert(p == &fixture_element); ++reads; return 0; }
static float ticks(void* p) { assert(p == &fixture_element); ++reads; return 12.5f; }
static float rate(void* p) { assert(p == &fixture_element); ++reads; return speed; }
static struct {
    unsigned char (*animation_playing)(void*);
    float (*animation_tick)(void*);
    float (*animation_speed)(void*);
} g_hud = {playing, ticks, rate};

int dluma_hud_visibility_backend_visit(const char* screen, const char* path,
    const char* required, DlumaHudElementVisitor callback, void* user)
{
    ++visits;
    assert(!strcmp(screen, "HUD.xui") && !strcmp(path, "/Parent/Leaf"));
    assert(!strcmp(required, "IUIElementTimeLine"));
    if (visit_status != 1) return visit_status;
    return callback(user, &fixture_element) && !retire ? 1 : -4;
}
"""
    checks = r"""
int main(void)
{
    DlumaHudTimelineSample value = {1, -1.0f, -1.0f};
    assert(dluma_hud_visibility_backend_sample_timeline("HUD.xui", "/Parent/Leaf", &value) == 1);
    assert(visits == 1 && reads == 3 && value.playing == 0 &&
        value.time == 12.5f && value.speed == 0.5f);
    visit_status = -1;
    assert(dluma_hud_visibility_backend_sample_timeline("HUD.xui", "/Parent/Leaf", &value) == -1);
    assert(visits == 2 && reads == 3 && value.speed == 0.5f);
    visit_status = 1;
    speed = NAN;
    assert(dluma_hud_visibility_backend_sample_timeline("HUD.xui", "/Parent/Leaf", &value) == -4);
    assert(visits == 3 && reads == 6 && value.speed == 0.5f);
    speed = 1.0f; retire = 1;
    assert(dluma_hud_visibility_backend_sample_timeline("HUD.xui", "/Parent/Leaf", &value) == -4);
    assert(visits == 4 && reads == 9 && value.speed == 0.5f);
    g_hud.animation_tick = NULL;
    assert(dluma_hud_visibility_backend_sample_timeline("HUD.xui", "/Parent/Leaf", &value) == -2);
    assert(visits == 4 && reads == 9 && value.speed == 0.5f);
    puts("PASS native timeline grouped read, single visit and commit guard");
}
"""
    source = tmp_path / "snapshot.c"
    exe = tmp_path / ("snapshot.exe" if os.name == "nt" else "snapshot")
    source.write_text(fixture + body[start:end] + checks, encoding="utf-8")
    if os.name == "nt":
        # Windows CI runs pytest from the Visual Studio x64 tools prompt.
        obj = tmp_path / "snapshot.obj"
        command = ["cl.exe", "/nologo", "/TC", "/std:c11", "/O2", "/MT", "/W4", "/WX",
                   f"/I{root / 'src'}", f"/Fo{obj}", f"/Fe{exe}", str(source)]
    else:
        command = [os.environ.get("CC", "cc"), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                   "-Isrc", str(source), "-o", str(exe)]
    subprocess.run(command, cwd=root, check=True)
    subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    from tempfile import TemporaryDirectory

    with TemporaryDirectory() as tmp:
        test_native_sampling_body(Path(tmp))
