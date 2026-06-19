#include "QRDecoder.hpp"
#include <string>
#include <iostream>
#include <TextDecoder.h>
#include <CharacterSet.h>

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
        maskCondition = (((row * col) % 2 + (row * col) % 3) == 0);
        break;
    case MaskPattern::PATTERN001:
        maskCondition = ((row / 2 + col / 3) % 2 == 0);
        break;
    case MaskPattern::PATTERN010:
        maskCondition = ((((row * col) % 3) + row + col) % 2) == 0;
        break;
    case MaskPattern::PATTERN011:
        maskCondition = ((((row * col) % 3) + row * col) % 2 == 0);
        break;
    case MaskPattern::PATTERN100:
        maskCondition = ((row % 2) == 0);
        break;
    case MaskPattern::PATTERN101:
        maskCondition = ((row + col) % 2 == 0);
        break;
    case MaskPattern::PATTERN110:
        maskCondition = ((row + col) % 3 == 0);
        break;
    case MaskPattern::PATTERN111:
        maskCondition = ((col % 3) == 0);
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


    */

    // Error Correction Level (Bits 14 & 13)
    int bit14 = currentBitmap_->get(0, FORMAT_INFO_COORD);
    int bit13 = currentBitmap_->get(1, FORMAT_INFO_COORD);

    // Mask Pattern (Bits 12, 11, 10)
    int bit12 = currentBitmap_->get(2, FORMAT_INFO_COORD);
    int bit11 = currentBitmap_->get(3, FORMAT_INFO_COORD);
    int bit10 = currentBitmap_->get(4, FORMAT_INFO_COORD);

    currentECL_ = static_cast<ErrorCorrectionLevel>((bit14 << 1) | (bit13 << 0));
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

// void QRDecoder::applyErrorCorrection()
// {
//     // Reed-Solomon correction for single-block codes (all of version 1, and the
//     // single-block version 2-4 / ECL combinations). Multi-block codes interleave
//     // several RS blocks, which must be split apart in deInterleave() first, so
//     // they are left untouched here.
//     InterleaveInfo info = INTERLEAVE_TABLE[currentVersion_][static_cast<int>(currentECL_)];
//     if (info.numBlocks != 1)
//         return;

//     int totalBytes = static_cast<int>(bitStream_.size()) / BYTE;
//     int dataBytes = info.numBytesPerBlock;
//     int ecBytes = totalBytes - dataBytes;
//     if (ecBytes <= 0)
//         return;

//     // Pack the bitstream into codeword bytes (MSB first).
//     std::vector<std::uint8_t> codeword(totalBytes);
//     for (int b = 0; b < totalBytes; ++b)
//     {
//         std::uint8_t value = 0;
//         for (int k = 0; k < BYTE; ++k)
//             value = (value << 1) | bitStream_[b * BYTE + k];
//         codeword[b] = value;
//     }

//     auto corrected = reedSolomon_.correct(codeword, ecBytes);
//     if (!corrected)
//         return; // unrecoverable: leave the raw bits for a best-effort decode

//     // Unpack the corrected codewords back into the bitstream.
//     for (int b = 0; b < totalBytes; ++b)
//         for (int k = 0; k < BYTE; ++k)
//             bitStream_[b * BYTE + k] = ((*corrected)[b] >> (BYTE - 1 - k)) & 1;
//     bitIndex_ = 0;
// }

void QRDecoder::deInterleave()
{
    /*
     * Number of blocks per version and ECL level
     * +---------+---+---+---+---+
     * | Version | L | M | Q | H |
     * +---------+---+---+---+---+
     * |    1    | 1 | 1 | 1 | 1 |
     * |    2    | 1 | 1 | 1 | 1 |
     * |    3    | 1 | 1 | 2 | 2 |
     * |    4    | 1 | 2 | 2 | 4 |
     * +---------+---+---+---+---+
     * Each block has the same number of bytes (for our supported versions)
     * block Number = byteNumber % numBlocks
     * byte Position within Block = byteNumber / numBlocks
     *
     * Steps to get the correct order of bytes:
     * 1. Convert the bitstream to bytestream.
     * 2. De-interleave the bytestream to get the correct order of bytes.
     * 3. Convert the bytestream back to bitstream to be able to support different encoding modes
     */

    InterleaveInfo info = INTERLEAVE_TABLE[currentVersion_][static_cast<int>(currentECL_)];

    // There is only one block, no interleaving
    if (info.numBlocks <= 1)
        return;

    int numBytesPerBlock = info.numBytesPerBlock;
    int numBlocks = info.numBlocks;
    int totalNumBytes = numBytesPerBlock * numBlocks;

    // Convert bitstream to bytestream
    std::vector<int> unorderByteStream;
    for (size_t i = 0; i + BYTE <= bitStream_.size(); i += BYTE)
    {
        int byte = 0;
        for (int b = 0; b < BYTE; ++b)
            byte = (byte << 1) | bitStream_[i + b];
        unorderByteStream.push_back(byte);
    }

    // De-interleave the bytestream to get the correct order of bytes

    std::vector<int> byteStream(totalNumBytes);
    for (int position = 0; position < numBytesPerBlock; ++position)
    {
        for (int block = 0; block < numBlocks; ++block)
        {

            // Similar to Cuda programming: selecting thread inside block and block inside grid.
            // int row = blockIdx.y * blockDim.y + threadIdx.y;

            int interleavedIndex = position * numBlocks + block;

            byteStream[block * numBytesPerBlock + position] = unorderByteStream[interleavedIndex];
        }
    }

    // Convert the bytestream back to bitstream again
    bitStream_.clear();
    for (int byte : byteStream)
        for (int bit = BYTE - 1; bit >= 0; --bit)
            bitStream_.push_back((byte >> bit) & 1);

    bitIndex_ = 0;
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
        break;
    }
    messageLength_ = readBits(lengthBits);
}

