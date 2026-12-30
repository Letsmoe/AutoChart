using System;
using System.Linq;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

public sealed class CommunityListTests : IDisposable
{
    private readonly LinkedGame game = new();
    private readonly PlaylistLibrary playlists;
    private readonly WeeklyChallenge challenge;
    private readonly CommunityList list;

    public CommunityListTests()
    {
        playlists = new PlaylistLibrary(game.Generator, game.Account, game.Computer, game.Community, game.Folders, game.Generator,
            () => new IdleDownloads());
        challenge = new WeeklyChallenge(game.Generator, game.Account, game.Computer, game.Folders);
        list = new CommunityList(game.Community, playlists, challenge);
    }

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void TheListAlwaysStaysTheOverview()
    {
        LoadAll();
        string[] overview = ["Weekly challenge", "Evening", "Song a", "Song b"];
        Assert.Equal(overview, list.Rows.Select(row => row.Title));
        list.Select(1);
        list.Update();
        Assert.Equal(overview, list.Rows.Select(row => row.Title));
        Assert.Equal((1, "Evening"), (list.SelectedRow, list.ShownPlaylist!.Title));
    }

    [Fact]
    public void ALevelOfAPlaylistLeadsBackToIt()
    {
        LoadAll();
        list.Select(1);
        list.SelectHeld(1);
        list.Update();
        Assert.Null(list.ShownPlaylist);
        Assert.Equal(("d", true, false), (list.Level!.Id, list.IsLevelOfCollection, list.IsLevelOfChallenge));
        Assert.Equal(1, list.SelectedRow);
        list.GoBack();
        Assert.Equal("Evening", list.ShownPlaylist!.Title);
        list.Select(2);
        Assert.Equal(("a", false), (list.Level!.Id, list.IsLevelOfCollection));
    }

    [Fact]
    public void TheChallengeOpensByItselfOnlyBeforeAChoice()
    {
        LoadLevels();
        list.Update();
        Assert.Equal("a", list.Level!.Id);
        LoadChallenge();
        list.Update();
        Assert.Equal(("Week 1", 0), (list.ShownChallenge!.Title, list.SelectedRow));
        list.SelectHeld(0);
        list.Update();
        Assert.Equal(("e", true), (list.Level!.Id, list.IsLevelOfChallenge));
    }

    [Fact]
    public void AKeptLevelStaysWhenTheChallengeArrives()
    {
        LoadLevels();
        list.Update();
        list.Keep();
        LoadChallenge();
        list.Update();
        Assert.Null(list.ShownChallenge);
        Assert.Equal("a", list.Level!.Id);
    }

    [Fact]
    public void ASearchIsForAllLevels()
    {
        LoadAll();
        list.Select(0);
        game.Community.Levels.Search("song");
        list.Update();
        Assert.Equal(["Loading levels"], list.Rows.Select(row => row.Title));
        Assert.Null(list.ShownChallenge);
        Assert.False(list.IsLevelOfCollection);
    }

    [Fact]
    public void AnOpenedDareIsNotReplaced()
    {
        LoadAll();
        list.Select(1);
        list.OpenLevel(LinkedGame.Level("z"));
        list.Update();
        Assert.Equal(("z", -1), (list.Level!.Id, list.SelectedRow));
        Assert.Null(list.ShownPlaylist);
    }

    private void LoadAll()
    {
        LoadLevels();
        LoadPlaylists();
        LoadChallenge();
        list.Update();
    }

    private void LoadLevels()
    {
        game.Community.Levels.Search("");
        game.Community.Tick();
        game.Answer("communitySearch", SiteAnswers.Page(false, SiteAnswers.Level("a"), SiteAnswers.Level("b")));
        game.Community.Tick();
    }

    private void LoadPlaylists()
    {
        playlists.Tick();
        playlists.Tick();
        var evening = new JObject
        {
            ["id"] = "p",
            ["title"] = "Evening",
            ["countText"] = "2 levels",
            ["levels"] = new JArray(SiteAnswers.Level("c"), SiteAnswers.Level("d")),
        };
        game.Answer("playlists", new JObject { ["playlists"] = new JArray { evening } });
        playlists.Tick();
    }

    private void LoadChallenge()
    {
        challenge.Refresh();
        challenge.Tick();
        var entry = new JObject { ["level"] = SiteAnswers.Level("e"), ["text"] = "" };
        var week = new JObject { ["title"] = "Week 1", ["isVoting"] = true, ["entries"] = new JArray { entry } };
        game.Answer("challenge", new JObject { ["challenge"] = week });
        challenge.Tick();
    }

