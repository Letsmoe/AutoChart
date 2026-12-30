using System;
using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// A level that the game has loaded.
public sealed class InstalledLevel
{
    public InstalledLevel(string title, string artist, string folder, double seconds, DateTime changedAt)
    {
        Title = title;
        Artist = artist;
        Folder = folder;
        Seconds = seconds;
        ChangedAt = changedAt;
    }

    public string Title { get; }

    public string Artist { get; }

    public string Folder { get; }

    public double Seconds { get; }

    // Other files in the folder may mean other difficulties.
    public DateTime ChangedAt { get; }
}

public interface IInstalledLevels
{
    bool IsRefreshing { get; }

    // Without work in progress, for which the game counts no scores.
    IReadOnlyList<InstalledLevel> ReadAll();
}

// Finds the levels a workout can be made of and plans it.
public sealed class WorkoutLibrary
{
    public const string LookingText = "Looking at your levels";
    public const string SiteLevelName = "For you";

    public static readonly IReadOnlyList<string> Toughnesses = new[] { "Relaxed", "Steady", "Tough" };

    private readonly Account account;
    private readonly IComputer computer;
    private readonly CommunityLibrary community;
    private readonly ModFolders folders;
    private readonly Importer importer;
    private readonly IInstalledLevels installedLevels;
    private readonly IRules rules;
    private readonly IReadOnlyList<string> difficulties;
    private readonly SiteQuestion looker;
    // The difficulties that can be played, by folder and the time of its last change.
    private readonly Dictionary<(string Folder, DateTime ChangedAt), JArray> chartCache = new();
    private readonly List<Candidate> candidates = new();
    // What is being looked at.
    private List<InstalledLevel> lookedAt = new();
    private List<InstalledLevel> unread = new();
    private List<RunEntry> planned = new();
    private bool isWanted;
    // What the player manages, if the site tells.
    private double? siteStars;
    // Empty unless the player chose one.
    private string namedDifficulty = "";
    private uint seed;
    private string planText = "";

    public WorkoutLibrary(IGenerator generator, Account account, IComputer computer, CommunityLibrary community, ModFolders folders,
        Importer importer, IInstalledLevels installedLevels, IRules rules, IReadOnlyList<string> difficulties)
    {
        this.account = account;
        this.computer = computer;
        this.community = community;
        this.folders = folders;
        this.importer = importer;
        this.installedLevels = installedLevels;
        this.rules = rules;
        this.difficulties = difficulties;
        looker = new SiteQuestion(generator, account, "workoutLook");
        looker.Answered += FinishLooking;
        account.Forgotten += ForgetSite;
    }

    public event Action? Changed;

    public int Minutes { get; private set; } = 30;

    public string Toughness { get; private set; } = "Steady";

    public bool IsLooking => isWanted || looker.IsOpen;

    public bool WasLooked { get; private set; }

    // Empty without a plan.
    public IReadOnlyList<RunEntry> Entries => planned;

    public string StatusText
    {
        get
        {
            if (IsLooking || !WasLooked)
            {
                return LookingText;
            }
            return planText;
        }
    }

    // Among which the player chooses their level.
    public IReadOnlyList<string> LevelNames
    {
        get
        {
            IEnumerable<string> names = difficulties.Select(SongTexts.DifficultyLabel);
            if (siteStars != null)
            {
                names = names.Prepend(SiteLevelName);
            }
            return names.ToList();
        }
    }

    // Among the level names.
    public int LevelChoice
    {
        get
        {
            if (IsLevelOfSite)
            {
                return 0;
            }
            int choice = difficulties.TakeWhile(name => name != UsualDifficulty).Count();
            if (siteStars != null)
            {
                choice++;
            }
            return choice;
        }
    }

    // Without a named difficulty the site's stars stand for it, else the difficulty of generated levels.
    private bool IsLevelOfSite => namedDifficulty.Length == 0 && siteStars != null;

    private string UsualDifficulty
    {
        get
        {
            if (namedDifficulty.Length > 0)
            {
                return namedDifficulty;
            }
            return importer.Settings.Difficulty;
        }
    }

    // Reads the installed levels anew.
    public void Look()
    {
        isWanted = true;
    }

    public void Cancel()
    {
        isWanted = false;
        if (looker.IsOpen)
        {
            looker.Forget();
        }
    }

    public void AddMinutes(int change)
    {
        Minutes += change;
        Replan();
    }

    public void SetToughness(string toughness)
    {
        Toughness = toughness;
        Replan();
    }

    public void SetLevelChoice(int choice)
    {
        if (siteStars != null)
        {
            choice--;
        }
        namedDifficulty = "";
        if (choice >= 0)
        {
            namedDifficulty = difficulties[choice];
        }
        Replan();
    }

    // Another mix of the same length.
    public void Shuffle()
    {
        seed++;
        Replan();
    }

    public void Tick()
    {
        looker.Tick();
        if (isWanted && !installedLevels.IsRefreshing)
        {
            StartLooking();
        }
    }

    public void Pause()
    {
        looker.Pause();
    }

    public void Resume()
    {
        looker.Resume();
    }

