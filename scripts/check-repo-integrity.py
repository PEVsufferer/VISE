#!/usr/bin/env python3
"""Fast, deterministic repository integrity and drift checks for VISE.

Pure Python 3.11+ stdlib tool (zero external dependencies) that verifies:
  1. profiles/natives.1.0.2.1.json: valid JSON, expected schema
     ("vise.native_map.v1"), no duplicate hashes, no duplicate names, and
     valid hex hash & RVA formats.
  2. docs/re-deep/*.json: valid JSON objects with required structural keys.
  3. docs/ragetools-pr-patches.json: valid JSON, expected schema
     ("vise.vi-natives-abi-audit.v1"), required structural keys, valid patch
     hash/RVA formats, and no duplicate patch hashes.
  4. Input key parity: named keys and single-character symbols in
     plugins/luau/src/input_keys.cpp match scripts/validate-luau-scripts.py.
  5. Scripts watcher cap: all scripts/examples/*.luau and scripts/lib/*.luau
     stay within VISE_LUAU_MAX_SOURCE_BYTES (262,144 bytes / 256 KiB).
  6. README doc links: every relative docs/... markdown link in README.md
     resolves to an existing file or directory inside the repository.

Usage:
  python3 scripts/check-repo-integrity.py [--repo-root PATH] [--json]
"""

from __future__ import annotations

import argparse
import ast
import dataclasses
import json
import pathlib
import re
import sys
import urllib.parse
from typing import Iterable, Optional


REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent

EXPECTED_NATIVE_MAP_SCHEMA = "vise.native_map.v1"
EXPECTED_PATCHES_SCHEMA = "vise.vi-natives-abi-audit.v1"
VISE_LUAU_MAX_SOURCE_BYTES = 256 * 1024  # 262,144 bytes

HEX64_RE = re.compile(r"^0x[0-9A-Fa-f]{16}$")
HEX_RVA_RE = re.compile(r"^0x[0-9A-Fa-f]{1,8}$")
CANONICAL_NAME_RE = re.compile(r"^[A-Z][A-Z0-9_]*::[A-Z0-9_]+$")
README_INLINE_DOC_LINK_RE = re.compile(
    r"\]\(\s*<?(?:\./)?(docs/[^)\s>#?]*)(?:#[^)\s>]*)?(?:\?[^)\s>]*)?>?(?:\s+[\"'][^\"']*[\"'])?\s*\)"
)
README_REF_DOC_LINK_RE = re.compile(
    r"^\s*\[[^\]]+\]:\s*<?(?:\./)?(docs/[^\s>#?]*)(?:#[^\s>]*)?(?:\?[^\s>]*)?>?(?:\s+[\"'][^\"']*[\"'])?\s*$"
)
FENCE_RE = re.compile(r"^\s*(`{3,}|~{3,})")

RE_DEEP_METADATA_KEYS: frozenset[str] = frozenset({
    "schema",
    "license",
    "build",
    "platform",
    "binary",
    "image_base",
    "size_of_image",
    "coff_timestamp",
    "generated_by",
})

PATCHES_REQUIRED_TOP_KEYS: tuple[str, ...] = (
    "schema",
    "game_build",
    "binary",
    "source_audit",
    "coverage",
    "summary",
    "patches",
)

PATCH_ENTRY_REQUIRED_KEYS: tuple[str, ...] = (
    "hash",
    "rva",
    "namespace",
    "name",
    "severity",
    "categories",
    "upstream_sig",
    "verified_x64_sig",
)


@dataclasses.dataclass(frozen=True)
class Diagnostic:
    check: str
    severity: str  # "error" | "warning"
    path: str
    message: str

    def to_dict(self) -> dict[str, str]:
        return {
            "check": self.check,
            "severity": self.severity,
            "path": self.path,
            "message": self.message,
        }


