"""Inspect or resume a DLUMA custom-map chapter, independently of Steam campaign saves."""
from __future__ import annotations

import argparse
import ctypes
import csv
from contextlib import contextmanager
from ctypes import wintypes
from dataclasses import dataclass, field
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import sys
import threading
import time
import uuid
import xml.etree.ElementTree as ET
from typing import Callable


SAFE_MAP = re.compile(r"[a-z0-9_-]{1,64}", re.ASCII)
SAFE_XML = re.compile(r"[a-z0-9_.-]+_quest\.xml", re.ASCII)
QUOTED = r'"((?:[^"\\\x00-\x1f\x7f]|\\["\\])*)"'
STAGE = re.compile(r"QuestStage\s*\(\s*" + QUOTED + r"\s*,\s*" + QUOTED + r"\s*,\s*" + QUOTED + r"\s*\)\s*(?://.*)?")
DECLARATION = re.compile(r"!QuestStage\s*\(\s*s\s*,\s*s\s*,\s*s\s*\)\s*(?://.*)?")
RECORD = struct.Struct("<8sIQ129s129s65s32s129s129s")
MAP_BYTES_LIMIT = 16 * 1024 * 1024


@dataclass(frozen=True)
class Chapter:
    checkpoint: str
    name: str
    revision: int
    stage_index: int
    quest: str
    phase: str


def bounded_read(path: Path, limit: int) -> bytes:
    with path.open("rb") as stream:
        data = stream.read(limit + 1)
    if len(data) > limit:
        raise ValueError(f"File exceeds its size limit: {path.name}")
    return data


def plain_path(path: Path) -> Path:
    path = Path(os.path.abspath(path))
    for part in (*reversed(path.parents), path):
        info = part.lstat()
        if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & 0x400:
            raise ValueError(f"Reparse points are unsupported here: {part}")
    return path


def fields_hash(schema: str, fields: list[str]) -> bytes:
    def field(text: str) -> bytes:
        data = text.encode("utf-8")
        return struct.pack(">I", len(data)) + data

    digest = hashlib.sha256(field(schema))
    digest.update(struct.pack(">I", len(fields)))
    for value in fields:
        digest.update(field(value))
    return digest.digest()


def project_identity(project: Path) -> str:
    if os.name != "nt":
        raise ValueError("A Windows Player installation is required")
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    create = kernel.CreateFileW
    create.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p,
                       wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    create.restype = wintypes.HANDLE
    final = kernel.GetFinalPathNameByHandleW
    final.argtypes = [wintypes.HANDLE, wintypes.LPWSTR, wintypes.DWORD, wintypes.DWORD]
    final.restype = wintypes.DWORD
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    handle = create(str(plain_path(project)), 0, 7, None, 3, 0x02000000, None)
    if handle == wintypes.HANDLE(-1).value:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        buffer = ctypes.create_unicode_buffer(32768)
        length = final(handle, buffer, len(buffer), 0)
        if not 0 < length < len(buffer):
            raise OSError("Could not resolve the project directory identity")
    finally:
        kernel.CloseHandle(handle)
    normalized = buffer.value.replace("\\", "/").translate(str.maketrans("ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz"))
    return fields_hash("DLW_MOD_SOURCE_PATH_V1", [normalized]).hex()


def stages(raw: bytes) -> list[tuple[str, str, str]]:
    text = raw.decode("utf-8-sig")
    rows = []
    keys = set()
    for line in text.split("\n"):
        line = line.strip(" \t\r")
        if not line or line.startswith("//") or DECLARATION.fullmatch(line):
            continue
        row = STAGE.fullmatch(line)
        if not row:
            raise ValueError("Unsupported or malformed _invoke.scr; refusing to guess a stage number")
        key, quest, phase = (json.loads('"' + group + '"') for group in row.groups())
        if any(not value or len(value.encode("utf-8")) > 128 for value in (key, quest, phase)):
            raise ValueError("A chapter stage has an empty or oversized name")
        if key in keys or len(rows) >= 256:
            raise ValueError("Ambiguous or excessive chapter stages")
        rows.append((key, quest, phase))
        keys.add(key)
    if not rows:
        raise ValueError("No chapter stages are defined")
    return rows


