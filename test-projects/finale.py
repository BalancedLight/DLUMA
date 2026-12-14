"""Author portable boss acceptance scripts from an existing project chatter pool.

Generated SCR files need no Python or repository paths at runtime. Audio banks
remain owned inputs: this module does not manufacture or install audio resources.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
import tempfile

REPO = Path(__file__).resolve().parents[1]
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))
from tools.compose_appearance_packs import block, closing, decode, tokens


def _name(value):
    if not isinstance(value, str) or not re.fullmatch(r'[A-Za-z0-9_.-]{1,127}', value):
        raise ValueError('Invalid scenario name')
    return value


def _audio_for_map(audio, map_name, procedure):
    rows=tokens(audio)
    block(rows, 'AudioProc', procedure)
    matches=[]
    for i in range(len(rows)-2):
        if rows[i][0].casefold()!='audioproc' or rows[i+1][0]!='(':
            continue
        end=closing(rows,i+1,'(',')')
        if [row[0] for row in rows[i+2:end]]==[json.dumps(map_name)] and end+1<len(rows) and rows[end+1][0]=='{':
            matches.append((end+1,closing(rows,end+1,'{','}')))
    if not matches:
        return audio+'\nAudioProc('+json.dumps(map_name)+') { CallProc('+json.dumps(procedure)+') }\n'
    if len(matches)!=1:
        raise ValueError('Ambiguous existing map audio procedure')
    if map_name==procedure:
        return audio
    first,last=matches[0]
    depth=0
    for i in range(first+1,last):
        value=rows[i][0]
        if value=='{':depth+=1
        elif value=='}':depth-=1
        elif depth==0 and value.casefold()=='callproc' and rows[i+1][0]=='(':
            end=closing(rows,i+1,'(',')')
            if [row[0] for row in rows[i+2:end]]==[json.dumps(procedure)]:
                return audio
    raise ValueError('Existing map audio procedure must call the selected loading procedure directly; review its source')


def compose_chatters(source, *, group='FinalAmbient', preset='DlumaBossProbe', preview_ids=()):
    """Copy one independent pool; remove its loop timer so one Play is one choice."""
    _name(group); _name(preset)
    if len(source) > 4 * 1024 * 1024:
        raise ValueError('Chatter source exceeds authoring budget')
    rows = tokens(source)
    first, last = block(rows, 'Group', group)
    body = source[rows[first][2]:rows[last][1]]
    loop = tokens(body)
    random = [i for i, row in enumerate(loop) if row[0] in ('RandomLoop', 'Random')]
    if len(random) != 1:
        raise ValueError('Expected one random selector in the selected pool')
    i = random[0]
    end = closing(loop, i + 1, '(', ')')
    args = [x[0] for x in loop[i + 2:end]]
    if (loop[i][0] == 'RandomLoop' and args) or (loop[i][0] == 'Random' and args != ['1']):
        raise ValueError('Unsupported random selector')
    body = body[:loop[i][1]] + 'Random(1)' + body[loop[end][2]:]
    # Delays belongs to the chatter loop; the boss chooser now owns timing.
    selected = tokens(body)
    delays = [i for i, row in enumerate(selected) if row[0] == 'Delays']
    if len(delays) > 1:
        raise ValueError('Unexpected chatter delay; preserve and review the source')
    if delays:
        i = delays[0]
        end = closing(selected, i + 1, '(', ')')
        args = body[selected[i + 1][2]:selected[end][1]]
        if not re.fullmatch(r'\s*10(?:\.0+)?\s*,\s*30(?:\.0+)?\s*', args):
            raise ValueError('Unexpected chatter delay; preserve and review the source')
        stop = selected[end + 1][2] if end + 1 < len(selected) and selected[end + 1][0] == ';' else selected[end][2]
        body = body[:selected[i][1]] + body[stop:]
    voices = {}
    selected = tokens(body)
    for i, row in enumerate(selected):
        if row[0] != 'Chatter':
            continue
        end = closing(selected, i + 1, '(', ')')
        args = [x[0] for x in selected[i + 2:end] if x[0] != ',']
        if len(args) != 6:
            raise ValueError('Unsupported Chatter arguments')
        event = json.loads(args[2])
        if event in voices:
            raise ValueError('Ambiguous duplicate dialogue event')
        voices[event] = body[row[1]:selected[end][2]] + ';'
    previews = []
    for i, event in enumerate(preview_ids):
        if event not in voices:
            raise ValueError('Requested preview event is absent from the selected pool: ' + event)
        previews.append('Group("DlumaAudio%d") { Random(1) { Sequence() { %s } } }' % (i, voices[event]))
    return ('sub main()\n{\n    Preset(' + json.dumps(preset) + ')\n    {\n        Variation()\n        {\n'
            + '            Group(' + json.dumps(group) + ')\n            {' + body + '\n            }\n'
            + '\n'.join('            ' + preview for preview in previews)
            + '\n        }\n    }\n}\n')


def player_targets(chatter):
    """Resolve authored player-bound aliases without inventing NPC ownership."""
    rows=tokens(chatter);targets=set()
    for i,row in enumerate(rows):
        if row[0]!='Chatter':
            continue
        end=closing(rows,i+1,'(',')')
        args=[item[0] for item in rows[i+2:end] if item[0]!=',']
        if len(args)!=6 or json.loads(args[0])!='Player':
            raise ValueError('Portable previews support player-bound chatter only; use an authored actor scenario for NPC targets')
        targets.add(_name(json.loads(args[3])))
    if len(targets)>32:
        raise ValueError('Too many authored player aliases')
    return tuple(sorted(targets))


def scenario(*, chatter_path='data/scripts/boss/dluma_boss_probe_chatters.scr',
             preset='DlumaBossProbe', group='FinalAmbient', preview_count=0,
             speaker_aliases=('player',)):
    """The existing fixture IDs, native chooser and passive templates are reused."""
    _name(preset); _name(group)
    if not re.fullmatch(r'data/scripts/[A-Za-z0-9_./-]+\.scr', chatter_path) or '..' in chatter_path.split('/'):
        raise ValueError('Invalid project chatter path')
    if type(preview_count) is not int or not 0 <= preview_count <= 8:
        raise ValueError('Invalid preview count')
    if not isinstance(speaker_aliases,(list,tuple)) or len(speaker_aliases)>32:
        raise ValueError('Invalid player aliases')
    aliases=sorted({_name(value) for value in speaker_aliases})
    # BossFight startup supplies the native player target. Authored alternative
    # aliases use the same stock AddPlayerTarget instruction as the real project.
    registration=' '.join('UseChatter("AddPlayerTarget", %s, %s);' % (json.dumps(alias),json.dumps(alias))
                          for alias in aliases if alias!='player')
    def transition(seconds, target):
        return 'PhaseTransition() { Conditions() { TimePassed(%.1f); } Target("%s"); }' % (seconds, target)
    first = 'Preview0' if preview_count else 'Periodic'
    phases = ['Phase("Setup") { UseChatter("Load", %s, %s); %s '
              'CallMod("probe.hud.asset-a", "shared", "{}"); '
              'CallMod("probe.hud.asset-b", "shared", "{}"); %s }' %
              (json.dumps(chatter_path), json.dumps(preset), registration, transition(3, first))]
    for i in range(preview_count):
        next_phase = 'Preview%d' % (i + 1) if i + 1 < preview_count else 'Periodic'
        phases.append('Phase("Preview%d") { UseChatter("Play", "DlumaAudio%d"); %s }' %
                      (i, i, transition(12, next_phase)))
    phases += [
        'Phase("Periodic") { DLUMAPeriodicChoiceStart("FlashTemplate", "ChatterTemplate", %s); %s }' %
        (json.dumps(group), transition(110, 'Stop')),
        'Phase("Stop") { DLUMAPeriodicChoiceStop(); UseChatter("Stop"); %s }' % transition(35, 'End'),
        'Phase("End") { DLUMAPeriodicChoiceStop(); Finish(); }',
        'Phase("FlashTemplate") { InfectionFlashback(); }',
        'Phase("ChatterTemplate") { UseChatter("Play", %s); }' % json.dumps(group),
    ]
    return 'sub main()\n{\n    ' + '\n    '.join(phases) + '\n}\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--chatters', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True, help='New staging directory, never an existing project')
    parser.add_argument('--map', help='Exact unique Editor-authored map name; stages its quest sources')
    parser.add_argument('--group', default='FinalAmbient')
    parser.add_argument('--preview-id', action='append', default=[])
    parser.add_argument('--audio-script', type=Path)
    parser.add_argument('--audio-proc', default='DebugLoad')
    parser.add_argument('--audio-bank', type=Path, action='append', default=[])
    args = parser.parse_args()
    out = args.out.absolute()
    if out.exists() or not out.parent.is_dir():
        raise ValueError('Output must be new and its parent must already exist')
    for p in [out.parent, *out.parent.parents]:
        if p.is_symlink() or p.is_junction():
            raise ValueError('Output links are not allowed')
    sources = []
    def read(path, limit):
        path = path.absolute()
        if not path.is_file() or path.stat().st_size > limit:
            raise ValueError('Missing or excessive source input: ' + path.name)
        for p in [path, *path.parents]:
            if p.is_symlink() or p.is_junction():
                raise ValueError('Input links are not allowed')
        data = path.read_bytes()
        sources.append({'name': path.name, 'sha256': hashlib.sha256(data).hexdigest()})
        return data
    raw = read(args.chatters, 4*1024*1024)
    chatter = compose_chatters(decode(raw)[0], group=args.group, preview_ids=args.preview_id)
    aliases=player_targets(chatter)
    outputs = {
        'data/scripts/boss/dluma_boss_probe.scr': scenario(group=args.group, preview_count=len(args.preview_id),speaker_aliases=aliases).encode(),
        'data/scripts/boss/dluma_boss_probe_chatters.scr': chatter.encode(),
    }
    if args.map:
        from scenario import render
        quest, invoke = render(args.map, 'callbacks')
        outputs[f'data/quests/{args.map}/dluma_boss_probe.pxsl'] = quest.encode()
        outputs[f'data/quests/{args.map}/{args.map}_invoke.scr'] = invoke.encode()
    if args.audio_bank and not args.audio_script:
        raise ValueError('Audio banks require their authored loading script')
    if args.audio_script:
        if not args.map:
            raise ValueError('Audio setup requires the exact map name')
        _name(args.audio_proc)
        audio = decode(read(args.audio_script, 4*1024*1024))[0]
        audio = _audio_for_map(audio, args.map, args.audio_proc)
        outputs['data/scripts/audio/audiodata_workshop.scr'] = audio.encode()
        for bank in args.audio_bank:
            if not re.fullmatch(r'[A-Za-z0-9_.-]+\.csb', bank.name, re.IGNORECASE):
                raise ValueError('Expected a simple compiled audio-bank filename')
            relative = 'data/sounds/' + bank.name
            if relative.casefold() in {name.casefold() for name in outputs}:
                raise ValueError('Duplicate audio bank')
            outputs[relative] = read(bank, 256*1024*1024)
    receipt = {'inputs': sources, 'preview_ids': args.preview_id, 'speaker_aliases': aliases, 'live_verified': False,
               'outputs': {p: hashlib.sha256(data).hexdigest() for p, data in outputs.items()}}
    with tempfile.TemporaryDirectory(prefix='.dluma-finale-', dir=out.parent) as temporary:
        stage = Path(temporary)/'scenario'
        assert stage.resolve().is_relative_to(out.parent.resolve())
        stage.mkdir()
        for relative, data in outputs.items():
            path = stage/relative; path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(data)
        (stage/'finale-inputs.json').write_text(json.dumps(receipt, indent=2)+'\n')
        stage.rename(out)
    print('Created portable finale staging: ' + str(out))


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit('Finale setup failed: ' + str(error))
