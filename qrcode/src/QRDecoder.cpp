#include "QRDecoder.hpp"
#include <iostream>

QRDecoder::QRDecoder()
{
}

QRDecoder::~QRDecoder()
{
}

encodingModeType QRDecoder::getEncodingMode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{
    // For version 1, the mode indicator is located at (20, 19), (20, 20), (19, 20), (19, 19).
    /*
        Col:  19  20
            +---+---+
        19  | 4 | 3 |  <- Bit 4 (LSB) and Bit 3 of mode indicator
            +---+---+
        20  | 2 | 1 |  <- Bit 2 and Bit 1 (MSB) of mode indicator
            +---+---+
            1 2 3 4
            0 0 0 1 -> Numeric
            0 0 1 0 -> Alphanumeric
            concatenate the bits, so shift left
            1 by 3
            2 by 2
            3 by 1
            4 by 0
    */
    // NOTE : maybe error happens if the mask pattern is not valid
    // Handle later.
    encodingModeType mode;
    mode = static_cast<encodingModeType>((bitmap->get(20, 20) << 0) |
                                         (bitmap->get(19, 20) << 1) |
                                         (bitmap->get(20, 19) << 2) |
                                         (bitmap->get(19, 19) << 3));

    return mode;
}

errorCorrectionLevel QRDecoder::getErrorCorrectionLevel(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{
    // For version 1, the error correction level is located at (8,0)(8,1)
    // and also there is redundant information at (20, 8), (19, 8)
    /*

                  0    1
                +---+---+
            8   | x | y |
                +---+---+
            x y
            0 0 -> H
            0 1 -> Q
            1 0 -> M
            1 1 -> L

    */
    // NOTE : maybe error happens if the mask pattern is not valid
    // Handle later.
    errorCorrectionLevel level;
    level = static_cast<errorCorrectionLevel>((bitmap->get(8, 0) << 1) |
                                              (bitmap->get(8, 1) << 0));
    return level;
}

maskPattern QRDecoder::getMaskPattern(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{
    // For version 1, the mask pattern is located at (8,2)(8,3)(8,4)
    /*
                  2   3   4
                +---+---+---+
            8   | x | y | z |
                +---+---+---+
            x y z
            0 0 0 -> PATTERN000
            0 0 1 -> PATTERN001
            ...
            1 1 1 -> PATTERN111

    */

    // NOTE : maybe error happens if the mask pattern is not valid
    // Handle later.
    maskPattern pattern;
    pattern = static_cast<maskPattern>((bitmap->get(8, 2) << 2) |
                                       (bitmap->get(8, 3) << 1) |
                                       (bitmap->get(8, 4) << 0));
}

int getMessageLength(const std::shared_ptr<const ZXing::BitMatrix> &bitmap, encodingModeType mode)
{

    if (mode == encodingModeType::NUMERIC)
    {
    }
    else if (mode == encodingModeType::ALPHANUMERIC)
    {
    }
    else if (mode == encodingModeType::BYTE)
    {
    }
}

void QRDecoder::decode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap)
{

    // Steps
    // 1. get the Level of error correction and mode (numeric, alphanumeric, byte) from the format information

    encodingModeType mode = getEncodingMode(bitmap);
    errorCorrectionLevel level = getErrorCorrectionLevel(bitmap);
    maskPattern pattern = getMaskPattern(bitmap);

    // 2. get the mask pattern
    // 3. get error correction for mask pattern and level of error correction
    // 4. read and unmask the data bits
    // 5. convert it to human readable format (ASCII) and print it out.

    std::println("bitmap: {}", bitmap->height());
    std::println("bitmap: {}", bitmap->width());
}
