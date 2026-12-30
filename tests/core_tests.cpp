#include "testing.hpp"

#include "autochart/audio.hpp"
#include "autochart/density.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/onset_selection.hpp"
#include "autochart/playability.hpp"
#include "autochart/resampler.hpp"
#include "autochart/tempo.hpp"
#include "autochart/tokens.hpp"
#include "autochart/weighted_draw.hpp"
#include "model/manifest.hpp"
#include "model/note_sampler.hpp"
#include "model/song_features.hpp"

#include <cmath>
#include <numbers>

using namespace autochart;

namespace {

std::vector<float> sine(int sampleRate, double hertz, double seconds) {
    std::vector<float> samples(static_cast<std::size_t>(sampleRate * seconds));
    for (std::size_t index = 0; index < samples.size(); index++) {
        samples[index] = static_cast<float>(std::sin(2 * std::numbers::pi * hertz * index / sampleRate));
    }
    return samples;
}

OnsetPeakSpec peakSpec() {
    return OnsetPeakSpec{.threshold = 0.75f, .floor = 0.5f, .minGapFrames = 5, .minDensityShare = 0.5, .maxDensityShare = 1.5};
}

InstantSelection onePerSecond() {
    return InstantSelection{.instantsPerSecond = 1,
                            .minSpacingFrames = 50,
                            .firstFrame = 0,
                            .endFrame = 800,
                            .previousFrame = std::nullopt,
                            .framesPerSecond = 100};
}

TokenSpec tokenSpec() {
    return readManifest("models/beat-saber/manifest.json").tokens;
}

PlayabilityLimits limits() {
    return PlayabilityLimits{
        .resetFreeSeconds = 0.75, .maxTurnDegrees = 90, .maxCellsPerSecond = 10, .minSecondsBetweenCuts = 0.15, .maxCutsPerSecond = 4};
}

// Scores that make one note of one hand by far the likeliest, and every other choice equal.
std::vector<float> scoresFavouring(Hand hand, const Note& note) {
    std::vector<float> scores(218, 0);
    scores[static_cast<std::size_t>(hand) * 109 + 1 + noteIndex(note)] = 50;
    return scores;
}

}

TEST(drawsAreTheSameOnEveryPlatform) {
    std::mt19937 random(7);
    std::vector<std::size_t> drawn;
    for (int draw = 0; draw < 12; draw++) {
        drawn.push_back(weightedDraw({1, 2, 3, 4, 5, 6, 7, 8}, random));
    }
    CHECK((drawn == std::vector<std::size_t>{3, 4, 7, 5, 4, 3, 2, 5, 0, 5, 7, 4}));

    std::mt19937 withSingleWeight(7);
    CHECK(weightedDraw({3}, withSingleWeight) == 0);
    CHECK(weightedDraw({1, 2, 3, 4, 5, 6, 7, 8}, withSingleWeight) == 4);
}

TEST(theStrongestPeaksComeInTimeOrder) {
    const std::vector<OnsetPeak> peaks{{10, 0.3f}, {20, 0.9f}, {30, 0.2f}, {40, 0.5f}};
    CHECK((strongestFrames(peaks, 3) == std::vector<int>{10, 20, 40}));
    CHECK(strongestFrames(peaks, 9).size() == 4);
}

TEST(resamplingKeepsASineInPlace) {
    const std::vector<float> resampled = Resampler(44100, 24000).resample(sine(44100, 440, 1), CancellationToken());
    const std::vector<float> expected = sine(24000, 440, 1);
    CHECK(resampled.size() == expected.size());
    for (std::size_t index = 100; index < expected.size() - 100; index++) {
        CHECK(std::abs(resampled[index] - expected[index]) < 0.01);
    }
}

TEST(resamplingStopsWhenCancelled) {
    CancellationToken cancellation;
    cancellation.cancel();
    CHECK_THROWS(Resampler(44100, 24000).resample(sine(44100, 440, 1), cancellation), GenerationCancelled);
}

