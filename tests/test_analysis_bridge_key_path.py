"""Native key lookup must match the diagnostic platform without copying keys."""
from pathlib import Path
import json
import os
import re
import subprocess

import pytest

ROOT=Path(__file__).resolve().parents[1]


def test_native_pipe_uses_diagnostic_protocol_namespace():
    source=(ROOT/'src/dlw_analysis_bridge.c').read_text()
    prefix=re.search(r'L"((?:\\.|[^"\\])*Analysis\.v1\.)"',source)
    assert prefix is not None
    assert json.loads('"'+prefix.group(1)+'"')==r'\\.\pipe\DLW.Analysis.v1.'


def test_native_pipe_keeps_reply_and_server_identity_until_client_closes(tmp_path):
    source = (ROOT / 'src/dlw_analysis_bridge.c').read_text()
    worker = source.split('static DWORD WINAPI dluma_analysis_bridge_worker(', 1)[1]
    worker = worker.split('static void dluma_analysis_bridge_cancel_queue(', 1)[0]
    (tmp_path / 'analysis_bridge_worker.generated.h').write_text(
        'static DWORD WINAPI dluma_analysis_bridge_worker(' + worker
    )
    exe = tmp_path / 'pipe-reply.exe'
    script = tmp_path / 'build.cmd'
    script.write_text(
        '@echo off\n'
        f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
        f'cl.exe /nologo /TC /W4 /WX /I"{tmp_path}" /Fe"{exe}" '
        f'"{ROOT / "tests/analysis_bridge_pipe_harness.c"}" /link kernel32.lib\n'
        'exit /b %errorlevel%\n'
    )
    build = subprocess.run(['cmd.exe', '/d', '/c', str(script)], cwd=tmp_path,
                           capture_output=True, text=True, timeout=90)
    assert build.returncode == 0, build.stdout + build.stderr
    run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
    assert run.returncode == 0, run.stdout + run.stderr


@pytest.fixture(scope='module')
def key_lookup(tmp_path_factory):
    directory=tmp_path_factory.mktemp('native-bridge-key')
    exe=directory/'key-path.exe'
    production=(ROOT/'src/dlw_analysis_bridge.c').read_text()
    bodies=[]
    for name in ('dluma_analysis_bridge_zero','dluma_analysis_bridge_valid_state_id','dluma_analysis_bridge_load_key'):
        match=re.search(r'static (?:void|int) '+name+r'\([^;]*?\)\s*\{',production,re.DOTALL)
        assert match is not None
        depth=1;end=match.end()
        while depth:
            if production[end]=='{':depth+=1
            elif production[end]=='}':depth-=1
            end+=1
        bodies.append(production[match.start():end])
    (directory/'analysis_bridge_key_functions.generated.h').write_text('\n'.join(bodies))
    script=directory/'build.cmd'
    script.write_text('@echo off\n'
        f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
        f'cl.exe /nologo /TC /MT /O2 /Gy /W4 /WX /wd4505 /I"{directory}" /Fo"{directory / "key.obj"}" '
        f'/Fe"{exe}" "{ROOT / "tests/analysis_bridge_key_path_fake_harness.c"}" '
        '/link /OPT:REF kernel32.lib advapi32.lib bcrypt.lib\nexit /b %errorlevel%\n')
    result=subprocess.run(['cmd.exe','/d','/c',str(script)],cwd=directory,capture_output=True,text=True,timeout=90)
    assert result.returncode==0,result.stdout+result.stderr
    return exe


@pytest.mark.parametrize('namespace,mode', [('DLWAgentAnalysis','present'),('DLUMAAgentAnalysis','absent')])
def test_native_bridge_uses_existing_diagnostic_state_namespace(key_lookup,tmp_path,namespace,mode):
    key=tmp_path/namespace/'0123456789abcdef/protected/bridge-key-v1.bin'
    key.parent.mkdir(parents=True);key.write_bytes(bytes(range(32)))
    env=os.environ.copy();env['LOCALAPPDATA']=str(tmp_path)
    result=subprocess.run([str(key_lookup),mode],env=env,capture_output=True,text=True,timeout=10)
    assert result.returncode==0,result.stdout+result.stderr
    assert 'Native analysis bridge key namespace passed' in result.stdout
