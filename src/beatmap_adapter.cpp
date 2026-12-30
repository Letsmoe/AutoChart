#include "beatmap_adapter.hpp"

#include "custom-types/shared/delegate.hpp"

#include "GlobalNamespace/BeatmapData.hpp"
#include "GlobalNamespace/BeatmapDataItem.hpp"
#include "GlobalNamespace/ColorType.hpp"
#include "GlobalNamespace/NoteCutDirection.hpp"
#include "GlobalNamespace/NoteData.hpp"
#include "GlobalNamespace/NoteLineLayer.hpp"
#include "GlobalNamespace/ObstacleData.hpp"
#include "GlobalNamespace/SliderData.hpp"
#include "System/Collections/Generic/LinkedListNode_1.hpp"
#include "System/Collections/Generic/LinkedList_1.hpp"
#include "System/Func_2.hpp"

#include <unordered_map>

namespace autochart {
namespace {

using GlobalNamespace::BeatmapDataItem;
using GlobalNamespace::NoteData;
using GlobalNamespace::ObstacleData;
using GlobalNamespace::SliderData;

// The level's objects, and for each the position of its item among all of the game's items.
struct ReadLevel {
    LevelObjects objects;
    std::vector<std::size_t> notes;
    std::vector<std::size_t> sliders;
    std::vector<std::size_t> bombs;
    std::vector<std::size_t> walls;
};

Hand handOf(GlobalNamespace::ColorType color) {
    if (color == GlobalNamespace::ColorType::ColorA) {
        return Hand::Left;
    }
    return Hand::Right;
}

GlobalNamespace::ColorType colorOf(Hand hand) {
    if (hand == Hand::Left) {
        return GlobalNamespace::ColorType::ColorA;
    }
    return GlobalNamespace::ColorType::ColorB;
}

int directionOf(GlobalNamespace::NoteCutDirection direction) {
    const int number = static_cast<int>(direction);
    if (number < 0 || number > Any) {
        return Any;
    }
    return number;
}

Note noteOf(int column, GlobalNamespace::NoteLineLayer row, GlobalNamespace::NoteCutDirection direction) {
    return {.column = column, .row = static_cast<int>(row), .direction = directionOf(direction)};
}

void readNote(ReadLevel& level, NoteData* note, std::size_t position) {
    if (note->get_gameplayType() == GlobalNamespace::NoteData_GameplayType::Bomb) {
        level.objects.bombs.push_back(
            {.seconds = note->get_time(), .column = note->get_lineIndex(), .row = static_cast<int>(note->get_noteLineLayer())});
        level.bombs.push_back(position);
        return;
    }
    if (note->get_colorType() == GlobalNamespace::ColorType::None) {
        return;
    }
    level.objects.notes.push_back({.seconds = note->get_time(),
                                   .beat = note->get_beat(),
                                   .hand = handOf(note->get_colorType()),
                                   .note = noteOf(note->get_lineIndex(), note->get_noteLineLayer(), note->get_cutDirection())});
    level.notes.push_back(position);
}

void readSlider(ReadLevel& level, SliderData* slider, std::size_t position) {
    level.objects.sliders.push_back(
        {.isChain = slider->get_sliderType() == GlobalNamespace::SliderData_Type::Burst,
         .hand = handOf(slider->get_colorType()),
         .headSeconds = slider->get_time(),
         .tailSeconds = slider->get_tailTime(),
         .head = noteOf(slider->get_headLineIndex(), slider->get_headLineLayer(), slider->get_headCutDirection()),
         .tail = noteOf(slider->get_tailLineIndex(), slider->get_tailLineLayer(), slider->get_tailCutDirection())});
    level.sliders.push_back(position);
}

void readWall(ReadLevel& level, ObstacleData* wall, std::size_t position) {
    level.objects.walls.push_back({.seconds = wall->get_time(),
                                   .duration = wall->get_duration(),
                                   .column = wall->get_lineIndex(),
                                   .row = static_cast<int>(wall->get_lineLayer()),
                                   .width = wall->get_width(),
                                   .height = wall->get_height()});
    level.walls.push_back(position);
}

void readItem(ReadLevel& level, BeatmapDataItem* item, std::size_t position) {
    if (auto* note = i2c::try_cast<NoteData*>(item)) {
        readNote(level, note, position);
    }
    if (auto* slider = i2c::try_cast<SliderData*>(item)) {
        readSlider(level, slider, position);
    }
    if (auto* wall = i2c::try_cast<ObstacleData*>(item)) {
        readWall(level, wall, position);
    }
}

ReadLevel readLevel(GlobalNamespace::BeatmapData* data) {
    ReadLevel level;
    std::size_t position = 0;
    for (auto* node = data->get_allBeatmapDataItems()->get_First(); node; node = node->get_Next()) {
        readItem(level, node->get_Value(), position);
        position++;
    }
    return level;
}

GlobalNamespace::NoteData_ScoringType scoringTypeOf(const AdaptedNote& note) {
    using ScoringType = GlobalNamespace::NoteData_ScoringType;
    if (note.isChainHead && note.isArcHead && note.isArcTail) {
        return ScoringType::ChainHeadArcHeadArcTail;
    }
    if (note.isChainHead && note.isArcHead) {
        return ScoringType::ChainHeadArcHead;
    }
    if (note.isChainHead && note.isArcTail) {
        return ScoringType::ChainHeadArcTail;
    }
    if (note.isChainHead) {
        return ScoringType::ChainHead;
    }
    if (note.isArcHead && note.isArcTail) {
        return ScoringType::ArcHeadArcTail;
    }
    if (note.isArcHead) {
        return ScoringType::ArcHead;
    }
    if (note.isArcTail) {
        return ScoringType::ArcTail;
    }
    return ScoringType::Normal;
}

void setPosition(NoteData* data, const Note& note) {
    const bool isMoved = data->get_lineIndex() != note.column || static_cast<int>(data->get_noteLineLayer()) != note.row;
    data->set_lineIndex(note.column);
    data->set_noteLineLayer(GlobalNamespace::NoteLineLayer(note.row));
    if (isMoved) {
        data->ResetNoteFlip();
    }
    if (directionOf(data->get_cutDirection()) == note.direction) {
        return;
    }
    data->set_cutDirection(GlobalNamespace::NoteCutDirection(note.direction));
    data->set_cutDirectionAngleOffset(0);
}

void changeNote(NoteData* data, const AdaptedNote& note) {
    data->set_colorType(colorOf(note.hand));
    data->set_subtypeIdentifier(NoteData::SubtypeIdentifier(colorOf(note.hand)));
    setPosition(data, note.note);
    data->set_beforeJumpNoteLineLayer(GlobalNamespace::NoteLineLayer(note.jumpLayer));
    data->set_timeToPrevColorNote(note.secondsSinceLast);
    data->set_timeToNextColorNote(note.secondsToNext);
    data->set_gameplayType(GlobalNamespace::NoteData_GameplayType::Normal);
    if (note.isChainHead) {
        data->set_gameplayType(GlobalNamespace::NoteData_GameplayType::BurstSliderHead);
    }
    data->set_scoringType(scoringTypeOf(note));
    data->set_isArcHead(note.isArcHead);
    data->set_isArcTail(note.isArcTail);
}

void changeSlider(SliderData* data, const AdaptedSlider& slider) {
    data->set_colorType(colorOf(slider.hand));
    data->set_subtypeIdentifier(SliderData::SubtypeIdentifier(colorOf(slider.hand)));
    data->set_headLineIndex(slider.head.column);
    data->set_headLineLayer(GlobalNamespace::NoteLineLayer(slider.head.row));
    data->set_headBeforeJumpLineLayer(GlobalNamespace::NoteLineLayer(0));
    data->set_headCutDirection(GlobalNamespace::NoteCutDirection(slider.head.direction));
    data->set_headCutDirectionAngleOffset(0);
    data->set_tailLineIndex(slider.tail.column);
    data->set_tailLineLayer(GlobalNamespace::NoteLineLayer(slider.tail.row));
    data->set_tailBeforeJumpLineLayer(GlobalNamespace::NoteLineLayer(0));
    data->set_tailCutDirection(GlobalNamespace::NoteCutDirection(slider.tail.direction));
    data->set_tailCutDirectionAngleOffset(0);
}

// What happens to the items that are taken out or changed, by their position. Null takes an item out.
using Changes = std::unordered_map<std::size_t, std::function<void(BeatmapDataItem*)>>;

void addRemovals(Changes& changes, const std::vector<std::size_t>& positions, const std::vector<bool>& kept) {
    for (std::size_t index = 0; index < positions.size(); index++) {
        if (!kept[index]) {
            changes[positions[index]] = nullptr;
        }
    }
}

template <typename Data, typename Adapted>
std::function<void(BeatmapDataItem*)> changeTo(const std::optional<Adapted>& adapted, void (*apply)(Data*, const Adapted&)) {
    if (!adapted) {
        return nullptr;
    }
    return [value = *adapted, apply](BeatmapDataItem* item) { apply(static_cast<Data*>(item), value); };
}

// Items without a new value are taken out.
template <typename Data, typename Adapted>
void addChanges(Changes& changes, const std::vector<std::size_t>& positions, const std::vector<std::optional<Adapted>>& adapted,
                void (*apply)(Data*, const Adapted&)) {
    for (std::size_t index = 0; index < positions.size(); index++) {
        changes[positions[index]] = changeTo(adapted[index], apply);
    }
}

// Walls can change on their own; then the notes and what belongs to them are left as they are.
Changes changesOf(const ReadLevel& level, const AdaptedLevel& adapted, const AccessibleOptions& options) {
    Changes changes;
    addRemovals(changes, level.walls, adapted.walls);
    if (!options.changesNotes()) {
        return changes;
    }
    addRemovals(changes, level.bombs, adapted.bombs);
    addChanges(changes, level.notes, adapted.notes, changeNote);
    addChanges(changes, level.sliders, adapted.sliders, changeSlider);
    return changes;
}

// Changes the item itself. Null takes it out of the level.
BeatmapDataItem* changedItem(const Changes& changes, std::size_t position, BeatmapDataItem* item) {
    const auto change = changes.find(position);
    if (change == changes.end()) {
        return item;
    }
    if (!change->second) {
        return nullptr;
    }
    change->second(item);
    return item;
}

}

GlobalNamespace::IReadonlyBeatmapData* adaptedBeatmapData(GlobalNamespace::IReadonlyBeatmapData* data, const AccessibleOptions& options,
                                                          Difficulty difficulty) {
    auto* beatmap = i2c::cast<GlobalNamespace::BeatmapData*>(data);
    const ReadLevel level = readLevel(beatmap);
    const Changes changes = changesOf(level, adaptLevel(level.objects, options, difficulty), options);
    using Process = System::Func_2<BeatmapDataItem*, BeatmapDataItem*>;
    // The game hands over a copy of every item, in the order in which the level was read.
    std::size_t position = 0;
    auto* process = custom_types::MakeDelegate<Process*>(
        std::function<BeatmapDataItem*(BeatmapDataItem*)>([&changes, &position](BeatmapDataItem* item) {
            BeatmapDataItem* changed = changedItem(changes, position, item);
            position++;
            return changed;
        }));
    return beatmap->GetFilteredCopy(process)->i___GlobalNamespace__IReadonlyBeatmapData();
}

}
