"""Start and retry an authored DLUMA chapter in a fresh Developer Tools Player."""
from __future__ import annotations

import argparse
import ctypes
import csv
import io
import os
from ctypes import wintypes
from dataclasses import dataclass
from pathlib import Path
import queue
import subprocess
import threading
import tkinter as tk
from tkinter import filedialog, ttk

try:
    from . import custom_map_save as saves
except ImportError:
    import custom_map_save as saves


@dataclass(frozen=True)
class SessionSpec:
    project: Path
    map_name: str
    player: Path
    loader: Path
    profile: str = "default"
    slot: str = "default"


@dataclass(frozen=True)
class RetryCheck:
    chapter: saves.Chapter
    profile: str
    slot: str


class WindowsPlayer:
    """Find one visible top-level window owned by the exact child process."""
    def __init__(self):
        self.user = ctypes.WinDLL("user32", use_last_error=True)
        self.kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        self.callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
        self.user.EnumWindows.argtypes = [self.callback_type, wintypes.LPARAM]
        self.user.EnumWindows.restype = wintypes.BOOL
        self.user.IsWindowVisible.argtypes = [wintypes.HWND]
        self.user.IsWindowVisible.restype = wintypes.BOOL
        self.user.GetWindow.argtypes = [wintypes.HWND, wintypes.UINT]
        self.user.GetWindow.restype = wintypes.HWND
        self.user.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
        self.user.GetWindowThreadProcessId.restype = wintypes.DWORD
        self.user.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
        self.user.PostMessageW.restype = wintypes.BOOL
        self.kernel.GetProcessId.argtypes = [wintypes.HANDLE]
        self.kernel.GetProcessId.restype = wintypes.DWORD
        self.kernel.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
        self.kernel.QueryFullProcessImageNameW.restype = wintypes.BOOL

    def ensure_available(self, allow_pid=None) -> None:
        executable = Path(os.environ["SystemRoot"]) / "System32" / "tasklist.exe"
        try:
            result = subprocess.run([str(executable), "/FO", "CSV", "/NH"],
                                    capture_output=True, text=True, errors="replace", timeout=8,
                                    creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0), check=True)
        except (OSError, subprocess.SubprocessError) as exc:
            raise OSError("Could not check for other game or Editor sessions.") from exc
        for row in csv.reader(io.StringIO(result.stdout)):
            if len(row) < 2 or row[0].casefold() not in {
                "dyinglightplayer.exe", "dyinglighteditor.exe", "dyinglightgame.exe"
            }:
                continue
            try: pid = int(row[1])
            except ValueError as exc: raise OSError("Could not verify the running game process.") from exc
            if pid != allow_pid:
                raise ValueError("Close the other Dying Light Player, Editor, or game before starting this session.")

    def _close_target(self, process, expected_player: Path) -> int:
        """Observe a unique current window for the unchanged owned process."""
        if process.poll() is not None:
            raise ValueError("The Player started by this window has already exited.")
        handle = wintypes.HANDLE(int(process._handle))
        if self.kernel.GetProcessId(handle) != process.pid:
            raise ValueError("The Player process identity changed; Retry was cancelled.")
        size = wintypes.DWORD(32768)
        image = ctypes.create_unicode_buffer(size.value)
        if not self.kernel.QueryFullProcessImageNameW(handle, 0, image, ctypes.byref(size)):
            raise OSError("Could not verify the Player executable; Retry was cancelled.")
        actual = Path(image.value)
        if actual.name.lower() != "dyinglightplayer.exe" or str(actual).casefold() != str(expected_player).casefold():
            raise ValueError("The running process is not the selected Player; Retry was cancelled.")
        windows = []
        @self.callback_type
        def visit(hwnd, _):
            owner = wintypes.DWORD()
            self.user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
            if owner.value == process.pid and self.user.IsWindowVisible(hwnd) and not self.user.GetWindow(hwnd, 4):
                windows.append(hwnd)
            return True
        if not self.user.EnumWindows(visit, 0):
            raise OSError("Could not inspect Player windows; Retry was cancelled.")
        if len(windows) != 1:
            raise ValueError("Could not identify exactly one visible Player window; Retry was cancelled.")
        owner = wintypes.DWORD()
        if (not self.user.GetWindowThreadProcessId(windows[0], ctypes.byref(owner)) or
                owner.value != process.pid or process.poll() is not None or
                self.kernel.GetProcessId(handle) != process.pid):
            raise ValueError("The Player window changed; Retry was cancelled.")
        return windows[0]

    def check_close_target(self, process, expected_player: Path) -> None:
        self._close_target(process, expected_player)

    def request_close(self, process, expected_player: Path) -> None:
        target = self._close_target(process, expected_player)
        if not self.user.PostMessageW(target, 0x0010, 0, 0):
            raise OSError("Could not request Player to close; Retry was cancelled.")


