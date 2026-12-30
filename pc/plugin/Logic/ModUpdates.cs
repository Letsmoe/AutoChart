using System;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public enum UpdateState
{
    Nothing,
    Available,
    NeedsOtherMods,
    Installing,
    Failed,
    Ready,
}

// Looks for a newer version of the mod once per start of the game, and installs it when the player wants it. BSIPA puts
// the new files in place at the next start.
public sealed class ModUpdates
{
    public const double RetrySeconds = 600;

    private readonly IComputer computer;
    private readonly ModFolders folders;
    private readonly string gameVersion;
    private readonly JobSlot looker;
    private readonly JobSlot installer;
    private JObject? found;
    private bool isPaused;
    private bool wasAnswered;
    private double lookAgainAt;

    public ModUpdates(IGenerator generator, IComputer computer, ModFolders folders, string gameVersion)
    {
        this.computer = computer;
        this.folders = folders;
        this.gameVersion = gameVersion;
        looker = new JobSlot(generator);
        installer = new JobSlot(generator);
    }

    public event Action? Changed;

    public UpdateState State { get; private set; }

    // Why the last installation failed.
    public string Failure { get; private set; } = "";

    public string Title => State switch
    {
        UpdateState.Nothing => "",
        UpdateState.Installing => $"Updating to {Version}",
        UpdateState.Ready => $"{Version} is installed",
        _ => $"AutoChart {Version} is out",
    };

    public string Detail => State switch
    {
        UpdateState.Nothing => "",
        UpdateState.Installing => $"{Math.Round(100 * installer.Progress.Fraction)} %",
        UpdateState.Ready => "Start the game again to play it",
        UpdateState.NeedsOtherMods => "Get it on autochart.dev/mod",
        UpdateState.Failed => Failure,
        _ => JsonText.TextOf(found!["notes"]),
    };

    public string Action => State switch
    {
        UpdateState.Available => "Update",
        UpdateState.Failed => "Try again",
        UpdateState.Ready => "Quit game",
        _ => "",
    };

    private string Version => JsonText.TextOf(found!["version"]);

    public void Install()
    {
        if (State != UpdateState.Available && State != UpdateState.Failed)
        {
            return;
        }
        var request = new JObject
        {
            ["update"] = found!.DeepClone(),
            ["pendingFolder"] = folders.PendingUpdates,
            ["temporaryFolder"] = folders.Update,
        };
        installer.Start("updateInstall", request, FinishInstall);
        Change(UpdateState.Installing);
    }

    public void Tick()
    {
        looker.Tick();
        installer.Tick();
        if (isPaused || wasAnswered || looker.IsRunning || computer.Seconds < lookAgainAt)
        {
            return;
        }
        looker.Start("updateLook", new JObject { ["gameVersion"] = gameVersion }, FinishLook);
    }

    public void Pause()
    {
        isPaused = true;
        looker.Cancel();
        installer.Cancel();
    }

    public void Resume()
    {
        isPaused = false;
    }

    private void FinishLook(JobState state, string result)
    {
        if (state == JobState.Cancelled)
        {
            return;
        }
        if (state == JobState.Failed)
        {
            lookAgainAt = computer.Seconds + RetrySeconds;
            return;
        }
        wasAnswered = true;
        found = JsonText.Parse(result)["update"] as JObject;
        if (found == null)
        {
            return;
        }
        if (found.Value<bool>("needsOtherMods"))
        {
            Change(UpdateState.NeedsOtherMods);
            return;
        }
        Change(UpdateState.Available);
    }

    private void FinishInstall(JobState state, string result)
    {
        if (state == JobState.Failed)
        {
            Failure = result;
            Change(UpdateState.Failed);
            return;
        }
        if (state == JobState.Cancelled)
        {
            Change(UpdateState.Available);
            return;
        }
        Change(UpdateState.Ready);
    }

    private void Change(UpdateState state)
    {
        State = state;
        Changed?.Invoke();
    }
}
