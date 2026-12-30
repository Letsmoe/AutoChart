#include "autochart/song_sync.hpp"

#include "autochart/level_writer.hpp"
#include "autochart/path_text.hpp"
#include "autochart/sha256.hpp"
#include "autochart/song_library.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>

namespace autochart {
namespace {

constexpr std::size_t maxSongNameBytes = 120;

std::string songEntry(const std::string& hash) {
    return "song " + hash;
}

// Saves reading a file again. A changed file nearly always has another size.
std::string fileEntry(const std::filesystem::path& file, std::uintmax_t bytes) {
    return "file " + std::to_string(bytes) + " " + utf8Text(file);
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::string hashOf(const std::string& content) {
    return sha256(std::as_bytes(std::span(content)));
}

// 0 if it cannot be read.
std::uintmax_t sizeOf(const std::filesystem::path& file) {
    std::error_code failure;
    const std::uintmax_t bytes = std::filesystem::file_size(file, failure);
    if (failure) {
        return 0;
    }
    return bytes;
}

std::filesystem::path freePath(const std::filesystem::path& folder, const AccountSong& song) {
    const std::string name = sanitizedFileName(song.name, maxSongNameBytes);
    std::filesystem::path path = folder / utf8Path(name + song.extension);
    for (int number = 2; std::filesystem::exists(path); number++) {
        path = folder / utf8Path(name + " (" + std::to_string(number) + ")" + song.extension);
    }
    return path;
}

std::string counted(int count, const std::string& thing) {
    if (count == 1) {
        return "1 " + thing;
    }
    return std::to_string(count) + " " + thing + "s";
}

// Empty if both numbers are zero.
std::string transferText(const std::string& verb, int songs, int levels) {
    if (songs > 0 && levels > 0) {
        return verb + " " + counted(songs, "song") + " and " + counted(levels, "level") + ". ";
    }
    if (songs > 0) {
        return verb + " " + counted(songs, "song") + ". ";
    }
    if (levels > 0) {
        return verb + " " + counted(levels, "level") + ". ";
    }
    return "";
}

// How things stand if nothing went wrong.
std::string stateText(const SyncSettings& settings, bool hasTransferred) {
    if (!settings.isDownloading && !settings.isUploading) {
        return "Nothing is synced: both switches are off";
    }
    if (settings.isDownloading && settings.isUploading) {
        return "Everything is up to date";
    }
    std::string nothingNew = "Nothing new to get. ";
    std::string switchedOff = "Saving to account is off";
    if (!settings.isDownloading) {
        nothingNew = "Nothing new to save. ";
        switchedOff = "Getting from account is off";
    }
    if (hasTransferred) {
        return switchedOff;
    }
    return nothingNew + switchedOff;
}

}

void SongSync::run(const std::string& token, const SyncSettings& settings, SyncResult& result, const CancellationToken& cancellation,
                   const SyncProgress& reportStep) {
    if (!settings.isDownloading && !settings.isUploading) {
        return;
    }
    readJournal();
    const std::vector<AccountSong> songs = site.songs(token, cancellation);
    if (settings.isDownloading) {
        downloadSongs(token, songs, result, cancellation, reportStep);
    }
    if (settings.isUploading) {
        uploadSongs(token, result, cancellation, reportStep);
    }
}

void SongSync::readJournal() {
    journal.clear();
    std::ifstream file(folders.journal);
    for (std::string line; std::getline(file, line);) {
        journal.insert(line);
    }
}

void SongSync::record(const std::string& entry) {
    if (journal.insert(entry).second) {
        std::ofstream(folders.journal, std::ios::app) << entry << '\n';
    }
}

bool SongSync::isOnHeadset(const AccountSong& song) const {
    return std::ranges::any_of(findSongs(folders.songs), [&](const std::filesystem::path& file) {
        return sizeOf(file) == song.bytes && hashOf(readFile(file)) == song.sha256;
    });
}

// Files whose names begin with a dot count as no song until they are complete.
void SongSync::saveSong(const AccountSong& song, const std::vector<std::byte>& content) const {
    std::filesystem::create_directories(folders.downloads);
    const std::filesystem::path unfinished = folders.downloads / ".download";
    std::ofstream file(unfinished, std::ios::binary);
    file.write(reinterpret_cast<const char*>(content.data()), static_cast<std::streamsize>(content.size()));
    file.close();
    if (!file) {
        std::filesystem::remove(unfinished);
        throw UserError("A song could not be saved. Is there storage left?");
    }
    std::filesystem::rename(unfinished, freePath(folders.downloads, song));
}

void SongSync::downloadSongs(const std::string& token, const std::vector<AccountSong>& songs, SyncResult& result,
                             const CancellationToken& cancellation, const SyncProgress& reportStep) {
    for (const AccountSong& song : songs) {
        cancellation.throwIfCancelled();
        if (isKnown(songEntry(song.sha256))) {
            continue;
        }
        if (isOnHeadset(song)) {
            record(songEntry(song.sha256));
            continue;
        }
        reportStep("Getting " + song.name);
        // A blocked song is asked for again next time: the block may be lifted.
        const std::optional<std::vector<std::byte>> content = site.download(token, song, cancellation);
        if (!content) {
            continue;
        }
        saveSong(song, *content);
        record(songEntry(song.sha256));
        result.downloaded++;
    }
}

void SongSync::uploadSongs(const std::string& token, SyncResult& result, const CancellationToken& cancellation,
                           const SyncProgress& reportStep) {
    for (const std::filesystem::path& file : findSongs(folders.songs)) {
        cancellation.throwIfCancelled();
        if (!uploadSong(token, file, result, cancellation, reportStep)) {
            result.isAccountFull = true;
            return;
        }
    }
}

bool SongSync::uploadSong(const std::string& token, const std::filesystem::path& file, SyncResult& result,
                          const CancellationToken& cancellation, const SyncProgress& reportStep) {
    const std::uintmax_t bytes = sizeOf(file);
    const std::string entry = fileEntry(file, bytes);
    if (bytes == 0 || bytes > maxAccountSongBytes || isKnown(entry)) {
        return true;
    }
    std::string content = readFile(file);
    const std::string hash = hashOf(content);
    if (isKnown(songEntry(hash))) {
        record(entry);
        return true;
    }
    reportStep("Saving " + utf8Text(file.stem()));
    const UploadResult upload = site.upload(token, utf8Text(file.filename()), std::move(content), cancellation);
    if (upload == UploadResult::AccountIsFull) {
        return false;
    }
    if (upload == UploadResult::Saved) {
        record(songEntry(hash));
        result.uploaded++;
    }
    record(entry);
    return true;
}

std::string syncText(const SyncResult& result, const SyncSettings& settings) {
    const std::string transfers =
        transferText("Got", result.downloaded, result.levelsDownloaded) + transferText("Saved", result.uploaded, result.levelsUploaded);
    std::string failures;
    if (result.levelsFailed > 0) {
        failures = counted(result.levelsFailed, "level") + " could not be transferred. ";
    }
    if (result.isAccountFull) {
        return transfers + failures + "Your account is full";
    }
    if (!failures.empty()) {
        return transfers + failures + "Trying again later";
    }
    return transfers + stateText(settings, !transfers.empty());
}

}
