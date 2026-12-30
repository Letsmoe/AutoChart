using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;

namespace AutoChart.Tests;

// Runs until the test ends it. Like the real one it goes on for a while after it was cancelled.
internal sealed class FakeJob : IJob
{
    public FakeJob(string kind, JObject request)
    {
        Kind = kind;
        Request = request;
    }

    public string Kind { get; }

    public JObject Request { get; }

    public JobState State { get; private set; } = JobState.Running;

    public bool IsCancelRequested { get; private set; }

    public bool IsDisposed { get; private set; }

    private string Result { get; set; } = "";

    private float[] Samples { get; set; } = [];

    public void Succeed(JObject answer, float[]? samples = null)
    {
        State = JobState.Succeeded;
        Result = answer.ToString();
        Samples = samples ?? [];
    }

    public void Fail(string message)
    {
        State = JobState.Failed;
        Result = message;
    }

    public void EndCancelled()
    {
        State = JobState.Cancelled;
        Result = "Cancelled.";
    }

    public JobProgress Poll()
    {
        return new JobProgress(State, 0.25, "Working");
    }

    public void Cancel()
    {
        IsCancelRequested = true;
    }

    public string TakeResult()
    {
        return Result;
    }

    public float[] TakeSamples()
    {
        return Samples;
    }

    // What the job brings besides its result.
    public FakeReplay? Replay { get; set; }

    public IReplay? TakeReplay()
    {
        return Replay;
    }

    public void Dispose()
    {
        IsDisposed = true;
    }
}

internal sealed class FakeReplay : IReplay
{
    public bool IsDisposed { get; private set; }

    public IGhost OpenGhost(bool isLeftHanded, double startSeconds)
    {
        throw new NotSupportedException();
    }

    public void Dispose()
    {
        IsDisposed = true;
    }
}

// Questions get the answer that was set for their kind.
internal sealed class FakeGenerator : IGenerator, IPlayKeeper, IRules
{
    public Dictionary<string, JObject> Answers { get; } = [];

    public List<(string Kind, JObject Request)> Questions { get; } = [];

    public JObject Ask(string kind, JObject request)
    {
        Questions.Add((kind, request));
        return Answers[kind];
    }

    public IJob Keep(JObject request, PlayFrame[] frames, PlayEvent[] events)
    {
        return Start("keepPlay", request);
    }

    public List<FakeJob> Jobs { get; } = [];

    public IJob Start(string kind, JObject request)
    {
        var job = new FakeJob(kind, request);
        Jobs.Add(job);
        return job;
    }

    public FakeJob Last(string kind)
    {
        return Jobs.Last(job => job.Kind == kind);
    }

    public int Count(string kind)
    {
        return Jobs.Count(job => job.Kind == kind);
    }
}

// The rules of the real queue as far as these tests need them.
internal sealed class FakeQueue : ISongQueue
{
    private readonly List<string> songs = [];
    private readonly Dictionary<string, SongState> states = [];
    private readonly Dictionary<string, string> failures = [];
    private readonly HashSet<string> readyLevels = [];
    private string difficulty = LevelSettings.DefaultDifficulty;
    private string requested = "";

    public QueueContent Send(JObject command)
    {
        string song = JsonText.TextOf(command["song"]);
        switch (JsonText.TextOf(command["command"]))
        {
            case "setSongs":
                SetSongs(command["songs"]!.Select(JsonText.TextOf).ToList());
                break;
            case "setSettings":
                SetDifficulty(JsonText.TextOf(command["difficulty"]));
                break;
            case "request":
                requested = song;
                states[song] = SongState.Waiting;
                break;
            case "started":
                states[song] = SongState.Importing;
                break;
            case "succeeded":
                ForgetRequest(song);
                states[song] = SongState.Ready;
                readyLevels.Add(LevelFolder(song));
                break;
            case "interrupted":
                states[song] = SongState.Waiting;
                break;
            case "failed":
                ForgetRequest(song);
                states[song] = SongState.Failed;
                failures[song] = JsonText.TextOf(command["reason"]);
                break;
        }
        return Content();
    }

    private void ForgetRequest(string song)
    {
        if (song == requested)
        {
            requested = "";
        }
    }

    private void SetSongs(List<string> found)
    {
        songs.Clear();
        songs.AddRange(found);
        foreach (string song in found)
        {
            states.TryAdd(song, StateWithoutHistory(song));
        }
    }

    private void SetDifficulty(string name)
    {
        if (name == difficulty)
        {
            return;
        }
        difficulty = name;
        foreach (string song in songs)
        {
            states[song] = StateWithoutHistory(song);
        }
    }

    private SongState StateWithoutHistory(string song)
    {
        return readyLevels.Contains(LevelFolder(song)) ? SongState.Ready : SongState.Waiting;
    }

    private string LevelFolder(string song)
    {
        return $"/levels/{song} {difficulty}";
    }

    private QueueContent Content()
    {
        List<SongEntry> entries = songs.Select(song =>
            new SongEntry(song, song, "Somebody", states[song], failures.GetValueOrDefault(song, ""), LevelFolder(song))).ToList();
        List<string> waiting = songs.Where(song => states[song] == SongState.Waiting).ToList();
        if (waiting.Contains(requested))
        {
            return new QueueContent(entries, requested, true);
        }
        return new QueueContent(entries, waiting.FirstOrDefault(), false);
    }
}

internal sealed class FakeLibrary : ILevelLibrary
{
    public bool IsRefreshing { get; set; }

    public bool CanRefresh { get; set; } = true;

    public int RefreshCount { get; private set; }

    public void Refresh()
    {
        RefreshCount++;
        IsRefreshing = true;
    }
}

internal sealed class FakeComputer : IComputer
{
    public double Seconds { get; set; }

    public long Free { get; set; } = 50_000_000_000;

    public long FreeBytes(string folder)
    {
        return Free;
    }
}

// A folder that is removed with the test.
internal sealed class TemporaryFolder : IDisposable
{
    public string Path { get; } = Directory.CreateTempSubdirectory("autochart-test-").FullName;

    public ModFolders ModFolders()
    {
        var folders = new ModFolders("AutoChart", Path, System.IO.Path.Combine(Path, "CustomLevels"), System.IO.Path.Combine(Path, "Player"));
        Directory.CreateDirectory(folders.Private);
        return folders;
    }

    public void Dispose()
    {
        Directory.Delete(Path, true);
    }
}
