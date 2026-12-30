using System;
using System.Collections.Generic;
using AutoChart.Game;
using AutoChart.Logic;
using AutoChart.Sabers;
using BeatSaberMarkupLanguage.Components.Settings;
using HMUI;
using UnityEngine;
using Zenject;
using Logger = IPA.Logging.Logger;

namespace AutoChart.Menu;

// The list with its search and filters, and the card of what is selected.
internal sealed class MenuViewController : ViewController
{
    private const float ArrowSize = 8;

    private static readonly Box SearchBox = new(-47, 28, 46, 8);
    private static readonly Box WorkoutBox = new(-14, 28, 20, 8);
    private static readonly Box FilterBox = new(-37, 19.5f, 66, 7);
    private static readonly Box ListBox = new(-37, -12, 66, 56);

    private readonly List<Tab> tabs = new();

    private ModServices services = null!;
    private PreviewPlayer preview = null!;
    private LevelStarter starter = null!;
    private RacedStart racedStart = null!;
    private SongPage songPage = null!;
    private GameSongPage gameSongPage = null!;
    private CommunityPage communityPage = null!;
    private FriendsPage friendsPage = null!;
    private SaberPage saberPage = null!;
    private FolderPage folderPage = null!;
    private WorkoutPage workoutPage = null!;
    private MenuPage openPage = null!;
    // What finds something to play; hidden during a run.
    private GameObject browsingPart = null!;
    private DropDownListSetting filter = null!;
    private int openTab;
    private int communityTab;
    private string searchText = "";
    private PagedList list = null!;

    [Inject]
    public void Construct(ModServices services, LevelStarter starter, PreviewPlayer preview, SpriteCache sprites,
        PlayerPictures playerPictures, SaberPictures saberPictures, Logger logger)
    {
        this.services = services;
        this.starter = starter;
        this.preview = preview;
        racedStart = new RacedStart(services, starter);
        songPage = new SongPage(services, starter, preview, sprites);
        gameSongPage = new GameSongPage(services, sprites, logger);
        communityPage = new CommunityPage(services, starter, racedStart, preview, sprites);
        friendsPage = new FriendsPage(services, starter, racedStart, preview, sprites, playerPictures);
        saberPage = new SaberPage(services, sprites, saberPictures, logger);
        folderPage = new FolderPage(services, sprites);
        workoutPage = new WorkoutPage(services, sprites);
        openPage = songPage;
        tabs.Add(new Tab("All songs", () => ShowSongs(SongFilter.All)));
        tabs.Add(new Tab("Playable", () => ShowSongs(SongFilter.Playable)));
        tabs.Add(new Tab("Not played", () => ShowSongs(SongFilter.NotPlayed)));
        communityTab = tabs.Count;
        tabs.Add(new Tab("Community", () => ShowPage(communityPage)));
        tabs.Add(new Tab("Friends", () => ShowPage(friendsPage)));
        tabs.Add(new Tab("Sabers", () => ShowPage(saberPage)));
        tabs.Add(new Tab("Installed levels", () => ShowPage(gameSongPage)));
        services.Songs.Requested += ShowTakenSong;
        services.Queue.Changed += ShowRunChange;
        folderPage.Closed += ShowWantedPage;
        workoutPage.Closed += CloseWorkout;
    }

    public void ChooseFolder()
    {
        if (services.Queue.IsActive)
        {
            return;
        }
        GiveUpStart();
        workoutPage.CloseSetup();
        preview.Stop();
        ShowPage(folderPage);
    }

    public void ForgetNotice()
    {
        songPage.ForgetNotice();
        communityPage.ForgetNotice();
        friendsPage.ForgetNotice();
    }

    protected override void DidActivate(bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling)
    {
        if (firstActivation)
        {
            Build();
        }
        // After a level the panel comes back without being added again, and the notice holds the result.
        if (addedToHierarchy)
        {
            ForgetNotice();
        }
        services.Importer.Rescan();
        ShowWantedPage();
    }

    protected override void DidDeactivate(bool removedFromHierarchy, bool screenSystemDisabling)
    {
        GiveUpStart();
        preview.Stop();
    }

    protected override void OnDestroy()
    {
        songPage.Detach();
        gameSongPage.Detach();
        communityPage.Detach();
        friendsPage.Detach();
        saberPage.Detach();
        workoutPage.Detach();
        services.Songs.Requested -= ShowTakenSong;
        services.Queue.Changed -= ShowRunChange;
        base.OnDestroy();
    }

