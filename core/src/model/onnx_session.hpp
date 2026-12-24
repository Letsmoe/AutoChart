#pragma once

#include <onnxruntime_cxx_api.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace autochart {

Ort::Session createSession(const std::filesystem::path& graphPath, int threadCount);

const Ort::MemoryInfo& cpuMemory();

// The data must outlive the tensor.
template <typename Element>
Ort::Value borrowedTensor(std::span<Element> data, std::span<const int64_t> shape) {
    return Ort::Value::CreateTensor<Element>(cpuMemory(), data.data(), data.size(), shape.data(), shape.size());
}

std::span<const float> valuesOf(const Ort::Value& value);
std::vector<float> copyOf(const Ort::Value& value);

template <std::size_t InputCount, std::size_t OutputCount>
std::vector<Ort::Value> run(Ort::Session& session, const std::array<const char*, InputCount>& inputNames,
                            const std::array<Ort::Value, InputCount>& inputs, const std::array<const char*, OutputCount>& outputNames) {
    return session.Run(Ort::RunOptions{nullptr}, inputNames.data(), inputs.data(), InputCount, outputNames.data(), OutputCount);
}

}
