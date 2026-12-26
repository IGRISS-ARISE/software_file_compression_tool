# Contributing

Thank you for your interest in contributing to the **File Compression Tool**!

## Development Guidelines

1. **Fork & Branch**: Create a branch from `main` (e.g., `feat/cross-platform` or `perf/buffered-io`).
2. **Project Conventions**:
   - Keep code compatible with **C++17** (`std::filesystem` is used for file size and equivalence checks).
   - Keep custom data structures inside `ds/`, compression codecs and bitstreams inside `core/`, and diagnostics/I/O helpers inside `utils/`.
   - Preserve exception safety and clean up any partial output files on error.
   - Maintain backward compatibility with existing magic headers (`HUF1`, `RLE1`, `HYB1`).
3. **Build & Verify**: Compile and run the full benchmark (which performs round-trip `verify` checks on all three modes):
   ```powershell
   g++ -std=c++17 -O2 -Wall -Wextra main.cpp -o compressor.exe
   .\compressor.exe benchmark <sample-file>
   ```
4. **Repository Hygiene**: Do not commit compiled binaries or generated test/output artifacts (`*.huf`, `*.rle`, `*.cmp`, `*.tmp`, `test_*.txt`, `decompressed_*`).
5. **Pull Request**: Describe the change, benchmark impact (if performance-related), and test results.