    private void Update()
    {
        services.Queue.Tick(Time.deltaTime, starter);
        if (services.Dares.Waiting != null && !services.Queue.IsActive)
        {
            ShowSentDare();
        }
        openPage.Animate();
    }

    private void Build()
    {
        browsingPart = Widgets.AddPart(transform, "Browsing");
        Widgets.AddTextField(browsingPart.transform, "Search", SearchBox, Search);
        Widgets.AddSmallButton(browsingPart.transform, "Workout", WorkoutBox, ToggleWorkout);
        filter = Widgets.AddSelect(browsingPart.transform, "Show", tabs.ConvertAll(tab => tab.Name), openTab, FilterBox, OpenTab);
        list = new PagedList(transform, ListBox, ArrowSize, SelectRow);
        Widgets.AddBackground(transform, CardLayout.Card);
        MenuPage[] pages = [songPage, gameSongPage, communityPage, friendsPage, saberPage, folderPage, workoutPage];
        foreach (MenuPage page in pages)
        {
            page.Build(transform);
            page.Changed += () => RefreshIfOpen(page);
        }
    }

    private void SelectRow(int row)
    {
        if (openPage != workoutPage)
        {
            GiveUpStart();
        }
        openPage.SelectRow(row);
        ShowSelection();
    }

    // The player went on to something else, so nothing may start by itself any more.
    private void GiveUpStart()
    {
        friendsPage.GiveUpStart();
        racedStart.GiveUp();
    }

    private void OpenTab(int index)
    {
        GiveUpStart();
        workoutPage.CloseSetup();
        openTab = index;
        tabs[index].Open();
    }

    private void ShowTab(int index)
    {
        filter.Value = tabs[index].Name;
        OpenTab(index);
    }

    private void ShowSongs(SongFilter songFilter)
    {
        songPage.Filter = songFilter;
        ShowPage(songPage);
    }

    private void ShowPage(MenuPage page)
    {
        openPage.Close();
        openPage = page;
        // A search can already tell of a change.
        list.SetRows(new LazyRows(() => page.RowCount, page.RowAt));
        page.Search(searchText);
        page.Open();
        list.Table.ReloadData();
        ShowSelection();
    }

    // The workout or run while there is one, else the tab.
    private void ShowWantedPage()
    {
        browsingPart.SetActive(!services.Queue.IsActive);
        if (workoutPage.IsWanted)
        {
            ShowPage(workoutPage);
            return;
        }
        tabs[openTab].Open();
    }

    private void ToggleWorkout()
    {
        GiveUpStart();
        preview.Stop();
        if (workoutPage.IsWanted)
        {
            CloseWorkout();
            return;
        }
        workoutPage.OpenSetup();
        ShowWantedPage();
    }

    private void CloseWorkout()
    {
        workoutPage.CloseSetup();
        ShowWantedPage();
    }

    private void ShowRunChange()
    {
        if (!isActiveAndEnabled)
        {
            return;
        }
        if (services.Queue.IsActive)
        {
            preview.Stop();
        }
        bool isShown = openPage == workoutPage && workoutPage.IsWanted;
        if (!isShown || services.Queue.Position == 0)
        {
            ShowWantedPage();
            return;
        }
        RefreshIfOpen(workoutPage);
    }

    private void ShowSentDare()
    {
        SentDare sent = services.Dares.TakeSent()!;
        preview.Stop();
        ShowTab(communityTab);
        communityPage.OpenDare(sent);
        RefreshIfOpen(communityPage);
    }

    private void Search(string text)
    {
        GiveUpStart();
        workoutPage.CloseSetup();
        searchText = text;
        if (openPage == workoutPage)
        {
            ShowWantedPage();
            return;
        }
        ShowPage(openPage);
    }

    private void RefreshIfOpen(MenuPage page)
    {
        if (page != openPage || !isActiveAndEnabled)
        {
            return;
        }
        list.Table.ReloadDataKeepingPosition();
        ShowSelection();
    }

    private void ShowSelection()
    {
        int row = openPage.SelectedRow;
        if (row < 0)
        {
            list.Table.ClearSelection();
        }
        else
        {
            list.Table.SelectCellWithIdx(row, false);
        }
        openPage.ShowCard();
    }

    private void ShowTakenSong(string song)
    {
        songPage.Select(song);
        if (isActiveAndEnabled && openPage == gameSongPage)
        {
            ShowTab(0);
        }
    }

    private sealed class Tab
    {
        public Tab(string name, Action open)
        {
            Name = name;
            Open = open;
        }

        public string Name { get; }

        public Action Open { get; }
    }
}
