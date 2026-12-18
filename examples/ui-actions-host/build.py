from pathlib import Path
import argparse
import os
import shutil
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description="Build the standalone Win32 UI action example.")
parser.add_argument("--output-dir", type=Path, default=root / "build/verification/ui-actions-owned-host")
build = parser.parse_args().output_dir.resolve()
build.mkdir(parents=True, exist_ok=True)
lua = root / "third_party/lua-5.4.8/src"
sources = [str(p) for p in sorted(lua.glob("*.c")) if p.name not in ("lua.c", "luac.c", "onelua.c")]
sources.extend([str(root / "src/dlw_lua54_stdlib.c"), str(root / "examples/ui-actions-host/host.c")])
args = ["cl", "/nologo", "/W3", "/D_CRT_SECURE_NO_WARNINGS",
        "/I" + str(lua), "/I" + str(root / "src"), "/Fe:" + str(build / "ui-actions-host.exe")]
args.extend(sources)
args.extend(["/link", "user32.lib"])
response = build / "compiler.rsp"
response.write_text("\n".join(subprocess.list2cmdline([arg]) for arg in args[1:]) + "\n", encoding="utf-8")
env = {**os.environ, "DLUMA_EXAMPLE_SETUP": str(root / "tools/setup_msvc.bat")}
# Pass cmd's command line directly so the quoted batch path reaches CALL intact.
result = subprocess.run('cmd.exe /d /c call "%DLUMA_EXAMPLE_SETUP%" && cl @compiler.rsp', cwd=build, env=env)
if result.returncode == 0:
    shutil.copy2(root / "examples/ui-actions-host/main.lua", build / "main.lua")
sys.exit(result.returncode)
