using System.Linq;
using AutoChart.Game;
using AutoChart.Logic;
using BeatSaberMarkupLanguage.Components;
using HMUI;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace AutoChart.Menu;

// The levels that others published on the site, with the weekly challenge and the player's playlists.
internal sealed class CommunityPage : MenuPage
{
    private const float VoteFontSize = 5;

    private static readonly Box MapperBox = new(37, -7.5f, 62, 7.5f);
    private static readonly Box LicenceBox = new(37, -11.5f, 62, 7.5f);
    private static readonly Box DifficultyBox = new(37, -17, 62, 6.5f);
    private static readonly Box StatusBox = new(37, -34, 62, 8);
    private static readonly Box StepBox = new(37, -19, 62, 8);
    private static readonly Box ProgressBox = new(37, -24, 56, 1.8f);
    private static readonly Box MarkBox = new(60, 11.5f, 19, 6);
    // The two buttons of a challenge's entry, in place of the single one.
    private static readonly Box EntryActionBox = new(21.5f, -25.5f, 30, 10);
    private static readonly Box VoteBox = new(53, -25.5f, 29, 9);

    private readonly ModServices services;
    private readonly LevelStarter starter;
    private readonly RacedStart racedStart;
    private readonly PreviewPlayer preview;
    private readonly SpriteCache sprites;
    private readonly CommunityLibrary library;
    private readonly CommunityList list;
    private readonly BoardPart board;

    // The level that the difficulties, the notice and the view belong to.
    private CommunityLevel? level;
    // Among the level's own.
    private int chosenDifficulty;
    private string notice = "";
    private CardView view = CardView.Level;

    private SongHeader header = null!;
    private ChallengeCard challengeCard = null!;
    private PlaylistCard playlistCard = null!;
    private RacePart racePart = null!;
    private GameObject levelPart = null!;
    private GameObject choicePart = null!;
    private GameObject downloadPart = null!;
    private GameObject cornerPart = null!;
    private GameObject backPart = null!;
    private TextMeshProUGUI opponentText = null!;
    private TextMeshProUGUI mapperText = null!;
    private TextMeshProUGUI licenceText = null!;
    private TextMeshProUGUI markText = null!;
    private TextMeshProUGUI statusText = null!;
    private TextMeshProUGUI stepText = null!;
    private TextSegmentedControl difficulties = null!;
    private Button playButton = null!;
    private Button downloadButton = null!;
    private Button voteButton = null!;
    private ProgressBar progressBar = null!;

    public CommunityPage(ModServices services, LevelStarter starter, RacedStart racedStart, PreviewPlayer preview, SpriteCache sprites)
    {
        this.services = services;
        this.starter = starter;
        this.racedStart = racedStart;
        this.preview = preview;
        this.sprites = sprites;
        library = services.Community;
        list = new CommunityList(library, services.Playlists, services.Challenge);
        board = new BoardPart(services);
        library.Changed += Update;
        services.Playlists.Changed += Update;
        services.Challenge.Changed += Update;
        services.Account.Changed += RefreshChallenge;
        services.Race.Changed += ShowRaceChange;
        services.Accessible.Changed += NotifyIfOpen;
        services.Boards.Changed += NotifyIfOpen;
    }

    // What takes the level's place on the card.
    private enum CardView
    {
        Level,
        Board,
        Race,
    }

    public override int RowCount => list.Rows.Count;

    public override int SelectedRow => list.SelectedRow;

    public void Detach()
    {
        library.Changed -= Update;
        services.Playlists.Changed -= Update;
        services.Challenge.Changed -= Update;
        services.Account.Changed -= RefreshChallenge;
        services.Race.Changed -= ShowRaceChange;
        services.Accessible.Changed -= NotifyIfOpen;
        services.Boards.Changed -= NotifyIfOpen;
        if (Card != null)
        {
            racePart.Detach();
        }
    }

    public void ForgetNotice()
    {
        notice = "";
    }

    public override void Open()
    {
        base.Open();
        services.Challenge.Refresh();
        UpdateList();
    }

    public override CustomListTableData.CustomCellInfo RowAt(int row)
    {
        CommunityRow listed = list.Rows[row];
        string cover = services.Folders.DefaultCover;
        if (listed.Level != null)
        {
            cover = library.CoverOf(listed.Level);
        }
        return new CustomListTableData.CustomCellInfo(listed.Title, listed.Detail, sprites.Load(cover));
    }

    public override void Search(string text)
    {
        library.Levels.Search(text);
        UpdateList();
    }

    public override void SelectRow(int row)
    {
        CommunityRowKind kind = list.Rows[row].Kind;
        list.Select(row);
        if (kind == CommunityRowKind.Search)
        {
            return;
        }
        ShowLevelAnew();
        if (kind == CommunityRowKind.Level)
        {
            PlayPreview();
            return;
        }
        preview.Stop();
    }

    // Selects the level of a dare, downloads it and chooses the ghost to race.
    public void OpenDare(SentDare sent)
    {
        list.OpenLevel(sent.Level);
        ShowLevelAnew();
        chosenDifficulty = sent.Level.ClosestDifficulty(sent.Difficulty, services.Description.Difficulties);
        ShowDifficulties();
        notice = sent.Notice;
        library.Download(sent.Level);
        services.Race.Choose(sent.Level, sent.Difficulty, sent.Opponent);
    }

