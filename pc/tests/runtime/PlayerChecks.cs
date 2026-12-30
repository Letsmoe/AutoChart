using System;
using System.IO;
using System.Linq;
using AutoChart.Logic;
using AutoChart.Native;

namespace AutoChart.RuntimeCheck;

// What belongs to the player: the sabers and the plays for the leaderboards.
internal static class PlayerChecks
{
    private const string LevelFolder = "Community ab1 v1";

    public static void HoldASaber(ModFolders folders)
    {
        var shelf = new NativeSaberShelf(folders.Sabers);
        ShelfContent content = shelf.Send(new Newtonsoft.Json.Linq.JObject { ["command"] = "show" });
        Require(content.Choice.IsSame(SaberChoice.Game) && content.Own.Count > 0, "the shelf");
        Require(NativeSaber.Open(folders.Sabers, SaberChoice.Game) == null, "the game's saber has a drawing");
        foreach (ShelfSaber saber in content.Own)
        {
            Draw(folders, saber.Choice);
        }
        Console.WriteLine($"       {string.Join(", ", content.Own.Select(saber => saber.Title))}");
    }

    public static void KeepAPlay(ModFolders folders, NativeGenerator generator)
    {
        Directory.CreateDirectory(folders.Private);
        File.WriteAllText(folders.CommunityVersions, new string('a', 64) + $" {LevelFolder}\n");
        var recording = new PlayRecording(LevelFolder, "Hard", true, "1.47.0");
        foreach (int number in Enumerable.Range(0, 120))
        {
            recording.Add(FrameAt(number / 60.0));
        }
        recording.Rate(recording.Add(new PlayEvent { Kind = PlayEventKind.Cut, NoteSeconds = 1, Seconds = 1, SaberSpeed = 20 }), 1, 1);

        var reports = new Reporter(generator, folders);
        string answer = reports.Keep(recording, 1000);
        Require(answer.Contains("true"), answer);
        Require(Directory.GetFiles(folders.Plays).Length == 1, "the play was not written");
    }

    private static PlayFrame FrameAt(double seconds)
    {
        var pose = new PlayPose { PositionY = 1.7f, RotationW = 1 };
        return new PlayFrame { Seconds = seconds, Head = pose, LeftSaber = pose, RightSaber = pose };
    }

    private static void Draw(ModFolders folders, SaberChoice choice)
    {
        using NativeSaber drawing = NativeSaber.Open(folders.Sabers, choice)!;
        int textureCount = drawing.ReadTextures().Length;
        TextureArea[] areas = Enumerable.Repeat(new TextureArea { Width = 1, Height = 1 }, textureCount + 1).ToArray();
        drawing.LayOut(areas, false);
        Require(drawing.CornerCount > 0 && drawing.IndexCount % 3 == 0, $"the mesh of {choice.Key}");

        float[] positions = new float[drawing.CornerCount * NativeSaber.NumbersPerPosition];
        drawing.ReadCorners(positions, new float[drawing.CornerCount * NativeSaber.NumbersPerTexturePlace]);
        Require(positions.Max() < 2 && positions.Max() > 0.5f, $"{choice.Key} is {positions.Max()} m long");
        drawing.ReadColors(new SaberColor(1, 0, 0), new SaberColor(0, 0, 1), new byte[drawing.CornerCount * NativeSaber.NumbersPerColor]);
        int[] triangles = new int[drawing.IndexCount];
        drawing.SortTriangles(0, 0.3f, -0.4f, triangles);
        Require(triangles.All(corner => corner >= 0 && corner < drawing.CornerCount), $"the triangles of {choice.Key}");

        int wholeCount = drawing.IndexCount;
        drawing.LayOut(areas, true);
        int glowCount = (drawing.ReadGlow(true).Positions.Length + drawing.ReadGlow(false).Positions.Length) / NativeSaber.NumbersPerPosition;
        Require(drawing.IndexCount + glowCount == wholeCount, $"the glow of {choice.Key}");
    }

    private static void Require(bool condition, string message)
    {
        if (!condition)
        {
            throw new InvalidOperationException(message);
        }
    }

    // Runs the job that writes a play down.
    private sealed class Reporter
    {
        private readonly NativeGenerator generator;
        private readonly ModFolders folders;

        public Reporter(NativeGenerator generator, ModFolders folders)
        {
            this.generator = generator;
            this.folders = folders;
        }

        public string Keep(PlayRecording play, int score)
        {
            var request = new Newtonsoft.Json.Linq.JObject
            {
                ["levelFolderName"] = play.LevelFolderName,
                ["versions"] = folders.CommunityVersions,
                ["playFolder"] = folders.Plays,
                ["difficulty"] = play.Difficulty,
                ["score"] = score,
                ["isLeftHanded"] = play.IsLeftHanded,
                ["gameVersion"] = play.GameVersion,
            };
            using IJob job = generator.Keep(request, play.Frames, play.Events);
            while (job.Poll().State == JobState.Running)
            {
                System.Threading.Thread.Sleep(5);
            }
            return job.TakeResult();
        }
    }
}
