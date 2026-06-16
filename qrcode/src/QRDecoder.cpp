#include "QRDecoder.hpp"
#include <iostream>

QRDecoder::QRDecoder()
{
}

QRDecoder::~QRDecoder()
{
}

// Helper to check if a specific coordinate belongs to a finder/separator zone
bool isData(int row, int col, int version)
{
    int size = 17 + (version * 4);
    // Top-Left
    if (row <= 8 && col <= 8)
        return false;
    // Top-Right
    if (row <= 8 && col >= (size - 8))
        return false;
    // Bottom-Left
    if (row >= (size - 8) && col <= 8)
        return false;
    return true;
}

// Helper function to evaluate the 8 dynamic mask pattern conditions
bool unmaskPixel(int row, int col, maskPattern pattern, bool rawBit)
{
    int i = row;
    int j = col;
    bool maskCondition = false;

    switch (pattern)
    {
    case maskPattern::PATTERN000: // Binary 000
        maskCondition = ((i + j) % 2 == 0);
        break;

    case maskPattern::PATTERN001: // Binary 001
        maskCondition = (i % 2 == 0);
        break;

    case maskPattern::PATTERN010: // Binary 010
        maskCondition = (j % 3 == 0);
        break;

    case maskPattern::PATTERN011: // Binary 011
        maskCondition = ((i + j) % 3 == 0);
        break;

    case maskPattern::PATTERN100: // Binary 100
        maskCondition = ((i / 2 + j / 3) % 2 == 0);
        break;

    case maskPattern::PATTERN101: // Binary 101
        maskCondition = (((i * j) % 2 + (i * j) % 3) == 0);
        break;

    case maskPattern::PATTERN110: // Binary 110
        maskCondition = ((((i * j) % 3 + i * j) % 2) == 0);
        break;

    case maskPattern::PATTERN111: // Binary 111
        maskCondition = ((((i * j) % 3 + i + j) % 2) == 0);
        break;
    }

    return rawBit ^ maskCondition;
}

encodingModeType QRDecoder::getEncodingMode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap, maskPattern pattern)
{
    /* getEncodingMode(bitmap, Mask used)
        Col:  19  20
            +---+---+
        19  | 4 | 3 |  <- Bit 4 (LSB)
            +---+---+
        20  | 2 | 1 |  <- Bit 1 (MSB)
            +---+---+

        Mapping to get(col, row):
        - Bit 1 (MSB) -> bitmap->get(20, 20)
        - Bit 2       -> bitmap->get(19, 20)
        - Bit 3       -> bitmap->get(20, 19)
        - Bit 4 (LSB) -> bitmap->get(19, 19)
    */
    bool bit1 = unmaskPixel(20, 20, pattern, bitmap->get(20, 20));
    bool bit2 = unmaskPixel(20, 19, pattern, bitmap->get(19, 20));
    bool bit3 = unmaskPixel(19, 20, pattern, bitmap->get(20, 19));
    bool bit4 = unmaskPixel(19, 19, pattern, bitmap->get(19, 19));

    return static_cast<encodingModeType>((bit1 << 3) | (bit2 << 2) | (bit3 << 1) | (bit4 << 0));
}