def _map_content(
    project: Path, name: str, visit_quest: Callable[[Path, bytes], None] | None = None
) -> tuple[bytes, list[tuple[str, str, str]]]:
    if not SAFE_MAP.fullmatch(name):
        raise ValueError("Invalid map name")
    plain_path(project / "data" / "maps" / name / (name + ".map"))
    directory = plain_path(project / "data" / "quests" / name)
    invoke = bounded_read(plain_path(directory / (name + "_invoke.scr")), 1024 * 1024)
    fields = [hashlib.sha256(invoke).hexdigest()]
    files = sorted(directory.glob("*_quest.xml"), key=lambda path: path.name.lower())
    if not 1 <= len(files) <= 128:
        raise ValueError("Expected one to 128 compiled quests")
    names = set()
    remaining = 64 * 1024 * 1024 - len(invoke)
    for path in files:
        filename = path.name.lower()
        if len(filename) > 128 or not path.name.isascii() or not SAFE_XML.fullmatch(filename) or filename in names:
            raise ValueError("Unsupported or ambiguous compiled quest filename")
        names.add(filename)
        data = bounded_read(plain_path(path), min(remaining, MAP_BYTES_LIMIT))
        remaining -= len(data)
        fields.extend((filename, hashlib.sha256(data).hexdigest()))
        if visit_quest is not None:
            visit_quest(path, data)
    return fields_hash("DLUMA_CHAPTER_CONTENT_V1", fields), stages(invoke)


def map_content(project: Path, name: str) -> tuple[bytes, list[tuple[str, str, str]]]:
    return _map_content(project, name)


@dataclass(frozen=True)
class ChapterPreflightRow:
    stage_index: int
    checkpoint: str
    quest: str
    entry_phase: str
    save_phases: tuple[str, ...]


def _chapter_arguments(arguments: dict) -> str:
    def valid_text(value, *, empty: bool) -> bool:
        return (isinstance(value, str) and (empty or bool(value))
                and len(value.encode("utf-8")) <= 128
                and not any(ord(c) < 32 or ord(c) == 127 for c in value))

    if (arguments.keys() - {"checkpoint", "chapter"}
            or not valid_text(arguments.get("checkpoint"), empty=False)
            or not valid_text(arguments.get("chapter", ""), empty=True)):
        raise ValueError("invalid checkpoint arguments: use checkpoint and optional chapter text")
    return arguments["checkpoint"]


