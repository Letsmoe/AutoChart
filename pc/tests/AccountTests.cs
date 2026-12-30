using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

public sealed class AccountTests : IDisposable
{
    private readonly TemporaryFolder folder = new();
    private readonly FakeGenerator generator = new();
    private readonly FakeComputer computer = new();
    private readonly ModFolders folders;
    private readonly Importer importer;
    private readonly SettingsFile settings;
    private readonly Account account;

    public AccountTests()
    {
        folders = folder.ModFolders();
        settings = new SettingsFile(folders.Settings) { MusicFolder = "/music" };
        importer = new Importer(generator, new FakeQueue(), new FakeLibrary(), computer, folders, settings, new LevelSettings("Normal", null, [], ""));
        account = NewAccount();
    }

    public void Dispose()
    {
        folder.Dispose();
    }

    [Fact]
    public void AsksTheSiteForNothingWithoutAnAccount()
    {
        ScoreReports reports = NewReports(account);
        account.Tick();
        reports.Tick();
        Assert.Empty(generator.Jobs);
    }

    [Fact]
    public void ShowsACodeToEnterOnTheSite()
    {
        account.SignIn();
        Assert.True(account.IsSigningIn);
        Assert.Equal("...", SiteTexts.Code(account.Code));
        generator.Last("accountStartLink").Succeed(new JObject { ["code"] = "ABCD2345", ["secret"] = "secret" });
        account.Tick();
        Assert.Equal("ABCD-2345", SiteTexts.Code(account.Code));
        Assert.Equal("secret", generator.Last("accountWaitForLink").Request.Value<string>("secret"));
        FinishLink();
        Assert.True(account.IsSignedIn);
        Assert.False(account.IsSigningIn);
        Assert.Equal("Player", account.Name);
        Assert.Equal("key", NewAccount().Token);
    }

    [Fact]
    public void ThePlayerCanCancelSigningIn()
    {
        account.SignIn();
        account.CancelSignIn();
        generator.Last("accountStartLink").EndCancelled();
        account.Tick();
        Assert.False(account.IsSigningIn);
        Assert.False(account.IsSignedIn);
        Assert.Equal("", account.StatusText);
    }

    [Fact]
    public void OnlyDownloadsUntilThePlayerWantsMore()
    {
        SignIn();
        account.Tick();
        JObject request = generator.Last("accountSync").Request;
        Assert.True(request.Value<bool>("isDownloading"));
        Assert.False(request.Value<bool>("isUploading"));
        generator.Last("accountSync").Succeed(new JObject { ["text"] = "Up to date" });
        account.Tick();
        Assert.Equal("Up to date", account.StatusText);

        account.Tick();
        Assert.Equal(1, generator.Count("accountSync"));
        computer.Seconds += Account.SecondsBetweenSyncs;
        account.Tick();
        Assert.Equal(2, generator.Count("accountSync"));
    }

    [Fact]
    public void SyncsNothingWithBothSwitchesOff()
    {
        SignIn();
        account.SetDownloading(false);
        account.Tick();
        Assert.Equal(0, generator.Count("accountSync"));
        Assert.Equal(Account.SyncIsOffText, account.StatusText);
        account.SetUploading(true);
        account.Tick();
        Assert.True(generator.Last("accountSync").Request.Value<bool>("isUploading"));
    }

    [Fact]
    public void SyncsAgainAfterALevel()
    {
        SignIn();
        account.Tick();
        account.Pause();
        Assert.True(generator.Last("accountSync").IsCancelRequested);
        generator.Last("accountSync").EndCancelled();
        account.Tick();
        Assert.Equal(1, generator.Count("accountSync"));
        account.Resume();
        account.Tick();
        Assert.Equal(2, generator.Count("accountSync"));
    }

    [Fact]
    public void ForgetsAnAccountTheSiteNoLongerKnows()
    {
        SignIn();
        account.Tick();
        generator.Last("accountSync").Succeed(new JObject { ["isUnlinked"] = true });
        account.Tick();
        Assert.False(account.IsSignedIn);
        Assert.Equal(Account.UnlinkedText, account.StatusText);
        Assert.False(File.Exists(folders.Account));
    }

    [Fact]
    public void SigningOutEndsTheLinkAndDeletesUnsentPlays()
    {
        SignIn();
        ScoreReports reports = NewReports(account);
        TakePart(reports);
        Directory.CreateDirectory(folders.Plays);
        account.SignOut();
        Assert.Equal("key", generator.Last("accountEndLink").Request.Value<string>("token"));
        Assert.False(account.IsSignedIn);
        Assert.False(reports.TakesPart);
        Assert.False(Directory.Exists(folders.Plays));
        Assert.False(NewReports(account).TakesPart);
    }

    [Fact]
    public void KeepsNoPlayWithoutConsent()
    {
        SignIn();
        ScoreReports reports = NewReports(account);
        Assert.False(reports.TakesPart);
        reports.Add(Recording(), 1000);
        reports.Tick();
        Assert.Equal(0, generator.Count("keepPlay"));
        Assert.Equal("", reports.StatusText);

        generator.Last("accountPlays").Succeed(new JObject { ["takesPart"] = false });
        reports.Tick();
        Assert.False(reports.TakesPart);
        Assert.Equal("Leaderboards: autochart.dev/headset", reports.StatusText);
    }

