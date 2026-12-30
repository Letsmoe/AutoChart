using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Game;
using AutoChart.Logic;
using BeatSaberMarkupLanguage.Components;
using HMUI;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace AutoChart.Menu;

// Sets a workout up, and shows it or a playlist while it is played in order.
internal sealed class WorkoutPage : MenuPage
{
    private readonly ModServices services;
    private readonly SpriteCache sprites;
    private readonly LevelQueue queue;
    private readonly WorkoutLibrary workout;
    private readonly LevelCovers covers;
    private bool isSetupOpen;
    private WorkoutSetupPart setupPart = null!;
    private RunPart runPart = null!;

    public WorkoutPage(ModServices services, SpriteCache sprites)
    {
        this.services = services;
        this.sprites = sprites;
        queue = services.Queue;
        workout = services.Workout;
        covers = new LevelCovers(services.Folders.DefaultCover);
        workout.Changed += NotifyIfOpen;
        services.Community.Changed += NotifyIfOpen;
    }

    // The setup was closed.
    public event Action? Closed;

    // Whether it takes the place of the other pages.
    public bool IsWanted => isSetupOpen || queue.IsActive;

    public override int RowCount => ListedEntries.Count;

    public override int SelectedRow
    {
        get
        {
            if (!queue.IsActive || queue.Entry == null)
            {
                return -1;
            }
            return queue.Position;
        }
    }

    private IReadOnlyList<RunEntry> ListedEntries
    {
        get
        {
            if (queue.IsActive)
            {
                return queue.Entries;
            }
            return workout.Entries;
        }
    }

    public void Detach()
    {
        workout.Changed -= NotifyIfOpen;
        services.Community.Changed -= NotifyIfOpen;
    }

    public void OpenSetup()
    {
        isSetupOpen = true;
        workout.Look();
    }

    public void CloseSetup()
    {
        isSetupOpen = false;
        workout.Cancel();
    }

    public override CustomListTableData.CustomCellInfo RowAt(int row)
    {
        RunEntry entry = ListedEntries[row];
        string detail = StandingText(row) + entry.Detail;
        return new CustomListTableData.CustomCellInfo($"{row + 1}. {entry.Title}", detail, sprites.Load(CoverOf(entry)));
    }

    public override void Search(string text)
    {
    }

    public override void SelectRow(int row)
    {
    }

    public override void ShowCard()
    {
        services.Community.ShowCovers(ListedEntries.Where(entry => entry.Download != null).Select(entry => entry.Download!));
        setupPart.SetActive(!queue.IsActive);
        runPart.SetActive(queue.IsActive);
        if (queue.IsActive)
        {
            runPart.Show();
            return;
        }
        setupPart.Show();
    }

    public override void Animate()
    {
        if (queue.IsActive)
        {
            runPart.ShowState();
            return;
        }
        // Looking is given up when a level is played.
        if (isSetupOpen && !workout.WasLooked && !workout.IsLooking)
        {
            workout.Look();
        }
    }

    protected override void BuildCard(Transform root)
    {
        setupPart = new WorkoutSetupPart(root, workout, Start, () => Closed?.Invoke());
        runPart = new RunPart(root, queue);
    }

    private void Start()
    {
        List<RunEntry> entries = workout.Entries.ToList();
        if (entries.Count == 0)
        {
            return;
        }
        isSetupOpen = false;
        queue.Start("Workout", entries);
    }

    // Empty before the run starts.
    private string StandingText(int row)
    {
        if (!queue.IsActive || row > queue.Position)
        {
            return "";
        }
        if (row == queue.Position)
        {
            return "Next - ";
        }
        return "Done - ";
    }

    private string CoverOf(RunEntry entry)
    {
        if (entry.Download != null)
        {
            return services.Community.CoverOf(entry.Download);
        }
        return covers.CoverOf(entry.Folder);
    }
}

internal sealed class WorkoutSetupPart
{
    private const int MinuteStep = 5;
    private const float MinutesFontSize = 6;
    private const float SegmentFontSize = 3;

