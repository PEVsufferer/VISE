#!/usr/bin/env python3
"""End-to-end tests for Install-VISE.cmd upgrade and uninstall (Windows only)."""

from __future__ import annotations

import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

INSTALLER = Path(__file__).resolve().parent / "Install-VISE.cmd"
MANAGE = INSTALLER.with_name("vise-manage.py")

_spec = importlib.util.spec_from_file_location("test_vise_manage", MANAGE.with_name("test-vise-manage.py"))
_manage_tests = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_manage_tests)


@unittest.skipUnless(os.name == "nt", "Install-VISE.cmd runs only on Windows")
class InstallViseCmdTests(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.bundle = self.root / "bundle"
        self.runner = self.root / "runner"
        self.runner.mkdir()
        (self.runner / "larp.exe").write_bytes(b"stub")

    def make_bundle(self, version: str) -> None:
        if self.bundle.exists():
            shutil.rmtree(self.bundle)
        files = {
            "xinput1_4.dll": f"proxy {version}",
            "vise_core.dll": f"core {version}",
            "plugins/vise-menu.asi": f"menu {version}",
            "scripts/mymod.luau": f"-- mymod {version}",
            "scripts/lib/util.luau": f"-- util {version}",
            "scripts/examples/reminder.luau": f"-- reminder {version}",
        }
        for rel, text in files.items():
            path = self.bundle / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(text.encode())
        shutil.copy(INSTALLER, self.bundle / INSTALLER.name)

    def run_installer(self, verb: str) -> str:
        res = subprocess.run(
            ["cmd.exe", "/c", str(self.bundle / INSTALLER.name), verb, str(self.runner)],
            capture_output=True,
            stdin=subprocess.DEVNULL,
            timeout=120,
        )
        output = (res.stdout + res.stderr).decode("utf-8", "replace")
        self.assertEqual(res.returncode, 0, output)
        return output

    def install(self, version: str) -> str:
        self.make_bundle(version)
        return self.run_installer("/install")

    def install_with_manage(self, version: str) -> None:
        self.make_bundle(version)
        for rel in ("xinput1_4.dll", "vise_core.dll", "plugins/vise-menu.asi"):
            # vise-manage rejects a binary that is not a PE64 image
            (self.bundle / rel).write_bytes(_manage_tests.build_minimal_pe64([f"v{version}"]))
        res = subprocess.run(
            [sys.executable, str(MANAGE), "install", "--platform", "windows",
             "--target", str(self.runner), "--bundle", str(self.bundle)],
            capture_output=True,
            text=True,
            timeout=120,
        )
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)

    def assert_upgraded_cleanly(self, version: str) -> None:
        self.assertEqual(self.read("scripts/mymod.luau"), f"-- mymod {version}")
        self.assertEqual(self.read("scripts/lib/util.luau"), f"-- util {version}")
        self.assertEqual(sorted(p.name for p in self.runner.rglob("*.pre-vise.bak*")), [])

    def test_vise_manage_upgrade_between_two_cmd_installs(self) -> None:
        self.install("1")
        self.install_with_manage("2")
        self.assert_upgraded_cleanly("2")
        self.install("3")
        self.assert_upgraded_cleanly("3")
        self.run_installer("/uninstall")
        self.assertFalse(self.exists("xinput1_4.dll"))
        self.assertFalse(self.exists("scripts/mymod.luau"))

    def test_cmd_upgrade_between_two_vise_manage_installs(self) -> None:
        self.install_with_manage("1")
        self.install("2")
        self.assert_upgraded_cleanly("2")
        self.install_with_manage("3")
        self.assert_upgraded_cleanly("3")
        self.run_installer("/uninstall")
        self.assertFalse(self.exists("xinput1_4.dll"))
        self.assertFalse(self.exists("scripts/mymod.luau"))
        self.assertFalse(self.exists(".vise-manage-manifest.json"))

    def read(self, rel: str) -> str:
        return (self.runner / rel).read_text()

    def write(self, rel: str, text: str) -> None:
        path = self.runner / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(text.encode())

    def move(self, source: str, dest: str) -> None:
        (self.runner / dest).parent.mkdir(parents=True, exist_ok=True)
        (self.runner / source).rename(self.runner / dest)

    def exists(self, rel: str) -> bool:
        return (self.runner / rel).exists()

    def test_edited_script_survives_upgrades_and_uninstall(self) -> None:
        self.install("1")
        self.write("scripts/lib/util.luau", "-- my edit")

        for version in ("2", "3"):
            self.install(version)
            self.assertEqual(self.read("scripts/lib/util.luau"), "-- my edit")
            self.assertEqual(self.read("scripts/mymod.luau"), f"-- mymod {version}")

        self.run_installer("/uninstall")
        self.assertEqual(self.read("scripts/lib/util.luau"), "-- my edit")
        self.assertFalse(self.exists("scripts/mymod.luau"))
        self.assertFalse(self.exists("scripts/examples/reminder.luau"))
        self.assertFalse(self.exists("vise_core.dll"))
        self.assertFalse(self.exists("xinput1_4.dll"))

    def test_disabled_items_stay_disabled(self) -> None:
        self.install("1")
        self.move("plugins/vise-menu.asi", "plugins/.disabled/vise-menu.asi")
        self.move("scripts/mymod.luau", "scripts/.disabled/mymod.luau")

        self.install("2")
        self.assertFalse(self.exists("plugins/vise-menu.asi"))
        self.assertFalse(self.exists("scripts/mymod.luau"))
        self.assertEqual(self.read("plugins/.disabled/vise-menu.asi"), "menu 2")
        self.assertEqual(self.read("scripts/.disabled/mymod.luau"), "-- mymod 2")

        self.run_installer("/uninstall")
        self.assertFalse(self.exists("plugins/.disabled/vise-menu.asi"))
        self.assertFalse(self.exists("scripts/.disabled/mymod.luau"))

    def test_edited_disabled_script_survives(self) -> None:
        self.install("1")
        self.move("scripts/mymod.luau", "scripts/.disabled/mymod.luau")
        self.write("scripts/.disabled/mymod.luau", "-- my edit")

        self.install("2")
        self.run_installer("/uninstall")
        self.assertEqual(self.read("scripts/.disabled/mymod.luau"), "-- my edit")

    def test_script_without_install_record_is_backed_up(self) -> None:
        self.write("scripts/mymod.luau", "-- unknown origin")
        self.install("1")
        self.assertEqual(self.read("scripts/mymod.luau"), "-- mymod 1")
        self.assertEqual(self.read("scripts/mymod.luau.pre-vise.bak"), "-- unknown origin")

    def test_upgrade_keeps_vise_toggled_off(self) -> None:
        self.install("1")
        self.move("xinput1_4.dll", "xinput1_4.dll.off")

        self.install("2")
        self.assertFalse(self.exists("xinput1_4.dll"))
        self.assertEqual(self.read("xinput1_4.dll.off"), "proxy 2")

        self.run_installer("/uninstall")
        self.assertFalse(self.exists("xinput1_4.dll.off"))

    def test_original_xinput_is_restored_by_uninstall(self) -> None:
        self.write("xinput1_4.dll", "original")
        self.install("1")
        self.install("2")
        self.run_installer("/uninstall")
        self.assertEqual(self.read("xinput1_4.dll"), "original")

    def test_foreign_xinput_is_never_lost(self) -> None:
        self.write("xinput1_4.dll", "first foreign")
        self.install("1")
        self.write("xinput1_4.dll", "second foreign")  # another tool replaced VISE's proxy

        self.install("2")
        self.assertEqual(self.read("xinput1_4.dll.pre-vise.bak"), "first foreign")
        self.assertEqual(self.read("xinput1_4.dll.pre-vise.bak-2"), "second foreign")

        self.write("xinput1_4.dll", "third foreign")
        self.run_installer("/uninstall")
        self.assertEqual(self.read("xinput1_4.dll"), "third foreign")
        self.assertEqual(self.read("xinput1_4.dll.pre-vise.bak"), "first foreign")

    def test_user_enabled_example_plugin_is_not_retired(self) -> None:
        self.install("1")
        self.write("plugins/hello.asi", "enabled by user")
        self.make_bundle("2")
        (self.bundle / "plugins" / ".disabled").mkdir()
        (self.bundle / "plugins" / ".disabled" / "hello.asi").write_bytes(b"hello 2")
        self.run_installer("/install")
        self.assertTrue(self.exists("plugins/hello.asi"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
