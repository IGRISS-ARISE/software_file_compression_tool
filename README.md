# File Compression Tool (DSA Project)

[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)](https://isocpp.org/)
[![Platform](https://img.shields.io/badge/Platform-Windows-0078D6?logo=windows&logoColor=white)](#build--run)
[![Build](https://img.shields.io/badge/Build-g%2B%2B%20%7C%20CMake%20%7C%20Make-success)](#build--run)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

A command-line **lossless file compression and benchmarking tool** built in C++17 using **custom Data Structures and Algorithms from scratch** — no `std::priority_queue` or `std::unordered_map`. It implements **Huffman Coding**, **Run-Length Encoding (RLE)**, and a pipelined **Hybrid (RLE + Huffman)** mode, along with bit-level I/O, Shannon entropy analysis, wall-clock benchmarking, and byte-by-byte verification.

---

## Table of Contents

- [Features](#features)
- [Architecture](#architecture)
- [Data Structures & Algorithms](#data-structures--algorithms)
- [Binary File Formats](#binary-file-formats)
- [Project Structure](#project-structure)
- [Build & Run](#build--run)
- [CLI Reference](#cli-reference)
- [Output Metrics Glossary](#output-metrics-glossary)
- [Notes & Roadmap](#notes--roadmap)
- [Author & License](#author--license)

---

## Features

- **Three Lossless Compression Modes**:
  - **Huffman Coding** (`HUF1`) — Optimal prefix-free variable-length coding using a custom Min-Heap and Hash Map.
  - **Run-Length Encoding** (`RLE1`) — Fast byte-run encoding with a 4 KB sampling heuristic (`should_use_rle`) that warns on low-repetition inputs.
  - **Hybrid Pipeline** (`HYB1`) — Applies RLE as a preprocessor to collapse long runs, followed by Huffman Coding to eliminate symbol redundancy.
- **Custom Core Data Structures**: Generic binary `MinHeap<T>` and separate-chaining `HashMap` with Knuth multiplicative hashing and dynamic rehashing.
- **Bit-Level Stream I/O**: `BitWriter` and `BitReader` pack/unpack arbitrary bit widths into byte-aligned files with header-stored padding counts (`0–7`).
- **Large & Empty File Handling**: Uses 64-bit sizes (`long long`) and C++17 `std::filesystem::file_size` to handle files larger than 2 GB as well as 0-byte files.
- **Statistical Analysis**: Computes **Shannon entropy**, theoretical minimum size, compression ratio, space savings, Huffman efficiency, and top-N byte frequency tables.
- **Wall-Clock Benchmarking**: Uses `std::chrono::steady_clock` (rather than CPU `clock()`) to measure real elapsed time and throughput (`KB/s`) across all algorithms.
- **Integrity Verification**: Byte-by-byte buffered comparison (`8 KB` blocks) confirms lossless round-trip decompression, with `is_same_file` protection preventing accidental overwrite of the input file.

---

## Architecture

```mermaid
flowchart TD
    Main["main.cpp (CLI Driver & UTF-8 Setup)"] --> Huff["core/huffman.h (Huffman Coding)"]
    Main --> RLE["core/rle.h (Run-Length Encoding)"]
    Main --> Bench["utils/benchmark.h (Wall-Clock Profiler)"]
    Main --> Stats["utils/stats.h (Shannon Entropy & Reports)"]
    Main --> FileIO["utils/file_io.h (Metadata, Magic & Verify)"]

    Huff --> Heap["ds/min_heap.h (Generic MinHeap)"]
    Huff --> Map["ds/hash_map.h (Chained HashMap)"]
    Huff --> Bits["core/bitstream.h (BitWriter / BitReader)"]
    Huff --> FileIO
    RLE --> FileIO
```

---

## Data Structures & Algorithms

| Component | File | Concept / Implementation | Time Complexity |
| :--- | :--- | :--- | :--- |
| **Huffman Tree** | `core/huffman.h` | Greedy binary tree construction + preorder bit-level serialization/deserialization + DFS code generation | `O(n + k log k)` build, `O(n)` encode/decode |
| **Min-Heap** | `ds/min_heap.h` | Generic dynamic-array binary heap (`heapify_up`, `heapify_down`, capacity doubling, Floyd `build`) | `push`/`pop`: `O(log k)`, `peek`: `O(1)`, `build`: `O(k)` |
| **Hash Map** | `ds/hash_map.h` | Separate chaining with singly-linked lists, Knuth multiplicative hash (`2654435761u`), dynamic rehash at load factor `>= 0.7` | `insert`/`get`/`contains`/`remove`: `O(1)` avg |
| **Run-Length Encoding** | `core/rle.h` | Contiguous run folding into `(count, value)` byte pairs (chunks up to `255`) + 4 KB run-density heuristic | `O(n)` |
| **Bit Packing** | `core/bitstream.h` | MSB-first bitwise accumulator (`<<`, `>>`, `&`, `\|`) with backpatched padding byte | `O(1)` per bit |
| **Frequency Table** | `utils/stats.h` | 256-entry byte histogram + selection scan for top-N frequencies | `O(n)` scan, `O(top_n * 256)` rank |
| **Stream Verification** | `utils/file_io.h` | Size pre-check + `8 KB` buffered `memcmp` across two file streams | `O(n)` |

*(Here `n` = input size in bytes and `k <= 256` = unique byte count.)*

---

## Binary File Formats

### Huffman (`HUF1`) and Hybrid (`HYB1`)

```text
[4 bytes : Magic ("HUF1" or "HYB1")]
[1 byte  : Padding bits in final byte (0–7)]
[8 bytes : Original file size (64-bit, MSB first)]
[bits    : Preorder Huffman tree (1 = internal node, 0 + 8-bit byte = leaf)]
[bits    : Variable-length Huffman encoded payload]
[0–7 bits: Trailing zero padding]
```

### Run-Length Encoding (`RLE1`)

```text
[4 bytes : Magic ("RLE1")]
[8 bytes : Original file size (long long)]
[2 bytes : (count: 1–255, value: byte)]  ×  number of runs
```

> **Hybrid (`HYB1`)** runs `RLE` first to generate a temporary `.tmp` file, then compresses that intermediate stream with `Huffman` using the `HYB1` magic header. Decompression reverses the pipeline (**Huffman → RLE**).

---

## Project Structure

```text
.
├── main.cpp              # CLI entry point, command routing, hybrid pipeline & benchmark runner
├── core/
│   ├── bitstream.h       # BitWriter and BitReader (bit-level file I/O with padding)
│   ├── huffman.h         # Huffman tree, greedy builder, serialization & codec
│   └── rle.h             # RLE encoder, decoder, stats & run-density heuristic
├── ds/
│   ├── hash_map.h        # Custom separate-chaining HashMap (byte -> bitstring)
│   └── min_heap.h        # Custom generic MinHeap priority queue
├── utils/
│   ├── benchmark.h       # Wall-clock timer (steady_clock), throughput & comparisons
│   ├── file_io.h         # Magic bytes, file sizes, equivalence check, copy & verify
│   └── stats.h           # Shannon entropy, ratio, savings, efficiency & frequency table
├── CMakeLists.txt        # CMake build configuration (C++17)
├── Makefile              # Make build configuration (C++17)
├── CONTRIBUTING.md       # Contribution guidelines
├── LICENSE               # MIT License
└── .gitignore            # Git ignore rules (binaries, IDE files, compressed/temp outputs)
```

---

## Build & Run

### Prerequisites

- **Windows** (current `main.cpp` includes `<windows.h>` for UTF-8 console output via `SetConsoleOutputCP(CP_UTF8)`)
- A C++17-compatible compiler (`g++` / MinGW-w64 or MSVC)
- Optional: `cmake` (>= 3.16) or `make`

### Option 1: Direct `g++` (MinGW-w64)

```powershell
g++ -std=c++17 -O2 -Wall -Wextra main.cpp -o compressor.exe
```

### Option 2: CMake

```powershell
cmake -S . -B build
cmake --build build --config Release
```

### Option 3: Make

```powershell
make
```

---

## CLI Reference

```text
compressor.exe compress   huffman  <input> <output>
compressor.exe compress   rle      <input> <output>
compressor.exe compress   hybrid   <input> <output>
compressor.exe decompress huffman  <input> <output>
compressor.exe decompress rle      <input> <output>
compressor.exe decompress hybrid   <input> <output>
compressor.exe info                <file>
compressor.exe verify              <file1> <file2>
compressor.exe benchmark           <input>
```

### Examples

```powershell
# Inspect file size, format magic, Shannon entropy, and top 10 bytes
.\compressor.exe info sample.txt

# Compress and decompress with Hybrid mode (RLE + Huffman)
.\compressor.exe compress hybrid sample.txt sample.cmp
.\compressor.exe decompress hybrid sample.cmp sample_restored.txt

# Confirm lossless round-trip recovery (exit code 0 = match, 1 = mismatch)
.\compressor.exe verify sample.txt sample_restored.txt

# Run Huffman, RLE, and Hybrid side by side with verification and timing
.\compressor.exe benchmark sample.txt
```

---

## Output Metrics Glossary

| Term | Formula / Meaning | Interpretation |
| :--- | :--- | :--- |
| **Shannon Entropy (`H`)** | $-\sum P(x_i) \log_2 P(x_i)$ bits/byte | Average information density (`0.0` = uniform byte, `8.0` = incompressible random data). |
| **Theoretical Min** | $\lceil H \times \text{total\_bytes} / 8 \rceil$ bytes | Lower bound for static symbol-by-symbol lossless coding (excluding metadata). |
| **Compression Ratio** | $\text{compressed\_size} / \text{original\_size}$ | `< 1.0` means compression succeeded; `> 1.0` means the file expanded. |
| **Space Saved (%)** | $(1 - \text{compressed\_size} / \text{original\_size}) \times 100$ | Percentage of storage saved (negative indicates expansion). |
| **Huffman Efficiency (%)** | $(\text{theoretical\_min} / \text{compressed\_size}) \times 100$ | How close the actual output (including headers/tree) is to the Shannon bound. |
| **Throughput (KB/s)** | $(\text{input\_size} / 1024) / \text{elapsed\_seconds}$ | Real wall-clock processing speed via `std::chrono::steady_clock`. |
| **Unique Bytes** | Count of byte values `0–255` with frequency `> 0` | Determines the number of leaves in the Huffman tree. |

---

## Notes & Roadmap

- **Current platform scope**: `main.cpp` uses `<windows.h>` solely for UTF-8 console code page setup; guarding it with `#ifdef _WIN32` will enable clean Linux/macOS builds.
- **`compress-image` CLI stub**: `main.cpp` currently parses arguments for a `compress-image` subcommand, which is not yet implemented.
- **Planned improvements**:
  - Guard `<windows.h>` and add `#include <cstdlib>` for full cross-platform compilation.
  - Buffered I/O reads/writes inside `Huffman` and `RLE` for faster multi-hundred-MB throughput.
  - Optional image compression backend and automated unit tests.

---

## Author & License

- **Author**: Piyush Tiwary
- **License**: Released under the [MIT License](LICENSE).