    private sealed class IdleDownloads : IPlaylistDownloads
    {
        public JObject Send(JObject command)
        {
            return new JObject { ["waiting"] = new JArray() };
        }

        public void Dispose()
        {
        }
    }
}

public sealed class FriendListTests : IDisposable
{
    private readonly LinkedGame game = new();
    private readonly FriendLibrary friends;
    private readonly FriendList list;

    public FriendListTests()
    {
        friends = new FriendLibrary(game.Generator, game.Account, game.Computer, game.Folders);
        list = new FriendList(friends, game.Account, game.Community, "site.example");
    }

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void TheFirstRequestIsSelected()
    {
        LoadFriends();
        Assert.Equal(["Carl", "Ben", "Dora"], list.Rows.Select(row => row.Title));
        Assert.Equal((0, FriendRowKind.Request), (list.SelectedRow, list.Selected!.Kind));
        Assert.Null(list.Friend);
        friends.Tick();
        Assert.Equal(0, game.Generator.Count("friendPlays"));
    }

    [Fact]
    public void AFriendsScoresAreOnTheCard()
    {
        LoadFriends();
        Assert.True(list.Select(1));
        LoadPlays("a");
        Assert.Equal(3, list.Rows.Count);
        Assert.Equal("a", Assert.Single(list.Plays).Level.Id);
        list.SelectPlay(0);
        list.Update();
        Assert.Equal("a", list.OpenPlay!.Level.Id);
        Assert.Equal(1, list.SelectedRow);
        list.GoBack();
        Assert.Null(list.OpenPlay);
        Assert.Equal("Ben", list.Friend!.Name);
    }

    [Fact]
    public void AnotherFriendTakesTheLevelsPlace()
    {
        LoadFriends();
        list.Select(1);
        LoadPlays("a");
        list.SelectPlay(0);
        list.Select(2);
        list.Update();
        Assert.Null(list.OpenPlay);
        Assert.Empty(list.Plays);
        Assert.Equal("Dora", list.Friend!.Name);
    }

    [Fact]
    public void ScoresThatFailedAreLoadedAgain()
    {
        LoadFriends();
        list.Select(1);
        friends.Tick();
        game.Generator.Last("friendPlays").Fail("No connection");
        friends.Tick();
        list.Update();
        friends.Tick();
        Assert.Equal(1, game.Generator.Count("friendPlays"));
        list.SelectPlay(0);
        friends.Tick();
        Assert.Equal(2, game.Generator.Count("friendPlays"));
        Assert.Null(list.OpenPlay);
    }

    [Fact]
    public void WithoutAnAccountThereIsOnlyAHint()
    {
        game.Account.SignOut();
        list.Update();
        Assert.Equal("Link an account first", Assert.Single(list.Rows).Detail);
        Assert.False(list.Select(0));
        Assert.Null(list.Selected);
    }

    [Fact]
    public void ASearchListsKnownFriendsFirst()
    {
        LoadFriends();
        friends.Search("ben");
        list.Update();
        Assert.Equal(["Ben", "Searching"], list.Rows.Select(row => row.Title));
        game.Computer.Seconds += FriendLibrary.TypingPauseSeconds;
        friends.Tick();
        friends.Tick();
        game.Answer("friendSearch", new JObject { ["players"] = new JArray(Player("f1", "Ben"), Player("f9", "Benno")) });
        friends.Tick();
        list.Update();
        Assert.Equal([FriendRowKind.Friend, FriendRowKind.Player], list.Rows.Select(row => row.Kind));
    }

    private static JObject Player(string id, string name)
    {
        return new JObject { ["id"] = id, ["name"] = name, ["letter"] = (int)name[0], ["color"] = 0xFF123456u, ["relation"] = "None" };
    }

    private void LoadFriends()
    {
        friends.Refresh();
        friends.Tick();
        game.Answer("friendList", new JObject
        {
            ["isOffered"] = true,
            ["friends"] = new JArray(Player("f1", "Ben"), Player("f3", "Dora")),
            ["requests"] = new JArray(Player("f2", "Carl")),
        });
        friends.Tick();
        list.Update();
    }

    private void LoadPlays(string levelId)
    {
        friends.Tick();
        var play = new JObject { ["level"] = SiteAnswers.Level(levelId), ["difficulty"] = "Hard", ["text"] = "Hard: Ben 94%" };
        game.Answer("friendPlays", new JObject { ["plays"] = new JArray { play } });
        friends.Tick();
        list.Update();
    }
}
