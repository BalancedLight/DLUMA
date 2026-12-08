from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOL = Path(__file__).resolve().parents[1] / "tools" / "generate_throwable_audio.py"
sys.path.insert(0, str(TOOL.parent))
from generate_throwable_audio import apply_cast_sound, cast_sound_field


CAST = "sfx_test_cast.wav"
FIELD = b'ThrowEndSound("sfx_test_cast.wav");'
BLOCK = (
    b'    Item("Caster", CategoryType_Throwable)\r\n'
    b'    {\r\n'
    b'        ThrowLoopSound("hold.wav");\r\n'
    b'        AnotherItemToThrow("Payload");\r\n'
    b'    }\r\n'
)
PAYLOAD = BLOCK.replace(b'"Caster"',b'"Payload"').replace(
    b'ThrowLoopSound("hold.wav");', b'ThrowFlySound("flight.wav");'
)


class AuthoringTests(unittest.TestCase):
    def test_field_alias(self):
        self.assertEqual(cast_sound_field(CAST).encode(),FIELD)
        for bad in ("", "../fire.wav", "sub/fire.wav", "name.ogg", 'x".wav', "a"*64+".wav", "x.wav\n"):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                cast_sound_field(bad)

    def test_only_carried_script_changes_and_is_idempotent(self):
        script = b'\xef\xbb\xbfsub main()\r\n{\r\n' + BLOCK + PAYLOAD + b'}\r\n'
        out = apply_cast_sound(script,"Caster",CAST)
        inserted = b'        '+FIELD+b'\r\n'
        self.assertEqual(out.count(FIELD),1)
        self.assertEqual(out.replace(inserted,b'',1),script)
        self.assertTrue(out.endswith(PAYLOAD+b'}\r\n'))
        self.assertEqual(apply_cast_sound(out,"Caster",CAST),out)

    def test_handles_comments_and_strings(self):
        script = (b'// Item("Caster", CategoryType_Throwable) { }\n'
                  b'/* Item("Caster", CategoryType_Throwable) { } */\n'
                  + BLOCK.replace(b'ThrowLoopSound("hold.wav");',
                    b'Name("literal \\"ThrowEndSound\\" ); }"); // ThrowEndSound("test.wav");'))
        out = apply_cast_sound(script,"Caster",CAST)
        self.assertEqual(out.count(FIELD),1)

    def test_empty_and_nonempty_existing_slots(self):
        old = BLOCK.replace(b'ThrowLoopSound("hold.wav");', b'ThrowEndSound("other.wav");')
        with self.assertRaises(ValueError):
            apply_cast_sound(old,"Caster",CAST)
        self.assertEqual(apply_cast_sound(old,"Caster",CAST,replace=True), old.replace(b"other.wav",CAST.encode()))
        empty = old.replace(b"other.wav",b"")
        self.assertEqual(apply_cast_sound(empty,"Caster",CAST),old.replace(b"other.wav",CAST.encode()))

    def test_ambiguous_missing_malformed_and_wrong_category(self):
        for bad in (BLOCK+BLOCK, BLOCK+BLOCK.replace(b"Caster",b"caster"), PAYLOAD,
                    BLOCK.replace(b"CategoryType_Throwable",b"CategoryType_Weapon"),
                    BLOCK[:BLOCK.rindex(b"}")], BLOCK + b"/*", BLOCK + b'"bad',
                    BLOCK.replace(b'ThrowLoopSound("hold.wav");',FIELD+FIELD)):
            with self.subTest(script=bad), self.assertRaises(ValueError):
                apply_cast_sound(bad,"Caster",CAST)

    def test_cli_will_not_overwrite_input_or_output(self):
        with tempfile.TemporaryDirectory() as d:
            source, dest = Path(d)/"input.scr", Path(d)/"output.scr"
            source.write_bytes(BLOCK)
            cmd = [sys.executable, str(TOOL), "--input", str(source), "--item", "Caster", "--cast", CAST, "--output"]
            p = subprocess.run(cmd+[str(dest)],capture_output=True)
            self.assertEqual(p.returncode,0,p.stderr)
            self.assertIn(FIELD,dest.read_bytes())
            self.assertNotEqual(subprocess.run(cmd+[str(dest)],capture_output=True).returncode,0)
            self.assertNotEqual(subprocess.run(cmd+[str(source)],capture_output=True).returncode,0)
            self.assertEqual(source.read_bytes(),BLOCK)


if __name__ == "__main__":
    unittest.main()
