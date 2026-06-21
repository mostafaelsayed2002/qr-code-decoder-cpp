/**
 * @file QRDecoder.hpp
 * @brief Decoder for model-2 QR codes (versions 1-4) from a binarized bitmap.
 *
 * The decoder turns a @c ZXing::BitMatrix into the original text. It runs a
 * fixed pipeline: read the format information, walk the data modules, undo the
 * mask, de-interleave the blocks, then read the mode, length, and message.
 * Numeric, alphanumeric, byte, and kanji modes are supported.
 */
#ifndef QRDECODER_HPP
#define QRDECODER_HPP

#include <array>
#include <cstdint>
#include <memory>
#include <vector>
#include <string>
#include <BitMatrix.h>
#include <gtest/gtest_prod.h>
// #include "ReedSolomon.hpp"

/**
 * @brief QR encoding mode, as stored in the 4-bit mode indicator.
 *
 * The numeric values are the on-wire bit patterns defined by the QR standard.
 */
enum class EncodingMode : std::uint8_t
{
    END_OF_MESSAGE = 0, ///< Terminator: no more data follows.
    NUMERIC = 1,        ///< Digits 0-9, packed 3 per 10 bits.
    ALPHANUMERIC = 2,   ///< 45-character set, packed 2 per 11 bits.
    BYTE = 4,           ///< Raw 8-bit bytes.
    KANJI = 8,          ///< Shift-JIS double-byte characters, 13 bits each.
};

/**
 * @brief Error-correction level, ordered to match the 2-bit format value.
 *
 * Higher levels devote more codewords to recovery: H ~30%, Q ~25%,
 * M ~15%, L ~7%.
 */
enum class ErrorCorrectionLevel : std::uint8_t
{
    H, ///< 00 - ~30% recovery.
    Q, ///< 01 - ~25% recovery.
    M, ///< 10 - ~15% recovery.
    L  ///< 11 - ~7% recovery.
};

/**
 * @brief The eight data-masking patterns defined by the QR standard.
 *
 * Each value selects a boolean condition over (row, col); the data modules are
 * XOR-ed with that condition to even out the black/white distribution.
 */
enum class MaskPattern : std::uint8_t
{
    PATTERN000, ///< ((((row * col) % 2) + ((row * col) % 3)) == 0)
    PATTERN001, ///< ((row / 2 + col / 3) % 2 == 0)
    PATTERN010, ///< ((((row * col) % 3) + row + col) % 2) == 0
    PATTERN011, ///< ((((row * col) % 3) + row * col) % 2 == 0)
    PATTERN100, ///< ((row % 2) == 0)
    PATTERN101, ///< ((row + col) % 2 == 0)
    PATTERN110, ///< ((row + col) % 3 == 0)
    PATTERN111  ///< ((col % 3) == 0)
};

/**
 * @brief Decodes a QR-code bitmap into its original text message.
 *
 * Construct once and call @ref decode for each bitmap. The class keeps the
 * per-decode state (current bitmap, extracted bit stream, version, mask, ECL,
 * mode, length) as private members; @ref resetState clears it at the start of
 * every call so a single instance can decode many codes in turn.
 */
class QRDecoder
{
private:
    // --- Google Test Friends ---
    FRIEND_TEST(QRDecoderTest, IdentifiesDataModules);
    FRIEND_TEST(QRDecoderTest, UnmasksPixelsCorrectly);
    FRIEND_TEST(QRDecoderTest, ReadsBitsCorrectly);
    FRIEND_TEST(QRDecoderTest, ExtractsFormatInfo);

    FRIEND_TEST(QRDecoderTest, ExtractsEncodingMode);
    FRIEND_TEST(QRDecoderTest, ExtractsMessageLength);
    FRIEND_TEST(QRDecoderTest, BuildsNumericMessage);
    FRIEND_TEST(QRDecoderTest, BuildsAlphanumericMessage);
    FRIEND_TEST(QRDecoderTest, BuildsByteMessage);

