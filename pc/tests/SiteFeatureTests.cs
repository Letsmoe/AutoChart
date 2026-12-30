using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

public sealed class SiteQuestionTests : IDisposable
{
    private readonly LinkedGame game = new();
    private readonly SiteQuestion question;

    public SiteQuestionTests()
    {
        question = new SiteQuestion(game.Generator, game.Account, "friendList");
    }

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void AnInterruptedQuestionIsAskedAgain()
    {
        question.Ask([]);
        question.Tick();
        Assert.Equal("key", game.Generator.Last("friendList").Request.Value<string>("token"));
        question.Pause();
        game.Generator.Last("friendList").EndCancelled();
        question.Tick();
        Assert.True(question.IsOpen);
        Assert.Equal(1, game.Generator.Count("friendList"));
        question.Resume();
        question.Tick();
        Assert.Equal(2, game.Generator.Count("friendList"));
    }

    [Fact]
    public void AFailureKeepsTheLastAnswer()
    {
        question.Ask([]);
        question.Tick();
        game.Answer("friendList", new JObject { ["number"] = 1 });
        question.Tick();
        question.Ask([]);
        question.Tick();
        game.Generator.Last("friendList").Fail("No connection");
        question.Tick();
        Assert.Equal("No connection", question.Failure);
        Assert.Equal(1, question.Answer!.Value<int>("number"));
    }

    [Fact]
    public void ASiteThatDoesNotKnowTheGameEndsTheLink()
    {
        question.Ask([]);
        question.Tick();
        game.Answer("friendList", new JObject { ["isUnlinked"] = true });
        question.Tick();
        Assert.False(game.Account.IsSignedIn);
        Assert.Equal(Account.UnlinkedText, question.Failure);
    }
}

public sealed class PlaylistTests : IDisposable
{
    private readonly LinkedGame game = new();
    private readonly FakeDownloads downloads = new();
    private readonly PlaylistLibrary library;

    public PlaylistTests()
    {
        library = new PlaylistLibrary(game.Generator, game.Account, game.Computer, game.Community, game.Folders, game.Generator,
            () => downloads);
        game.Generator.Answers["downloadedText"] = new JObject { ["text"] = "0 of 2 downloaded" };
    }

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void DownloadsOneLevelAfterTheOther()
    {
        LoadPlaylist();
        Playlist playlist = Assert.Single(library.Playlists);
        Assert.Equal(("Evening", "2 levels"), (playlist.Title, playlist.CountText));
        Assert.True(downloads.Commands[^1].Value<bool>("isAutomatic"));
        Assert.True(game.Community.IsDownloading(playlist.Levels[0]));
        Assert.False(game.Community.IsDownloading(playlist.Levels[1]));
        PlaylistStanding standing = library.StandingOf(playlist);
        Assert.Equal("Downloading, 1 of 2", library.TextOf(standing));

        game.Community.Tick();
        game.Install(playlist.Levels[0]);
        game.Answer("communityInstall", []);
        game.Community.Tick();
        Assert.True(game.Community.IsDownloading(playlist.Levels[1]));
        // One is there and a quarter of the other.
        Assert.Equal(0.625, library.FractionOf(library.StandingOf(playlist)));
    }

    [Fact]
    public void ACancelledPlaylistStops()
    {
        LoadPlaylist();
        library.CancelDownload(library.Playlists[0]);
        Assert.False(game.Community.HasDownloads);
        Assert.Contains(downloads.Commands, command => command.Value<string>("command") == "stop");
        Assert.Equal("0 of 2 downloaded", library.TextOf(library.StandingOf(library.Playlists[0])));
    }

    [Fact]
    public void AFailureIsShownInsteadOfTheCount()
    {
        LoadPlaylist();
        game.Community.Tick();
        game.Generator.Last("communityInstall").Fail("No connection");
        game.Community.Tick();
        Assert.Equal("No connection", library.TextOf(library.StandingOf(library.Playlists[0])));
        Assert.False(game.Community.HasDownloads);
    }

    [Fact]
    public void NothingComesByItselfWithDownloadsSwitchedOff()
    {
        game.Settings.SyncIsDownloading = false;
        LoadPlaylist();
        Assert.False(downloads.Commands[^1].Value<bool>("isAutomatic"));
    }

    [Fact]
    public void AnotherAccountHasOtherPlaylists()
    {
        LoadPlaylist();
        game.Account.SignOut();
        Assert.Empty(library.Playlists);
        library.Tick();
        Assert.Equal(1, game.Generator.Count("playlists"));
    }

