#include "QRDecoder.hpp"
#include <iostream>

QRDecoder::QRDecoder()
{
}

QRDecoder::~QRDecoder()
{
}

// Helper function to read N bits out of the bitstream starting at a given index
int readBitsFromStream(const std::vector<bool> &stream, int &bitIndex, int numBits)
{
    int value = 0;
    for (int i = 0; i < numBits; ++i)
    {
        if (bitIndex >= stream.size())
            break; // Safeguard against over-reading
        value = (value << 1) | stream[bitIndex];
        bitIndex++;
    }
    return value;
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
    // Timing patterns (row 6)
    if (row == 6)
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
    * +------------------+---------------+
    * |  Encoding Mode   |  Versions 1–9 |
    * +------------------+---------------+
    * | NUMERIC          |    10 bits    |
    * | ALPHANUMERIC     |    9 bits     |
    * | BYTE (Binary)    |    8 bits     |
    * | KANJI            |    8 bits     |
    * +------------------+---------------+
    */

    int bitsToRead = 0;
    if (mode == encodingModeType::NUMERIC)
        bitsToRead = 10;
    else if (mode == encodingModeType::ALPHANUMERIC)
        bitsToRead = 9;
    else if (mode == encodingModeType::BYTE || mode == encodingModeType::KANJI)
        bitsToRead = 8;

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
            lengthValue = (lengthValue << 1) | unmaskedBit;
            bitsCollected++;
        }

        row--;
    }
    return lengthValue;
}

std::vector<bool> QRDecoder::readDataBits(const std::shared_ptr<const ZXing::BitMatrix> &bitmap, maskPattern pattern, int version)
{
    std::vector<bool> bitStream;
    int size = bitmap->height();
    bool up = true; // Start by moving upwards

    // Loop through columns in pairs (right to left)
    for (int col = size - 1; col > 0; col -= 2)
    {
        // Skip the vertical timing pattern column (always Column 6)
        if (col == 6)
        {
            col--;
        }

        // Determine the row boundaries and step direction
        int rowStart = up ? size - 1 : 0;
        int rowEnd = up ? -1 : size;
        int rowStep = up ? -1 : 1;

        for (int row = rowStart; row != rowEnd; row += rowStep)
        {
            // Each column pair consists of 'col' and 'col - 1'
            for (int i = 0; i < 2; ++i)
            {
                int currentCol = col - i;

                // Only read if it's a valid data module
                if (isData(row, currentCol, version))
                {
                    bool rawBit = bitmap->get(currentCol, row);
                    bool unmaskedBit = unmaskPixel(row, currentCol, pattern, rawBit);
                    bitStream.push_back(unmaskedBit);
                }
            }
        }
        // Change vertical direction for the next column pair
        up = !up;
    }

    return bitStream;
}

void QRDecoder::decode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{
    maskPattern pattern = getMaskPattern(bitmap);
    errorCorrectionLevel level = getErrorCorrectionLevel(bitmap);
    int currentVersion = (bitmap->height() - 17) / 4;

    // -----
    // 1. Extract EVERYTHING into a single sequential bit stream
    std::vector<bool> bitStream = readDataBits(bitmap, pattern, currentVersion);
    int bitIndex = 0; // Our parsing cursor

    // 2. Read 4 bits for Encoding Mode
    int modeValue = readBitsFromStream(bitStream, bitIndex, 4);
    encodingModeType mode = static_cast<encodingModeType>(modeValue);

    // 3. Determine how many bits represent the message length
    int bitsToReadForLength = 0;
    if (mode == encodingModeType::NUMERIC)
        bitsToReadForLength = 10;
    else if (mode == encodingModeType::ALPHANUMERIC)
        bitsToReadForLength = 9;
    else if (mode == encodingModeType::BYTE || mode == encodingModeType::KANJI)
        bitsToReadForLength = 8;

    int length = readBitsFromStream(bitStream, bitIndex, bitsToReadForLength);

        std::println("Encoding Mode: {}", static_cast<int>(modeValue));
    std::println("Message Length: {}", length);

    //=============================================
    printf("--------------------------------------------------\n");

    std::println("Mask Pattern: {}", static_cast<int>(pattern));
    std::println("Error Correction Level: {}", static_cast<int>(level));
}
