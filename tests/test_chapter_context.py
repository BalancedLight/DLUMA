from pathlib import Path
import hashlib
import re
import subprocess

ROOT=Path(__file__).resolve().parents[1]


def test_chapter_context_matches_framed_manifest(tmp_path):
    project=tmp_path/'project';quest=project/'data'/'quests'/'fixture';quest.mkdir(parents=True)
    invoke=b'!QuestStage( s, s, s )\nQuestStage( "one", "QuestA", "Start" )\n'
    (quest/'fixture_invoke.scr').write_bytes(invoke)
    (quest/'b_quest.xml').write_bytes(b'<B/>')
    (quest/'A_quest.xml').write_bytes(b'<A/>')
    utility=(ROOT/'src/dlw_util.c').read_text()
    names=('dluma_ascii_lower','dluma_wascii_lower','dluma_stricmp','dluma_wstricmp',
           'dluma_str_copy','dluma_wstr_copy','dluma_wstr_append','dluma_alloc','dluma_free',
           'dluma_utf8_to_wide','dluma_wide_to_utf8')
    functions=[]
    for name in names:
        match=re.search(r'(?m)^(?:char|WCHAR|int|void|void\*)\s+'+name+r'\([^;]*?\)\s*\{',utility)
        assert match,name
        opening=utility.index('{',match.start());depth=1;position=opening+1
        while depth:
            depth+=(utility[position]=='{')-(utility[position]=='}');position+=1
        functions.append(utility[match.start():position])
    support=tmp_path/'support.c'
    support.write_text('#include "'+(ROOT/'src/dlw_common.h').as_posix()+'"\n'+'\n'.join(functions))
    exe=tmp_path/'context.exe';script=tmp_path/'run.cmd'
    script.write_text('@echo off\ncall tools\\setup_msvc.bat || exit /b 1\n'
      f'cl /nologo /TC /MT /O2 /Oi- /Gy /W4 /WX /Fo"{tmp_path}/" /Fe"{exe}" '
      f'tests\\chapter_context_harness.c src\\game\\dlw_chapter_context.c src\\core\\dlw_chapter_core.c '
      f'src\\core\\dlw_json_reader.c src\\dlw_sha256.c src\\dlw_path_security.c '
      f'src\\dlw_project_owner_identity.c "{support}" /link /OPT:REF kernel32.lib user32.lib || exit /b 1\n')
    build=subprocess.run(['cmd','/d','/c',str(script)],cwd=ROOT,capture_output=True,text=True,timeout=90)
    assert build.returncode==0,build.stdout+build.stderr
    def result():return subprocess.run([str(exe),str(project)],capture_output=True,text=True,timeout=10)
    fields=[hashlib.sha256(invoke).hexdigest(),'a_quest.xml',hashlib.sha256(b'<A/>').hexdigest(),
            'b_quest.xml',hashlib.sha256(b'<B/>').hexdigest()]
    schema=b'DLUMA_CHAPTER_CONTENT_V1';data=len(schema).to_bytes(4,'big')+schema+len(fields).to_bytes(4,'big')
    for field in fields:
        encoded=field.encode();data+=len(encoded).to_bytes(4,'big')+encoded
    expected=hashlib.sha256(data).hexdigest()
    got=result();assert got.returncode==0,got.stdout+got.stderr
    assert got.stdout.strip()==expected+' 1 one'
    (quest/'b_quest.xml').write_bytes(b'<CHANGED/>')
    changed=result();assert changed.returncode==0 and not changed.stdout.startswith(expected)
    (quest/'bad name_quest.xml').write_bytes(b'<X/>')
    assert result().returncode==4
