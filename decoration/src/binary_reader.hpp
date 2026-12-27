#pragma once

#include "autochart/errors.hpp"

#include <cstddef>
#include <cstring>
#include <span>
#include <vector>

namespace autochart {

// Reads little-endian numbers one after the other. Throws UserError at the end of the file.
class BinaryReader {
public:
    using Bytes = std::span<const unsigned char>;

    explicit BinaryReader(Bytes file) : file(file) {}

    template <typename Value>
    Value read() {
        Value value;
        std::memcpy(&value, take(sizeof(Value)).data(), sizeof(Value));
        return value;
    }

    template <typename Value>
    std::vector<Value> readMany(std::size_t count) {
        const Bytes bytes = take(count, sizeof(Value));
        std::vector<Value> values(count);
        if (count > 0) {
            std::memcpy(values.data(), bytes.data(), bytes.size());
        }
        return values;
    }

    // Sections start at multiples of 4 bytes.
    void align() {
        take((4 - position % 4) % 4);
    }

    std::size_t place() const {
        return position;
    }

private:
    Bytes take(std::size_t count, std::size_t size = 1) {
        if (count > (file.size() - position) / size) {
            throw UserError("The file is damaged");
        }
        const Bytes bytes = file.subspan(position, count * size);
        position += count * size;
        return bytes;
    }

    Bytes file;
    std::size_t position = 0;
};

}
