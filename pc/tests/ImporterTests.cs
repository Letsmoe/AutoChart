using System;
using System.IO;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

public sealed class ImporterTests : IDisposable
{
    private readonly TemporaryFolder folder = new();
    private readonly FakeGenerator generator = new();
    private readonly FakeLibrary library = new();
    private readonly FakeComputer computer = new();
    private readonly SettingsFile settings;
    private readonly Importer importer;

    public ImporterTests()
    {
        ModFolders folders = folder.ModFolders();
        settings = new SettingsFile(folders.Settings) { MusicFolder = "/music" };
        importer = new Importer(generator, new FakeQueue(), library, computer, folders, settings, new LevelSettings("Normal", null, [], ""));
        importer.Rescan();
        generator.Last("findSongs").Succeed(new JObject { ["songs"] = new JArray("one", "two", "three") });
        importer.Tick();
    }

    public void Dispose()
    {
        folder.Dispose();
    }

    [Fact]
    public void SearchesTheSongFolders()
    {
        JToken folders = generator.Last("findSongs").Request["folders"]!;
        Assert.EndsWith("Songs", folders[0]!.Value<string>());
        Assert.Equal("/music", folders[1]!.Value<string>());
        Assert.Equal(3, importer.Songs.Count);
    }

    [Fact]
    public void WaitsToBeAskedForLevels()
    {
        importer.Tick();
        Assert.Equal(0, generator.Count("generate"));
    }

    [Fact]
    public void MakesTheRequestedLevel()
    {
        importer.ImportNow("two");
        FakeJob job = generator.Last("generate");
        Assert.Equal("two", job.Request.Value<string>("song"));
        Assert.Equal("Normal", job.Request.Value<string>("difficulty"));
        Assert.True(importer.IsGenerating("two"));

        computer.Seconds = 5;
        job.Succeed(new JObject { ["notes"] = 639 });
        importer.Tick();
        Assert.Equal(1, library.RefreshCount);
        Assert.True(importer.IsGenerating("two"));
        Assert.True(job.IsDisposed);

        computer.Seconds = 6;
        library.IsRefreshing = false;
        importer.Tick();
        SongEntry song = importer.Find("two")!;
        Assert.False(importer.IsGenerating("two"));
        Assert.Equal(SongState.Ready, song.State);
        Assert.Equal("Ready in 6.0 s, 639 notes", SongTexts.Ready(importer.SummaryOf(song)!));
    }

    [Fact]
    public void MakesOnlyTheRequestedLevel()
    {
        importer.ImportNow("two");
        generator.Last("generate").Succeed(new JObject { ["notes"] = 1 });
        importer.Tick();
        library.IsRefreshing = false;
        importer.Tick();
        Assert.Equal(1, generator.Count("generate"));
    }

    [Fact]
    public void MakesAllLevelsIfThePlayerWantsIt()
    {
        importer.SetGeneratesAllSongs(true);
        importer.Tick();
        generator.Last("generate").Succeed(new JObject { ["notes"] = 1 });
        importer.Tick();
        Assert.Equal(2, generator.Count("generate"));
        Assert.Equal("two", generator.Last("generate").Request.Value<string>("song"));
    }

    [Fact]
    public void StopsWithTheWishForAllLevels()
    {
        importer.SetGeneratesAllSongs(true);
        importer.Tick();
        importer.SetGeneratesAllSongs(false);
        FakeJob job = generator.Last("generate");
        Assert.True(job.IsCancelRequested);
        job.EndCancelled();
        importer.Tick();
        Assert.Equal(1, generator.Count("generate"));
        Assert.Equal(SongState.Waiting, importer.Find("one")!.State);
    }

    [Fact]
    public void NeverWorksDuringALevel()
    {
        importer.ImportNow("one");
        FakeJob interrupted = generator.Last("generate");
        importer.Pause();
        Assert.True(interrupted.IsCancelRequested);
        interrupted.EndCancelled();
        importer.Tick();
        importer.Tick();
        Assert.Equal(1, generator.Count("generate"));

        importer.Resume();
        importer.Tick();
        Assert.Equal(2, generator.Count("generate"));
        Assert.Equal("one", generator.Last("generate").Request.Value<string>("song"));
    }

    [Fact]
    public void ARequestDuringAnotherSongComesFirst()
    {
        importer.SetGeneratesAllSongs(true);
        importer.Tick();
        FakeJob first = generator.Last("generate");
        importer.ImportNow("three");
        Assert.True(first.IsCancelRequested);
        Assert.True(importer.IsGenerating("three"));
        first.EndCancelled();
        importer.Tick();
        Assert.Equal("three", generator.Last("generate").Request.Value<string>("song"));
    }

    [Fact]
    public void AskingTwiceDoesNotStartAnew()
    {
        importer.ImportNow("one");
        importer.ImportNow("one");
        Assert.False(generator.Last("generate").IsCancelRequested);
        Assert.Equal(1, generator.Count("generate"));
    }

