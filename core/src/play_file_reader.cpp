#include "autochart/play_recording.hpp"

#include "play_format.hpp"

#include <zlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <bit>
#include <climits>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace autochart {
namespace {

using Json = nlohmann::json;
using namespace playFormat;

// As the site takes them.
constexpr std::size_t maxContentBytes = 12'000'000;
constexpr std::size_t maxHeadBytes = 4'000;
constexpr std::size_t maxTextBytes = 100;
constexpr double maxStartSeconds = 100'000;
constexpr std::size_t frameBytes = frameColumns * 2;
constexpr std::uint8_t wallEndKind = 5;

struct Head {
    PlayRecording recording;
    double startSeconds = 0;
    std::size_t frameCount = 0;
    std::size_t eventCount = 0;
};

// Little-endian.
std::uint32_t numberAt(std::string_view bytes, std::size_t at, int size) {
    std::uint32_t number = 0;
    for (int index = 0; index < size; index++) {
        number |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + index])) << (8 * index);
    }
    return number;
}

float floatAt(std::string_view bytes, std::size_t at) {
    return std::bit_cast<float>(numberAt(bytes, at, 4));
}

float metresAt(std::string_view bytes, std::size_t at) {
    return static_cast<float>(static_cast<std::int16_t>(numberAt(bytes, at, 2))) / 1000.0f;
}

float shareAt(std::string_view bytes, std::size_t at) {
    return static_cast<float>(numberAt(bytes, at, 2)) / 10'000.0f;
}

// Empty if it does not fit into the limit or is broken.
std::optional<std::string> inflated(std::span<const std::byte> packed) {
    z_stream stream{};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        return std::nullopt;
    }
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<std::byte*>(packed.data()));
    stream.avail_in = static_cast<uInt>(packed.size());
    std::string content;
    std::string part(65'536, '\0');
    int result = Z_OK;
    while (result == Z_OK && content.size() <= maxContentBytes) {
        stream.next_out = reinterpret_cast<Bytef*>(part.data());
        stream.avail_out = static_cast<uInt>(part.size());
        result = inflate(&stream, Z_NO_FLUSH);
        content.append(part, 0, part.size() - stream.avail_out);
    }
    inflateEnd(&stream);
    if (result != Z_STREAM_END || content.size() > maxContentBytes) {
        return std::nullopt;
    }
    return content;
}

bool readText(const Json& head, const char* name, std::string& text) {
    const auto found = head.find(name);
    if (found == head.end() || !found->is_string() || found->get_ref<const std::string&>().size() > maxTextBytes) {
        return false;
    }
    text = found->get<std::string>();
    return true;
}

bool readCount(const Json& head, const char* name, std::size_t most, std::size_t& count) {
    const auto found = head.find(name);
    if (found == head.end() || !found->is_number_unsigned() || found->get<std::uint64_t>() > most) {
        return false;
    }
    count = found->get<std::size_t>();
    return true;
}

bool readStartSeconds(const Json& head, double& seconds) {
    const auto found = head.find("startSeconds");
    if (found == head.end() || !found->is_number()) {
        return false;
    }
    seconds = found->get<double>();
    return std::abs(seconds) <= maxStartSeconds;
}

std::optional<Head> readHead(std::string_view text) {
    const Json json = Json::parse(text.begin(), text.end(), nullptr, false);
    if (!json.is_object()) {
        return std::nullopt;
    }
    Head head;
    PlayRecording& recording = head.recording;
    std::size_t score = 0;
    const bool isComplete =
        readText(json, "levelHash", recording.levelHash) && readText(json, "characteristic", recording.characteristic) &&
        readText(json, "difficulty", recording.difficulty) && readText(json, "modVersion", recording.modVersion) &&
        readText(json, "gameVersion", recording.gameVersion) && readCount(json, "score", INT_MAX, score) &&
        readCount(json, "frameCount", maxContentBytes / frameBytes, head.frameCount) &&
        readCount(json, "eventCount", maxContentBytes / eventBytes, head.eventCount) && readStartSeconds(json, head.startSeconds);
    if (!isComplete || head.frameCount == 0) {
        return std::nullopt;
    }
    recording.score = static_cast<int>(score);
    const auto leftHanded = json.find("isLeftHanded");
    recording.isLeftHanded = leftHanded != json.end() && *leftHanded == true;
    return head;
}

// The columns of all frames, turned back from differences into values.
std::vector<std::uint16_t> readColumns(std::string_view content, std::size_t frameCount) {
    std::vector<std::uint16_t> values(frameColumns * frameCount);
    for (std::size_t column = 0; column < frameColumns; column++) {
        const std::size_t start = column * frameCount * 2;
        std::uint16_t value = 0;
        for (std::size_t index = 0; index < frameCount; index++) {
            const std::uint32_t coded = numberAt(content, start + index, 1) | (numberAt(content, start + frameCount + index, 1) << 8);
            value = static_cast<std::uint16_t>(value + ((coded >> 1) ^ (0U - (coded & 1U))));
            values[column * frameCount + index] = value;
        }
    }
    return values;
}

using Cells = std::array<std::uint16_t, poseColumns>;

