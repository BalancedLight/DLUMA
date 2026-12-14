"""Exercise real Retry control on fake storage/process/window boundaries."""
import unittest
import queue
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock

from tools import custom_map_save as saves
from tools import custom_map_session as ui


class RetryCheckTests(unittest.TestCase):
    def setUp(self):
        self.spec = ui.SessionSpec(Path("project"), "arena", Path("DyingLightPlayer.exe"),
                                   Path("DLUMA.mod"), "my-profile", "two")
        self.process = Mock(pid=42)
        self.process.poll.return_value = None
        self.launch = Mock(process=self.process)
        self.chapter = saves.Chapter("bridge", "The Bridge", 7, 1, "Quest", "BridgeEntry")
        self.storage = Mock(spec=saves)
        self.storage.current_chapter.return_value = self.chapter
        self.windows = Mock(spec=ui.WindowsPlayer)
        self.controller = ui.Controller(storage=self.storage, windows=self.windows)
        self.controller.spec = self.spec
        self.controller.launch = self.launch

    def assert_read_only(self):
        self.windows.request_close.assert_not_called()
        self.storage.start.assert_not_called()
        self.process.wait.assert_not_called()
        self.launch.cleanup.assert_not_called()
        self.assertIs(self.controller.launch, self.launch)
        self.assertIs(self.controller.spec, self.spec)

    def test_check_reads_owned_slot_and_process_identity_without_signalling(self):
        result = self.controller.check_retry()
        self.assertEqual((result.chapter, result.profile, result.slot),
                         (self.chapter, "my-profile", "two"))
        self.storage.current_chapter.assert_called_once_with(
            self.spec.project, "arena", profile="my-profile", slot="two")
        self.windows.ensure_available.assert_called_once_with(allow_pid=42)
        self.windows.check_close_target.assert_called_once_with(self.process, self.spec.player)
        self.assert_read_only()

    def test_exit_cannot_reuse_former_ownership(self):
        self.process.poll.return_value = 0
        with self.assertRaisesRegex(ValueError, "started by this window"):
            self.controller.check_retry()
        self.storage.current_chapter.assert_not_called()
        self.windows.ensure_available.assert_not_called()
        self.assert_read_only()

    def test_missing_save_does_not_probe_window(self):
        self.storage.current_chapter.side_effect = ValueError("No saved chapter")
        with self.assertRaisesRegex(ValueError, "No saved chapter"):
            self.controller.check_retry()
        self.windows.check_close_target.assert_not_called()
        self.assert_read_only()

    def test_foreign_session_does_not_probe_window(self):
        self.windows.ensure_available.side_effect = ValueError("another Editor")
        with self.assertRaisesRegex(ValueError, "another Editor"):
            self.controller.check_retry()
        self.windows.check_close_target.assert_not_called()
        self.assert_read_only()

    def test_wrong_or_ambiguous_window_does_not_pass(self):
        self.windows.check_close_target.side_effect = ValueError("no unique Player window")
        with self.assertRaisesRegex(ValueError, "no unique Player window"):
            self.controller.check_retry()
        self.assert_read_only()

    def test_actual_retry_revalidates_save_even_after_a_good_check(self):
        self.controller.check_retry()
        self.storage.current_chapter.side_effect = ValueError("save changed")
        with self.assertRaisesRegex(ValueError, "save changed"):
            self.controller.retry()
        self.assert_read_only()

    def test_window_reports_profile_slot_not_just_a_save_exists(self):
        window = ui.SessionWindow.__new__(ui.SessionWindow)
        window.busy = True
        window.results = queue.Queue()
        window.actions = []
        window.status = Mock()
        window.root = Mock()
        result = self.controller.check_retry()
        window.results.put(("check_retry", True, result))
        window.poll()
        shown, = window.status.set.call_args.args
        self.assertIn("The Bridge", shown)
        self.assertIn("my-profile / two", shown)
        self.assertIn("Nothing was closed", shown)
        self.assert_read_only()


def selector(path, windows):
    win = ui.WindowsPlayer.__new__(ui.WindowsPlayer)
    win.callback_type = lambda callback: callback
    win.kernel = Mock()
    win.kernel.GetProcessId.return_value = 42

    def image(_handle, _flags, buffer, _size):
        buffer.value = str(path)
        return 1

    win.kernel.QueryFullProcessImageNameW.side_effect = image
    win.user = Mock()
    win.user.IsWindowVisible.return_value = 1
    win.user.GetWindow.return_value = 0

    def enumerate_windows(callback, arg):
        for hwnd in windows:
            callback(hwnd, arg)
        return 1

    def owner(hwnd, output):
        output._obj.value = windows[hwnd]
        return 7

    win.user.EnumWindows.side_effect = enumerate_windows
    win.user.GetWindowThreadProcessId.side_effect = owner
    return win


class WindowsSelectorTests(unittest.TestCase):
    def test_dry_run_and_close_share_the_same_unique_window_check(self):
        path = Path("C:/Tools/DyingLightPlayer.exe")
        proc = SimpleNamespace(pid=42, _handle=123, poll=lambda: None)
        win = selector(path, {5: 42, 8: 99})
        win.check_close_target(proc, path)
        win.user.PostMessageW.assert_not_called()
        win.request_close(proc, path)
        win.user.PostMessageW.assert_called_once_with(5, 0x0010, 0, 0)

    def test_window_change_invalidates_both_checks(self):
        path = Path("C:/Tools/DyingLightPlayer.exe")
        proc = SimpleNamespace(pid=42, _handle=123, poll=lambda: None)
        for win in (selector(path, {5: 42, 6: 42}),
                    selector(path, {5: 99}),
                    selector(Path("C:/Other/DyingLightPlayer.exe"), {5: 42})):
            with self.subTest(win=win):
                with self.assertRaises(ValueError):
                    win.check_close_target(proc, path)
                with self.assertRaises(ValueError):
                    win.request_close(proc, path)
                win.user.PostMessageW.assert_not_called()