    [Fact]
    public void ThePlayerCanCancel()
    {
        importer.ImportNow("one");
        importer.SkipCurrent();
        generator.Last("generate").EndCancelled();
        importer.Tick();
        SongEntry song = importer.Find("one")!;
        Assert.False(importer.IsGenerating("one"));
        Assert.Equal(Importer.CancelledText, song.Failure);
        Assert.Equal("Try again", SongTexts.GenerateAction(song.State));
        Assert.Equal(1, generator.Count("generate"));
    }

    [Fact]
    public void ShowsWhyALevelFailed()
    {
        importer.ImportNow("one");
        generator.Last("generate").Fail("This song is too short.");
        importer.Tick();
        Assert.Equal("This song is too short.", importer.Find("one")!.Failure);
        Assert.False(importer.IsGenerating("one"));
    }

    [Fact]
    public void AnotherDifficultyStartsTheSongAnew()
    {
        importer.ImportNow("one");
        importer.SetSettings(importer.Settings.WithDifficulty("Hard"));
        FakeJob first = generator.Last("generate");
        Assert.True(first.IsCancelRequested);
        first.EndCancelled();
        importer.Tick();
        Assert.Equal("Hard", generator.Last("generate").Request.Value<string>("difficulty"));
        Assert.Equal("Hard", new SettingsFile(Path.Combine(folder.Path, "UserData", "AutoChart", "settings.json"))
            .ReadLevelSettings(SettingsTests.Description).Difficulty);
    }

    [Fact]
    public void AnotherDifficultyWaitsForTheNextRequest()
    {
        importer.ImportNow("one");
        generator.Last("generate").Succeed(new JObject { ["notes"] = 1 });
        importer.Tick();
        library.IsRefreshing = false;
        importer.SetSettings(importer.Settings.WithDifficulty("Hard"));
        importer.Tick();
        Assert.Equal(1, generator.Count("generate"));
        Assert.Equal(SongState.Waiting, importer.Find("one")!.State);

        importer.ImportNow("one");
        Assert.Equal("Hard", generator.Last("generate").Request.Value<string>("difficulty"));
    }

    [Fact]
    public void AllLevelsWaitWhileThePlayerChooses()
    {
        importer.SetGeneratesAllSongs(true);
        importer.Tick();
        FakeJob first = generator.Last("generate");
        importer.SetSettings(importer.Settings.WithDifficulty("Hard"));
        first.EndCancelled();
        importer.Tick();
        Assert.Equal(1, generator.Count("generate"));

        importer.ImportNow("two");
        generator.Last("generate").Succeed(new JObject { ["notes"] = 1 });
        importer.Tick();
        Assert.Equal("one", generator.Last("generate").Request.Value<string>("song"));
    }

    [Fact]
    public void WaitsForFreeStorage()
    {
        computer.Free = 1000;
        importer.ImportNow("one");
        Assert.Equal(0, generator.Count("generate"));
        Assert.Equal(Importer.LowStorageText, importer.Obstacle);
        Assert.False(importer.IsGenerating("one"));

        computer.Free = 50_000_000_000;
        importer.Tick();
        Assert.Equal(1, generator.Count("generate"));
        Assert.Equal("", importer.Obstacle);
    }

    [Fact]
    public void LoadsLevelsOnlyWhereItDoesNotDisturb()
    {
        library.CanRefresh = false;
        importer.ImportNow("one");
        generator.Last("generate").Succeed(new JObject { ["notes"] = 1 });
        importer.Tick();
        Assert.Equal(0, library.RefreshCount);
        library.CanRefresh = true;
        importer.Tick();
        Assert.Equal(1, library.RefreshCount);
    }

    [Fact]
    public void ALateSearchIsRepeated()
    {
        importer.Rescan();
        importer.Rescan();
        FakeJob second = generator.Last("findSongs");
        second.Succeed(new JObject { ["songs"] = new JArray("one") });
        importer.Tick();
        Assert.True(importer.IsSearching);
        Assert.NotSame(second, generator.Last("findSongs"));
    }

    [Fact]
    public void TakesTheSongOfALevel()
    {
        var taker = new SongTaker(generator, importer, folder.ModFolders());
        string requested = "";
        taker.Requested += song => requested = song;
        taker.Take("/levels/some level");
        generator.Last("takeSong").Succeed(new JObject { ["song"] = "taken" });
        taker.Tick();
        generator.Last("findSongs").Succeed(new JObject { ["songs"] = new JArray("one", "taken") });
        importer.Tick();
        Assert.Equal("taken", requested);
        Assert.False(taker.IsTaking);
        Assert.Equal("taken", generator.Last("generate").Request.Value<string>("song"));
    }

    [Fact]
    public void SaysWhyASongCouldNotBeTaken()
    {
        var taker = new SongTaker(generator, importer, folder.ModFolders());
        string message = "";
        taker.Failed += text => message = text;
        taker.Take("/levels/some level");
        generator.Last("takeSong").Fail("This level has no song file.");
        taker.Tick();
        Assert.Equal("This level has no song file.", message);
        Assert.False(taker.IsTaking);
    }
}
