#include <gtest/gtest.h>
#include "QRDecoder.hpp"
#include <array>
#include <fstream>
#include <string>
#include <HybridBinarizer.h>



#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

// CMake injects the absolute path to the test-image folder. The fallback keeps
// the file compilable if it is ever built outside CMake.
#ifndef TEST_DATA_DIR
#define TEST_DATA_DIR "test_images/"
#endif

TEST(QRDecoderTest, UnmasksPixelsCorrectly)
{
    QRDecoder decoder;

    // --- Test PATTERN000 ---
    // Rule: mask is TRUE where ((row*col)%2 + (row*col)%3) == 0
    decoder.currentPattern_ = MaskPattern::PATTERN000;

    // row 0, col 0 -> row*col=0 -> 0+0 == 0 (mask condition TRUE)
    // rawBit = true -> true ^ true = false
    EXPECT_FALSE(decoder.unmaskPixel(0, 0, true));

    // row 1, col 1 -> row*col=1 -> 1+1 != 0 (mask condition FALSE)
    // rawBit = true -> true ^ false = true
    EXPECT_TRUE(decoder.unmaskPixel(1, 1, true));

    // --- Test PATTERN001 ---
    // Rule: mask is TRUE where (row/2 + col/3) % 2 == 0
    decoder.currentPattern_ = MaskPattern::PATTERN001;

    // row 0, col 0 -> (0 + 0) % 2 == 0 (mask condition TRUE) -> flips
    EXPECT_FALSE(decoder.unmaskPixel(0, 0, true));
    // row 2, col 0 -> (1 + 0) % 2 != 0 (mask condition FALSE) -> no flip
    EXPECT_TRUE(decoder.unmaskPixel(2, 0, true));
}

TEST(QRDecoderTest, ReadsBitsCorrectly)
{
    QRDecoder decoder;

    // Manually inject a fake bitstream: [1, 0, 1, 1, 0]
    decoder.bitStream_ = {true, false, true, true, false};
    decoder.bitIndex_ = 0;

    // Read first 3 bits: 101 in binary -> 5 in decimal
    EXPECT_EQ(decoder.readBits(3), 5);

    // Read next 2 bits: 10 in binary -> 2 in decimal
    EXPECT_EQ(decoder.readBits(2), 2);

    // Test safeguard: trying to read past the end of the stream
    // Remaining stream is empty, so it should return 0 safely without crashing.
    EXPECT_EQ(decoder.readBits(5), 0);
}

TEST(QRDecoderTest, ExtractsFormatInfo)
{
    QRDecoder decoder;
    auto matrix = std::make_shared<ZXing::BitMatrix>(21, 21);

    // extractFormatInfo reads the 5 format bits in row 8, cols 0..4 directly
    // (no mask XOR). Set them to 1,0,1,0,1 -> ECL bits "10", mask bits "101".
    matrix->set(0, 8, true);  // Bit 14 (ECL high)
    matrix->set(1, 8, false); // Bit 13 (ECL low)
    matrix->set(2, 8, true);  // Bit 12 (mask high)
    matrix->set(3, 8, false); // Bit 11 (mask mid)
    matrix->set(4, 8, true);  // Bit 10 (mask low)

    decoder.currentBitmap_ = matrix;

    // Run the pipeline step
    decoder.extractFormatInfo();

    // ECL bits "10" -> value 2 -> ErrorCorrectionLevel 'M'
    // Mask bits "101" -> value 5 -> MaskPattern 'PATTERN101'
    EXPECT_EQ(decoder.currentECL_, ErrorCorrectionLevel::M);
    EXPECT_EQ(decoder.currentPattern_, MaskPattern::PATTERN101);
}

TEST(QRDecoderTest, ExtractsEncodingMode)
{
    QRDecoder decoder;

    // Alphanumeric mode is represented by binary 0010 (Decimal 2)
    decoder.bitStream_ = {false, false, true, false};
    decoder.bitIndex_ = 0;

    decoder.extractEncodingMode();

    EXPECT_EQ(decoder.currentMode_, EncodingMode::ALPHANUMERIC);
}

TEST(QRDecoderTest, ExtractsMessageLength)
{
    QRDecoder decoder;

    // Set the state to Numeric Mode (which dictates we must read exactly 10 bits)
    decoder.currentMode_ = EncodingMode::NUMERIC;

    // Let's inject 10 bits representing the number 5 (binary: 0000000101)
    decoder.bitStream_ = {false, false, false, false, false, false, false, true, false, true};
    decoder.bitIndex_ = 0;

    decoder.extractMessageLength();

    EXPECT_EQ(decoder.messageLength_, 5);
}

