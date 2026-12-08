#!/usr/bin/env python3
"""Author the built-in toss cue for one Dying Light 1 throwable."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import re
from pathlib import Path
import sys


MAX_SCRIPT_BYTES = 4 * 1024 * 1024
ITEM_ID = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_.-]{0,126}", re.ASCII)
# CSB rows use a 64-byte name field with the extension omitted.
CUE_NAME = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_.-]{0,62}\.wav", re.ASCII | re.IGNORECASE)
TOKENS = re.compile(
    rb'(?P<comment>//[^\r\n]*|/\*[\s\S]*?\*/)'
    rb'|(?P<broken>/\*|"(?!(?:\\[^\r\n]|[^"\\\r\n])*"))'
    rb'|(?P<string>"(?:\\[^\r\n]|[^"\\\r\n])*")'
    rb'|(?P<ident>[A-Za-z_][A-Za-z0-9_]*)'
    rb'|(?P<punct>[{},();])'
    rb'|(?P<space>[ \t\r\n]+)'
    rb'|(?P<other>.)',
)


@dataclass(frozen=True)
class Token:
    text: bytes
    start: int
    end: int


def cast_sound_field(cue: str) -> str:
    """Render a stock inventory field. This isn't a runtime playback call."""
    if not isinstance(cue, str) or not CUE_NAME.fullmatch(cue):
        raise ValueError("cue must be a bare .wav alias, not a file path (1–63 ASCII bytes before .wav)")
    return f'ThrowEndSound("{cue}");'


def apply_cast_sound(script: bytes, item: str, cue: str, *, replace: bool = False) -> bytes:
    """Return an edited copy of a Workshop SCR; don't modify any file."""
    if not isinstance(item, str) or not ITEM_ID.fullmatch(item):
        raise ValueError("expected a bounded ASCII inventory item ID")
    if not isinstance(script, bytes) or not script or len(script) > MAX_SCRIPT_BYTES:
        raise ValueError("expected an inventory SCR of 1 byte to 4 MiB")
    if b'\0' in script:
        raise ValueError("expected a text SCR without NUL bytes (UTF-16 is unsupported)")
    field = cast_sound_field(cue).encode("ascii")
    t = []
    for m in TOKENS.finditer(script):
        if m.lastgroup == "broken":
            raise ValueError("unterminated SCR comment or string")
        if m.lastgroup not in ("space", "comment"):
            t.append(Token(m[0],m.start(),m.end()))
    x = [s.text for s in t]
    ident = ('"' + item + '"').encode("ascii")
    matches = [
        i for i in range(len(t) - 2)
        if x[i:i+2] == [b'Item', b'('] and x[i+2].lower() == ident.lower()
    ]
    if len(matches) != 1:
        raise ValueError(f"expected exactly one definition for {item!r}, found {len(matches)}")
    i = matches[0]
    if x[i+2:i+7] != [ident,b',',b'CategoryType_Throwable',b')',b'{']:
        raise ValueError("expected exact item ID casing and a CategoryType_Throwable block")
    op = i + 6
    depth, parens = 1, 0
    existing = []
    payload_links = []
    for j in range(op+1,len(t)):
        value = x[j]
        if value == b'{':
            depth += 1
        elif value == b'}':
            depth -= 1
            if not depth:
                if parens:
                    raise ValueError("unbalanced throwable field parentheses")
                break
        elif depth == 1:
            if value == b'(':
                parens += 1
            elif value == b')':
                parens -= 1
                if parens < 0:
                    raise ValueError("unbalanced throwable field parentheses")
            elif value.lower() == b'throwendsound' and not parens:
                existing.append(j)
            elif value == b'AnotherItemToThrow' and not parens:
                payload_links.append(j)
    else:
        raise ValueError("unterminated throwable block")
    if len(existing) > 1:
        raise ValueError("duplicate ThrowEndSound fields")
    if existing:
        k = existing[0]
        if (k + 4 >= j or x[k:k+2] != [b'ThrowEndSound', b'('] or
                not x[k+2].startswith(b'"') or x[k+3:k+5] != [b')', b';']):
            raise ValueError("expected a single literal in the existing ThrowEndSound field")
        arg = ('"' + cue + '"').encode("ascii")
        if x[k+2] == arg:
            return script
        if not replace and x[k+2] != b'""':
            raise ValueError("item already has a different cast cue; pass --replace deliberately")
        return script[:t[k+2].start] + arg + script[t[k+2].end:]
    # Prefer the carried-to-payload link as the local authoring anchor when it
    # has the ordinary one-line stock syntax. This is also the placement
    # verified in Player for a throwable with a separate payload.
    if len(payload_links) == 1:
        k = payload_links[0]
        if (k + 4 < j and x[k+1] == b'(' and x[k+2].startswith(b'"') and
                x[k+3:k+5] == [b')', b';']):
            end = t[k+4].end
            line = script.rfind(b'\n', t[op].end, t[k].start) + 1
            indent = script[line:t[k].start]
            after = re.match(rb'[ \t]*(\r\n|\n)', script[end:])
            if not indent.strip() and after:
                n = end + after.end()
                return script[:n] + indent + field + after[1] + script[n:]
    # Use the existing first property's indentation where possible.
    start = t[op].end
    newline = re.match(rb'[ \t]*(\r\n|\n)',script[start:])
    if newline:
        line_start = start + newline.end()
        indent = re.match(rb'[ \t]*', script[line_start:])[0]
        if op + 1 == j:
            indent += b'    '
        return script[:line_start] + indent + field + newline[1] + script[line_start:]
    return script[:start] + b' ' + field + b' ' + script[start:]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True, help="original Workshop inventory SCR (read-only)")
    parser.add_argument("--item", required=True, help="exact carried throwable item ID")
    parser.add_argument("--cast", required=True, help="bank cue alias ending in .wav")
    parser.add_argument("--output", type=Path, required=True, help="new SCR; never overwrite")
    parser.add_argument("--replace", action="store_true", help="allow changing a different existing cue")
    args = parser.parse_args()
    try:
        with args.input.open("rb") as stream:
            source = stream.read(MAX_SCRIPT_BYTES + 1)
        result = apply_cast_sound(source, args.item, args.cast, replace=args.replace)
        with args.output.open("xb") as stream:
            stream.write(result)
    except (OSError, ValueError) as exc:
        print(f"Could not author cast sound: {exc}", file=sys.stderr)
        return 1
    print(f"Prepared {args.output}; mount the matching sound bank before casting.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