    private void LoadPlaylist()
    {
        library.Tick();
        library.Tick();
        game.Answer("playlists", new JObject
        {
            ["playlists"] = new JArray(new JObject
            {
                ["id"] = "p",
                ["title"] = "Evening",
                ["countText"] = "2 levels",
                ["levels"] = new JArray(SiteAnswers.Level("a"), SiteAnswers.Level("b")),
            }),
        });
        library.Tick();
    }

    // Answers with one level after the other until it is told to stop.
    private sealed class FakeDownloads : IPlaylistDownloads
    {
        private readonly Queue<JObject> waiting = new([SiteAnswers.Level("a"), SiteAnswers.Level("b")]);

        public List<JObject> Commands { get; } = [];

        public JObject Send(JObject command)
        {
            Commands.Add(command);
            string name = command.Value<string>("command")!;
            if (name == "stop")
            {
                waiting.Clear();
            }
            var answer = new JObject { ["waiting"] = new JArray(waiting.Select(level => level["folderName"]!)) };
            if (name == "next" && waiting.Count > 0)
            {
                answer["next"] = waiting.Dequeue();
            }
            return answer;
        }

        public void Dispose()
        {
        }
    }
}

public sealed class ChallengeTests : IDisposable
{
    private readonly LinkedGame game = new();
    private readonly WeeklyChallenge challenge;
    private string refusal = "";

    public ChallengeTests()
    {
        challenge = new WeeklyChallenge(game.Generator, game.Account, game.Computer, game.Folders);
    }

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void AVoteCountsOnceTheSiteTookIt()
    {
        Load(new JObject { ["vote"] = "", ["ownLevel"] = "b" });
        Assert.Equal(["a", "b"], challenge.Current!.Entries.Select(entry => entry.Level.Id));
        Assert.True(challenge.CanVoteFor(LinkedGame.Level("a")));
        Assert.False(challenge.CanVoteFor(LinkedGame.Level("b")));
        Assert.False(challenge.CanVoteFor(LinkedGame.Level("c")));

        challenge.Vote(LinkedGame.Level("a"), text => refusal = text);
        Assert.False(challenge.IsVotedFor(LinkedGame.Level("a")));
        game.Answer("challengeVote", new JObject { ["vote"] = "a" });
        challenge.Tick();
        Assert.True(challenge.IsVotedFor(LinkedGame.Level("a")));
    }

    [Fact]
    public void ARefusalReachesThePlayer()
    {
        Load(new JObject { ["vote"] = "", ["ownLevel"] = "" });
        challenge.Vote(LinkedGame.Level("a"), text => refusal = text);
        game.Generator.Last("challengeVote").Fail("Voting is over");
        challenge.Tick();
        Assert.Equal("Voting is over", refusal);
        Assert.False(challenge.IsVotedFor(LinkedGame.Level("a")));
    }

    [Fact]
    public void NobodyVotesWithoutABallot()
    {
        Load(null);
        Assert.False(challenge.CanVoteFor(LinkedGame.Level("a")));
    }

    [Fact]
    public void AnAnswerStaysFreshForTheSameAccount()
    {
        Load(null);
        challenge.Refresh();
        challenge.Tick();
        Assert.Equal(1, game.Generator.Count("challenge"));
        game.Account.SignOut();
        challenge.Refresh();
        challenge.Tick();
        Assert.Equal(2, game.Generator.Count("challenge"));
        game.Computer.Seconds += WeeklyChallenge.AnswerLifetimeSeconds;
    }

    [Fact]
    public void AFailureHidesIt()
    {
        challenge.Refresh();
        challenge.Tick();
        game.Generator.Last("challenge").Fail("No connection");
        challenge.Tick();
        Assert.Null(challenge.Current);
    }

    private void Load(JObject? ballot)
    {
        challenge.Refresh();
        challenge.Tick();
        var answer = new JObject
        {
            ["challenge"] = new JObject
            {
                ["title"] = "Week 1",
                ["isVoting"] = true,
                ["entries"] = new JArray(Entry("a"), Entry("b")),
            },
        };
        if (ballot != null)
        {
            answer["ballot"] = ballot;
        }
        game.Answer("challenge", answer);
        challenge.Tick();
    }

    private static JObject Entry(string id)
    {
        return new JObject { ["level"] = SiteAnswers.Level(id), ["text"] = "" };
    }
}

