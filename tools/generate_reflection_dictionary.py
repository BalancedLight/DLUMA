"""Compile a local Developer Tools dump for the private reflection harness."""

from __future__ import annotations

import argparse
import hashlib
import re
from pathlib import Path
from tempfile import NamedTemporaryFile

DUMP_SHA256 = "4c43bb5634822597ccbdf4d59bcecacb01c1909e2c7db570ac9d6b36ef247c24"
SCRIPT_CLASSES = "***************** Script classes *****************"
IDENTIFIER = r"[A-Za-z_][A-Za-z_0-9]*"
CLASS = re.compile(rf"{IDENTIFIER}(?:::{IDENTIFIER})*")
TYPE = re.compile(rf"{IDENTIFIER}(?: {IDENTIFIER})*")
FIELD = re.compile(r'  (\S+) \(([^)]+)\) (?:ADVANCED )?"')
LABELED = re.compile(r'  ".*" \(([^)]+)\) (?:ADVANCED )?(\S+)')


def declarations(text: str) -> dict[tuple[str, str], str]:
    """Keep direct, named script fields. Never interpret aliases or paths."""
    lines = text.splitlines()
    if lines.count(SCRIPT_CLASSES) != 1:
        raise ValueError("expected one Script classes section")
    start = lines.index(SCRIPT_CLASSES) + 1
    rows: dict[tuple[str, str], str] = {}
    current = ""
    for number, line in enumerate(lines[start:], start + 1):
        if not line.strip():
            continue
        if not line.startswith(" ") and line.endswith(":"):
            current = line[:-1]
            continue
        if not current:
            raise ValueError(f"missing class at line {number}")
        if label := LABELED.match(line):
            kind, name = label.groups()
        elif field := FIELD.match(line):
            name, kind = field.groups()
        else:
            raise ValueError(f"invalid field at line {number}")
        if not CLASS.fullmatch(current) or not re.fullmatch(IDENTIFIER, name):
            continue
        if not TYPE.fullmatch(kind) or max(len(current), len(name)) >= 96 or len(kind) >= 32:
            raise ValueError(f"unsupported declaration at line {number}")
        if rows.setdefault((current, name), kind) != kind:
            raise ValueError(f"conflicting declarations at line {number}")
    return rows


def compile_dump(source: Path, directory: Path) -> int:
    with source.open("rb") as stream:
        data = stream.read(1024 * 1024)
    if hashlib.sha256(data).hexdigest() != DUMP_SHA256:
        raise ValueError("unrecognized Developer Tools RTTI dump")
    rows = declarations(data.decode("ascii"))
    if rows.get(("AI", "m_CrowdSpawnPlaceId")) != "ushort":
        raise ValueError("missing or incompatible AI declaration")
    # Only validated ASCII identifiers and type labels enter the C initializer.
    content = "".join(
        f'    {{"{cls}", "{name}", "{kind}"}},\n'
        for (cls, name), kind in sorted(rows.items())
    )
    directory.mkdir(parents=True, exist_ok=True)
    output = directory / "dluma_reflection_dictionary.inc"
    if output.resolve() == source.resolve():
        raise ValueError("the output would replace the input dump")
    temp = NamedTemporaryFile(dir=directory, delete=False)
    pending = Path(temp.name)
    try:
        with temp:
            temp.write(content.encode("ascii"))
        pending.replace(output)
    finally:
        pending.unlink(missing_ok=True)
    return len(rows)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dump", type=Path)
    parser.add_argument("private_directory", type=Path)
    args = parser.parse_args()
    try:
        count = compile_dump(args.dump, args.private_directory)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    print(f"Compiled {count} unique script field declarations")


if __name__ == "__main__":
    main()
