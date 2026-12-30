using System;
using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// Levels that somebody put together on the site and sent to the player.
public sealed class Playlist
{
    private Playlist(JObject content)
    {
        Content = content;
        Levels = content["levels"]!.Cast<JObject>().Select(CommunityLevel.Read).ToList();
    }

    // For the generator.
    public JObject Content { get; }

    public string Id => JsonText.TextOf(Content["id"]);

    public string Title => JsonText.TextOf(Content["title"]);

    // May be empty.
    public string Description => JsonText.TextOf(Content["description"]);

    public string Owner => JsonText.TextOf(Content["owner"]);

    // Such as "12 levels".
    public string CountText => JsonText.TextOf(Content["countText"]);

    // In the order of the playlist.
    public IReadOnlyList<CommunityLevel> Levels { get; }

    public static Playlist Read(JObject content)
    {
        return new Playlist(content);
    }
}

public sealed class PlaylistStanding
{
    public int Downloaded { get; set; }

    public int Total { get; set; }

    // Levels of it are being downloaded or wait for it.
    public bool IsDownloading { get; set; }

    // One of its levels that the community library has.
    public CommunityLevel? Current { get; set; }

    // Of a missing level; empty if none failed.
    public string Failure { get; set; } = "";
}

// Which levels of the playlists come next. Takes the commands that autochart_run.h lists.
public interface IPlaylistDownloads : IDisposable
{
    JObject Send(JObject command);
}

// The playlists that the account sent to the game. Downloads their missing levels one after the other, unless downloading
// from the account is switched off.
public sealed class PlaylistLibrary
{
    // As often as the account's songs.
    public const double SecondsBetweenRefreshes = 60;

    private readonly Account account;
    private readonly IComputer computer;
    private readonly CommunityLibrary community;
    private readonly ModFolders folders;
    private readonly IRules rules;
    private readonly Func<IPlaylistDownloads> openDownloads;
    private readonly SiteQuestion question;
    private IPlaylistDownloads downloads;
    private List<Playlist> received = new();
    private double refreshAt;
    private bool isPaused;

    public PlaylistLibrary(IGenerator generator, Account account, IComputer computer, CommunityLibrary community, ModFolders folders,
        IRules rules, Func<IPlaylistDownloads> openDownloads)
    {
        this.account = account;
        this.computer = computer;
        this.community = community;
        this.folders = folders;
        this.rules = rules;
        this.openDownloads = openDownloads;
        downloads = openDownloads();
        question = new SiteQuestion(generator, account, "playlists");
        question.Answered += FinishRefresh;
        community.DownloadEnded += FinishDownload;
        account.Forgotten += Forget;
    }

    public event Action? Changed;

    public IReadOnlyList<Playlist> Playlists => received;

    // Whether missing levels are downloaded without the player asking.
    private bool IsAutomatic => account.IsDownloading && computer.FreeBytes(folders.Levels) >= Importer.MinFreeBytes;

    // Null if the playlist is not there any more.
    public Playlist? Find(string id)
    {
        return received.FirstOrDefault(playlist => playlist.Id == id);
    }

    public PlaylistStanding StandingOf(Playlist playlist)
    {
        JObject answer = Send("show");
        var waiting = new HashSet<string>(answer["waiting"]!.Select(JsonText.TextOf));
        var standing = new PlaylistStanding { Total = playlist.Levels.Count };
        foreach (CommunityLevel level in playlist.Levels)
        {
            AddTo(standing, level);
            standing.IsDownloading = standing.IsDownloading || waiting.Contains(level.FolderName);
        }
        return standing;
    }

    // After a failure the waiting levels pause; the failure says more than a count that stands still.
    public string TextOf(PlaylistStanding standing)
    {
        bool isStalled = standing.Current == null && standing.Failure.Length > 0;
        if (standing.IsDownloading && !isStalled)
        {
            int number = Math.Min(standing.Downloaded + 1, standing.Total);
            return $"Downloading, {number} of {standing.Total}";
        }
        if (standing.Failure.Length > 0)
        {
            return standing.Failure;
        }
        var request = new JObject { ["downloaded"] = standing.Downloaded, ["total"] = standing.Total };
        return JsonText.TextOf(rules.Ask("downloadedText", request)["text"]);
    }

    // 0 to 1.
    public double FractionOf(PlaylistStanding standing)
    {
        double done = standing.Downloaded;
        if (standing.Current != null)
        {
            done += community.DownloadFraction(standing.Current);
        }
        return done / Math.Max(1, standing.Total);
    }

    public void Download(Playlist playlist)
    {
        Send("request", playlist);
        ContinueDownloads();
        Notify();
    }

    public void CancelDownload(Playlist playlist)
    {
        Send("stop", playlist);
        foreach (CommunityLevel level in playlist.Levels.Where(community.IsDownloading))
        {
            community.CancelDownload(level);
        }
        ContinueDownloads();
        Notify();
    }

    public void Tick()
    {
        question.Tick();
        if (isPaused || !account.IsSignedIn || question.IsOpen || computer.Seconds < refreshAt)
        {
            return;
        }
        question.Ask(folders.InstalledLevels());
    }

    public void Pause()
    {
        isPaused = true;
        question.Pause();
        refreshAt = 0;
    }

    public void Resume()
    {
        if (!isPaused)
        {
            return;
        }
        isPaused = false;
        question.Resume();
        ContinueDownloads();
    }

    private void AddTo(PlaylistStanding standing, CommunityLevel level)
    {
        if (community.IsInstalled(level))
        {
            standing.Downloaded++;
            return;
        }
        if (standing.Failure.Length == 0)
        {
            standing.Failure = community.DownloadFailure(level);
        }
        if (!community.IsDownloading(level))
        {
            return;
        }
        standing.IsDownloading = true;
        // The running one is preferred over waiting ones.
        if (standing.Current == null || community.DownloadFraction(level) > 0)
        {
            standing.Current = level;
        }
    }

    // Without a connection the playlists stay as they were.
    private void FinishRefresh()
    {
        refreshAt = computer.Seconds + SecondsBetweenRefreshes;
        if (question.Failure.Length > 0 || question.Answer == null)
        {
            return;
        }
        received = question.Answer["playlists"]!.Cast<JObject>().Select(Playlist.Read).ToList();
        var contents = new JArray(received.Select(playlist => playlist.Content));
        downloads.Send(new JObject { ["command"] = "set", ["playlists"] = contents });
        ContinueDownloads();
        Notify();
    }

    // A failed download waits for the next refresh, so that a lost connection does not fail every level at once.
    private void FinishDownload(JobState state)
    {
        if (state != JobState.Failed)
        {
            ContinueDownloads();
        }
    }

    // Only one level at a time goes to the library, so that the player's own downloads do not wait for a whole playlist.
    private void ContinueDownloads()
    {
        if (isPaused || community.HasDownloads || received.Count == 0)
        {
            return;
        }
        if (Send("next")["next"] is JObject level)
        {
            community.Download(CommunityLevel.Read(level));
        }
    }

    // Another account has playlists of its own.
    private void Forget()
    {
        question.Forget();
        received.Clear();
        downloads.Dispose();
        downloads = openDownloads();
        refreshAt = 0;
        Notify();
    }

    private JObject Send(string command, Playlist? playlist = null)
    {
        var request = new JObject { ["command"] = command, ["isAutomatic"] = IsAutomatic };
        if (playlist != null)
        {
            request["playlist"] = playlist.Id;
        }
        return downloads.Send(request);
    }

    private void Notify()
    {
        Changed?.Invoke();
    }
}
