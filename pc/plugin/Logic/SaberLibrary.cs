using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// A saber that somebody published on the site.
public sealed class SiteSaber : ISiteEntry
{
    private SiteSaber(JObject content)
    {
        Content = content;
    }

    // For the generator.
    public JObject Content { get; }

    public string Key => Id;

    public string Id => JsonText.TextOf(Content["id"]);

    public string Title => JsonText.TextOf(Content["title"]);

    public string Maker => JsonText.TextOf(Content["maker"]);

    public int Downloads => Content.Value<int>("downloads");

    public SaberChoice Choice => new(SaberSource.Site, Id);

    public static SiteSaber Read(JObject content)
    {
        return new SiteSaber(content);
    }
}

// Searches the sabers on the site, installs the ones the player asks for and keeps the choice of one.
public sealed class SaberLibrary
{
    private readonly ModFolders folders;
    private readonly ISaberShelf shelf;
    private readonly JobSlot downloader;
    private readonly JobSlot viewer;
    // By saber.
    private readonly Dictionary<string, string> failures = new();
    private readonly HashSet<string> viewed = new();

    private string downloadedId = "";
    // Until it is loaded or fails.
    private SiteSaber? wantedView;
    private bool isPaused;

    public SaberLibrary(IGenerator generator, IComputer computer, ModFolders folders, ISaberShelf shelf)
    {
        this.folders = folders;
        this.shelf = shelf;
        downloader = new JobSlot(generator);
        viewer = new JobSlot(generator);
        OnSite = new SiteSearch<SiteSaber>(generator, computer, "saberSearch", "sabers", SiteSaber.Read, new JObject());
        OnSite.Changed += Notify;
        Shelf = shelf.Send(new JObject { ["command"] = "show" });
    }

    public event Action? Changed;

    // The player holds another saber or colour.
    public event Action? Chosen;

    public SiteSearch<SiteSaber> OnSite { get; }

    public ShelfContent Shelf { get; private set; }

    public void Choose(SaberChoice choice, SaberColors? colors)
    {
        var command = new JObject { ["command"] = "choose", ["saber"] = choice.ToContent() };
        if (colors != null)
        {
            command["colors"] = colors.ToContent();
        }
        Shelf = shelf.Send(command);
        Chosen?.Invoke();
        Notify();
    }

    // The game's saber takes the place of the chosen one.
    public void Remove(SaberChoice choice)
    {
        if (Shelf.Choice.IsSame(choice))
        {
            Choose(SaberChoice.Game, Shelf.Colors);
        }
        Shelf = shelf.Send(new JObject { ["command"] = "remove", ["id"] = choice.Id });
        Notify();
    }

    public bool IsInstalled(string id)
    {
        return Shelf.Installed.Any(saber => saber.Choice.Id == id);
    }

    // The folder whose file shows the saber; empty while there is none.
    public string FolderOf(SaberChoice choice)
    {
        if (choice.Source == SaberSource.Own || (choice.Source == SaberSource.Site && IsInstalled(choice.Id)))
        {
            return folders.Sabers;
        }
        if (choice.Source == SaberSource.Site && viewed.Contains(choice.Id))
        {
            return folders.ViewedSabers;
        }
        return "";
    }

    // Does nothing while another saber is downloaded.
    public void Download(SiteSaber saber)
    {
        if (downloader.IsRunning)
        {
            return;
        }
        failures.Remove(saber.Id);
        downloadedId = saber.Id;
        downloader.Start("saberInstall", InstallRequest(saber, folders.Sabers),
            (state, result) => FinishDownload(saber.Id, state, result));
        Notify();
    }

    public void CancelDownload()
    {
        downloader.Cancel();
    }

    public bool IsDownloading(string id)
    {
        return downloader.IsRunning && downloadedId == id;
    }

    public double DownloadFraction()
    {
        return downloader.Progress.Fraction;
    }

    // Empty unless the last download failed.
    public string DownloadFailure(string id)
    {
        if (failures.TryGetValue(id, out string? failure))
        {
            return failure;
        }
        return "";
    }

    // Gets a saber to look at without installing it. Only the last one asked for is loaded.
    public void LoadView(SiteSaber saber)
    {
        if (IsLoadingView(saber.Id) || viewed.Contains(saber.Id))
        {
            return;
        }
        wantedView = saber;
        viewer.Cancel();
    }

    public bool IsLoadingView(string id)
    {
        return wantedView?.Id == id;
    }

    public void Tick()
    {
        OnSite.Tick();
        downloader.Tick();
        viewer.Tick();
        if (isPaused || wantedView == null || viewer.IsRunning)
        {
            return;
        }
        SiteSaber saber = wantedView;
        viewer.Start("saberInstall", InstallRequest(saber, folders.ViewedSabers), (state, _) => FinishView(saber, state));
    }

    public void Pause()
    {
        isPaused = true;
        OnSite.Pause();
        downloader.Cancel();
        viewer.Cancel();
    }

    public void Resume()
    {
        isPaused = false;
        OnSite.Resume();
    }

    // Views are kept for one start of the game.
    public void ForgetViews()
    {
        if (Directory.Exists(folders.ViewedSabers))
        {
            Directory.Delete(folders.ViewedSabers, true);
        }
    }

    private static JObject InstallRequest(SiteSaber saber, string folder)
    {
        return new JObject { ["saber"] = saber.Content, ["folder"] = folder };
    }

    private void FinishDownload(string id, JobState state, string result)
    {
        if (state == JobState.Failed)
        {
            failures[id] = result;
        }
        Shelf = shelf.Send(new JObject { ["command"] = "show" });
        Notify();
    }

    // The next tick loads what is still wanted.
    private void FinishView(SiteSaber saber, JobState state)
    {
        if (wantedView != saber || state == JobState.Cancelled)
        {
            return;
        }
        wantedView = null;
        if (state == JobState.Succeeded)
        {
            viewed.Add(saber.Id);
        }
        Notify();
    }

    private void Notify()
    {
        Changed?.Invoke();
    }
}
