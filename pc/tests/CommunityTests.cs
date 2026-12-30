using System;
using System.IO;
using System.Linq;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

// What the site and the native library would answer with.
internal static class SiteAnswers
{
    public static JObject Level(string id, bool isAiGenerated = false, string artist = "Somebody")
    {
        return new JObject
        {
            ["id"] = id,
            ["title"] = "Song " + id,
            ["artist"] = artist,
            ["mapper"] = "Mapper",
            ["mapperText"] = "By Mapper",
            ["licenceText"] = "",
            ["isAiGenerated"] = isAiGenerated,
            ["folderName"] = $"Community {id} v1",
            ["coverUrl"] = "cover of " + id,
            ["archiveSha256"] = "hash of " + id,
            ["seconds"] = 100,
            ["difficulties"] = new JArray(
                new JObject { ["name"] = "Easy", ["notes"] = "10 notes", ["notesPerSecond"] = 0.1 },
                new JObject { ["name"] = "Hard", ["notes"] = "30 notes", ["notesPerSecond"] = 0.3 }),
        };
    }

    public static JObject Page(bool hasMore, params JObject[] levels)
    {
        return new JObject { ["hasMore"] = hasMore, ["levels"] = new JArray(levels.Cast<object>().ToArray()) };
    }
}

public sealed class CommunityTests : IDisposable
{
    private readonly TemporaryFolder folder = new();
    private readonly FakeGenerator generator = new();
    private readonly FakeComputer computer = new();
    private readonly CommunityLibrary library;

    public CommunityTests()
    {
        library = new CommunityLibrary(generator, computer, folder.ModFolders());
    }

    public void Dispose()
    {
        folder.Dispose();
    }

    [Fact]
    public void AsksTheSiteForNothingBeforeTheFirstSearch()
    {
        library.Tick();
        Assert.Empty(generator.Jobs);
    }

    [Fact]
    public void ListsPageAfterPage()
    {
        Search("", SiteAnswers.Page(true, SiteAnswers.Level("a"), SiteAnswers.Level("b")));
        Assert.Equal(SearchState.HasMore, library.Levels.State);
        library.Levels.LoadMore();
        library.Tick();
        Assert.Equal(1, generator.Last("communitySearch").Request.Value<int>("page"));
        generator.Last("communitySearch").Succeed(SiteAnswers.Page(false, SiteAnswers.Level("b"), SiteAnswers.Level("c")));
        library.Tick();
        Assert.Equal(["Song a", "Song b", "Song c"], library.Levels.Found.Select(level => level.Title));
        Assert.Equal(SearchState.Complete, library.Levels.State);
    }

    [Fact]
    public void WaitsUntilThePlayerHasTyped()
    {
        library.Levels.Search("s");
        library.Tick();
        library.Levels.Search("so");
        library.Tick();
        Assert.Equal(0, generator.Count("communitySearch"));
        computer.Seconds += SiteSearch<CommunityLevel>.TypingPauseSeconds;
        library.Tick();
        Assert.Equal("so", generator.Last("communitySearch").Request.Value<string>("query"));
    }

    [Fact]
    public void AnOvertakenAnswerIsNotShown()
    {
        library.Levels.Search("");
        library.Tick();
        FakeJob first = generator.Last("communitySearch");
        library.Levels.Search("other");
        Assert.True(first.IsCancelRequested);
        first.Succeed(SiteAnswers.Page(false, SiteAnswers.Level("a")));
        library.Tick();
        Assert.Empty(library.Levels.Found);
        Assert.Equal(SearchState.Searching, library.Levels.State);
    }

    [Fact]
    public void AnswersStayFreshForAWhile()
    {
        Search("", SiteAnswers.Page(false, SiteAnswers.Level("a")));
        library.Levels.Search("");
        library.Tick();
        Assert.Equal(1, generator.Count("communitySearch"));
        computer.Seconds += SiteSearch<CommunityLevel>.AnswerLifetimeSeconds;
        library.Levels.Search("");
        library.Tick();
        Assert.Equal(2, generator.Count("communitySearch"));
    }

    [Fact]
    public void AFailedSearchCanBeTriedAgain()
    {
        library.Levels.Search("");
        library.Tick();
        generator.Last("communitySearch").Fail("No connection");
        library.Tick();
        SiteRow row = SiteTexts.LastRow(library.Levels, "levels")!;
        Assert.Equal("Tap to try again", row.Title);
        Assert.Equal("No connection", row.Detail);
        library.Levels.LoadMore();
        library.Tick();
        Assert.Equal(2, generator.Count("communitySearch"));
    }

    [Fact]
    public void ASearchGoesOnAfterALevel()
    {
        library.Levels.Search("");
        library.Tick();
        library.Pause();
        generator.Last("communitySearch").EndCancelled();
        library.Tick();
        library.Tick();
        Assert.Equal(1, generator.Count("communitySearch"));
        library.Resume();
        library.Tick();
        Assert.Equal(2, generator.Count("communitySearch"));
    }

