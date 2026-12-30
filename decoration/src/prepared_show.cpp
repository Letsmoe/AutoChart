#include "decoration/prepared_show.hpp"

#include "decoration/element_shapes.hpp"
#include "decoration/show_file.hpp"

#include <algorithm>

namespace autochart {
namespace {

std::vector<float> sizesOf(const ShowScene& scene) {
    std::vector<float> sizes;
    for (const ShownCopy& copy : scene.copies()) {
        sizes.push_back(lightSize(copy.kind));
    }
    return sizes;
}

bool changes(const std::vector<FieldCues>& stage, std::initializer_list<Field> fields) {
    return std::ranges::any_of(stage, [&](const FieldCues& cues) { return std::ranges::find(fields, cues.field) != fields.end(); });
}

}

bool PreparedShow::changesBrightness() const {
    return changes(scene.show().stage, {Field::Brightness});
}

bool PreparedShow::changesFog() const {
    return changes(scene.show().stage, {Field::FogDensity, Field::FogOffset, Field::FogFloor, Field::FogHeight});
}

std::unique_ptr<PreparedShow> prepareShow(const ShowRequest& request) {
    const std::string info = readLevelFile(request.levelFolder, "Info.dat");
    const std::string beatmapFile = difficultyFile(info, request.characteristic, request.difficulty);
    if (beatmapFile.empty()) {
        return nullptr;
    }
    ElementShow show = showOf(request.levelFolder, beatmapFile);
    if (show.isEmpty()) {
        return nullptr;
    }
    TempoMap tempo(request.beatsPerMinute, readTempoChanges(readLevelFile(request.levelFolder, beatmapFile)));
    ShowScene scene(std::move(show), request.isCalm);
    FlashLimit limit(sizesOf(scene), scene.stageParts().size());
    return std::make_unique<PreparedShow>(std::move(scene), std::move(limit), std::move(tempo));
}

}