@dataclasses.dataclass
class CheckResult:
    name: str
    passed: bool
    summary: str
    stats: dict[str, object] = dataclasses.field(default_factory=dict)
    diagnostics: list[Diagnostic] = dataclasses.field(default_factory=list)

    def to_dict(self) -> dict[str, object]:
        return {
            "name": self.name,
            "passed": self.passed,
            "summary": self.summary,
            "stats": self.stats,
            "diagnostics": [d.to_dict() for d in self.diagnostics],
        }


def _rel_path(path: pathlib.Path, repo_root: Optional[pathlib.Path]) -> str:
    if repo_root is not None:
        try:
            return path.resolve().relative_to(repo_root.resolve()).as_posix()
        except ValueError:
            pass
    return path.as_posix()


def _load_json_file(
    path: pathlib.Path,
    check_name: str,
    repo_root: Optional[pathlib.Path],
) -> tuple[Optional[object], Optional[Diagnostic]]:
    rel = _rel_path(path, repo_root)
    if not path.is_file():
        return None, Diagnostic(check_name, "error", rel, f"Required file not found: {rel}")
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as exc:
        return None, Diagnostic(check_name, "error", rel, f"Failed to read file: {exc}")
    try:
        return json.loads(text), None
    except json.JSONDecodeError as exc:
        return None, Diagnostic(
            check_name,
            "error",
            rel,
            f"Invalid JSON at line {exc.lineno}, column {exc.colno}: {exc.msg}",
        )


def check_native_map(
    natives_path: pathlib.Path,
    *,
    repo_root: Optional[pathlib.Path] = None,
) -> CheckResult:
    """Validate profiles/natives.1.0.2.1.json schema, uniqueness, and hex formats."""
    check_name = "native-map"
    rel = _rel_path(natives_path, repo_root)
    data, load_err = _load_json_file(natives_path, check_name, repo_root)
    if load_err is not None:
        return CheckResult(check_name, False, load_err.message, {}, [load_err])

    diags: list[Diagnostic] = []
    if not isinstance(data, dict):
        diags.append(Diagnostic(check_name, "error", rel, "Root JSON value must be an object"))
        return CheckResult(check_name, False, "Root JSON value is not an object", {}, diags)

    schema = data.get("schema")
    if schema != EXPECTED_NATIVE_MAP_SCHEMA:
        diags.append(
            Diagnostic(
                check_name,
                "error",
                rel,
                f"Expected schema {EXPECTED_NATIVE_MAP_SCHEMA!r}, got {schema!r}",
            )
        )

    build = data.get("build")
    if not isinstance(build, str) or not build.strip():
        diags.append(Diagnostic(check_name, "error", rel, "Missing or non-string 'build' field"))

    natives = data.get("natives")
    if not isinstance(natives, list) or not natives:
        diags.append(Diagnostic(check_name, "error", rel, "'natives' must be a non-empty list"))
        return CheckResult(check_name, False, "Invalid or empty 'natives' list", {}, diags)

    seen_hashes: dict[str, tuple[int, str]] = {}
    seen_names: dict[str, tuple[int, str]] = {}

    for idx, entry in enumerate(natives):
        if not isinstance(entry, dict):
            diags.append(
                Diagnostic(check_name, "error", rel, f"natives[{idx}] must be an object")
            )
            continue

        raw_hash = entry.get("hash")
        raw_name = entry.get("name")
        raw_rva = entry.get("rva")

        if not isinstance(raw_hash, str) or not HEX64_RE.fullmatch(raw_hash):
            diags.append(
                Diagnostic(
                    check_name,
                    "error",
                    rel,
                    f"natives[{idx}] has malformed 64-bit hex hash: {raw_hash!r} "
                    "(expected 0x followed by 16 hex digits)",
                )
            )
        else:
            norm_hash = raw_hash.upper()
            if norm_hash in seen_hashes:
                first_idx, first_name = seen_hashes[norm_hash]
                diags.append(
                    Diagnostic(
                        check_name,
                        "error",
                        rel,
                        f"Duplicate hash {raw_hash} at natives[{idx}] ({raw_name!r}); "
                        f"first seen at natives[{first_idx}] ({first_name!r})",
                    )
                )
            else:
                seen_hashes[norm_hash] = (idx, str(raw_name))

        if not isinstance(raw_name, str) or not CANONICAL_NAME_RE.fullmatch(raw_name):
            diags.append(
                Diagnostic(
                    check_name,
                    "error",
                    rel,
                    f"natives[{idx}] has malformed canonical name: {raw_name!r} "
                    "(expected NAMESPACE::NAME)",
                )
            )
        else:
            if raw_name in seen_names:
                first_idx, first_hash = seen_names[raw_name]
                diags.append(
                    Diagnostic(
                        check_name,
                        "error",
                        rel,
                        f"Duplicate native name {raw_name!r} at natives[{idx}] ({raw_hash}); "
                        f"first seen at natives[{first_idx}] ({first_hash})",
                    )
                )
            else:
                seen_names[raw_name] = (idx, str(raw_hash))

        if (
            not isinstance(raw_rva, str)
            or not HEX_RVA_RE.fullmatch(raw_rva)
            or int(raw_rva, 16) == 0
        ):
            diags.append(
                Diagnostic(
                    check_name,
                    "error",
                    rel,
                    f"natives[{idx}] ({raw_name!r}) has malformed RVA: {raw_rva!r} "
                    "(expected non-zero 0x followed by 1..8 hex digits)",
                )
            )

    passed = not diags
    stats: dict[str, object] = {
        "schema": schema,
        "build": build,
        "native_count": len(natives),
        "unique_hashes": len(seen_hashes),
        "unique_names": len(seen_names),
        "error_count": len(diags),
    }
    summary = (
        f"{len(natives)} natives verified ({schema}, build {build})"
        if passed
        else f"Native map validation failed with {len(diags)} error(s)"
    )
    return CheckResult(check_name, passed, summary, stats, diags)


