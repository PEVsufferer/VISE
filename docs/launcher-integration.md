# VISE Launcher Integration Guide

Engineering reference for integrating VISE into external launchers and runner managers (Ignition, CNF-Larp / GIMZZY wrappers, frontier mod launchers, and custom Windows/Linux runners).

VISE is MIT-licensed and never patches or redistributes runner executables or game files.

---

## 1. GitHub Releases Asset Discovery

Fetch stable releases from the GitHub Releases API:

```text
GET https://api.github.com/repos/letilav0/VISE/releases/latest
```

When listing `/releases` directly, filter out releases where `draft == true` or `prerelease == true` unless the user explicitly opted into prereleases.

### Release Asset Naming Patterns

| Platform | Asset Regex | Archive Top-Level Directory |
| --- | --- | --- |
| Windows x64 | `^VISE-Runner-Bundle-(\d+(?:\.\d+){1,3})-windows-x64\.zip$` | `VISE-Runner-Bundle-<version>-windows-x64/` |
| Linux / SteamOS x64 | `^VISE-Linux-Runner-Bundle-(\d+(?:\.\d+){1,3})-linux-x64\.tar\.gz$` | `VISE-Linux-Runner-Bundle-<version>-linux-x64/` |

Capture group `1` is the semantic version string (for example `0.3.1`). Every archive contains a single top-level directory matching the archive stem — strip that single prefix when extracting into a runner directory.

### Integrity Verification (`SHA256SUMS.txt`)

Every release bundle includes `SHA256SUMS.txt` at the bundle root in standard GNU coreutils format (`<64-char-lowercase-sha256>  <posix-relative-path>`):

```text
<sha256>  Install-VISE.cmd
<sha256>  README.md
<sha256>  plugins/hello.asi
<sha256>  plugins/vise-luau.asi
<sha256>  plugins/vise-menu.asi
<sha256>  plugins/vise-mnk.asi
<sha256>  plugins/vise-vfs.asi
<sha256>  profiles/1.0.2.1.json
<sha256>  profiles/natives.1.0.2.1.json
<sha256>  vise-bundle.json
<sha256>  vise_core.dll
<sha256>  xinput1_4.dll
...
```

Before deploying extracted files, validate every entry in `SHA256SUMS.txt` against the extracted bytes and reject any archive entry containing `..`, rooted paths, drive letters, or symlinks.

### Machine-Readable Bundle Manifest (`vise-bundle.json`)

Every Windows and Linux bundle ships a UTF-8 (no BOM) `vise-bundle.json` at the bundle root (and covered by `SHA256SUMS.txt`):

```json
{
  "schema": "vise.bundle_manifest.v1",
  "version": "0.3.1",
  "platform": "windows-x64",
  "target_build": "1.0.2.1",
  "abi": "1.1",
  "entry_proxy": "xinput1_4.dll",
  "core_library": "vise_core.dll",
  "bundled_plugins": [
    "plugins/hello.asi",
    "plugins/vise-luau.asi",
    "plugins/vise-menu.asi",
    "plugins/vise-mnk.asi",
    "plugins/vise-vfs.asi"
  ],
  "preserved_user_files": [
    "vise.ini",
    "plugins/vise-menu-settings.json",
    "plugins/vise-mnk.ini"
  ]
}
```

| Field | Type | Description |
| --- | --- | --- |
| `schema` | `string` | Always `"vise.bundle_manifest.v1"` |
| `version` | `string` | Bundle version (without leading `v`) |
| `platform` | `string` | `"windows-x64"` or `"linux-x64"` |
| `target_build` | `string` | Primary verified title build profile (e.g. `"1.0.2.1"`) |
| `abi` | `string` | VISE C ABI version (`"1.1"`) |
| `entry_proxy` | `string` | Entry binary (`"xinput1_4.dll"` on Windows, `"libvise_core.so"` on Linux) |
| `core_library` | `string` | Core runtime binary (`"vise_core.dll"` on Windows, `"libvise_core.so"` on Linux) |
| `bundled_plugins` | `string[]` | Exact relative paths of plugins packaged in this archive |
| `preserved_user_files` | `string[]` | User configuration files that launchers/installers must never overwrite on upgrade |