std::string QRDecoder::buildMessage()
{
    const char *alphanumericChars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";
    std::string messageData = "";

    size_t charsDone = 0;
    while (charsDone < messageLength_)
    {
        int dataValue;
        int remainingChars = messageLength_ - charsDone;

        if (currentMode_ == EncodingMode::NUMERIC)
        {
            if (remainingChars == 1)
            {
                dataValue = readBits(NUMERIC_BITS_1_DIGIT);
                messageData += std::to_string(dataValue);
                charsDone += 1;
                break;
            }
            if (remainingChars == 2)
            {
                dataValue = readBits(NUMERIC_BITS_2_DIGITS);
                std::string digits = std::to_string(dataValue);
                if (digits.length() == 1)
                    digits = "0" + digits;
                messageData += digits;
                charsDone += 2;
                break;
            }
            dataValue = readBits(NUMERIC_BITS_3_DIGITS);
            std::string digits = std::to_string(dataValue);
            while (digits.length() < 3)
                digits = "0" + digits;
            messageData += digits;
            charsDone += 3;
        }
        else if (currentMode_ == EncodingMode::ALPHANUMERIC)
        {
            if (remainingChars == 1)
            {
                dataValue = readBits(ALPHANUMERIC_BITS_1_CHAR);
                messageData += alphanumericChars[dataValue];
                charsDone += 1;
                break;
            }
            dataValue = readBits(ALPHANUMERIC_BITS_2_CHARS);
            messageData += alphanumericChars[dataValue / ALPHANUMERIC_RADIX];
            messageData += alphanumericChars[dataValue % ALPHANUMERIC_RADIX];
            charsDone += 2;
        }
        else if (currentMode_ == EncodingMode::BYTE)
        {
            dataValue = readBits(BYTE_BITS_PER_CHAR);
            messageData += static_cast<char>(dataValue);
            charsDone += 1;
        }
        else if (currentMode_ == EncodingMode::KANJI)
        {
            dataValue = readBits(KANJI_BITS_PER_CHAR);

            // Undo the *0xC0 packing back into a two-byte value.
            int msb = dataValue / 0xC0;
            int lsb = dataValue % 0xC0;
            int shiftJIS = (msb << 8) | lsb;

            // Add back the offset that was subtracted during encoding.
            if (shiftJIS < 0x1F00)
                shiftJIS += 0x8140;
            else
                shiftJIS += 0xC140;

            // The two bytes above are Shift-JIS; convert to UTF-8 so the
            // decoded message matches the (UTF-8) ground truth and prints
            // correctly, instead of emitting raw Shift-JIS bytes.
            const uint8_t sjisBytes[2] = {
                static_cast<uint8_t>((shiftJIS >> 8) & 0xFF),
                static_cast<uint8_t>(shiftJIS & 0xFF)};
            messageData += ZXing::BytesToUtf8(
                ZXing::ByteView(sjisBytes, 2), ZXing::CharacterSet::Shift_JIS);
            charsDone += 1;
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
    // applyErrorCorrection();
    deInterleave();

    std::string message;

    // Handle Cases with Multiple Encoding Modes
    while (bitIndex_ + 4 <= bitStream_.size())
    {
        extractEncodingMode(); // sets currentMode_
        if (currentMode_ == EncodingMode::END_OF_MESSAGE)
            break;

        extractMessageLength();

        message += buildMessage();
    }
    return message;

    return buildMessage();
}