TEST(stereoSourcesKeepTheirChannelsForTheModel) {
    StereoAudio audio{.sampleRate = 8, .channelCount = 2, .left = {}, .right = {}};
    const std::vector<float> samples{1, 0, 9, 0.5f, 0.25f, 9};
    appendInterleaved(audio, samples, 3);
    const StereoAudio heard = trainingAudio(audio, 8, CancellationToken());
    CHECK((heard.left == std::vector<float>{1, 0.5f}));
    CHECK((heard.right == std::vector<float>{0, 0.25f}));
}

TEST(monoSourcesAreSplitOverBothChannels) {
    StereoAudio audio{.sampleRate = 8, .channelCount = 1, .left = {}, .right = {}};
    const std::vector<float> samples{0.25f, 0.5f};
    appendInterleaved(audio, samples, 1);
    const StereoAudio heard = trainingAudio(audio, 8, CancellationToken());
    CHECK(heard.right == heard.left);
    CHECK(std::abs(heard.left[1] - 0.5f / std::sqrt(2.0f)) < 1e-6);
}

TEST(framesOutsideTheSongAreSilentAndCentred) {
    const SongFeatures features{.values = {1, 2, 3, 4, 5, 6}, .frameCount = 2, .melBands = 2, .balanceBands = 1, .silentMel = -9};
    CHECK((features.span(-1, 4) == std::vector<float>{-9, -9, 0, 1, 2, 3, 4, 5, 6, -9, -9, 0}));
}

TEST(rawPcmOfEveryWidthBecomesTheSameSamples) {
    const std::vector<std::pair<PcmEncoding, std::vector<int>>> halfAndMinusOne{
        {PcmEncoding::Int8, {192, 0}},
        {PcmEncoding::Int16, {0x00, 0x40, 0x00, 0x80}},
        {PcmEncoding::Int24, {0x00, 0x00, 0x40, 0x00, 0x00, 0x80}},
        {PcmEncoding::Int32, {0, 0, 0, 0x40, 0, 0, 0, 0x80}},
        {PcmEncoding::Float, {0, 0, 0, 0x3F, 0, 0, 0x80, 0xBF}},
    };
    for (const auto& [encoding, values] : halfAndMinusOne) {
        std::vector<std::byte> bytes;
        for (int value : values) {
            bytes.push_back(static_cast<std::byte>(value));
        }
        StereoAudio audio;
        CHECK(appendPcm(audio, bytes, encoding, 2));
        CHECK(audio.left == std::vector<float>{0.5f});
        CHECK(audio.right == std::vector<float>{-1.0f});
    }
    StereoAudio audio;
    CHECK(!appendPcm(audio, {}, static_cast<PcmEncoding>(99), 2));
}

TEST(densitiesFindTheirDifficulty) {
    const Manifest manifest = readManifest("models/beat-saber/manifest.json");
    for (Difficulty difficulty : allDifficulties) {
        const DifficultySpec& own = manifest.difficulties[static_cast<std::size_t>(difficulty)];
        const DifficultySpec same = chartSpec(manifest, difficulty, usualDensity(difficulty));
        CHECK(usualDensity(difficulty) == own.instantsPerSecond && nearestDifficulty(own.instantsPerSecond) == difficulty);
        CHECK(same.difficulty == difficulty && same.minSpacingFrames == own.minSpacingFrames);
        CHECK(same.playability.maxCutsPerSecond == own.playability.maxCutsPerSecond);
        CHECK(noteJumpSpeedAt(usualDensity(difficulty)) == noteJumpSpeed(difficulty));
        CHECK(difficultyAtStep(nearestStep(usualDensity(difficulty), 0.5), 0.5) == difficulty);
    }
    CHECK(!difficultyAtStep(2.5, 0.5) && !difficultyAtStep(4.5, 0.5) && !difficultyAtStep(1, 0.5));
    CHECK(nearestDifficulty(maxDensity) == Difficulty::ExpertPlus && densityText(4.5) == "4.5/s");
}

