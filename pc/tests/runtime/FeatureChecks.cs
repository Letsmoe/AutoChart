using System;
using System.Linq;
using AutoChart.Logic;
using AutoChart.Native;
using Newtonsoft.Json.Linq;

namespace AutoChart.RuntimeCheck;

// What needs neither the site nor a file: runs, changed levels, pictures and the texts of a race.
internal static class FeatureChecks
{
    private const int PictureSide = 192;
    private const int BytesPerPixel = 4;

    public static void PlayInOrder()
    {
        using var run = new NativeRun();
        run.Send(new JObject { ["command"] = "start", ["titles"] = new JArray("One", "Two") });
        RunStanding standing = run.Tick(0.1);
        Require(standing is { State: RunState.Countdown, Position: 0, SecondsLeft: > 0 }, $"{standing.State} {standing.SecondsLeft}");
        run.Send(new JObject { ["command"] = "pause" });
        Require(run.Tick(60).State == RunState.Paused, "a paused run went on");
        run.Send(new JObject { ["command"] = "resume" });
        Require(run.Tick(60).State == RunState.Preparing, "the level is not prepared");
        run.Send(new JObject { ["command"] = "stop" });
        Require(run.Tick(0).State == RunState.Idle, "a run without a played level has a result");
    }

    public static void DrawAPlayer()
    {
        byte[] pixels = NativePicture.DrawPlayer('M', 0xff2dd6ff, PictureSide)!;
        Require(pixels.Length == PictureSide * PictureSide * BytesPerPixel, $"{pixels.Length} bytes");
        Require(pixels[3] == 0, "the corner is painted");
        int belowTheLetter = ((PictureSide / 16 * PictureSide) + (PictureSide / 2)) * BytesPerPixel;
        byte[] color = pixels.Skip(belowTheLetter).Take(BytesPerPixel).ToArray();
        Require(color.SequenceEqual(new byte[] { 0x2d, 0xd6, 0xff, 0xff }), string.Join(" ", color));
    }

    public static void ChangeALevel()
    {
        LevelObject[] objects =
        [
            new() { Seconds = 1, Beat = 2, Hand = 0, Column = 1, Row = 0, Direction = 1 },
            new() { Seconds = 2, Beat = 4, Hand = 1, Column = 2, Row = 0, Direction = 1 },
            new() { Seconds = 3, Beat = 6, EndSeconds = 4, Kind = LevelObjectKind.Wall, Row = 2, Width = 4, Height = 3 },
        ];
        AccessibleOptions options = default(AccessibleOptions).WithHands(PlayingHands.Left).WithoutAnyCrouching(true);
        AdaptedObject[] adapted = NativeLevelAdapter.Adapt(objects, options.ToString(), "Hard");
        Require(adapted[0].IsKept == 1, "the left note is gone");
        Require(adapted[1].IsKept == 0 || adapted[1].Hand == 0, "there is a note for the right hand");
        Require(adapted[2].IsKept == 0, "the wall to crouch under stayed");
    }

    public static void WriteADifference()
    {
        char[] text = new char[16];
        int length = NativeGhost.WriteDifference(-1234, text);
        Require(new string(text, 0, length).Contains("1"), new string(text, 0, length));
        Console.WriteLine($"       {new string(text, 0, length)}");
    }

    private static void Require(bool condition, string message)
    {
        if (!condition)
        {
            throw new InvalidOperationException(message);
        }
    }
}
