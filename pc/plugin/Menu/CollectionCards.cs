using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Game;
using AutoChart.Logic;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace AutoChart.Menu;

// The weekly challenge with its entries.
internal sealed class ChallengeCard
{
    private static readonly Box HintBox = new(37, -33, 64, 5.5f);
    private static readonly Box CreditBox = new(37, -37, 64, 5.5f);

    private readonly CommunityLibrary library;
    private readonly SpriteCache sprites;
    private readonly string defaultCover;
    private readonly GameObject part;
    private readonly CardHeader header;
    private readonly CardList entries;
    private readonly TextMeshProUGUI hintText;
    private readonly TextMeshProUGUI creditText;

    public ChallengeCard(Transform root, ModServices services, SpriteCache sprites, Action<int> onLevelPressed)
    {
        library = services.Community;
        this.sprites = sprites;
        defaultCover = services.Folders.DefaultCover;
        part = Widgets.AddPart(root, "Challenge");
        header = new CardHeader(part.transform, sprites.Load(defaultCover));
        entries = new CardList(part.transform, sprites, onLevelPressed);
        hintText = Widgets.AddText(part.transform, LevelCardLayout.SmallFontSize, HintBox, Palette.Active);
        creditText = Widgets.AddText(part.transform, LevelCardLayout.SmallFontSize, CreditBox, Palette.Muted);
    }

    // Hidden without a challenge.
    public void Show(Challenge? challenge)
    {
        part.SetActive(challenge != null);
        if (challenge == null)
        {
            return;
        }
        header.Show(sprites.Load(defaultCover), challenge.Title, challenge.SongText, challenge.PhaseText);
        entries.Show(challenge.Title, challenge.Entries.Select(RowOf).ToList());
        hintText.text = challenge.Hint;
        creditText.text = CreditOf(challenge);
    }

    private static string CreditOf(Challenge challenge)
    {
        if (challenge.LicenceText.Length == 0)
        {
            return challenge.EntriesText;
        }
        return challenge.EntriesText + " - " + challenge.LicenceText;
    }

    private CardRow RowOf(ChallengeEntry entry)
    {
        string detail = SiteTexts.EntryDetail(entry, library.IsDownloading(entry.Level), library.IsInstalled(entry.Level));
        return new CardRow(entry.Level.Title, detail, library.CoverOf(entry.Level));
    }
}

// A playlist with its levels.
internal sealed class PlaylistCard
{
    private const float PlayAllFontSize = 4.5f;

    private static readonly Box ProgressBox = new(37, -30.9f, 56, 1.2f);
    private static readonly Box LeftButtonBox = new(21.5f, -35.8f, 30, 7);
    private static readonly Box RightButtonBox = new(52.5f, -35.8f, 30, 7);
    private static readonly Box OnlyButtonBox = new(37, -35.8f, 34, 7);

    private readonly ModServices services;
    private readonly PlaylistLibrary playlists;
    private readonly CommunityLibrary library;
    private readonly SpriteCache sprites;
    private readonly GameObject part;
    private readonly GameObject downloadPart;
    private readonly CardHeader header;
    private readonly CardList levels;
    private readonly Button downloadButton;
    private readonly Button playAllButton;
    private readonly ProgressBar progressBar;
    private Playlist? shown;
    private PlaylistStanding standing = new();

    public PlaylistCard(Transform root, ModServices services, SpriteCache sprites, Action<int> onLevelPressed)
    {
        this.services = services;
        this.sprites = sprites;
        playlists = services.Playlists;
        library = services.Community;
        part = Widgets.AddPart(root, "Playlist");
        header = new CardHeader(part.transform, sprites.Load(services.Folders.DefaultCover));
        levels = new CardList(part.transform, sprites, onLevelPressed);
        downloadButton = Widgets.AddSmallButton(part.transform, "Download", LeftButtonBox, () => playlists.Download(shown!));
        playAllButton = Widgets.AddMainButton(part.transform, "Play all", OnlyButtonBox, PlayAll);
        Widgets.LabelOf(playAllButton).fontSize = PlayAllFontSize;
        downloadPart = Widgets.AddPart(part.transform, "Download");
        progressBar = new ProgressBar(downloadPart.transform, ProgressBox);
        Widgets.AddSmallButton(downloadPart.transform, "Cancel", LeftButtonBox, () => playlists.CancelDownload(shown!));
    }

    // Hidden without a playlist.
    public void Show(Playlist? playlist)
    {
        shown = playlist;
        part.SetActive(playlist != null);
        if (playlist == null)
        {
            return;
        }
        standing = playlists.StandingOf(playlist);
        header.Show(sprites.Load(CoverOf(playlist)), playlist.Title, CreditOf(playlist), playlists.TextOf(standing));
        levels.Show(playlist.Id, playlist.Levels.Select(RowOf).ToList());
        ShowButtons();
        Animate();
    }

    public void Animate()
    {
        if (shown != null && standing.IsDownloading)
        {
            progressBar.Show((float)playlists.FractionOf(standing));
        }
    }

    private static string CreditOf(Playlist playlist)
    {
        if (playlist.Description.Length == 0)
        {
            return "by " + playlist.Owner;
        }
        return $"by {playlist.Owner} - {playlist.Description}";
    }

    private void ShowButtons()
    {
        bool canDownload = !standing.IsDownloading && standing.Downloaded < standing.Total;
        downloadPart.SetActive(standing.IsDownloading);
        downloadButton.gameObject.SetActive(canDownload);
        playAllButton.gameObject.SetActive(standing.Total > 0);
        if (canDownload || standing.IsDownloading)
        {
            Widgets.Place(playAllButton, RightButtonBox);
            return;
        }
        Widgets.Place(playAllButton, OnlyButtonBox);
    }

    private string CoverOf(Playlist playlist)
    {
        if (playlist.Levels.Count == 0)
        {
            return services.Folders.DefaultCover;
        }
        return library.CoverOf(playlist.Levels[0]);
    }

    private CardRow RowOf(CommunityLevel level, int index)
    {
        string detail = SiteTexts.LevelDetail(level, library.IsDownloading(level), library.IsInstalled(level));
        return new CardRow($"{index + 1}. {level.Title}", detail, library.CoverOf(level));
    }

    private void PlayAll()
    {
        services.Queue.Start(shown!.Title, shown.Levels.Select(EntryOf));
    }

    // At the difficulty chosen for generated levels, or the closest one.
    private RunEntry EntryOf(CommunityLevel level)
    {
        int difficulty = level.ClosestDifficulty(services.Importer.Settings.Difficulty, services.Description.Difficulties);
        return new RunEntry(level.Title, "", library.FolderOf(level), level.Difficulties[difficulty].Name, level);
    }
}