Launchers should copy `vise-bundle.json` into the target runner directory on install and read it back to detect the currently installed VISE version, ABI, and bundled plugin set without parsing filenames or DLL version resources.

---

## 2. File Layout, Install, Upgrade & Toggle Rules (Windows)

VISE attaches on Windows through the runner directory's `xinput1_4.dll` proxy. All paths resolve relative to the directory containing `xinput1_4.dll` (via `GetModuleFileNameW`), so process working directory (`CWD`) does not matter.

### Target Runner Directory Layout

```text
<runner-bin-dir>/                   # e.g. <Ignition>\larp\bin\, <cnf-larp>\bin\, <victory>\target\release\
├── larp.exe                        # Runner executable (untouched)
├── SDL3.dll                        # Runner dependency (untouched)
├── xinput1_4.dll                   # VISE entry proxy (or xinput1_4.dll.off when toggled off)
├── vise_core.dll                   # VISE core runtime
├── vise-bundle.json                # Installed bundle metadata (schema vise.bundle_manifest.v1)
├── vise.ini                        # User runtime config (preserved on upgrade)
├── vise.log                        # Runtime log written by vise_core.dll
├── profiles/
│   ├── 1.0.2.1.json                # PE identity + script_tick hook descriptor
│   └── natives.1.0.2.1.json        # Verified 1.0.2.1 native hash/name/RVA catalog
├── plugins/
│   ├── hello.asi                   # Sample ABI 1.1 plugin
│   ├── vise-luau.asi               # Hot-reloadable Luau runtime
│   ├── vise-menu.asi               # F4 in-game trainer menu
│   ├── vise-mnk.asi                # PC Mouse & Keyboard plugin
│   ├── vise-vfs.asi                # Runtime VFS & mods/stream/ loader
│   ├── vise-menu-settings.json     # User menu config (preserved on upgrade & uninstall)
│   ├── vise-mnk.ini                # User MnK keybinds/sensitivity (preserved on upgrade & uninstall)
│   └── .disabled/                  # Optional disabled plugins (ignored by VISE loader)
├── scripts/
│   ├── lib/*.luau                  # Shared Luau helper modules
│   ├── examples/*.luau             # Example Luau scripts
│   ├── *.luau                      # Active user & starter Luau scripts
│   └── .disabled/                  # Optional disabled Luau scripts
└── mods/
    ├── README.txt
    ├── stream/                     # Layer 2 streaming overrides & add-ons (user files preserved)
    └── <mount>/                    # Layer 1 loose mount overrides (common/, platform/, g/)
```

> **Profile directory safety:** Both `vise_core.dll` (Windows) and `libvise_core.so` (Linux) ignore `schema.json`, `*.schema.json`, and JSON Schema documents containing `"$schema"` inside `profiles/` without logging warnings.

### Safe Upgrade Rules

When upgrading an existing VISE installation in `<runner-bin-dir>`:

1. **Ensure the runner process is closed** before replacing `xinput1_4.dll`, `vise_core.dll`, or `plugins/*.asi`.
2. **Overwrite runtime & catalog files:** `xinput1_4.dll`, `vise_core.dll`, `vise-bundle.json`, `profiles/*`, bundled `plugins/*.asi`, `tools/*`.
3. **Preserve user configuration unconditionally:**
   - `vise.ini` (create default only if absent)
   - `plugins/vise-menu-settings.json`
   - `plugins/vise-mnk.ini`
   - Any additional path listed in `vise-bundle.json -> preserved_user_files`
4. **Preserve user content directories unconditionally:**
   - `mods/` and `mods/stream/` (never delete or overwrite user assets)
   - `scripts/` (never delete user `.luau` scripts; preserve `scripts/.disabled/`)
   - Third-party plugins in `plugins/` (never delete non-bundled `.asi` files or `plugins/.disabled/`)
5. **Never touch runner or save files:** runner `.exe`, `SDL3.dll`, `*.toml`, `data/`, `saves/`.

### Clean Enable / Disable Toggle (`xinput1_4.dll` <-> `xinput1_4.dll.off`)

Launchers that offer a VISE on/off switch without uninstalling should toggle the entry proxy filename:

- **Disable VISE:** rename `xinput1_4.dll` -> `xinput1_4.dll.off`.
  - Without `xinput1_4.dll` in the runner directory, Windows resolves `System32\xinput1_4.dll` directly and `vise_core.dll` never loads.
  - All plugins, scripts, mods, and settings stay intact on disk.
- **Re-enable VISE:** rename `xinput1_4.dll.off` -> `xinput1_4.dll`.
  - Before renaming, verify `xinput1_4.dll` does not already exist (if a third-party `xinput1_4.dll` was dropped in while VISE was disabled, do not silently clobber it — warn the user or back it up to `xinput1_4.dll.pre-vise.bak`).
- **Upgrading while disabled:** if `xinput1_4.dll.off` exists and `xinput1_4.dll` does not, update `xinput1_4.dll.off` instead of re-enabling VISE behind the user's back (or explicitly reflect the enabled state in launcher UI).

For per-plugin or per-script toggling, move individual files between `plugins/<name>.asi` <-> `plugins/.disabled/<name>.asi` and `scripts/<name>.luau` <-> `scripts/.disabled/<name>.luau`. This matches `tools/vise-manage.py` so CLI and GUI tools interoperate cleanly.

---

## 3. Programmatic `Install-VISE.cmd` Integration

Launchers that prefer delegating installation and cleanup to VISE's first-party installer can invoke `Install-VISE.cmd` non-interactively from the extracted bundle root:

```cmd
Install-VISE.cmd /install "C:\Path\To\Runner"
Install-VISE.cmd /uninstall "C:\Path\To\Runner"
Install-VISE.cmd /help
```

Alias flags `--install`, `-install`, `--uninstall`, `-uninstall`, `--help`, `-h`, and `/?` are also accepted. When any CLI flag is passed, `Install-VISE.cmd` never pauses for keyboard input and returns deterministic exit codes.

### Exit Codes

| Code | Meaning | Launcher Action |
| --- | --- | --- |
| `0` | Success | Refresh installed version from `vise-bundle.json` |
| `1` | Error (bad arguments, missing/invalid path, pure `.rpf` game folder rejected, permission denied, unexpected I/O failure) | Surface stderr/stdout to user; check write permissions |
| `2` | Missing bundle DLLs (`xinput1_4.dll` or `vise_core.dll` not next to `Install-VISE.cmd`) | Re-extract the full ZIP archive before invoking |
| `3` | Runner process is currently running from the target folder or DLLs are file-locked | Prompt user to close the runner and retry |
| `4` | Nothing to uninstall (`/uninstall` found no VISE files, manifest, or backup in target) | Treat as already uninstalled |

### Automatic Subfolder Redirect Rules

If a launcher passes a top-level runner or launcher folder instead of the exact binary folder, `Install-VISE.cmd` automatically resolves the true target directory in this order:

1. **Direct match:** `<dir>` already contains a primary runner executable (`larp.exe`, `larpslop.exe`, `vesper.exe`, `victory.exe`, `foxhound.exe`, `darner.exe`, `oceandrive.exe`) -> uses `<dir>`.
2. **CNF-Larp / GIMZZY / Ignition `bin\`:** `<dir>\bin\` contains a primary runner executable -> redirects to `<dir>\bin\`.
3. **Ignition root `larp\bin\`:** `<dir>\larp\bin\` contains a primary runner executable -> redirects to `<dir>\larp\bin\`.
4. **Rust runner roots:** `<dir>\target\release\` or `<dir>\target\diag\` contains a primary runner executable -> redirects there.
5. **Pure game-data guard:** if no `.exe` is present and `.rpf` files are detected, `/install` rejects the path with exit code `1` so VISE is never installed into a raw GTA VI data directory.

### Install Manifest & Backup Guarantees

- Copies `xinput1_4.dll`, `vise_core.dll`, `vise-bundle.json`, `profiles/`, `plugins/`, `scripts/`, `tools/`, and prepares `mods/` + `mods/stream/`.
- Backs up a non-VISE `xinput1_4.dll` to `xinput1_4.dll.pre-vise.bak`, or `.pre-vise.bak-2` and so on if that name holds a different file, and never overwrites an existing backup. `/uninstall` restores `.pre-vise.bak`, unless the current `xinput1_4.dll` is no longer the one VISE installed, in which case it is kept.
- Keeps scripts you edited, on upgrade and on `/uninstall`. A script that differs from the bundle and has no install record is copied to `<name>.pre-vise.bak` before an upgrade replaces it.
- Leaves plugins and scripts in `.disabled/` disabled, and updates them there.
- Backs up differing local builds of `vise_core.dll` and bundled `.asi` plugins beside the binaries before replacing them. Uninstall keeps locally changed binaries and leaves `.pre-vise.bak` copies available for manual recovery.
- Preserves existing `vise.ini`, `vise.ini.bak`, `plugins/vise-menu-settings.json`, `plugins/vise-mnk.ini`, custom mods, and custom scripts. Uninstall removes `vise.ini` only when its hash still matches a default the installer created. Older manifests without a config hash leave the file in place.
- Stages each replacement next to its destination. If installation fails before the manifest commits, the installer restores previous files in reverse order and removes newly created files. Empty directories and permanent backups can remain. If restoration fails, the installer reports the affected file and the location of any retained `.vise-old-*` copy. Keep the runner closed until recovery is complete. Forced termination or power loss can interrupt rollback.
- When installing in place, the installer uses `SHA256SUMS.txt` and previous install hashes to distinguish shipped files from personal ones. It skips unrecorded files. Only missing README files are created under `mods/`. Uninstall ignores script saves under `scripts/.data/`, mod assets, and paths outside the installer payload even if an old manifest lists them.
- Reads valid Windows `.vise-manage-manifest.json` records when upgrading or uninstalling a CLI install. The newer record supplies the hash for overlapping files. Uninstall removes both recognized records.
- Writes `.vise-install-manifest.json` (`schema: "vise.installer_manifest.v1"`, with a SHA-256 per installed file in `file_hashes`) so `/uninstall` removes only VISE-owned files (including `vise-bundle.json`) and prunes VISE subdirectories only when completely empty.

For read-only health checks, plugin/script inventories, and log diagnostics in JSON, launchers can also invoke `tools/vise-manage.py doctor --target "<dir>" --json` (see [`docs/installer-cli.md`](installer-cli.md)).

---

## 4. Coexisting With Third-Party Hooks (ViceHook, Kerosene, Custom Bridges)

Multiple modding frameworks cannot safely own `xinput1_4.dll` at the same time — overwriting `xinput1_4.dll` silently disables whichever framework was replaced, and installing competing inline detours on `scrThread_interp` (RVA `0x03DE2550`) or `IDXGISwapChain3::Present` causes crashes or double-dispatch.

### Recommended Integration Model: VISE C ABI 1.1 Bridge Plugin

Instead of replacing `xinput1_4.dll`, ship third-party hook adapters or compatibility shims (for example, a ViceHook or Kerosene loader bridge) as a **VISE C ABI 1.1 plugin** inside `plugins/*.asi`:

- **Single entry proxy:** VISE owns `xinput1_4.dll` -> `vise_core.dll`, PE image matching (`VirtualQuery` + `profiles/1.0.2.1.json`), `.pdata` native discovery (~6,805 live handlers), SEH/POSIX fault containment, and the `0x03DE2550` script-thread tick bridge.
- **Deterministic load order:** `vise_core.dll` loads every `plugins/*.asi` in lexicographical order after the title PE is matched.
- **Zero raw ABI coupling:** The bridge plugin links only against `sdk/include/vise.h` (or `vise.hpp`), negotiates ABI 1.1 at startup, and forwards native calls / ticks cleanly through `vise_host_api_v1`:

```c
#include <vise.h>

static vise_handle_t g_tick = {0, 0};

static void VISE_CALL bridge_tick(void *user, double dt_seconds)
{
    const vise_host_api_v1 *host = (const vise_host_api_v1 *)user;
    /* Drive bridged scripts safely on the title script thread; invoke natives via host->invoke_native */
    (void)host;
    (void)dt_seconds;
}