def check_re_deep_json(
    re_deep_dir: pathlib.Path,
    *,
    repo_root: Optional[pathlib.Path] = None,
) -> CheckResult:
    """Validate all docs/re-deep/*.json files for valid JSON and structural keys."""
    check_name = "re-deep-json"
    rel_dir = _rel_path(re_deep_dir, repo_root)
    if not re_deep_dir.is_dir():
        diag = Diagnostic(check_name, "error", rel_dir, f"Directory not found: {rel_dir}")
        return CheckResult(check_name, False, diag.message, {}, [diag])

    json_files = sorted(re_deep_dir.glob("*.json"))
    if not json_files:
        diag = Diagnostic(check_name, "error", rel_dir, f"No *.json files found in {rel_dir}")
        return CheckResult(check_name, False, diag.message, {}, [diag])

    diags: list[Diagnostic] = []
    files_checked = 0

    for fp in json_files:
        files_checked += 1
        rel = _rel_path(fp, repo_root)
        data, load_err = _load_json_file(fp, check_name, repo_root)
        if load_err is not None:
            diags.append(load_err)
            continue

        if not isinstance(data, dict):
            diags.append(Diagnostic(check_name, "error", rel, "Root JSON value must be an object"))
            continue

        schema = data.get("schema")
        if not isinstance(schema, str) or not schema.strip():
            diags.append(
                Diagnostic(check_name, "error", rel, "Missing or empty required key 'schema'")
            )

        binary = data.get("binary")
        valid_binary = (isinstance(binary, str) and bool(binary.strip())) or (
            isinstance(binary, dict) and bool(binary)
        )
        if not valid_binary:
            diags.append(
                Diagnostic(
                    check_name,
                    "error",
                    rel,
                    "Missing or empty required key 'binary' (expected non-empty string or object)",
                )
            )

        content_keys = [k for k in data.keys() if k not in RE_DEEP_METADATA_KEYS]
        if not content_keys:
            diags.append(
                Diagnostic(
                    check_name,
                    "error",
                    rel,
                    "No substantive payload sections found beyond metadata keys",
                )
            )

    passed = not diags
    stats: dict[str, object] = {
        "files_checked": files_checked,
        "error_count": len(diags),
    }
    summary = (
        f"{files_checked} docs/re-deep/*.json files verified"
        if passed
        else f"docs/re-deep JSON validation failed with {len(diags)} error(s)"
    )
    return CheckResult(check_name, passed, summary, stats, diags)


