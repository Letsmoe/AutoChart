using System;
using System.Collections.Generic;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// The game's own list of levels.
public interface ILevelLibrary
{
    bool IsRefreshing { get; }

    // False while a refresh would disturb the player.
    bool CanRefresh { get; }

    void Refresh();
}

public interface IComputer
{
    // Never goes back.
    double Seconds { get; }

    long FreeBytes(string folder);
}

// How long a level took to make, from the player's request until it can be played.
public sealed class GenerationSummary
{
    public GenerationSummary(double seconds, int noteCount)
    {
        Seconds = seconds;
        NoteCount = noteCount;
    }

    public double Seconds { get; }

    public int NoteCount { get; }
}

// Turns songs into levels, one at a time. Tick moves it on and has to be called often, always from the same thread.
public sealed class Importer
{
    public const string LowStorageText = "Free up storage first: less than 1 GB is left";
    public const string CancelledText = "Cancelled. Generate it whenever you like";

    // Nothing is made or downloaded by itself below this.
    public const long MinFreeBytes = 1_000_000_000;

    private readonly IGenerator generator;
    private readonly ISongQueue queue;
    private readonly ILevelLibrary library;
    private readonly IComputer computer;
    private readonly ModFolders folders;
    private readonly SettingsFile settingsFile;
    private readonly Dictionary<string, GenerationSummary> summaries = new();

    private QueueContent content;
    private LevelSettings wantedSettings;
    private IJob? search;
    private Generation? running;
    // Made, but not yet loaded by the game.
    private Generation? loading;
    private string? requestedSong;
    private double requestedAt;
    private bool isPaused;
    // Since the settings changed: the queue goes on by itself after the next request or the next played level.
    private bool isChoosing;
    private bool isSkipping;
    private bool isStorageLow;
    private bool hasUnloadedLevels;
    private bool isSearchWanted;

    public Importer(IGenerator generator, ISongQueue queue, ILevelLibrary library, IComputer computer, ModFolders folders,
        SettingsFile settingsFile, LevelSettings settings)
    {
        this.generator = generator;
        this.queue = queue;
        this.library = library;
        this.computer = computer;
        this.folders = folders;
        this.settingsFile = settingsFile;
        wantedSettings = settings;
        content = queue.Show();
    }

    public event Action? Changed;

    public IReadOnlyList<SongEntry> Songs => content.Songs;

    // What the player chose last. A running generation still has the settings it started with.
    public LevelSettings Settings => wantedSettings;

    public bool IsSearching => search != null;

    public bool GeneratesAllSongs => settingsFile.GeneratesAllSongs;

    public string Obstacle
    {
        get
        {
            if (isStorageLow)
            {
                return LowStorageText;
            }
            return "";
        }
    }

    public string MusicFolder
    {
        get
        {
            if (settingsFile.MusicFolder.Length > 0)
            {
                return settingsFile.MusicFolder;
            }
            return Logic.MusicFolder.Default();
        }
    }

    public SongEntry? Find(string song)
    {
        return content.Find(song);
    }

    public GenerationSummary? SummaryOf(SongEntry song)
    {
        summaries.TryGetValue(song.LevelFolder, out GenerationSummary? summary);
        return summary;
    }

    // Also while a requested song waits for the previous job to end and while the game loads the level.
    public bool IsGenerating(string song)
    {
        return running?.Song == song || loading?.Song == song || IsAwaited(song);
    }

    public double GeneratingSeconds(string song)
    {
        if (loading?.Song == song)
        {
            return computer.Seconds - loading.StartedAt;
        }
        if (IsAwaited(song))
        {
            return computer.Seconds - requestedAt;
        }
        if (running?.Song == song)
        {
            return computer.Seconds - running.StartedAt;
        }
        return 0;
    }

    // Null while the song's generation has not begun or is over.
    public JobProgress? ProgressOf(string song)
    {
        if (running?.Song != song)
        {
            return null;
        }
        return running.Job.Poll();
    }

    // Looks for songs in the folders again.
    public void Rescan()
    {
        isSearchWanted = true;
        SearchIfWanted();
    }

    public void Tick()
    {
        FinishSearch();
        FinishGeneration();
        LoadFinishedLevels();
        FinishLoading();
        ContinueQueue();
    }

    public void Resume()
    {
        isPaused = false;
    }

    // Nothing is generated until Resume. The running song waits again.
    public void Pause()
    {
        if (isPaused)
        {
            return;
        }
        isPaused = true;
        isChoosing = false;
        // The time until the queue goes on is not the generator's.
        requestedSong = null;
        running?.Job.Cancel();
    }

    // Has the game load levels that something else put into its folder.
    public void LoadAddedLevels()
    {
        hasUnloadedLevels = true;
    }

    public void ImportNow(string song)
    {
        if (running?.Song == song)
        {
            return;
        }
        isChoosing = false;
        content = queue.Request(song);
        requestedSong = song;
        requestedAt = computer.Seconds;
        running?.Job.Cancel();
        isStorageLow = false;
        ContinueQueue();
        Notify();
    }

    public void SkipCurrent()
    {
        if (running == null)
        {
            return;
        }
        isSkipping = true;
        running.Job.Cancel();
    }

