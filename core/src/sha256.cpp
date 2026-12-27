#include "autochart/sha256.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace autochart {
namespace {

constexpr std::size_t blockBytes = 64;
constexpr std::size_t lengthBytes = 8;

constexpr std::array<std::uint32_t, 64> roundConstants{
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

using State = std::array<std::uint32_t, 8>;
using Block = std::span<const std::byte, blockBytes>;

std::array<std::uint32_t, 64> messageSchedule(Block block) {
    std::array<std::uint32_t, 64> words{};
    for (std::size_t index = 0; index < blockBytes; index++) {
        words[index / 4] = (words[index / 4] << 8) | std::to_integer<std::uint32_t>(block[index]);
    }
    for (std::size_t index = 16; index < words.size(); index++) {
        const std::uint32_t early = words[index - 15];
        const std::uint32_t late = words[index - 2];
        const std::uint32_t earlyMix = std::rotr(early, 7) ^ std::rotr(early, 18) ^ (early >> 3);
        const std::uint32_t lateMix = std::rotr(late, 17) ^ std::rotr(late, 19) ^ (late >> 10);
        words[index] = words[index - 16] + earlyMix + words[index - 7] + lateMix;
    }
    return words;
}

void addBlock(State& state, Block block) {
    const std::array<std::uint32_t, 64> words = messageSchedule(block);
    auto [a, b, c, d, e, f, g, h] = state;
    for (std::size_t round = 0; round < words.size(); round++) {
        const std::uint32_t eMix = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
        const std::uint32_t first = h + eMix + ((e & f) ^ (~e & g)) + roundConstants[round] + words[round];
        const std::uint32_t aMix = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
        const std::uint32_t second = aMix + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + first;
        d = c;
        c = b;
        b = a;
        a = first + second;
    }
    const State mixed{a, b, c, d, e, f, g, h};
    std::transform(state.begin(), state.end(), mixed.begin(), state.begin(), std::plus<>());
}

// What is left after the whole blocks, a one bit, zeros, and the length in bits.
std::vector<std::byte> paddedEnd(std::span<const std::byte> content) {
    const std::span<const std::byte> rest = content.last(content.size() % blockBytes);
    std::vector<std::byte> end(rest.begin(), rest.end());
    end.push_back(std::byte{0x80});
    while (end.size() % blockBytes != blockBytes - lengthBytes) {
        end.push_back(std::byte{0});
    }
    const std::uint64_t bitCount = static_cast<std::uint64_t>(content.size()) * 8;
    for (int shift = 56; shift >= 0; shift -= 8) {
        end.push_back(static_cast<std::byte>(bitCount >> shift));
    }
    return end;
}

void addBlocks(State& state, std::span<const std::byte> blocks) {
    for (std::size_t start = 0; start + blockBytes <= blocks.size(); start += blockBytes) {
        addBlock(state, blocks.subspan(start).first<blockBytes>());
    }
}

}

std::string sha256(std::span<const std::byte> content) {
    State state{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    addBlocks(state, content);
    addBlocks(state, paddedEnd(content));

    std::string digits;
    for (std::uint32_t word : state) {
        std::array<char, 9> text{};
        std::snprintf(text.data(), text.size(), "%08x", static_cast<unsigned>(word));
        digits += text.data();
    }
    return digits;
}

}
