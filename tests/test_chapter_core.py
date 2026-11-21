from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parents[1]
def test_chapter_validation(tmp_path):
 exe=tmp_path/'chapter.exe'; script=tmp_path/'run.cmd'
 script.write_text('@echo off\ncall tools\\setup_msvc.bat || exit /b 1\n'
  f'cl /nologo /TC /MT /W4 /WX /Fo"{tmp_path}/" /Fe"{exe}" tests\\chapter_core_harness.c src\\core\\dlw_chapter_core.c src\\core\\dlw_json_reader.c || exit /b 1\n'
  f'"{exe}"\nexit /b %errorlevel%\n')
 result=subprocess.run(['cmd.exe','/d','/c',str(script)],cwd=ROOT,capture_output=True,text=True,timeout=90)
 assert result.returncode==0,result.stdout+result.stderr
