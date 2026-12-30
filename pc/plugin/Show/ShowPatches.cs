using HarmonyLib;

namespace AutoChart.Show;

// Where the game calls in while it plays a level.
internal static class ShowPatches
{
    private static LevelDecoration? decoration;

    public static LevelDecoration? Decoration
    {
        set => decoration = value;
    }

    [HarmonyPatch(typeof(GameplayCoreInstaller), nameof(GameplayCoreInstaller.InstallBindings))]
    private static class LevelInstallation
    {
        private static void Prefix(GameplayCoreInstaller __instance)
        {
            decoration?.Guard("read the level's light show",
                () => decoration.PrepareLevel(__instance._sceneSetupData, __instance.Container));
        }
    }

    [HarmonyPatch(typeof(AudioTimeSyncController), nameof(AudioTimeSyncController.StartSong))]
    private static class SongStart
    {
        private static void Prefix(AudioTimeSyncController __instance, float startTimeOffset)
        {
            decoration?.Guard("show the level's light show", () => decoration.StartSong(__instance.transform, startTimeOffset));
        }
    }

    [HarmonyPatch(typeof(AudioTimeSyncController), nameof(AudioTimeSyncController.Update))]
    private static class SongUpdate
    {
        private static void Postfix(AudioTimeSyncController __instance)
        {
            decoration?.Update(__instance.songTime);
        }
    }

    [HarmonyPatch(typeof(AudioTimeSyncController), nameof(AudioTimeSyncController.OnDestroy))]
    private static class SongEnd
    {
        private static void Prefix()
        {
            decoration?.EndShow();
        }
    }

    [HarmonyPatch(typeof(LightWithIdManager), nameof(LightWithIdManager.LateUpdate))]
    private static class LightsUpdate
    {
        private static void Prefix(LightWithIdManager __instance)
        {
            decoration?.Light(__instance);
        }
    }

    [HarmonyPatch(typeof(TrackLaneRingsManager), nameof(TrackLaneRingsManager.LateUpdate))]
    private static class RingsUpdate
    {
        private static void Postfix()
        {
            decoration?.FollowRings();
        }
    }

    [HarmonyPatch(typeof(ParametricBoxController), nameof(ParametricBoxController.Refresh))]
    private static class BoxRefresh
    {
        private static void Postfix(ParametricBoxController __instance)
        {
            decoration?.FollowBox(__instance);
        }
    }
}
