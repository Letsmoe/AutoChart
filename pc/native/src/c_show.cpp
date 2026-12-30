#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"
#include "autochart_show.h"
#include "c_helpers.hpp"
#include "show_player.hpp"

using autochart::UserError;
using autochart::pc::givenText;
using autochart::pc::guarded;
using autochart::pc::Json;
using autochart::pc::jsonText;
using autochart::pc::required;

struct AutoChartShow {
    autochart::pc::ShowPlayer player;
};

namespace {

autochart::ShowRequest showRequest(const Json& request) {
    return {.levelFolder = autochart::utf8Path(request.at("levelFolder").get<std::string>()),
            .characteristic = request.at("characteristic").get<std::string>(),
            .difficulty = request.at("difficulty").get<std::string>(),
            .beatsPerMinute = request.at("beatsPerMinute").get<double>(),
            .isCalm = request.at("isCalm").get<bool>()};
}

template <typename Object>
Object& existing(Object* object) {
    if (object == nullptr) {
        throw UserError("Something the light show needs is missing.");
    }
    return *object;
}

}

AutoChartShow* autochart_show_open(const char* request, char** error) {
    return guarded<AutoChartShow*>(error, nullptr, [&]() -> AutoChartShow* {
        std::unique_ptr<autochart::PreparedShow> show = prepareShow(showRequest(Json::parse(required(request))));
        if (!show) {
            return nullptr;
        }
        return new AutoChartShow{autochart::pc::ShowPlayer(std::move(show))};
    });
}

void autochart_show_close(AutoChartShow* show) {
    delete show;
}

char* autochart_show_describe(AutoChartShow* show, char** error) {
    return guarded<char*>(error, nullptr, [&] { return givenText(jsonText(existing(show).player.description())); });
}

int32_t autochart_show_add_paths(AutoChartShow* show, const char* paths, char** error) {
    return guarded<int32_t>(error, 0, [&] {
        existing(show).player.addPaths(Json::parse(required(paths)));
        return 1;
    });
}

char* autochart_show_find(AutoChartShow* show, int32_t element, char** error) {
    return guarded<char*>(error, nullptr,
                          [&] { return givenText(jsonText(existing(show).player.find(static_cast<std::size_t>(element)))); });
}

int32_t autochart_show_add_target(AutoChartShow* show, const int32_t* stageParts, int32_t count, int32_t isRelit, const AutoChartPose* rest,
                                  char** error) {
    return guarded<int32_t>(error, -1, [&] {
        if (count <= 0) {
            throw UserError("A target needs a part of the show.");
        }
        const std::span parts(&existing(stageParts), static_cast<std::size_t>(count));
        return static_cast<int32_t>(existing(show).player.addTarget(parts, isRelit != 0, existing(rest)));
    });
}

int32_t autochart_show_set_stage(AutoChartShow* show, const char* stage, char** error) {
    return guarded<int32_t>(error, 0, [&] {
        existing(show).player.setStage(Json::parse(required(stage)));
        return 1;
    });
}

int32_t autochart_show_update(AutoChartShow* show, const AutoChartMoment* moment, AutoChartFrame* frame, char** error) {
    return guarded<int32_t>(error, 0, [&] {
        existing(frame) = existing(show).player.update(existing(moment));
        return 1;
    });
}

int32_t autochart_piece_mesh(int32_t kind, int32_t detail, AutoChartMesh* mesh) {
    return guarded<int32_t>(nullptr, 0, [&] {
        const bool isKnown = detail == 0 || detail == 1;
        if (kind < 0 || !isKnown || mesh == nullptr) {
            return 0;
        }
        const AutoChartMesh* found = autochart::pc::pieceMesh(static_cast<std::size_t>(kind), static_cast<autochart::MeshDetail>(detail));
        if (found == nullptr) {
            return 0;
        }
        *mesh = *found;
        return 1;
    });
}
