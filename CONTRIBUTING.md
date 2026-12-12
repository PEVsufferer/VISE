# Contributing to VISE

Thanks for taking an interest in **VISE** (*VI Script Extender*). This guide covers local development setup, ABI rules, and how to submit clean changes.

## Guardrails

- **Offline single-player only.** Never commit game binaries, assets, memory dumps, decryption keys, or copyrighted material.
- **No static executable patching.** Build-specific metadata belongs in `profiles/*.json`.
- **Keep the public C ABI clean.** Types crossing module boundaries in `sdk/include/vise.h` must remain pure C11 with fixed-width types, size-tagged structs, and explicit status codes. Keep `sdk/include/vise.hpp` header-only.
- **Zero warnings.** All first-party targets must compile cleanly with `-DCMAKE_COMPILE_WARNING_AS_ERROR=ON` (MSVC `/W4 /permissive- /utf-8 /WX` and GCC/Clang `-Wall -Wextra -Wpedantic -Werror`).

## Local Setup & Verification

Requires Windows x64, Visual Studio 2022, and CMake 3.24+:

```powershell
cmake -S . -B build -A x64 `
  -DVISE_BUILD_HOSTS=ON `
  -DVISE_BUILD_PLUGINS=ON `
  -DVISE_BUILD_LUAU_TESTS=ON `
  -DVISE_BUILD_LUAU_PLUGIN=ON `
  -DCMAKE_COMPILE_WARNING_AS_ERROR=ON

cmake --build build --config Debug --parallel 4
ctest --test-dir build -C Debug --output-on-failure --no-tests=error

cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure --no-tests=error
```

If you change packaging, SDK install rules, or the Windows CLI hosts (`hosts/offline-demo/`), also run the Release CPack checks listed in [docs/offline-release-checklist.md](docs/offline-release-checklist.md) to verify the ZIP inventory, static runtime imports (`KERNEL32.dll` only), and external C11/C++20 consumer builds.

## Pull Requests

1. Branch from `main` with a focused, descriptive name.
2. Add or update CTest fixtures when adding behavior or fixing bugs.
3. Avoid breaking changes to `sdk/include/vise.h` unless coordinated with an ABI version update in [docs/abi.md](docs/abi.md).
4. Ensure both Windows `Debug` and `Release` CI jobs pass cleanly.
5. Confirmed a native or an offset by testing it on a real game? Add the result to the matching report listed in [docs/re-deep/README.md](docs/re-deep/README.md) as a dated row, and say how you checked it (called and read back, seen on screen, or read from memory). Results from disassembly alone stay in the reports as static findings.
