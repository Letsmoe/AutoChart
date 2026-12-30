using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

// The test says how the run stands; the real one is tested with the library.
internal sealed class FakeRun : ILevelRun
{
    public List<JObject> Commands { get; } = [];

    public RunStanding Standing;

    public RunStanding Tick(double elapsedSeconds)
    {
        return Standing;
    }

    public JObject Send(JObject command)
    {
        Commands.Add(command);
        if (LastCommand() == "start")
        {
            Standing.State = RunState.Countdown;
        }
        return new JObject { ["notice"] = "", ["summary"] = "", ["bestMoment"] = "" };
    }

    public string LastCommand()
    {
        return Commands[^1].Value<string>("command")!;
    }

    public void Dispose()
    {
    }
}

internal sealed class FakePlayer : ILevelPlayer
{
    public bool IsPlayerThere { get; set; } = true;

    public List<(string Folder, string Difficulty, ILevelListener Listener)> Levels { get; } = [];

    public bool Play(string levelFolder, string difficulty, ILevelListener listener)
    {
        Levels.Add((levelFolder, difficulty, listener));
        return true;
    }
}

public sealed class LevelQueueTests : IDisposable
{
    private readonly LinkedGame game = new();
    private readonly FakeRun run = new();
    private readonly FakePlayer player = new();
    private readonly HashSet<string> folders = [];
    private readonly LevelQueue queue;
    private readonly CommunityLevel level = LinkedGame.Level("a");

    public LevelQueueTests()
    {
        queue = new LevelQueue(game.Community, game.Computer, run, folders.Contains);
    }

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void StartsALevelOnceAndTellsHowItEnded()
    {
        StartInstalled();
        Assert.Empty(player.Levels);
        Stand(RunState.Preparing);
        queue.Tick(0.02, player);
        ILevelListener listener = Assert.Single(player.Levels).Listener;
        Assert.True(listener.IsStillWanted);
        run.Standing.State = RunState.Playing;
        listener.Started();
        Assert.Equal("started", run.LastCommand());
        listener.Ended(new PlayedLevel(LevelEnd.Cleared, 100, 30, 20), "Cleared");
        Assert.Equal("Cleared", run.Commands[^1].Value<string>("end"));
        Assert.Equal(20, run.Commands[^1].Value<int>("longestCombo"));
    }

    [Fact]
    public void AStartThatWasGivenUpIsIgnored()
    {
        StartInstalled();
        Stand(RunState.Preparing);
        queue.Tick(0.02, player);
        ILevelListener listener = player.Levels[0].Listener;
        run.Standing.Attempt++;
        run.Standing.State = RunState.Idle;
        queue.Stop();
        int commandCount = run.Commands.Count;
        Assert.False(listener.IsStillWanted);
        listener.NotStarted("the game did not load it");
        listener.Ended(new PlayedLevel(LevelEnd.Quit, 1, 0, 0), "");
        Assert.Equal(commandCount, run.Commands.Count);
    }

    [Fact]
    public void AMissingLevelIsDownloadedFirst()
    {
        queue.Start("Evening", [new RunEntry("Song a", "", game.Community.FolderOf(level), "Hard", level)]);
        Assert.True(game.Community.IsDownloading(level));
        Stand(RunState.Preparing);
        queue.Tick(0.02, player);
        Assert.Empty(player.Levels);
        Assert.Equal("Downloading, 0%", queue.WaitingText);

        queue.Stop();
        Assert.False(game.Community.IsDownloading(level));
    }

    [Fact]
    public void ADownloadThatFailsTwiceIsSkipped()
    {
        queue.Start("Evening", [new RunEntry("Song a", "", game.Community.FolderOf(level), "Hard", level)]);
        Stand(RunState.Preparing);
        foreach (int round in new[] { 1, 2 })
        {
            game.Community.Tick();
            Assert.Equal(round, game.Generator.Count("communityInstall"));
            game.Generator.Last("communityInstall").Fail("No connection");
            game.Community.Tick();
            queue.Tick(0.02, player);
        }
        Assert.Equal("unavailable", run.LastCommand());
        Assert.Equal("No connection", run.Commands[^1].Value<string>("reason"));
    }

    [Fact]
    public void ALevelWithoutFilesIsSkipped()
    {
        queue.Start("Mix", [new RunEntry("Song", "Warm-up", "/gone", "Hard", null)]);
        Stand(RunState.Preparing);
        queue.Tick(0.02, player);
        Assert.Equal("its files are missing", run.Commands[^1].Value<string>("reason"));
    }

    [Fact]
    public void TakingTheHeadsetOffPauses()
    {
        StartInstalled();
        Stand(RunState.Countdown);
        queue.Tick(0.02, player);
        player.IsPlayerThere = false;
        queue.Tick(0.02, player);
        Assert.Equal("pause", run.LastCommand());
    }

    [Fact]
    public void ALongGapPauses()
    {
        StartInstalled();
        Stand(RunState.Countdown);
        queue.Tick(0.02, player);
        game.Computer.Seconds += LevelQueue.LongestGapSeconds + 1;
        queue.Tick(0.02, player);
        Assert.Equal("pause", run.LastCommand());
    }

