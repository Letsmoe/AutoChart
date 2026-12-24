#include "model/note_style.hpp"

#include <cmath>
#include <numeric>

namespace autochart {
namespace {

// At 1 the examples outweigh what the model hears in the song.
constexpr double strength = 0.5;
// As many examples as this count as much as what the model does by itself.
constexpr double trustedExamples = 10;

// How much more often the examples make a choice than the new notes do, as a logarithm.
template <std::size_t Size>
double preference(const std::array<int, Size>& examples, const std::array<int, Size>& written, std::size_t choice) {
    const int exampleCount = std::accumulate(examples.begin(), examples.end(), 0);
    if (exampleCount == 0) {
        return 0;
    }
    const int writtenCount = std::accumulate(written.begin(), written.end(), 0);
    constexpr double choiceCount = Size;
    const double writtenShare = (written[choice] + 1) / (writtenCount + choiceCount);
    const double exampleShare = (examples[choice] + trustedExamples * writtenShare) / (exampleCount + trustedExamples);
    return std::log(exampleShare / writtenShare);
}

int cellOf(const Note& note) {
    return note.row * columnCount + note.column;
}

}

NoteStyle::NoteStyle(const std::vector<Instant>& examples) {
    for (const Instant& instant : examples) {
        this->examples[static_cast<std::size_t>(Hand::Left)].add(instant.left);
        this->examples[static_cast<std::size_t>(Hand::Right)].add(instant.right);
    }
}

float NoteStyle::lean(Hand hand, const std::optional<Note>& note) const {
    const Counts& example = examples[static_cast<std::size_t>(hand)];
    const Counts& own = written[static_cast<std::size_t>(hand)];
    double sum = preference(example.uses, own.uses, note.has_value());
    if (note) {
        sum += preference(example.cells, own.cells, cellOf(*note));
        sum += preference(example.directions, own.directions, static_cast<std::size_t>(note->direction));
    }
    return static_cast<float>(strength * sum);
}

void NoteStyle::record(Hand hand, const std::optional<Note>& note) {
    written[static_cast<std::size_t>(hand)].add(note);
}

void NoteStyle::Counts::add(const std::optional<Note>& note) {
    uses[note.has_value()]++;
    if (note) {
        cells[cellOf(*note)]++;
        directions[static_cast<std::size_t>(note->direction)]++;
    }
}

}