    public override void ShowCard()
    {
        Playlist? playlist = list.ShownPlaylist;
        Challenge? challenge = list.ShownChallenge;
        bool isLevelShown = playlist == null && challenge == null;
        bool hasOtherView = isLevelShown && level != null && view != CardView.Level;
        playlistCard.Show(playlist);
        challengeCard.Show(challenge);
        levelPart.SetActive(isLevelShown && !hasOtherView);
        board.SetActive(hasOtherView && view == CardView.Board);
        racePart.SetShown(hasOtherView && view == CardView.Race);
        if (hasOtherView)
        {
            ShowOtherView();
        }
        else if (isLevelShown)
        {
            ShowLevelCard();
        }
    }

    public override void Animate()
    {
        playlistCard.Animate();
        if (level == null || !library.IsDownloading(level))
        {
            return;
        }
        float fraction = (float)library.DownloadFraction(level);
        progressBar.Show(fraction);
        stepText.text = $"Downloading, {Mathf.RoundToInt(fraction * 100)}%";
    }

    protected override void BuildCard(Transform root)
    {
        levelPart = Widgets.AddPart(root, "Level");
        BuildLevel(levelPart.transform);
        challengeCard = new ChallengeCard(root, services, sprites, OpenHeldLevel);
        playlistCard = new PlaylistCard(root, services, sprites, OpenHeldLevel);
        board.Build(root, LoadBoard, CloseView);
        racePart = new RacePart(root, services, CloseView);
        ShowDifficulties();
    }

    private void BuildLevel(Transform root)
    {
        header = new SongHeader(root, sprites.Load(services.Folders.DefaultCover));
        mapperText = Widgets.AddText(root, LevelCardLayout.SmallFontSize, MapperBox, Palette.Muted);
        licenceText = Widgets.AddText(root, LevelCardLayout.SmallFontSize, LicenceBox, Palette.Muted);
        markText = Widgets.AddText(root, LevelCardLayout.SmallFontSize, MarkBox, Palette.Cyan, SiteTexts.AiGenerated);
        cornerPart = Widgets.AddPart(root, "Corners");
        Widgets.AddSmallButton(cornerPart.transform, "Race", LevelCardLayout.Race, OpenRace);
        opponentText = Widgets.AddText(cornerPart.transform, LevelCardLayout.SmallFontSize, LevelCardLayout.Opponent, Palette.Muted);
        Widgets.AddSmallButton(cornerPart.transform, "Scores", LevelCardLayout.Corner, OpenBoard);
        backPart = Widgets.AddPart(root, "Back");
        Widgets.AddSmallButton(backPart.transform, "Back", LevelCardLayout.BelowCorner, GoBack);
        choicePart = Widgets.AddPart(root, "Choice");
        BuildChoice(choicePart.transform);
        downloadPart = Widgets.AddPart(root, "Download");
        BuildDownload(downloadPart.transform);
    }

    private void BuildChoice(Transform root)
    {
        difficulties = Widgets.AddSegments(root, new[] { "Easy" }, 0, DifficultyBox, ChooseDifficulty);
        playButton = Widgets.AddMainButton(root, "Play", CardLayout.Action, Play);
        downloadButton = Widgets.AddMainButton(root, "Download", CardLayout.Action, Download);
        voteButton = Widgets.AddSmallButton(root, "Vote", VoteBox, Vote);
        Widgets.LabelOf(voteButton).fontSize = VoteFontSize;
        statusText = Widgets.AddText(root, CardLayout.StatusFontSize, StatusBox, Palette.Muted);
    }

    private void BuildDownload(Transform root)
    {
        stepText = Widgets.AddText(root, CardLayout.ArtistFontSize, StepBox, Palette.Active);
        progressBar = new ProgressBar(root, ProgressBox);
        Widgets.AddSmallButton(root, "Cancel", CardLayout.Cancel, () => library.CancelDownload(level!));
    }

    private void Update()
    {
        if (IsOpen)
        {
            UpdateList();
            Notify();
        }
    }

    private void UpdateList()
    {
        list.Update();
        if (list.Level?.Key != level?.Key)
        {
            ShowLevelAnew();
        }
    }

    // Another account may vote, or not.
    private void RefreshChallenge()
    {
        if (IsOpen)
        {
            services.Challenge.Refresh();
            Notify();
        }
    }

    private void ShowRaceChange()
    {
        if (!IsOpen)
        {
            return;
        }
        if (view != CardView.Race && services.Race.Failure.Length > 0)
        {
            notice = services.Race.Failure;
        }
        Notify();
    }

    private void ShowLevelAnew()
    {
        level = list.Level;
        notice = "";
        view = CardView.Level;
        if (level != null)
        {
            chosenDifficulty = level.ClosestDifficulty(services.Importer.Settings.Difficulty, services.Description.Difficulties);
        }
        ShowDifficulties();
    }

