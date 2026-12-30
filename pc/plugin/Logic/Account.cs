using System;
using System.IO;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// The player's account on the site, if they linked one, and the sync of its songs and levels. Asks the site for nothing
// without one.
public sealed class Account
{
    // While the menus are open, so that a song added on the site comes soon.
    public const double SecondsBetweenSyncs = 60;
    public const string UnlinkedText = "This game is not linked to an account any more";
    public const string SyncIsOffText = "Nothing is synced: both switches are off";

    private readonly IComputer computer;
    private readonly ModFolders folders;
    private readonly Importer importer;
    private readonly SettingsFile settings;
    private readonly JobSlot linker;
    private readonly JobSlot syncer;
    private readonly JobSlot unlinker;

    // Null without an account. Its token must not be logged.
    private JObject? linked;
    private string lastText = "";
    private double nextSyncAt;
    private bool isPaused;

    public Account(IGenerator generator, IComputer computer, ModFolders folders, Importer importer, SettingsFile settings)
    {
        this.computer = computer;
        this.folders = folders;
        this.importer = importer;
        this.settings = settings;
        linker = new JobSlot(generator);
        syncer = new JobSlot(generator);
        unlinker = new JobSlot(generator);
        linked = ReadAccount(folders.Account);
    }

    public event Action? Changed;

    // Another account starts anew, so whatever belongs to the last one has to go.
    public event Action? Forgotten;

    public bool IsSignedIn => linked != null;

    public bool IsSigningIn { get; private set; }

    // Empty until the site answered.
    public string Code { get; private set; } = "";

    // Empty without an account, like the name.
    public string Token => JsonText.TextOf(linked?["token"]);

    public string Name => JsonText.TextOf(linked?["name"]);

    public bool IsDownloading => settings.SyncIsDownloading;

    public bool IsUploading => settings.SyncIsUploading;

    // How the sync or signing in is going, or how it ended.
    public string StatusText
    {
        get
        {
            if (syncer.IsRunning)
            {
                return syncer.Progress.Step;
            }
            if (IsSignedIn && !IsSyncing())
            {
                return SyncIsOffText;
            }
            return lastText;
        }
    }

    // Asks the site for a code; the player enters it there.
    public void SignIn()
    {
        if (linker.IsRunning || IsSignedIn)
        {
            return;
        }
        IsSigningIn = true;
        lastText = "";
        linker.Start("accountStartLink", new JObject(), ShowCode);
        Notify();
    }

    public void CancelSignIn()
    {
        linker.Cancel();
    }

    // Songs and levels stay where they are. Without a connection the player can still unlink the game on the site.
    public void SignOut()
    {
        if (linked == null)
        {
            return;
        }
        if (!unlinker.IsRunning)
        {
            unlinker.Start("accountEndLink", new JObject { ["token"] = Token }, (_, _) => { });
        }
        Forget("");
    }

    // The site no longer knows this token.
    public void EndLink(string token)
    {
        if (token == Token)
        {
            Forget(UnlinkedText);
        }
    }

    public void SetDownloading(bool isOn)
    {
        settings.SyncIsDownloading = isOn;
        SyncAnew();
    }

    public void SetUploading(bool isOn)
    {
        settings.SyncIsUploading = isOn;
        SyncAnew();
    }

    public void Tick()
    {
        linker.Tick();
        syncer.Tick();
        unlinker.Tick();
        bool isDue = computer.Seconds >= nextSyncAt;
        if (!isPaused && linked != null && IsSyncing() && isDue && !syncer.IsRunning)
        {
            StartSync();
        }
    }

    public void Pause()
    {
        if (isPaused)
        {
            return;
        }
        isPaused = true;
        linker.Cancel();
        syncer.Cancel();
        nextSyncAt = 0;
    }

    public void Resume()
    {
        isPaused = false;
    }

    // Starts without an account if the file is missing or broken.
    private static JObject? ReadAccount(string path)
    {
        try
        {
            JObject content = JsonText.Parse(File.ReadAllText(path));
            if (JsonText.TextOf(content["token"]).Length > 0)
            {
                return content;
            }
        }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException or JsonException)
        {
            return null;
        }
        return null;
    }

    private bool IsSyncing()
    {
        return IsDownloading || IsUploading;
    }

    private void ShowCode(JobState state, string result)
    {
        if (state != JobState.Succeeded)
        {
            FinishSignIn(state, result);
            return;
        }
        JObject link = JsonText.Parse(result);
        Code = JsonText.TextOf(link["code"]);
        linker.Start("accountWaitForLink", link, FinishSignIn);
        if (isPaused)
        {
            linker.Cancel();
        }
        Notify();
    }

    // The player may have entered the code just before cancelling; the link counts then.
    private void FinishSignIn(JobState state, string result)
    {
        IsSigningIn = false;
        Code = "";
        if (state == JobState.Failed)
        {
            lastText = result;
        }
        if (state == JobState.Succeeded)
        {
            linked = JsonText.Parse(result);
            Directory.CreateDirectory(folders.Private);
            File.WriteAllText(folders.Account, linked.ToString());
            nextSyncAt = 0;
        }
        Notify();
    }

    private void Forget(string text)
    {
        linked = null;
        lastText = text;
        syncer.Cancel();
        File.Delete(folders.Account);
        File.Delete(folders.SyncJournal);
        Forgotten?.Invoke();
        Notify();
    }

    private void SyncAnew()
    {
        lastText = "";
        nextSyncAt = 0;
        syncer.Cancel();
        Notify();
    }

    private void StartSync()
    {
        string token = Token;
        nextSyncAt = double.MaxValue;
        var request = new JObject
        {
            ["token"] = token,
            ["isDownloading"] = IsDownloading,
            ["isUploading"] = IsUploading,
            ["songFolders"] = new JArray(folders.Songs, importer.MusicFolder),
            ["dataFolder"] = folders.Private,
            ["levelsFolder"] = folders.Levels,
            ["importJournal"] = folders.Journal,
        };
        syncer.Start("accountSync", request, (state, result) => FinishSync(token, state, result));
    }

    private void FinishSync(string token, JobState state, string result)
    {
        nextSyncAt = Math.Min(nextSyncAt, computer.Seconds + SecondsBetweenSyncs);
        if (state == JobState.Succeeded)
        {
            TakeSync(token, JsonText.Parse(result));
        }
        if (state == JobState.Failed)
        {
            lastText = result;
        }
        if (state == JobState.Cancelled)
        {
            // Nobody tells what had arrived by then.
            nextSyncAt = 0;
            importer.LoadAddedLevels();
            importer.Rescan();
        }
        Notify();
    }

    private void TakeSync(string token, JObject answer)
    {
        if (answer.Value<bool>("isUnlinked"))
        {
            EndLink(token);
        }
        else
        {
            lastText = JsonText.TextOf(answer["text"]);
        }
        bool hasNewLevels = answer.Value<int>("levelsDownloaded") > 0;
        if (hasNewLevels)
        {
            importer.LoadAddedLevels();
        }
        if (hasNewLevels || answer.Value<int>("songsDownloaded") > 0)
        {
            importer.Rescan();
        }
    }

    private void Notify()
    {
        Changed?.Invoke();
    }
}
