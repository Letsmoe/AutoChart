#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"
#include "autochart_saber.h"
#include "c_helpers.hpp"
#include "decoration/recommended_saber.hpp"
#include "decoration/saber_drawing.hpp"
#include "decoration/saber_glow.hpp"
#include "decoration/saber_shelf.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <utility>

using autochart::SaberMesh;
using autochart::SaberRole;
using autochart::SaberSource;
using autochart::Triple;
using autochart::UserError;
using autochart::pc::givenText;
using autochart::pc::guarded;
using autochart::pc::Json;
using autochart::pc::jsonText;
using autochart::pc::required;

struct AutoChartSaber {
    SaberMesh mesh;
    std::optional<autochart::SaberDrawing> drawing;
};

namespace {

constexpr std::array<std::pair<SaberSource, const char*>, 4> sourceNames{
    {{SaberSource::Game, "Game"}, {SaberSource::Level, "Level"}, {SaberSource::Own, "Own"}, {SaberSource::Site, "Site"}}};

const char* nameOf(SaberSource source) {
    return std::ranges::find(sourceNames, source, &std::pair<SaberSource, const char*>::first)->second;
}

autochart::SaberChoice choiceIn(const Json& content) {
    const std::string name = content.at("source").get<std::string>();
    const auto found = std::ranges::find_if(sourceNames, [&](const auto& entry) { return entry.second == name; });
    if (found == sourceNames.end()) {
        throw UserError("There are no sabers from " + name + ".");
    }
    return {.source = found->first, .id = content.value("id", "")};
}

autochart::SaberShelf shelfIn(const Json& request) {
    return autochart::SaberShelf(autochart::utf8Path(request.at("folder").get<std::string>()));
}

Json contentOf(const autochart::SaberColors& colors) {
    return {{"left", colors.left}, {"right", colors.right}};
}

autochart::SaberSettings settingsIn(const Json& request) {
    autochart::SaberSettings settings{.saber = choiceIn(request.at("saber")), .colors = std::nullopt};
    if (request.contains("colors")) {
        const Json& colors = request.at("colors");
        settings.colors = autochart::SaberColors{.left = colors.at("left").get<Triple>(), .right = colors.at("right").get<Triple>()};
    }
    return settings;
}

void apply(const autochart::SaberShelf& shelf, const Json& request) {
    const std::string command = request.at("command").get<std::string>();
    if (command == "choose") {
        shelf.setSettings(settingsIn(request));
        return;
    }
    if (command == "remove") {
        shelf.remove(request.at("id").get<std::string>());
        return;
    }
    if (command != "show") {
        throw UserError("There is no command called " + command + ".");
    }
}

Json contentOf(const autochart::SaberShelf& shelf) {
    Json own = Json::array();
    for (const autochart::OwnSaber& saber : autochart::ownSabers) {
        own.push_back({{"id", saber.id}, {"title", saber.title}, {"description", saber.description}});
    }
    Json installed = Json::array();
    for (const autochart::InstalledSaber& saber : shelf.installed()) {
        installed.push_back({{"id", saber.id}, {"title", saber.title}, {"maker", saber.maker}});
    }
    const autochart::SaberSettings settings = shelf.settings();
    Json content{{"own", own},
                 {"installed", installed},
                 {"saber", {{"source", nameOf(settings.saber.source)}, {"id", settings.saber.id}}},
                 {"ownColors", contentOf(autochart::SaberColors{})},
                 {"usualColors", contentOf(autochart::usualColors)}};
    if (settings.colors) {
        content["colors"] = contentOf(*settings.colors);
    }
    return content;
}

// None if the level says nothing about it, or nothing that can be read.
std::optional<autochart::RecommendedSaber> recommendedIn(const Json& request) {
    if (!request.contains("levelFolder")) {
        return std::nullopt;
    }
    std::ifstream file(autochart::utf8Path(request.at("levelFolder").get<std::string>()) / "Info.dat", std::ios::binary);
    const std::string info{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    try {
        return autochart::readRecommendedSaber(info);
    } catch (const UserError&) {
        return std::nullopt;
    }
}

template <typename Object>
Object& existing(Object* object) {
    if (object == nullptr) {
        throw UserError("Something the saber needs is missing.");
    }
    return *object;
}

autochart::SaberDrawing& drawingOf(AutoChartSaber* saber) {
    if (!existing(saber).drawing) {
        throw UserError("The saber was not laid out.");
    }
    return *saber->drawing;
}

Triple tripleAt(const float* numbers) {
    const float* first = &existing(numbers);
    return {first[0], first[1], first[2]};
}

template <typename Item>
void copyInto(const std::vector<Item>& items, void* destination, std::size_t count) {
    if (destination != nullptr && count > 0) {
        std::memcpy(destination, items.data(), count * sizeof(Item));
    }
}

template <typename Action>
void guardedCall(const Action& action) {
    guarded<int>(nullptr, 0, [&] {
        action();
        return 1;
    });
}

}

char* autochart_shelf_send(const char* request, char** error) {
    return guarded<char*>(error, nullptr, [&] {
        const Json content = Json::parse(required(request));
        const autochart::SaberShelf shelf = shelfIn(content);
        apply(shelf, content);
        return givenText(jsonText(contentOf(shelf)));
    });
}

AutoChartSaber* autochart_saber_open(const char* request, char** error) {
    return guarded<AutoChartSaber*>(error, nullptr, [&]() -> AutoChartSaber* {
        const Json content = Json::parse(required(request));
        std::optional<SaberMesh> mesh = shelfIn(content).mesh(choiceIn(content.at("saber")), recommendedIn(content));
        if (!mesh) {
            return nullptr;
        }
        return new AutoChartSaber{.mesh = std::move(*mesh), .drawing = std::nullopt};
    });
}

void autochart_saber_close(AutoChartSaber* saber) {
    delete saber;
}

int32_t autochart_saber_texture_count(AutoChartSaber* saber) {
    return guarded<int32_t>(nullptr, 0, [&] { return static_cast<int32_t>(existing(saber).mesh.textures.size()); });
}

int64_t autochart_saber_texture(AutoChartSaber* saber, int32_t index, uint8_t* destination, int64_t capacity) {
    return guarded<int64_t>(nullptr, 0, [&] {
        const std::vector<unsigned char>& texture = existing(saber).mesh.textures.at(static_cast<std::size_t>(index));
        copyInto(texture, destination, std::min(texture.size(), static_cast<std::size_t>(std::max<int64_t>(capacity, 0))));
        return static_cast<int64_t>(texture.size());
    });
}

int32_t autochart_saber_lay_out(AutoChartSaber* saber, const AutoChartTextureArea* areas, int32_t areaCount, int32_t isGlowApart,
                                int32_t* cornerCount, int32_t* indexCount, char** error) {
    return guarded<int32_t>(error, 0, [&] {
        SaberMesh mesh = existing(saber).mesh;
        if (areaCount != static_cast<int32_t>(mesh.textures.size()) + 1) {
            throw UserError("The saber needs an area for each texture and one more.");
        }
        std::vector<autochart::TextureArea> places;
        for (const AutoChartTextureArea& area : std::span(&existing(areas), static_cast<std::size_t>(areaCount))) {
            places.push_back({.x = area.x, .y = area.y, .width = area.width, .height = area.height});
        }
        if (isGlowApart != 0) {
            mesh = withoutGlow(std::move(mesh));
        }
        const autochart::SaberDrawing& drawing = saber->drawing.emplace(mesh, places);
        existing(cornerCount) = static_cast<int32_t>(drawing.positions().size());
        existing(indexCount) = static_cast<int32_t>(drawing.indexCount());
        return 1;
    });
}

void autochart_saber_corners(AutoChartSaber* saber, float* positions, float* texturePlaces) {
    guardedCall([&] {
        const autochart::SaberDrawing& drawing = drawingOf(saber);
        copyInto(drawing.positions(), positions, drawing.positions().size());
        copyInto(drawing.texturePlaces(), texturePlaces, drawing.texturePlaces().size());
    });
}

void autochart_saber_colors(AutoChartSaber* saber, const float* own, const float* other, uint8_t* colors) {
    guardedCall([&] {
        const std::vector<autochart::Color8> painted = drawingOf(saber).colors(tripleAt(own), tripleAt(other));
        copyInto(painted, colors, painted.size());
    });
}

void autochart_saber_sort(AutoChartSaber* saber, const float* eye, int32_t* indices) {
    guardedCall([&] {
        autochart::SaberDrawing& drawing = drawingOf(saber);
        drawing.sortTriangles(tripleAt(eye), std::span(&existing(indices), drawing.indexCount()));
    });
}

int32_t autochart_saber_glow(AutoChartSaber* saber, int32_t isOwn, float* positions, float* normals, int32_t capacity) {
    return guarded<int32_t>(nullptr, 0, [&] {
        SaberRole role = SaberRole::Other;
        if (isOwn != 0) {
            role = SaberRole::Glow;
        }
        const autochart::GlowShape shape = glowShape(existing(saber).mesh, role);
        const std::size_t count = std::min(shape.positions.size(), static_cast<std::size_t>(std::max(capacity, 0)));
        copyInto(shape.positions, positions, count);
        copyInto(shape.normals, normals, count);
        return static_cast<int32_t>(shape.positions.size());
    });
}
