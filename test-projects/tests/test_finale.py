import importlib.util
import json
from pathlib import Path
import subprocess
import sys

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('finale', ROOT/'test-projects/finale.py')
finale = importlib.util.module_from_spec(spec)
spec.loader.exec_module(finale)
SOURCE = '''sub main() { Preset("Example") { Variation() {
Group("SurvivalAmbient") { RandomLoop() { Delays(10.0,30.0); Sequence() { Chatter("Player","stock.ogg","Stock","player",false,"QuestDialog"); } } }
Group("FinalAmbient") { RandomLoop() { Delays(10.0,30.0);
Sequence() { Chatter("Player","voice.ogg","ExampleVoice","player",false,"QuestDialog"); }
} } } } }'''


def test_pool_is_independent_one_shot_and_preserves_authored_dialogue():
    original = SOURCE
    output = finale.compose_chatters(SOURCE, preview_ids=['ExampleVoice'])
    assert SOURCE == original
    assert 'SurvivalAmbient' not in output
    assert output.count('Random(1)') == 2
    assert 'RandomLoop' not in output and 'Delays' not in output
    assert output.count('"voice.ogg","ExampleVoice"') == 2
    assert 'Group("DlumaAudio0")' in output
    assert finale.compose_chatters(output)  # already-one-shot pools remain usable


def test_missing_voice_is_an_error_instead_of_a_fabricated_substitute():
    with pytest.raises(ValueError, match='absent'):
        finale.compose_chatters(SOURCE, preview_ids=['MissingVoice'])


def test_delay_words_in_comments_are_preserved():
    source = SOURCE.replace('Group("FinalAmbient") {',
                            'Group("FinalAmbient") { // keep Delays(10.0,30.0); as commentary\n')
    output = finale.compose_chatters(source)
    assert '// keep Delays(10.0,30.0); as commentary' in output


def test_unexpected_delay_is_rejected_without_changing_source():
    with pytest.raises(ValueError, match='delay'):
        finale.compose_chatters(SOURCE.replace('Delays(10.0,30.0);\nSequence', 'Delays(1.0,2.0);\nSequence'))


def test_driver_reuses_scoped_callbacks_and_native_periodic_retirement():
    script = finale.scenario(preview_count=3)
    assert 'CallMod("probe.hud.asset-a", "shared", "{}")' in script
    assert 'CallMod("probe.hud.asset-b", "shared", "{}")' in script
    assert 'TimePassed(110.0)' in script and 'TimePassed(35.0)' in script
    assert script.count('DLUMAPeriodicChoiceStop()') == 2
    assert script.index('DLUMAPeriodicChoiceStart(') < script.index('Phase("FlashTemplate")')
    assert 'Target("FlashTemplate")' not in script and 'Target("ChatterTemplate")' not in script
    assert 'UseChatter("Play", "DlumaAudio2")' in script


def test_nondefault_player_voice_alias_is_registered_before_previews():
    chatter=finale.compose_chatters(SOURCE.replace('"ExampleVoice","player"','"ExampleVoice","mesmer"'))
    targets=finale.player_targets(chatter)
    assert targets==('mesmer',)
    script=finale.scenario(preview_count=1,speaker_aliases=targets)
    target='UseChatter("AddPlayerTarget", "mesmer", "mesmer")'
    assert target in script and script.index(target)<script.index('Phase("Preview0")')
    assert 'UseChatter("AddPlayerTarget", "player"' not in finale.scenario()


def test_cli_stages_a_complete_portable_scenario_and_refuses_overwrite(tmp_path):
    chatter = tmp_path/'chatters.scr'; chatter.write_text(SOURCE)
    audio = tmp_path/'audio.scr'; audio.write_text('AudioProc("DebugLoad") { LoadLocalisedAudioBank("example") }')
    bank = tmp_path/'example.csb'; bank.write_bytes(b'controlled authoring fixture, not a real audio bank')
    out = tmp_path/'staging'
    command = [sys.executable, str(ROOT/'test-projects/finale.py'), '--chatters', str(chatter),
               '--out', str(out), '--map', 'UniqueFinaleMap', '--preview-id', 'ExampleVoice',
               '--audio-script', str(audio), '--audio-proc', 'DebugLoad', '--audio-bank', str(bank)]
    run = subprocess.run(command, capture_output=True, text=True)
    assert run.returncode == 0, run.stderr
    assert (out/'data/scripts/boss/dluma_boss_probe.scr').is_file()
    assert (out/'data/quests/UniqueFinaleMap/dluma_boss_probe.pxsl').is_file()
    assert (out/'data/sounds/example.csb').read_bytes() == bank.read_bytes()
    loader = (out/'data/scripts/audio/audiodata_workshop.scr').read_text()
    assert 'AudioProc("UniqueFinaleMap")' in loader and 'CallProc("DebugLoad")' in loader
    receipt = json.loads((out/'finale-inputs.json').read_text())
    assert receipt['live_verified'] is False and receipt['preview_ids'] == ['ExampleVoice']
    before = (out/'data/scripts/boss/dluma_boss_probe.scr').read_bytes()
    assert subprocess.run(command, capture_output=True).returncode != 0
    assert (out/'data/scripts/boss/dluma_boss_probe.scr').read_bytes() == before
    assert chatter.read_text() == SOURCE


@pytest.mark.parametrize('conflict', ['existing_map_loader', 'bank_case'])
def test_cli_refuses_ambiguous_audio_setup_before_publishing(tmp_path, conflict):
    chatter=tmp_path/'chatters.scr';chatter.write_text(SOURCE)
    audio=tmp_path/'audio.scr';audio.write_text('AudioProc("DebugLoad") { LoadLocalisedAudioBank("voice") }\n'
        + ('AudioProc("UniqueFinaleMap") { LoadAudioBanks("other") }' if conflict=='existing_map_loader' else ''))
    one=tmp_path/'one';two=tmp_path/'two';one.mkdir();two.mkdir()
    (one/'Voice.csb').write_bytes(b'first');(two/'voice.csb').write_bytes(b'second')
    out=tmp_path/'staging'
    command=[sys.executable,str(ROOT/'test-projects/finale.py'),'--chatters',str(chatter),'--out',str(out),
             '--map','UniqueFinaleMap','--audio-script',str(audio),'--audio-bank',str(one/'Voice.csb')]
    if conflict=='bank_case':command+=['--audio-bank',str(two/'voice.csb')]
    result=subprocess.run(command,capture_output=True,text=True)
    assert result.returncode!=0
    assert not out.exists()
