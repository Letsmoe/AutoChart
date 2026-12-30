using System;
using System.Linq;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

public sealed class RaceTests : IDisposable
{
    private const string Hash = "hash of a";
    private const string Folder = "/levels/Community a v1";

    private readonly LinkedGame game = new();
    private readonly GhostRace race;
    private readonly CommunityLevel level = LinkedGame.Level("a");
    private int startCount;

    public RaceTests()
    {
        race = new GhostRace(game.Generator, game.Account, game.Computer);
    }

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void ListsFriendsBeforeOthersAndTheOwnBest()
    {
        race.LoadChoices(level, "Hard");
        race.Tick();
        Assert.Null(race.Choices);
        Assert.Equal("a", game.Generator.Last("raceChoices").Request.Value<string>("level"));
        game.Answer("raceChoices", new JObject
        {
            ["friends"] = new JArray(Opponent("p1", "Ben")),
            ["others"] = new JArray(Opponent("p2", "Mia")),
            ["own"] = Opponent("p3", "Player"),
        });
        race.Tick();
        Assert.Equal(["Ben", "Mia", "Your best"], race.Choices!.Listed().Select(entry => entry.Name));
        Assert.Equal("94%", race.Choices.Listed()[0].Opponent.AccuracyText);
    }

    [Fact]
    public void TheLevelStartsWhenTheReplayIsThere()
    {
        FakeReplay replay = ChooseWithReplay();
        Assert.Equal(("Ben", replay), race.GhostIn(Folder, "Hard"));
        Assert.Null(race.GhostIn(Folder, "Easy"));

        race.Prepare(Hash, "Hard", () => startCount++);
        race.Tick();
        Assert.True(replay.IsDisposed);
        Assert.Equal(0, startCount);
        FinishReplay();
        Assert.Equal(1, startCount);
        Assert.NotNull(race.GhostIn(Folder, "Hard"));
    }

    [Fact]
    public void WithoutAnOpponentTheLevelStartsAtOnce()
    {
        race.Prepare(Hash, "Hard", () => startCount++);
        Assert.Equal(1, startCount);
        Assert.Equal(0, game.Generator.Count("replay"));
    }

    [Fact]
    public void ASlowReplayDoesNotHoldTheLevelUp()
    {
        ChooseWithReplay();
        race.Prepare(Hash, "Hard", () => startCount++);
        race.Tick();
        game.Computer.Seconds += GhostRace.SecondsToWait;
        race.Tick();
        Assert.Equal(1, startCount);
        Assert.Null(race.GhostIn(Folder, "Hard"));
        FinishReplay();
        Assert.Equal(1, startCount);
    }

    [Fact]
    public void ALevelThePlayerLeftDoesNotStart()
    {
        ChooseWithReplay();
        race.Prepare(Hash, "Hard", () => startCount++);
        race.Tick();
        race.ForgetStart();
        FinishReplay();
        game.Computer.Seconds += GhostRace.SecondsToWait;
        race.Tick();
        Assert.Equal(0, startCount);
    }

    [Fact]
    public void AnotherChoiceGivesTheWaitingStartUp()
    {
        ChooseWithReplay();
        race.Prepare(Hash, "Hard", () => startCount++);
        race.Tick();
        race.Pause();
        FinishReplay();
        race.Resume();
        race.Tick();
        Assert.Equal(0, startCount);
    }

    [Fact]
    public void AReplayThatIsGoneSwitchesTheRaceOff()
    {
        race.Choose(level, "Hard", new RaceOpponent(Opponent("p1", "Ben")));
        race.Tick();
        game.Answer("replay", new JObject { ["refusal"] = "This replay is gone" });
        race.Tick();
        Assert.Null(race.OpponentOn(Hash, "Hard"));
        Assert.Equal("This replay is gone", race.Failure);
    }

    [Fact]
    public void AnotherAccountRacesNobody()
    {
        FakeReplay replay = ChooseWithReplay();
        game.Account.SignOut();
        Assert.Null(race.OpponentOn(Hash, "Hard"));
        Assert.True(replay.IsDisposed);
    }

    [Fact]
    public void TheGhostIsOnlyForItsOwnLevel()
    {
        FakeReplay replay = ChooseWithReplay();
        Assert.Equal(("Ben", replay), race.GhostIn(Folder, "Hard"));
        Assert.Null(race.GhostIn(Folder, "Easy"));
        Assert.Null(race.GhostIn("/levels/Community a v2", "Hard"));
        Assert.Null(race.GhostIn("", "Hard"));
    }

    [Fact]
    public void TheFriendWhoseScoreIsOpenedIsRaced()
    {
        race.ChooseFriend(level, "Hard", "Mia");
        race.Tick();
        race.Prepare(Hash, "Hard", () => startCount++);
        Assert.Equal(0, startCount);
        AnswerChoices();
        Assert.Equal("Mia", race.OpponentOn(Hash, "Hard")!.Name);
        race.Tick();
        FinishReplay();
        Assert.Equal(1, startCount);
        Assert.False(race.IsChoosingFriend);
    }

