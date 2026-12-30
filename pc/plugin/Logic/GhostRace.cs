using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// The recorded play of an opponent.
public interface IReplay : IDisposable
{
    // Mirrored for a player of the other hand. Only counts the notes that are due from startSeconds on.
    IGhost OpenGhost(bool isLeftHanded, double startSeconds);
}

public interface IGhost : IDisposable
{
    GhostMoment At(double seconds);

    // Metres to raise the ghost for a player whose three rows of notes are at these heights, the bottom one first.
    float HeightFor(float[] rowHeights);
}

// That of autochart_ghost.h.
[StructLayout(LayoutKind.Sequential)]
public struct GhostMoment
{
    public PlayPose LeftSaber;
    public PlayPose RightSaber;
    // 0 while there is nothing to show.
    public int IsShown;
    public int Score;
}

// Somebody to race, or who dares the player.
public sealed class RaceOpponent
{
    public RaceOpponent(JToken content)
    {
        PlayId = JsonText.TextOf(content["playId"]);
        Name = JsonText.TextOf(content["name"]);
        AccuracyText = JsonText.TextOf(content["accuracyText"]);
        LinkCode = JsonText.TextOf(content["linkCode"]);
        ScoreToBeat = content.Value<int?>("scoreToBeat");
    }

    public string PlayId { get; }

    public string Name { get; }

    public string AccuracyText { get; }

    // Of a dare; empty for others.
    public string LinkCode { get; }

    // Only of a dare.
    public int? ScoreToBeat { get; }
}

public sealed class RaceChoices
{
    public RaceChoices(JObject content)
    {
        Friends = content["friends"]!.Select(opponent => new RaceOpponent(opponent)).ToList();
        Others = content["others"]!.Select(opponent => new RaceOpponent(opponent)).ToList();
        if (content["own"] != null)
        {
            Own = new RaceOpponent(content["own"]!);
        }
    }

    public IReadOnlyList<RaceOpponent> Friends { get; }

    public IReadOnlyList<RaceOpponent> Others { get; }

    // The player's best run, if it can be raced.
    public RaceOpponent? Own { get; }

    // Friends first, then the leaderboard, then the player's own best.
    public IReadOnlyList<(RaceOpponent Opponent, string Name)> Listed()
    {
        var listed = Friends.Concat(Others).Select(opponent => (opponent, opponent.Name)).ToList();
        if (Own != null)
        {
            listed.Add((Own, "Your best"));
        }
        return listed;
    }
}

// Whom the player races, and the replay for it. Kept in memory only, until the game is closed.
public sealed class GhostRace
{
    // The level starts without a ghost when the replay is not there by then.
    public const double SecondsToWait = 8;

    private readonly IGenerator generator;
    private readonly Account account;
    private readonly IComputer computer;
    private readonly SiteQuestion choiceLoader;
    private readonly JobSlot replayLoader;
    private Choice? chosen;
    // Whose replay is loaded; null unless one is wanted.
    private Choice? wanted;
    // The friend to race as soon as the site has told whom one may race.
    private WantedFriend? wantedFriend;
    private Action? waitingStart;
    private double giveUpAt;
    private string replayFailure = "";
    private bool isPaused;

    public GhostRace(IGenerator generator, Account account, IComputer computer)
    {
        this.generator = generator;
        this.account = account;
        this.computer = computer;
        replayLoader = new JobSlot(generator);
        choiceLoader = new SiteQuestion(generator, account, "raceChoices");
        choiceLoader.Answered += FinishChoices;
        account.Forgotten += Forget;
    }

    public event Action? Changed;

    // Null until they are loaded.
    public RaceChoices? Choices { get; private set; }

    // Empty unless the last request failed.
    public string Failure => choiceLoader.Failure + replayFailure;

    // Asks the site whom the player may race.
    public void LoadChoices(CommunityLevel level, string difficulty)
    {
        Choices = null;
        replayFailure = "";
        choiceLoader.Ask(new JObject { ["level"] = level.Id, ["difficulty"] = difficulty });
    }

    public bool IsChoosingFriend => wantedFriend != null;

    // Races the friend if they have a replay there, else nobody.
    public void ChooseFriend(CommunityLevel level, string difficulty, string name)
    {
        SetChosen(null);
        LoadChoices(level, difficulty);
        wantedFriend = new WantedFriend(level, difficulty, name);
        Changed?.Invoke();
    }

    public void StopChoosingFriend()
    {
        wantedFriend = null;
    }

    public void Choose(CommunityLevel level, string difficulty, RaceOpponent opponent)
    {
        SetChosen(new Choice(level, difficulty, opponent));
        RequestReplay();
        Changed?.Invoke();
    }

    public void SwitchOff()
    {
        SetChosen(null);
        Changed?.Invoke();
    }

    // Null if nobody is raced on this difficulty.
    public RaceOpponent? OpponentOn(string levelHash, string difficulty)
    {
        if (chosen == null || !chosen.IsOn(levelHash, difficulty))
        {
            return null;
        }
        return chosen.Opponent;
    }

    // Who is raced in the level that is installed in this folder, and their replay. Null unless it is there.
    public (string Name, IReplay Replay)? GhostIn(string levelFolder, string difficulty)
    {
        bool isRaced = chosen != null && chosen.Level.FolderName == Path.GetFileName(levelFolder) && chosen.Difficulty == difficulty;
        if (!isRaced || chosen!.Replay == null)
        {
            return null;
        }
        return (chosen.Opponent.Name, chosen.Replay);
    }

