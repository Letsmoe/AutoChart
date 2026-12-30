using System;
using System.Collections.Generic;
using System.IO;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// Brings finished plays to the leaderboards of the site, for players who agreed to that there. Without their consent
// no play is recorded, kept or sent.
public sealed class ScoreReports
{
    // While the menus are open. The site hands out the tickets for the next plays with each answer.
    public const double SecondsBetweenReports = 120;

    private readonly IPlayKeeper keeper;
    private readonly IComputer computer;
    private readonly ModFolders folders;
    private readonly Account account;
    private readonly string page;
    private readonly JobSlot writer;
    private readonly JobSlot sender;
    private readonly Queue<FinishedPlay> finished = new();

    // As the site said the last time it was asked.
    private bool isTakingPart;
    private bool isAnswered;
    private bool isExcluded;
    private bool isPaused;
    private double nextReportAt;

    // The page is where players agree.
    public ScoreReports(IGenerator generator, IPlayKeeper keeper, IComputer computer, ModFolders folders, Account account, string page)
    {
        this.page = page;
        this.keeper = keeper;
        this.computer = computer;
        this.folders = folders;
        this.account = account;
        writer = new JobSlot(generator);
        sender = new JobSlot(generator);
        isTakingPart = File.Exists(ConsentFile);
        account.Forgotten += Forget;
    }

    // Tells about plays that were kept, sent or refused, for the log.
    public event Action<string>? Reported;

    public bool TakesPart => isTakingPart && account.IsSignedIn;

    // Whether the player is on the leaderboards. Empty until the site answered.
    public string StatusText
    {
        get
        {
            if (isExcluded)
            {
                return "Excluded from leaderboards";
            }
            if (isTakingPart)
            {
                return "Your scores are on leaderboards";
            }
            if (isAnswered)
            {
                return "Leaderboards: " + page;
            }
            return "";
        }
    }

    private string ConsentFile => Path.Combine(folders.Private, "leaderboards.txt");

    // Kept until the site has it.
    public void Add(PlayRecording play, int score)
    {
        if (TakesPart)
        {
            finished.Enqueue(new FinishedPlay(play, score));
        }
    }

    public void Tick()
    {
        writer.Tick();
        sender.Tick();
        if (isPaused || !account.IsSignedIn)
        {
            return;
        }
        KeepNext();
        bool isWriting = writer.IsRunning || finished.Count > 0;
        if (!isWriting && !sender.IsRunning && computer.Seconds >= nextReportAt)
        {
            Send();
        }
    }

    public void Pause()
    {
        if (isPaused)
        {
            return;
        }
        isPaused = true;
        sender.Cancel();
        nextReportAt = 0;
    }

    public void Resume()
    {
        isPaused = false;
    }

    // A play is written and sent one at a time, so that neither sees the other's unfinished file.
    private void KeepNext()
    {
        if (writer.IsRunning || sender.IsRunning || finished.Count == 0)
        {
            return;
        }
        FinishedPlay next = finished.Dequeue();
        var request = new JObject
        {
            ["levelFolderName"] = next.Play.LevelFolderName,
            ["versions"] = folders.CommunityVersions,
            ["playFolder"] = folders.Plays,
            ["difficulty"] = next.Play.Difficulty,
            ["score"] = next.Score,
            ["isLeftHanded"] = next.Play.IsLeftHanded,
            ["gameVersion"] = next.Play.GameVersion,
        };
        writer.Start(keeper.Keep(request, next.Play.Frames, next.Play.Events), FinishKeeping);
    }

    private void FinishKeeping(JobState state, string result)
    {
        nextReportAt = 0;
        Reported?.Invoke($"Keeping a play for the site: {result}");
        if (!TakesPart)
        {
            RemovePlays();
        }
    }

    private void Send()
    {
        string token = account.Token;
        nextReportAt = computer.Seconds + SecondsBetweenReports;
        sender.Start("accountPlays", new JObject { ["token"] = token, ["playFolder"] = folders.Plays },
            (state, result) => FinishSending(token, state, result));
    }

    private void FinishSending(string token, JobState state, string result)
    {
        if (token != account.Token)
        {
            nextReportAt = 0;
            return;
        }
        if (state != JobState.Succeeded)
        {
            return;
        }
        JObject answer = JsonText.Parse(result);
        if (answer.Value<bool>("isUnlinked"))
        {
            account.EndLink(token);
            return;
        }
        isAnswered = true;
        isExcluded = answer.Value<bool>("isExcluded");
        SetTakesPart(answer.Value<bool>("takesPart"));
        Reported?.Invoke($"Plays sent: {answer["sent"]}, refused: {answer["refused"]}, waiting: {answer["waiting"]}");
    }

    // Deletes everything that was not sent, for another account.
    private void Forget()
    {
        sender.Cancel();
        finished.Clear();
        isAnswered = false;
        isExcluded = false;
        SetTakesPart(false);
        RemovePlays();
    }

    private void RemovePlays()
    {
        if (Directory.Exists(folders.Plays))
        {
            Directory.Delete(folders.Plays, true);
        }
    }

    private void SetTakesPart(bool isNowTakingPart)
    {
        isTakingPart = isNowTakingPart;
        if (!isTakingPart)
        {
            finished.Clear();
            File.Delete(ConsentFile);
            return;
        }
        File.WriteAllText(ConsentFile, "The player agreed on the site\n");
    }

    private sealed class FinishedPlay
    {
        public FinishedPlay(PlayRecording play, int score)
        {
            Play = play;
            Score = score;
        }

        public PlayRecording Play { get; }

        public int Score { get; }
    }
}