def preflight_chapters(project: Path, name: str) -> list[ChapterPreflightRow]:
    """Check authored bookmark-to-entry interop without accessing saves or Player."""
    if __package__:
        from . import dluma_quest_phase_authoring as authoring
    else:
        import dluma_quest_phase_authoring as authoring

    project = plain_path(project)
    quests: dict[str, list[dict[str, int]]] = {}
    markers: list[tuple[str, str, str]] = []
    paired: set[Path] = set()

    def visit(path: Path, data: bytes) -> None:
        sidecar = authoring.sidecar_path_for(path)
        if os.path.lexists(sidecar):
            paired.add(sidecar)
            try:
                document = authoring.validate_sidecar(
                    sidecar_path=sidecar, output_path=path, project_root=project)
            except (OSError, ValueError) as exc:
                raise ValueError(f"{sidecar.name}: {exc}") from exc
            if hashlib.sha256(data).hexdigest() != document["output"]["sha256"].lower():
                raise ValueError(f"{path.name}: compiled XML changed during preflight")
            directives = []
            routes = []
            for binding in document["bindings"]:
                if (binding["runtime_kind"], binding["provider_mod"], binding["handler"]) != (
                        "mod", "dluma.chapters", "save"):
                    continue
                arguments = binding["arguments"]
                key = _chapter_arguments(arguments)
                directives.append(authoring.Directive(
                    binding["source_line"], "mod", binding["phase"], "dluma.chapters", "save",
                    binding["contract_id"], arguments, b"", binding["wait"], binding["completion"]))
                routes.append((key, binding["quest"], binding["phase"]))
            for (_, found_quest), (_, declared_quest, phase) in zip(
                    authoring.match_directives_to_xml(directives, data) if directives else (),
                    routes, strict=True):
                if found_quest != declared_quest:
                    raise ValueError(f"{path.name}: save phase {phase!r} is bound to the wrong quest")
            markers.extend(routes)
        try:
            xml = ET.fromstring(data)
        except ET.ParseError as exc:
            raise ValueError(f"{path.name}: malformed compiled quest XML: {exc}") from exc
        for quest in xml.iter("Quest"):
            qid = quest.get("name")
            if not qid:
                continue
            phases: dict[str, int] = {}
            for phase in quest.iter("Phase"):
                pid = phase.get("name")
                if pid:
                    phases[pid] = phases.get(pid, 0) + 1
            quests.setdefault(qid, []).append(phases)

    _, rows = _map_content(project, name, visit)
    directory = project / "data" / "quests" / name
    for path in sorted(directory.glob("*_quest.dlumaq.json")):
        if path not in paired:
            raise ValueError(f"{path.name}: no matching compiled quest XML")
    by_key = {key: (quest, phase) for key, quest, phase in rows}
    for key, (quest, phase) in by_key.items():
        candidates = quests.get(quest, [])
        if len(candidates) != 1 or candidates[0].get(phase, 0) != 1:
            raise ValueError(f"QuestStage {key!r}: restart phase {quest}/{phase} must resolve exactly once")
    reached: dict[str, list[str]] = {}
    for key, quest, phase in markers:
        # The runtime observes a quest/phase identity, not a file offset.
        candidates = quests.get(quest, [])
        if len(candidates) != 1 or candidates[0].get(phase, 0) != 1:
            raise ValueError(f"{quest}/{phase}: save marker must resolve exactly once")
        entry = by_key.get(key)
        if entry is None:
            raise ValueError(f"{quest}/{phase}: {key!r} has no matching QuestStage")
        if entry[0] != quest:
            raise ValueError(f"{quest}/{phase}: QuestStage {key!r} must be in the same quest")
        reached.setdefault(key, []).append(phase)
    if not reached:
        raise ValueError("no built-in save marker found; compile a call-mod to dluma.chapters:save")

    return [ChapterPreflightRow(i, key, quest, phase, tuple(reached.get(key, ())))
            for i, (key, quest, phase) in enumerate(rows)]


def resolve_stock_checkpoint(project: Path, name: str, quest_id: str,
                             phase_id: str) -> ChapterPreflightRow | None:
    """Resolve one reached stock checkpoint to an explicit, matching restart entry."""
    if not quest_id or not phase_id:
        return None
    matches: list[list[ET.Element]] = []

    def visit(path: Path, data: bytes) -> None:
        for quest in ET.fromstring(data).iter("Quest"):
            if quest.get("name") == quest_id:
                matches.append([phase for phase in quest.iter("Phase")
                                if phase.get("name") == phase_id])

    _, rows = _map_content(plain_path(project), name, visit)
    if len(matches) != 1 or len(matches[0]) != 1:
        return None
    checkpoint = matches[0][0]
    if checkpoint.get("type") != "checkpoint":
        return None
    destination = checkpoint.findall("./Destination/QuestObject")
    debug_spawn = checkpoint.findall("./DebugPlayerPosition/QuestObject")
    if len(destination) != 1 or len(debug_spawn) != 1:
        return None
    spawn = destination[0].get("name")
    if not spawn or any(node.get("class") != "SpawnPoint" or node.get("name") != spawn
                        for node in (destination[0], debug_spawn[0])):
        return None
    mapped = [(index, key) for index, (key, quest, entry) in enumerate(rows)
              if quest == quest_id and entry == phase_id]
    if len(mapped) != 1:
        return None
    index, key = mapped[0]
    return ChapterPreflightRow(index, key, quest_id, phase_id, ())


def unpack_text(raw: bytes, optional: bool = False) -> str:
    end = raw.find(b"\0")
    if end == -1 or (end == 0 and not optional) or any(raw[end:]):
        raise ValueError("Invalid chapter record text")
    text = raw[:end].decode("utf-8")
    if any(ord(c) < 32 or ord(c) == 127 for c in text):
        raise ValueError("Unexpected control character in chapter record")
    return text


