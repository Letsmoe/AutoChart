using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Game;
using AutoChart.Logic;
using BeatSaberMarkupLanguage.Components;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace AutoChart.Menu;

// The player's friends, their scores, and players to become friends with.
internal sealed class FriendsPage : MenuPage
{
    private static readonly Box DetailBox = new(37, -8, 62, 7.5f);
    private static readonly Box MapperBox = new(37, -12.5f, 62, 7.5f);
    private static readonly Box LicenceBox = new(37, -16.5f, 62, 7.5f);
    private static readonly Box StatusBox = new(37, -19.5f, 62, 7.5f);
    private static readonly Box SecondButtonBox = new(37, -35, 30, 6.5f);
    private static readonly Box RemoveBox = new(37, -35.8f, 30, 6.5f);
    private static readonly Box StepBox = new(37, -19.5f, 62, 8);
    private static readonly Box ProgressBox = new(37, -24, 56, 1.8f);

    private readonly ModServices services;
    private readonly FriendLibrary friends;
    private readonly CommunityLibrary library;
    private readonly LevelStarter starter;
    private readonly RacedStart racedStart;
    private readonly PreviewPlayer preview;
    private readonly SpriteCache sprites;
    private readonly PlayerPictures pictures;
    private readonly FriendList list;

    // Whether the player chooses whom to race on the open level.
    private bool isRaceOpen;
    // Removing a friend takes a second press.
    private bool isRemovalAsked;
    // The level starts once it is downloaded.
    private string awaitedKey = "";
    private string notice = "";
    // What the two buttons do now.
    private Action mainAction = () => { };
    private Action secondAction = () => { };

    private GameObject friendPart = null!;
    private CardHeader friendHeader = null!;
    private CardList playList = null!;
    private Button removeButton = null!;
    private GameObject plainPart = null!;
    private GameObject levelPart = null!;
    private GameObject downloadPart = null!;
    private RacePart racePart = null!;
    private SongHeader header = null!;
    private TextMeshProUGUI opponentText = null!;
    private TextMeshProUGUI detailText = null!;
    private TextMeshProUGUI mapperText = null!;
    private TextMeshProUGUI licenceText = null!;
    private TextMeshProUGUI statusText = null!;
    private TextMeshProUGUI stepText = null!;
    private Button mainButton = null!;
    private Button secondButton = null!;
    private ProgressBar progressBar = null!;

    public FriendsPage(ModServices services, LevelStarter starter, RacedStart racedStart, PreviewPlayer preview, SpriteCache sprites,
        PlayerPictures pictures)
    {
        this.services = services;
        this.starter = starter;
        this.racedStart = racedStart;
        this.preview = preview;
        this.sprites = sprites;
        this.pictures = pictures;
        friends = services.Friends;
        library = services.Community;
        list = new FriendList(friends, services.Account, library, services.Description.SiteName);
        friends.Changed += Update;
        library.Changed += Update;
        services.Account.Changed += FollowAccount;
        services.Race.Changed += ShowRaceChange;
        services.Accessible.Changed += NotifyIfOpen;
    }

    public override int RowCount => list.Rows.Count;

    public override int SelectedRow => list.SelectedRow;

    public void Detach()
    {
        friends.Changed -= Update;
        library.Changed -= Update;
        services.Account.Changed -= FollowAccount;
        services.Race.Changed -= ShowRaceChange;
        services.Accessible.Changed -= NotifyIfOpen;
        if (Card != null)
        {
            racePart.Detach();
        }
    }

    public void ForgetNotice()
    {
        notice = "";
        isRemovalAsked = false;
    }

    // Nothing starts by itself any more.
    public void GiveUpStart()
    {
        awaitedKey = "";
        services.Race.StopChoosingFriend();
    }

    public override void Open()
    {
        base.Open();
        friends.Refresh();
        list.Update();
    }

    public override CustomListTableData.CustomCellInfo RowAt(int row)
    {
        FriendRow listed = list.Rows[row];
        return new CustomListTableData.CustomCellInfo(listed.Title, listed.Detail, PictureOf(listed.Person));
    }

    public override void Search(string text)
    {
        friends.Search(text);
        list.Update();
    }

    public override void SelectRow(int row)
    {
        if (!list.Select(row))
        {
            return;
        }
        ShowAnew();
        preview.Stop();
    }

    public override void ShowCard()
    {
        bool isRaceShown = isRaceOpen && list.OpenPlay != null;
        Person? friend = list.Friend;
        bool isFriendShown = !isRaceShown && friend != null && list.OpenPlay == null;
        racePart.SetShown(isRaceShown);
        friendPart.SetActive(isFriendShown);
        plainPart.SetActive(!isRaceShown && !isFriendShown);
        if (isRaceShown)
        {
            racePart.Show();
            return;
        }
        if (isFriendShown)
        {
            ShowFriend(friend!);
            return;
        }
        ClearPlainCard();
        ShowPlainCard();
    }

