using System;
using System.Linq;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

public sealed class SongTextTests
{
    [Fact]
    public void RowsNameTheStateFirst()
    {
        Assert.Equal("Somebody", SongTexts.RowDetail(Song(SongState.Ready), false));
        Assert.Equal("Generating - Somebody", SongTexts.RowDetail(Song(SongState.Waiting), true));
        Assert.Equal("Level deleted - Somebody", SongTexts.RowDetail(Song(SongState.Removed), false));
        Assert.Equal("Not generated", SongTexts.RowDetail(Song(SongState.Failed, ""), false));
    }

    [Fact]
    public void ObstaclesReplaceTheWaitingText()
    {
        Assert.Equal("No level yet", SongTexts.State(Song(SongState.Waiting), ""));
        Assert.Equal(Importer.LowStorageText, SongTexts.State(Song(SongState.Waiting), Importer.LowStorageText));
        Assert.Equal("Too short.", SongTexts.State(Song(SongState.Failed), Importer.LowStorageText));
    }

    [Fact]
    public void LevelsOfOthersNameTheirDifficulties()
    {
        Assert.Equal("This map has Hard, Expert+", SongTexts.ExistingDifficulties(["Hard", "ExpertPlus"]));
        Assert.Equal("", SongTexts.ExistingDifficulties([]));
    }

    [Theory]
    [InlineData("", true)]
    [InlineData("  magic JAROSLAV ", true)]
    [InlineData("magic night", false)]
    public void SearchFindsEveryWord(string query, bool isFound)
    {
        Assert.Equal(isFound, SongTexts.Matches("Jaroslav Beck Magic", query));
    }

    [Fact]
    public void QueueContentKeepsTextsThatLookLikeDates()
    {
        QueueContent content = QueueContent.Parse(
            """
            {"songs":[{"path":"C:\\Songs\\ä.mp3","title":"2020-01-01T00:00:00","artist":"","state":"Ready","failure":"","levelFolder":"L"}],
             "next":null,"isNextRequested":false}
            """);
        Assert.Equal("2020-01-01T00:00:00", content.Songs[0].Title);
        Assert.Same(content.Songs[0], content.Find(@"C:\Songs\ä.mp3"));
        Assert.Null(content.Next);
    }

    private static SongEntry Song(SongState state, string artist = "Somebody")
    {
        return new SongEntry("song.mp3", "Song", artist, state, "Too short.", "/levels/song");
    }
}

public sealed class CoverFinderTests
{
    private readonly FakeGenerator generator = new();
    private readonly ModFolders folders = new("AutoChart", "/game", "/game/levels", "/private");
    private readonly CoverFinder covers;

    public CoverFinderTests()
    {
        covers = new CoverFinder(generator, folders);
    }

    [Fact]
    public void PreparesTheSongsLookedAtLastFirst()
    {
        foreach (int number in Enumerable.Range(0, 20))
        {
            Assert.Equal(folders.DefaultCover, covers.CoverOf($"song {number}"));
        }
        covers.Tick();
        JToken songs = generator.Last("covers").Request["songs"]!;
        Assert.Equal(12, songs.Count());
        Assert.Equal("song 8", songs[0]!.Value<string>("song"));
    }

    [Fact]
    public void KnowsWhichSongsHaveACover()
    {
        covers.CoverOf("with");
        covers.CoverOf("without");
        covers.Tick();
        FakeJob job = generator.Last("covers");
        job.Succeed(new JObject { ["found"] = new JArray(true, false) });
        covers.Tick();
        Assert.Equal(job.Request["songs"]![0]!.Value<string>("cover"), covers.CoverOf("with"));
        Assert.Equal(folders.DefaultCover, covers.CoverOf("without"));
        covers.Tick();
        Assert.Equal(1, generator.Count("covers"));
    }

    [Fact]
    public void GoesOnAfterALevel()
    {
        covers.CoverOf("song");
        covers.Tick();
        covers.Pause();
        generator.Last("covers").EndCancelled();
        covers.Tick();
        Assert.Equal(1, generator.Count("covers"));
        covers.Resume();
        covers.Tick();
        Assert.Equal(2, generator.Count("covers"));
    }
}

public sealed class PreviewLoaderTests
{
    [Fact]
    public void PlaysOnlyTheSongAskedForLast()
    {
        var generator = new FakeGenerator();
        var loader = new PreviewLoader(generator);
        PreviewSound? sound = null;
        loader.Loaded += loaded => sound = loaded;
        loader.Load("first");
        FakeJob first = generator.Last("preview");
        loader.Load("second");
        Assert.True(first.IsDisposed);
        generator.Last("preview").Succeed(new JObject { ["sampleRate"] = 48000 }, [0.5f, -0.5f]);
        loader.Tick();
        Assert.Equal(48000, sound!.SampleRate);
        Assert.Equal([0.5f, -0.5f], sound.Samples);
    }

    [Fact]
    public void StaysSilentWithoutASound()
    {
        var generator = new FakeGenerator();
        var loader = new PreviewLoader(generator);
        loader.Loaded += _ => throw new InvalidOperationException();
        loader.Load("song");
        generator.Last("preview").Fail("No sound.");
        loader.Tick();
        Assert.True(generator.Last("preview").IsDisposed);
    }
}