// The largest part was left out, since all four together have length 1.
std::optional<std::array<float, 4>> rotationOf(const Cells& cells) {
    const std::uint16_t largest = cells[3];
    if (largest > 3) {
        return std::nullopt;
    }
    std::array<float, 4> rotation{};
    double rest = 1;
    std::size_t cell = 4;
    for (std::size_t index = 0; index < 4; index++) {
        if (index == largest) {
            continue;
        }
        const std::uint16_t step = cells[cell++];
        if (step > rotationSteps) {
            return std::nullopt;
        }
        const double part = (static_cast<double>(step) / rotationSteps * 2 - 1) / std::numbers::sqrt2;
        rest -= part * part;
        rotation[index] = static_cast<float>(part);
    }
    rotation[largest] = static_cast<float>(std::sqrt(std::max(0.0, rest)));
    return rotation;
}

std::optional<PlayPose> poseOf(const Cells& cells) {
    const std::optional<std::array<float, 4>> rotation = rotationOf(cells);
    if (!rotation) {
        return std::nullopt;
    }
    PlayPose pose{.position = {}, .rotation = *rotation};
    for (std::size_t axis = 0; axis < 3; axis++) {
        pose.position[axis] = static_cast<float>(static_cast<std::int16_t>(cells[axis])) / 1000.0f;
    }
    return pose;
}

std::optional<PlayPose> poseAt(const std::vector<std::uint16_t>& values, std::size_t frameCount, std::size_t firstColumn,
                               std::size_t index) {
    Cells cells{};
    for (std::size_t cell = 0; cell < poseColumns; cell++) {
        cells[cell] = values[(firstColumn + cell) * frameCount + index];
    }
    return poseOf(cells);
}

bool readFrames(std::string_view content, const Head& head, std::vector<PlayFrame>& frames) {
    const std::vector<std::uint16_t> values = readColumns(content, head.frameCount);
    double seconds = head.startSeconds;
    frames.reserve(head.frameCount);
    for (std::size_t index = 0; index < head.frameCount; index++) {
        seconds += values[index] / ticksPerSecond;
        const auto headPose = poseAt(values, head.frameCount, 1, index);
        const auto left = poseAt(values, head.frameCount, 1 + poseColumns, index);
        const auto right = poseAt(values, head.frameCount, 1 + 2 * poseColumns, index);
        if (!headPose || !left || !right) {
            return false;
        }
        frames.push_back({.seconds = seconds, .head = *headPose, .leftSaber = *left, .rightSaber = *right});
    }
    return true;
}

PlayEvent eventAt(std::string_view content, std::size_t at) {
    const auto coloring = static_cast<int>(numberAt(content, at + 1, 1));
    return {
        .kind = static_cast<PlayEventKind>(numberAt(content, at, 1)),
        .isLink = coloring >= linkMark,
        .color = coloring % linkMark,
        .column = static_cast<std::int8_t>(numberAt(content, at + 2, 1)),
        .row = static_cast<std::int8_t>(numberAt(content, at + 3, 1)),
        .noteSeconds = floatAt(content, at + 4),
        .seconds = floatAt(content, at + 8),
        .saberSpeed = floatAt(content, at + 12),
        .cutPoint = {metresAt(content, at + 16), metresAt(content, at + 18), metresAt(content, at + 20)},
        .cutDistance = shareAt(content, at + 22),
        .beforeRating = std::min(1.0f, shareAt(content, at + 24)),
        .afterRating = std::min(1.0f, shareAt(content, at + 26)),
    };
}

bool isSound(const PlayEvent& event) {
    return std::isfinite(event.noteSeconds) && std::isfinite(event.seconds) && std::isfinite(event.saberSpeed);
}

bool readEvents(std::string_view content, std::size_t count, std::vector<PlayEvent>& events) {
    events.reserve(count);
    for (std::size_t index = 0; index < count; index++) {
        const std::size_t at = index * eventBytes;
        const std::uint32_t kind = numberAt(content, at, 1);
        if (kind > wallEndKind) {
            return false;
        }
        if (kind == wallEndKind) {
            continue;
        }
        const PlayEvent event = eventAt(content, at);
        if (!isSound(event)) {
            return false;
        }
        events.push_back(event);
    }
    return true;
}

std::optional<PlayRecording> readContent(std::string_view content) {
    if (content.size() < 4) {
        return std::nullopt;
    }
    const std::size_t headBytes = numberAt(content, 0, 4);
    if (headBytes > maxHeadBytes || headBytes > content.size() - 4) {
        return std::nullopt;
    }
    std::optional<Head> head = readHead(content.substr(4, headBytes));
    if (!head) {
        return std::nullopt;
    }
    const std::string_view body = content.substr(4 + headBytes);
    const std::size_t framesBytes = head->frameCount * frameBytes;
    if (body.size() != framesBytes + head->eventCount * eventBytes) {
        return std::nullopt;
    }
    PlayRecording& recording = head->recording;
    if (!readFrames(body, *head, recording.frames) || !readEvents(body.substr(framesBytes), head->eventCount, recording.events)) {
        return std::nullopt;
    }
    return std::move(recording);
}

}

std::optional<PlayRecording> readPlayFile(std::span<const std::byte> file) {
    if (file.size() < fileStart.size() || file.size() > maxPlayFileBytes) {
        return std::nullopt;
    }
    const std::string_view start(reinterpret_cast<const char*>(file.data()), fileStart.size());
    if (start != fileStart) {
        return std::nullopt;
    }
    const std::optional<std::string> content = inflated(file.subspan(fileStart.size()));
    if (!content) {
        return std::nullopt;
    }
    return readContent(*content);
}

}
