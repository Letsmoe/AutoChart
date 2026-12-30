using HarmonyLib;

namespace AutoChart.Plays;

// Where the game tells how a play goes.
internal static class PlayPatches
{
    public static PlayRecorder? Recorder { get; set; }

    [HarmonyPatch(typeof(GameplayCoreInstaller), nameof(GameplayCoreInstaller.InstallBindings))]
    private static class PlayPreparation
    {
        private static void Prefix(GameplayCoreInstaller __instance)
        {
            Recorder?.Prepare(__instance._sceneSetupData);
        }
    }

    [HarmonyPatch(typeof(AudioTimeSyncController), nameof(AudioTimeSyncController.StartSong))]
    private static class PlayStart
    {
        private static void Postfix(AudioTimeSyncController __instance)
        {
            Recorder?.Start(__instance);
        }
    }

    // The game has just read the blades' positions for its own cuts.
    [HarmonyPatch(typeof(SaberManager), nameof(SaberManager.Update))]
    private static class SabersUpdate
    {
        private static void Postfix(SaberManager __instance)
        {
            Recorder?.AddFrame(__instance);
        }
    }

    [HarmonyPatch(typeof(NoteController), nameof(NoteController.SendNoteWasCutEvent))]
    private static class NoteCut
    {
        private static void Prefix(ref NoteCutInfo noteCutInfo)
        {
            Recorder?.AddCut(in noteCutInfo);
        }
    }

    [HarmonyPatch(typeof(ScoreController), nameof(ScoreController.Start))]
    private static class ScoresStart
    {
        private static void Postfix(ScoreController __instance)
        {
            Recorder?.ListenTo(__instance);
        }
    }

    [HarmonyPatch(typeof(ScoreController), nameof(ScoreController.HandlePlayerHeadDidEnterObstacles))]
    private static class WallEntry
    {
        private static void Postfix()
        {
            Recorder?.AddWall();
        }
    }

    [HarmonyPatch(typeof(StandardLevelFinishedController), nameof(StandardLevelFinishedController.StartLevelFinished))]
    private static class LevelFinish
    {
        private static void Prefix(StandardLevelFinishedController __instance)
        {
            Recorder?.BeginFinish(__instance._standardLevelSceneSetupData.gameMode);
        }

        private static void Finalizer()
        {
            Recorder?.EndFinish();
        }
    }

    // The game calls this for every end of a level.
    [HarmonyPatch(typeof(PrepareLevelCompletionResults), nameof(PrepareLevelCompletionResults.FillLevelCompletionResults))]
    private static class ResultsFill
    {
        private static void Postfix(LevelCompletionResults __result)
        {
            Recorder?.End(__result);
        }
    }
}