def decode_record(raw: bytes, project: str, name: str, content: bytes, slot_id: str = "default") -> tuple[int, str, str]:
    if len(raw) != RECORD.size + 32 or hashlib.sha256(raw[:-32]).digest() != raw[-32:]:
        raise ValueError("Damaged chapter save; the existing file has been preserved")
    magic, version, rev, saved_project, saved_map, slot, fingerprint, key, chapter = RECORD.unpack(raw[:-32])
    if magic != b"DLCPBOOK" or version != 1:
        raise ValueError("Unsupported chapter save format")
    if not rev or (unpack_text(saved_project), unpack_text(saved_map), unpack_text(slot)) != (project, name, slot_id):
        raise ValueError("Chapter save identity does not match this project and map")
    if fingerprint != content:
        raise ValueError("The map's chapter definitions changed; the previous save has been preserved")
    return rev, unpack_text(key), unpack_text(chapter, optional=True)


def local_save_root() -> Path:
    shell = ctypes.WinDLL("shell32", use_last_error=True)
    folder = shell.SHGetFolderPathW
    folder.argtypes = [wintypes.HWND, ctypes.c_int, wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR]
    folder.restype = ctypes.c_long
    path = ctypes.create_unicode_buffer(260)
    if folder(None, 0x001C, None, 0, path) != 0 or not path.value:
        raise OSError("Windows could not resolve the local application data folder")
    return Path(path.value) / "DLUMA" / "CustomMapSaves"


def scope_token(profile: str, slot: str) -> str:
    if not all(re.fullmatch(r"[A-Za-z0-9_-]{1,24}", value) for value in (profile, slot)):
        raise ValueError("Use 1-24 ASCII letters, digits, underscores or hyphens in a save profile or slot")
    profile, slot = profile.lower(), slot.lower()
    return "default" if (profile, slot) == ("default", "default") else f"p-{profile}.{slot}"


def current_chapter(project: Path, name: str, profile: str = "default", slot: str = "default") -> Chapter:
    identity = project_identity(project)
    content, rows = map_content(project, name)
    slot_id = scope_token(profile, slot)
    path = local_save_root() / identity / name / (slot_id + ".dlcp")
    if not path.exists():
        raise ValueError("No DLUMA chapter has been saved for this project and map")
    revision, key, chapter = decode_record(bounded_read(plain_path(path), RECORD.size + 32), identity, name, content, slot_id)
    for index, (label, quest, phase) in enumerate(rows):
        if label == key:
            return Chapter(key, chapter, revision, index, quest, phase)
    raise ValueError("The saved chapter has no matching QuestStage entry")


@dataclass
class Launch:
    process: subprocess.Popen
    config: Path
    contents: bytes

    _cleanup_lock: threading.Lock = field(default_factory=threading.Lock, init=False, repr=False)
    _cleaned: bool = field(default=False, init=False, repr=False)

    def cleanup(self) -> None:
        if self.process.poll() is None:
            return
        # Both the owner and its exit watcher may observe the same process exit.
        # On Windows a second open of a delete-pending file can raise access denied.
        with self._cleanup_lock:
            if self._cleaned:
                return
            for delay in (0, 0.05, 0.15, 0.4, 1.0):
                if delay:
                    time.sleep(delay)
                try:
                    if self.config.read_bytes() == self.contents:
                        self.config.unlink()
                    self._cleaned = True
                    return
                except FileNotFoundError:
                    self._cleaned = True
                    return
                except PermissionError:
                    continue
            print(f"Could not remove the temporary launch file {self.config}", file=sys.stderr)

    def wait_and_cleanup(self) -> int:
        result = self.process.wait()
        self.cleanup()
        return result


@contextmanager
def launch_slot():
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateMutexW.argtypes = [ctypes.c_void_p, wintypes.BOOL, wintypes.LPCWSTR]
    kernel.CreateMutexW.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    ctypes.set_last_error(0)
    handle = kernel.CreateMutexW(None, False, r"Local\DLUMA.CustomMapChapterLaunch")
    error = ctypes.get_last_error()
    if not handle:
        raise ctypes.WinError(error)
    try:
        if error == 183:
            raise ValueError("Another DLUMA chapter launch is already in progress")
        system = Path(os.environ["SystemRoot"]) / "System32" / "tasklist.exe"
        result = subprocess.run([str(system), "/FI", "IMAGENAME eq DyingLightPlayer.exe", "/FO", "CSV", "/NH"],
                                check=True, capture_output=True, text=True, errors="replace",
                                timeout=10, creationflags=subprocess.CREATE_NO_WINDOW)
        if any(row and row[0].lower() == "dyinglightplayer.exe" for row in csv.reader(result.stdout.splitlines())):
            raise ValueError("Close the running Player before starting another custom map")
        yield
    finally:
        kernel.CloseHandle(handle)


