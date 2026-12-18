#!/usr/bin/env python3
"""Validate build paths and reset only the project's dedicated directories."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import stat


def checked_path(path: Path) -> Path:
    path = Path(os.path.abspath(path))
    for part in (path, *path.parents):
        try:
            info = part.lstat()
        except FileNotFoundError:
            continue
        attributes = getattr(info, "st_file_attributes", 0)
        if stat.S_ISLNK(info.st_mode) or attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise ValueError(f"reparse point in build path: {part}")
    if path.exists() and not path.is_dir():
        raise ValueError(f"build directory is not a directory: {path}")
    return path.resolve()


def overlaps(left: Path, right: Path) -> bool:
    return left == right or left in right.parents or right in left.parents


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--project-dir", type=Path, required=True)
    parser.add_argument("--configuration", type=str.title, choices=("Debug", "Release"), required=True)
    parser.add_argument("--mode", choices=("validate", "clean-native", "reset-staging"), required=True)
    names = ("int", "out", "package", "quest-graph", "editor-wiki", "editor-git", "editor-theme")
    for name in names:
        parser.add_argument(f"--{name}-dir", type=Path, required=True)
    args = parser.parse_args()
    try:
        root = checked_path(args.project_dir)
        config = args.configuration
        defaults = {
            "int": root / "build" / "obj" / "msvc" / config,
            "out": root / "bin" / "x64" / config,
            "package": root / "build" / "package" / config,
            "quest-graph": root / "build" / "quest-graph" / config,
            "editor-wiki": root / "build" / "editor-wiki" / config,
            "editor-git": root / "build" / "editor-git" / config,
            "editor-theme": root / "build" / "editor-theme" / config,
        }
        paths = {name: checked_path(getattr(args, name.replace("-", "_") + "_dir")) for name in names}
        for name in names[2:]:
            if paths[name] != checked_path(defaults[name]):
                raise ValueError(f"{name} directory must be the standard configuration-specific path: {defaults[name]}")
        for name in names[:2]:
            if paths[name] == root or paths[name] in root.parents:
                raise ValueError(f"unsafe {name} directory: {paths[name]}")
        for index, name in enumerate(names):
            for other in names[index + 1:]:
                if overlaps(paths[name], paths[other]):
                    raise ValueError(f"build directories overlap: {name} and {other}")
        if args.mode == "clean-native":
            targets = tuple(name for name in names[:2] if paths[name] == checked_path(defaults[name]))
        elif args.mode == "reset-staging":
            targets = names[2:]
        else:
            targets = ()
        for name in targets:
            path = paths[name]
            if path.exists():
                shutil.rmtree(path)
        if args.mode == "reset-staging":
            paths["package"].mkdir(parents=True, exist_ok=True)
            paths["editor-theme"].mkdir(parents=True, exist_ok=True)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Build directory validation failed: {error}\n")


if __name__ == "__main__":
    main()
