#ifndef QRDECODER_HPP
#define QRDECODER_HPP

#include <memory>
#include <BitMatrix.h>

enum class encodingModeType
{
    END_OF_MESSAGE, // 0000 0
    NUMERIC,        // 0001 1
    ALPHANUMERIC,   // 0010 2
    BYTE = 4,       // 0100 4
    KANJI = 8,      // 1000 8

};

enum class errorCorrectionLevel
{
    H, // 00  30%
    Q, // 01  25%
    M, // 00  15%
    L  // 11  7%
};

enum class maskPattern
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

    encodingModeType getEncodingMode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap, maskPattern pattern);
    errorCorrectionLevel getErrorCorrectionLevel(const std::shared_ptr<const ZXing::BitMatrix> &bitmap);
    maskPattern getMaskPattern(const std::shared_ptr<const ZXing::BitMatrix> &bitmap);
    int getMessageLength(const std::shared_ptr<const ZXing::BitMatrix> &bitmap, encodingModeType mode, maskPattern pattern, int version);
    std::vector<bool> readDataBits(const std::shared_ptr<const ZXing::BitMatrix> &bitmap, maskPattern pattern, int version);

public:
    QRDecoder();
    ~QRDecoder();
    void decode(const std::shared_ptr<const ZXing::BitMatrix> &bitmap);
};

#endif