    [Fact]
    public void LoadsEveryCoverOnce()
    {
        Search("", SiteAnswers.Page(false, SiteAnswers.Level("a"), SiteAnswers.Level("b")));
        FakeJob covers = generator.Last("communityCovers");
        Assert.Equal(2, covers.Request["covers"]!.Count());
        covers.Succeed(new JObject { ["loaded"] = new JArray(true, false) });
        library.Tick();
        library.Tick();
        Assert.EndsWith("Community a v1.jpg", library.CoverOf(library.Levels.Found[0]));
        Assert.EndsWith("cover.png", library.CoverOf(library.Levels.Found[1]));
        Assert.Equal(1, generator.Count("communityCovers"));
    }

    [Fact]
    public void InstallsOneLevelAfterTheOther()
    {
        Search("", SiteAnswers.Page(false, SiteAnswers.Level("a"), SiteAnswers.Level("b")));
        CommunityLevel first = library.Levels.Found[0];
        CommunityLevel second = library.Levels.Found[1];
        int installed = 0;
        library.Installed += () => installed++;
        library.Download(first);
        library.Download(second);
        library.Tick();
        Assert.True(library.IsDownloading(second));
        Assert.Equal(0, library.DownloadFraction(second));
        Assert.Equal("a", generator.Last("communityInstall").Request["level"]!.Value<string>("id"));
        Directory.CreateDirectory(library.FolderOf(first));
        File.WriteAllText(Path.Combine(library.FolderOf(first), "song.egg"), "");
        generator.Last("communityInstall").Succeed([]);
        library.Tick();
        Assert.Equal(1, installed);
        Assert.True(library.IsInstalled(first));
        Assert.EndsWith("song.egg", library.SongOf(first));
        Assert.Equal("b", generator.Last("communityInstall").Request["level"]!.Value<string>("id"));
        generator.Last("communityInstall").Fail("The download is damaged.");
        library.Tick();
        Assert.Equal("The download is damaged.", library.DownloadFailure(second));
        Assert.False(library.IsDownloading(second));
    }

    [Fact]
    public void AnInterruptedDownloadStartsAgainButACancelledOneDoesNot()
    {
        Search("", SiteAnswers.Page(false, SiteAnswers.Level("a")));
        CommunityLevel level = library.Levels.Found[0];
        library.Download(level);
        library.Tick();
        library.Pause();
        generator.Last("communityInstall").EndCancelled();
        library.Tick();
        library.Resume();
        library.Tick();
        Assert.Equal(2, generator.Count("communityInstall"));
        library.CancelDownload(level);
        generator.Last("communityInstall").EndCancelled();
        library.Tick();
        library.Tick();
        Assert.Equal(2, generator.Count("communityInstall"));
        Assert.Equal("", library.DownloadFailure(level));
    }

    [Theory]
    [InlineData("Easy", 0)]
    [InlineData("Normal", 0)]
    [InlineData("Hard", 1)]
    [InlineData("ExpertPlus", 1)]
    public void ChoosesTheClosestDifficulty(string wanted, int expected)
    {
        CommunityLevel level = CommunityLevel.Read(SiteAnswers.Level("a"));
        Assert.Equal(expected, level.ClosestDifficulty(wanted, ["Easy", "Normal", "Hard", "Expert", "ExpertPlus"]));
    }

    [Fact]
    public void LevelsMadeByAnAiAreMarked()
    {
        CommunityLevel generated = CommunityLevel.Read(SiteAnswers.Level("a", true));
        CommunityLevel mapped = CommunityLevel.Read(SiteAnswers.Level("b", false, ""));
        Assert.Equal("AI generated - Somebody", SiteTexts.LevelDetail(generated, false, false));
        Assert.Equal("Downloaded - AI generated - Somebody", SiteTexts.LevelDetail(generated, false, true));
        Assert.Equal("Downloading - Mapper", SiteTexts.LevelDetail(mapped, true, false));
        Assert.True(SettingsTests.Description.IsFolderOfSite(generated.FolderName));
        Assert.False(SettingsTests.Description.IsFolderOfSite("AutoChart Somebody - Song"));
    }

    [Fact]
    public void KnowsWhichLevelsAreInstalled()
    {
        Search("", SiteAnswers.Page(false, SiteAnswers.Level("a")));
        JObject request = generator.Last("communitySearch").Request;
        Assert.EndsWith("CustomLevels", request.Value<string>("levelsFolder"));
        Assert.EndsWith("community-versions.txt", request.Value<string>("versions"));
    }

    private void Search(string query, JObject answer)
    {
        library.Levels.Search(query);
        library.Tick();
        generator.Last("communitySearch").Succeed(answer);
        library.Tick();
    }
}
