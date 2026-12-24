#pragma once

#include "model/onnx_session.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace autochart {

// What the extras model reads besides the music; empty for lights.
struct ChartInput {
    // Ids of the notes at each encoder position, or of a moment's notes.
    std::vector<int64_t> notes;
    // The difficulty, then what the chart may hold.
    std::vector<float> condition;
};

struct EventWindow {
    // One row of contextWidth per encoder position.
    std::vector<float> context;
    // One per encoder input frame.
    std::vector<float> momentProbabilities;
};

struct EventStep {
    std::vector<float> context;
    // The previous moment's choices, counted through all slots.
    std::vector<int64_t> previous;
    std::vector<float> gapFrames;
    ChartInput chart;
};

// The two graphs of the lights or the extras model, see beat_saber_model/export_events.py.
class EventGraphs {
public:
    EventGraphs(const std::filesystem::path& directory, const std::string& name, bool quantized, int threadCount);

    // `memory` is the encoder's output for one window.
    EventWindow readWindow(std::vector<float>& memory, ChartInput& chart);

    // Returns the scores of every choice of every slot and moves the state on.
    std::vector<float> step(EventStep& step, std::vector<float>& state);

private:
    Ort::Session frames;
    Ort::Session steps;
};

}