def check_ragetools_patches(
    patches_path: pathlib.Path,
    *,
    repo_root: Optional[pathlib.Path] = None,
) -> CheckResult:
    """Validate docs/ragetools-pr-patches.json structure, schema, and patch entries."""
    check_name = "ragetools-patches"
    rel = _rel_path(patches_path, repo_root)
    data, load_err = _load_json_file(patches_path, check_name, repo_root)
    if load_err is not None:
        return CheckResult(check_name, False, load_err.message, {}, [load_err])

    diags: list[Diagnostic] = []
    if not isinstance(data, dict):
        diags.append(Diagnostic(check_name, "error", rel, "Root JSON value must be an object"))
        return CheckResult(check_name, False, "Root JSON value is not an object", {}, diags)

    for key in PATCHES_REQUIRED_TOP_KEYS:
        if key not in data:
            diags.append(Diagnostic(check_name, "error", rel, f"Missing required top-level key {key!r}"))

    schema = data.get("schema")
    if schema != EXPECTED_PATCHES_SCHEMA:
        diags.append(
            Diagnostic(
                check_name,
                "error",
                rel,
                f"Expected schema {EXPECTED_PATCHES_SCHEMA!r}, got {schema!r}",
            )
        )

    for dict_key in ("binary", "source_audit", "coverage", "summary"):
        if dict_key in data and not isinstance(data[dict_key], dict):
            diags.append(
                Diagnostic(check_name, "error", rel, f"Top-level key {dict_key!r} must be an object")
            )

    patches = data.get("patches")
    if not isinstance(patches, list) or not patches:
        diags.append(Diagnostic(check_name, "error", rel, "'patches' must be a non-empty list"))
        return CheckResult(check_name, False, "Invalid or empty 'patches' list", {}, diags)

    seen_hashes: dict[str, int] = {}
    for idx, entry in enumerate(patches):
        if not isinstance(entry, dict):
            diags.append(Diagnostic(check_name, "error", rel, f"patches[{idx}] must be an object"))
            continue

        missing = [k for k in PATCH_ENTRY_REQUIRED_KEYS if k not in entry]
        if missing:
            diags.append(
                Diagnostic(
                    check_name,
                    "error",
                    rel,
                    f"patches[{idx}] missing required keys: {', '.join(missing)}",
                )
            )

        raw_hash = entry.get("hash")
        if not isinstance(raw_hash, str) or not HEX64_RE.fullmatch(raw_hash):
            diags.append(
                Diagnostic(
                    check_name,
                    "error",
                    rel,
                    f"patches[{idx}] has malformed 64-bit hex hash: {raw_hash!r}",
                )
            )
        else:
            norm_hash = raw_hash.upper()
            if norm_hash in seen_hashes:
                diags.append(
                    Diagnostic(
                        check_name,
                        "error",
                        rel,
                        f"Duplicate patch hash {raw_hash} at patches[{idx}]; "
                        f"first seen at patches[{seen_hashes[norm_hash]}]",
                    )
                )
            else:
                seen_hashes[norm_hash] = idx

        raw_rva = entry.get("rva")
        if (
            not isinstance(raw_rva, str)
            or not HEX_RVA_RE.fullmatch(raw_rva)
            or int(raw_rva, 16) == 0
        ):
            diags.append(
                Diagnostic(
                    check_name,
                    "error",
                    rel,
                    f"patches[{idx}] has malformed RVA: {raw_rva!r}",
                )
            )

    passed = not diags
    stats: dict[str, object] = {
        "schema": schema,
        "patch_count": len(patches),
        "unique_hashes": len(seen_hashes),
        "error_count": len(diags),
    }
    summary = (
        f"{len(patches)} ABI patches verified ({schema})"
        if passed
        else f"ragetools-pr-patches.json validation failed with {len(diags)} error(s)"
    )
    return CheckResult(check_name, passed, summary, stats, diags)


