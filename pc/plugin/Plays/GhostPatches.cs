using HarmonyLib;

namespace AutoChart.Plays;

// Where a level that may be raced begins and moves on.
internal static class GhostPatches
{
    public static GhostStage? Stage { get; set; }

    [HarmonyPatch(typeof(GameplayCoreInstaller), nameof(GameplayCoreInstaller.InstallBindings))]
    private static class LevelPreparation
    {
        private static void Prefix(GameplayCoreInstaller __instance)
        {
            Stage?.Prepare(__instance._sceneSetupData);
        }
    }

    [HarmonyPatch(typeof(AudioTimeSyncController), nameof(AudioTimeSyncController.StartSong))]
    private static class LevelStart
    {
        private static void Postfix(AudioTimeSyncController __instance)
        {
            Stage?.Start(__instance);
        }
    }

    [HarmonyPatch(typeof(SaberManager), "Update")]
    private static class SaberMovement
    {
        private static void Postfix()
        {
            Stage?.Follow();
        }
    }
}
