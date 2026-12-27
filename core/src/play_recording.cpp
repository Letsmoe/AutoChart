#include "autochart/play_recording.hpp"

#include <zlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>

namespace autochart {
namespace {

using Json = nlohmann::json;

constexpr double mostFramesPerSecond = 60;
constexpr double clockSlack = 0.001;

constexpr std::string_view fileStart{"ACRP\x01\x00\x00\x00", 8};
constexpr std::size_t poseColumns = 7;
constexpr std::size_t frameColumns = 1 + 3 * poseColumns;
constexpr std::size_t eventBytes = 28;
constexpr double ticksPerSecond = 10'000;
constexpr int rotationSteps = 2047;
constexpr int linkMark = 2;

template <typename Number>
Number limited(double value) {
    using Limits = std::numeric_limits<Number>;
    return static_cast<Number>(std::clamp(std::round(value), static_cast<double>(Limits::min()), static_cast<double>(Limits::max())));
}

// Little-endian.
void append(std::string& bytes, std::uint32_t number, int size) {
    for (int index = 0; index < size; index++) {
        bytes.push_back(static_cast<char>((number >> (8 * index)) & 0xff));
    }
}

void appendShort(std::string& bytes, double value) {
    append(bytes, static_cast<std::uint16_t>(limited<std::int16_t>(value)), 2);
}

void appendShare(std::string& bytes, double value) {
    append(bytes, limited<std::uint16_t>(value * 10'000), 2);
}

void appendFloat(std::string& bytes, float value) {
    append(bytes, std::bit_cast<std::uint32_t>(value), 4);
}

std::int64_t ticksOf(const PlayFrame& frame) {
    return std::llround(frame.seconds * ticksPerSecond);
}

using Row = std::array<std::uint16_t, frameColumns>;

// The largest part is left out, since all four together have length 1.
void writeRotation(const std::array<float, 4>& rotation, std::span<std::uint16_t> cells) {
    const auto largest =
        std::ranges::max_element(rotation, [](float first, float second) { return std::abs(first) < std::abs(second); }) - rotation.begin();
    double length = 0;
    for (float part : rotation) {
        length += part * part;
    }
    const double scale = std::copysign(1 / std::sqrt(length), rotation[largest]);
    cells[0] = static_cast<std::uint16_t>(largest);
    std::size_t cell = 1;
    for (std::ptrdiff_t index = 0; index < 4; index++) {
        if (index != largest) {
            cells[cell++] = limited<std::uint16_t>((rotation[index] * scale * std::numbers::sqrt2 + 1) / 2 * rotationSteps);
        }
    }
}

void writePose(const PlayPose& pose, std::span<std::uint16_t> cells) {
    for (std::size_t axis = 0; axis < 3; axis++) {
        cells[axis] = static_cast<std::uint16_t>(limited<std::int16_t>(pose.position[axis] * 1000.0));
    }
    writeRotation(pose.rotation, cells.subspan(3));
}

Row rowOf(const PlayFrame& frame, std::int64_t ticksBefore) {
    Row row{};
    row[0] = static_cast<std::uint16_t>(ticksOf(frame) - ticksBefore);
    const std::span<std::uint16_t> cells(row);
    writePose(frame.head, cells.subspan(1, poseColumns));
    writePose(frame.leftSaber, cells.subspan(1 + poseColumns, poseColumns));
    writePose(frame.rightSaber, cells.subspan(1 + 2 * poseColumns, poseColumns));
    return row;
}

std::vector<Row> rowsOf(const std::vector<PlayFrame>& frames) {
    std::vector<Row> rows;
    rows.reserve(frames.size());
    std::int64_t ticksBefore = 0;
    if (!frames.empty()) {
        ticksBefore = ticksOf(frames.front());
    }
    for (const PlayFrame& frame : frames) {
        rows.push_back(rowOf(frame, ticksBefore));
        ticksBefore = ticksOf(frame);
    }
    return rows;
}

// Differences from row to row; even numbers go up, odd ones down. All low bytes come before all high ones.
void appendColumn(std::string& bytes, const std::vector<Row>& rows, std::size_t column) {
    std::string highBytes;
    highBytes.reserve(rows.size());
    std::uint16_t before = 0;
    for (const Row& row : rows) {
        const auto difference = static_cast<std::int16_t>(row[column] - before);
        const auto coded = static_cast<std::uint16_t>((difference << 1) ^ (difference >> 15));
        bytes.push_back(static_cast<char>(coded & 0xff));
        highBytes.push_back(static_cast<char>(coded >> 8));
        before = row[column];
    }
    bytes += highBytes;
}

void appendEvent(std::string& bytes, const PlayEvent& event) {
    append(bytes, static_cast<std::uint8_t>(event.kind), 1);
    append(bytes, std::max(0, event.color) + linkMark * static_cast<int>(event.isLink), 1);
    append(bytes, static_cast<std::uint8_t>(event.column), 1);
    append(bytes, static_cast<std::uint8_t>(event.row), 1);
    appendFloat(bytes, event.noteSeconds);
    appendFloat(bytes, event.seconds);
    appendFloat(bytes, event.saberSpeed);
    for (float value : event.cutPoint) {
        appendShort(bytes, value * 1000.0);
    }
    appendShare(bytes, event.cutDistance);
    appendShare(bytes, event.beforeRating);
    appendShare(bytes, event.afterRating);
}

Json headOf(const PlayRecording& recording) {
    double startSeconds = 0;
    if (!recording.frames.empty()) {
        startSeconds = static_cast<double>(ticksOf(recording.frames.front())) / ticksPerSecond;
    }
    return {
        {"levelHash", recording.levelHash},       {"characteristic", recording.characteristic},
        {"difficulty", recording.difficulty},     {"score", recording.score},
        {"isLeftHanded", recording.isLeftHanded}, {"modVersion", recording.modVersion},
        {"gameVersion", recording.gameVersion},   {"startSeconds", startSeconds},
        {"frameCount", recording.frames.size()},  {"eventCount", recording.events.size()},
    };
}

std::optional<std::string> deflated(const std::string& content) {
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return std::nullopt;
    }
    std::string packed(deflateBound(&stream, static_cast<uLong>(content.size())), '\0');
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(content.data()));
    stream.avail_in = static_cast<uInt>(content.size());
    stream.next_out = reinterpret_cast<Bytef*>(packed.data());
    stream.avail_out = static_cast<uInt>(packed.size());
    const int result = deflate(&stream, Z_FINISH);
    packed.resize(stream.total_out);
    deflateEnd(&stream);
    if (result != Z_STREAM_END) {
        return std::nullopt;
    }
    return packed;
}

// Whether the file was written to its end.
bool isComplete(const Json& head, std::size_t bodyBytes) {
    if (!head.is_object()) {
        return false;
    }
    const auto frameCount = head.value("frameCount", std::size_t{0});
    const auto eventCount = head.value("eventCount", std::size_t{0});
    return frameCount > 0 && bodyBytes == frameCount * frameColumns * 2 + eventCount * eventBytes;
}

}

bool isFrameDue(const std::vector<PlayFrame>& frames, double seconds) {
    return frames.empty() || seconds - frames.back().seconds >= 1 / mostFramesPerSecond - clockSlack;
}

std::string waitingPlay(const PlayRecording& recording) {
    std::string content = headOf(recording).dump(-1, ' ', false, Json::error_handler_t::replace) + '\n';
    const std::vector<Row> rows = rowsOf(recording.frames);
    content.reserve(content.size() + rows.size() * frameColumns * 2 + recording.events.size() * eventBytes);
    for (std::size_t column = 0; column < frameColumns; column++) {
        appendColumn(content, rows, column);
    }
    for (const PlayEvent& event : recording.events) {
        appendEvent(content, event);
    }
    return content;
}

std::optional<std::string> playFile(const std::string& waiting, const std::string& ticket) {
    const std::size_t headEnd = waiting.find('\n');
    if (headEnd == std::string::npos) {
        return std::nullopt;
    }
    Json head = Json::parse(waiting.begin(), waiting.begin() + static_cast<std::ptrdiff_t>(headEnd), nullptr, false);
    if (!isComplete(head, waiting.size() - headEnd - 1)) {
        return std::nullopt;
    }
    head["ticket"] = ticket;
    const std::string headText = head.dump();
    std::string content;
    append(content, static_cast<std::uint32_t>(headText.size()), 4);
    content += headText;
    content.append(waiting, headEnd + 1);
    std::optional<std::string> packed = deflated(content);
    if (packed) {
        packed->insert(0, fileStart);
    }
    return packed;
}

}