    public override void Animate()
    {
        CommunityLevel? level = list.OpenPlay?.Level;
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
        plainPart = Widgets.AddPart(root, "Plain");
        BuildPlain(plainPart.transform);
        friendPart = Widgets.AddPart(root, "Friend");
        friendHeader = new CardHeader(friendPart.transform, sprites.Load(services.Folders.DefaultCover));
        playList = new CardList(friendPart.transform, sprites, OpenPlay);
        removeButton = Widgets.AddSmallButton(friendPart.transform, "Remove friend", RemoveBox, AskOrRemove);
        racePart = new RacePart(root, services, CloseRace);
    }

    private static string RemovalText(bool isAsked)
    {
        if (isAsked)
        {
            return "Really remove?";
        }
        return "Remove friend";
    }

    private static void ShowButton(Button button, string text)
    {
        button.gameObject.SetActive(text.Length > 0);
        Widgets.LabelOf(button).text = text;
    }

    private void BuildPlain(Transform root)
    {
        header = new SongHeader(root, sprites.Load(services.Folders.DefaultCover));
        detailText = Widgets.AddText(root, CardLayout.StatusFontSize, DetailBox, Palette.Active);
        mapperText = Widgets.AddText(root, LevelCardLayout.SmallFontSize, MapperBox, Palette.Muted);
        licenceText = Widgets.AddText(root, LevelCardLayout.SmallFontSize, LicenceBox, Palette.Muted);
        statusText = Widgets.AddText(root, CardLayout.StatusFontSize, StatusBox, Palette.Muted);
        mainButton = Widgets.AddMainButton(root, "Play", CardLayout.Action, () => mainAction());
        secondButton = Widgets.AddSmallButton(root, "Decline", SecondButtonBox, () => secondAction());
        levelPart = Widgets.AddPart(root, "Level");
        Widgets.AddSmallButton(levelPart.transform, "Race", LevelCardLayout.Race, OpenRace);
        opponentText = Widgets.AddText(levelPart.transform, LevelCardLayout.SmallFontSize, LevelCardLayout.Opponent, Palette.Muted);
        Widgets.AddSmallButton(levelPart.transform, "Back", LevelCardLayout.Corner, ClosePlay);
        downloadPart = Widgets.AddPart(root, "Download");
        stepText = Widgets.AddText(downloadPart.transform, CardLayout.ArtistFontSize, StepBox, Palette.Active);
        progressBar = new ProgressBar(downloadPart.transform, ProgressBox);
        Widgets.AddSmallButton(downloadPart.transform, "Cancel", CardLayout.Cancel, CancelDownload);
    }

    private void Update()
    {
        if (!IsOpen)
        {
            return;
        }
        list.Update();
        StartAwaitedLevel();
        Notify();
    }

    // The player may have signed in just now. After a failure they ask again themselves.
    private void FollowAccount()
    {
        if (IsOpen && friends.ListFailure.Length == 0)
        {
            friends.Refresh();
        }
        Update();
    }

    private void ShowRaceChange()
    {
        if (!IsOpen)
        {
            return;
        }
        if (!isRaceOpen && services.Race.Failure.Length > 0)
        {
            notice = services.Race.Failure;
        }
        Notify();
    }

    private void ShowAnew()
    {
        isRaceOpen = false;
        awaitedKey = "";
        services.Race.StopChoosingFriend();
        ForgetNotice();
    }

    private Sprite PictureOf(Person? person)
    {
        if (person == null)
        {
            return sprites.Load(services.Folders.DefaultCover);
        }
        return pictures.Of(person);
    }

    private void ShowFriend(Person friend)
    {
        friendHeader.Show(PictureOf(friend), friend.Name, friend.Text, FriendState());
        List<CardRow> rows = list.Plays.Select(play => new CardRow(play.Level.Title, play.Text, library.CoverOf(play.Level))).ToList();
        if (friends.PlaysFailure.Length > 0)
        {
            rows.Add(new CardRow("Tap to try again", friends.PlaysFailure, services.Folders.DefaultCover));
        }
        playList.Show(friend.Id, rows);
        Widgets.LabelOf(removeButton).text = RemovalText(isRemovalAsked);
    }

    private string FriendState()
    {
        if (friends.IsActing)
        {
            return "One moment";
        }
        if (friends.IsLoadingPlays && friends.Plays == null)
        {
            return "Loading scores";
        }
        return friends.ActionFailure;
    }

    private void ClearPlainCard()
    {
        detailText.text = "";
        mapperText.text = "";
        licenceText.text = "";
        statusText.text = "";
        levelPart.SetActive(false);
        downloadPart.SetActive(false);
        ShowButton(mainButton, "");
        ShowButton(secondButton, "");
    }

