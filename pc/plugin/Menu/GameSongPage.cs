using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using AutoChart.Game;
using AutoChart.Logic;
using BeatSaberMarkupLanguage.Components;
using TMPro;
using UnityEngine;
using UnityEngine.UI;
using Logger = IPA.Logging.Logger;

namespace AutoChart.Menu;

// The songs of the custom levels that the player already has.
internal sealed class GameSongPage : MenuPage
{
    private readonly ModServices services;
    private readonly SpriteCache sprites;
    private readonly Logger logger;
    // The game's own covers; null while one loads.
    private readonly Dictionary<string, Sprite?> covers = new();

    private List<GameSong> listed = new();
    private string searchText = "";
    private string selectedFolder = "";
    private string notice = "";

    private SongHeader header = null!;
    private DifficultyChoice difficulty = null!;
    private TextMeshProUGUI statusText = null!;
    private Button generateButton = null!;

    public GameSongPage(ModServices services, SpriteCache sprites, Logger logger)
    {
        this.services = services;
        this.sprites = sprites;
        this.logger = logger;
        services.Songs.Failed += ShowNotice;
    }

    public override int RowCount => listed.Count;

    public override int SelectedRow => listed.FindIndex(song => song.Folder == selectedFolder);

    public void Detach()
    {
        services.Songs.Failed -= ShowNotice;
    }

    public override CustomListTableData.CustomCellInfo RowAt(int row)
    {
        GameSong song = listed[row];
        return new CustomListTableData.CustomCellInfo(song.Level.songName, song.Level.songAuthorName, CoverOf(song));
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
        selectedFolder = listed[row].Folder;
        notice = "";
    }

    public override void ShowCard()
    {
        GameSong? song = listed.Find(candidate => candidate.Folder == selectedFolder);
        difficulty.Show();
        statusText.text = StatusOf(song);
        if (song == null)
        {
            header.Show("No levels here", "", sprites.Load(services.Folders.DefaultCover));
            generateButton.gameObject.SetActive(false);
            return;
        }
        header.Show(song.Level.songName, song.Level.songAuthorName, CoverOf(song));
        generateButton.gameObject.SetActive(true);
        generateButton.interactable = !services.Songs.IsTaking;
    }

    protected override void BuildCard(Transform root)
    {
        header = new SongHeader(root, sprites.Load(services.Folders.DefaultCover));
        statusText = Widgets.AddText(root, CardLayout.StatusFontSize, CardLayout.Status, Palette.Muted);
        difficulty = new DifficultyChoice(root, services.Description, services.Importer, () => notice = "");
        generateButton = Widgets.AddMainButton(root, "Generate", CardLayout.LowAction, Generate);
    }

    // The same song may be there with several levels.
    private void ListSongs()
    {
        listed = services.Levels.FromOthers()
            .Where(entry => SongTexts.Matches(entry.Value.songAuthorName + " " + entry.Value.songName, searchText))
            .Select(entry => new GameSong(entry.Key, entry.Value))
            .OrderBy(song => song.Level.songName, StringComparer.CurrentCultureIgnoreCase)
            .ToList();
        if (SelectedRow < 0)
        {
            selectedFolder = listed.Select(song => song.Folder).DefaultIfEmpty("").First();
        }
    }

    private string StatusOf(GameSong? song)
    {
        if (song == null || notice.Length > 0)
        {
            return notice;
        }
        IEnumerable<BeatmapDifficulty> difficulties =
            song.Level.GetDifficulties(GameplayType.BeatSaber, BeatmapCharacteristic.Standard);
        return SongTexts.ExistingDifficulties(difficulties.OrderBy(entry => entry).Select(entry => entry.ToString()));
    }

    private void Generate()
    {
        services.Songs.Take(selectedFolder);
        ShowNotice("Getting ready");
    }

    private void ShowNotice(string text)
    {
        notice = text;
        Notify();
    }

    private Sprite CoverOf(GameSong song)
    {
        if (!covers.TryGetValue(song.Folder, out Sprite? cover))
        {
            covers[song.Folder] = null;
            _ = LoadCover(song);
        }
        if (cover == null)
        {
            return sprites.Load(services.Folders.DefaultCover);
        }
        return cover;
    }

    private async Task LoadCover(GameSong song)
    {
        try
        {
            covers[song.Folder] = await song.Level.previewMediaData.GetCoverSpriteAsync();
            Notify();
        }
        catch (Exception failure)
        {
            logger.Debug($"No cover for {song.Folder}: {failure.Message}");
        }
    }

    private sealed class GameSong
    {
        public GameSong(string folder, BeatmapLevel level)
        {
            Folder = folder;
            Level = level;
        }

        public string Folder { get; }

        public BeatmapLevel Level { get; }
    }
}