public sealed class FriendTests : IDisposable
{
    private readonly LinkedGame game = new();
    private readonly FriendLibrary library;

    public FriendTests()
    {
        library = new FriendLibrary(game.Generator, game.Account, game.Computer, game.Folders);
    }

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void ListsFriendsAndRequests()
    {
        library.Tick();
        Assert.Empty(game.Generator.Jobs);
        LoadList();
        Assert.True(library.IsListed);
        Person friend = Assert.Single(library.Friends);
        Assert.Equal(("Ben", "B", Relation.Friends), (friend.Name, friend.Letter, friend.Relation));
        Assert.Equal(0xFF123456u, friend.Color);
        Assert.Equal(Relation.Received, Assert.Single(library.Requests).Relation);
        library.Refresh();
        library.Tick();
        Assert.Equal(1, game.Generator.Count("friendList"));
    }

    [Fact]
    public void AnotherFriendsScoresDoNotShow()
    {
        library.Open(new Person(Player("f1", "Ben"), Relation.Friends));
        library.Tick();
        JObject request = game.Generator.Last("friendPlays").Request;
        Assert.Equal(("f1", "Ben"), (request.Value<string>("friend"), request.Value<string>("name")));
        game.Answer("friendPlays", new JObject
        {
            ["plays"] = new JArray(new JObject { ["level"] = SiteAnswers.Level("a"), ["difficulty"] = "Hard", ["text"] = "Hard: Ben 94%" }),
        });
        library.Tick();
        Assert.Equal("Hard: Ben 94%", Assert.Single(library.Plays!).Text);
        library.Open(new Person(Player("f2", "Carl"), Relation.Friends));
        Assert.Null(library.Plays);
        Assert.True(library.IsLoadingPlays);
    }

    [Fact]
    public void SearchesOnceThePlayerHasTyped()
    {
        library.Search("B");
        library.Search("Be");
        library.Tick();
        Assert.True(library.IsSearching);
        Assert.Equal(0, game.Generator.Count("friendSearch"));
        game.Computer.Seconds += FriendLibrary.TypingPauseSeconds;
        library.Tick();
        library.Tick();
        FakeJob search = game.Generator.Last("friendSearch");
        Assert.Equal("Be", search.Request.Value<string>("name"));
        JObject found = Player("f1", "Ben");
        found["relation"] = "Sent";
        search.Succeed(new JObject { ["players"] = new JArray(found) });
        library.Tick();
        Assert.Equal(Relation.Sent, Assert.Single(library.Found).Relation);
        Assert.False(library.IsSearching);
    }

    [Fact]
    public void TheListIsReadAgainAfterAnAction()
    {
        LoadList();
        library.Act("f2", FriendAction.Accept);
        library.Act("f2", FriendAction.Decline);
        library.Tick();
        FakeJob act = game.Generator.Last("friendAct");
        Assert.Equal(("f2", "Accept"), (act.Request.Value<string>("player"), act.Request.Value<string>("action")));
        act.Succeed([]);
        library.Tick();
        library.Tick();
        Assert.Equal(1, game.Generator.Count("friendAct"));
        Assert.Equal(2, game.Generator.Count("friendList"));
    }

    [Fact]
    public void AnOldSiteOffersNoFriends()
    {
        library.Refresh();
        library.Tick();
        game.Answer("friendList", new JObject { ["isOffered"] = false });
        library.Tick();
        Assert.False(library.IsListed);
        Assert.Equal("", library.ListFailure);
    }

    [Fact]
    public void SigningOutForgetsTheFriends()
    {
        LoadList();
        game.Account.SignOut();
        Assert.False(library.IsListed);
        Assert.Empty(library.Friends);
        library.Refresh();
        library.Search("Ben");
        game.Computer.Seconds += FriendLibrary.TypingPauseSeconds;
        library.Tick();
        library.Tick();
        Assert.Equal(1, game.Generator.Count("friendList"));
        Assert.Equal(0, game.Generator.Count("friendSearch"));
    }

    private static JObject Player(string id, string name)
    {
        return new JObject { ["id"] = id, ["name"] = name, ["letter"] = (int)name[0], ["color"] = 0xFF123456u };
    }

    private void LoadList()
    {
        library.Refresh();
        library.Tick();
        game.Answer("friendList", new JObject
        {
            ["isOffered"] = true,
            ["friends"] = new JArray(Player("f1", "Ben")),
            ["requests"] = new JArray(Player("f2", "Carl")),
        });
        library.Tick();
    }
}
