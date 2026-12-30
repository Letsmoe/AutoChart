using System;
using System.Reflection;
using HarmonyLib;
using IPA.Logging;

namespace AutoChart.Game;

// Changes methods of the game. They stay changed until it is closed.
internal static class GamePatches
{
    // Takes the class whose nested classes are the patches. The game works without them, and so does the rest of the mod.
    public static void Install(Type patches, string loss, Logger logger)
    {
        try
        {
            Apply(patches);
        }
        catch (Exception problem)
        {
            logger.Error(loss);
            logger.Error(problem);
        }
    }

    private static void Apply(Type patches)
    {
        var harmony = new Harmony("dev.autochart." + patches.Name);
        foreach (Type patch in patches.GetNestedTypes(BindingFlags.NonPublic))
        {
            harmony.CreateClassProcessor(patch).Patch();
        }
    }
}