VISE_PLUGIN_EXPORT vise_status_t VISE_CALL
vise_plugin_init(const vise_host_api_v1 *host, vise_plugin_info_v1 *info)
{
    if (!host || host->abi_major != VISE_ABI_MAJOR || host->abi_minor < VISE_ABI_MINOR ||
        host->size < sizeof(vise_host_api_v1)) {
        return VISE_ERR_ABI_MISMATCH;
    }

    info->size = sizeof(*info);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = VISE_ABI_MINOR;
    info->name = (vise_str_view_t){"third-party-bridge", 18};
    info->version = (vise_str_view_t){"1.0.0", 5};
    info->author = (vise_str_view_t){"Launcher", 8};

    if (!host->query_capability(host->ctx, (vise_str_view_t){"natives", 7})) {
        return VISE_ERR_UNAVAILABLE;
    }

    return host->register_tick(host->ctx, &bridge_tick, (void *)host, &g_tick);
}
```

### Launcher Rules for Third-Party Hook Coexistence

1. **Never overwrite VISE's `xinput1_4.dll`** when installing a third-party hook if VISE is enabled; install the third-party hook's VISE bridge `.asi` into `plugins/` instead.
2. **If a user already has an unrelated `xinput1_4.dll`** before installing VISE, preserve it as `xinput1_4.dll.pre-vise.bak` (as `Install-VISE.cmd` does) and restore it on uninstall.
3. **Avoid duplicate overlays:** if a third-party plugin renders its own DX12 overlay, keep `enable_overlay = false` in `vise.ini` or route UI drawing through VISE's `register_ui` / Luau UI bridge.

See [`docs/abi.md`](abi.md) and [`docs/natives-abi-1.1.md`](natives-abi-1.1.md) for the complete C ABI 1.1 contract.

---

## 5. Linux & SteamOS Integration (`LD_PRELOAD`)

On Linux and SteamOS (for example `xmem` or Linux Vesper), VISE ships as a single ELF64 x86-64 shared object `libvise_core.so` inside `VISE-Linux-Runner-Bundle-<ver>-linux-x64.tar.gz`, accompanied by `vise-bundle.json`, `profiles/`, `plugins/*.so`, `scripts/`, `vise.ini`, and `SHA256SUMS.txt`.

### Launching via `LD_PRELOAD`

Apply `LD_PRELOAD` directly to the runner process (never export it globally into wrapper shells so helper binaries like `bash` or `python3` do not preload `libvise_core.so`):

```bash
VISE_ROOT_DIR=/opt/vise \
LD_PRELOAD=/opt/vise/libvise_core.so \
exec /opt/runner/xmem --game /path/to/game_scarlett_master.exe
```

On **SteamOS / Steam Deck**, set Steam Launch Options to:

```text
VISE_ROOT_DIR=/home/deck/vise LD_PRELOAD=/home/deck/vise/libvise_core.so %command%
```

### Environment Variables

| Variable | Default | Behavior |
| --- | --- | --- |
| `VISE_ROOT_DIR` | Directory of `libvise_core.so` (resolved via `dladdr`) | Root directory for `vise.ini`, `vise.log`, `profiles/`, `plugins/`, and `scripts/` |
| `VISE_LINUX_DISABLE` | unset (`0`) | Set to `1` to prevent `__attribute__((constructor))` from auto-bootstrapping on load (for wrapper child processes or manual `dlopen` control) |
| `VISE_LINUX_SKIP_TLS_CHECK` | unset (`0`) | Set to `1` to bypass the `ARCH_GET_GS` / TEB `[gs:0x58][0]+0x1454` script-thread probe on experimental runners with non-standard TLS layouts |

### Programmatic Linux Bootstrap (`dlopen` + `vise_core_bootstrap_utf8`)

Native Linux launchers that prefer explicit lifecycle control instead of constructor auto-start can set `VISE_LINUX_DISABLE=1`, load `libvise_core.so` with `dlopen(..., RTLD_NOW | RTLD_LOCAL)`, and invoke its C runtime entry points (declared in `core/include/vise/core_runtime.h`):

```c
int  vise_core_bootstrap_utf8(const char *root_dir);  /* 1 on success, 0 on failure; NULL uses VISE_ROOT_DIR / dladdr dir */
int  vise_core_get_status(vise_core_status_info_t *out_status); /* size-tagged V1 (24B) / V2 (40B) status snapshot */
void vise_core_shutdown(void);                        /* idempotent clean drain, unhook, dlclose plugins, flush vise.log */
```

For full Linux build, SteamOS deployment, and troubleshooting instructions, see [`docs/linux-runner-guide.md`](linux-runner-guide.md).
