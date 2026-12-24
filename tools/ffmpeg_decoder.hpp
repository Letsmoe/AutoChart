#pragma once

#include "autochart/audio.hpp"
#include "autochart/errors.hpp"

#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace autochart {

inline std::string shellQuoted(const std::string& text) {
    std::string result = "'";
    for (char character : text) {
        if (character == '\'') {
            result += "'\\''";
            continue;
        }
        result += character;
    }
    return result + "'";
}

// Empty if the command fails.
inline std::string outputOf(const std::string& command) {
    FILE* pipe = popen(command.c_str(), "r"); // NOLINT(bugprone-command-processor)
    if (!pipe) {
        throw UserError("ffmpeg could not be started.");
    }
    std::string result;
    std::array<char, 1 << 16> buffer{};
    std::size_t count = std::fread(buffer.data(), 1, buffer.size(), pipe);
    while (count > 0) {
        result.append(buffer.data(), count);
        count = std::fread(buffer.data(), 1, buffer.size(), pipe);
    }
    if (pclose(pipe) != 0) {
        return "";
    }
    return result;
}

// PC stand-in for the headset's media decoder.
class FfmpegDecoder : public AudioDecoder {
public:
    StereoAudio decode(const std::filesystem::path& songPath, const CancellationToken& cancellation) override {
        const std::string input = shellQuoted(songPath.string());
        const int sampleRate =
            std::stoi(output("ffprobe -v error -select_streams a:0 -show_entries stream=sample_rate -of csv=p=0 " + input));
        const int channelCount =
            std::stoi(output("ffprobe -v error -select_streams a:0 -show_entries stream=channels -of csv=p=0 " + input));

        StereoAudio audio;
        audio.sampleRate = sampleRate;
        audio.channelCount = std::min(channelCount, 2);
        const std::string raw = output("ffmpeg -nostdin -v error -i " + input + " -map 0:a:0 -f f32le -");
        cancellation.throwIfCancelled();
        appendInterleaved(audio, {reinterpret_cast<const float*>(raw.data()), raw.size() / sizeof(float)}, channelCount);
        return audio;
    }

private:
    static std::string output(const std::string& command) {
        const std::string result = outputOf(command);
        if (result.empty()) {
            throw UserError("This file could not be read as audio.");
        }
        return result;
    }
};

}
