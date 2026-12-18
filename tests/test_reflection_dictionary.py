from pathlib import Path

import pytest

from tools.generate_reflection_dictionary import SCRIPT_CLASSES, compile_dump, declarations


def test_direct_names_ignore_editor_labels_aliases_and_nested_paths():
    rows = declarations(f'''***************** Engine classes *****************
Unit:
  m_ID (float) ""
{SCRIPT_CLASSES}
Unit:
  m_ID (ushort) "" previous name: m_OldID
  m_ID (ushort) ""
  "Display name (optional)" (string) ADVANCED m_Label
  m_List[0] (uint) ""
  m_Nested.m_ID (uint) ""
Other::Unit:
  m_ID (int) ""
''')
    assert rows == {
        ("Unit", "m_ID"): "ushort",
        ("Unit", "m_Label"): "string",
        ("Other::Unit", "m_ID"): "int",
    }


def test_conflicting_types_and_orphans_are_rejected():
    with pytest.raises(ValueError, match="conflicting"):
        declarations(f'{SCRIPT_CLASSES}\nUnit:\n  a (int) ""\n  a (float) ""')
    with pytest.raises(ValueError, match="missing class"):
        declarations(f'{SCRIPT_CLASSES}\n  a (int) ""')


def test_wrong_dump_cannot_replace_a_dictionary(tmp_path: Path):
    dump = tmp_path / "sample.txt"
    dump.write_text(f'{SCRIPT_CLASSES}\nUnit:\n  a (int) ""', encoding="ascii")
    output = tmp_path / "dluma_reflection_dictionary.inc"
    output.write_bytes(b"previous")
    with pytest.raises(ValueError, match="unrecognized"):
        compile_dump(dump, tmp_path)
    assert output.read_bytes() == b"previous"
