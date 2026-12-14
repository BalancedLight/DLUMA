"""Compose selected appearance packs into a new, offline playerappearances SCR.

This authoring tool never installs files or changes saves. Re-run from the same
baseline with a different pack selection to remove a pack without renumbering.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import re
from pathlib import Path

TOKEN = re.compile(r'//[^\r\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|[A-Za-z_][A-Za-z_0-9]*|\d+|[^\s]')


def tokens(text):
    return [(m.group(), m.start(), m.end()) for m in TOKEN.finditer(text)
            if not m.group().startswith(('//', '/*'))]


def closing(rows, index, left, right):
    depth = 0
    for i in range(index, len(rows)):
        value = rows[i][0]
        if value == left: depth += 1
        elif value == right:
            depth -= 1
            if depth == 0: return i
    raise ValueError(f'Unclosed {left} in baseline')


def block(rows, name, argument=None):
    matches = []
    for i in range(len(rows) - 2):
        if rows[i][0].lower() != name.lower() or rows[i+1][0] != '(': continue
        end = closing(rows, i+1, '(', ')')
        if argument is not None and [x[0] for x in rows[i+2:end]] != [json.dumps(argument)]: continue
        if end+1 < len(rows) and rows[end+1][0] == '{':
            stop = closing(rows, end+1, '{', '}')
            matches.append((end+1, stop))
    if len(matches) != 1: raise ValueError(f'Expected one {name} block for {argument!r}')
    return matches[0]


def identities(text):
    rows = tokens(text)
    names, ids = set(), set()
    for i in range(len(rows)-2):
        value = rows[i][0].lower()
        if value == 'id' and rows[i+1][0] == '(' and rows[i+2][0].isdigit():
            ids.add(int(rows[i+2][0]))
        if value == 'appearance' and rows[i+1][0] == '(':
            end = closing(rows, i+1, '(', ')')
            args = [v[0] for v in rows[i+2:end] if v[0] != ',']
            if len(args) != 3: raise ValueError('Unsupported Appearance declaration in baseline')
            names.add(json.loads(args[2]).casefold())
    return names, ids


def string(row, key):
    value = row.get(key)
    if not isinstance(value, str) or not value or len(value) > 240 or any(ord(c)<32 for c in value):
        raise ValueError(f'Invalid {key}')
    # Plain resource/identifier strings only; never inject executable SCR.
    if any(c in value for c in ('"', '\\', ':')): raise ValueError(f'Invalid {key}')
    if '..' in value.split('/') or value.startswith('/'): raise ValueError(f'Invalid {key}')
    return value


def compose(base, packs, reserved=()):
    if not isinstance(packs, list) or any(not isinstance(p, dict) for p in packs):
        raise ValueError('Appearance packs must be JSON objects')
    if any(set(p) - {'schema', 'id', 'appearances'} for p in packs):
        raise ValueError('Unknown appearance pack fields')
    names, ids = identities(base)
    for source in reserved:
        n, numbers = identities(source); names.update(n); ids.update(numbers)
    rows = tokens(base)
    first, last = block(rows, 'appearances')
    app_rows = rows[first:last+1]
    _, unlock_end = block(rows, 'unlock')
    insertions, unlocks, pack_ids = {}, [], set()
    for pack in sorted(packs, key=lambda p: str(p.get('id', ''))):
        pack_id = pack.get('id')
        if pack.get('schema') != 'dluma.appearances.v1' or not isinstance(pack_id, str) or not re.fullmatch(r'[a-z0-9]+(?:[.-][a-z0-9]+)+', pack_id):
            raise ValueError('Invalid appearance pack schema or stable pack id')
        if pack_id in pack_ids: raise ValueError(f'Duplicate pack: {pack_id}')
        pack_ids.add(pack_id)
        entries = pack.get('appearances')
        if not isinstance(entries, list) or not entries: raise ValueError(f'Empty pack: {pack_id}')
        for entry in entries:
            if not isinstance(entry, dict): raise ValueError('Appearance must be an object')
            allowed = {'character','name','id','head','body','mesh_fpp','mesh_tpp','skin','image','category'}
            if set(entry)-allowed: raise ValueError('Unknown appearance fields')
            character = string(entry, 'character'); name = string(entry, 'name')
            if not name.startswith(pack_id + '.'): raise ValueError('Appearance names must start with stable pack id plus a dot')
            number = entry.get('id'); category = entry.get('category', 0)
            if type(number) is not int or not 1 <= number <= 2147483647: raise ValueError('Explicit positive stable ID required')
            if type(category) is not int or not 0 <= category <= 2: raise ValueError('Invalid category')
            if name.casefold() in names or number in ids: raise ValueError(f'Appearance identity collision: {name} / {number}')
            names.add(name.casefold()); ids.add(number)
            _, character_end = block(app_rows, 'Character', character)
            position = app_rows[character_end][1]
            q = lambda key: json.dumps(string(entry, key), ensure_ascii=True)
            body = (f'\n        Appearance({q("head")}, {q("body")}, {json.dumps(name)})\n        {{\n'
                    f'            MeshFpp({q("mesh_fpp")});\n            MeshTpp({q("mesh_tpp")});\n'
                    f'            Skin({q("skin")});\n            Image({q("image")});\n'
                    f'            Category({category});\n            ID({number});\n        }}\n')
            insertions.setdefault(position, []).append(body)
            unlocks.append(f'\n    PlayerLevel("Status", 1, {json.dumps(character)}, {json.dumps(name)});\n')
    insertions[rows[unlock_end][1]] = unlocks
    for position in sorted(insertions, reverse=True):
        base = base[:position] + ''.join(insertions[position]) + base[position:]
    return base


def decode(data):
    if data.startswith((b'\xff\xfe', b'\xfe\xff')): return data.decode('utf-16'), 'utf-16'
    return data.decode('utf-8-sig'), 'utf-8-sig' if data.startswith(b'\xef\xbb\xbf') else 'utf-8'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', type=Path, required=True)
    parser.add_argument('--pack', type=Path, action='append', default=[])
    parser.add_argument('--reserved-source', type=Path, action='append', default=[], help='Other loaded DLC appearance scripts to check for ID collisions')
    parser.add_argument('--out', type=Path, required=True, help='New staging file; existing files are never overwritten')
    args = parser.parse_args()
    raw = args.base.read_bytes(); base, encoding = decode(raw)
    packed = [p.read_bytes() for p in args.pack]
    reserved = [p.read_bytes() for p in args.reserved_source]
    result = compose(base, [json.loads(p) for p in packed], [decode(p)[0] for p in reserved]).encode(encoding)
    with args.out.open('xb') as stream: stream.write(result)
    print(json.dumps({'base_sha256':hashlib.sha256(raw).hexdigest(), 'pack_sha256':[hashlib.sha256(p).hexdigest() for p in packed], 'reserved_source_sha256':[hashlib.sha256(p).hexdigest() for p in reserved], 'output_sha256':hashlib.sha256(result).hexdigest(), 'live_verified':False}, sort_keys=True))


if __name__ == '__main__':
    try: main()
    except (ValueError, OSError) as error: raise SystemExit(str(error))