    private static readonly Box HeadingBox = new(37, 27.5f, 62, 11);
    private static readonly Box ShorterBox = new(20, 19.5f, 10, 7);
    private static readonly Box MinutesBox = new(37, 19.5f, 22, 8);
    private static readonly Box LongerBox = new(54, 19.5f, 10, 7);
    private static readonly Box LevelLabelBox = new(37, 12.5f, 62, 6);
    private static readonly Box LevelBox = new(37, 7, 64, 6.5f);
    private static readonly Box ToughnessLabelBox = new(37, 0.5f, 62, 6);
    private static readonly Box ToughnessBox = new(37, -5, 62, 6.5f);
    private static readonly Box PlanBox = new(37, -14, 62, 9);
    private static readonly Box ShuffleBox = new(23, -35, 28, 7);
    private static readonly Box CloseBox = new(52, -35, 24, 7);

    private readonly WorkoutLibrary workout;
    private readonly GameObject part;
    private readonly TextMeshProUGUI minutesText;
    private readonly TextMeshProUGUI planText;
    private readonly TextSegmentedControl levels;
    private readonly Button startButton;
    private IReadOnlyList<string> shownLevels;

    public WorkoutSetupPart(Transform root, WorkoutLibrary workout, Action onStart, Action onClose)
    {
        this.workout = workout;
        part = Widgets.AddPart(root, "Setup");
        Transform content = part.transform;
        Widgets.AddText(content, CardLayout.TitleFontSize, HeadingBox, Palette.Active, "Workout");
        Widgets.AddSmallButton(content, "<", ShorterBox, () => workout.AddMinutes(-MinuteStep));
        minutesText = Widgets.AddText(content, MinutesFontSize, MinutesBox, Palette.Active);
        Widgets.AddSmallButton(content, ">", LongerBox, () => workout.AddMinutes(MinuteStep));
        Widgets.AddText(content, CardLayout.ArtistFontSize, LevelLabelBox, Palette.Muted, "Your level");
        shownLevels = workout.LevelNames;
        levels = Widgets.AddSegments(content, shownLevels, workout.LevelChoice, LevelBox, workout.SetLevelChoice, SegmentFontSize);
        Widgets.AddText(content, CardLayout.ArtistFontSize, ToughnessLabelBox, Palette.Muted, "How hard");
        int toughness = WorkoutLibrary.Toughnesses.TakeWhile(name => name != workout.Toughness).Count();
        Widgets.AddSegments(content, WorkoutLibrary.Toughnesses, toughness, ToughnessBox,
            choice => workout.SetToughness(WorkoutLibrary.Toughnesses[choice]), SegmentFontSize);
        planText = Widgets.AddText(content, CardLayout.StatusFontSize, PlanBox, Palette.Muted);
        planText.textWrappingMode = TextWrappingModes.Normal;
        startButton = Widgets.AddMainButton(content, "Start", CardLayout.Action, onStart);
        Widgets.AddSmallButton(content, "Other mix", ShuffleBox, workout.Shuffle);
        Widgets.AddSmallButton(content, "Close", CloseBox, onClose);
    }

    public void SetActive(bool isActive)
    {
        part.SetActive(isActive);
    }

    public void Show()
    {
        minutesText.text = $"{workout.Minutes} min";
        ShowLevels();
        planText.text = workout.StatusText;
        startButton.gameObject.SetActive(!workout.IsLooking && workout.Entries.Count > 0);
    }

    private void ShowLevels()
    {
        IReadOnlyList<string> names = workout.LevelNames;
        if (!names.SequenceEqual(shownLevels))
        {
            shownLevels = names;
            levels.SetTexts(names);
        }
        if (levels.selectedCellNumber != workout.LevelChoice)
        {
            levels.SelectCellWithNumber(workout.LevelChoice);
        }
    }
}

internal sealed class RunPart
{
    private const float CountdownFontSize = 11;
    private const float WordFontSize = 6;

    private static readonly Box HeadingBox = new(37, 27.5f, 62, 11);
    private static readonly Box ProgressBox = new(37, 20, 62, 6);
    private static readonly Box StateBox = new(37, 11, 62, 14);
    private static readonly Box TitleBox = new(37, 0.5f, 62, 11);
    private static readonly Box DetailBox = new(37, -7, 62, 10);
    private static readonly Box NoticeBox = new(37, -16, 62, 9);
    private static readonly Box FirstControlBox = new(16, -26, 20, 8);
    private static readonly Box SecondControlBox = new(37, -26, 20, 8);
    private static readonly Box StopBox = new(58, -26, 20, 8);