TEST(everyStepOfDensityHasSettings) {
    for (double density = minDensity; density <= maxDensity; density += densityStep) {
        const LevelSettings settings = settingsAtStep({.stage = Stage::Origins}, density);
        CHECK(densityStepOf(settings) == density && settings.stage == Stage::Origins);
    }
    CHECK(settingsAtStep({.instantsPerSecond = 9}, 3) == LevelSettings{.difficulty = Difficulty::Hard});
    CHECK(settingsAtStep({}, 8).difficulty == Difficulty::ExpertPlus && settingsAtStep({}, 8).instantsPerSecond == 8);
}

TEST(denserChartsGetLooserLimits) {
    const Manifest manifest = readManifest("models/beat-saber/manifest.json");
    DifficultySpec previous = chartSpec(manifest, Difficulty::Easy, minDensity);
    for (double density = minDensity; density <= maxDensity; density += 0.5) {
        const DifficultySpec spec = chartSpec(manifest, Difficulty::Easy, density);
        CHECK(spec.instantsPerSecond == density && spec.difficulty == nearestDifficulty(density));
        CHECK(spec.minSpacingFrames <= previous.minSpacingFrames && spec.minSpacingFrames >= manifest.onsetPeaks.minGapFrames);
        CHECK(spec.playability.minSecondsBetweenCuts <= previous.playability.minSecondsBetweenCuts);
        CHECK(spec.playability.maxCutsPerSecond >= previous.playability.maxCutsPerSecond);
        previous = spec;
    }
    CHECK(chartSpec(manifest, Difficulty::Easy, 50).instantsPerSecond == maxDensity);
}

TEST(noteIndexMatchesTheDesign) {
    CHECK(noteIndex({.column = 0, .row = 0, .direction = 0}) == 0);
    CHECK(noteIndex({.column = 3, .row = 2, .direction = 8}) == 107);
    for (int index = 0; index < 108; index++) {
        CHECK(noteIndex(noteFromIndex(index)) == index);
    }
}

TEST(tokenRangesMatchTheDesign) {
    const TokenSpec spec = tokenSpec();
    CHECK(spec.difficultyBase + 4 == 7);
    CHECK(spec.pastTimeBase + 799 == 807 && spec.timeBase + 799 == 1607);
    CHECK(handToken(spec, Hand::Left, std::nullopt) == 1608 && handToken(spec, Hand::Left, Note{3, 2, Any}) == 1716);
    CHECK(handToken(spec, Hand::Right, std::nullopt) == 1717 && handToken(spec, Hand::Right, Note{3, 2, Any}) == 1825);
    CHECK(spec.vocabularySize == 1826);
}

TEST(promptsHoldThePreviousWindowOnly) {
    const TokenSpec spec = tokenSpec();
    const std::vector<Instant> instants{{.frame = 799, .left = Note{}, .right = std::nullopt},
                                        {.frame = 805, .left = std::nullopt, .right = Note{3, 2, Any}},
                                        {.frame = 1600, .left = Note{}, .right = std::nullopt}};
    const std::vector<int> expected{spec.bos, spec.difficultyBase + 2, spec.pastTimeBase + 5, spec.leftNone, 1825, spec.sep};
    CHECK(promptTokens(spec, instants, 1600, Difficulty::Hard, 512) == expected);
}

TEST(promptsDropTheOldestContextFirst) {
    const TokenSpec spec = tokenSpec();
    const std::vector<Instant> instants{{.frame = 10, .left = Note{}, .right = std::nullopt},
                                        {.frame = 20, .left = Note{}, .right = std::nullopt}};
    const std::vector<int> full = promptTokens(spec, instants, 800, Difficulty::Expert, 512);
    CHECK(full.size() == 9 && full[0] == spec.bos && full[1] == 6 && full[2] == spec.pastTimeBase + 10);
    const std::vector<int> trimmed = promptTokens(spec, instants, 800, Difficulty::Expert, 6);
    CHECK(trimmed.size() == 6 && trimmed[2] == spec.pastTimeBase + 20);
}

