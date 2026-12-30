#include "autochart/errors.hpp"
#include "autochart/mod_update.hpp"
#include "autochart/path_text.hpp"
#include "zip_reader.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>

namespace autochart {
namespace {

namespace fs = std::filesystem;
using Json = nlohmann::json;
using Bytes = std::span<const std::byte>;

constexpr std::size_t maxFileCount = 256;
constexpr const char* packageManifest = "mod.json";
// The part before the version in the names of the copies' folders.
constexpr const char* packageCopyPrefix = "autochart_v";

struct Replacement {
    fs::path unpackedFile;
    fs::path previousFile;
    fs::path destination;
};

UserError damagedUpdate() {
    return UserError("The update is damaged");
}

UserError couldNotSave() {
    return UserError("Could not save it. Is the storage full?");
}

void writeFile(const fs::path& path, const std::vector<std::byte>& content) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(content.data()), static_cast<std::streamsize>(content.size()));
    output.close();
    if (!output) {
        throw couldNotSave();
    }
}

ArchivedFile fileNamed(const std::vector<ArchivedFile>& files, const std::string& name) {
    const auto found = std::ranges::find(files, name, &ArchivedFile::name);
    if (found == files.end()) {
        throw damagedUpdate();
    }
    return *found;
}

// A path that leads out of the folder throws.
fs::path pathBelow(const fs::path& folder, const fs::path& path) {
    const fs::path relative = path.lexically_normal().lexically_relative(folder.lexically_normal());
    if (relative.empty() || *relative.begin() == ".." || *relative.begin() == ".") {
        throw damagedUpdate();
    }
    return folder / relative;
}

std::vector<Replacement> unpackNewFiles(Bytes archive, const FileDestinations& destinations, const fs::path& workFolder) {
    const std::vector<ArchivedFile> files = listFiles(archive, maxFileCount);
    std::vector<Replacement> replacements;
    for (const auto& [name, destination] : destinations) {
        const std::string number = std::to_string(replacements.size());
        Replacement replacement{
            .unpackedFile = workFolder / "new" / number, .previousFile = workFolder / "previous" / number, .destination = destination};
        writeFile(replacement.unpackedFile, unpacked(archive, fileNamed(files, name)));
        replacements.push_back(std::move(replacement));
    }
    return replacements;
}

void replace(const Replacement& replacement) {
    fs::create_directories(replacement.destination.parent_path());
    if (fs::exists(replacement.destination)) {
        fs::rename(replacement.destination, replacement.previousFile);
    }
    fs::rename(replacement.unpackedFile, replacement.destination);
}

void restore(const Replacement& replacement) {
    std::error_code failure;
    if (fs::exists(replacement.previousFile, failure)) {
        fs::remove(replacement.destination, failure);
        fs::rename(replacement.previousFile, replacement.destination, failure);
        return;
    }
    // It is only gone from here once it took the place of nothing.
    if (!fs::exists(replacement.unpackedFile, failure)) {
        fs::remove(replacement.destination, failure);
    }
}

void replaceAll(const std::vector<Replacement>& replacements, const fs::path& workFolder) {
    fs::create_directories(workFolder / "previous");
    try {
        std::ranges::for_each(replacements, replace);
    } catch (const fs::filesystem_error&) {
        std::ranges::for_each(replacements, restore);
        throw;
    }
}

void addFiles(FileDestinations& destinations, const Json& names, const fs::path& folder) {
    for (const Json& name : names) {
        const std::string file = name.get<std::string>();
        destinations[file] = pathBelow(folder, folder / utf8Path(file));
    }
}

FileDestinations destinationsIn(const Json& manifest, const fs::path& modDataFolder) {
    const fs::path loaderFolder = modDataFolder / "Modloader";
    FileDestinations destinations;
    addFiles(destinations, manifest.at("modFiles"), loaderFolder / "early_mods");
    addFiles(destinations, manifest.at("lateModFiles"), loaderFolder / "mods");
    addFiles(destinations, manifest.at("libraryFiles"), loaderFolder / "libs");
    for (const Json& copy : manifest.at("fileCopies")) {
        destinations[copy.at("name").get<std::string>()] = pathBelow(modDataFolder, utf8Path(copy.at("destination").get<std::string>()));
    }
    return destinations;
}

std::vector<fs::path> packageCopies(const fs::path& packageFolder) {
    std::vector<fs::path> copies;
    std::error_code failure;
    for (const fs::directory_entry& entry : fs::directory_iterator(packageFolder, failure)) {
        if (utf8Text(entry.path().filename()).starts_with(packageCopyPrefix)) {
            copies.push_back(entry.path());
        }
    }
    return copies;
}

}

void replaceFiles(Bytes archive, const FileDestinations& destinations, const fs::path& workFolder) {
    try {
        fs::remove_all(workFolder);
        replaceAll(unpackNewFiles(archive, destinations, workFolder), workFolder);
    } catch (const fs::filesystem_error&) {
        throw couldNotSave();
    }
    std::error_code failure;
    fs::remove_all(workFolder, failure);
}

FileDestinations destinationsBelow(Bytes archive, const fs::path& folder) {
    FileDestinations destinations;
    for (const ArchivedFile& file : listFiles(archive, maxFileCount)) {
        destinations[file.name] = pathBelow(folder, folder / utf8Path(file.name));
    }
    return destinations;
}

FileDestinations questDestinations(Bytes package, const fs::path& modDataFolder) {
    const std::vector<std::byte> manifest = unpacked(package, fileNamed(listFiles(package, maxFileCount), packageManifest));
    const char* text = reinterpret_cast<const char*>(manifest.data());
    try {
        return destinationsIn(Json::parse(text, text + manifest.size()), modDataFolder);
    } catch (const Json::exception&) {
        throw damagedUpdate();
    }
}

void refreshPackageCopy(Bytes package, const ModUpdate& update, const fs::path& packageFolder, const fs::path& workFolder) {
    const std::vector<fs::path> outdated = packageCopies(packageFolder);
    if (outdated.empty()) {
        return;
    }
    const fs::path copy = packageFolder / (packageCopyPrefix + update.version);
    replaceFiles(package, destinationsBelow(package, copy), workFolder);
    std::error_code failure;
    for (const fs::path& folder : outdated) {
        if (folder != copy) {
            fs::remove_all(folder, failure);
        }
    }
}

}
