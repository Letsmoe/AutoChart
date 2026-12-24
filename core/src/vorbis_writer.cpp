#include "autochart/vorbis_writer.hpp"

#include "autochart/errors.hpp"
#include "autochart/resampler.hpp"

#include <vorbis/vorbisenc.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <string_view>

namespace autochart {
namespace {

// About 160 kbit/s for stereo.
constexpr float vorbisQuality = 0.5f;
constexpr std::size_t samplesPerBlock = 4096;
constexpr int fallbackSampleRate = 44100;

class VorbisStream {
public:
    VorbisStream(int channelCount, int sampleRate, std::ofstream& output) : output(output) {
        vorbis_info_init(&info);
        if (vorbis_encode_init_vbr(&info, channelCount, sampleRate, vorbisQuality) != 0) {
            vorbis_info_clear(&info);
            throw UserError("The song's audio format cannot be converted to Vorbis.");
        }
        vorbis_comment_init(&comment);
        vorbis_analysis_init(&state, &info);
        vorbis_block_init(&state, &block);
        ogg_stream_init(&stream, 1);
        writeHeaders();
    }

    VorbisStream(const VorbisStream&) = delete;

    ~VorbisStream() {
        ogg_stream_clear(&stream);
        vorbis_block_clear(&block);
        vorbis_dsp_clear(&state);
        vorbis_comment_clear(&comment);
        vorbis_info_clear(&info);
    }

    void write(const StereoAudio& audio, std::size_t start, std::size_t count) {
        float** buffer = vorbis_analysis_buffer(&state, static_cast<int>(count));
        std::copy_n(audio.left.begin() + start, count, buffer[0]);
        if (info.channels > 1) {
            std::copy_n(audio.right.begin() + start, count, buffer[1]);
        }
        vorbis_analysis_wrote(&state, static_cast<int>(count));
        drain();
    }

    void finish() {
        vorbis_analysis_wrote(&state, 0);
        drain();
    }

private:
    void writeHeaders() {
        ogg_packet identification;
        ogg_packet comments;
        ogg_packet codebooks;
        vorbis_analysis_headerout(&state, &comment, &identification, &comments, &codebooks);
        ogg_stream_packetin(&stream, &identification);
        ogg_stream_packetin(&stream, &comments);
        ogg_stream_packetin(&stream, &codebooks);
        ogg_page page;
        while (ogg_stream_flush(&stream, &page) != 0) {
            writePage(page);
        }
    }

    void drain() {
        while (vorbis_analysis_blockout(&state, &block) == 1) {
            vorbis_analysis(&block, nullptr);
            vorbis_bitrate_addblock(&block);
            drainPackets();
        }
    }

    void drainPackets() {
        ogg_packet packet;
        while (vorbis_bitrate_flushpacket(&state, &packet) != 0) {
            ogg_stream_packetin(&stream, &packet);
            drainPages();
        }
    }

    void drainPages() {
        ogg_page page;
        while (ogg_stream_pageout(&stream, &page) != 0) {
            writePage(page);
        }
    }

    void writePage(const ogg_page& page) {
        output.write(reinterpret_cast<const char*>(page.header), page.header_len);
        output.write(reinterpret_cast<const char*>(page.body), page.body_len);
    }

    std::ofstream& output;
    vorbis_info info{};
    vorbis_comment comment{};
    vorbis_dsp_state state{};
    vorbis_block block{};
    ogg_stream_state stream{};
};

StereoAudio resampled(const StereoAudio& audio, int sampleRate, const CancellationToken& cancellation) {
    const Resampler resampler(audio.sampleRate, sampleRate);
    return StereoAudio{
        .sampleRate = sampleRate,
        .channelCount = audio.channelCount,
        .left = resampler.resample(audio.left, cancellation),
        .right = resampler.resample(audio.right, cancellation),
    };
}

void encode(const StereoAudio& audio, const std::filesystem::path& path, const CancellationToken& cancellation) {
    std::ofstream output(path, std::ios::binary);
    int channelCount = 2;
    if (audio.channelCount == 1) {
        channelCount = 1;
    }
    VorbisStream stream(channelCount, audio.sampleRate, output);
    for (std::size_t start = 0; start < audio.left.size(); start += samplesPerBlock) {
        cancellation.throwIfCancelled();
        stream.write(audio, start, std::min(samplesPerBlock, audio.left.size() - start));
    }
    stream.finish();
    output.close();
    if (!output) {
        throw UserError("Could not write the song file. The headset's storage may be full.");
    }
}

}

bool isOggVorbisFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::array<char, 64> header{};
    file.read(header.data(), header.size());
    const std::string_view content(header.data(), file.gcount());
    return content.starts_with("OggS") && content.find("\x01vorbis") != std::string_view::npos;
}

void writeVorbisFile(const StereoAudio& audio, const std::filesystem::path& path, const CancellationToken& cancellation) {
    // libvorbis only has settings for rates from 8 to 192 kHz.
    if (audio.sampleRate < 8000 || audio.sampleRate > 192000) {
        encode(resampled(audio, fallbackSampleRate, cancellation), path, cancellation);
        return;
    }
    encode(audio, path, cancellation);
}

}
