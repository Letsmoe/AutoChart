using System.Collections.Generic;
using System.Linq;
using AutoChart.Game;
using AutoChart.Logic;
using BeatSaberMarkupLanguage;
using BeatSaberMarkupLanguage.Components;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace AutoChart.Menu;

internal enum SongFilter
{
    All,
    Playable,
    NotPlayed,
}

// The songs of the player's folders and the levels made of them.
internal sealed class SongPage : MenuPage
{
    private const float ReadyFontSize = 4.6f;
    private const float ClockFontSize = 9;
    private const float StepFontSize = 3.6f;
    // The share of the remaining way that the progress bar moves in a second is about 1 - e^-6.
    private const float ProgressSpeed = 6;
    private const float PulseSeconds = 0.6f;
    private const float PulseSize = 0.14f;

    private static readonly Box ClockBox = new(37, -11, 62, 20);
    private static readonly Box StepBox = new(37, -18.5f, 62, 8);
    private static readonly Box ProgressBox = new(37, -24, 56, 1.8f);

    private readonly ModServices services;
    private readonly LevelStarter starter;
    private readonly PreviewPlayer preview;
    private readonly SpriteCache sprites;
    private readonly Importer importer;

    private List<SongEntry> listed = new();
    private string searchText = "";
    private string selectedSong = "";
    // Shown for the selected song in place of its state.
    private string notice = "";
    // The song whose progress the card shows; empty if it shows none.
    private string watchedSong = "";
    private float shownProgress;
    private float pulseSecondsLeft;

    private SongHeader header = null!;
    private DifficultyChoice difficulty = null!;
    private GameObject choicePart = null!;
    private GameObject progressPart = null!;
    private TextMeshProUGUI statusText = null!;
    private TextMeshProUGUI clockText = null!;
    private TextMeshProUGUI stepText = null!;
    private Button playButton = null!;
    private Button generateButton = null!;
    private ProgressBar progressBar = null!;

    public SongPage(ModServices services, LevelStarter starter, PreviewPlayer preview, SpriteCache sprites)
    {
        this.services = services;
        this.starter = starter;
        this.preview = preview;
        this.sprites = sprites;
        importer = services.Importer;
        importer.Changed += Update;
        services.Covers.Changed += Notify;
    }

    public SongFilter Filter { get; set; } = SongFilter.All;

    public override int RowCount => listed.Count;

    public override int SelectedRow => listed.FindIndex(song => song.Path == selectedSong);

    public void Detach()
    {
        importer.Changed -= Update;
        services.Covers.Changed -= Notify;
    }

    public override CustomListTableData.CustomCellInfo RowAt(int row)
    {
        SongEntry song = listed[row];
        string detail = SongTexts.RowDetail(song, importer.IsGenerating(song.Path));
        return new CustomListTableData.CustomCellInfo(song.Title, detail, CoverOf(song));
    }

    public override void Open()
    {
        base.Open();
        ListSongs();
    }

    public override void Search(string text)
    {
        searchText = text;
        ListSongs();
    }

    public override void SelectRow(int row)
    {
        Select(listed[row].Path);
        preview.Play(selectedSong);
    }

    public void Select(string song)
    {
        selectedSong = song;
        notice = "";
    }

    public void ForgetNotice()
    {
        notice = "";
    }

    public override void ShowCard()
    {
        SongEntry? song = importer.Find(selectedSong);
        if (song == null)
        {
            ShowEmptyCard();
            return;
        }
        ShowSong(song);
    }

    public override void Animate()
    {
        if (watchedSong.Length > 0)
        {
            AnimateProgress();
        }
        if (pulseSecondsLeft > 0)
        {
            AnimatePulse();
        }
    }

    protected override void BuildCard(Transform root)
    {
        header = new SongHeader(root, sprites.Load(services.Folders.DefaultCover));
        choicePart = Widgets.AddPart(root, "Choice");
        BuildChoice(choicePart.transform);
        progressPart = Widgets.AddPart(root, "Progress");
        BuildProgress(progressPart.transform);
    }

    private void BuildChoice(Transform root)
    {
        statusText = Widgets.AddText(root, CardLayout.StatusFontSize, CardLayout.Status, Palette.Muted);
        difficulty = new DifficultyChoice(root, services.Description, importer, ForgetStart);
        playButton = Widgets.AddMainButton(root, "Play", CardLayout.LowAction, Play);
        generateButton = Widgets.AddMainButton(root, "Generate", CardLayout.LowAction, Generate);
    }

    private void BuildProgress(Transform root)
    {
        clockText = Widgets.AddText(root, ClockFontSize, ClockBox, Palette.Active);
        stepText = Widgets.AddText(root, StepFontSize, StepBox, Palette.Muted);
        progressBar = new ProgressBar(root, ProgressBox);
        Widgets.AddSmallButton(root, "Cancel", CardLayout.Cancel, importer.SkipCurrent);
    }

    // Of the difficulty chosen before.
    private void ForgetStart()
    {
        starter.Forget();
        ForgetNotice();
    }

    private void Update()
    {
        ListSongs();
        Notify();
    }

