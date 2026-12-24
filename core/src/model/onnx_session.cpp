#include "model/onnx_session.hpp"

#include "autochart/errors.hpp"

#include <cstdlib>

namespace autochart {
namespace {

Ort::Env& environment() {
    static Ort::Env env = [] {
        setenv("ORT_DISABLE_TELEMETRY", "1", 1);
        Ort::Env created(ORT_LOGGING_LEVEL_WARNING, "autochart");
        created.DisableTelemetryEvents();
        return created;
    }();
    return env;
}

}

Ort::Session createSession(const std::filesystem::path& graphPath, int threadCount) {
    if (!std::filesystem::exists(graphPath)) {
        throw UserError("A model file is missing. Reinstall the mod. (No " + graphPath.string() + ")");
    }
    Ort::SessionOptions options;
    options.SetIntraOpNumThreads(threadCount);
    options.SetInterOpNumThreads(1);
    // Idle threads must not spin while the game is rendering the menu.
    options.AddConfigEntry("session.intra_op.allow_spinning", "0");
    options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
    return Ort::Session(environment(), graphPath.c_str(), options);
}

const Ort::MemoryInfo& cpuMemory() {
    static Ort::MemoryInfo info = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    return info;
}

std::span<const float> valuesOf(const Ort::Value& value) {
    return {value.GetTensorData<float>(), value.GetTensorTypeAndShapeInfo().GetElementCount()};
}

std::vector<float> copyOf(const Ort::Value& value) {
    const std::span<const float> values = valuesOf(value);
    return {values.begin(), values.end()};
}

}