    [Fact]
    public void GivesUpOnALevelThatTheGameDoesNotLoad()
    {
        StartInstalled();
        Stand(RunState.Preparing);
        queue.Tick(0.02, player);
        run.Standing.PreparingSeconds = LevelQueue.MostLoadingSeconds + 1;
        queue.Tick(0.02, player);
        Assert.Equal("the game did not load it", run.Commands[^1].Value<string>("reason"));
        Assert.Single(player.Levels);
    }

    private void StartInstalled()
    {
        folders.Add("/levels/song");
        queue.Start("Mix", [new RunEntry("Song", "Warm-up", "/levels/song", "Hard", null)]);
        Assert.Equal("Warm-up - Hard", queue.Entry!.Detail);
    }

    private void Stand(RunState state)
    {
        run.Standing.State = state;
    }
}

public sealed class WorkoutTests : IDisposable
{
    private readonly LinkedGame game = new();
    private readonly InstalledLevels installed = new();
    private readonly WorkoutLibrary workout;

    public WorkoutTests()
    {
        workout = new WorkoutLibrary(game.Generator, game.Account, game.Computer, game.Community, game.Folders, game.Importer, installed,
            game.Generator, SettingsTests.Description.Difficulties);
        game.Generator.Answers["planWorkout"] = JObject.Parse(
            """{"steps":[{"level":0,"chart":0,"phase":"Warm-up"},{"level":1,"chart":0,"phase":"Finish"}],"text":"2 levels","minutes":25}""");
    }

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void PlansWithInstalledAndSuggestedLevels()
    {
        Look();
        Assert.Equal(WorkoutLibrary.LookingText, workout.StatusText);
        AnswerLook();
        Assert.Equal("2 levels", workout.StatusText);
        Assert.Equal(25, workout.Minutes);
        Assert.Equal(["Installed", "Song a"], workout.Entries.Select(entry => entry.Title));
        Assert.Null(workout.Entries[0].Download);
        Assert.Equal("a", workout.Entries[1].Download!.Id);
        Assert.Equal(["For you", "Easy", "Normal", "Hard"], workout.LevelNames);
        Assert.Equal(0, workout.LevelChoice);
        JObject question = game.Generator.Questions[^1].Request;
        Assert.Equal(4.2, question.Value<double>("stars"));
        Assert.Equal(2, question["levels"]!.Count());
    }

    [Fact]
    public void AnswersToTheChoicesOfThePlayer()
    {
        Look();
        AnswerLook();
        workout.SetLevelChoice(3);
        workout.SetToughness("Tough");
        workout.AddMinutes(5);
        JObject question = game.Generator.Questions[^1].Request;
        Assert.Null(question["stars"]);
        Assert.Equal("Hard", question.Value<string>("usualDifficulty"));
        Assert.Equal("Tough", question.Value<string>("toughness"));
        Assert.Equal(30, question.Value<int>("minutes"));
        workout.Shuffle();
        Assert.Equal(1, game.Generator.Questions[^1].Request.Value<int>("seed"));
    }

    [Fact]
    public void ReadsTheFilesOfALevelOnce()
    {
        Look();
        Assert.Single(game.Generator.Last("workoutLook").Request["levels"]!);
        AnswerLook();
        Look();
        Assert.Empty(game.Generator.Last("workoutLook").Request["levels"]!);
    }

    [Fact]
    public void WithoutTheSiteTheDifficultyOfGeneratedLevelsCounts()
    {
        Look();
        game.Answer("workoutLook", new JObject { ["charts"] = new JArray { Charts() }, ["suggestions"] = new JArray() });
        game.Generator.Answers["planWorkout"] = new JObject { ["steps"] = new JArray(), ["text"] = "Too few levels", ["minutes"] = 30 };
        workout.Tick();
        Assert.Equal("Too few levels", workout.StatusText);
        Assert.Equal("Hard", workout.LevelNames[workout.LevelChoice]);
    }

    private static JArray Charts()
    {
        return new JArray(new JObject { ["difficulty"] = "Hard", ["notes"] = 300 });
    }

    private void Look()
    {
        workout.Look();
        workout.Tick();
        workout.Tick();
    }

    private void AnswerLook()
    {
        game.Answer("workoutLook", new JObject
        {
            ["charts"] = new JArray { Charts() },
            ["stars"] = 4.2,
            ["suggestions"] = new JArray(new JObject { ["level"] = SiteAnswers.Level("a"), ["difficulty"] = "Hard", ["stars"] = 4.5 }),
        });
        workout.Tick();
    }

    private sealed class InstalledLevels : IInstalledLevels
    {
        public bool IsRefreshing => false;

        public IReadOnlyList<InstalledLevel> ReadAll()
        {
            return [new InstalledLevel("Installed", "Somebody", "/levels/installed", 180, DateTime.UnixEpoch)];
        }
    }
}
