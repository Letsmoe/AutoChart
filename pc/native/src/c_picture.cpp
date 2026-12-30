#include "autochart_picture.h"

#include "c_helpers.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace {

constexpr float letterShare = 0.6f;
// How far below the middle, in letter sizes, the baseline puts the middle of a capital letter there.
constexpr float baselineShare = 0.36f;
constexpr int largestSize = 1024;

struct ObjectDeleter {
    void operator()(void* object) const {
        DeleteObject(object);
    }
};

struct ContextDeleter {
    void operator()(HDC context) const {
        DeleteDC(context);
    }
};

using Object = std::unique_ptr<void, ObjectDeleter>;
using Context = std::unique_ptr<std::remove_pointer_t<HDC>, ContextDeleter>;

// Keeps an object chosen for as long as it lives, as it must not be deleted before.
class Selection {
public:
    Selection(HDC context, HGDIOBJ object) : context(context), before(SelectObject(context, object)) {}
    ~Selection() {
        SelectObject(context, before);
    }
    Selection(const Selection&) = delete;
    Selection& operator=(const Selection&) = delete;

private:
    HDC context;
    HGDIOBJ before;
};

std::wstring textOf(char32_t letter) {
    if (letter < 0x10000) {
        return {static_cast<wchar_t>(letter)};
    }
    const char32_t rest = letter - 0x10000;
    return {static_cast<wchar_t>(0xD800 + (rest >> 10)), static_cast<wchar_t>(0xDC00 + (rest & 0x3FF))};
}

void required(const void* handle) {
    if (handle == nullptr) {
        throw std::runtime_error("The letter could not be drawn.");
    }
}

// How much of each pixel the letter covers, 0 to 255, the bottom row first.
std::vector<uint8_t> letterCoverage(char32_t letter, int size) {
    const Context context(CreateCompatibleDC(nullptr));
    required(context.get());
    BITMAPINFO format{};
    format.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = size, .biHeight = size, .biPlanes = 1, .biBitCount = 32};
    void* drawn = nullptr;
    const Object bitmap(CreateDIBSection(context.get(), &format, DIB_RGB_COLORS, &drawn, nullptr, 0));
    required(bitmap.get());
    const auto letterSize = static_cast<int>(std::lround(static_cast<float>(size) * letterShare));
    const Object font(CreateFontW(-letterSize, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI"));
    required(font.get());
    {
        const Selection chosenBitmap(context.get(), bitmap.get());
        const Selection chosenFont(context.get(), font.get());
        SetBkMode(context.get(), TRANSPARENT);
        SetTextColor(context.get(), RGB(255, 255, 255));
        SetTextAlign(context.get(), TA_CENTER | TA_BASELINE);
        const std::wstring text = textOf(letter);
        const int baseline = size / 2 + static_cast<int>(std::lround(static_cast<float>(letterSize) * baselineShare));
        TextOutW(context.get(), size / 2, baseline, text.c_str(), static_cast<int>(text.size()));
        GdiFlush();
    }
    std::vector<uint8_t> coverage(static_cast<std::size_t>(size) * size);
    const auto* pixels = static_cast<const uint32_t*>(drawn);
    std::transform(pixels, pixels + coverage.size(), coverage.begin(), [](uint32_t pixel) { return static_cast<uint8_t>(pixel >> 8); });
    return coverage;
}

// With a soft edge.
uint8_t circleAlpha(int x, int y, int size) {
    const float radius = static_cast<float>(size) / 2;
    const float distance = std::hypot(static_cast<float>(x) + 0.5f - radius, static_cast<float>(y) + 0.5f - radius);
    return static_cast<uint8_t>(std::lround(std::clamp(radius - distance, 0.0f, 1.0f) * 255));
}

uint8_t towardsWhite(uint32_t part, uint8_t coverage) {
    return static_cast<uint8_t>((part * (255u - coverage) + 255u * coverage) / 255u);
}

int32_t drawPicture(char32_t letter, uint32_t color, int size, uint8_t* pixels) {
    const std::vector<uint8_t> coverage = letterCoverage(letter, size);
    for (std::size_t index = 0; index < coverage.size(); index++) {
        const int column = static_cast<int>(index) % size;
        const int row = static_cast<int>(index) / size;
        uint8_t* pixel = pixels + index * 4;
        pixel[0] = towardsWhite((color >> 16) & 255, coverage[index]);
        pixel[1] = towardsWhite((color >> 8) & 255, coverage[index]);
        pixel[2] = towardsWhite(color & 255, coverage[index]);
        pixel[3] = circleAlpha(column, row, size);
    }
    return 1;
}

}

int32_t autochart_player_picture(uint32_t letter, uint32_t color, int32_t size, uint8_t* pixels) {
    if (pixels == nullptr || size <= 0 || size > largestSize) {
        return 0;
    }
    return autochart::pc::guarded<int32_t>(nullptr, 0, [&] { return drawPicture(letter, color, size, pixels); });
}
