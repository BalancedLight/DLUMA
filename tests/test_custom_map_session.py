from pathlib import Path
from types import SimpleNamespace
import subprocess
import pytest
from tools import custom_map_session as ui

SPEC = ui.SessionSpec(Path("project"), "Arena", Path("DyingLightPlayer.exe"), Path("DLUMA.mod"))

class Process:
    def __init__(self, pid=42): self.pid, self.code = pid, None
    def poll(self): return self.code
    def wait(self, timeout):
        if self.code is None: raise subprocess.TimeoutExpired("Player", timeout)
        return self.code

class Launch:
    def __init__(self, pid): self.process = Process(pid); self.cleaned = 0
    def cleanup(self): self.cleaned += 1

class Storage:
    def __init__(self): self.events = []; self.records = [SimpleNamespace(name="Chapter", checkpoint="one", revision=1)]
    def plain_path(self, path): return path
    def map_content(self, project, name): self.events.append(("map", project, name)); return None
    def current_chapter(self, project, name, profile="default", slot="default"):
        self.events.append(("read", project, name, profile, slot))
        item = self.records.pop(0) if len(self.records) > 1 else self.records[0]
        if isinstance(item, Exception): raise item
        return item
    def start(self, player, loader, project, name, chapter, profile="default", slot="default"):
        self.events.append(("start", chapter, profile, slot)); return Launch(42 + sum(x[0] == "start" for x in self.events))

class Windows:
    def __init__(self): self.events=[]; self.error=None; self.exit_code=0
    def ensure_available(self, allow_pid=None):
        self.events.append(("check", allow_pid))
        if self.error: raise self.error
    def request_close(self, process, player):
        self.events.append(("close", process.pid, player))
        if self.exit_code is not None: process.code = self.exit_code


def setup():
    storage, windows = Storage(), Windows()
    return ui.Controller(storage, windows, timeout=0.01), storage, windows


def test_start_and_continue_use_shared_validation_and_launcher():
    c, s, w = setup()
    assert c.start(SPEC, False) is None
    assert s.events == [("map", Path("project"), "arena"), ("start", None, "default", "default")]
    assert w.events == [("check", None)]
    with pytest.raises(ValueError): c.start(SPEC, True)
    assert c.launch.process.poll() is None


def test_retry_validates_before_close_and_again_after_normal_exit():
    c, s, w = setup(); c.start(SPEC, False); old = c.launch
    later = SimpleNamespace(name="Updated", checkpoint="two", revision=2)
    s.records = [s.records[0], later]
    result = c.retry()
    assert result is later
    assert old.cleaned == 1 and c.launch.process.pid != old.process.pid
    assert w.events == [("check", None), ("check", old.process.pid),
                        ("close", old.process.pid, Path("DyingLightPlayer.exe")), ("check", None)]
    assert [x[0] for x in s.events] == ["map", "start", "read", "read", "start"]


def test_invalid_save_and_foreign_session_never_signal_player():
    c, s, w = setup(); c.start(SPEC, False); old = c.launch
    s.records = [ValueError("changed")]
    with pytest.raises(ValueError, match="changed"): c.retry()
    assert not any(x[0] == "close" for x in w.events) and old.process.poll() is None
    s.records = [SimpleNamespace(name="Good", checkpoint="a")]
    w.error = ValueError("foreign Editor")
    with pytest.raises(ValueError, match="foreign"): c.retry()
    assert not any(x[0] == "close" for x in w.events) and old.process.poll() is None


def test_timeout_never_kills_or_starts_replacement():
    c, s, w = setup(); c.start(SPEC, False); old = c.launch
    w.exit_code = None
    with pytest.raises(ValueError, match="not exited"): c.retry()
    assert c.launch is old and old.process.poll() is None and old.cleaned == 0
    assert sum(x[0] == "start" for x in s.events) == 1


def test_abnormal_exit_and_changed_save_do_not_launch():
    c, s, w = setup(); c.start(SPEC, False); w.exit_code = 7
    with pytest.raises(ValueError, match="code 7"): c.retry()
    assert c.launch is None and sum(x[0] == "start" for x in s.events) == 1
    c, s, w = setup(); c.start(SPEC, False)
    s.records = [s.records[0], ValueError("save changed during shutdown")]
    with pytest.raises(ValueError, match="changed"): c.retry()
    assert c.launch is None and sum(x[0] == "start" for x in s.events) == 1


