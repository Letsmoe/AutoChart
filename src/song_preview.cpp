#include "song_preview.hpp"

#include "main.hpp"
#include "media_decoder.hpp"
#include "menu.hpp"

#include "beatsaber-hook/shared/safeptr.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "bsml/shared/Helpers/getters.hpp"
#include "custom-types/shared/delegate.hpp"

#include "GlobalNamespace/LevelCollectionNavigationController.hpp"
#include "GlobalNamespace/LevelCollectionViewController.hpp"
#include "GlobalNamespace/LevelSelectionNavigationController.hpp"
#include "GlobalNamespace/MainFlowCoordinator.hpp"
#include "GlobalNamespace/SoloFreePlayFlowCoordinator.hpp"
#include "GlobalNamespace/SongPreviewPlayer.hpp"
#include "System/Action.hpp"
#include "UnityEngine/AudioClip.hpp"
#include "UnityEngine/Object.hpp"

#include <algorithm>

namespace autochart {
namespace {

constexpr double previewSeconds = 20;
constexpr int channelCount = 2;
// What the game takes off custom songs, whose loudness it does not know.
constexpr float loudnessCorrectionDecibels = -5;

// The one the game's own level list uses.
GlobalNamespace::SongPreviewPlayer* previewPlayer() {
    return BSML::Helpers::GetMainFlowCoordinator()
        ->_soloFreePlayFlowCoordinator->levelSelectionNavigationController->_levelCollectionNavigationController
        ->_levelCollectionViewController->_songPreviewPlayer;
}

void playSamples(const std::vector<float>& samples, int sampleRate) {
    auto data = ArrayW<float>(static_cast<il2cpp_array_size_t>(samples.size()));
    std::copy(samples.begin(), samples.end(), data.begin());
    const int sampleCount = static_cast<int>(samples.size()) / channelCount;
    safe_ptr<UnityEngine::AudioClip*> clip;
    clip = UnityEngine::AudioClip::Create("AutoChartPreview", sampleCount, channelCount, sampleRate, false).ptr();
    clip->SetData(data, 0);

    auto* destroyClip =
        custom_types::MakeDelegate<System::Action*>(std::function<void()>([clip] { UnityEngine::Object::Destroy(clip.ptr()); }));
    const float duration = static_cast<float>(sampleCount) / static_cast<float>(sampleRate);
    previewPlayer()->CrossfadeTo(clip.ptr(), loudnessCorrectionDecibels, 0, duration, destroyClip);
}

}

SongPreview& SongPreview::instance() {
    static SongPreview preview;
    return preview;
}

void SongPreview::play(const std::filesystem::path& song) {
    wanted = song;
    loader.cancel();
    continueLoading();
    stopWithMenu();
}

void SongPreview::stop() {
    wanted.reset();
    loader.cancel();
    // While a level starts the player is switched off, and the menu music must stay off with it.
    if (GlobalNamespace::SongPreviewPlayer* player = previewPlayer(); player->get_isActiveAndEnabled()) {
        player->CrossfadeToDefault();
    }
}

void SongPreview::stopWithMenu() {
    if (stopsWithMenu) {
        return;
    }
    stopsWithMenu = true;
    BSML::MainThreadScheduler::ScheduleUntil([] { return !isMenuOpen(); },
                                             [this] {
                                                 stopsWithMenu = false;
                                                 stop();
                                             });
}

// A preview that still loads calls this again when it ends.
void SongPreview::continueLoading() {
    if (!wanted) {
        return;
    }
    const auto sound = std::make_shared<Sound>();
    loader.start(
        [song = *wanted, sound](const CancellationToken& cancellation, const ProgressCallback&) {
            *sound = load(song, cancellation);
            return std::string();
        },
        [this, song = *wanted, sound](JobOutcome outcome, const std::string& text) { finish(song, *sound, outcome, text); });
}

SongPreview::Sound SongPreview::load(const std::filesystem::path& song, const CancellationToken& cancellation) {
    const StereoAudio audio = MediaDecoder().decodePreview(song, previewSeconds, cancellation);
    return {audio.sampleRate, interleaved(audio)};
}

void SongPreview::finish(const std::filesystem::path& song, const Sound& sound, JobOutcome outcome, const std::string& text) {
    if (!wanted) {
        return;
    }
    if (*wanted != song || outcome == JobOutcome::Cancelled) {
        continueLoading();
        return;
    }
    wanted.reset();
    if (outcome == JobOutcome::Failed) {
        logger.info("No preview of {}: {}", song.string(), text);
    }
    if (outcome == JobOutcome::Succeeded && isMenuOpen()) {
        playSamples(sound.samples, sound.sampleRate);
    }
}

}
