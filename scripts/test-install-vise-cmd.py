#!/usr/bin/env python3
"""End-to-end tests for Install-VISE.cmd upgrade and uninstall (Windows only)."""

from __future__ import annotations

import hashlib
import importlib.util
import json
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

    def run_installer(self, verb: str, expected: int = 0, *options: str) -> str:
        res = subprocess.run(
            ["cmd.exe", "/c", str(self.bundle / INSTALLER.name), verb, str(self.runner), *options],
            capture_output=True,
            stdin=subprocess.DEVNULL,
            timeout=120,
        )
        output = (res.stdout + res.stderr).decode("utf-8", "replace")
        self.assertEqual(res.returncode, expected, output)
        return output

    def test_auto_detection_lists_americas_launcher_runner_patterns(self) -> None:
        self.make_bundle("1")
        sources = self.root / "local" / "AmericasLauncher" / "sources"
        releases = []
        for prefix in ("larp", "scarlett", "thanos", "kittygasm", "dilih", "jaxe",
                       "vodka", "gimzzy", "minixs", "darner", "victory", "oceandrive"):
            release = sources / prefix / "target" / "release"
            release.mkdir(parents=True)
            (release / f"{prefix.upper()}-custom.exe").touch()
            releases.append(release)

        # Select a raw folder first and then paste a detected target at the retry prompt.
        raw = self.root / "raw"
        raw.mkdir()
        (raw / "game_scarlett_master.exe").touch()
        result = subprocess.run(
            ["cmd.exe", "/c", str(self.bundle / INSTALLER.name)],
            env=dict(os.environ, LOCALAPPDATA=str(self.root / "local")),
            input=f"1\n{raw}\n{releases[0]}\n\n\n0\n",
            text=True,
            capture_output=True,
            timeout=120,
        )
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 0, output)
        for release in releases:
            self.assertIn(str(release), output)
        self.assertIn("Raw GTA VI game data folder selected", output)
        self.assertIn("[Y/n] Install built-in trainer menu", output)
        self.assertTrue((releases[0] / "plugins" / "vise-menu.asi").is_file())
        self.assertFalse((raw / "xinput1_4.dll").exists())

    def test_explicit_target_rejects_raw_data_markers(self) -> None:
        self.make_bundle("1")
        (self.runner / "larp.exe").rename(self.runner / "unrelated.exe")
        for marker in ("common.RPF", "game_scarlett_master.exe", "bin"):
            with self.subTest(marker=marker):
                path = self.runner / marker
                if marker == "bin":
                    path.mkdir()
                else:
                    path.touch()
                output = self.run_installer("/install", 1)
                self.assertIn("Raw GTA VI game data folder selected", output)
                self.assertIn("Select the runner folder", output)
                self.assertFalse(self.exists("xinput1_4.dll"))
                if path.is_dir():
                    path.rmdir()
                else:
                    path.unlink()

    def test_interactive_trainer_opt_out(self) -> None:
        self.make_bundle("1")
        result = subprocess.run(
            ["cmd.exe", "/c", str(self.bundle / INSTALLER.name), str(self.runner)],
            input="n\n\n", text=True, capture_output=True, timeout=120,
        )
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 0, output)
        self.assertIn("[Y/n] Install built-in trainer menu", output)
        self.assertIn("VISE INSTALLED SUCCESSFULLY", output)
        self.assertNotIn("Press F4", output)
        self.assertFalse(self.exists("plugins/vise-menu.asi"))
        self.assertTrue(self.exists("xinput1_4.dll"))

    def test_no_trainer_flag_and_install_defaults(self) -> None:
        self.make_bundle("1")
        (self.bundle / "vise.ini").write_text(
            "[vise]\nlog_level = debug\nenable_overlay = false\n[luau]\nmax_scripts = 8\n",
            encoding="utf-8",
        )
        output = self.run_installer("/install", 0, "--no-trainer")
        self.assertFalse(self.exists("plugins/vise-menu.asi"))
        self.assertTrue(self.exists("xinput1_4.dll"))
        ini = self.read("vise.ini")
        self.assertIn("log_level = debug", ini)
        self.assertIn("enable_overlay = true", ini)
        self.assertIn("[luau]\nmax_scripts = 32", ini)
        self.assertNotIn("enable_overlay = false", ini)
        self.assertNotIn("max_scripts = 8", ini)
        self.assertIn(f"Drop .asi mods into {self.runner / 'plugins'}", output)
        self.assertIn(f"Drop .luau scripts into {self.runner / 'scripts'}", output)
        self.assertIn("Another loader's xinput1_4.dll", output)

    def test_in_place_trainer_opt_out_disables_extracted_plugin(self) -> None:
        self.make_bundle("1")
        shutil.copytree(self.bundle, self.runner, dirs_exist_ok=True)
        self.bundle = self.runner
        blocked_manifest = self.runner / ".vise-install-manifest.json"
        blocked_manifest.mkdir()
        self.run_installer("/install", 1, "--no-trainer")
        self.assertEqual(self.read("plugins/vise-menu.asi"), "menu 1")
        self.assertFalse(self.exists("plugins/.disabled/vise-menu.asi"))
        blocked_manifest.rmdir()

        output = self.run_installer("/install", 0, "--no-trainer")
        self.assertIn("Moved the bundled trainer", output)
        self.assertFalse(self.exists("plugins/vise-menu.asi"))
        self.assertEqual(self.read("plugins/.disabled/vise-menu.asi"), "menu 1")
        ini = self.read("vise.ini")
        self.assertIn("enable_overlay = true", ini)
        self.assertIn("max_scripts = 32", ini)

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

    def test_one_click_upgrade_from_cli_preserves_edits_and_retires_records(self) -> None:
        self.make_bundle("1")
        files = []
        for rel in ("vise_core.dll", "xinput1_4.dll", "plugins/vise-menu.asi",
                    "scripts/mymod.luau", "scripts/lib/util.luau"):
            data = (self.bundle / rel).read_bytes()
            self.write(rel, data.decode())
            files.append({"path": rel, "sha256": hashlib.sha256(data).hexdigest()})
        cli_record = ".vise-manage-manifest.json"
        self.write(cli_record, json.dumps({
            "schema": "vise.manage-manifest.v1", "platform": "windows", "files": files,
        }))
        self.write("scripts/lib/util.luau", "my edits")
        self.install("2")
        self.assertEqual(self.read("scripts/lib/util.luau"), "my edits")
        self.assertEqual(self.read("scripts/mymod.luau"), "-- mymod 2")
        self.assertFalse(list(self.runner.rglob("*.pre-vise.bak")))
        self.run_installer("/uninstall")
        self.assertEqual(self.read("scripts/lib/util.luau"), "my edits")
        self.assertFalse(self.exists("scripts/mymod.luau"))
        self.assertFalse(self.exists(cli_record))

    def test_in_place_install_tracks_only_verified_bundle_files(self) -> None:
        self.make_bundle("1")
        (self.bundle / "vise.ini").write_text("[vise]\nlog_level = debug\n", encoding="utf-8")
        sums = "".join(
            f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(self.bundle).as_posix()}\n"
            for p in self.bundle.rglob("*") if p.is_file()
        )
        (self.bundle / "SHA256SUMS.txt").write_text(sums, encoding="utf-8")
        shutil.copytree(self.bundle, self.runner, dirs_exist_ok=True)
        self.bundle = self.runner
        local = (
            "scripts/personal.luau", "scripts/.data/personal.json", "plugins/local.asi",
            "plugins/vise-vfs.asi", "mods/stream/custom.ztd", "mods/README.txt",
            "tools/private.py", "profiles/custom.json",
        )
        for path in local:
            self.write(path, "personal")
        self.run_installer("/install")
        self.assertIn("log_level = debug", self.read("vise.ini"))
        self.assertIn("enable_overlay = true", self.read("vise.ini"))
        self.assertIn("max_scripts = 32", self.read("vise.ini"))
        self.run_installer("/install")
        manifest = json.loads(self.read(".vise-install-manifest.json"))
        self.assertTrue(set(local).isdisjoint(manifest["installed_files"]))
        self.assertIn("scripts/mymod.luau", manifest["installed_files"])
        self.run_installer("/uninstall")
        for path in local:
            self.assertEqual(self.read(path), "personal")
        self.assertFalse(self.exists("scripts/mymod.luau"))
        self.assertFalse(self.exists("plugins/vise-menu.asi"))
        self.assertFalse(self.exists("vise_core.dll"))
        self.assertFalse(self.exists("vise.ini"))

    def test_legacy_manifest_cannot_remove_runner_or_mod_data(self) -> None:
        self.install("1")
        name = ".vise-install-manifest.json"
        manifest = json.loads(self.read(name))
        personal = ("saves/slot.dat", "runner.ini", "scripts/.data/progress.json",
                    "mods/stream/custom.ztd", "plugins/own.asi.pre-vise.bak")
        for path in personal:
            self.write(path, "personal")
            manifest["installed_files"].append(path)
            manifest["file_hashes"][path] = hashlib.sha256(b"personal").hexdigest()
        self.write(name, json.dumps(manifest))
        self.run_installer("/uninstall")
        for path in personal:
            self.assertEqual(self.read(path), "personal")
        self.assertFalse(self.exists("vise_core.dll"))

    def test_mod_readmes_and_assets_stay_user_owned(self) -> None:
        self.write("mods/README.txt", "my instructions")
        self.write("mods/stream/custom.ztd", "my asset")
        self.make_bundle("1")
        (self.bundle / "mods/stream").mkdir(parents=True)
        (self.bundle / "mods/README.txt").write_bytes(b"bundled instructions")
        (self.bundle / "mods/stream/custom.ztd").write_bytes(b"unrelated asset")
        self.run_installer("/install")
        self.assertEqual(self.read("mods/README.txt"), "my instructions")
        self.assertEqual(self.read("mods/stream/custom.ztd"), "my asset")
        self.write("mods/stream/README.txt", "edited instructions")
        self.run_installer("/uninstall")
        self.assertEqual(self.read("mods/README.txt"), "my instructions")
        self.assertEqual(self.read("mods/stream/README.txt"), "edited instructions")
        self.assertEqual(self.read("mods/stream/custom.ztd"), "my asset")

    def test_preexisting_config_and_backup_survive_uninstall(self) -> None:
        self.write("vise.ini", "[vise]\ntick_hz=47\n")
        self.write("vise.ini.bak", "user backup")
        self.install("1")
        self.install("2")
        self.run_installer("/uninstall")
        self.assertEqual(self.read("vise.ini"), "[vise]\ntick_hz=47\n")
        self.assertEqual(self.read("vise.ini.bak"), "user backup")

    def test_edited_config_survives_upgrade_and_uninstall(self) -> None:
        self.install("1")
        self.write("vise.ini", "[vise]\ntick_hz=48\n")
        self.install("2")
        self.run_installer("/uninstall")
        self.assertEqual(self.read("vise.ini"), "[vise]\ntick_hz=48\n")

    def test_unedited_installer_config_is_removed(self) -> None:
        self.install("1")
        self.install("2")
        self.run_installer("/uninstall")
        self.assertFalse(self.exists("vise.ini"))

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

    def test_late_write_failure_rolls_back_upgrade_and_starter_retirement(self) -> None:
        self.make_bundle("1")
        (self.bundle / "scripts/reminder.luau").write_bytes(b"old starter")
        self.run_installer("/install")
        self.move("plugins/vise-menu.asi", "plugins/.disabled/vise-menu.asi")
        self.write("tools", "file blocks new directory")

        def inventory() -> dict:
            return {p.relative_to(self.runner): p.read_bytes()
                    for p in self.runner.rglob("*") if p.is_file()}

        before = inventory()
        self.make_bundle("2")
        (self.bundle / "scripts/new.luau").write_bytes(b"new")
        (self.bundle / "tools").mkdir()
        (self.bundle / "tools/tool.py").write_bytes(b"tool")
        self.run_installer("/install", expected=3)
        self.assertEqual(inventory(), before)

    def test_locked_manifest_restores_upgrade_and_retry_cleans_snapshots(self) -> None:
        self.install("1")
        self.make_bundle("2")
        manifest = self.runner / ".vise-install-manifest.json"
        previous = manifest.read_bytes()
        with manifest.open("rb"):
            output = self.run_installer("/install", expected=3)
        self.assertIn("Rolling back", output)
        self.assertEqual(self.read("vise_core.dll"), "core 1")
        self.assertEqual(self.read("plugins/vise-menu.asi"), "menu 1")
        self.assertEqual(self.read("scripts/mymod.luau"), "-- mymod 1")
        self.assertEqual(manifest.read_bytes(), previous)
        self.run_installer("/install")
        self.assertEqual(self.read("vise_core.dll"), "core 2")
        self.assertEqual(self.read("scripts/mymod.luau"), "-- mymod 2")
        self.assertFalse(list(self.runner.rglob(".vise-old-*")))
        self.assertFalse(list(self.runner.rglob(".vise-new-*")))

    def test_manifest_failure_rolls_back_fresh_install(self) -> None:
        self.make_bundle("1")
        (self.runner / ".vise-install-manifest.json").mkdir()
        self.run_installer("/install", expected=1)
        self.assertEqual([p.name for p in self.runner.rglob("*") if p.is_file()], ["larp.exe"])

    def test_checksums_before_upgrade(self) -> None:
        self.install("1")
        self.make_bundle("2")
        sums = self.bundle / "SHA256SUMS.txt"
        lines = [f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(self.bundle).as_posix()}\n"
                 for p in self.bundle.rglob("*") if p.is_file()]
        sums.write_text("".join(lines))
        plugin = self.bundle / "plugins/vise-menu.asi"
        plugin.write_bytes(b"bad")
        self.assertIn("SHA256SUMS.txt", self.run_installer("/install", expected=1))
        self.assertEqual(self.read("vise_core.dll"), "core 1")
        plugin.write_bytes(b"menu 2")
        extra = self.bundle / "plugins/extra.asi"
        extra.write_bytes(b"extra")
        self.assertIn("no checksum", self.run_installer("/install", expected=1))
        self.assertFalse(self.exists("plugins/extra.asi"))
        extra.unlink()
        self.run_installer("/install")
        self.assertEqual(self.read("vise_core.dll"), "core 2")

    def test_disabled_proxy_upgrade_and_uninstall(self) -> None:
        self.write("xinput1_4.dll", "original")
        self.install("1")
        self.move("xinput1_4.dll", "xinput1_4.dll.off")
        self.install("2")
        self.assertFalse(self.exists("xinput1_4.dll"))
        self.assertEqual(self.read("xinput1_4.dll.off"), "proxy 2")
        self.run_installer("/uninstall")
        self.assertFalse(self.exists("xinput1_4.dll.off"))
        self.assertEqual(self.read("xinput1_4.dll"), "original")

    def test_unrecorded_foreign_proxy_survives_uninstall(self) -> None:
        self.make_bundle("1")
        self.write("vise_core.dll", "core 1")
        self.write("xinput1_4.dll", "foreign")
        self.run_installer("/uninstall")
        self.assertEqual(self.read("xinput1_4.dll"), "foreign")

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

    def test_uninstall_preserves_replaced_binaries_and_untracked_plugins(self) -> None:
        self.install("1")
        self.write("vise_core.dll", "custom core")
        self.write("plugins/vise-menu.asi", "custom menu")
        self.write("plugins/vise-vfs.asi", "custom vfs")
        self.run_installer("/uninstall")
        self.assertEqual(self.read("vise_core.dll"), "custom core")
        self.assertEqual(self.read("plugins/vise-menu.asi"), "custom menu")
        self.assertEqual(self.read("plugins/vise-vfs.asi"), "custom vfs")

    def test_local_binaries_backed_up_before_one_click_upgrade(self) -> None:
        self.write("plugins/vise-menu.asi", "manual menu")
        self.install("1")
        self.assertEqual(self.read("plugins/vise-menu.asi.pre-vise.bak"), "manual menu")
        self.install("2")
        self.assertFalse(self.exists("plugins/vise-menu.asi.pre-vise.bak-2"))
        self.move("plugins/vise-menu.asi", "plugins/.disabled/vise-menu.asi")
        self.write("plugins/.disabled/vise-menu.asi", "disabled edit")
        self.write("vise_core.dll", "custom core")
        self.install("3")
        self.assertEqual(self.read("plugins/.disabled/vise-menu.asi"), "menu 3")
        self.assertEqual(self.read("vise_core.dll"), "core 3")
        self.run_installer("/uninstall")
        self.assertFalse(self.exists("plugins/.disabled/vise-menu.asi"))
        self.assertFalse(self.exists("vise_core.dll"))
        self.assertEqual(self.read("plugins/.disabled/vise-menu.asi.pre-vise.bak"), "disabled edit")
        self.assertEqual(self.read("vise_core.dll.pre-vise.bak"), "custom core")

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