class Controller:
    def __init__(self, storage=saves, windows=None, timeout=20):
        self.storage = storage
        self.windows = windows
        self.timeout = timeout
        self.launch = None
        self.spec = None

    def start(self, spec: SessionSpec, resume: bool):
        if self.launch and self.launch.process.poll() is None:
            raise ValueError("This window already has a running Player.")
        if self.launch:
            self.launch.cleanup()
            self.launch = None
        project = self.storage.plain_path(spec.project)
        player = self.storage.plain_path(spec.player)
        loader = self.storage.plain_path(spec.loader)
        name = spec.map_name.lower()
        if self.windows is None:
            self.windows = WindowsPlayer()
        self.windows.ensure_available()
        self.storage.map_content(project, name)
        chapter = self.storage.current_chapter(project, name, profile=spec.profile, slot=spec.slot) if resume else None
        accepted = SessionSpec(project, name, player, loader, spec.profile, spec.slot)
        self.launch = self.storage.start(player, loader, project, name, chapter, profile=spec.profile, slot=spec.slot)
        self.spec = accepted
        return chapter

    def check(self, project: Path, map_name: str, profile="default", slot="default"):
        return self.storage.current_chapter(self.storage.plain_path(project), map_name.lower(), profile=profile, slot=slot)

    def _retry_inputs(self):
        owned, spec = self.launch, self.spec
        if not owned or not spec or owned.process.poll() is not None:
            raise ValueError("Retry is available only for the Player started by this window.")
        chapter = self.storage.current_chapter(
            spec.project, spec.map_name, profile=spec.profile, slot=spec.slot)
        if self.windows is None:
            self.windows = WindowsPlayer()
        self.windows.ensure_available(allow_pid=owned.process.pid)
        return owned, spec, chapter

    def check_retry(self) -> RetryCheck:
        """Read the owned bookmark and candidate window, without acting on either."""
        owned, spec, chapter = self._retry_inputs()
        self.windows.check_close_target(owned.process, spec.player)
        return RetryCheck(chapter, spec.profile, spec.slot)

    def retry(self):
        owned, spec, _ = self._retry_inputs()
        self.windows.request_close(owned.process, spec.player)
        try:
            code = owned.process.wait(timeout=self.timeout)
        except subprocess.TimeoutExpired as exc:
            raise ValueError("Player has not exited. No replacement was started; it may still close.") from exc
        owned.cleanup()
        self.launch = None
        if code != 0:
            raise ValueError(f"Player exited with code {code}; the saved chapter was not restarted.")
        chapter = self.storage.current_chapter(spec.project, spec.map_name, profile=spec.profile, slot=spec.slot)
        self.windows.ensure_available()
        self.launch = self.storage.start(spec.player, spec.loader, spec.project, spec.map_name, chapter, profile=spec.profile, slot=spec.slot)
        return chapter


