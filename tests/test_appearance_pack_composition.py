import importlib.util
import json
import subprocess
import sys
from pathlib import Path
import pytest

TOOL = Path(__file__).resolve().parents[1] / 'tools/compose_appearance_packs.py'
spec = importlib.util.spec_from_file_location('appearance_composer', TOOL)
composer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(composer)
BASE = '''// Keep this baseline intact, including comments with } braces.
sub appearances() {
    Character("PlayerMan1") {
        Appearance("Head", "Stock", "Stock") { ID(0); MeshTpp("stock.msh"); }
    }
}
sub unlock() { PlayerLevel("Status", 1, "PlayerMan1", "Stock"); }
'''


def pack(name='example.first', number=1000):
    return {'schema':'dluma.appearances.v1', 'id':name, 'appearances':[{
        'character':'PlayerMan1', 'name':name+'.outfit', 'id':number,
        'head':'Head', 'body':'Body', 'mesh_fpp':'custom_fpp.msh',
        'mesh_tpp':'custom_tpp.msh', 'skin':'default', 'image':'custom_icon'}]}


def test_two_packs_coexist_and_disabling_one_preserves_other_stable_identity():
    a, b = pack(), pack('example.second', 1001)
    both = composer.compose(BASE, [a, b])
    assert both == composer.compose(BASE, [b, a])
    assert composer.identities(both) == ({'stock','example.first.outfit','example.second.outfit'}, {0,1000,1001})
    without_a = composer.compose(BASE, [b])
    assert 'example.first.outfit' not in without_a
    assert 'ID(1001)' in without_a and 'MeshTpp("stock.msh")' in without_a
    assert composer.compose(BASE, []) == BASE
    assert BASE.splitlines()[0] in both


@pytest.mark.parametrize('kind', ['number','name','pack','reserved','injection','unknown'])
def test_conflicts_and_invalid_pack_never_silently_replace_data(kind):
    a, b = pack(), pack('example.second',1001)
    reserved = []
    if kind == 'number': b['appearances'][0]['id'] = 1000
    if kind == 'name': b['appearances'][0]['name'] = a['appearances'][0]['name']
    if kind == 'pack': b = a
    if kind == 'reserved': reserved = ['sub appearances(){Character("PlayerMan1"){Appearance("H","B","DLC"){ID(1000);}}}']
    if kind == 'injection': b['appearances'][0]['mesh_tpp'] = 'bad"; Default();'
    if kind == 'unknown': b['appearances'][0]['arbitrary_script'] = 'Default();'
    with pytest.raises(ValueError): composer.compose(BASE,[a,b],reserved)


def test_cli_stages_utf16_and_never_overwrites_existing_output(tmp_path):
    baseline = tmp_path/'playerappearances.scr'; original = BASE.encode('utf-16'); baseline.write_bytes(original)
    contribution = tmp_path/'pack.json'; contribution.write_text(json.dumps(pack()))
    output = tmp_path/'composed.scr'
    command=[sys.executable,str(TOOL),'--base',str(baseline),'--pack',str(contribution),'--out',str(output)]
    first=subprocess.run(command,capture_output=True,text=True)
    assert first.returncode == 0, first.stderr
    receipt=json.loads(first.stdout); assert receipt['live_verified'] is False
    result=output.read_bytes(); assert result.startswith(b'\xff\xfe')
    assert 'example.first.outfit' in result.decode('utf-16')
    assert baseline.read_bytes() == original
    assert subprocess.run(command,capture_output=True).returncode != 0
    assert output.read_bytes() == result


@pytest.mark.parametrize('invalid', [None, 1, [], {'schema':'dluma.appearances.v1','id':'example.pack','appearances':[], 'script':'bad'}])
def test_malformed_pack_is_a_validation_error(invalid):
    with pytest.raises(ValueError): composer.compose(BASE, [invalid])