    private static string SongKey(string title, string artist)
    {
        return title.ToLowerInvariant() + "\n" + artist.ToLowerInvariant();
    }

    private void StartLooking()
    {
        isWanted = false;
        lookedAt = installedLevels.ReadAll().ToList();
        unread = lookedAt.Where(level => !chartCache.ContainsKey((level.Folder, level.ChangedAt))).ToList();
        JObject request = folders.InstalledLevels();
        request["levels"] = new JArray(unread.Select(level => level.Folder));
        looker.Ask(request);
    }

    private void FinishLooking()
    {
        WasLooked = true;
        candidates.Clear();
        siteStars = null;
        if (looker.Answer != null)
        {
            TakeAnswer(looker.Answer);
        }
        Replan();
    }

    private void TakeAnswer(JObject answer)
    {
        IEnumerable<JArray> charts = answer["charts"]!.Cast<JArray>();
        foreach ((InstalledLevel level, JArray found) in unread.Zip(charts, (level, found) => (level, found)))
        {
            chartCache[(level.Folder, level.ChangedAt)] = found;
        }
        foreach (InstalledLevel level in lookedAt)
        {
            AddInstalled(level);
        }
        if (answer["stars"] != null)
        {
            siteStars = answer.Value<double>("stars");
        }
        foreach (JToken suggestion in answer["suggestions"]!)
        {
            AddSuggestion(suggestion);
        }
    }

    private void AddInstalled(InstalledLevel level)
    {
        if (!chartCache.TryGetValue((level.Folder, level.ChangedAt), out JArray? charts) || charts.Count == 0)
        {
            return;
        }
        candidates.Add(new Candidate(SongKey(level.Title, level.Artist), level.Title, level.Folder, level.Seconds,
            (JArray)charts.DeepClone(), null));
    }

    // A level that is installed already only gets the site's stars.
    private void AddSuggestion(JToken suggestion)
    {
        CommunityLevel level = CommunityLevel.Read((JObject)suggestion["level"]!);
        string difficulty = JsonText.TextOf(suggestion["difficulty"]);
        double stars = suggestion.Value<double>("stars");
        string folder = community.FolderOf(level);
        Candidate? installed = candidates.Find(candidate => candidate.Folder == folder);
        if (installed != null)
        {
            installed.SetStars(difficulty, stars);
            return;
        }
        CommunityDifficulty? listed = level.Difficulties.FirstOrDefault(entry => entry.Name == difficulty);
        bool hasStorage = computer.FreeBytes(folders.Levels) >= Importer.MinFreeBytes;
        if (listed == null || community.IsInstalled(level) || !hasStorage)
        {
            return;
        }
        var chart = new JObject { ["difficulty"] = difficulty, ["notes"] = listed.NotesPerSecond * level.Seconds, ["stars"] = stars };
        candidates.Add(new Candidate(SongKey(level.Title, level.Artist), level.Title, folder, level.Seconds, new JArray(chart), level));
    }

    private void Replan()
    {
        var request = new JObject
        {
            ["levels"] = new JArray(candidates.Select(candidate => candidate.ToRequest())),
            ["minutes"] = Minutes,
            ["toughness"] = Toughness,
            ["usualDifficulty"] = UsualDifficulty,
            ["seed"] = seed,
        };
        if (IsLevelOfSite)
        {
            request["stars"] = siteStars;
        }
        JObject plan = rules.Ask("planWorkout", request);
        Minutes = plan.Value<int>("minutes");
        planText = JsonText.TextOf(plan["text"]);
        planned = plan["steps"]!.Select(EntryOf).ToList();
        Changed?.Invoke();
    }

    private RunEntry EntryOf(JToken step)
    {
        Candidate candidate = candidates[step.Value<int>("level")];
        string difficulty = JsonText.TextOf(candidate.Charts[step.Value<int>("chart")]["difficulty"]);
        return new RunEntry(candidate.Title, JsonText.TextOf(step["phase"]), candidate.Folder, difficulty, candidate.Download);
    }

    // What the site told belongs to the account.
    private void ForgetSite()
    {
        looker.Forget();
        siteStars = null;
        WasLooked = false;
        candidates.Clear();
        planned.Clear();
    }

    private sealed class Candidate
    {
        private readonly string song;
        private readonly double seconds;

        public Candidate(string song, string title, string folder, double seconds, JArray charts, CommunityLevel? download)
        {
            this.song = song;
            this.seconds = seconds;
            Title = title;
            Folder = folder;
            Charts = charts;
            Download = download;
        }

        public string Title { get; }

        public string Folder { get; }

        public JArray Charts { get; }

        // Null for an installed level.
        public CommunityLevel? Download { get; }

        public void SetStars(string difficulty, double stars)
        {
            foreach (JToken chart in Charts.Where(chart => JsonText.TextOf(chart["difficulty"]) == difficulty))
            {
                chart["stars"] = stars;
            }
        }

        public JObject ToRequest()
        {
            return new JObject { ["song"] = song, ["seconds"] = seconds, ["charts"] = Charts };
        }
    }
}
