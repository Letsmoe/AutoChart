using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// A level of a workout or of a playlist that is played in order.
public sealed class RunEntry
{
    public RunEntry(string title, string note, string folder, string difficulty, CommunityLevel? download)
    {
        Title = title;
        Note = note;
        Folder = folder;
        Difficulty = difficulty;
        Download = download;
    }

    public string Title { get; }

    // Such as the workout's phase; may be empty.
    public string Note { get; }

    public string Folder { get; }

    public string Difficulty { get; }

    // The level is downloaded if it is missing. Null for levels that did not come from the site.
    public CommunityLevel? Download { get; }

    public string Detail
    {
        get
        {
            string difficulty = SongTexts.DifficultyLabel(Difficulty);
            if (Note.Length == 0)
            {
                return difficulty;
            }
            return $"{Note} - {difficulty}";
        }
    }
}

// Numbered as in autochart_run.h.
public enum RunState
{
    Idle = 0,
    Countdown = 1,
    Paused = 2,
    Preparing = 3,
    Playing = 4,
    Finished = 5,
}

// That of autochart_run.h.
[StructLayout(LayoutKind.Sequential)]
public struct RunStanding
{
    public double PreparingSeconds;
    public RunState State;
    // Of the next or running level; the number of levels after the last one.
    public int Position;
    public int SecondsLeft;
    // Another one whenever a preparation is given up, so that a late start can be told apart.
    public int Attempt;
}

// What happens between the levels of a run. Takes the commands that autochart_run.h lists.
public interface ILevelRun : IDisposable
{
    RunStanding Tick(double elapsedSeconds);

    JObject Send(JObject command);
}

public enum LevelEnd
{
    Cleared,
    Failed,
    Quit,
}

public sealed class PlayedLevel
{
    public PlayedLevel(LevelEnd end, double seconds, int notesHit, int longestCombo)
    {
        End = end;
        Seconds = seconds;
        NotesHit = notesHit;
        LongestCombo = longestCombo;
    }

    public LevelEnd End { get; }

    public double Seconds { get; }

    public int NotesHit { get; }

    public int LongestCombo { get; }
}

// Who asked for a level, and wants to know what becomes of it.
public interface ILevelListener
{
    // A level that nobody wants any more is not started.
    bool IsStillWanted { get; }

    void Started();

    // The result is for the player to read; it may be empty.
    void Ended(PlayedLevel played, string result);

    // Without a reason the player has left the menu.
    void NotStarted(string reason);
}

// Starts levels in the game.
public interface ILevelPlayer
{
    // False while the headset is off or something else than the game is open in it.
    bool IsPlayerThere { get; }

    // False while another level is being started.
    bool Play(string levelFolder, string difficulty, ILevelListener listener);
}

// Plays levels one after the other, with a break before each.
public sealed class LevelQueue
{
    // For the game to load a level that is installed.
    public const double MostLoadingSeconds = 60;
    // A break that was interrupted for this long is not counted on.
    public const double LongestGapSeconds = 3;
    private const double LongestFrameSeconds = 0.1;

    private readonly CommunityLibrary community;
    private readonly IComputer computer;
    private readonly Func<string, bool> folderExists;
    private readonly ILevelRun run;
    private readonly List<CommunityLevel> ownDownloads = new();
    private List<RunEntry> entries = new();
    private RunStanding standing;
    // What the listeners know of.
    private (RunState State, int Position) notified = (RunState.Idle, 0);
    private (RunState State, int Position) lastTicked = (RunState.Idle, 0);
    private double lastTickAt;
    private bool wasPlayerThere;
    // The attempt that the game was asked to start, and how long it had been waited then.
    private int requestedAttempt = -1;
    private double requestedAfterSeconds;
    // The attempt that already downloaded its level again.
    private int retriedAttempt = -1;

    public LevelQueue(CommunityLibrary community, IComputer computer, ILevelRun run, Func<string, bool> folderExists)
    {
        this.community = community;
        this.computer = computer;
        this.run = run;
        this.folderExists = folderExists;
    }

    // The run is in another state or at another level.
    public event Action? Changed;

    public string Title { get; private set; } = "";

    public IReadOnlyList<RunEntry> Entries => entries;

    public RunState State => standing.State;

    public bool IsActive => State != RunState.Idle;

    public int Position => standing.Position;

    public int SecondsLeft => standing.SecondsLeft;

    // Null after the last one.
    public RunEntry? Entry
    {
        get
        {
            if (Position >= entries.Count)
            {
                return null;
            }
            return entries[Position];
        }
    }

    // Such as why the last level was skipped.
    public string Notice { get; private set; } = "";

    public string Summary { get; private set; } = "";

    // Empty without a combo.
    public string BestMoment { get; private set; } = "";

    // What the next level is waited for.
    public string WaitingText
    {
        get
        {
            if (Entry == null || !IsMissingDownload(Entry))
            {
                return "Loading";
            }
            int percent = (int)(community.DownloadFraction(Entry.Download!) * 100);
            return $"Downloading, {percent}%";
        }
    }

    public void Start(string title, IEnumerable<RunEntry> levels)
    {
        Title = title;
        entries = levels.ToList();
        requestedAttempt = -1;
        retriedAttempt = -1;
        wasPlayerThere = false;
        lastTicked = (RunState.Idle, 0);
        ownDownloads.Clear();
        Send(new JObject { ["command"] = "start", ["titles"] = new JArray(entries.Select(entry => entry.Title)) });
        foreach (RunEntry entry in entries.Where(IsMissingDownload))
        {
            Download(entry.Download!);
        }
        NotifyIfChanged();
    }