def test_retry_refuses_an_unowned_or_already_exited_process():
    c, s, w = setup()
    with pytest.raises(ValueError, match="only"): c.retry()
    c.start(SPEC, False); c.launch.process.code = 0
    with pytest.raises(ValueError, match="only"): c.retry()
    assert not any(x[0] == "close" for x in w.events)


def test_closing_window_never_signals_player_and_waits_during_action():
    window = ui.SessionWindow.__new__(ui.SessionWindow)
    window.busy = True
    class Status:
        def set(self, text): self.text = text
    class Root:
        def __init__(self): self.destroyed = False
        def destroy(self): self.destroyed = True
    window.status, window.root = Status(), Root()
    window.close()
    assert not window.root.destroyed and "Wait" in window.status.text
    window.busy = False; window.close()
    assert window.root.destroyed


def test_tasklist_guard_rejects_foreign_player_and_editor(monkeypatch):
    win = ui.WindowsPlayer.__new__(ui.WindowsPlayer)
    monkeypatch.setenv("SystemRoot", "C:/Windows")
    monkeypatch.setattr(ui.subprocess, "run", lambda *a, **kw: SimpleNamespace(stdout='"DyingLightPlayer.exe","42","Console","1","1 K"\n"DyingLightEditor.exe","99","Console","1","2 K"\n'))
    with pytest.raises(ValueError, match="other"): win.ensure_available(allow_pid=42)
    monkeypatch.setattr(ui.subprocess, "run", lambda *a, **kw: SimpleNamespace(stdout='"DyingLightPlayer.exe","42","Console","1","1 K"\n'))
    win.ensure_available(allow_pid=42)
    with pytest.raises(ValueError, match="other"): win.ensure_available()

class FakeKernel:
    def __init__(self, path, pid=42): self.path, self.pid = str(path), pid
    def GetProcessId(self, handle): return self.pid
    def QueryFullProcessImageNameW(self, handle, flags, buf, size): buf.value = self.path; return 1

class FakeUser:
    def __init__(self, windows): self.windows, self.posted = windows, []
    def EnumWindows(self, callback, arg):
        for hwnd, pid in self.windows: callback(hwnd, arg)
        return 1
    def GetWindowThreadProcessId(self, hwnd, out):
        for w, pid in self.windows:
            if w == hwnd: out._obj.value = pid; return 1
        return 0
    def IsWindowVisible(self, hwnd): return 1
    def GetWindow(self, hwnd, kind): return 0
    def PostMessageW(self, hwnd, msg, wp, lp): self.posted.append((hwnd,msg)); return 1


def make_win(path, windows, pid=42):
    win = ui.WindowsPlayer.__new__(ui.WindowsPlayer)
    win.kernel = FakeKernel(path, pid)
    win.user = FakeUser(windows)
    win.callback_type = lambda f: f
    return win


def test_only_exact_child_executable_and_unique_owned_window_receive_close():
    path = Path("C:/Tools/DyingLightPlayer.exe")
    proc = Process(); proc._handle = 123
    win = make_win(path, [(10,42),(20,999)])
    win.request_close(proc, path)
    assert win.user.posted == [(10,0x10)]
    for wrong in [make_win(path, [(10,42),(11,42)]),
                  make_win(path, [(10,999)]),
                  make_win(path, [(10,42)], pid=43),
                  make_win(Path("C:/Other/DyingLightPlayer.exe"), [(10,42)])]:
        with pytest.raises(ValueError): wrong.request_close(proc, path)
        assert wrong.user.posted == []


def test_check_saved_chapter_only_reads_and_never_signals():
    c, s, w = setup()
    chapter = c.check(Path("project"), "ARENA")
    assert chapter.revision == 1 and s.events == [("read", Path("project"), "arena", "default", "default")]
    assert w.events == [] and c.launch is None
    s.records = [ValueError("No saved chapter")]
    with pytest.raises(ValueError, match="No saved"): c.check(Path("project"), "arena")
    assert w.events == []


def test_retry_and_check_preserve_exact_profile_and_slot():
    c, s, w = setup()
    chosen = ui.SessionSpec(SPEC.project, SPEC.map_name, SPEC.player, SPEC.loader, "alice", "second")
    c.start(chosen, False)
    assert s.events[-1] == ("start", None, "alice", "second")
    c.retry()
    reads = [x for x in s.events if x[0] == "read"]
    assert len(reads) == 2 and all(x[-2:] == ("alice", "second") for x in reads)
    assert s.events[-1][-2:] == ("alice", "second")
    c.check(Path("project"), "arena", "bob", "first")
    assert s.events[-1][-2:] == ("bob", "first")
    assert c.spec.profile == "alice" and c.spec.slot == "second"
