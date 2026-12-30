import hashlib
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import payload


class CleanPayloadTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="lumen-payload-")
        self.root = Path(self.temporary.name)
        self.runtime = self.root / "runtime"
        self.runtime.mkdir()
        names = payload.ROOT_FILES | {"Qt6Core.dll", "platforms/qwindows.dll", "tls/qschannelbackend.dll"}
        names |= {"jars/" + name for name in payload.JARS}
        names |= {"licenses/test/LICENSE", "licenses/runtime-packages.json"}
        for name in names:
            file = self.runtime / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(b"fixture\n")

    def tearDown(self):
        self.temporary.cleanup()

    def create(self):
        payload.make_payload(self.runtime, self.root / "output", "1.0.4", self.root / "manifest.json", self.root / "files.iss")

    def test_clean_payload_preserves_input_and_copies_only_runtime(self):
        before = {p.relative_to(self.runtime): p.read_bytes() for p in self.runtime.rglob("*") if p.is_file()}
        self.create()
        after = {p.relative_to(self.runtime): p.read_bytes() for p in self.runtime.rglob("*") if p.is_file()}
        self.assertEqual(before, after)
        output = self.root / "output"
        self.assertFalse((output / "portable.txt").exists())
        self.assertFalse((output / ".lumen-package").exists())
        self.assertTrue((output / ".lumen-installed").is_file())
        self.assertEqual((output / "LICENSE").read_bytes(), b"fixture\n")
        self.assertEqual((output / "licenses/test/LICENSE").read_bytes(), b"fixture\n")
        self.assertIn("https://t.me/Project_Lumen", (output / "README.txt").read_text(encoding="utf-8"))
        entries = json.loads((self.root / "manifest.json").read_text())["files"]
        self.assertEqual(len(entries), sum(p.is_file() for p in output.rglob("*")))
        for entry in entries:
            self.assertEqual(hashlib.sha256((output / entry["path"]).read_bytes()).hexdigest(), entry["sha256"])
        include = (self.root / "files.iss").read_text(encoding="utf-8-sig")
        self.assertNotIn("*", include)
        self.assertNotIn("portable.txt", include)

    def test_user_files_are_rejected_before_copying(self):
        for name in ("accounts.json", "lumen.cfg", "mcp-access.dat", "instances/test/instance.cfg", "logs/latest.log"):
            with self.subTest(name=name):
                path = self.runtime / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("user data")
                with self.assertRaisesRegex(ValueError, "User data"):
                    self.create()
                self.assertFalse((self.root / "output").exists())
                path.unlink()
                while path.parent != self.runtime:
                    path = path.parent
                    path.rmdir()

    def test_test_tools_and_unrecognized_files_are_rejected(self):
        for name in ("LauncherTests.exe", "debug.pdb", "private.txt", "screenshot.png", "imageformats/notes.txt", "jars/extra.jar"):
            with self.subTest(name=name):
                path = self.runtime / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("not runtime")
                with self.assertRaises(ValueError):
                    self.create()
                self.assertFalse((self.root / "output").exists())
                path.unlink()

    def test_nonempty_destination_is_never_cleaned_or_overwritten(self):
        output = self.root / "output"
        output.mkdir()
        sentinel = output / "world.zip"
        sentinel.write_bytes(b"precious")
        with self.assertRaisesRegex(ValueError, "empty"):
            self.create()
        self.assertEqual(list(output.iterdir()), [sentinel])
        self.assertEqual(sentinel.read_bytes(), b"precious")

    def test_missing_essential_runtime_is_rejected(self):
        (self.runtime / "tls/qschannelbackend.dll").unlink()
        with self.assertRaisesRegex(ValueError, "Missing required"):
            self.create()
        self.assertFalse((self.root / "output").exists())

    def test_runtime_marker_is_mandatory(self):
        (self.runtime / ".lumen-package").unlink()
        with self.assertRaisesRegex(ValueError, "fresh package"):
            self.create()

    def test_version_cannot_escape_output_or_script(self):
        with self.assertRaisesRegex(ValueError, "Invalid release"):
            payload.make_payload(self.runtime, self.root / "output", '../"', self.root / "m", self.root / "i")
        self.assertFalse((self.root / "output").exists())

    def test_minor_release_version_is_preserved(self):
        payload.make_payload(self.runtime, self.root / "output", "1.1", self.root / "manifest.json", self.root / "files.iss")
        self.assertEqual(json.loads((self.root / "manifest.json").read_text())["version"], "1.1")

    def test_skin_adapters_are_required_and_local_skins_are_private(self):
        archive = self.runtime / "skin-loaders.zip"
        archive.unlink()
        with self.assertRaisesRegex(ValueError, "Missing required"):
            self.create()
        self.assertFalse((self.root / "output").exists())
        archive.write_bytes(b"fixture\n")
        skin = self.runtime / "local-skins" / "current.json"
        skin.parent.mkdir()
        skin.write_text('{}')
        with self.assertRaisesRegex(ValueError, "User data"):
            self.create()
        self.assertFalse((self.root / "output").exists())

    def test_reparse_points_are_rejected_without_traversing_them(self):
        original = payload.is_link
        with patch.object(payload, "is_link", side_effect=lambda path: path.name == "licenses" or original(path)):
            with self.assertRaisesRegex(ValueError, "Reparse"):
                self.create()
        self.assertFalse((self.root / "output").exists())

    def test_installer_has_no_recursive_delete_or_elevation(self):
        source = Path(__file__).with_name("Lumen.iss").read_text(encoding="utf-8-sig")
        self.assertIn("PrivilegesRequired=lowest", source)
        self.assertIn("WizardBackColor=#000000", source)
        self.assertIn("CloseApplications=no", source)
        self.assertIn("skipifsilent", source)
        for banned in ("[UninstallDelete]", "[InstallDelete]", "DelTree(", "PrivilegesRequired=admin", "regserver"):
            self.assertNotIn(banned, source)
        self.assertNotIn("Lumen_Launcher", source)
        self.assertNotIn("ExpandConstant('{userprofile}')", source)
        self.assertIn("https://t.me/Project_Lumen", source)

    def test_welcome_copy_stays_minimal_in_all_languages(self):
        source = Path(__file__).with_name("Lumen.iss").read_text(encoding="utf-8-sig")
        for line in source.splitlines():
            if ".WelcomeLabel2=" in line:
                caption = line.split("=", 1)[1]
                self.assertNotIn("%n", caption)
                self.assertLess(len(caption), 40)
                self.assertIn("Minecraft Java", caption)
        self.assertIn("WelcomeLabel2.Caption := SetupMessage(msgWelcomeLabel2)", source)

    def test_language_choice_is_visible_on_every_interactive_start(self):
        source = Path(__file__).with_name("Lumen.iss").read_text(encoding="utf-8-sig")
        self.assertIn("ShowLanguageDialog=yes", source)
        self.assertIn("UsePreviousLanguage=yes", source)
        for language in ("ru", "en", "uk"):
            self.assertIn(f'Name: "{language}"; MessagesFile:', source)

    def test_all_custom_and_overridden_messages_are_translated(self):
        source = Path(__file__).with_name("Lumen.iss").read_text(encoding="utf-8-sig")
        sections = {"[Messages]": {}, "[CustomMessages]": {}}
        section = ""
        for line in source.splitlines():
            if line.startswith("["):
                section = line
            elif section in sections and "=" in line and not line.startswith(";"):
                key, value = line.split("=", 1)
                language, name = key.split(".", 1)
                self.assertIn(language, ("ru", "en", "uk"))
                self.assertTrue(value.strip(), key)
                sections[section].setdefault(language, {})[name] = value
        for section, languages in sections.items():
            with self.subTest(section=section):
                self.assertEqual(set(languages), {"ru", "en", "uk"})
                self.assertEqual(set(languages["ru"]), set(languages["en"]))
                self.assertEqual(set(languages["ru"]), set(languages["uk"]))

    def test_redirected_output_is_rejected_before_directory_creation(self):
        original = payload.is_link
        with patch.object(payload, "is_link", side_effect=lambda path: path == self.root or original(path)):
            with self.assertRaisesRegex(ValueError, "Reparse"):
                self.create()
        self.assertFalse((self.root / "output").exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
