#include "model/event_graphs.hpp"

#include "autochart/chart.hpp"

namespace autochart {
namespace {

constexpr std::size_t handCount = 2;

// Inputs by name; which ones a graph has depends on the model.
struct NamedInputs {
    std::vector<const char*> names;
    std::vector<Ort::Value> values;

    template <typename Element>
    void add(const char* name, std::vector<Element>& data, const std::vector<int64_t>& shape) {
        names.push_back(name);
        values.push_back(borrowedTensor<Element>(data, shape));
    }
};

int64_t sizeOf(const auto& values) {
    return static_cast<int64_t>(values.size());
}

std::vector<Ort::Value> run(Ort::Session& session, const NamedInputs& inputs, const std::array<const char*, 2>& outputNames) {
    return session.Run(Ort::RunOptions{nullptr}, inputs.names.data(), inputs.values.data(), inputs.names.size(), outputNames.data(),
                       outputNames.size());
}

std::filesystem::path framesPath(const std::filesystem::path& directory, const std::string& name, bool quantized) {
    if (quantized) {
        return directory / (name + "_frames_int8.onnx");
    }
    return directory / (name + "_frames.onnx");
}

}

// A step is too small to be split over threads.
EventGraphs::EventGraphs(const std::filesystem::path& directory, const std::string& name, bool quantized, int threadCount)
    : frames(createSession(framesPath(directory, name, quantized), threadCount)),
      steps(createSession(directory / (name + "_steps.onnx"), 1)) {}

EventWindow EventGraphs::readWindow(std::vector<float>& memory, ChartInput& chart) {
    const Ort::TypeInfo memoryType = frames.GetInputTypeInfo(0);
    const std::vector<int64_t> memoryShape = memoryType.GetTensorTypeAndShapeInfo().GetShape();
    NamedInputs inputs;
    inputs.add("memory", memory, memoryShape);
    if (!chart.notes.empty()) {
        inputs.add("notes", chart.notes, {1, sizeOf(chart.notes) / static_cast<int64_t>(handCount), handCount});
        inputs.add("condition", chart.condition, {1, sizeOf(chart.condition)});
    }
    const std::vector<Ort::Value> outputs = run(frames, inputs, {"context", "moment_probabilities"});
    return EventWindow{.context = copyOf(outputs[0]), .momentProbabilities = copyOf(outputs[1])};
}

std::vector<float> EventGraphs::step(EventStep& step, std::vector<float>& state) {
    NamedInputs inputs;
    inputs.add("context", step.context, {1, sizeOf(step.context)});
    inputs.add("previous", step.previous, {1, sizeOf(step.previous)});
    inputs.add("gaps", step.gapFrames, {1, sizeOf(step.gapFrames)});
    inputs.add("state", state, {1, sizeOf(state)});
    if (!step.chart.notes.empty()) {
        inputs.add("notes", step.chart.notes, {1, sizeOf(step.chart.notes)});
        inputs.add("condition", step.chart.condition, {1, sizeOf(step.chart.condition)});
    }
    const std::vector<Ort::Value> outputs = run(steps, inputs, {"scores", "next_state"});
    std::vector<float> scores = copyOf(outputs[0]);
    state = copyOf(outputs[1]);
    return scores;
}

}
