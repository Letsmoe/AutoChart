#pragma once

#include "autochart/chart.hpp"

#include <array>
#include <optional>
#include <vector>

namespace autochart {

// Leans new notes towards the places, cuts and rests of example notes, as far as the new ones so far differ from them.
class NoteStyle {
public:
    NoteStyle() = default;
    explicit NoteStyle(const std::vector<Instant>& examples);

    // What to add to the score of a hand's note, or of its rest. 0 without examples.
    float lean(Hand hand, const std::optional<Note>& note) const;

    // Counts a new note, or a rest.
    void record(Hand hand, const std::optional<Note>& note);

private:
    struct Counts {
        // Rests, then notes.
        std::array<int, 2> uses{};
        std::array<int, columnCount * rowCount> cells{};
        std::array<int, directionCount> directions{};

        void add(const std::optional<Note>& note);
    };

    std::array<Counts, 2> examples;
    std::array<Counts, 2> written;
};

}