def _extract_cpp_input_keys(cpp_source: str) -> tuple[list[str], set[str]]:
    """Extract named keys (kNamedKeys + kExtraPunctuation) and single-char symbols from input_keys.cpp."""
    named_keys: list[str] = []
    for array_name in ("kNamedKeys", "kExtraPunctuation"):
        m = re.search(rf"\b{array_name}\s*\{{\{{(.*?)\}}\}};", cpp_source, re.DOTALL)
        if not m:
            raise ValueError(f"Could not locate {array_name} array in input_keys.cpp")
        entries = re.findall(r'\{\s*"([^"]+)"\s*,\s*0x[0-9A-Fa-f]+\s*\}', m.group(1))
        if not entries:
            raise ValueError(f"Found 0 key entries inside {array_name}")
        named_keys.extend(entries)

    m_switch = re.search(r"switch\s*\(\s*ch\s*\)\s*\{(.*?)\}", cpp_source, re.DOTALL)
    if not m_switch:
        raise ValueError("Could not locate single-character switch(ch) in input_keys.cpp")
    single_chars: set[str] = set()
    for raw_char in re.findall(r"case\s+'((?:\\.|[^'])+)'\s*:", m_switch.group(1)):
        decoded = raw_char.encode("utf-8").decode("unicode_escape")
        if len(decoded) != 1:
            raise ValueError(f"Unexpected single-char switch literal: {raw_char!r}")
        single_chars.add(decoded)

    return named_keys, single_chars


def _extract_python_input_keys(validator_source: str) -> tuple[set[str], set[str]]:
    """Extract INPUT_NAMED_KEYS and INPUT_SINGLE_CHAR_SYMBOLS from validate-luau-scripts.py via AST."""
    tree = ast.parse(validator_source)
    named_keys: Optional[set[str]] = None
    single_chars: Optional[set[str]] = None

    for node in tree.body:
        target_name: Optional[str] = None
        value_node: Optional[ast.expr] = None
        if isinstance(node, ast.AnnAssign) and isinstance(node.target, ast.Name):
            target_name = node.target.id
            value_node = node.value
        elif (
            isinstance(node, ast.Assign)
            and len(node.targets) == 1
            and isinstance(node.targets[0], ast.Name)
        ):
            target_name = node.targets[0].id
            value_node = node.value

        if target_name == "INPUT_NAMED_KEYS" and isinstance(value_node, ast.Call):
            if len(value_node.args) == 1 and isinstance(value_node.args[0], (ast.Set, ast.List, ast.Tuple)):
                parsed = ast.literal_eval(value_node.args[0])
                if not all(isinstance(k, str) for k in parsed):
                    raise ValueError("INPUT_NAMED_KEYS contains non-string elements")
                named_keys = set(parsed)
        elif target_name == "INPUT_SINGLE_CHAR_SYMBOLS" and isinstance(value_node, ast.Call):
            if len(value_node.args) == 1:
                parsed_syms = ast.literal_eval(value_node.args[0])
                if isinstance(parsed_syms, str):
                    single_chars = set(parsed_syms)
                elif isinstance(parsed_syms, (set, list, tuple)):
                    single_chars = set(parsed_syms)

    if named_keys is None:
        raise ValueError("Could not locate INPUT_NAMED_KEYS in validate-luau-scripts.py")
    if single_chars is None:
        raise ValueError("Could not locate INPUT_SINGLE_CHAR_SYMBOLS in validate-luau-scripts.py")
    return named_keys, single_chars


