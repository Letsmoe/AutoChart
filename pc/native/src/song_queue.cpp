#include "song_queue.hpp"

#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"
#include "level_choices.hpp"

#include <functional>
#include <map>
#include <string>

namespace autochart::pc {
namespace {

using Json = nlohmann::json;
using Command = std::function<void(ImportQueue&, const Json&)>;

std::filesystem::path songIn(const Json& command) {
    return utf8Path(command.at("song").get<std::string>());
}

void setSongs(ImportQueue& queue, const Json& command) {
    std::vector<std::filesystem::path> songs;
    for (const Json& song : command.at("songs")) {
        songs.push_back(utf8Path(song.get<std::string>()));
    }
    queue.setSongs(songs);
}

const std::map<std::string, Command>& commands() {
    static const std::map<std::string, Command> all{
        {"show", [](ImportQueue&, const Json&) {}},
        {"setSongs", setSongs},
        {"setSettings", [](ImportQueue& queue, const Json& command) { queue.setSettings(levelSettings(command)); }},
        {"request", [](ImportQueue& queue, const Json& command) { queue.request(songIn(command)); }},
        {"started", [](ImportQueue& queue, const Json& command) { queue.started(songIn(command)); }},
        {"succeeded", [](ImportQueue& queue, const Json& command) { queue.succeeded(songIn(command)); }},
        {"interrupted", [](ImportQueue& queue, const Json& command) { queue.interrupted(songIn(command)); }},
        {"failed", [](ImportQueue& queue, const Json& command) { queue.failed(songIn(command), command.at("reason").get<std::string>()); }},
    };
    return all;
}

std::string stateName(ImportState state) {
    switch (state) {
        case ImportState::Waiting:
            return "Waiting";
        case ImportState::Importing:
            return "Importing";
        case ImportState::Ready:
            return "Ready";
        case ImportState::Removed:
            return "Removed";
        case ImportState::Failed:
            return "Failed";
    }
    return "Failed";
}

}

SongQueue::SongQueue(const Json& request)
    : queue(utf8Path(request.at("levelsFolder").get<std::string>()), utf8Path(request.at("journal").get<std::string>()),
            levelSettings(request)) {}

void SongQueue::apply(const Json& command) {
    const std::string name = command.at("command").get<std::string>();
    const auto found = commands().find(name);
    if (found == commands().end()) {
        throw UserError("There is no command called " + name + ".");
    }
    found->second(queue, command);
}

Json SongQueue::content() const {
    Json songs = Json::array();
    for (const ImportEntry& entry : queue.entries()) {
        const SongTitle title = entryTitle(entry);
        songs.push_back(Json{{"path", utf8Text(entry.song)},
                             {"title", title.title},
                             {"artist", title.artist},
                             {"state", stateName(entry.state)},
                             {"failure", entry.failure},
                             {"levelFolder", utf8Text(queue.levelFolder(entry.song))}});
    }
    Json content{{"songs", songs}, {"next", nullptr}, {"isNextRequested", false}};
    if (const auto next = queue.next()) {
        content["next"] = utf8Text(*next);
        content["isNextRequested"] = queue.isRequested(*next);
    }
    return content;
}

}