TEST(onsetPeaksKeepTheStrongestOfNearNeighbours) {
    std::vector<float> probabilities(100, 0);
    probabilities[20] = 0.8f;
    probabilities[23] = 0.9f;
    probabilities[50] = 0.6f;
    probabilities[51] = 0.6f;
    probabilities[90] = 0.99f;
    const std::vector<OnsetPeak> peaks = onsetPeaks(probabilities, {.marginFrames = 10, .windowFrames = 70}, peakSpec());
    CHECK(peaks.size() == 2);
    CHECK(peaks[0].frame == 13 && peaks[1].frame == 40);
}

TEST(instantSelectionObeysDensityAndSpacing) {
    std::vector<OnsetPeak> peaks;
    for (int frame = 0; frame < 800; frame += 10) {
        peaks.push_back({frame, 0.9f});
    }
    InstantSelection selection = onePerSecond();
    selection.previousFrame = -10;
    const std::vector<int> frames = selectInstantFrames(peaks, selection, peakSpec());
    CHECK(frames.size() <= 12);
    CHECK(frames.front() >= 40);
    for (std::size_t index = 1; index < frames.size(); index++) {
        CHECK(frames[index] - frames[index - 1] >= 50);
    }
}

TEST(weakPeaksOnlyFillUpToTheMinimum) {
    std::vector<OnsetPeak> peaks;
    for (int frame = 0; frame < 800; frame += 100) {
        peaks.push_back({frame, 0.6f});
    }
    CHECK(selectInstantFrames(peaks, onePerSecond(), peakSpec()).size() == 4);
}

TEST(instantsStayInsideTheUsablePartOfTheWindow) {
    InstantSelection selection = onePerSecond();
    selection.firstFrame = 150;
    selection.endFrame = 400;
    const std::vector<OnsetPeak> peaks{{100, 0.99f}, {200, 0.9f}, {300, 0.9f}, {400, 0.99f}};
    CHECK((selectInstantFrames(peaks, selection, peakSpec()) == std::vector<int>{200, 300}));
    selection.firstFrame = 900;
    CHECK(selectInstantFrames(peaks, selection, peakSpec()).empty());
}

TEST(maskRejectsAResetUntilEnoughTimeHasPassed) {
    PlayabilityMask mask(limits());
    mask.record(Hand::Left, {1, 0, Down}, 1.0);
    CHECK(!mask.allows(Hand::Left, {1, 0, Down}, 1.3, std::nullopt));
    CHECK(mask.allows(Hand::Left, {1, 0, Up}, 1.3, std::nullopt));
    CHECK(mask.allows(Hand::Left, {1, 0, Left}, 1.3, std::nullopt));
    CHECK(mask.allows(Hand::Left, {1, 0, Any}, 1.3, std::nullopt));
    CHECK(mask.allows(Hand::Left, {1, 0, Down}, 1.8, std::nullopt));
}

TEST(maskTreatsADotAsCutInReverse) {
    PlayabilityMask mask(limits());
    mask.record(Hand::Left, {1, 0, Down}, 1.0);
    mask.record(Hand::Left, {1, 0, Any}, 1.2);
    CHECK(mask.allows(Hand::Left, {1, 0, Down}, 1.4, std::nullopt));
    CHECK(!mask.allows(Hand::Left, {1, 0, Up}, 1.4, std::nullopt));
}