    private void ListSongs()
    {
        listed = importer.Songs.Where(IsListed).ToList();
        if (importer.Find(selectedSong) == null && listed.Count > 0)
        {
            Select(listed[0].Path);
        }
    }

    private bool IsListed(SongEntry song)
    {
        if (!SongTexts.Matches(song.Artist + " " + song.Title, searchText))
        {
            return false;
        }
        return Filter switch
        {
            SongFilter.Playable => song.State == SongState.Ready,
            SongFilter.NotPlayed => song.State == SongState.Ready && !WasPlayed(song),
            _ => true,
        };
    }

    private bool WasPlayed(SongEntry song)
    {
        return starter.WasPlayed(song.LevelFolder, importer.Settings.Difficulty);
    }

    private Sprite CoverOf(SongEntry song)
    {
        return sprites.Load(services.Covers.CoverOf(song.Path));
    }

    private void ShowEmptyCard()
    {
        watchedSong = "";
        string title = "No songs yet";
        if (importer.IsSearching)
        {
            title = "Looking for songs";
        }
        header.Show(title, "Choose your music folder on the right", sprites.Load(services.Folders.DefaultCover));
        progressPart.SetActive(false);
        choicePart.SetActive(true);
        playButton.gameObject.SetActive(false);
        generateButton.gameObject.SetActive(false);
        ShowStatusText("", CardLayout.StatusFontSize, Palette.Muted);
    }

    private void ShowSong(SongEntry song)
    {
        header.Show(song.Title, song.Artist, CoverOf(song));
        difficulty.Show();
        bool isGenerating = importer.IsGenerating(song.Path);
        WatchProgress(song, isGenerating);
        progressPart.SetActive(isGenerating);
        choicePart.SetActive(!isGenerating);
        // The game may still be loading the level of a watched song.
        if (isGenerating)
        {
            return;
        }
        bool isReady = song.State == SongState.Ready;
        playButton.gameObject.SetActive(isReady);
        generateButton.gameObject.SetActive(!isReady);
        Widgets.LabelOf(generateButton).text = SongTexts.GenerateAction(song.State);
        ShowStatus(song);
    }

    // Starts from an empty bar for another song, and celebrates when the watched one is ready.
    private void WatchProgress(SongEntry song, bool isGenerating)
    {
        if (isGenerating && watchedSong != song.Path)
        {
            watchedSong = song.Path;
            shownProgress = 0;
            progressBar.Show(0);
        }
        if (isGenerating)
        {
            return;
        }
        if (watchedSong == song.Path && song.State == SongState.Ready)
        {
            pulseSecondsLeft = PulseSeconds;
        }
        watchedSong = "";
    }

    // A notice comes first, then how long a new level took, until it is played.
    private void ShowStatus(SongEntry song)
    {
        if (notice.Length > 0)
        {
            ShowStatusText(notice, CardLayout.StatusFontSize, Palette.Muted);
            return;
        }
        if (song.State != SongState.Ready)
        {
            ShowStatusText(SongTexts.State(song, importer.Obstacle), CardLayout.StatusFontSize, Palette.Muted);
            return;
        }
        GenerationSummary? summary = importer.SummaryOf(song);
        if (summary != null && !WasPlayed(song))
        {
            ShowStatusText(SongTexts.Ready(summary), ReadyFontSize, Palette.Cyan);
            return;
        }
        string score = starter.ScoreText(song.LevelFolder, importer.Settings.Difficulty);
        ShowStatusText(score, CardLayout.StatusFontSize, Palette.Muted);
    }

    private void ShowStatusText(string text, float fontSize, Color color)
    {
        statusText.text = text;
        statusText.fontSize = fontSize;
        statusText.color = color;
    }

    private void AnimateProgress()
    {
        string step = "Getting ready";
        float target = 0;
        JobProgress? progress = importer.ProgressOf(watchedSong);
        if (progress != null && progress.Value.State == JobState.Running)
        {
            step = progress.Value.Step;
            target = (float)progress.Value.Fraction;
        }
        if (importer.Find(watchedSong)?.State == SongState.Ready)
        {
            step = "Loading the level";
            target = 1;
        }
        shownProgress += (target - shownProgress) * Mathf.Min(1, ProgressSpeed * Time.deltaTime);
        progressBar.Show(shownProgress);
        stepText.text = step;
        clockText.text = SongTexts.Seconds(importer.GeneratingSeconds(watchedSong));
    }

    // The cover swells and settles once.
    private void AnimatePulse()
    {
        pulseSecondsLeft = Mathf.Max(0, pulseSecondsLeft - Time.deltaTime);
        header.ShowSize(1 + (PulseSize * Mathf.Sin(Mathf.PI * pulseSecondsLeft / PulseSeconds)));
    }

    private void Play()
    {
        SongEntry? song = importer.Find(selectedSong);
        if (song != null)
        {
            starter.Play(song.LevelFolder, importer.Settings.Difficulty, ShowNotice);
        }
    }

    private void Generate()
    {
        notice = "";
        importer.ImportNow(selectedSong);
    }

    private void ShowNotice(string text)
    {
        notice = text;
        Notify();
    }
}
