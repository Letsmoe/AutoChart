using System;
using System.Linq;
using System.Reflection;
using AutoChart.Logic;

namespace AutoChart.RuntimeCheck;

// The plugin changes a level that the game's own classes hold.
internal static class LevelChecks
{
    private const BindingFlags PublicStatic = BindingFlags.Public | BindingFlags.Static;
    private const int NoteCount = 24;
    private const float SecondsPerNote = 0.5f;

    public static void KeepOneHand()
    {
        BeatmapData level = CreateLevel();
        CheckHand(level, "left", ColorType.ColorA);
        CheckHand(level, "right", ColorType.ColorB);
        Require(NotesOf(level).Count(note => note.colorType == ColorType.ColorB) == NoteCount / 2, "the original level was changed");
    }

    public static void TakeOutLowWalls()
    {
        IReadonlyBeatmapData changed = Adapt(CreateLevel(), "standing");
        ObstacleData[] walls = changed.allBeatmapDataItems.OfType<ObstacleData>().ToArray();
        Require(walls.Length == 1 && walls[0].width == 1, $"{walls.Length} walls");
        Require(NotesOf(changed).Length == NoteCount, "notes were changed for a player who only does not crouch");
    }

    private static void CheckHand(BeatmapData level, string option, ColorType color)
    {
        NoteData[] notes = NotesOf(Adapt(level, option));
        int otherCount = notes.Count(note => note.colorType != color);
        Console.WriteLine($"       {option}: {notes.Length} of {NoteCount} notes, {otherCount} for the other hand");
        Require(notes.Length > 0, $"no notes are left for {option}");
        Require(otherCount == 0, $"{otherCount} notes for the other hand with {option}");
    }

    // Both hands in turns, a wall to crouch under and one to step aside from.
    private static BeatmapData CreateLevel()
    {
        var level = new BeatmapData(4);
        level.AddBeatmapObjectDataInOrder(WallAt(0.1f, 0, NoteLineLayer.Top, 4, 3));
        level.AddBeatmapObjectDataInOrder(WallAt(0.2f, 0, NoteLineLayer.Base, 1, 5));
        for (int index = 0; index < NoteCount; index++)
        {
            level.AddBeatmapObjectDataInOrder(NoteAt(index));
        }
        return level;
    }

    private static NoteData NoteAt(int index)
    {
        int side = index % 2;
        NoteCutDirection direction = (NoteCutDirection)(index / 2 % 2);
        float seconds = 1 + (index * SecondsPerNote);
        return NoteData.CreateBasicNoteData(seconds, seconds * 2, 0, 1 + side, NoteLineLayer.Base, (ColorType)side, direction);
    }

    private static ObstacleData WallAt(float seconds, int column, NoteLineLayer row, int width, int height)
    {
        return new ObstacleData(seconds, seconds * 2, (seconds * 2) + 1, 0, column, row, 0.5f, width, height);
    }

    private static NoteData[] NotesOf(IReadonlyBeatmapData level)
    {
        return level.allBeatmapDataItems.OfType<NoteData>().ToArray();
    }

    // The plugin has its own copy of the options' type.
    private static IReadonlyBeatmapData Adapt(BeatmapData level, string options)
    {
        Assembly plugin = AppDomain.CurrentDomain.GetAssemblies().Single(assembly => assembly.GetName().Name == "AutoChart");
        object parsed = plugin.GetType(typeof(AccessibleOptions).FullName, true)
            .GetMethod(nameof(AccessibleOptions.Parse), PublicStatic)!
            .Invoke(null, [options]);
        MethodInfo adapt = plugin.GetType("AutoChart.Plays.BeatmapAdapter", true).GetMethod("Adapt", PublicStatic)!;
        return (IReadonlyBeatmapData)adapt.Invoke(null, [level, parsed, BeatmapDifficulty.Hard]);
    }

    private static void Require(bool condition, string message)
    {
        if (!condition)
        {
            throw new InvalidOperationException(message);
        }
    }
}
