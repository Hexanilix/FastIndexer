# Cross-Platform Refactoring Prompt

You are refactoring the `FastIndexer` C++ project so it builds, runs, and behaves consistently on both Linux and Windows without changing its intended CLI behavior or index-file format.

## Project context

This is a C++20 command-line file indexer. The current project is centered on a Visual Studio `.vcxproj` and contains Windows-specific code, including `windows.h`, `WideCharToMultiByte`, and MSVC-only filesystem APIs. The main implementation is in `FastIndexer.cpp`, `Impl.cpp`, `Impl.hpp`, `fidx_api.cpp`, and `fidx_api.hpp`.

## Objectives

1. Make the project build with a current GCC or Clang toolchain on Linux and with MSVC on Windows.
2. Preserve the existing commands, flags, stdout/stderr behavior, index format, and supported file-indexing semantics unless a portability fix requires a documented correction.
3. Keep paths Unicode-safe and handle spaces, separators, relative paths, absolute paths, drives, and symlinks correctly on both platforms.
4. Avoid platform-specific behavior in shared code; isolate unavoidable OS differences behind small, well-defined helpers.

## Required refactoring

- Remove unconditional dependencies on `windows.h` and replace Windows-only APIs with standard C++20 facilities where possible.
- Use `std::filesystem::path` for path manipulation, comparison, joining, filename extraction, and separator handling. Do not manually assume `\\` or `/` is the only separator.
- Establish an explicit internal encoding policy. Prefer UTF-8 for CLI text and serialized paths, convert filesystem paths safely, and avoid fixed-size character buffers that can truncate multibyte paths. Ensure both `char` and `wchar_t`/native Windows paths are handled correctly.
- Replace MSVC-only members such as `_Is_symlink_or_junction()` with portable `std::filesystem` operations and appropriate `std::error_code` handling. Preserve the intended behavior of avoiding recursive symlink traversal.
- Audit all filesystem iteration, file opening, file size, timestamps, permissions, and error paths for platform differences. Do not let one inaccessible or concurrently removed entry abort a complete indexing operation.
- Audit integer widths, binary serialization, byte order, struct layout, and stream modes. Make the index format deterministic and compatible across Linux and Windows, including 32-bit/64-bit builds where practical.
- Remove unsafe ownership patterns and leaks encountered during the refactor. Prefer RAII, standard containers, and smart pointers without changing observable behavior.
- Make command-line parsing robust for quoted paths and platform-specific path syntax. Do not mistake a Windows drive letter or a path beginning with `-` for a flag.
- Ensure the executable derives its working/application directory correctly on both platforms; do not assume `argv[0]` is an absolute path.
- Replace non-portable compiler/project assumptions with a portable build system, preferably CMake, while retaining the Visual Studio project only if it remains useful. Provide Debug and Release builds for Linux and Windows.
- Use portable compiler settings and warnings. Do not hide portability problems with broad preprocessor workarounds or compiler-specific behavior.

## Testing requirements

Add or update focused tests for:

- POSIX and Windows-style path inputs where applicable.
- Unicode filenames, spaces, long paths, relative paths, absolute paths, and empty/missing paths.
- Recursive indexing with symlinks/junctions and inaccessible entries.
- Index creation, append/read compatibility, binary data, file sizes, and searches across both platforms.
- CLI parsing for flags, quoted values, wildcard inputs, regex inputs, and Windows drive-letter paths.

Use portable test fixtures created at runtime rather than hard-coded machine paths. Tests must not require administrator privileges, a specific username, or a pre-existing directory layout.

## Workflow and constraints

1. Inspect the existing code and build configuration before editing.
2. Identify every Linux/Windows portability issue and explain the chosen design briefly in the relevant documentation.
3. Make the smallest coherent changes that solve the root causes; do not rewrite unrelated algorithms.
4. Preserve public API names and serialized data compatibility unless a breaking change is unavoidable. If unavoidable, add an explicit format/version migration strategy.
5. Update the README with prerequisites and exact build/test commands for Linux and Windows.
6. Configure CI, if the repository already uses CI, to build and test both operating systems. Otherwise provide reproducible local commands for GCC/Clang and MSVC.
7. Run formatting, compilation, and the focused test suite on the available platform. Report any platform-specific validation that could not be run.

## Definition of done

- A clean Linux build succeeds with GCC or Clang using the documented command.
- A clean Windows build succeeds with MSVC using the documented command.
- Tests pass on both platforms, or any unavailable platform is clearly identified with a precise manual verification plan.
- No shared source file requires unconditional Windows headers or MSVC-only filesystem APIs.
- Existing CLI behavior and index-file compatibility are preserved and documented.
- The final response summarizes changed files, portability decisions, validation performed, and any remaining risks.