    [Fact]
    public void KeepsAndSendsAPlayWithConsent()
    {
        SignIn();
        ScoreReports reports = NewReports(account);
        TakePart(reports);
        reports.Add(Recording(), 1000);
        reports.Tick();
        JObject request = generator.Last("keepPlay").Request;
        Assert.Equal(1000, request.Value<int>("score"));
        Assert.Equal("Community a v1", request.Value<string>("levelFolderName"));
        Assert.Equal(1, generator.Count("accountPlays"));
        generator.Last("keepPlay").Succeed(new JObject { ["isKept"] = true });
        reports.Tick();
        Assert.Equal(2, generator.Count("accountPlays"));
        Assert.Equal("Your scores are on leaderboards", reports.StatusText);
    }

    [Fact]
    public void WithdrawnConsentEndsTheRecording()
    {
        SignIn();
        ScoreReports reports = NewReports(account);
        TakePart(reports);
        computer.Seconds += ScoreReports.SecondsBetweenReports;
        reports.Tick();
        generator.Last("accountPlays").Succeed(new JObject { ["takesPart"] = false });
        reports.Tick();
        Assert.False(reports.TakesPart);
        Assert.False(NewReports(account).TakesPart);
    }

    [Fact]
    public void TellsWhoIsExcluded()
    {
        SignIn();
        ScoreReports reports = NewReports(account);
        reports.Tick();
        generator.Last("accountPlays").Succeed(new JObject { ["takesPart"] = false, ["isExcluded"] = true });
        reports.Tick();
        Assert.Equal("Excluded from leaderboards", reports.StatusText);
    }

    [Fact]
    public void RecordsAtMostSixtyFramesASecond()
    {
        PlayRecording recording = Recording();
        foreach (double seconds in Enumerable.Range(0, 145).Select(number => number / 144.0))
        {
            if (recording.IsFrameDue(seconds))
            {
                recording.Add(new PlayFrame { Seconds = seconds });
            }
        }
        Assert.InRange(recording.Frames.Length, 45, 61);
        int cut = recording.Add(new PlayEvent { Kind = PlayEventKind.Cut, NoteSeconds = 1 });
        recording.Rate(cut, 0.5f, 0.75f);
        PlayEvent rated = Assert.Single(recording.Events);
        Assert.Equal((0.5f, 0.75f, 1f), (rated.BeforeRating, rated.AfterRating, rated.NoteSeconds));
    }

    [Fact]
    public void ShowsTheOwnPlaceBelowTheBest()
    {
        var boards = new LevelBoards(generator, account);
        boards.Load(CommunityLevel.Read(SiteAnswers.Level("a")), "Hard", true);
        boards.Tick();
        FakeJob job = generator.Last("leaderboard");
        Assert.Equal("Hard", job.Request.Value<string>("difficulty"));
        Assert.False(job.Request.Value<bool>("isAmongFriends"));
        Assert.Equal("Hard, loading", SiteTexts.BoardState(boards.Board, boards.Failure, "Hard", false));
        IEnumerable<JObject> places = Enumerable.Range(1, 5).Select(Place);
        job.Succeed(new JObject { ["stars"] = 4.5, ["places"] = new JArray(places), ["own"] = Place(12) });
        boards.Tick();
        Assert.Equal("Hard, 4.50 stars", SiteTexts.BoardState(boards.Board, boards.Failure, "Hard", false));
        Assert.Equal([1, 2, 12], boards.Board!.PlacesFor(3).Select(place => place.Place));
        Assert.Equal([1, 2, 3, 4, 5, 12], boards.Board.PlacesFor(9).Select(place => place.Place));
    }

    [Fact]
    public void ABoardAmongFriendsNeedsAnAccount()
    {
        SignIn();
        var boards = new LevelBoards(generator, account);
        boards.Load(CommunityLevel.Read(SiteAnswers.Level("a")), "Hard", true);
        boards.Tick();
        FakeJob job = generator.Last("leaderboard");
        Assert.True(job.Request.Value<bool>("isAmongFriends"));
        job.Succeed(new JObject { ["stars"] = 4.5, ["places"] = new JArray() });
        boards.Tick();
        Assert.Equal("Hard, no scores among friends", SiteTexts.BoardState(boards.Board, boards.Failure, "Hard", true));
        Assert.Equal("Hard, no scores yet", SiteTexts.BoardState(boards.Board, boards.Failure, "Hard", false));
    }

    private static JObject Place(int place)
    {
        return new JObject { ["place"] = place, ["player"] = $"{place}. Player", ["score"] = "90.00%" };
    }

    private static PlayRecording Recording()
    {
        return new PlayRecording("Community a v1", "Hard", false, "1.47.0");
    }

    private Account NewAccount()
    {
        return new Account(generator, computer, folders, importer, settings);
    }

    private ScoreReports NewReports(Account player)
    {
        return new ScoreReports(generator, generator, computer, folders, player, "autochart.dev/headset");
    }

    private void SignIn()
    {
        account.SignIn();
        generator.Last("accountStartLink").Succeed(new JObject { ["code"] = "ABCD2345" });
        account.Tick();
        FinishLink();
    }

    // The sync starts with the tick after it.
    private void FinishLink()
    {
        account.Pause();
        generator.Last("accountWaitForLink").Succeed(new JObject { ["token"] = "key", ["name"] = "Player" });
        account.Tick();
        account.Resume();
    }

    private void TakePart(ScoreReports reports)
    {
        reports.Tick();
        generator.Last("accountPlays").Succeed(new JObject { ["takesPart"] = true });
        reports.Tick();
        Assert.True(reports.TakesPart);
    }
}
