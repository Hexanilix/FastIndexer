# FastIndexer

FastIndexer is a C++20 command-line file indexer. Index files use UTF-8 path and filename text and retain the existing flag and size encoding, including the optional little-endian compact size and fixed eight-byte big-endian size forms.

## Build and test on Linux

Requires GCC or Clang with C++20 and CMake 3.20 or newer:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Build and test on Windows

From a **Developer Command Prompt for VS 2022**:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The Visual Studio project is retained for existing users. The CMake target is the portable build definition. Filesystem paths are accepted through `std::filesystem::path`; command-line/index text is UTF-8, and recursive traversal does not follow symbolic links (or Windows junctions exposed as symlinks).
