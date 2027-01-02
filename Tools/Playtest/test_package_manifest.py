"""Run with python Tools/Playtest/test_package_manifest.py."""
from pathlib import Path
import json
import shutil
import subprocess
import sys
import tempfile
import unittest


SCRIPT = Path(__file__).with_name("package_manifest.py")


class PackageManifestTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name).resolve()
        self.tree = self.root / "Staged Windows"
        self.tree.mkdir()
        (self.tree / "NEXTGENONE.exe").write_bytes(b"launcher")
        self.pak = self.tree / "NEXTGENONE" / "Content" / "Paks" / "game.pak"
        self.pak.parent.mkdir(parents=True)
        self.pak.write_bytes(b"cooked payload")
        (self.tree / "empty directory").mkdir()
        self.sidecar = self.root / "tree manifest.json"

    def run_cli(self, command, tree=None, sidecar=None, extra=(), ok=True):
        args = [sys.executable, str(SCRIPT), command, str(tree or self.tree), str(sidecar or self.sidecar)]
        if command == "create":
            args += ["--launcher", "NEXTGENONE.exe", "--commit", "a" * 40,
                     "--configuration", "Development", "--engine", "5.9.0"]
        result = subprocess.run(args + list(extra), text=True, capture_output=True)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return result

    def test_roundtrip(self):
        self.run_cli("create")
        contents = json.loads(self.sidecar.read_text())
        self.assertEqual(contents["status"], "PACKAGED_NOT_SMOKE_TESTED")
        self.assertEqual(contents["total_bytes"], len(b"launchercooked payload"))
        self.assertEqual(contents["launcher"], "NEXTGENONE.exe")
        self.assertNotIn(str(self.tree), self.sidecar.read_text())
        copy = self.root / "Copied tree"
        shutil.copytree(self.tree, copy)
        self.assertIn("INTEGRITY_PASS", self.run_cli("verify", tree=copy).stdout)

    def test_changed_missing_extra_content(self):
        self.run_cli("create")
        self.pak.write_bytes(b"COOKED PAYLOAD")
        self.run_cli("verify", ok=False)
        self.pak.unlink()
        self.run_cli("verify", ok=False)
        self.pak.write_bytes(b"cooked payload")
        self.run_cli("verify")
        (self.tree / "extra.ini").write_text("extra")
        self.run_cli("verify", ok=False)

    def test_no_overwrite_or_internal_sidecar(self):
        self.run_cli("create")
        original = self.sidecar.read_bytes()
        self.run_cli("create", ok=False)
        self.assertEqual(original, self.sidecar.read_bytes())
        self.run_cli("create", sidecar=self.tree / "internal.json", ok=False)

    def test_invalid_missing_path_and_traversal(self):
        self.run_cli("create", tree=self.root / "missing", ok=False)
        self.run_cli("create", extra=("--launcher", "../NEXTGENONE.exe"), ok=False)
        self.run_cli("create")
        data = json.loads(self.sidecar.read_text())
        data["launcher"] = "../NEXTGENONE.exe"
        self.sidecar.write_text(json.dumps(data))
        self.run_cli("verify", ok=False)

    def test_link_rejected(self):
        link = self.tree / "linked pak"
        try:
            link.symlink_to(self.pak)
        except (OSError, NotImplementedError):
            self.skipTest("Environment cannot create symlinks")
        self.run_cli("create", ok=False)
        link.unlink()
        self.run_cli("create")
        self.pak.unlink()
        link.symlink_to(self.tree / "NEXTGENONE.exe")
        self.run_cli("verify", ok=False)


if __name__ == "__main__":
    unittest.main()
