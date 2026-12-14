import hashlib
from contextlib import nullcontext
from pathlib import Path
import subprocess

import pytest
from tools import custom_map_save as saves


def sample_record(identity, content, key=b"chapter_2"):
    raw = saves.RECORD.pack(b"DLCPBOOK", 1, 7, identity.encode(), b"arena", b"default",
                            content, key, b"The Crossing")
    return raw + hashlib.sha256(raw).digest()


def test_stage_selection_is_unique_and_preserves_native_order():
    rows = saves.stages(b'!QuestStage( s, s, s )\nQuestStage("chapter_1","Q","First")\r\n'
                        b'QuestStage("chapter_2", "Q","The \\"Crossing\\"") // marker\n')
    assert rows == [("chapter_1", "Q", "First"), ("chapter_2", "Q", 'The "Crossing"')]
    for malformed in (b'!include("other.scr")', b'QuestStage("x","","")',
                      b'QuestStage("x","Q","A")\nQuestStage("x","Other","B")'):
        with pytest.raises(ValueError):
            saves.stages(malformed)


def test_record_refuses_mismatched_scope_content_or_damage():
    content = b"C" * 32
    data = sample_record("project", content)
    assert saves.decode_record(data, "project", "arena", content) == (7, "chapter_2", "The Crossing")
    for bad, identity, name, revision in [(data, "other", "arena", content),
                                           (data, "project", "other", content),
                                           (data, "project", "arena", b"D" * 32),
                                           (data[:-1], "project", "arena", content)]:
        with pytest.raises(ValueError):
            saves.decode_record(bad, identity, name, revision)


def test_status_and_launch_never_modify_the_bookmark(tmp_path, monkeypatch):
    project = tmp_path / "My map"
    level = project / "data/maps/arena/arena.map"
    level.parent.mkdir(parents=True)
    level.write_bytes(b"test geometry")
    quests = project / "data/quests/arena"
    quests.mkdir(parents=True)
    (quests / "arena_invoke.scr").write_text('QuestStage("chapter_1","Q","First")\nQuestStage("chapter_2","Q","Second")\n')
    compiled = quests / "boss_quest.xml"
    compiled.write_bytes(b"<Quests/>")
    monkeypatch.setattr(saves, "local_save_root", lambda: tmp_path / "local/DLUMA/CustomMapSaves")
    identity = saves.project_identity(project)
    content, _ = saves.map_content(project, "arena")
    save = tmp_path / "local/DLUMA/CustomMapSaves" / identity / "arena/default.dlcp"
    save.parent.mkdir(parents=True)
    initial = sample_record(identity, content)
    save.write_bytes(initial)
    chapter = saves.current_chapter(project, "arena")
    assert (chapter.stage_index, chapter.quest, chapter.phase) == (1, "Q", "Second")
    player = tmp_path / "DevTools/DyingLightPlayer.exe"
    confdir = player.parent / "DW/Data"
    confdir.mkdir(parents=True)
    player.touch()
    loader = tmp_path / "Test loader.mod"
    loader.touch()

    def run(cmd, *, executable, cwd, env):
        assert env["DLUMA_CHAPTER_PROFILE"] == "default" and env["DLUMA_CHAPTER_SLOT"] == "default"
        assert executable == str(player) and cwd == player.parent
        conf, = confdir.glob("debugconf_dluma_chapter_*.scr")
        assert conf.name in cmd and f'/mod="{loader}"' in cmd
        script = conf.read_text()
        assert 'AutoStart("arena")' in script and 'AutoInvokeStageNumber(1)' in script
        raise OSError("fake process startup failure")

    monkeypatch.setattr(saves, "launch_slot", nullcontext)
    monkeypatch.setattr(subprocess, "Popen", run)
    with pytest.raises(OSError):
        saves.launch(player, loader, project, "arena", chapter)
    assert not list(confdir.iterdir()) and save.read_bytes() == initial
    compiled.write_bytes(b"<Changed/>")
    with pytest.raises(ValueError, match="definitions changed"):
        saves.current_chapter(project, "arena")
    assert save.read_bytes() == initial
def test_profiles_and_slots_are_separate():
    assert saves.scope_token("Default", "DEFAULT") == "default"
    assert saves.scope_token("Alpha", "QUICK") == "p-alpha.quick"
    assert saves.scope_token("quick", "alpha") != saves.scope_token("alpha", "quick")
    for invalid in ("", "..", "a/b", "x" * 25, "a.b", "\u00dc"):
        with pytest.raises(ValueError):
            saves.scope_token(invalid, "valid")
    with pytest.raises(ValueError, match="identity"):
        saves.decode_record(sample_record("proj", b"C" * 32), "proj", "arena", b"C" * 32,
                            saves.scope_token("guest", "default"))

def test_owner_and_exit_watcher_can_cleanup_the_same_launch(tmp_path):
    from concurrent.futures import ThreadPoolExecutor
    from unittest.mock import Mock

    config = tmp_path / "test_debugconf.scr"
    config.write_bytes(b"owned")
    process = Mock()
    process.poll.return_value = 0
    launch = saves.Launch(process, config, b"owned")
    with ThreadPoolExecutor(max_workers=4) as executor:
        list(executor.map(lambda _: launch.cleanup(), range(12)))
    assert not config.exists()
    config.write_bytes(b"new external file")
    launch.cleanup()
    assert config.read_bytes() == b"new external file"
