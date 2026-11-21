import os
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_worker_real_files(tmp_path: Path) -> None:
    local = tmp_path / "local"
    project = tmp_path / "project"
    local.mkdir()
    quest_dir = project / "data" / "quests" / "map"
    quest_dir.mkdir(parents=True)
    (quest_dir / "sample_quest.xml").write_text("<quest/>\n", encoding="utf-8")
    (quest_dir / "sample.pxsl").write_text("quest\n", encoding="utf-8")
    (quest_dir / "sample.dlumaq.json").write_text("{}\n", encoding="utf-8")
    exe = tmp_path / "chapter_writer.exe"
    script = tmp_path / "compile.cmd"
    script.write_text(
        '@echo off\ncall tools\\setup_msvc.bat\nif errorlevel 1 exit /b 1\n'
        f'cl.exe /nologo /TC /MT /W4 /WX /D_CRT_SECURE_NO_WARNINGS /DDLUMA_CHAPTER_WRITER_TEST_ROOT /Fe"{exe}" '
        f'/Fo"{tmp_path}/" tests\\chapter_writer_harness.c '
        'src\\game\\dlw_chapter_writer.c src\\game\\dlw_checkpoint_store.c '
        'src\\core\\dlw_chapter_core.c src\\core\\dlw_json_reader.c src\\dlw_sha256.c\n'
        'exit /b %errorlevel%\n', encoding="utf-8",
    )
    build = subprocess.run(["cmd.exe", "/d", "/c", str(script)], cwd=ROOT,
                           capture_output=True, text=True, timeout=90)
    assert build.returncode == 0, build.stdout + build.stderr
    env = os.environ.copy()
    env.pop("DLUMA_CHAPTER_PROFILE", None)
    env.pop("DLUMA_CHAPTER_SLOT", None)
    run = subprocess.run([str(exe), str(local), str(project)],
                         capture_output=True, text=True, timeout=30, env=env)
    assert run.returncode == 0, run.stdout + run.stderr
    assert "PASS: chapter writer" in run.stdout
    redirected = tmp_path / "redirected"
    outside = tmp_path / "outside"
    redirected.mkdir()
    outside.mkdir()
    try:
        os.symlink(outside, redirected / "DLUMA", target_is_directory=True)
    except OSError:
        pass  # Symlink creation is not granted on every Windows host.
    else:
        blocked = subprocess.run([str(exe), str(redirected), str(project), "blocked"],
                                 capture_output=True, text=True, timeout=30, env=env)
        assert blocked.returncode == 0, blocked.stdout + blocked.stderr
        assert "PASS: unsafe directory rejected" in blocked.stdout
        assert list(outside.iterdir()) == []
    profiled = tmp_path / "profiled"
    profiled.mkdir()
    profile_env = dict(env, DLUMA_CHAPTER_PROFILE="ALT", DLUMA_CHAPTER_SLOT="Slot_2")
    run = subprocess.run([str(exe), str(profiled), str(project), "profile"],
                         capture_output=True, text=True, timeout=30, env=profile_env)
    assert run.returncode == 0, run.stdout + run.stderr
    assert "PASS: chapter writer" in run.stdout
    for bad in ("../bad", "x" * 25):
        bad_env = dict(env, DLUMA_CHAPTER_PROFILE=bad)
        run = subprocess.run([str(exe), str(profiled), str(project), "invalid"],
                             capture_output=True, text=True, timeout=30, env=bad_env)
        assert run.returncode == 0, run.stdout + run.stderr
        assert "PASS: invalid profile rejected" in run.stdout