    public void SetSettings(LevelSettings settings)
    {
        wantedSettings = settings;
        isChoosing = true;
        settingsFile.SaveLevelSettings(settings);
        if (running != null)
        {
            running.Job.Cancel();
            return;
        }
        content = queue.SetSettings(settings);
        Notify();
    }

    public void SetGeneratesAllSongs(bool isOn)
    {
        settingsFile.GeneratesAllSongs = isOn;
        isChoosing = false;
        if (!isOn && running != null && !running.IsRequested)
        {
            running.Job.Cancel();
        }
        Notify();
    }

    public void SetMusicFolder(string folder)
    {
        settingsFile.MusicFolder = folder;
        Rescan();
    }

    private bool IsAwaited(string song)
    {
        return requestedSong == song && !isStorageLow && content.Find(song)?.State == SongState.Waiting;
    }

    private void SearchIfWanted()
    {
        if (!isSearchWanted || search != null)
        {
            return;
        }
        isSearchWanted = false;
        search = generator.Start("findSongs", new JObject { ["folders"] = new JArray(folders.Songs, MusicFolder) });
    }

    private void FinishSearch()
    {
        if (search == null || search.Poll().State == JobState.Running)
        {
            return;
        }
        if (search.Poll().State == JobState.Succeeded)
        {
            content = queue.SetSongs(JsonText.Parse(search.TakeResult())["songs"]!);
        }
        search.Dispose();
        search = null;
        SearchIfWanted();
        Notify();
    }

    private void ContinueQueue()
    {
        if (isPaused || running != null || !IsNextWanted())
        {
            return;
        }
        SongEntry? song = content.Find(content.Next!);
        if (song == null)
        {
            return;
        }
        bool wasStorageLow = isStorageLow;
        isStorageLow = computer.FreeBytes(folders.Levels) < MinFreeBytes;
        if (!isStorageLow)
        {
            Generate(song);
        }
        if (!isStorageLow || !wasStorageLow)
        {
            Notify();
        }
    }

    private bool IsNextWanted()
    {
        return content.Next != null && (content.IsNextRequested || (settingsFile.GeneratesAllSongs && !isChoosing));
    }

    private void Generate(SongEntry song)
    {
        double startedAt = computer.Seconds;
        if (requestedSong == song.Path)
        {
            startedAt = requestedAt;
        }
        isSkipping = false;
        JObject request = wantedSettings.ToRequest();
        request["song"] = song.Path;
        request["levelFolder"] = song.LevelFolder;
        request["modelFolder"] = folders.Model;
        request["temporaryFolder"] = folders.Temporary;
        request["defaultCover"] = folders.DefaultCover;
        IJob job = generator.Start("generate", request);
        running = new Generation(song.Path, song.LevelFolder, startedAt, content.IsNextRequested, job);
        content = queue.Started(song.Path);
    }

    private void FinishGeneration()
    {
        if (running == null)
        {
            return;
        }
        JobState state = running.Job.Poll().State;
        if (state == JobState.Running)
        {
            return;
        }
        Generation finished = running;
        running = null;
        ApplyOutcome(finished, state);
        if (requestedSong == finished.Song && (state != JobState.Cancelled || isSkipping))
        {
            requestedSong = null;
        }
        finished.Job.Dispose();
        content = queue.SetSettings(wantedSettings);
        Notify();
    }

    private void ApplyOutcome(Generation finished, JobState state)
    {
        if (state == JobState.Succeeded)
        {
            finished.NoteCount = JsonText.Parse(finished.Job.TakeResult()).Value<int>("notes");
            queue.Succeeded(finished.Song);
            hasUnloadedLevels = true;
            loading = finished;
            return;
        }
        if (state == JobState.Failed)
        {
            queue.Failed(finished.Song, finished.Job.TakeResult());
            return;
        }
        if (isSkipping)
        {
            queue.Failed(finished.Song, CancelledText);
            return;
        }
        queue.Interrupted(finished.Song);
    }

    private void LoadFinishedLevels()
    {
        if (!hasUnloadedLevels || library.IsRefreshing || !library.CanRefresh)
        {
            return;
        }
        hasUnloadedLevels = false;
        library.Refresh();
    }

    // The level is ready once the game has loaded it.
    private void FinishLoading()
    {
        if (loading == null || hasUnloadedLevels || library.IsRefreshing)
        {
            return;
        }
        summaries[loading.LevelFolder] = new GenerationSummary(computer.Seconds - loading.StartedAt, loading.NoteCount);
        loading = null;
        Notify();
    }

    private void Notify()
    {
        Changed?.Invoke();
    }

    private sealed class Generation
    {
        public Generation(string song, string levelFolder, double startedAt, bool isRequested, IJob job)
        {
            Song = song;
            LevelFolder = levelFolder;
            StartedAt = startedAt;
            IsRequested = isRequested;
            Job = job;
        }

        // Whether the player asked for this song.
        public bool IsRequested { get; }

        public string Song { get; }

        public string LevelFolder { get; }

        public double StartedAt { get; }

        public IJob Job { get; }

        public int NoteCount { get; set; }
    }
}