    // Loads the replay anew and then calls start once, also when that fails or takes too long. A player who goes to
    // something else meanwhile has to give the start up.
    public void Prepare(string levelHash, string difficulty, Action start)
    {
        bool isRaced = OpponentOn(levelHash, difficulty) != null;
        if (!isRaced && !IsChoosingFriend)
        {
            start();
            return;
        }
        if (waitingStart != null)
        {
            return;
        }
        waitingStart = start;
        giveUpAt = computer.Seconds + SecondsToWait;
        if (isRaced)
        {
            RequestReplay();
        }
    }

    // The player went on to something else.
    public void ForgetStart()
    {
        waitingStart = null;
    }

    public void Tick()
    {
        choiceLoader.Tick();
        replayLoader.Tick();
        if (waitingStart != null && computer.Seconds >= giveUpAt)
        {
            wanted = null;
            wantedFriend = null;
            replayLoader.Cancel();
            StartWaiting();
        }
        if (!isPaused && wanted != null && !replayLoader.IsRunning)
        {
            StartReplay(wanted);
        }
    }

    // A level is starting, so nothing may wait for a download any more.
    public void Pause()
    {
        isPaused = true;
        waitingStart = null;
        choiceLoader.Pause();
        replayLoader.Cancel();
    }

    public void Resume()
    {
        isPaused = false;
        choiceLoader.Resume();
    }

    private void FinishChoices()
    {
        if (choiceLoader.Answer != null && choiceLoader.Failure.Length == 0)
        {
            Choices = new RaceChoices(choiceLoader.Answer);
        }
        TakeWantedFriend();
        Changed?.Invoke();
    }

    private void TakeWantedFriend()
    {
        WantedFriend? friend = wantedFriend;
        if (friend == null)
        {
            return;
        }
        wantedFriend = null;
        RaceOpponent? opponent = Choices?.Friends.FirstOrDefault(candidate => candidate.Name == friend.Name);
        if (opponent == null)
        {
            StartWaiting();
            return;
        }
        SetChosen(new Choice(friend.Level, friend.Difficulty, opponent));
        RequestReplay();
    }

    private void SetChosen(Choice? choice)
    {
        wantedFriend = null;
        chosen?.DropReplay();
        chosen = choice;
        wanted = null;
        replayFailure = "";
        replayLoader.Cancel();
    }

    private void RequestReplay()
    {
        chosen!.DropReplay();
        // Another object, so that the end of an older request is told apart.
        chosen = new Choice(chosen.Level, chosen.Difficulty, chosen.Opponent);
        wanted = chosen;
        replayFailure = "";
        replayLoader.Cancel();
    }

    private void StartReplay(Choice choice)
    {
        IJob job = generator.Start("replay", new JObject
        {
            ["token"] = account.Token,
            ["playId"] = choice.Opponent.PlayId,
            ["linkCode"] = choice.Opponent.LinkCode,
            ["levelHash"] = choice.Level.Hash,
            ["difficulty"] = choice.Difficulty,
        });
        replayLoader.Start(job, (state, result) => FinishReplay(choice, job, state, result));
    }

    private void FinishReplay(Choice choice, IJob job, JobState state, string result)
    {
        if (choice != wanted || state == JobState.Cancelled)
        {
            return;
        }
        wanted = null;
        if (state == JobState.Failed)
        {
            replayFailure = result;
            // Before a level a failure may pass; while choosing it means that there is nobody to race.
            DropChosenUnless(waitingStart != null);
        }
        else
        {
            TakeReplay(choice, job, JsonText.TextOf(JsonText.Parse(result)["refusal"]));
        }
        StartWaiting();
        Changed?.Invoke();
    }

    private void TakeReplay(Choice choice, IJob job, string refusal)
    {
        choice.Replay = job.TakeReplay();
        if (choice.Replay == null)
        {
            replayFailure = refusal;
            DropChosenUnless(false);
        }
    }

    private void DropChosenUnless(bool isKept)
    {
        if (!isKept)
        {
            chosen = null;
        }
    }

    private void StartWaiting()
    {
        Action? start = waitingStart;
        waitingStart = null;
        start?.Invoke();
    }

    private void Forget()
    {
        Choices = null;
        choiceLoader.Forget();
        waitingStart = null;
        SetChosen(null);
        Changed?.Invoke();
    }

    private sealed class WantedFriend
    {
        public WantedFriend(CommunityLevel level, string difficulty, string name)
        {
            Level = level;
            Difficulty = difficulty;
            Name = name;
        }

        public CommunityLevel Level { get; }

        public string Difficulty { get; }

        public string Name { get; }
    }

    private sealed class Choice
    {
        public Choice(CommunityLevel level, string difficulty, RaceOpponent opponent)
        {
            Level = level;
            Difficulty = difficulty;
            Opponent = opponent;
        }

        public CommunityLevel Level { get; }

        public string Difficulty { get; }

        public RaceOpponent Opponent { get; }

        // Null until it is loaded.
        public IReplay? Replay { get; set; }

        public bool IsOn(string levelHash, string difficulty)
        {
            return Level.Hash == levelHash && Difficulty == difficulty;
        }

        public void DropReplay()
        {
            Replay?.Dispose();
            Replay = null;
        }
    }
}