def start(player: Path, loader: Path, project: Path, name: str, chapter: Chapter | None,
          profile: str = "default", slot: str = "default") -> Launch:
    scope_token(profile, slot)
    environment = os.environ.copy()
    environment["DLUMA_CHAPTER_PROFILE"] = profile.lower()
    environment["DLUMA_CHAPTER_SLOT"] = slot.lower()
    if not SAFE_MAP.fullmatch(name):
        raise ValueError("Invalid map name")
    project = plain_path(project)
    player, loader = plain_path(player), plain_path(loader)
    if player.name.lower() != "dyinglightplayer.exe" or loader.suffix.lower() != ".mod":
        raise ValueError("Select the Developer Tools Player executable and DLUMA .mod")
    for path in (player, loader, project):
        if any(ord(c) < 32 or c == '"' for c in str(path)):
            raise ValueError("Invalid character in a launch path")
    data = plain_path(player.parent / "DW" / "Data")
    conf = data / ("debugconf_dluma_chapter_" + uuid.uuid4().hex + ".scr")
    stage = -1 if chapter is None else chapter.stage_index
    contents = ('!include("DebugConf.def")\r\n!WorkshopItem(s)\r\n'
                f'AutoStart("{name}")\r\nAutoInvokeStageNumber({stage})\r\n'
                f'WorkshopItem("{project.as_posix()}")\r\n').encode("utf-8")
    with conf.open("xb") as stream:
        stream.write(contents)
    cmd = subprocess.list2cmdline([str(player), "-debugconf=" + conf.name]) + f' /mod="{loader}"'
    try:
        with launch_slot():
            child = subprocess.Popen(cmd, executable=str(player), cwd=player.parent, env=environment)
    except (OSError, ValueError, subprocess.SubprocessError):
        if conf.read_bytes() == contents:
            conf.unlink()
        raise
    run = Launch(child, conf, contents)
    # Closing the companion window leaves Player running. Keep its config until
    # the child exits, even when the GUI's own message loop has finished.
    threading.Thread(target=run.wait_and_cleanup, name="Chapter launch cleanup", daemon=False).start()
    return run


def launch(player: Path, loader: Path, project: Path, name: str, chapter: Chapter,
           profile: str = "default", slot: str = "default") -> int:
    return start(player, loader, project, name, chapter, profile, slot).wait_and_cleanup()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("preflight", "status", "resume"))
    parser.add_argument("--project", type=Path, required=True)
    parser.add_argument("--map", required=True, dest="map_name")
    parser.add_argument("--profile", default="default", help="DLUMA save profile")
    parser.add_argument("--slot", default="default", help="Map save slot within the profile")
    parser.add_argument("--player", type=Path, help="Path to DyingLightPlayer.exe")
    parser.add_argument("--loader", type=Path, help="Path to the DLUMA .mod")
    args = parser.parse_args()
    if args.action == "resume" and (not args.player or not args.loader):
        parser.error("resume requires --player and --loader")
    try:
        project = plain_path(args.project)
        name = args.map_name.lower()
        if args.action == "preflight":
            for row in preflight_chapters(project, name):
                markers = ", ".join(row.save_phases) or "entry only"
                print(f"{row.stage_index}: {row.checkpoint} -> {row.quest}/{row.entry_phase} (save: {markers})")
            print("Authored chapter wiring checked. This is not a Player or Retry test.")
            return 0
        chapter = current_chapter(project, name, args.profile, args.slot)
        print(f"{chapter.name or chapter.checkpoint} ({chapter.quest} / {chapter.phase}, save {chapter.revision})", flush=True)
        if args.action == "resume":
            return launch(args.player, args.loader, project, name, chapter, args.profile, args.slot)
        return 0
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as exc:
        print(str(exc), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())