#include <BitMatrix.h>
#include <HybridBinarizer.h>
#include <ZXingCpp.h>
#include <qrcode/QRBitMatrixParser.h>
#include <iostream>
#include <print>
#include <string>

#include "QRDecoder.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

using namespace ZXing;

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        std::cerr << "Usage: qrcode <image>\n";
        return 1;
    }
    std::string filePath = argv[1];
    int width;
    int height;
    int channels;

    std::unique_ptr<stbi_uc, void (*)(void *)> buffer(
        stbi_load(filePath.c_str(), &width, &height, &channels, 0),
        stbi_image_free);
    auto ImageFormatFromChannels =
        std::array{ImageFormat::None, ImageFormat::Lum, ImageFormat::LumA,
                   ImageFormat::RGB, ImageFormat::RGBA};
    ImageView image{buffer.get(), width, height,
                    ImageFormatFromChannels.at(channels)};

    // The quiet zone is 4 modules wide; crop it off to get the bare module grid.
    
    // width = height = 17 + 4 * version 
    // but there is quiet zone 4 pixels wide on each side
    // width = height = 17 + 4 * version + 8
    int version =  (width - 25) / 4;
    auto size = 17 + (4 * version);
    auto cropped = image.cropped(4, 4, size, size);

    // bitmap is a matrix of bool (true: black, false: white).
    auto bitmap = std::make_unique<HybridBinarizer>(cropped)->getBlackMatrix();

    QRDecoder decoder;
    std::string message = decoder.decode(bitmap);

    // You can compare your results using the solution below.
    ReaderOptions options;
    options.tryHarder(false)
        .tryRotate(false)
        .tryInvert(false)
        .tryDownscale(false)
        .maxNumberOfSymbols(1)
        .isPure(true)
        .returnErrors(true);
    auto barcodes = ReadBarcodes(image, options);
    std::println("Ground Truth: {}", barcodes[0].text());
    std::println("Decoded Message: {}", message);
    message == barcodes[0].text() ? std::println("Success! ✅") : std::println("Failure! ❌");

    return 0;
}