class SessionWindow:
    def __init__(self, root, initial):
        self.root, self.controller = root, Controller()
        self.results = queue.Queue()
        self.busy = False
        root.title("DLUMA custom map")
        root.protocol("WM_DELETE_WINDOW", self.close)
        root.minsize(720, 370)
        frame = ttk.Frame(root, padding=16)
        frame.grid(sticky="nsew")
        root.columnconfigure(0, weight=1); root.rowconfigure(0, weight=1)
        frame.columnconfigure(1, weight=1)
        self.values = {}
        for row, (key, title, kind) in enumerate((
            ("project", "Project folder", "directory"), ("map_name", "Map name", ""),
            ("player", "Developer Tools Player", "file"), ("loader", "DLUMA module", "file"),
            ("profile", "DLUMA save profile", ""), ("slot", "Save slot", ""))):
            ttk.Label(frame, text=title).grid(row=row, column=0, sticky="w", padx=(0, 10), pady=4)
            value = tk.StringVar(value=str(getattr(initial, key) or ""))
            self.values[key] = value
            ttk.Entry(frame, textvariable=value).grid(row=row, column=1, sticky="ew", pady=4)
            if kind:
                ttk.Button(frame, text="Browse…", command=lambda v=value, k=kind: self.browse(v, k)).grid(row=row, column=2, padx=(8, 0))
        ttk.Label(frame, text="Retry opens the saved chapter in a new Player. DLUMA save profiles are separate from game characters.", wraplength=650).grid(row=6, column=0, columnspan=3, sticky="w", pady=(10, 4))
        buttons = ttk.Frame(frame); buttons.grid(row=7, column=0, columnspan=3, sticky="w", pady=6)
        self.actions = [ttk.Button(buttons, text="Start map", command=lambda: self.run("start")),
                        ttk.Button(buttons, text="Check saved chapter", command=lambda: self.run("check")),
                        ttk.Button(buttons, text="Continue saved chapter", command=lambda: self.run("continue")),
                        ttk.Button(buttons, text="Check Retry", command=lambda: self.run("check_retry")),
                        ttk.Button(buttons, text="Retry saved chapter", command=lambda: self.run("retry"))]
        for button in self.actions: button.pack(side="left", padx=(0, 8))
        self.status = tk.StringVar(value="Choose a project and Player to begin.")
        ttk.Label(frame, textvariable=self.status, wraplength=600).grid(row=8, column=0, columnspan=3, sticky="w", pady=8)
        root.after(100, self.poll)

    def close(self):
        if self.busy:
            self.status.set("Wait for the current action to finish before closing this window.")
            return
        self.root.destroy()

    def browse(self, value, kind):
        selected = filedialog.askdirectory(parent=self.root) if kind == "directory" else filedialog.askopenfilename(parent=self.root)
        if selected: value.set(selected)

    def run(self, action):
        if self.busy: return
        self.busy = True
        for button in self.actions: button.state(["disabled"])
        if action == "check_retry":
            self.status.set("Checking the owned Player and its saved chapter. This will not close Player.")
        elif action == "check":
            self.status.set("Checking the selected saved chapter…")
        elif action == "retry":
            self.status.set("Checking the save and closing this Player…")
        else:
            self.status.set("Checking and starting Player…")
        values = {key: val.get().strip() for key, val in self.values.items()}
        def work():
            try:
                if action == "retry": chapter = self.controller.retry()
                elif action == "check_retry": chapter = self.controller.check_retry()
                elif action == "check":
                    if not values["project"] or not values["map_name"]: raise ValueError("Enter a project folder and map name first.")
                    chapter = self.controller.check(Path(values["project"]), values["map_name"], values["profile"], values["slot"])
                else:
                    if not all(values.values()): raise ValueError("Complete all fields first.")
                    chapter = self.controller.start(SessionSpec(Path(values["project"]), values["map_name"], Path(values["player"]), Path(values["loader"]), values["profile"], values["slot"]), action == "continue")
                self.results.put((action, True, chapter))
            except Exception as exc:
                self.results.put((action, False, str(exc)))
        threading.Thread(target=work, daemon=True).start()

    def poll(self):
        try:
            action, ok, result = self.results.get_nowait()
            self.busy = False
            for button in self.actions: button.state(["!disabled"])
            if ok:
                if action == "check":
                    self.status.set(f"Saved chapter: {result.name or result.checkpoint} (save {result.revision}).")
                elif action == "check_retry":
                    chapter = result.chapter
                    self.status.set(
                        f"Saved chapter and owned Player verified: {chapter.name or chapter.checkpoint} "
                        f"(save {chapter.revision}, {result.profile} / {result.slot}). Nothing was closed.")
                else:
                    self.status.set(f"Player started: {result.name or result.checkpoint}." if result else "Player started at the beginning of the map.")
            else: self.status.set(result)
        except queue.Empty:
            pass
        self.root.after(100, self.poll)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", type=Path)
    parser.add_argument("--map", dest="map_name", default="")
    parser.add_argument("--player", type=Path)
    parser.add_argument("--loader", type=Path)
    parser.add_argument("--profile", default="default", help="DLUMA save profile")
    parser.add_argument("--slot", default="default", help="DLUMA save slot")
    args = parser.parse_args()
    root = tk.Tk()
    SessionWindow(root, SessionSpec(args.project, args.map_name, args.player, args.loader, args.profile, args.slot))
    root.mainloop()


if __name__ == "__main__":
    main()

