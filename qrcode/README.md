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
| Reed-Solomon error correction | Implemented as a standalone module (see below) |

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

- **Unit tests** for individual stages (mask removal, bit reading, format
  parsing, message building) and for the `ReedSolomon` corrector.
- **Batch tests** that decode 100 generated images per version (1-4) and
  compare against a ground-truth text file.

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
stateful, so a hand-written loop is clearer than a range pipeline.

### Reed-Solomon module

`ReedSolomon` (in `include/ReedSolomon.hpp` / `src/ReedSolomon.cpp`) is a
self-contained error corrector kept separate from `QRDecoder` because it deals
in finite-field math, not QR layout. This separation lets it be unit-tested
directly against raw codewords. It implements the full decode chain over
GF(256) (primitive polynomial `0x11D`, generator alpha = 2):

```
syndromes → error locator (Berlekamp-Massey) → Chien search → Forney → correct
```

It can repair up to `nEC / 2` byte errors per block and reports
`std::unexpected(RSError)` when a block carries more errors than it can fix.

## Modern C++ used

- **`std::expected` / `std::unexpected`** — error signalling from `ReedSolomon::correct`.
- **`std::span`** — zero-copy view over the codeword input.
- **`std::array`** — fixed-size GF(256) log/antilog tables.
- **`std::ranges`** algorithms (`any_of`) and structured pipeline methods.
- **`std::shared_ptr` / `std::unique_ptr`** — ownership of the bitmap and the
  stb image buffer (RAII over a C API).
- **Scoped enums** with explicit on-wire values for modes, ECL, and masks.
- **`constexpr`** lookup tables for grid geometry and block interleaving.

## API docs

Generate browsable HTML API documentation with:

```sh
cd qrcode && doxygen Doxyfile      # output: qrcode/docs/html/index.html
```
