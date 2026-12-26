# Chunk Contract: Native Skeleton and Metadata
## Plan: Starry Skies
## Date: 2026-12-26
## Chunk ID: C01
## Advances Milestone: G1

### Scope
- Review the existing metadata-only native skeleton against the approved plan.
- Verify the Visual Studio 18 2026 RelWithDebInfo build and post-build verifier without reimplementing completed work.
- Confirm plugin identity, loader exports, OG/AE compatibility, layered structure, build documentation, and dependency pins.
- Record raw evidence and any disagreement between contract and actual files.

### Inputs (must exist before starting)
- `IMPLEMENTATION_PLAN.md`, `CHUNK_MAP.md`, `INTEGRATION_CONTRACT.md`.
- `src/main.cpp`, `src/Composition.cpp`, `src/Composition.h`, `src/AppConfig.h`.
- `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json`, `tools/verify_plugin.py`.
- `PROJECT_SKELETON.md`, `AGENTS.md`, `README.md`.
- CommonLibF4 AV pin `e337150ac993daaa9d089fcddf7a6ce9a6bad42f` and vcpkg baseline `e535aaceed8ce77d085ba4895cb6d3eae130722a`.

### Outputs (must be created/changed)
- C01 review result with modified files listed, or an explicit statement that no source changes were needed.
- Build and verifier output showing Query + Load + Version and OG/AE `PluginVersionData`.
- Updated chunk progress entry and gate verdicts.
- Any impediment entry required by a real contract disagreement.

### Constraints
- Do not add renderer hooks, catalog loading, DMUI, TheStars integration, or new features.
- Do not modify unrelated files or change the runtime matrix.
- `reference/08-native-interop.md` applies because this chunk uses native F4SE loading:
  - **Process-global state:** no DLL path, environment, working-directory, registry, or global OS-hook mutation. F4SE initialization is intentional for the plugin session and documented.
  - **Hot-path allocation:** no per-frame code exists; initialization performs no catalog/render allocation.
  - **Resource-acquisition symmetry:** no native handles are owned by the skeleton; there is no multi-step renderer/resource initialization to unwind.
- Preserve the existing build and metadata unless verification exposes a defect.

### Verification
- Run `cmake --preset windows-msvc-release` and `cmake --build --preset windows-msvc-release`.
- Run `python tools/verify_plugin.py --dll build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll --readobj "C:/Program Files/LLVM/bin/llvm-readobj.exe"`.
- Confirm COFF exports `F4SEPlugin_Query`, `F4SEPlugin_Load`, and `F4SEPlugin_Version`.
- Confirm plugin name `StarrySkies`, author `DGerry83`, version `0.1.0.0`, and compatible versions 1.10.163 and 1.11.240.
- Confirm address/layout independence flags match the approved AV configuration and NG is absent.
- Confirm `PROJECT_SKELETON.md` matches the actual layered tree and documents the correct output path.

### Rollback
- If verification fails, revert only new changes made during this C01 review with normal file edits.
- Do not reset/rebase or remove completed planning artifacts.
- Return to the last passing build evidence while recording the exact failure; do not open G2 until C01 passes.
