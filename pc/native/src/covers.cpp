#include "covers.hpp"

#include "autochart/song_library.hpp"
#include "com_objects.hpp"
#include "embedded_picture.hpp"

#include <wincodec.h>

#include <algorithm>
#include <fstream>
#include <iterator>

namespace autochart::pc {
namespace {

// Every cover in the song list stays in memory, so they are kept small.
constexpr UINT coverSize = 256;
// Enough to find a cover's colours.
constexpr UINT sampleSize = 48;
constexpr UINT channelCount = 3;
// Larger ones would take gigabytes once unpacked.
constexpr UINT maxPictureSide = 8192;

Bytes readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

Bytes coverFileOf(const std::filesystem::path& song) {
    if (const auto sidecar = findSidecarCover(song)) {
        return readFile(*sidecar);
    }
    return embeddedPicture(song);
}

ComPtr<IWICImagingFactory> imagingFactory() {
    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)), "WICImagingFactory");
    return factory;
}

// The middle of the picture, scaled, with blue, green and red bytes for each pixel.
Bytes squarePixels(IWICImagingFactory& factory, Bytes& picture, UINT size) {
    ComPtr<IWICStream> stream;
    check(factory.CreateStream(&stream), "CreateStream");
    check(stream->InitializeFromMemory(picture.data(), static_cast<DWORD>(picture.size())), "InitializeFromMemory");
    ComPtr<IWICBitmapDecoder> decoder;
    check(factory.CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder), "CreateDecoderFromStream");
    ComPtr<IWICBitmapFrameDecode> frame;
    check(decoder->GetFrame(0, &frame), "GetFrame");

    UINT width = 0;
    UINT height = 0;
    check(frame->GetSize(&width, &height), "GetSize");
    if (width == 0 || height == 0 || width > maxPictureSide || height > maxPictureSide) {
        throw WindowsFailure("The picture has no usable size");
    }
    ComPtr<IWICFormatConverter> converter;
    check(factory.CreateFormatConverter(&converter), "CreateFormatConverter");
    check(converter->Initialize(frame.Get(), GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom),
          "Initialize");

    const UINT side = std::min(width, height);
    const WICRect middle{static_cast<INT>((width - side) / 2), static_cast<INT>((height - side) / 2), static_cast<INT>(side),
                         static_cast<INT>(side)};
    ComPtr<IWICBitmapClipper> clipper;
    check(factory.CreateBitmapClipper(&clipper), "CreateBitmapClipper");
    check(clipper->Initialize(converter.Get(), &middle), "Initialize");
    ComPtr<IWICBitmapScaler> scaler;
    check(factory.CreateBitmapScaler(&scaler), "CreateBitmapScaler");
    check(scaler->Initialize(clipper.Get(), size, size, WICBitmapInterpolationModeFant), "Initialize");

    Bytes pixels(static_cast<std::size_t>(size) * size * channelCount);
    check(scaler->CopyPixels(nullptr, size * channelCount, static_cast<UINT>(pixels.size()), pixels.data()), "CopyPixels");
    return pixels;
}

void writeJpeg(IWICImagingFactory& factory, Bytes& pixels, UINT size, const std::filesystem::path& destination) {
    ComPtr<IWICStream> stream;
    check(factory.CreateStream(&stream), "CreateStream");
    check(stream->InitializeFromFilename(destination.c_str(), GENERIC_WRITE), "InitializeFromFilename");
    ComPtr<IWICBitmapEncoder> encoder;
    check(factory.CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder), "CreateEncoder");
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize");
    ComPtr<IWICBitmapFrameEncode> frame;
    check(encoder->CreateNewFrame(&frame, nullptr), "CreateNewFrame");
    check(frame->Initialize(nullptr), "Initialize");
    check(frame->SetSize(size, size), "SetSize");
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    check(frame->SetPixelFormat(&format), "SetPixelFormat");
    if (!IsEqualGUID(format, GUID_WICPixelFormat24bppBGR)) {
        throw WindowsFailure("JPEG files cannot be written");
    }
    check(frame->WritePixels(size, size * channelCount, static_cast<UINT>(pixels.size()), pixels.data()), "WritePixels");
    check(frame->Commit(), "Commit");
    check(encoder->Commit(), "Commit");
}

}

bool writeCover(const std::filesystem::path& song, const std::filesystem::path& destination) {
    const ComThread thread;
    Bytes picture = coverFileOf(song);
    if (picture.empty()) {
        return false;
    }
    try {
        const ComPtr<IWICImagingFactory> factory = imagingFactory();
        Bytes pixels = squarePixels(*factory.Get(), picture, coverSize);
        writeJpeg(*factory.Get(), pixels, coverSize, destination);
    } catch (const WindowsFailure&) {
        std::error_code failure;
        std::filesystem::remove(destination, failure);
        return false;
    }
    return true;
}

std::vector<Color> coverPixels(const std::filesystem::path& cover) {
    const ComThread thread;
    Bytes picture = readFile(cover);
    std::vector<Color> colors;
    try {
        const Bytes pixels = squarePixels(*imagingFactory().Get(), picture, sampleSize);
        for (std::size_t index = 0; index + 2 < pixels.size(); index += channelCount) {
            colors.push_back(Color{.red = pixels[index + 2] / 255.0, .green = pixels[index + 1] / 255.0, .blue = pixels[index] / 255.0});
        }
    } catch (const WindowsFailure&) {
        return {};
    }
    return colors;
}

}