    // --- Grid Layout Constants ---
    static constexpr int BASE_MODULE_SIZE = 17;
    static constexpr int MODULE_STEP_PER_VERSION = 4;
    static constexpr int FINDER_PATTERN_SIZE = 8;
    static constexpr int TIMING_PATTERN_COORD = 6;
    static constexpr int FORMAT_INFO_COORD = 8;

    // Maps version (index) to alignment pattern center coordinate.
    // V0(placeholder) and V1 don't use this, so they are 0. V2=18, V3=22, V4=26.
    static constexpr std::array<int, 5> ALIGNMENT_CENTERS = {0, 0, 18, 22, 26};
    static constexpr int ALIGNMENT_RADIUS = 2; // Spans center-2 to center+2

    // Bits in the mode indicator that starts every encoded segment.
    static constexpr int MODE_INDICATOR_BITS = 4;

    // --- Decoding Radix and Length Constants ---
    static constexpr int ALPHANUMERIC_RADIX = 45;

    static constexpr int NUMERIC_BITS_3_DIGITS = 10;
    static constexpr int NUMERIC_BITS_2_DIGITS = 7;
    static constexpr int NUMERIC_BITS_1_DIGIT = 4;

    static constexpr int ALPHANUMERIC_BITS_2_CHARS = 11;
    static constexpr int ALPHANUMERIC_BITS_1_CHAR = 6;

    static constexpr int BYTE_BITS_PER_CHAR = 8;
    static constexpr int KANJI_BITS_PER_CHAR = 13;

    // --- Character Count Indicator Lengths
    static constexpr int LENGTH_BITS_NUMERIC = 10;
    static constexpr int LENGTH_BITS_ALPHANUMERIC = 9;
    static constexpr int LENGTH_BITS_BYTE = 8;
    static constexpr int LENGTH_BITS_KANJI = 8;

    // --- Interleaving
    static constexpr int BITS_PER_BYTE = 8;

    struct InterleaveInfo
    {
        int numBytesPerBlock;
        int numBlocks;
    };

    // Number of blocks and bytes per block varies based on V and ECL. As the following:
    static constexpr std::array<std::array<InterleaveInfo, 4>, 5> INTERLEAVE_TABLE = {{
        // {H,        Q,        M,        L       }
        {{{0, 0}, {0, 0}, {0, 0}, {0, 0}}},     // V0 (unused) -- just to make the indexing clear
        {{{9, 1}, {13, 1}, {16, 1}, {19, 1}}},  // V1
        {{{16, 1}, {22, 1}, {28, 1}, {34, 1}}}, // V2
        {{{13, 2}, {17, 2}, {44, 1}, {55, 1}}}, // V3
        {{{9, 4}, {24, 2}, {32, 2}, {80, 1}}},  // V4
    }};

    // --- Internal State ---
    std::shared_ptr<const ZXing::BitMatrix> currentBitmap_;
    std::vector<bool> bitStream_;
    std::size_t bitIndex_;
    int currentVersion_;
    MaskPattern currentPattern_;
    ErrorCorrectionLevel currentECL_;
    EncodingMode currentMode_;
    std::size_t messageLength_;
   
    // --- Stateful Helper Methods ---
    int readBits(int numBits);
    bool isData(int row, int col) const;
    bool unmaskPixel(int row, int col, bool rawBit) const;

    // --- Processing Pipeline ---
    void extractFormatInfo();
    void extractDataBits();
    // void applyErrorCorrection();
    void deInterleave();
    void extractEncodingMode();
    void extractMessageLength();
    std::string buildMessage();

    void resetState(const std::shared_ptr<const ZXing::BitMatrix> &bitmap);

public:
    QRDecoder() = default;

    /**
     * @brief Decodes a single QR-code bitmap.
     * @param bitmap Binarized QR matrix (true = black module), with the quiet
     *               zone already cropped away. Versions 1-4 are supported.
     * @return The decoded message, or an empty string if @p bitmap is null.
     */
    std::string decode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap);
};

#endif