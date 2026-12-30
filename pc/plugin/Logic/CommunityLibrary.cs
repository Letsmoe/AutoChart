using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// Searches the levels on the site and installs the ones the player asks for.
public sealed class CommunityLibrary
{
    // The list is drawn anew after each batch.
    private const int CoversPerBatch = 5;

    private readonly ModFolders folders;
    private readonly JobSlot coverLoader;
    private readonly JobSlot downloader;
    private readonly HashSet<string> triedCovers = new();
    private readonly HashSet<string> loadedCovers = new();
    // The first one is running unless the library is paused.
    private readonly List<CommunityLevel> downloads = new();
    // By level.
    private readonly Dictionary<string, string> failures = new();
    // Of playlists and other lists besides the search.
    private List<CommunityLevel> shownLevels = new();
    private bool isPaused;

    public CommunityLibrary(IGenerator generator, IComputer computer, ModFolders folders)
    {
        this.folders = folders;
        coverLoader = new JobSlot(generator);
        downloader = new JobSlot(generator);
        Levels = new SiteSearch<CommunityLevel>(generator, computer, "communitySearch", "levels", CommunityLevel.Read,
            folders.InstalledLevels());
        Levels.Changed += Notify;
    }

    public event Action? Changed;

    // The game does not know the new level yet.
    public event Action? Installed;

    // Also of a download that failed or was cancelled.
    public event Action<JobState>? DownloadEnded;

    public SiteSearch<CommunityLevel> Levels { get; }

    public bool HasDownloads => downloads.Count > 0;

    // Their covers are loaded before those of the search.
    public void ShowCovers(IEnumerable<CommunityLevel> levels)
    {
        shownLevels = levels.ToList();
    }

    // Covers are kept for one start of the game.
    public void ForgetCovers()
    {
        if (Directory.Exists(folders.CommunityCovers))
        {
            Directory.Delete(folders.CommunityCovers, true);
        }
    }

    public void Download(CommunityLevel level)
    {
        failures.Remove(level.Key);
        if (!IsDownloading(level) && !IsInstalled(level))
        {
            downloads.Add(level);
        }
        Notify();
    }

    public void CancelDownload(CommunityLevel level)
    {
        if (IsRunning(level))
        {
            downloader.Cancel();
        }
        Dequeue(level);
        Notify();
    }

    // Also while it waits for others.
    public bool IsDownloading(CommunityLevel level)
    {
        return downloads.Any(other => other.Key == level.Key);
    }

    // 0 to 1; 0 while it waits.
    public double DownloadFraction(CommunityLevel level)
    {
        if (!IsRunning(level))
        {
            return 0;
        }
        return downloader.Progress.Fraction;
    }

    // Empty unless the last download failed.
    public string DownloadFailure(CommunityLevel level)
    {
        if (failures.TryGetValue(level.Key, out string? failure))
        {
            return failure;
        }
        return "";
    }

    public bool IsInstalled(CommunityLevel level)
    {
        return Directory.Exists(FolderOf(level));
    }

    public string FolderOf(CommunityLevel level)
    {
        return Path.Combine(folders.Levels, level.FolderName);
    }

    // Of an installed level; empty if there is none.
    public string SongOf(CommunityLevel level)
    {
        if (!IsInstalled(level))
        {
            return "";
        }
        return Directory.EnumerateFiles(FolderOf(level))
            .Where(file => Path.GetExtension(file) is ".egg" or ".ogg")
            .DefaultIfEmpty("")
            .First();
    }

    // The default cover until the level's own is there.
    public string CoverOf(CommunityLevel level)
    {
        if (loadedCovers.Contains(level.Key))
        {
            return CoverFile(level);
        }
        return folders.DefaultCover;
    }

    public void Tick()
    {
        Levels.Tick();
        coverLoader.Tick();
        downloader.Tick();
        if (isPaused)
        {
            return;
        }
        LoadCovers();
        ContinueDownloads();
    }

    public void Pause()
    {
        isPaused = true;
        Levels.Pause();
        coverLoader.Cancel();
        downloader.Cancel();
    }

    public void Resume()
    {
        isPaused = false;
        Levels.Resume();
    }

    private string CoverFile(CommunityLevel level)
    {
        return Path.Combine(folders.CommunityCovers, level.FolderName + ".jpg");
    }

    private bool IsRunning(CommunityLevel level)
    {
        return downloader.IsRunning && downloads.Count > 0 && downloads[0].Key == level.Key;
    }

    private void Dequeue(CommunityLevel level)
    {
        downloads.RemoveAll(other => other.Key == level.Key);
    }

    private void LoadCovers()
    {
        if (coverLoader.IsRunning)
        {
            return;
        }
        List<CommunityLevel> batch = shownLevels.Concat(Levels.Found)
            .Where(level => level.CoverUrl.Length > 0 && !triedCovers.Contains(level.Key))
            .GroupBy(level => level.Key)
            .Select(sameLevels => sameLevels.First())
            .Take(CoversPerBatch)
            .ToList();
        if (batch.Count == 0)
        {
            return;
        }
        var covers = new JArray(batch.Select(level => new JObject { ["url"] = level.CoverUrl, ["cover"] = CoverFile(level) }));
        coverLoader.Start("communityCovers", new JObject { ["covers"] = covers }, (state, result) => TakeCovers(batch, state, result));
    }

    private void TakeCovers(List<CommunityLevel> batch, JobState state, string result)
    {
        if (state == JobState.Cancelled)
        {
            return;
        }
        triedCovers.UnionWith(batch.Select(level => level.Key));
        if (state == JobState.Succeeded)
        {
            IEnumerable<bool> loaded = JsonText.Parse(result)["loaded"]!.Select(value => value.Value<bool>());
            loadedCovers.UnionWith(batch.Zip(loaded, (level, isLoaded) => (level, isLoaded))
                .Where(entry => entry.isLoaded).Select(entry => entry.level.Key));
        }
        Notify();
    }

    private void ContinueDownloads()
    {
        if (downloader.IsRunning || downloads.Count == 0)
        {
            return;
        }
        CommunityLevel level = downloads[0];
        JObject request = folders.InstalledLevels();
        request["level"] = level.Content;
        request["temporaryFolder"] = folders.Download;
        downloader.Start("communityInstall", request, (state, result) => FinishDownload(level, state, result));
    }

    // A cancelled level that is still queued was only interrupted.
    private void FinishDownload(CommunityLevel level, JobState state, string result)
    {
        if (state == JobState.Failed)
        {
            failures[level.Key] = result;
        }
        if (state != JobState.Cancelled)
        {
            Dequeue(level);
        }
        if (state == JobState.Succeeded)
        {
            Installed?.Invoke();
        }
        DownloadEnded?.Invoke(state);
        Notify();
    }

    private void Notify()
    {
        Changed?.Invoke();
    }
}
