# QR Code Decoder — TUM *Introduction to C++* Final Project

> **Final grade: 1.0** — the top mark on the German grading scale (1.0 = *sehr gut*, the highest grade awarded).

A model-2 QR code **decoder** written from scratch in modern C++ (C++23) for the
*Introduction to C++* course at the Technical University of Munich.

The program takes a binarized QR bitmap and reconstructs the original text
message. Only the image → bitmap step is delegated to
[zxing-cpp](https://github.com/zxing-cpp/zxing-cpp); **every stage from the
bitmap onward — format-info parsing, mask removal, the zig-zag module walk,
block de-interleaving, and message decoding — is implemented here.**

---

## Features

| Capability | Status |
| --- | --- |
| Versions 1–4 | ✅ |
| Numeric mode | ✅ |
| Alphanumeric mode | ✅ |
| Byte mode | ✅ |
| Kanji mode (Shift-JIS → UTF-8) | ✅ |
| All 8 data mask patterns | ✅ |
| Format-info parsing (ECL + mask read from the code itself) | ✅ |
| Block de-interleaving (multi-block versions) | ✅ |

## Quick start

```bash
cmake -B build && cmake --build build -j
```

Dependencies (zxing-cpp, stb, GoogleTest) are fetched automatically by CMake —
no manual installation needed. Requires CMake ≥ 3.25 and a C++23 compiler.

Decode an image:

```bash
./build/qrcode/qrcode qrcode/tests/testcases/qr01.png
```

The program prints the ground-truth message (decoded by zxing-cpp) next to this
decoder's output and reports whether the two match.

## Architecture

`QRDecoder` runs a fixed pipeline, one method per stage:

```
decode()
  ├─ resetState           reset per-decode state, infer version from grid size
  ├─ extractFormatInfo    read ECL + mask pattern from the format bits
  ├─ extractDataBits      zig-zag walk of the data modules, unmasking as it goes
  ├─ deInterleave         reorder codewords for multi-block versions
  ├─ extractEncodingMode  read the 4-bit mode indicator
  ├─ extractMessageLength read the character-count indicator
  └─ buildMessage         decode per mode into the final string
```

Design choices are deliberate rather than reflexive: the data-module traversal
is a hand-written loop because the zig-zag order is inherently stateful, and the
8 masks and 4 encoding modes are handled with `switch` statements rather than
runtime polymorphism — the sets are fixed and known at compile time, so a
`switch` is the correct zero-overhead choice.

## Modern C++ used

- **`std::array`** — `constexpr` lookup tables for grid geometry and block
  interleaving (`ALIGNMENT_CENTERS`, `INTERLEAVE_TABLE`), never C arrays.
- **`std::string_view`** — non-owning view over the constant alphanumeric table.
- **`std::format` / `std::println`** — zero-padded numeric segments (`"{:03}"`).
- **Scoped enums with an explicit underlying type** (`: std::uint8_t`) for modes,
  error-correction levels, and masks — type-safe and sized to their on-wire bit
  values.
- **`std::shared_ptr` / `std::unique_ptr`** — shared read-only ownership of the
  input bitmap, plus a `unique_ptr` with a custom deleter wrapping the stb image
  buffer (RAII over a C API). No raw `new`/`delete` anywhere.
- **const-correctness** — read-only helpers (`isData`, `unmaskPixel`) are `const`
  member functions.

## Tests

```bash
ctest --test-dir build/qrcode/tests --output-on-failure
```

Two layers of coverage:

- **Unit tests** — mask removal, bit reading, format-info parsing, mode and
  length extraction, message building (numeric, alphanumeric, byte), and
  data-module classification.
- **Batch tests** — decode 100 generated images per version (1–4) and compare
  each result against a ground-truth text file. The image folder is resolved at
  build time through a CMake-injected `TEST_DATA_DIR`, so the suite runs on any
  machine rather than only the one it was written on.

The generated batch images are not checked in (they are large and reproducible).
Regenerate them with [`qrcode/tests/randomTestCases.ipynb`](qrcode/tests/randomTestCases.ipynb),
which writes `qrcode/tests/test_images/`. Without them the unit tests still run;
the batch tests will fail loudly on the missing data rather than silently pass.

## Tooling

- **API docs** — Doxygen:
  ```bash
  cd qrcode && doxygen Doxyfile   # → qrcode/docs/html/index.html
  ```
- **Linting** — a [`.clang-tidy`](.clang-tidy) config at the repo root drives
  modern-C++ and bug-finding checks, also surfaced live via clangd.

## Repository layout

```
qrcode/          the project — decoder library, CLI, tests, Doxygen config
  include/       QRDecoder.hpp
  src/           QRDecoder.cpp
  tests/         GoogleTest suite + test-image generator notebook
vigenere/        unused course scaffolding (alternative topic)
pi/              unused course scaffolding (alternative topic)
```

The course offered three topics — QR code, Vigenère cipher, and π computation —
selectable through the `PROJECT_TOPIC` CMake cache variable. This submission
implements the QR code decoder; the other two directories are the untouched
starter scaffolding and are kept only for completeness.

---

*Technical University of Munich — Introduction to C++ (ITC), final project.*