    private void ShowDifficulties()
    {
        if (level == null || difficulties == null)
        {
            return;
        }
        difficulties.SetTexts(level.Difficulties.Select(entry => SongTexts.DifficultyLabel(entry.Name)).ToList());
        difficulties.SelectCellWithNumber(chosenDifficulty);
    }

    private CommunityDifficulty ChosenDifficulty()
    {
        return level!.Difficulties[chosenDifficulty];
    }

    private void ChooseDifficulty(int index)
    {
        if (level == null || index >= level.Difficulties.Count)
        {
            return;
        }
        list.Keep();
        racedStart.GiveUp();
        chosenDifficulty = index;
        notice = "";
        Notify();
    }

    private void OpenHeldLevel(int number)
    {
        list.SelectHeld(number);
        ShowLevelAnew();
        PlayPreview();
        ShowCard();
    }

    private void GoBack()
    {
        racedStart.GiveUp();
        preview.Stop();
        list.GoBack();
        ShowCard();
    }

    // The song comes with the level.
    private void PlayPreview()
    {
        string song = library.SongOf(level!);
        if (song.Length == 0)
        {
            preview.Stop();
            return;
        }
        preview.Play(song);
    }

    private void ShowOtherView()
    {
        if (view == CardView.Race)
        {
            racePart.Show();
            return;
        }
        board.Show(level!.Title, SongTexts.DifficultyLabel(ChosenDifficulty().Name));
    }

    private void ShowLevelCard()
    {
        cornerPart.SetActive(level != null);
        backPart.SetActive(level != null && list.IsLevelOfCollection);
        if (level == null)
        {
            ShowEmptyCard();
            return;
        }
        ShowLevel(level);
    }

    private void ShowEmptyCard()
    {
        header.Show("Community levels", "Made and shared by other players", sprites.Load(services.Folders.DefaultCover));
        mapperText.text = "";
        licenceText.text = "";
        markText.gameObject.SetActive(false);
        choicePart.SetActive(false);
        downloadPart.SetActive(false);
    }

    private void ShowLevel(CommunityLevel shown)
    {
        header.Show(shown.Title, shown.Artist, sprites.Load(library.CoverOf(shown)));
        mapperText.text = shown.MapperText;
        licenceText.text = shown.LicenceText;
        markText.gameObject.SetActive(shown.IsAiGenerated);
        opponentText.text = racedStart.OpponentText(shown, ChosenDifficulty().Name);
        bool isDownloading = library.IsDownloading(shown);
        bool isInstalled = library.IsInstalled(shown);
        downloadPart.SetActive(isDownloading);
        choicePart.SetActive(!isDownloading);
        playButton.gameObject.SetActive(isInstalled);
        downloadButton.gameObject.SetActive(!isInstalled);
        statusText.text = StatusOf(shown, isInstalled);
        ShowVote(shown);
    }

    private void ShowVote(CommunityLevel shown)
    {
        bool canVote = list.IsLevelOfChallenge && services.Challenge.CanVoteFor(shown);
        Box actionBox = CardLayout.Action;
        if (canVote)
        {
            actionBox = EntryActionBox;
        }
        Widgets.Place(playButton, actionBox);
        Widgets.Place(downloadButton, actionBox);
        voteButton.gameObject.SetActive(canVote);
        string label = "Vote";
        if (services.Challenge.IsVotedFor(shown))
        {
            label = "Voted";
        }
        Widgets.LabelOf(voteButton).text = label;
    }

    private string StatusOf(CommunityLevel shown, bool isInstalled)
    {
        if (notice.Length > 0)
        {
            return notice;
        }
        string failure = library.DownloadFailure(shown);
        if (failure.Length > 0)
        {
            return failure;
        }
        if (isInstalled)
        {
            return starter.ScoreText(library.FolderOf(shown), ChosenDifficulty().Name);
        }
        return ChosenDifficulty().Notes;
    }

    private void Play()
    {
        list.Keep();
        notice = "";
        racedStart.Play(level!, ChosenDifficulty().Name, ShowNotice);
    }

    private void Download()
    {
        list.Keep();
        library.Download(level!);
    }

    // The refusal belongs to the level that was voted for.
    private void Vote()
    {
        notice = "";
        CommunityLevel voted = level!;
        services.Challenge.Vote(voted, refusal =>
        {
            if (level?.Id == voted.Id)
            {
                ShowNotice(refusal);
            }
        });
    }

    private void ShowNotice(string text)
    {
        notice = text;
        NotifyIfOpen();
    }

    private void OpenBoard()
    {
        list.Keep();
        racedStart.GiveUp();
        view = CardView.Board;
        LoadBoard();
    }

    private void LoadBoard()
    {
        services.Boards.Load(level!, ChosenDifficulty().Name, board.IsAmongFriends);
        ShowCard();
    }

    private void OpenRace()
    {
        list.Keep();
        racedStart.GiveUp();
        notice = "";
        view = CardView.Race;
        racePart.Open(level!, ChosenDifficulty().Name);
        ShowCard();
    }

    private void CloseView()
    {
        view = CardView.Level;
        ShowCard();
    }
}