TEST(anyCutMayFollowAFirstDot) {
    PlayabilityMask mask(limits());
    mask.record(Hand::Left, {1, 0, Any}, 1.0);
    CHECK(mask.allows(Hand::Left, {1, 0, Down}, 1.2, std::nullopt));
    CHECK(mask.allows(Hand::Left, {1, 0, Up}, 1.2, std::nullopt));
}

TEST(maskRejectsFastMovesAndClashes) {
    PlayabilityMask mask(limits());
    mask.record(Hand::Left, {0, 0, Down}, 1.0);
    CHECK(!mask.allows(Hand::Left, {3, 2, Up}, 1.2, std::nullopt));
    CHECK(mask.allows(Hand::Left, {3, 2, Up}, 2.0, std::nullopt));
    CHECK(!mask.allows(Hand::Right, {1, 0, Up}, 2.0, Note{1, 0, Up}));
    CHECK(!mask.allows(Hand::Right, {0, 0, Up}, 2.0, Note{1, 0, Up}));
    CHECK(mask.allows(Hand::Right, {1, 2, Up}, 2.0, Note{1, 0, Up}));
}

TEST(aHandNeedsTimeBetweenCuts) {
    PlayabilityMask mask(limits());
    CHECK(mask.isReady(Hand::Left, 0));
    mask.record(Hand::Left, {1, 0, Down}, 1.13);
    CHECK(!mask.isReady(Hand::Left, 1.27));
    CHECK(!mask.allows(Hand::Left, {1, 0, Any}, 1.27, std::nullopt));
    CHECK(mask.isReady(Hand::Left, 1.28));
    CHECK(mask.isReady(Hand::Right, 1.13));
}

TEST(aHandCutsOnlySoOftenInASecond) {
    PlayabilityMask mask(limits());
    for (double seconds : {1.0, 1.2, 1.4, 1.6}) {
        CHECK(mask.isReady(Hand::Left, seconds));
        mask.record(Hand::Left, {1, 0, Any}, seconds);
    }
    CHECK(!mask.isReady(Hand::Left, 1.8));
    CHECK(mask.isReady(Hand::Left, 2.0));
}

TEST(fallbackIsAFreeDotNoteNearTheHand) {
    PlayabilityMask mask(limits());
    mask.record(Hand::Left, {0, 2, Down}, 1.0);
    CHECK((mask.fallbackNote(Hand::Left, 2.0, std::nullopt) == Note{0, 2, Any}));
    CHECK((mask.fallbackNote(Hand::Left, 2.0, Note{0, 2, Any}) != Note{0, 2, Any}));
}

TEST(noNoteHidesBehindOneOfTheOtherHand) {
    PlayabilityMask mask(limits());
    mask.record(Hand::Left, {2, 0, Down}, 1.0);
    CHECK(!mask.allows(Hand::Right, {2, 0, Down}, 1.12, std::nullopt));
    CHECK(mask.allows(Hand::Right, {3, 0, Down}, 1.12, std::nullopt));
    CHECK(mask.allows(Hand::Right, {2, 0, Down}, 1.2, std::nullopt));
    CHECK((mask.fallbackNote(Hand::Right, 1.12, std::nullopt) != Note{2, 0, Any}));
}

TEST(fixedTempoKeepsTimes) {
    const TimingFit fit = FixedTempoFitter(90).fit({{.frame = 200, .left = {}, .right = {}}}, {}, 100);
    CHECK(fit.beatsPerMinute == 90 && std::abs(fit.instantBeats[0] - 3.0) < 1e-9);
}

TEST(snappingOnlyMovesNearbyTimes) {
    const BeatGrid grid{.beatsPerMinute = 120, .firstBeatSeconds = 0.1};
    CHECK(std::abs(snapToBeat(0.61, grid) - 0.6) < 1e-9);
    CHECK(std::abs(snapToBeat(0.27, grid) - (0.1 + 0.5 / 3)) < 1e-9);
    CHECK(snapToBeat(0.645, grid) == 0.645);
}

