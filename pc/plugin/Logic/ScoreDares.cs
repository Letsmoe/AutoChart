using System;
using System.IO;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// "Beat my score" from another player, opened on a phone and sent to the game.
public sealed class SentDare
{
    public SentDare(JObject content)
    {
        Level = CommunityLevel.Read((JObject)content["level"]!);
        Difficulty = JsonText.TextOf(content["difficulty"]);
        Opponent = new RaceOpponent(content["opponent"]!);
        Key = Opponent.LinkCode + " " + JsonText.TextOf(content["sentAt"]);
    }

    public CommunityLevel Level { get; }

    public string Difficulty { get; }

    public RaceOpponent Opponent { get; }

    // Another one if the same dare is sent again.
    public string Key { get; }

    public string Notice => $"{Opponent.Name} dares you: {Opponent.ScoreToBeat.GetValueOrDefault()}";
}

// Dares that others sent, and links with which the player dares others.
public sealed class ScoreDares
{
    // While the menus are open, so that a level sent from a phone comes soon.
    public const double SecondsBetweenQuestions = 30;
    public const string BusyText = "Try again in a moment";

    private readonly Account account;
    private readonly IComputer computer;
    private readonly ModFolders folders;
    private readonly SiteQuestion question;
    private readonly JobSlot linker;
    private double askAt;
    private bool isPaused;
    // Whose link is made or shown.
    private string linkedPlayId = "";

    public ScoreDares(IGenerator generator, Account account, IComputer computer, ModFolders folders)
    {
        this.account = account;
        this.computer = computer;
        this.folders = folders;
        linker = new JobSlot(generator);
        question = new SiteQuestion(generator, account, "dareSent");
        question.Answered += FinishAsking;
        account.Forgotten += Forget;
    }

    public event Action? LinkChanged;

    // Empty until it is made.
    public string LinkAddress { get; private set; } = "";

    public string LinkFailure { get; private set; } = "";

    public bool IsMakingLink { get; private set; }

    // Null unless one waits to be shown.
    public SentDare? Waiting { get; private set; }

    // It will not open by itself again.
    public SentDare? TakeSent()
    {
        SentDare? sent = Waiting;
        Waiting = null;
        if (sent != null)
        {
            File.WriteAllText(folders.ShownDare, sent.Key);
        }
        return sent;
    }

    // Everybody with the link can see the play.
    public void MakeLink(string playId)
    {
        ForgetLink();
        linkedPlayId = playId;
        if (linker.IsRunning)
        {
            LinkFailure = BusyText;
            return;
        }
        IsMakingLink = true;
        var request = new JObject { ["token"] = account.Token, ["playId"] = playId };
        linker.Start("dareLink", request, (state, result) => FinishLink(playId, state, result));
    }

    public void ForgetLink()
    {
        linkedPlayId = "";
        LinkAddress = "";
        LinkFailure = "";
        IsMakingLink = false;
    }

    public void Tick()
    {
        question.Tick();
        linker.Tick();
        if (isPaused || !account.IsSignedIn || question.IsOpen || computer.Seconds < askAt)
        {
            return;
        }
        question.Ask(folders.InstalledLevels());
    }

    public void Pause()
    {
        if (isPaused)
        {
            return;
        }
        isPaused = true;
        askAt = 0;
        question.Pause();
        linker.Cancel();
        ForgetLink();
    }

    public void Resume()
    {
        isPaused = false;
        question.Resume();
    }

    private void FinishAsking()
    {
        askAt = computer.Seconds + SecondsBetweenQuestions;
        if (question.Failure.Length > 0 || question.Answer?["level"] == null)
        {
            return;
        }
        var sent = new SentDare(question.Answer);
        if (sent.Key != LastShown())
        {
            Waiting = sent;
        }
    }

    private string LastShown()
    {
        if (!File.Exists(folders.ShownDare))
        {
            return "";
        }
        return File.ReadAllText(folders.ShownDare);
    }

    private void FinishLink(string playId, JobState state, string result)
    {
        if (playId != linkedPlayId || !IsMakingLink)
        {
            return;
        }
        IsMakingLink = false;
        if (state == JobState.Failed)
        {
            LinkFailure = result;
        }
        if (state == JobState.Succeeded)
        {
            LinkAddress = JsonText.TextOf(JsonText.Parse(result)["address"]);
        }
        LinkChanged?.Invoke();
    }

    private void Forget()
    {
        Waiting = null;
        question.Forget();
        ForgetLink();
        askAt = 0;
        File.Delete(folders.ShownDare);
    }
}