    // Every frame while the menu is open.
    public void Tick(double elapsedSeconds, ILevelPlayer player)
    {
        if (!IsActive)
        {
            return;
        }
        WatchPlayer(player);
        standing = run.Tick(Math.Min(elapsedSeconds, LongestFrameSeconds));
        if (State == RunState.Preparing)
        {
            ContinuePreparing(player);
        }
        lastTicked = (State, Position);
        lastTickAt = computer.Seconds;
        NotifyIfChanged();
    }

    public void Skip()
    {
        Command("skip");
    }

    public void Pause()
    {
        Command("pause");
    }

    public void Resume()
    {
        Command("resume");
    }

    // For a level that is over without the game having said so.
    public void GoOn()
    {
        Send("lost");
        Command("resume");
    }

    public void Stop()
    {
        CancelDownloads();
        Command("stop");
    }

    public void Close()
    {
        Command("close");
    }

    private bool IsMissingDownload(RunEntry entry)
    {
        return entry.Download != null && !community.IsInstalled(entry.Download);
    }

    // Taking the headset off pauses the break, also if the game slept through it.
    private void WatchPlayer(ILevelPlayer player)
    {
        bool isPlayerThere = player.IsPlayerThere;
        bool hasLeft = wasPlayerThere && !isPlayerThere;
        bool hasSlept = lastTicked == (State, Position) && computer.Seconds - lastTickAt > LongestGapSeconds;
        wasPlayerThere = isPlayerThere;
        if (hasLeft || hasSlept)
        {
            Send("pause");
        }
    }

    private void ContinuePreparing(ILevelPlayer player)
    {
        if (requestedAttempt == standing.Attempt)
        {
            GiveUpAfterTooLong();
            return;
        }
        RunEntry entry = Entry!;
        if (WaitsForDownload(entry))
        {
            return;
        }
        if (!folderExists(entry.Folder))
        {
            Refuse("its files are missing");
            return;
        }
        // Set first: the level may start or fail within the call.
        int attempt = standing.Attempt;
        requestedAttempt = attempt;
        requestedAfterSeconds = standing.PreparingSeconds;
        if (!player.Play(entry.Folder, entry.Difficulty, new Listener(this, attempt)))
        {
            requestedAttempt = -1;
        }
    }

    private void GiveUpAfterTooLong()
    {
        if (standing.PreparingSeconds - requestedAfterSeconds > MostLoadingSeconds)
        {
            Refuse("the game did not load it");
        }
    }

    // A download that failed earlier is tried once more when its level is next.
    private bool WaitsForDownload(RunEntry entry)
    {
        if (!IsMissingDownload(entry))
        {
            return false;
        }
        CommunityLevel level = entry.Download!;
        if (community.IsDownloading(level))
        {
            return true;
        }
        string failure = community.DownloadFailure(level);
        if (failure.Length > 0 && retriedAttempt == standing.Attempt)
        {
            Refuse(failure);
            return true;
        }
        retriedAttempt = standing.Attempt;
        Download(level);
        return true;
    }

    private void Download(CommunityLevel level)
    {
        if (!community.IsDownloading(level))
        {
            ownDownloads.Add(level);
        }
        community.Download(level);
    }

    // Only those that the run asked for first.
    private void CancelDownloads()
    {
        foreach (CommunityLevel level in ownDownloads.Where(community.IsDownloading))
        {
            community.CancelDownload(level);
        }
        ownDownloads.Clear();
    }

    private void Refuse(string reason)
    {
        Send(new JObject { ["command"] = "unavailable", ["reason"] = reason });
    }

    private void Command(string name)
    {
        Send(name);
        NotifyIfChanged();
    }

    private void Send(string name)
    {
        Send(new JObject { ["command"] = name });
    }

    private void Send(JObject command)
    {
        JObject answer = run.Send(command);
        Notice = JsonText.TextOf(answer["notice"]);
        Summary = JsonText.TextOf(answer["summary"]);
        BestMoment = JsonText.TextOf(answer["bestMoment"]);
        standing = run.Tick(0);
    }

    private void NotifyIfChanged()
    {
        if (notified == (State, Position))
        {
            return;
        }
        notified = (State, Position);
        Changed?.Invoke();
    }

    // Calls for an attempt that was given up meanwhile are ignored.
    private sealed class Listener : ILevelListener
    {
        private readonly LevelQueue queue;
        private readonly int attempt;

        public Listener(LevelQueue queue, int attempt)
        {
            this.queue = queue;
            this.attempt = attempt;
        }

        public bool IsStillWanted => IsCurrent && queue.State == RunState.Preparing;

        private bool IsCurrent => queue.standing.Attempt == attempt;

        public void Started()
        {
            queue.Command("started");
        }

        public void Ended(PlayedLevel played, string result)
        {
            if (!IsCurrent)
            {
                return;
            }
            queue.Send(new JObject
            {
                ["command"] = "ended",
                ["end"] = played.End.ToString(),
                ["seconds"] = played.Seconds,
                ["notesHit"] = played.NotesHit,
                ["longestCombo"] = played.LongestCombo,
            });
            queue.NotifyIfChanged();
        }

        public void NotStarted(string reason)
        {
            if (!IsCurrent)
            {
                return;
            }
            if (reason.Length == 0)
            {
                queue.Pause();
                return;
            }
            queue.Refuse(reason);
            queue.NotifyIfChanged();
        }
    }
}
