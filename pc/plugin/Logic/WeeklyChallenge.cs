using System;
using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public sealed class ChallengeEntry
{
    public ChallengeEntry(JToken content)
    {
        Level = CommunityLevel.Read((JObject)content["level"]!);
        Text = JsonText.TextOf(content["text"]);
    }

    public CommunityLevel Level { get; }

    // Its votes and whether it won; empty while that is not known.
    public string Text { get; }
}

// The week's song that players map, and their levels.
public sealed class Challenge
{
    private readonly JObject content;

    public Challenge(JObject content)
    {
        this.content = content;
        Entries = content["entries"]!.Select(entry => new ChallengeEntry(entry)).ToList();
    }

    public string Title => JsonText.TextOf(content["title"]);

    public bool IsVoting => content.Value<bool>("isVoting");

    // The phase and the time left in it.
    public string PhaseText => JsonText.TextOf(content["phaseText"]);

    public string SongText => JsonText.TextOf(content["songText"]);

    // Has to be shown.
    public string LicenceText => JsonText.TextOf(content["licenceText"]);

    // Who won, or else how many entries there are.
    public string EntriesText => JsonText.TextOf(content["entriesText"]);

    // What the player can do now.
    public string Hint => JsonText.TextOf(content["hint"]);

    public IReadOnlyList<ChallengeEntry> Entries { get; }
}

// The site's weekly challenge and the player's vote in it. Asks for nothing before it is refreshed.
public sealed class WeeklyChallenge
{
    public const double AnswerLifetimeSeconds = 300;
    public const double FailureLifetimeSeconds = 60;

    private readonly Account account;
    private readonly IComputer computer;
    private readonly ModFolders folders;
    private readonly SiteQuestion question;
    private readonly JobSlot voter;
    private string askedToken = "";
    private double freshUntil;
    // Null unless the player may vote. Ids of levels, or nothing.
    private JObject? ballot;

    public WeeklyChallenge(IGenerator generator, Account account, IComputer computer, ModFolders folders)
    {
        this.account = account;
        this.computer = computer;
        this.folders = folders;
        voter = new JobSlot(generator);
        question = new SiteQuestion(generator, account, "challenge");
        question.Answered += FinishLoad;
    }

    public event Action? Changed;

    // Null if there is none, or none that could be loaded.
    public Challenge? Current { get; private set; }

    private bool IsBallotCurrent => ballot != null && askedToken == account.Token;

    // Unless that happened a short time ago with the same account.
    public void Refresh()
    {
        bool isSameAccount = askedToken == account.Token;
        if (isSameAccount && (question.IsOpen || computer.Seconds < freshUntil))
        {
            return;
        }
        askedToken = account.Token;
        ballot = null;
        question.Ask(folders.InstalledLevels());
    }

    public bool CanVoteFor(CommunityLevel level)
    {
        if (Current == null || !Current.IsVoting || !IsBallotCurrent)
        {
            return false;
        }
        bool isEntry = Current.Entries.Any(entry => entry.Level.Id == level.Id);
        return isEntry && JsonText.TextOf(ballot!["ownLevel"]) != level.Id;
    }

    public bool IsVotedFor(CommunityLevel level)
    {
        return IsBallotCurrent && JsonText.TextOf(ballot!["vote"]) == level.Id;
    }

    // A refusal comes in the site's words.
    public void Vote(CommunityLevel level, Action<string> onRefused)
    {
        if (voter.IsRunning || !CanVoteFor(level) || IsVotedFor(level))
        {
            return;
        }
        var request = new JObject { ["token"] = askedToken, ["level"] = level.Id };
        voter.Start("challengeVote", request, (state, result) => FinishVote(state, result, onRefused));
    }

    public void Tick()
    {
        question.Tick();
        voter.Tick();
    }

    public void Pause()
    {
        question.Pause();
        voter.Cancel();
    }

    public void Resume()
    {
        question.Resume();
    }

    // A failure hides the challenge.
    private void FinishLoad()
    {
        Current = null;
        freshUntil = computer.Seconds + AnswerLifetimeSeconds;
        if (question.Failure.Length > 0)
        {
            freshUntil = computer.Seconds + FailureLifetimeSeconds;
        }
        else if (question.Answer!["challenge"] is JObject content)
        {
            Current = new Challenge(content);
            ballot = question.Answer["ballot"] as JObject;
        }
        Changed?.Invoke();
    }

    private void FinishVote(JobState state, string result, Action<string> onRefused)
    {
        if (state == JobState.Failed)
        {
            onRefused(result);
        }
        if (state == JobState.Succeeded && ballot != null)
        {
            ballot["vote"] = JsonText.Parse(result)["vote"];
        }
        // The vote may or may not have arrived.
        if (state == JobState.Cancelled)
        {
            freshUntil = 0;
        }
        Changed?.Invoke();
    }
}
