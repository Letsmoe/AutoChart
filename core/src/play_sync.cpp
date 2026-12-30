#include "autochart/play_sync.hpp"

#include "autochart/path_text.hpp"
#include "autochart/play_recording.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace autochart {
namespace {

constexpr std::size_t mostWaitingPlays = 50;
constexpr const char* extension = ".play";

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void removeFile(const std::filesystem::path& path) {
    std::error_code failure;
    std::filesystem::remove(path, failure);
}

// Counts up, so that the names are in the order of the plays.
std::string nameAfter(const std::vector<std::filesystem::path>& files) {
    int number = 1;
    if (!files.empty()) {
        number = static_cast<int>(std::strtol(utf8Text(files.back().stem()).c_str(), nullptr, 10)) + 1;
    }
    std::array<char, 16> name{};
    std::snprintf(name.data(), name.size(), "%08d", number);
    return std::string(name.data()) + extension;
}

class Sender {
public:
    Sender(AccountSite& site, const std::string& token, const CancellationToken& cancellation)
        : site(site), token(token), cancellation(cancellation), tickets(site.playTickets(token, cancellation)) {}

    // Returns whether the play is settled, one way or the other.
    bool send(const std::filesystem::path& file, PlaySyncResult& result) {
        const std::string waiting = readFile(file);
        while (!tickets.empty()) {
            const std::optional<std::string> play = playFile(waiting, tickets.front());
            if (!play) {
                result.refused++;
                return true;
            }
            switch (site.sendPlay(token, *play, cancellation)) {
                case PlayUploadResult::Saved:
                    result.sent++;
                    tickets.erase(tickets.begin());
                    return true;
                case PlayUploadResult::Refused:
                    result.refused++;
                    return true;
                case PlayUploadResult::TooEarly:
                    return false;
                case PlayUploadResult::BadTicket:
                    tickets.erase(tickets.begin());
                    break;
            }
        }
        return false;
    }

private:
    AccountSite& site;
    const std::string& token;
    const CancellationToken& cancellation;
    std::vector<std::string> tickets;
};

}

void WaitingPlays::add(const std::string& play) const {
    std::error_code failure;
    std::filesystem::create_directories(folder, failure);
    const std::vector<std::filesystem::path> known = files();
    if (known.size() >= mostWaitingPlays) {
        removeFile(known.front());
    }
    const std::filesystem::path unfinished = folder / "unfinished";
    std::ofstream(unfinished, std::ios::binary) << play;
    std::filesystem::rename(unfinished, folder / nameAfter(known), failure);
}

std::vector<std::filesystem::path> WaitingPlays::files() const {
    std::vector<std::filesystem::path> found;
    std::error_code failure;
    for (const auto& entry : std::filesystem::directory_iterator(folder, failure)) {
        if (entry.path().extension() == extension) {
            found.push_back(entry.path());
        }
    }
    std::ranges::sort(found);
    return found;
}

void WaitingPlays::clear() const {
    std::error_code failure;
    std::filesystem::remove_all(folder, failure);
}

void WaitingPlays::setRefusedAside(const std::filesystem::path& file) const {
    std::error_code failure;
    std::filesystem::rename(file, folder / "refused", failure);
}

PlaySyncResult syncPlays(AccountSite& site, const std::string& token, const WaitingPlays& plays, const CancellationToken& cancellation) {
    PlaySyncResult result{.ranking = site.ranking(token, cancellation)};
    if (!result.ranking.takesPart()) {
        plays.clear();
        return result;
    }
    Sender sender(site, token, cancellation);
    const std::vector<std::filesystem::path> files = plays.files();
    for (const std::filesystem::path& file : files) {
        const int refusedBefore = result.refused;
        if (!sender.send(file, result)) {
            break;
        }
        if (result.refused > refusedBefore) {
            plays.setRefusedAside(file);
        }
        removeFile(file);
    }
    result.waiting = static_cast<int>(files.size()) - result.sent - result.refused;
    return result;
}

}
