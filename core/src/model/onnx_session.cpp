#include "model/onnx_session.hpp"

#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"
#include "autochart/thread_priority.hpp"

#include <cstdlib>
#include <thread>

namespace autochart {
namespace {

void switchTelemetryOff() {
#ifdef _WIN32
    _putenv_s("ORT_DISABLE_TELEMETRY", "1");
#else
    setenv("ORT_DISABLE_TELEMETRY", "1", 1);
#endif
}

Ort::Env& environment() {
    static Ort::Env env = [] {
        switchTelemetryOff();
        Ort::Env created(ORT_LOGGING_LEVEL_WARNING, "autochart");
        created.DisableTelemetryEvents();
        return created;
    }();
    return env;
}

#ifdef _WIN32

OrtCustomThreadHandle startThread(void*, OrtThreadWorkerFn work, void* workerParameter) {
    const ThreadPriority priority;
    auto* thread = new std::thread([priority, work, workerParameter] {
        priority.adopt();
        work(workerParameter);
    });
    return reinterpret_cast<OrtCustomThreadHandle>(thread);
}

void joinThread(OrtCustomThreadHandle handle) {
    auto* thread = const_cast<std::thread*>(reinterpret_cast<const std::thread*>(handle));
    thread->join();
    delete thread;
}

#endif

}

Ort::Session createSession(const std::filesystem::path& graphPath, int threadCount) {
    if (!std::filesystem::exists(graphPath)) {
        throw UserError("A model file is missing. Reinstall the mod. (No " + utf8Text(graphPath) + ")");
    }
    Ort::SessionOptions options;
    options.SetIntraOpNumThreads(threadCount);
    options.SetInterOpNumThreads(1);
    // Idle threads must not spin while the game is rendering the menu.
    options.AddConfigEntry("session.intra_op.allow_spinning", "0");
    options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
#ifdef _WIN32
    options.SetCustomCreateThreadFn(startThread);
    options.SetCustomJoinThreadFn(joinThread);
#endif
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
