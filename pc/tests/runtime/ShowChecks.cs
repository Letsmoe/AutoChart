using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using AutoChart.Native;
using HarmonyLib;

namespace AutoChart.RuntimeCheck;

// A level's light show, from its file to what the game has to draw.
internal static unsafe class ShowChecks
{
    private const string Info = """
        {"_difficultyBeatmapSets": [{"_beatmapCharacteristicName": "Standard",
         "_difficultyBeatmaps": [{"_difficulty": "Hard", "_beatmapFilename": "HardStandard.dat"}]}]}
        """;

    private const string Elements = """
        {"version": 1, "stage": {"cues": [{"beat": 0, "brightness": 0.5, "fogDensity": 2}]}, "elements": [
            {"id": "ball", "kind": "sphere", "position": [1, 2, -5], "channels": [{"light": {"group": 3}, "color": "light"}]},
            {"id": "event", "kind": "sphere", "position": [1, 2, -5], "channels": [{"light": {"event": 4}, "color": "light"}]},
            {"id": "ring", "kind": "stageObject", "find": "[*]Ring", "where": "end", "relit": true, "color": "#00ff00",
             "brightness": 1, "position": [7, 8, -9]}
        ]}
        """;

    public static void PlayShow(string folder)
    {
        Directory.CreateDirectory(folder);
        File.WriteAllText(Path.Combine(folder, "Info.dat"), Info);
        File.WriteAllText(Path.Combine(folder, "HardStandard.dat"), """{"version": "3.3.0", "bpmEvents": []}""");
        File.WriteAllText(Path.Combine(folder, "HardStandard.elements.dat"), Elements);
        Require(NativeShow.Open(folder, "Standard", "Expert", 120, false) == null, "a difficulty without a show has one");

        using NativeShow show = NativeShow.Open(folder, "Standard", "Hard", 120, false)!;
        Require(show.Description is { ChangesBrightness: true, ChangesFog: true, StageParts.Count: 1 }, "the description");
        show.AddPaths(["Stage.[0]Environment", "Stage.[0]Environment.[4]Ring"]);
        Require(show.Find(show.Description.StageParts[0].Element).SequenceEqual([1]), "the ring was not found");
        show.AddTarget([0], true, new Pose { RotationW = 1, ScaleX = 1, ScaleY = 1, ScaleZ = 1 });
        show.SetStage(true, [new LampGroup(3, 2)]);

        var moment = new ShowMoment
        {
            SongSeconds = 1,
            ClockSeconds = 1,
            LastFrameSeconds = 0.011,
            FrameSeconds = 0.011,
            Lamps = [new Rgb(0, 0, 1), new Rgb(0, 0, 1)],
        };
        moment.EventLights[4] = new Rgb(1, 0, 0);
        CheckFrame(show.Update(moment));
        RequireDrawn(show, moment);
    }

    // Changes the game's own methods, which fails for those the game does not have.
    public static void ApplyPatches()
    {
        Assembly plugin = AppDomain.CurrentDomain.GetAssemblies().Single(assembly => assembly.GetName().Name == "AutoChart");
        List<Type> patches = plugin.GetTypes().Where(type => type.GetCustomAttributes(typeof(HarmonyPatch), false).Length > 0).ToList();
        Require(patches.Count > 0, "there are no patches");
        var harmony = new Harmony("dev.autochart.check");
        patches.ForEach(patch => ApplyPatch(harmony, patch));
    }

    private static void ApplyPatch(Harmony harmony, Type patch)
    {
        try
        {
            harmony.CreateClassProcessor(patch).Patch();
            Console.WriteLine($"       {patch.Name}");
        }
        catch (Exception problem) when (NeedsTheEngine(problem))
        {
            Console.WriteLine($"       {patch.Name} needs the running game and was not checked");
        }
    }

    // Some classes of the game ask Unity's engine for something before their first use.
    private static bool NeedsTheEngine(Exception problem)
    {
        for (Exception? cause = problem; cause != null; cause = cause.InnerException)
        {
            if (cause is TypeInitializationException { InnerException: MissingMethodException })
            {
                return true;
            }
        }
        return false;
    }

    private static void CheckFrame(ShowFrame frame)
    {
        Require(frame.StageBrightness == 0.5f, $"the stage has brightness {frame.StageBrightness}");
        Require(frame.FogDensity is { IsSet: 1, Value: 2 } && frame.FogHeight.Or(6) == 6, "the fog");
        Require(frame.TargetCount == 1, $"{frame.TargetCount} targets");
        TargetState ring = frame.Targets[0];
        Require(ring.Has(TargetFlags.Moves) && ring.Pose is { PositionX: 7, PositionY: 8, PositionZ: 9 }, "the ring's place");
        Require(ring.Has(TargetFlags.HasColor) && ring.Color is { Red: 0, Green: 1 }, "the ring's colour");
    }

    private static void RequireDrawn(NativeShow show, ShowMoment moment)
    {
        moment.ClockSeconds += 10;
        ShowFrame frame = show.Update(moment);
        Require(frame.BatchCount == 1 && frame.Batches[0].Count == 4, $"{frame.BatchCount} batches");
        float[] matrix = Copied(frame.Batches[0].Matrices, 16);
        Require(matrix[12] == 1 && matrix[13] == 2 && matrix[14] == 5, string.Join(" ", matrix));
        float[] colors = Copied(frame.Batches[0].Colors, 16);
        Require(colors[2] > colors[0] && colors[8] > colors[10], string.Join(" ", colors));
        PieceMesh mesh = NativeShow.PieceMeshOf(frame.Batches[0].Kind, frame.Detail);
        Require(mesh.CornerCount > 0 && mesh.IndexCount % 3 == 0, "the mesh");
    }

    private static float[] Copied(float* source, int count)
    {
        float[] copy = new float[count];
        Marshal.Copy((IntPtr)source, copy, 0, count);
        return copy;
    }

    private static void Require(bool condition, string message)
    {
        if (!condition)
        {
            throw new InvalidOperationException(message);
        }
    }
}