TEST(QRDecoderTest, BuildsNumericMessage)
{
    QRDecoder decoder;

    // Setup the state for a 3-character numeric message
    decoder.currentMode_ = EncodingMode::NUMERIC;
    decoder.messageLength_ = 3;

    // We want the output to be "007". The integer value is 7.
    // In Numeric mode, 3 digits are packed into 10 bits.
    // 7 in 10-bit binary is: 0000000111
    decoder.bitStream_ = {false, false, false, false, false, false, false, true, true, true};
    decoder.bitIndex_ = 0;

    std::string result = decoder.buildMessage();

    // If the padding logic is missing, this will fail and output "7"
    EXPECT_EQ(result, "007");
}

TEST(QRDecoderTest, BuildsAlphanumericMessage)
{
    QRDecoder decoder;

    // Alphanumeric packs 2 chars into 11 bits as value = first*45 + second.
    // "AB" -> A=10, B=11 -> 10*45 + 11 = 461 -> 11-bit binary 00111001101.
    decoder.currentMode_ = EncodingMode::ALPHANUMERIC;
    decoder.messageLength_ = 2;
    decoder.bitStream_ = {false, false, true, true, true, false, false, true, true, false, true};
    decoder.bitIndex_ = 0;

    EXPECT_EQ(decoder.buildMessage(), "AB");
}

TEST(QRDecoderTest, BuildsByteMessage)
{
    QRDecoder decoder;

    // Byte mode stores each character as a raw 8-bit value.
    // 'H' = 0x48 = 01001000,  'i' = 0x69 = 01101001.
    decoder.currentMode_ = EncodingMode::BYTE;
    decoder.messageLength_ = 2;
    decoder.bitStream_ = {false, true, false, false, true, false, false, false,
                          false, true, true, false, true, false, false, true};
    decoder.bitIndex_ = 0;

    EXPECT_EQ(decoder.buildMessage(), "Hi");
}

TEST(QRDecoderTest, IdentifiesDataModules)
{
    QRDecoder decoder;
    decoder.currentVersion_ = 1; // 21x21 grid, no alignment pattern

    // Function / fixed-pattern modules are NOT data:
    EXPECT_FALSE(decoder.isData(0, 0));   // top-left finder pattern
    EXPECT_FALSE(decoder.isData(6, 10));  // horizontal timing row
    EXPECT_FALSE(decoder.isData(10, 6));  // vertical timing column

    // A module in the open payload area IS data:
    EXPECT_TRUE(decoder.isData(10, 10));
}

//=================================

void runBatchTestForVersion(int version)
{
    QRDecoder decoder;

    // Resolved at build time by CMake, so the tests are not tied to one machine.
    std::string basePath = TEST_DATA_DIR;

    // 1. Open the truth text file
    std::string truthFilePath = basePath + "version" + std::to_string(version) + "_truth.txt";
    std::ifstream truthFile(truthFilePath);
    ASSERT_TRUE(truthFile.is_open()) << "Could not open truth file: " << truthFilePath;

    std::string expectedText;
    int i = 0;

    // 2. Loop through every line in the text file
    while (std::getline(truthFile, expectedText))
    {
        std::string imagePath = basePath + "version" + std::to_string(version) + "/" + std::to_string(i) + ".png";

        // Load the image
        int width = 0;
        int height = 0;
        int channels = 0;
        std::unique_ptr<stbi_uc, void (*)(void *)> buffer(
            stbi_load(imagePath.c_str(), &width, &height, &channels, 0),
            stbi_image_free);

        ASSERT_NE(buffer.get(), nullptr) << "Could not load image: " << imagePath;

        auto ImageFormatFromChannels = std::array{
            ZXing::ImageFormat::None, ZXing::ImageFormat::Lum,
            ZXing::ImageFormat::LumA, ZXing::ImageFormat::RGB,
            ZXing::ImageFormat::RGBA};

        ZXing::ImageView image{buffer.get(), width, height, ImageFormatFromChannels.at(channels)};

        // Dynamically calculate the crop size based on the QR version
        int size = 17 + (4 * version);
        auto cropped = image.cropped(4, 4, size, size);
        auto bitmap = std::make_unique<ZXing::HybridBinarizer>(cropped)->getBlackMatrix();

        // Run the decoder and assert it matches the Python text exactly
        std::string result = decoder.decode(bitmap);
        EXPECT_EQ(result, expectedText) << "❌ Failed at Version " << version << ", Image " << i << ".png";

        i++;
    }
    // Make sure the truth file actually drove at least one comparison, so an
    // empty or missing data set fails loudly instead of silently passing.
    EXPECT_GT(i, 0) << "No images were processed for version " << version;
}

// --- THE VERSION TEST CASES ---

TEST(QRDecoderBatchTest, Decodes100Version1Codes)
{
    runBatchTestForVersion(1);
}

TEST(QRDecoderBatchTest, Decodes100Version2Codes)
{
    runBatchTestForVersion(2);
}

TEST(QRDecoderBatchTest, Decodes100Version3Codes)
{
    runBatchTestForVersion(3);
}

TEST(QRDecoderBatchTest, Decodes100Version4Codes)
{
    runBatchTestForVersion(4);
}