# Environment Cache — Starry Skies

Generated: 2026-12-26 by full onboarding (CORE_PROTOCOLS.md §4.2). Delete this file to force re-onboarding.

- **Project root**: `C:/Users/Matt/source/repos/Starry Skies`
- **Agent host shell**: Git Bash `/usr/bin/bash`, GNU bash 5.2.37(1)-release (`x86_64-pc-msys`)
- **Chaining operator**: `&&`
- **Build command**: `cmake --preset windows-msvc-release && cmake --build --preset windows-msvc-release`
- **Test command**: `python tools/verify_plugin.py --dll build/windows-msvc-release/bin/RelWithDebInfo/StarrySkies.dll --readobj "C:/Program Files/LLVM/bin/llvm-readobj.exe"`; additional automated tests are added with their milestones
- **Machine quirks / exceptions**: Project paths contain spaces and must be quoted. Use forward slashes in Bash. CMake 4.3.1 is not on PATH; use `C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe`. The supported build uses the Visual Studio 18 2026 MSVC generator. `llvm-readobj` is under `C:/Program Files/LLVM/bin`. AV's flags failed under `clang-cl` 22, so the clang preset was replaced rather than patching the dependency. `VCPKG_ROOT=C:\vcpkg`; vcpkg baseline `e535aaceed8ce77d085ba4895cb6d3eae130722a`. Ghidra access must be requested before each OG/AE executable context or switch; OG is the primary target. Do not commit or push except for user-authorized completed chunks; this project explicitly authorizes both after each completed chunk. Remote: private GitHub repository `https://github.com/DGerry83/StarrySkies`, with `master` tracking `origin/master`.
