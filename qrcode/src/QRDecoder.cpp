#include "QRDecoder.hpp"
#include <string>

QRDecoder::QRDecoder() : bitIndex_(0), currentVersion_(0), messageLength_(0) {}

QRDecoder::~QRDecoder() {}

void QRDecoder::resetState(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{
    currentBitmap_ = bitmap;
    bitStream_.clear();
    bitIndex_ = 0;
    currentVersion_ = (bitmap->height() - BASE_MODULE_SIZE) / MODULE_STEP_PER_VERSION;
    messageLength_ = 0;
}

int QRDecoder::readBits(int numBits)
{
    int value = 0;
    for (int i = 0; i < numBits; ++i)
    {
        if (bitIndex_ >= bitStream_.size())
            break;
        value = (value << 1) | bitStream_[bitIndex_];
        bitIndex_++;
    }
    return value;
}

bool QRDecoder::isData(int row, int col) const
{
    int size = BASE_MODULE_SIZE + (currentVersion_ * MODULE_STEP_PER_VERSION);

    // 1. Finder Patterns + Separators
    if (row <= FINDER_PATTERN_SIZE && col <= FINDER_PATTERN_SIZE)
        return false;
    if (row <= FINDER_PATTERN_SIZE && col >= (size - FINDER_PATTERN_SIZE))
        return false;
    if (row >= (size - FINDER_PATTERN_SIZE) && col <= FINDER_PATTERN_SIZE)
        return false;

    // 2. Timing patterns
    if (row == TIMING_PATTERN_COORD || col == TIMING_PATTERN_COORD)
        return false;

    // 3. Alignment Pattern (Version 2 to 4)
    if (currentVersion_ >= 2 && currentVersion_ <= 4)
    {
        int center = ALIGNMENT_CENTERS[currentVersion_];

        if (row >= (center - ALIGNMENT_RADIUS) && row <= (center + ALIGNMENT_RADIUS) &&
            col >= (center - ALIGNMENT_RADIUS) && col <= (center + ALIGNMENT_RADIUS))
        {
            return false;
        }
    }
    return true;
}

bool QRDecoder::unmaskPixel(int row, int col, bool rawBit) const
{
    bool maskCondition = false;
    switch (currentPattern_)
    {
    case MaskPattern::PATTERN000:
        maskCondition = ((row + col) % 2 == 0);
        break;
    case MaskPattern::PATTERN001:
        maskCondition = (row % 2 == 0);
        break;
    case MaskPattern::PATTERN010:
        maskCondition = (col % 3 == 0);
        break;
    case MaskPattern::PATTERN011:
        maskCondition = ((row + col) % 3 == 0);
        break;
    case MaskPattern::PATTERN100:
        maskCondition = ((row / 2 + col / 3) % 2 == 0);
        break;
    case MaskPattern::PATTERN101:
        maskCondition = (((row * col) % 2 + (row * col) % 3) == 0);
        break;
    case MaskPattern::PATTERN110:
        maskCondition = ((((row * col) % 3 + row * col) % 2) == 0);
        break;
    case MaskPattern::PATTERN111:
        maskCondition = ((((row * col) % 3 + row + col) % 2) == 0);
        break;
    }
    return rawBit ^ maskCondition;
}

void QRDecoder::extractFormatInfo()
{
    /*
        Format Information Extraction (Bits 14 down to 10)
        These bits are located in Row 8, Columns 0 through 4.

            Col:    0     1     2     3     4
                  +-----+-----+-----+-----+-----+
            Row 8 | b14 | b13 | b12 | b11 | b10 |
                  +-----+-----+-----+-----+-----+
                     │     │     │     │     │
                     └──┬──┘     └───┬─┴─────┘
                     ECL (2 bits)   Mask Pattern (3 bits)

            Mapping to bitmap->get(col, row):
            - Bit 14 -> get(0, 8)
            - Bit 13 -> get(1, 8)
            - Bit 12 -> get(2, 8)
            - Bit 11 -> get(3, 8)
            - Bit 10 -> get(4, 8)

            NOTE: The entire 15-bit format information must be unmasked by
            XORing it with the pattern 0b101010000010010 (0x5412).

                1   0   1   0   1   0  0  0  0  0  1  0  0  1  0
            XOR
                b14 b13 b12 b11 b10 b9 b8 b7 b6 b5 b4 b3 b2 b1 b0
                │   │   │   │   │
                │   │   └───┴───┴── Mask Pattern (b12^1, b11^0, b10^1)
                └───┴────────────── Error Correction (b14^1, b13^0)

                (b9 ... b0 = BCH error correction bits, not used here)
    */

    // Error Correction Level (Bits 14 & 13)
    int bit14 = currentBitmap_->get(0, FORMAT_INFO_COORD) ^ 1;
    int bit13 = currentBitmap_->get(1, FORMAT_INFO_COORD) ^ 0;
    currentECL_ = static_cast<ErrorCorrectionLevel>((bit14 << 1) | (bit13 << 0));

    // Mask Pattern (Bits 12, 11, 10)
    int bit12 = currentBitmap_->get(2, FORMAT_INFO_COORD) ^ 1;
    int bit11 = currentBitmap_->get(3, FORMAT_INFO_COORD) ^ 0;
    int bit10 = currentBitmap_->get(4, FORMAT_INFO_COORD) ^ 1;
    currentPattern_ = static_cast<MaskPattern>((bit12 << 2) | (bit11 << 1) | (bit10 << 0));
}

void QRDecoder::extractDataBits()
{
    int size = currentBitmap_->height();
    bool up = true;

    for (int col = size - 1; col > 0; col -= 2)
    {
        if (col == TIMING_PATTERN_COORD)
            col--;

        int rowStart = up ? size - 1 : 0;
        int rowEnd = up ? -1 : size;
        int rowStep = up ? -1 : 1;

        for (int row = rowStart; row != rowEnd; row += rowStep)
        {
            for (int i = 0; i < 2; ++i)
            {
                int currentCol = col - i;
                if (isData(row, currentCol))
                {
                    bool rawBit = currentBitmap_->get(currentCol, row);
                    bitStream_.push_back(unmaskPixel(row, currentCol, rawBit));
                }
            }
        }
        up = !up;
    }
}

void QRDecoder::extractEncodingMode()
{
    /*
        Col: 19  20
            +---+---+
        19  | 4 | 3 |  <- Bit 4 (LSB)
            +---+---+
        20  | 2 | 1 |  <- Bit 1 (MSB)
            +---+---+
    */
    int modeValue = readBits(4);
    currentMode_ = static_cast<EncodingMode>(modeValue);
}
void QRDecoder::extractMessageLength()
{
    int lengthBits = 0;
    switch (currentMode_)
    {
    case EncodingMode::NUMERIC:
        lengthBits = LENGTH_BITS_NUMERIC;
        break;
    case EncodingMode::ALPHANUMERIC:
        lengthBits = LENGTH_BITS_ALPHANUMERIC;
        break;
    case EncodingMode::BYTE:
        lengthBits = LENGTH_BITS_BYTE;
        break;
    case EncodingMode::KANJI:
        lengthBits = LENGTH_BITS_KANJI;
        break;
    default:
        lengthBits = 0;
    }
    messageLength_ = readBits(lengthBits);
}

std::string QRDecoder::buildMessage()
{
    const char *alphanumericChars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";
    std::string messageData = "";

    while (messageData.length() < messageLength_)
    {
        int dataValue;
        int remainingChars = messageLength_ - messageData.length();

        if (currentMode_ == EncodingMode::NUMERIC)
        {
            if (remainingChars == 1)
            {
                dataValue = readBits(NUMERIC_BITS_1_DIGIT);
                messageData += std::to_string(dataValue);
                break;
            }
            if (remainingChars == 2)
            {
                dataValue = readBits(NUMERIC_BITS_2_DIGITS);
                std::string digits = std::to_string(dataValue);
                if (digits.length() == 1)
                    digits = "0" + digits;
                messageData += digits;
                break;
            }
            dataValue = readBits(NUMERIC_BITS_3_DIGITS);
            std::string digits = std::to_string(dataValue);
            while (digits.length() < 3)
                digits = "0" + digits;
            messageData += digits;
        }
        else if (currentMode_ == EncodingMode::ALPHANUMERIC)
        {
            if (remainingChars == 1)
            {
                dataValue = readBits(ALPHANUMERIC_BITS_1_CHAR);
                messageData += alphanumericChars[dataValue];
                break;
            }
            dataValue = readBits(ALPHANUMERIC_BITS_2_CHARS);
            messageData += alphanumericChars[dataValue / ALPHANUMERIC_RADIX];
            messageData += alphanumericChars[dataValue % ALPHANUMERIC_RADIX];
        }
        else if (currentMode_ == EncodingMode::BYTE)
        {
            dataValue = readBits(BYTE_BITS_PER_CHAR);
            messageData += static_cast<char>(dataValue);
        }
        else if (currentMode_ == EncodingMode::KANJI)
        {
            // Placeholder for Kanji implementation
            break;
        }
    }
    return messageData;
}

std::string QRDecoder::decode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{
    if (!bitmap)
        return "";

    resetState(bitmap);

    extractFormatInfo();
    extractDataBits();
    extractEncodingMode();
    extractMessageLength();

    return buildMessage();
}