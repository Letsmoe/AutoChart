using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Game;
using AutoChart.Logic;
using AutoChart.Native;
using HarmonyLib;
using UnityEngine;
using Logger = IPA.Logging.Logger;

namespace AutoChart.Sabers;

// Puts the player's saber in place of the game's while a level is played.
internal sealed class LevelSabers
{
    private readonly SaberLibrary library;
    private readonly ModFolders folders;
    private readonly Logger logger;
    private readonly List<HeldSaber> held = new();
    private string levelFolder = "";

    public LevelSabers(SaberLibrary library, ModFolders folders, Logger logger)
    {
        this.library = library;
        this.folders = folders;
        this.logger = logger;
    }

    // The level may recommend a saber.
    public void Prepare(GameplayCoreSceneSetupData? setup)
    {
        held.ForEach(saber => saber.Model.Dispose());
        held.Clear();
        levelFolder = "";
        if (setup?.beatmapLevel != null)
        {
            levelFolder = GameLevels.FolderOf(setup.beatmapLevel);
        }
    }

    public void Show(SaberModelController controller, Saber saber)
    {
        try
        {
            Replace(controller, saber);
        }
        catch (Exception failure)
        {
            logger.Error("The game's saber stays");
            logger.Error(failure);
        }
    }

    public void Follow(Saber saber)
    {
        foreach (HeldSaber mine in held)
        {
            if (mine.Saber == saber && mine.Model.IsAlive)
            {
                mine.Model.Follow();
            }
        }
    }

    private static SaberColors ColorsOfLevel(ColorManager colors)
    {
        return new SaberColors(Rgb(colors.ColorForSaberType(SaberType.SaberA)), Rgb(colors.ColorForSaberType(SaberType.SaberB)));
    }

    private static SaberColor Rgb(Color color)
    {
        return new SaberColor(color.r, color.g, color.b);
    }

    // What the game's saber consists of. The trail stays.
    private static Renderer[] PartsOf(SaberModelController controller)
    {
        Renderer? trail = null;
        if (controller._saberTrail != null && controller._saberTrail._trailRenderer != null)
        {
            trail = controller._saberTrail._trailRenderer._meshRenderer;
        }
        return controller.GetComponentsInChildren<Renderer>(true).Where(renderer => renderer != trail).ToArray();
    }

    private static void ColorTrail(SaberModelController controller, Saber saber, SaberColor color)
    {
        SaberTrail trail = controller._saberTrail;
        if (trail != null)
        {
            var tint = new Color(color.Red, color.Green, color.Blue, trail._color.a);
            trail.Setup(tint, saber.movementDataForVisualEffects, saber.saberType);
        }
    }

    private void Replace(SaberModelController controller, Saber saber)
    {
        ShelfContent shelf = library.Shelf;
        NativeSaber? drawing = NativeSaber.Open(folders.Sabers, shelf.Choice, levelFolder);
        if (drawing == null)
        {
            return;
        }
        Renderer[] originals = PartsOf(controller);
        var model = new SaberModel(drawing, GlowLook.Of(controller), controller.transform);
        Array.ForEach(originals, renderer => renderer.enabled = false);
        SaberColors colors = ColorsOfLevel(controller._colorManager);
        if (shelf.Colors != null)
        {
            colors = shelf.Colors;
        }
        if (saber.saberType == SaberType.SaberB)
        {
            colors = new SaberColors(colors.Right, colors.Left);
        }
        model.SetColors(colors.Left, colors.Right);
        model.Follow();
        held.Add(new HeldSaber(saber, model));
        if (shelf.Colors != null)
        {
            ColorTrail(controller, saber, colors.Left);
        }
    }

    private sealed class HeldSaber
    {
        public HeldSaber(Saber saber, SaberModel model)
        {
            Saber = saber;
            Model = model;
        }

        public Saber Saber { get; }

        public SaberModel Model { get; }
    }
}

// Where the game makes and moves its sabers.
internal static class SaberPatches
{
    public static LevelSabers? Sabers { get; set; }

    [HarmonyPatch(typeof(GameplayCoreInstaller), nameof(GameplayCoreInstaller.InstallBindings))]
    private static class SaberPreparation
    {
        private static void Prefix(GameplayCoreInstaller __instance)
        {
            Sabers?.Prepare(__instance._sceneSetupData);
        }
    }

    [HarmonyPatch(typeof(SaberModelController), nameof(SaberModelController.Init))]
    private static class SaberStart
    {
        private static void Postfix(SaberModelController __instance, Saber saber)
        {
            Sabers?.Show(__instance, saber);
        }
    }

    [HarmonyPatch(typeof(Saber), nameof(Saber.ManualUpdate))]
    private static class SaberUpdate
    {
        private static void Postfix(Saber __instance)
        {
            Sabers?.Follow(__instance);
        }
    }
}
