# QR Code Decoder

A model-2 QR-code **decoder** written in modern C++ (C++23). It takes a
binarized QR bitmap and reconstructs the original text message. The image →
bitmap step is handled by [zxing-cpp](https://github.com/zxing-cpp/zxing-cpp);
everything from the bitmap onward is implemented here.

## Features

| Capability | Status |
| --- | --- |
| Versions 1-4 | Supported |
| Numeric mode | Supported |
| Alphanumeric mode | Supported |
| Byte mode | Supported |
| Kanji mode (Shift-JIS → UTF-8) | Supported |
| All 8 data masks | Supported |
| Format-info parsing (ECL + mask read from the code) | Supported |
| Block de-interleaving (multi-block versions) | Supported |

## Building

From the repository root (the topic defaults to `QRCODE`):

```sh
cmake -B build
cmake --build build -j
```

Dependencies (zxing-cpp, stb, GoogleTest) are fetched automatically by CMake.

## Running

```sh
./build/qrcode/qrcode path/to/qr.png
```

The program prints the ground-truth message (decoded by zxing-cpp) alongside
this decoder's output, and reports whether they match.

## Tests

```sh
ctest --test-dir build/qrcode/tests --output-on-failure
```

The suite has two layers:

- **Unit tests** for individual pipeline stages: mask removal, bit reading,
  format-info parsing, mode and length extraction, message building (numeric,
  alphanumeric, and byte modes), and data-module classification.
- **Batch tests** that decode 100 generated images per version (1-4) and
  compare each result against a ground-truth text file. The image folder is
  located at build time via a CMake-injected `TEST_DATA_DIR`, so the tests run
  on any machine, not just the one they were written on.

## Design

`QRDecoder` runs a fixed pipeline, one method per stage:

```
decode()
  ├─ resetState           reset per-decode state, infer version from size
  ├─ extractFormatInfo    read ECL + mask pattern from the format bits
  ├─ extractDataBits      zig-zag walk of the data modules, unmasking as it goes
  ├─ deInterleave         reorder codewords for multi-block versions
  ├─ extractEncodingMode  read the 4-bit mode indicator
  ├─ extractMessageLength read the character-count indicator
  └─ buildMessage         decode per mode into the final string
```

The data-module traversal is a deliberate plain loop: the zig-zag order is
stateful, so a hand-written loop is clearer than a range pipeline. Likewise the
8 masks and the encoding modes are handled with `switch` statements rather than
runtime polymorphism — the sets are fixed and known at compile time, so a
`switch` is the correct, zero-overhead choice.

## Modern C++ used

- **`std::array`** — fixed-size lookup tables for grid geometry and block
  interleaving (`ALIGNMENT_CENTERS`, `INTERLEAVE_TABLE`), instead of C arrays.
- **`std::string_view`** — non-owning view over the constant alphanumeric table.
- **`std::format`** — zero-padding of numeric segments (`"{:03}"`).
- **Scoped enums with explicit underlying type** (`: std::uint8_t`) for modes,
  ECL, and masks — type-safe and sized to their on-wire bit values.
- **`std::shared_ptr` / `std::unique_ptr`** — shared read-only ownership of the
  input bitmap, and a `unique_ptr` with a custom deleter wrapping the stb image
  buffer (RAII over a C API). No raw `new`/`delete`.
- **`constexpr`** lookup tables and default member initializers.
- **const-correctness** — read-only helpers (`isData`, `unmaskPixel`) are
  `const` member functions.

## Documentation & tooling

- **API docs** — generate browsable HTML with Doxygen:
  ```sh
  cd qrcode && doxygen Doxyfile      # output: qrcode/docs/html/index.html
  ```
- **Linter** — a `.clang-tidy` config at the repository root drives modern-C++
  and bug-finding checks (also surfaced live by the clangd editor extension).
