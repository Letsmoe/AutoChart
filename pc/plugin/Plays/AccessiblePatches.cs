using AutoChart.Game;
using AutoChart.Logic;
using HarmonyLib;
using SiraUtil.Submissions;
using Zenject;

namespace AutoChart.Plays;

// Where levels start, and where the game would save the score of a changed one.
internal static class AccessiblePatches
{
    public static AccessibleLevel? Level { get; set; }

    [HarmonyPatch(typeof(MenuTransitionsHelper), nameof(MenuTransitionsHelper.StartStandardLevel))]
    private static class StandardLevel
    {
        private static void Prefix(in BeatmapKey beatmapKey)
        {
            Level?.Begin(in beatmapKey);
        }
    }

    [HarmonyPatch(typeof(MenuTransitionsHelper), nameof(MenuTransitionsHelper.StartMissionLevel))]
    private static class MissionLevel
    {
        private static void Prefix()
        {
            Level?.Runs.BeginUnchanged();
        }
    }

    [HarmonyPatch(typeof(MenuTransitionsHelper), nameof(MenuTransitionsHelper.StartMultiplayerLevel))]
    private static class MultiplayerLevel
    {
        private static void Prefix()
        {
            Level?.Runs.BeginUnchanged();
        }
    }

    [HarmonyPatch(typeof(MenuTransitionsHelper), nameof(MenuTransitionsHelper.StartTutorial))]
    private static class Tutorial
    {
        private static void Prefix()
        {
            Level?.Runs.BeginUnchanged();
        }
    }

    [HarmonyPatch(typeof(GameplayCoreInstaller), nameof(GameplayCoreInstaller.InstallBindings))]
    private static class LevelPreparation
    {
        private static void Prefix(GameplayCoreInstaller __instance)
        {
            Level?.Change(__instance._sceneSetupData);
        }
    }

    // The game itself hides the other saber in levels for one saber.
    [HarmonyPatch(typeof(SaberManager), nameof(SaberManager.RefreshSabers))]
    private static class ShownSabers
    {
        private static void Prefix(ref SaberManager.InitData? ____initData)
        {
            if (____initData != null && Level?.OnlySaber is SaberType saber)
            {
                ____initData = new SaberManager.InitData(true, saber);
            }
        }
    }

    [HarmonyPatch(typeof(AudioTimeSyncController), nameof(AudioTimeSyncController.StartSong))]
    private static class LevelStart
    {
        private static void Postfix(AudioTimeSyncController __instance)
        {
            Level?.ShowSign(__instance.transform);
        }
    }

    // The game shows the results of a practice run, but keeps no score of it.
    [HarmonyPatch(typeof(SoloFreePlayFlowCoordinator), "ProcessLevelCompletionResultsAfterLevelDidFinish")]
    private static class SoloResults
    {
        private static void Prefix(ref bool practice)
        {
            practice |= Level?.Runs.IsRunChanged == true;
        }
    }

    [HarmonyPatch(typeof(PartyFreePlayFlowCoordinator), "ProcessLevelCompletionResultsAfterLevelDidFinish")]
    private static class PartyResults
    {
        private static void Prefix(ref bool practice)
        {
            practice |= Level?.Runs.IsRunChanged == true;
        }
    }
}

// Tells leaderboard mods that the score of a changed level does not count. SiraUtil also says so below the results.
internal sealed class ScoreGuard : IInitializable
{
    private readonly AccessibleRuns runs;
    private readonly Submission submission;

    public ScoreGuard(ModServices services, Submission submission)
    {
        runs = services.Accessible;
        this.submission = submission;
    }

    public void Initialize()
    {
        if (runs.IsRunChanged)
        {
            submission.DisableScoreSubmission("AutoChart", AccessibleRuns.NotCountedText);
        }
    }
}