    private readonly LevelQueue queue;
    private readonly GameObject part;
    private readonly TextMeshProUGUI headingText;
    private readonly TextMeshProUGUI progressText;
    private readonly TextMeshProUGUI stateText;
    private readonly TextMeshProUGUI titleText;
    private readonly TextMeshProUGUI detailText;
    private readonly TextMeshProUGUI noticeText;
    private readonly Button firstButton;
    private readonly Button skipButton;
    private readonly Button stopButton;
    private readonly Button doneButton;

    public RunPart(Transform root, LevelQueue queue)
    {
        this.queue = queue;
        part = Widgets.AddPart(root, "Run");
        Transform content = part.transform;
        headingText = Widgets.AddText(content, CardLayout.TitleFontSize, HeadingBox, Palette.Active);
        progressText = Widgets.AddText(content, CardLayout.ArtistFontSize, ProgressBox, Palette.Muted);
        stateText = Widgets.AddText(content, CountdownFontSize, StateBox, Palette.Cyan);
        titleText = Widgets.AddText(content, CardLayout.TitleFontSize, TitleBox, Palette.Active);
        detailText = Widgets.AddText(content, CardLayout.ArtistFontSize, DetailBox, Palette.Muted);
        detailText.textWrappingMode = TextWrappingModes.Normal;
        noticeText = Widgets.AddText(content, CardLayout.StatusFontSize, NoticeBox, Palette.Muted);
        noticeText.textWrappingMode = TextWrappingModes.Normal;
        firstButton = Widgets.AddSmallButton(content, "Pause", FirstControlBox, PressFirst);
        skipButton = Widgets.AddSmallButton(content, "Skip", SecondControlBox, queue.Skip);
        stopButton = Widgets.AddSmallButton(content, "Stop", StopBox, queue.Stop);
        doneButton = Widgets.AddMainButton(content, "Done", CardLayout.Action, queue.Close);
    }

    public void SetActive(bool isActive)
    {
        part.SetActive(isActive);
    }

    public void Show()
    {
        bool isFinished = queue.State == RunState.Finished;
        firstButton.gameObject.SetActive(!isFinished);
        stopButton.gameObject.SetActive(!isFinished);
        skipButton.gameObject.SetActive(!isFinished && queue.State != RunState.Playing);
        doneButton.gameObject.SetActive(isFinished);
        Widgets.LabelOf(firstButton).text = FirstText();
        ShowState();
        if (isFinished)
        {
            ShowSummary();
            return;
        }
        ShowNextLevel();
    }

    // Runs every frame, as it changes while the state does not.
    public void ShowState()
    {
        string text = StateText();
        if (stateText.text == text)
        {
            return;
        }
        stateText.text = text;
        stateText.fontSize = WordFontSize;
        if (queue.State == RunState.Countdown)
        {
            stateText.fontSize = CountdownFontSize;
        }
    }

    private string StateText()
    {
        return queue.State switch
        {
            RunState.Countdown => queue.SecondsLeft.ToString(),
            RunState.Paused => "Paused",
            RunState.Preparing => queue.WaitingText,
            RunState.Playing => "Playing",
            _ => "",
        };
    }

    private string FirstText()
    {
        return queue.State switch
        {
            RunState.Paused => "Resume",
            RunState.Playing => "Go on",
            _ => "Pause",
        };
    }

    // Pauses or goes on, whichever fits the state.
    private void PressFirst()
    {
        switch (queue.State)
        {
            case RunState.Paused:
                queue.Resume();
                return;
            case RunState.Playing:
                queue.GoOn();
                return;
            default:
                queue.Pause();
                return;
        }
    }

    private void ShowSummary()
    {
        headingText.text = queue.Title + " done";
        progressText.text = "";
        titleText.text = "";
        detailText.text = queue.Summary;
        noticeText.text = queue.BestMoment;
        // Then there is room to say why the last level was skipped.
        if (queue.BestMoment.Length == 0)
        {
            noticeText.text = queue.Notice;
        }
    }

    private void ShowNextLevel()
    {
        headingText.text = queue.Title;
        progressText.text = $"Level {queue.Position + 1} of {queue.Entries.Count}";
        titleText.text = queue.Entry!.Title;
        detailText.text = queue.Entry.Detail;
        noticeText.text = queue.Notice;
    }
}