def check_input_key_parity(
    cpp_path: pathlib.Path,
    validator_path: pathlib.Path,
    *,
    repo_root: Optional[pathlib.Path] = None,
) -> CheckResult:
    """Verify named keys and single-char symbols in input_keys.cpp match validate-luau-scripts.py."""
    check_name = "input-key-parity"
    rel_cpp = _rel_path(cpp_path, repo_root)
    rel_py = _rel_path(validator_path, repo_root)
    diags: list[Diagnostic] = []

    if not cpp_path.is_file():
        diags.append(Diagnostic(check_name, "error", rel_cpp, f"File not found: {rel_cpp}"))
    if not validator_path.is_file():
        diags.append(Diagnostic(check_name, "error", rel_py, f"File not found: {rel_py}"))
    if diags:
        return CheckResult(check_name, False, "Missing input key source file(s)", {}, diags)

    try:
        cpp_named_list, cpp_syms = _extract_cpp_input_keys(cpp_path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        diags.append(Diagnostic(check_name, "error", rel_cpp, f"Failed to parse C++ keys: {exc}"))
        return CheckResult(check_name, False, str(exc), {}, diags)

    try:
        py_named_set, py_syms = _extract_python_input_keys(validator_path.read_text(encoding="utf-8"))
    except (OSError, SyntaxError, ValueError) as exc:
        diags.append(Diagnostic(check_name, "error", rel_py, f"Failed to parse Python keys: {exc}"))
        return CheckResult(check_name, False, str(exc), {}, diags)

    seen_cpp: set[str] = set()
    dup_cpp: list[str] = []
    for k in cpp_named_list:
        if k in seen_cpp:
            dup_cpp.append(k)
        seen_cpp.add(k)
    if dup_cpp:
        diags.append(
            Diagnostic(
                check_name,
                "error",
                rel_cpp,
                f"Duplicate named keys in input_keys.cpp: {', '.join(sorted(set(dup_cpp)))}",
            )
        )

    only_in_cpp = sorted(seen_cpp - py_named_set)
    only_in_py = sorted(py_named_set - seen_cpp)
    if only_in_cpp:
        diags.append(
            Diagnostic(
                check_name,
                "error",
                rel_py,
                f"Named keys present in {rel_cpp} but missing from {rel_py}: {', '.join(only_in_cpp)}",
            )
        )
    if only_in_py:
        diags.append(
            Diagnostic(
                check_name,
                "error",
                rel_py,
                f"Named keys present in {rel_py} but missing from {rel_cpp}: {', '.join(only_in_py)}",
            )
        )

    syms_only_cpp = sorted(cpp_syms - py_syms)
    syms_only_py = sorted(py_syms - cpp_syms)
    if syms_only_cpp:
        diags.append(
            Diagnostic(
                check_name,
                "error",
                rel_py,
                f"Single-char symbols in {rel_cpp} missing from {rel_py}: {', '.join(repr(c) for c in syms_only_cpp)}",
            )
        )
    if syms_only_py:
        diags.append(
            Diagnostic(
                check_name,
                "error",
                rel_py,
                f"Single-char symbols in {rel_py} missing from {rel_cpp}: {', '.join(repr(c) for c in syms_only_py)}",
            )
        )

    passed = not diags
    stats: dict[str, object] = {
        "cpp_named_keys": len(seen_cpp),
        "py_named_keys": len(py_named_set),
        "cpp_single_char_symbols": len(cpp_syms),
        "py_single_char_symbols": len(py_syms),
        "only_in_cpp": only_in_cpp,
        "only_in_py": only_in_py,
    }
    summary = (
        f"{len(seen_cpp)} named keys and {len(cpp_syms)} single-char symbols in exact parity"
        if passed
        else f"Input key parity drift detected ({len(diags)} issue(s))"
    )
    return CheckResult(check_name, passed, summary, stats, diags)


def check_watcher_size_cap(
    script_dirs: Iterable[pathlib.Path],
    *,
    max_bytes: int = VISE_LUAU_MAX_SOURCE_BYTES,
    repo_root: Optional[pathlib.Path] = None,
) -> CheckResult:
    """Verify all *.luau scripts under scripts/examples and scripts/lib stay within 256 KiB."""
    check_name = "watcher-size-cap"
    diags: list[Diagnostic] = []
    files_checked = 0
    largest_bytes = 0
    largest_file = ""

    for directory in script_dirs:
        rel_dir = _rel_path(directory, repo_root)
        if not directory.is_dir():
            diags.append(Diagnostic(check_name, "error", rel_dir, f"Script directory not found: {rel_dir}"))
            continue

        luau_files = sorted(directory.glob("*.luau"))
        for fp in luau_files:
            files_checked += 1
            rel = _rel_path(fp, repo_root)
            size = fp.stat().st_size
            if size >= largest_bytes:
                largest_bytes = size
                largest_file = rel
            if size > max_bytes:
                excess = size - max_bytes
                diags.append(
                    Diagnostic(
                        check_name,
                        "error",
                        rel,
                        f"Script size {size} bytes exceeds VISE_LUAU_MAX_SOURCE_BYTES "
                        f"({max_bytes} bytes) by {excess} bytes",
                    )
                )

    if files_checked == 0 and not diags:
        diags.append(
            Diagnostic(check_name, "error", "scripts", "No *.luau files found to check against size cap")
        )

    passed = not diags
    stats: dict[str, object] = {
        "files_checked": files_checked,
        "max_allowed_bytes": max_bytes,
        "largest_file": largest_file,
        "largest_bytes": largest_bytes,
        "min_headroom_bytes": max_bytes - largest_bytes if files_checked else max_bytes,
    }
    summary = (
        f"{files_checked} .luau scripts within {max_bytes} B cap "
        f"(largest: {largest_file} at {largest_bytes} B, {max_bytes - largest_bytes} B headroom)"
        if passed
        else f"Watcher size cap exceeded in {len(diags)} script(s)"
    )
    return CheckResult(check_name, passed, summary, stats, diags)


def check_readme_doc_links(
    readme_path: pathlib.Path,
    *,
    repo_root: Optional[pathlib.Path] = None,
) -> CheckResult:
    """Verify every relative docs/... markdown link in README.md resolves on disk."""
    check_name = "readme-doc-links"
    rel = _rel_path(readme_path, repo_root)
    if not readme_path.is_file():
        diag = Diagnostic(check_name, "error", rel, f"Required file not found: {rel}")
        return CheckResult(check_name, False, diag.message, {}, [diag])

    try:
        text = readme_path.read_text(encoding="utf-8")
    except OSError as exc:
        diag = Diagnostic(check_name, "error", rel, f"Failed to read file: {exc}")
        return CheckResult(check_name, False, diag.message, {}, [diag])

    base_dir = repo_root.resolve() if repo_root is not None else readme_path.resolve().parent
    diags: list[Diagnostic] = []
    links_checked = 0
    unique_targets: set[str] = set()
    reported_broken: set[tuple[int, str]] = set()

    active_fence_char: Optional[str] = None
    active_fence_len = 0

    for lineno, line in enumerate(text.splitlines(), start=1):
        fence_match = FENCE_RE.match(line)
        if fence_match:
            marker = fence_match.group(1)
            if active_fence_char is None:
                active_fence_char = marker[0]
                active_fence_len = len(marker)
            elif marker[0] == active_fence_char and len(marker) >= active_fence_len:
                active_fence_char = None
                active_fence_len = 0
            continue
        if active_fence_char is not None:
            continue

        matches = [m.group(1) for m in README_INLINE_DOC_LINK_RE.finditer(line)]
        ref_match = README_REF_DOC_LINK_RE.match(line)
        if ref_match:
            matches.append(ref_match.group(1))

        for raw_target in matches:
            links_checked += 1
            decoded_target = urllib.parse.unquote(raw_target)
            unique_targets.add(decoded_target)
            is_dir_link = decoded_target.endswith("/")
            candidate = (base_dir / decoded_target).resolve()

            try:
                candidate.relative_to(base_dir)
                in_repo = True
            except ValueError:
                in_repo = False

            if not in_repo:
                key = (lineno, decoded_target)
                if key not in reported_broken:
                    reported_broken.add(key)
                    diags.append(
                        Diagnostic(
                            check_name,
                            "error",
                            rel,
                            f"Line {lineno}: docs link {decoded_target!r} escapes repository root",
                        )
                    )
                continue

            if is_dir_link:
                if not candidate.is_dir():
                    key = (lineno, decoded_target)
                    if key not in reported_broken:
                        reported_broken.add(key)
                        diags.append(
                            Diagnostic(
                                check_name,
                                "error",
                                rel,
                                f"Line {lineno}: broken docs directory link {decoded_target!r} (directory not found)",
                            )
                        )
            else:
                if not candidate.is_file():
                    key = (lineno, decoded_target)
                    if key not in reported_broken:
                        reported_broken.add(key)
                        diags.append(
                            Diagnostic(
                                check_name,
                                "error",
                                rel,
                                f"Line {lineno}: broken docs link {decoded_target!r} (file not found)",
                            )
                        )

    if links_checked == 0 and not diags:
        diags.append(
            Diagnostic(check_name, "error", rel, f"No relative docs/... markdown links found in {rel}")
        )

    passed = not diags
    stats: dict[str, object] = {
        "links_checked": links_checked,
        "unique_targets": len(unique_targets),
        "broken_links": len(diags),
    }
    summary = (
        f"{len(unique_targets)} unique docs/... links verified in {rel} ({links_checked} total references)"
        if passed
        else f"README docs link verification failed with {len(diags)} error(s)"
    )
    return CheckResult(check_name, passed, summary, stats, diags)


def run_all_checks(repo_root: pathlib.Path) -> tuple[bool, list[CheckResult]]:
    """Run all deterministic repository integrity checks against repo_root."""
    results = [
        check_native_map(
            repo_root / "profiles" / "natives.1.0.2.1.json",
            repo_root=repo_root,
        ),
        check_re_deep_json(
            repo_root / "docs" / "re-deep",
            repo_root=repo_root,
        ),
        check_ragetools_patches(
            repo_root / "docs" / "ragetools-pr-patches.json",
            repo_root=repo_root,
        ),
        check_input_key_parity(
            repo_root / "plugins" / "luau" / "src" / "input_keys.cpp",
            repo_root / "scripts" / "validate-luau-scripts.py",
            repo_root=repo_root,
        ),
        check_watcher_size_cap(
            (
                repo_root / "scripts" / "examples",
                repo_root / "scripts" / "lib",
            ),
            max_bytes=VISE_LUAU_MAX_SOURCE_BYTES,
            repo_root=repo_root,
        ),
        check_readme_doc_links(
            repo_root / "README.md",
            repo_root=repo_root,
        ),
    ]
    all_passed = all(r.passed for r in results)
    return all_passed, results


def build_report(repo_root: pathlib.Path, all_passed: bool, results: list[CheckResult]) -> dict[str, object]:
    total_errors = sum(len(r.diagnostics) for r in results)
    return {
        "passed": all_passed,
        "repo_root": repo_root.resolve().as_posix(),
        "checks_total": len(results),
        "checks_passed": sum(1 for r in results if r.passed),
        "error_count": total_errors,
        "checks": [r.to_dict() for r in results],
    }


def _format_human_report(all_passed: bool, results: list[CheckResult]) -> str:
    lines: list[str] = []
    for r in results:
        status = "PASS" if r.passed else "FAIL"
        lines.append(f"[{status}] {r.name}: {r.summary}")
        for d in r.diagnostics:
            lines.append(f"  - {d.severity.upper()} ({d.path}): {d.message}")
    total = len(results)
    passed_count = sum(1 for r in results if r.passed)
    overall = "OK" if all_passed else "FAILED"
    lines.append(f"Repo integrity: {overall} ({passed_count}/{total} checks passed)")
    return "\n".join(lines)


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="Run deterministic integrity and drift checks for the VISE repository."
    )
    parser.add_argument(
        "--repo-root",
        type=pathlib.Path,
        default=REPO_ROOT,
        help="Path to the VISE repository root (default: auto-detected).",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="Emit machine-readable JSON output for CI.",
    )
    args = parser.parse_args(argv)

    repo_root = args.repo_root.resolve()
    all_passed, results = run_all_checks(repo_root)

    if args.json:
        report = build_report(repo_root, all_passed, results)
        print(json.dumps(report, indent=2))
    else:
        print(_format_human_report(all_passed, results))

    return 0 if all_passed else 1


if __name__ == "__main__":
    sys.exit(main())
