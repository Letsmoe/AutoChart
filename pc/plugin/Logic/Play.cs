using System.Collections.Generic;
using System.Runtime.InteropServices;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// These structures are those of pc/native/include/autochart_play.h.
[StructLayout(LayoutKind.Sequential)]
public struct PlayPose
{
    public float PositionX;
    public float PositionY;
    public float PositionZ;
    public float RotationX;
    public float RotationY;
    public float RotationZ;
    public float RotationW;
}

[StructLayout(LayoutKind.Sequential)]
public struct PlayFrame
{
    // Song time.
    public double Seconds;
    public PlayPose Head;
    public PlayPose LeftSaber;
    public PlayPose RightSaber;
}

public enum PlayEventKind
{
    Cut = 0,
    BadCut = 1,
    Miss = 2,
    Bomb = 3,
    Wall = 4,
}

[StructLayout(LayoutKind.Sequential)]
public struct PlayEvent
{
    public PlayEventKind Kind;
    public int IsLink;
    public int Color;
    public int Column;
    public int Row;
    public float NoteSeconds;
    public float Seconds;
    public float SaberSpeed;
    public float CutX;
    public float CutY;
    public float CutZ;
    public float CutDistance;
    public float BeforeRating;
    public float AfterRating;
}

// A play of a level of the site while it goes on.
public sealed class PlayRecording
{
    private const double MostFramesPerSecond = 60;
    private const double ClockSlack = 0.001;
    // Ten minutes, so that the list never has to grow in the middle of a level.
    private const int ExpectedFrames = 36_000;
    private const int ExpectedEvents = 5_000;

    private readonly List<PlayFrame> frames = new(ExpectedFrames);
    private readonly List<PlayEvent> events = new(ExpectedEvents);

    public PlayRecording(string levelFolderName, string difficulty, bool isLeftHanded, string gameVersion)
    {
        LevelFolderName = levelFolderName;
        Difficulty = difficulty;
        IsLeftHanded = isLeftHanded;
        GameVersion = gameVersion;
    }

    public string LevelFolderName { get; }

    public string Difficulty { get; }

    public bool IsLeftHanded { get; }

    public string GameVersion { get; }

    public PlayFrame[] Frames => frames.ToArray();

    public PlayEvent[] Events => events.ToArray();

    // The site takes at most 60 a second.
    public bool IsFrameDue(double seconds)
    {
        return frames.Count == 0 || seconds - frames[frames.Count - 1].Seconds >= (1 / MostFramesPerSecond) - ClockSlack;
    }

    public void Add(PlayFrame frame)
    {
        frames.Add(frame);
    }

    // Answers with the event's number.
    public int Add(PlayEvent playEvent)
    {
        events.Add(playEvent);
        return events.Count - 1;
    }

    // The swing behind the note belongs to its score, so the ratings come later than the cut.
    public void Rate(int number, float beforeRating, float afterRating)
    {
        PlayEvent rated = events[number];
        rated.BeforeRating = beforeRating;
        rated.AfterRating = afterRating;
        events[number] = rated;
    }
}

public interface IPlayKeeper
{
    // Starts the job of autochart_play_keep.
    IJob Keep(JObject request, PlayFrame[] frames, PlayEvent[] events);
}