errorCorrectionLevel QRDecoder::getErrorCorrectionLevel(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{
    /*
        Col:    0   1
              +-----+-----+
        Row 8 | b14 | b13 |  <- Bit 14 (MSB) and Bit 13 (LSB)
              +-----+-----+

        Mapping to get(col, row):
        - Bit 14 (MSB) -> bitmap->get(0, 8)
        - Bit 13 (LSB) -> bitmap->get(1, 8)


        Note That: The format information(15bits) should unmask by XORing with 0b101010000010010 (0x5412)
            1   0   1   0   1   0  0  0  0  0  1  0  0  1  0
        XOR
            b14 b13 b12 b11 b10 b9 b8 b7 b6 b5 b4 b3 b2 b1 b0
            │   │   │   │   │
            │   │   └───┴───┴── Mask Pattern (3 bits)
            └───┴────────────── Error Correction Level (2 bits)
            b9 ... b0 = BCH error correction bits
        so be will xor bit14 with 1 and bit13 with 0 to umask
    */

    int bit1 = bitmap->get(0, 8) ^ 1;
    int bit2 = bitmap->get(1, 8) ^ 0;

    return static_cast<errorCorrectionLevel>((bit1 << 1) | (bit2 << 0));
}

maskPattern QRDecoder::getMaskPattern(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{
    /*
        Col:    2      3     4
              +-----+-----+-----+
        Row 8 | b12 | b11 | b10 |  <- Bit 12 (MSB) and Bit 10 (LSB)
              +-----+-----+-----+

        Mapping to get(col, row):
        - Bit 12 (MSB) -> bitmap->get(2, 8)
        - Bit 11       -> bitmap->get(3, 8)
        - Bit 10 (LSB) -> bitmap->get(4, 8)

        Note That: The format information(15bits) should unmask by XORing with 0b101010000010010 (0x5412)
            1   0   1   0   1   0  0  0  0  0  1  0  0  1  0
        XOR
            b14 b13 b12 b11 b10 b9 b8 b7 b6 b5 b4 b3 b2 b1 b0
            │   │   │   │   │
            │   │   └───┴───┴── Mask Pattern (3 bits)
            └───┴────────────── Error Correction Level (2 bits)
            b9 ... b0 = BCH error correction bits
            so be will xor bit12 with 1 and bit11 with 0 and bit10 with 1 to umask


    */
    int bit12 = bitmap->get(2, 8) ^ 1;
    int bit11 = bitmap->get(3, 8) ^ 0;
    int bit10 = bitmap->get(4, 8) ^ 1;

    return static_cast<maskPattern>((bit12 << 2) | (bit11 << 1) | (bit10 << 0));
}

int QRDecoder::getMessageLength(const std::shared_ptr<const ZXing::BitMatrix> &bitmap, encodingModeType mode, maskPattern pattern, int version)
{
    /*
    Col:  19  20
        +---+---+
    14  |...|...|
        +---+---+
    15  | 8 | 7 |  <- Byte Mode (V1) length ends here (Bit 8)
        +---+---+
    16  | 6 | 5 |
        +---+---+
    17  | 4 | 3 |
        +---+---+
    18  | 2 | 1 |  <- Character Count STARTS here (Bit 1 is MSB)
        +---+---+

    NOTE: The Length of the message depends on the encoding mode and version according to this table:
    * +------------------+-----------+--------------+
    * |  Encoding Mode   | Version 1 | Versions 2-4 |
    * +------------------+-----------+--------------+
    * | NUMERIC          |  10 bits  |   10 bits    |
    * | ALPHANUMERIC     |   9 bits  |    9 bits    |
    * | BYTE (Binary)    |   8 bits  |   16 bits    |
    * | KANJI            |   8 bits  |   10 bits    |
    * +------------------+-----------+--------------+
    */

    int bitsToRead = 0;
    if (mode == encodingModeType::NUMERIC)
        bitsToRead = 10;
    else if (mode == encodingModeType::ALPHANUMERIC)
        bitsToRead = 9;
    else if (mode == encodingModeType::BYTE)
        bitsToRead = (version == 1) ? 8 : 16;
    else if (mode == encodingModeType::KANJI)
        bitsToRead = (version == 1) ? 8 : 10;

    std::println("Bits to read for length: {}", bitsToRead);
    int size = bitmap->height();
    int lengthValue = 0;
    int bitsCollected = 0;

    // Start tracking right above the 4-bit mode indicator
    int row = size - 3;
    int col = size - 1;

    while (bitsCollected < bitsToRead)
    {
        for (int i = 0; i < 2 && bitsCollected < bitsToRead; ++i)
        {
            int activeCol = col - i;

            bool rawBit = bitmap->get(activeCol, row);
            bool unmaskedBit = unmaskPixel(row, activeCol, pattern, rawBit);
            printf("Reading bit at (col=%d, row=%d): raw=%d, unmasked=%d\n", col, row, rawBit, unmaskedBit);
            lengthValue = (lengthValue << 1) | unmaskedBit;
            bitsCollected++;
        }

        row--;
    }
    return lengthValue;
}

void QRDecoder::decode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{
    maskPattern pattern = getMaskPattern(bitmap);
    std::println("Mask Pattern MOOOO: {}", static_cast<int>(pattern));
    encodingModeType mode = getEncodingMode(bitmap, pattern);
    errorCorrectionLevel level = getErrorCorrectionLevel(bitmap);
    int currentVersion = (bitmap->height() - 17) / 4;
    int length = getMessageLength(bitmap, mode, pattern, currentVersion);

    std::println("Encoding Mode: {}", static_cast<int>(mode));
    std::println("Message Length: {}", length);
}