    [Fact]
    public void AFriendWithoutAReplayIsNotRaced()
    {
        ChooseWithReplay();
        race.ChooseFriend(level, "Hard", "Zoe");
        race.Tick();
        race.Prepare(Hash, "Hard", () => startCount++);
        AnswerChoices();
        Assert.Null(race.OpponentOn(Hash, "Hard"));
        Assert.Equal(1, startCount);
    }

    [Fact]
    public void ASlowAnswerAboutTheFriendDoesNotHoldTheLevelUp()
    {
        race.ChooseFriend(level, "Hard", "Mia");
        race.Tick();
        race.Prepare(Hash, "Hard", () => startCount++);
        game.Computer.Seconds += GhostRace.SecondsToWait;
        race.Tick();
        Assert.Equal(1, startCount);
        AnswerChoices();
        Assert.Null(race.OpponentOn(Hash, "Hard"));
    }

    [Fact]
    public void AnotherOpponentTakesThePlaceOfTheFriend()
    {
        race.ChooseFriend(level, "Hard", "Mia");
        race.Tick();
        ChooseWithReplay();
        AnswerChoices();
        Assert.Equal("Ben", race.OpponentOn(Hash, "Hard")!.Name);
    }

    private void AnswerChoices()
    {
        game.Answer("raceChoices", new JObject
        {
            ["friends"] = new JArray(Opponent("p1", "Ben"), Opponent("p2", "Mia")),
            ["others"] = new JArray(Opponent("p4", "Zoe")),
        });
        race.Tick();
    }

    private static JObject Opponent(string playId, string name)
    {
        return new JObject { ["playId"] = playId, ["name"] = name, ["accuracyText"] = "94%", ["linkCode"] = "" };
    }

    private FakeReplay ChooseWithReplay()
    {
        race.Choose(level, "Hard", new RaceOpponent(Opponent("p1", "Ben")));
        race.Tick();
        return FinishReplay();
    }

    private FakeReplay FinishReplay()
    {
        var replay = new FakeReplay();
        FakeJob job = game.Generator.Last("replay");
        job.Replay = replay;
        job.Succeed([]);
        race.Tick();
        return replay;
    }
}

public sealed class DareTests : IDisposable
{
    private readonly LinkedGame game = new();

    public void Dispose()
    {
        game.Dispose();
    }

    [Fact]
    public void ADareOpensOnce()
    {
        ScoreDares dares = NewDares();
        AnswerWithDare(dares, "monday");
        SentDare sent = dares.TakeSent()!;
        Assert.Equal("Ben dares you: 1000", sent.Notice);
        Assert.Equal("Hard", sent.Difficulty);
        Assert.Null(dares.TakeSent());

        ScoreDares nextStart = NewDares();
        AnswerWithDare(nextStart, "monday");
        Assert.Null(nextStart.Waiting);
        nextStart.Pause();
        nextStart.Resume();
        AnswerWithDare(nextStart, "tuesday");
        Assert.NotNull(nextStart.Waiting);
    }

    [Fact]
    public void AsksForNothingWithoutAnAccount()
    {
        using var unlinked = new LinkedGame(false);
        var dares = new ScoreDares(unlinked.Generator, unlinked.Account, unlinked.Computer, unlinked.Folders);
        dares.Tick();
        Assert.Empty(unlinked.Generator.Jobs);
    }

    [Fact]
    public void ALinkIsOnlyMadeWhenAskedFor()
    {
        ScoreDares dares = NewDares();
        dares.Tick();
        Assert.Equal(0, game.Generator.Count("dareLink"));
        dares.MakeLink("p3");
        Assert.True(dares.IsMakingLink);
        game.Answer("dareLink", new JObject { ["address"] = "autochart.dev/beat/abc" });
        dares.Tick();
        Assert.Equal("autochart.dev/beat/abc", dares.LinkAddress);
        dares.ForgetLink();
        Assert.Equal("", dares.LinkAddress);
    }

    private ScoreDares NewDares()
    {
        return new ScoreDares(game.Generator, game.Account, game.Computer, game.Folders);
    }

    private void AnswerWithDare(ScoreDares dares, string sentAt)
    {
        dares.Tick();
        dares.Tick();
        game.Answer("dareSent", new JObject
        {
            ["level"] = SiteAnswers.Level("a"),
            ["difficulty"] = "Hard",
            ["opponent"] = new JObject { ["playId"] = "p1", ["name"] = "Ben", ["linkCode"] = "d1", ["scoreToBeat"] = 1000 },
            ["sentAt"] = sentAt,
        });
        dares.Tick();
    }
}