TEST(peakRefinementLeansTowardTheLargerNeighbour) {
    CHECK(refinePeakFrame({0, 0.5f, 1, 0.5f, 0}, 2) == 2);
    CHECK(refinePeakFrame({0, 0.5f, 1, 0.9f, 0}, 2) > 2);
}

TEST(eachHandGetsItsLikeliestNote) {
    const PlayabilityMask mask(limits());
    for (Hand hand : {Hand::Left, Hand::Right}) {
        const std::vector<float> scores = scoresFavouring(hand, {2, 1, UpLeft});
        const HandChoice choice{.hand = hand, .timeSeconds = 1};
        CHECK((NoteSampler({.temperature = 0}, 1).sample(scores, choice, mask) == Note{2, 1, UpLeft}));
        CHECK((NoteSampler({.temperature = 0.8}, 1).sample(scores, choice, mask) == Note{2, 1, UpLeft}));
    }
}

TEST(unplayableNotesAreNeverSampled) {
    PlayabilityMask mask(limits());
    mask.record(Hand::Left, {1, 0, Down}, 1.0);
    const std::vector<float> scores = scoresFavouring(Hand::Left, {1, 0, Down});
    NoteSampler sampler({.temperature = 0.8}, 1);
    for (int draw = 0; draw < 200; draw++) {
        const std::optional<Note> note = sampler.sample(scores, {.hand = Hand::Left, .timeSeconds = 1.3, .mayRest = false}, mask);
        CHECK(note && mask.allows(Hand::Left, *note, 1.3, std::nullopt));
    }
}

TEST(dotsStayBelowTheirShare) {
    const PlayabilityMask mask(limits());
    const std::vector<float> scores = scoresFavouring(Hand::Left, {1, 0, Any});
    NoteSampler sampler({.temperature = 1, .maxDotShare = 0.15}, 1);
    int dotCount = 0;
    for (int draw = 0; draw < 200; draw++) {
        const std::optional<Note> note = sampler.sample(scores, {.hand = Hand::Left, .timeSeconds = 1, .mayRest = false}, mask);
        dotCount += note->direction == Any;
    }
    CHECK(dotCount >= 28 && dotCount <= 33);
}

TEST(notesLeanTowardsTheExamples) {
    const PlayabilityMask mask(limits());
    const std::vector<float> undecided(218, 0);
    const std::vector<Instant> examples(50, Instant{.frame = 0, .left = Note{0, 2, Up}, .right = std::nullopt});
    const auto countOf = [&](const NoteStyle& style) {
        NoteSampler sampler({.temperature = 1}, 1, style);
        int count = 0;
        for (int draw = 0; draw < 400; draw++) {
            count += sampler.sample(undecided, {.hand = Hand::Left, .timeSeconds = 1}, mask) == Note{0, 2, Up};
        }
        return count;
    };
    CHECK(countOf(NoteStyle()) < 15);
    CHECK(countOf(NoteStyle(examples)) > 25);
    CHECK(NoteStyle().lean(Hand::Left, Note{0, 2, Up}) == 0);
}

TEST(aHandOnlyRestsWhenItMay) {
    const PlayabilityMask mask(limits());
    std::vector<float> scores(218, 0);
    scores[109] = 50;
    CHECK(!NoteSampler({.temperature = 0}, 1).sample(scores, {.hand = Hand::Right, .timeSeconds = 1}, mask));
    CHECK(NoteSampler({.temperature = 0}, 1).sample(scores, {.hand = Hand::Right, .timeSeconds = 1, .mayRest = false}, mask));
}

TEST(fileNamesLoseForbiddenCharactersAndKeepWholeLetters) {
    CHECK(sanitizedFileName("a/b:c?*\n") == "abc");
    CHECK(sanitizedFileName("///") == "song");
    std::string longName(59, 'a');
    CHECK(sanitizedFileName(longName + "\xc3\xa9") == longName);
}
