#ifndef QRDECODER_HPP
#define QRDECODER_HPP

#include <memory>
#include <vector>
#include <string>
#include <BitMatrix.h>
#include <gtest/gtest_prod.h>

enum class EncodingMode
{
    END_OF_MESSAGE = 0,
    NUMERIC = 1,
    ALPHANUMERIC = 2,
    BYTE = 4,
    KANJI = 8,
};

enum class ErrorCorrectionLevel
{
    H, // 00  30%
    Q, // 01  25%
    M, // 00  15%
    L  // 11  7%
};

enum class MaskPattern
{
    PATTERN000,
    PATTERN001,
    PATTERN010,
    PATTERN011,
    PATTERN100,
    PATTERN101,
    PATTERN110,
    PATTERN111
};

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

    // --- Grid Layout Constants ---
    static constexpr int BASE_MODULE_SIZE = 17;
    static constexpr int MODULE_STEP_PER_VERSION = 4;
    static constexpr int FINDER_PATTERN_SIZE = 8;
    static constexpr int TIMING_PATTERN_COORD = 6;
    static constexpr int FORMAT_INFO_COORD = 8;

    // Maps version (index) to alignment pattern center coordinate.
    // V0 and V1 don't use this, so they are 0. V2=18, V3=22, V4=26.
    static constexpr int ALIGNMENT_CENTERS[5] = {0, 0, 18, 22, 26};
    static constexpr int ALIGNMENT_RADIUS = 2; // Spans center-2 to center+2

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

    // --- Internal State ---
    std::shared_ptr<const ZXing::BitMatrix> currentBitmap_;
    std::vector<bool> bitStream_;
    int bitIndex_;
    int currentVersion_;
    MaskPattern currentPattern_;
    ErrorCorrectionLevel currentECL_;
    EncodingMode currentMode_;
    int messageLength_;

    // --- Stateful Helper Methods ---
    int readBits(int numBits);
    bool isData(int row, int col) const;
    bool unmaskPixel(int row, int col, bool rawBit) const;

    // --- Processing Pipeline ---
    void extractFormatInfo();
    void extractDataBits();
    void extractEncodingMode();
    void extractMessageLength();
    std::string buildMessage();

    void resetState(const std::shared_ptr<const ZXing::BitMatrix> &bitmap);

public:
    QRDecoder();
    ~QRDecoder();

    std::string decode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap);
};

#endif