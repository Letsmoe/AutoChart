#pragma once

#include "decoration/recommended_saber.hpp"
#include "decoration/saber_file.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace autochart {

struct OwnSaber {
    std::string_view id;
    std::string_view title;
    std::string_view description;
};

// The designs AutoChart brings along.
inline constexpr std::array<OwnSaber, 7> ownSabers{{
    {"classic", "Classic", "A clean beam on a dark metal grip."},
    {"prism", "Prism", "A cut crystal held by four claws."},
    {"twin", "Twin", "Two slim beams that meet at the tip."},
    {"helix", "Helix", "Both colours wound around a bright core."},
    {"katana", "Katana", "A dark blade with a burning edge."},
    {"shards", "Shards", "Floating crystals on a thread of light."},
    {"halo", "Halo", "Rings of light along a needle."},
}};

enum class SaberSource {
    // Beat Saber's own.
    Game,
    // The one the level recommends, else the game's.
    Level,
    Own,
    // Published on the site.
    Site,
};

struct SaberChoice {
    SaberSource source = SaberSource::Game;
    // Empty for Game and Level.
    std::string id;

    bool operator==(const SaberChoice&) const = default;
};

struct SaberColors {
    Triple left{1, 0.18f, 0.49f};
    Triple right{0.18f, 0.84f, 1};

    bool operator==(const SaberColors&) const = default;
};

// The ones sabers have in most levels.
inline constexpr SaberColors usualColors{.left = {0.78f, 0.08f, 0.08f}, .right = {0.16f, 0.56f, 0.82f}};

struct SaberSettings {
    SaberChoice saber;
    // Without a value the sabers have the level's colours.
    std::optional<SaberColors> colors;

    bool operator==(const SaberSettings&) const = default;
};

struct InstalledSaber {
    std::string id;
    std::string title;
    std::string maker;
};

// The downloaded sabers and the player's choice, kept in a folder.
class SaberShelf {
public:
    explicit SaberShelf(std::filesystem::path folder) : folder(std::move(folder)) {}

    // By title.
    std::vector<InstalledSaber> installed() const;
    bool isInstalled(const std::string& id) const;
    // Throws UserError if the file is no saber or cannot be written.
    void install(const InstalledSaber& saber, std::span<const unsigned char> file) const;
    void remove(const std::string& id) const;

    // What to show for a choice, null for the game's saber: also for one that is not there or is damaged.
    std::optional<SaberMesh> mesh(const SaberChoice& choice, const std::optional<RecommendedSaber>& recommended) const;

    // The usual ones if there are none yet or they cannot be read.
    SaberSettings settings() const;
    void setSettings(const SaberSettings& settings) const;

private:
    std::filesystem::path saberFile(const std::string& id) const;
    std::filesystem::path creditFile(const std::string& id) const;

    std::filesystem::path folder;
};

// Letters and digits only: it becomes part of a file's name.
bool isSaberId(std::string_view id);

}
