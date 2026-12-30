#include "score_uploads.hpp"

#include "main.hpp"

#include <dlfcn.h>

#include <string>

namespace autochart {
namespace {

using SetScoreSubmission = void (*)(std::string mod, bool isEnabled);

// MetaCore::Game::SetScoreSubmission(std::string, bool) of the mod MetaCoreBS, which BeatLeader and ScoreSaber obey.
constexpr const char* setSubmissionSymbol =
    "_ZN8MetaCore4Game18SetScoreSubmissionENSt6__ndk112basic_stringIcNS1_11char_traitsIcEENS1_9allocatorIcEEEEb";

// Empty without MetaCoreBS: leaderboard mods bring it along, so then there is none to tell.
SetScoreSubmission findSetScoreSubmission() {
    void* library = dlopen("libmetacore-bs.so", RTLD_NOW | RTLD_NOLOAD);
    if (!library) {
        return nullptr;
    }
    const auto found = reinterpret_cast<SetScoreSubmission>(dlsym(library, setSubmissionSymbol));
    if (!found) {
        logger.error("MetaCoreBS is installed, but score uploads cannot be switched off");
    }
    return found;
}

}

void allowScoreUploads(bool isAllowed) {
    static const SetScoreSubmission setScoreSubmission = findSetScoreSubmission();
    if (setScoreSubmission) {
        setScoreSubmission("AutoChart", isAllowed);
    }
}

}