    private void ShowPlainCard()
    {
        if (!services.Account.IsSignedIn)
        {
            ShowSignedOut();
            return;
        }
        if (list.OpenPlay != null)
        {
            ShowPlay(list.OpenPlay);
            return;
        }
        Person? person = list.Selected?.Person;
        if (person == null)
        {
            header.Show("Friends", "", sprites.Load(services.Folders.DefaultCover));
            return;
        }
        header.Show(person.Name, person.Text, PictureOf(person));
        ShowPersonButtons(person);
    }

    private void ShowSignedOut()
    {
        header.Show("Friends", "Link an account to see your friends", sprites.Load(services.Folders.DefaultCover));
        if (services.Account.IsSigningIn)
        {
            statusText.text = "Enter the code shown on the right";
            return;
        }
        ShowButton(mainButton, "Sign in");
        mainAction = services.Account.SignIn;
    }

    private void ShowPersonButtons(Person person)
    {
        if (friends.IsActing)
        {
            statusText.text = "One moment";
            return;
        }
        statusText.text = friends.ActionFailure;
        if (person.Relation == Relation.Received)
        {
            ShowButton(mainButton, "Accept");
            ShowButton(secondButton, "Decline");
            mainAction = () => friends.Act(person.Id, FriendAction.Accept);
            secondAction = () => friends.Act(person.Id, FriendAction.Decline);
        }
        if (person.Relation == Relation.None)
        {
            ShowButton(mainButton, "Add friend");
            mainAction = () => friends.Act(person.Id, FriendAction.Add);
        }
    }

    private void AskOrRemove()
    {
        if (!isRemovalAsked)
        {
            isRemovalAsked = true;
            ShowCard();
            return;
        }
        isRemovalAsked = false;
        friends.Act(list.Friend!.Id, FriendAction.Remove);
    }

    private void OpenPlay(int number)
    {
        ShowAnew();
        list.SelectPlay(number);
        if (list.OpenPlay != null)
        {
            services.Race.ChooseFriend(list.OpenPlay.Level, list.OpenPlay.Difficulty, list.Friend!.Name);
        }
        PlayPreview();
        ShowCard();
    }

    private void ClosePlay()
    {
        racedStart.GiveUp();
        ShowAnew();
        list.GoBack();
        preview.Stop();
        ShowCard();
    }

    // The song comes with the level.
    private void PlayPreview()
    {
        string song = "";
        if (list.OpenPlay != null)
        {
            song = library.SongOf(list.OpenPlay.Level);
        }
        if (song.Length == 0)
        {
            preview.Stop();
            return;
        }
        preview.Play(song);
    }

    private void ShowPlay(FriendPlay play)
    {
        CommunityLevel level = play.Level;
        header.Show(level.Title, level.Artist, sprites.Load(library.CoverOf(level)));
        levelPart.SetActive(true);
        opponentText.text = racedStart.OpponentText(level, play.Difficulty);
        detailText.text = play.Text;
        mapperText.text = level.MapperText;
        licenceText.text = level.LicenceText;
        if (library.IsDownloading(level))
        {
            downloadPart.SetActive(true);
            return;
        }
        statusText.text = StatusOf(play);
        mainAction = PlayOrDownload;
        string action = "Download and play";
        if (library.IsInstalled(level))
        {
            action = "Play";
        }
        ShowButton(mainButton, action);
    }

    private string StatusOf(FriendPlay play)
    {
        if (notice.Length > 0)
        {
            return notice;
        }
        string failure = library.DownloadFailure(play.Level);
        if (failure.Length > 0)
        {
            return failure;
        }
        if (library.IsInstalled(play.Level))
        {
            return starter.ScoreText(library.FolderOf(play.Level), play.Difficulty);
        }
        return "";
    }

    // One press downloads the level and starts it.
    private void PlayOrDownload()
    {
        FriendPlay? play = list.OpenPlay;
        if (play == null)
        {
            return;
        }
        notice = "";
        if (library.IsInstalled(play.Level))
        {
            Play(play);
            return;
        }
        awaitedKey = play.Level.Key;
        library.Download(play.Level);
    }

    private void Play(FriendPlay play)
    {
        awaitedKey = "";
        racedStart.Play(play.Level, play.Difficulty, ShowNotice);
    }

    private void StartAwaitedLevel()
    {
        FriendPlay? play = list.OpenPlay;
        if (play == null || awaitedKey != play.Level.Key)
        {
            return;
        }
        if (library.IsInstalled(play.Level) && !library.IsDownloading(play.Level))
        {
            Play(play);
        }
    }

    private void CancelDownload()
    {
        awaitedKey = "";
        library.CancelDownload(list.OpenPlay!.Level);
    }

    private void ShowNotice(string text)
    {
        notice = text;
        NotifyIfOpen();
    }

    private void OpenRace()
    {
        racedStart.GiveUp();
        awaitedKey = "";
        notice = "";
        isRaceOpen = true;
        racePart.Open(list.OpenPlay!.Level, list.OpenPlay.Difficulty);
        ShowCard();
    }

    private void CloseRace()
    {
        isRaceOpen = false;
        ShowCard();
    }
}
