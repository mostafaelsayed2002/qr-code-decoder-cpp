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

    // 1. Finder Patterns + Separators (8x8 regions)
    // Top-Left
    if (row <= 8 && col <= 8)
        return false;
    // Top-Right
    if (row <= 8 && col >= (size - 8))
        return false;
    // Bottom-Left
    if (row >= (size - 8) && col <= 8)
        return false;

    // 2. Timing patterns (Row 6 and Column 6)
    if (row == 6 || col == 6)
        return false;

    // 3. Extra Alignment Pattern (Only for Version 2 and above)
    if (version >= 2)
    {
        int center = 0;
        if (version == 2)
            center = 18;
        else if (version == 3)
            center = 22;
        else if (version == 4)
            center = 26;

        // The alignment pattern is 5x5, so it spans center-2 to center+2
        if (row >= (center - 2) && row <= (center + 2) &&
            col >= (center - 2) && col <= (center + 2))
        {
            return false;
        }
    }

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

encodingModeType QRDecoder::getEncodingMode(const std::vector<bool> &bitStream, maskPattern pattern, int &bitIndex)
{
    /* getEncodingMode(bitmap, Mask used)
        Col:  19  20
            +---+---+
        19  | 4 | 3 |  <- Bit 4 (LSB)
            +---+---+
        20  | 2 | 1 |  <- Bit 1 (MSB)
            +---+---+
    */

    int modeValue = readBitsFromStream(bitStream, bitIndex, 4);
    return static_cast<encodingModeType>(modeValue);
}

int QRDecoder::getMessageLength(const std::vector<bool> &bitStream, maskPattern pattern, encodingModeType mode, int &bitIndex)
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

    int lengthBits = 0;
    if (mode == encodingModeType::NUMERIC)
        lengthBits = 10;
    else if (mode == encodingModeType::ALPHANUMERIC)
        lengthBits = 9;
    else if (mode == encodingModeType::BYTE || mode == encodingModeType::KANJI)
        lengthBits = 8;

    return readBitsFromStream(bitStream, bitIndex, lengthBits);
}

std::string QRDecoder::getMessage(const std::vector<bool> &bitStream, maskPattern pattern, encodingModeType mode, int &bitIndex, int messageLength)
{
    /*
    NOTE: Each mode has a specific way to encode the message
    * +------------------+-------------------------------+
    * |  Mode            |    storage scheme             |
    * +------------------+-------------------------------+
    * | NUMERIC          |    10 bits per 3 digits       |
    * | ALPHANUMERIC     |    11 bits per 2 characters   |
    * | BYTE (Binary)    |    8 bits(byte)               |
    * | KANJI            |    13 bits per character      |
    * +------------------+-------------------------------+
    */
    const char *alphanumericChars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";

    int bitstoRead = 0;
    if (mode == encodingModeType::NUMERIC)
        bitstoRead = 10;
    else if (mode == encodingModeType::ALPHANUMERIC)
        bitstoRead = 11;
    else if (mode == encodingModeType::BYTE)
        bitstoRead = 8;
    else if (mode == encodingModeType::KANJI)
        bitstoRead = 13;

    std::string messageData = "";
    while (messageData.length() < messageLength)
    {

        int dataValue;
        // Decode based on the mode
        if (mode == encodingModeType::NUMERIC)
        {
            // 10 bits can represent 3 digits (000 to 999)

            // If only one digit left, it will be represented in 4 bits
            if (messageLength - messageData.length() == 1)
            {
                dataValue = readBitsFromStream(bitStream, bitIndex, 4);
                messageData += std::to_string(dataValue);
                break;
            }
            // If only two digits left, it will be represented in 7 bits
            if (messageLength - messageData.length() == 2)
            {
                dataValue = readBitsFromStream(bitStream, bitIndex, 7);
                messageData += std::to_string(dataValue);
                break;
            }
            // Otherwise, we have three digits in 10 bits
            dataValue = readBitsFromStream(bitStream, bitIndex, bitstoRead);
            messageData += std::to_string(dataValue);
        }
        if (mode == encodingModeType::ALPHANUMERIC)
        {
            // 11 bits represent two characters in the alphanumeric set
            // alphanumeric set start from 0 for "0" to 44 for ":" (total 45 characters)
            // value = 45×C1​+C2​
            // C1 = value / 45
            // C2 = value % 45
            // If only one char left, it will be represented in 6 bits
            if (messageLength - messageData.length() == 1)
            {
                dataValue = readBitsFromStream(bitStream, bitIndex, 6);
                messageData += alphanumericChars[dataValue];
                break;
            }
            // Otherwise, we have two chars in 11 bits
            dataValue = readBitsFromStream(bitStream, bitIndex, 11);
            int firstCharIndex = dataValue / 45;
            int secondCharIndex = dataValue % 45;
            messageData += alphanumericChars[firstCharIndex];
            messageData += alphanumericChars[secondCharIndex];
        }
        if (mode == encodingModeType::BYTE)
        {
            // Byte mode directly maps to ASCII values
            dataValue = readBitsFromStream(bitStream, bitIndex, 8);
            messageData += static_cast<char>(dataValue);
        }

        if (mode == encodingModeType::KANJI)
        {
            // // KANJI mode uses a specific character set
            // dataValue = readBitsFromStream(bitStream, bitIndex, 13);
            // uint16_t sjis = QRKanjiToShiftJIS(dataValue);
            // messageData += ShiftJISToUTF8(sjis);
        }
    }
    return messageData;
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
    int currentVersion = (bitmap->height() - 17) / 4;

    // Step 1: Extract Format Information
    maskPattern pattern = getMaskPattern(bitmap);
    errorCorrectionLevel level = getErrorCorrectionLevel(bitmap);

    // Step 2: Get the data as a stream of bits
    std::vector<bool> bitStream = readDataBits(bitmap, pattern, currentVersion);

    // Step 3: Get the encoding mode (first 4 bits of the data stream)
    int bitIndex = 0; // Track our position
    encodingModeType mode = getEncodingMode(bitStream, pattern, bitIndex);

    // Step 4: Get the message length based on the encoding mode
    int messageLength = getMessageLength(bitStream, pattern, mode, bitIndex);

    // Step 5: Get the actual message
    std::string messageData = getMessage(bitStream, pattern, mode, bitIndex, messageLength);

    // Output the results
    std::cout << "Decoded Message: " << messageData << std::endl;
}
