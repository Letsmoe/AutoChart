using System;
using System.Diagnostics;
using System.IO;
using AutoChart.Logic;
using AutoChart.Native;
using IPA.Logging;
using IPA.Utilities;
using Newtonsoft.Json.Linq;

namespace AutoChart.Game;

internal sealed class Computer : IComputer
{
    private readonly Stopwatch stopwatch = Stopwatch.StartNew();

    public double Seconds => stopwatch.Elapsed.TotalSeconds;

    public long FreeBytes(string folder)
    {
        try
        {
            return new DriveInfo(Path.GetPathRoot(Path.GetFullPath(folder))).AvailableFreeSpace;
        }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException or ArgumentException)
        {
            return long.MaxValue;
        }
    }
}

// What works in the background for as long as the game runs.
internal sealed class ModServices
{
    private readonly Logger logger;

    private ModServices(Logger logger, ModFolders folders, NativeGenerator generator, GeneratorDescription description)
    {
        this.logger = logger;
        Rules = generator;
        Folders = folders;
        Description = description;
        var settingsFile = new SettingsFile(folders.Settings);
        Accessible = new AccessibleRuns(settingsFile);
        LevelSettings settings = settingsFile.ReadLevelSettings(Description);
        Levels = new GameLevels(folders.Levels);
        Importer = new Importer(generator, OpenQueue(folders, settings), Levels, new Computer(), folders, settingsFile, settings);
        Covers = new CoverFinder(generator, folders);
        Preview = new PreviewLoader(generator);
        Songs = new SongTaker(generator, Importer, folders);
        var computer = new Computer();
        Account = new Account(generator, computer, folders, Importer, settingsFile);
        Community = new CommunityLibrary(generator, computer, folders);
        Community.Installed += Importer.LoadAddedLevels;
        Boards = new LevelBoards(generator, Account);
        Reports = new ScoreReports(generator, generator, computer, folders, Account, description.AccountPage);
        Reports.Reported += logger.Info;
        Sabers = new SaberLibrary(generator, computer, folders, new NativeSaberShelf(folders.Sabers));
        Playlists = new PlaylistLibrary(generator, Account, computer, Community, folders, generator,
            () => new NativeDownloads(folders.InstalledLevels()));
        Queue = new LevelQueue(Community, computer, new NativeRun(), Directory.Exists);
        Workout = new WorkoutLibrary(generator, Account, computer, Community, folders, Importer, Levels, generator, description.Difficulties);
        Challenge = new WeeklyChallenge(generator, Account, computer, folders);
        Friends = new FriendLibrary(generator, Account, computer, folders);
        Race = new GhostRace(generator, Account, computer);
        Dares = new ScoreDares(generator, Account, computer, folders);
        Updates = new ModUpdates(generator, computer, folders, UnityGame.GameVersion.ToString());
    }

    public IRules Rules { get; }

    public ModFolders Folders { get; }

    public GeneratorDescription Description { get; }

    public AccessibleRuns Accessible { get; }

    public GameLevels Levels { get; }

    public Importer Importer { get; }

    public CoverFinder Covers { get; }

    public PreviewLoader Preview { get; }

    public SongTaker Songs { get; }

    public Account Account { get; }

    public CommunityLibrary Community { get; }

    public LevelBoards Boards { get; }

    public ScoreReports Reports { get; }

    public SaberLibrary Sabers { get; }

    public PlaylistLibrary Playlists { get; }

    // Only goes on while the mod's menu is open.
    public LevelQueue Queue { get; }

    public WorkoutLibrary Workout { get; }

    public WeeklyChallenge Challenge { get; }

    public FriendLibrary Friends { get; }

    public GhostRace Race { get; }

    public ScoreDares Dares { get; }

    public ModUpdates Updates { get; }

    public static ModServices Start(Logger logger)
    {
        NativeLibrary.Load(ModFolders.NativeLibraries(UnityGame.InstallPath));
        var generator = new NativeGenerator();
        GeneratorDescription description = generator.Describe();
        string playerFolder = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        var folders = new ModFolders(description.ModName, UnityGame.InstallPath, CustomLevelPathHelper.customLevelsDirectoryPath,
            playerFolder);
        Directory.CreateDirectory(folders.Songs);
        Directory.CreateDirectory(folders.Private);
        var services = new ModServices(logger, folders, generator, description);
        services.ForgetViews();
        return services;
    }

    public void Pause()
    {
        Importer.Pause();
        Covers.Pause();
        Preview.Stop();
        Account.Pause();
        Community.Pause();
        Boards.Pause();
        Reports.Pause();
        Sabers.Pause();
        Playlists.Pause();
        Workout.Pause();
        Challenge.Pause();
        Friends.Pause();
        Race.Pause();
        Dares.Pause();
        Updates.Pause();
    }

    public void Resume()
    {
        Importer.Resume();
        Covers.Resume();
        Account.Resume();
        Community.Resume();
        Boards.Resume();
        Reports.Resume();
        Sabers.Resume();
        Playlists.Resume();
        Workout.Resume();
        Challenge.Resume();
        Friends.Resume();
        Race.Resume();
        Dares.Resume();
        Updates.Resume();
    }

    public void Tick()
    {
        try
        {
            Songs.Tick();
            Importer.Tick();
            Covers.Tick();
            Preview.Tick();
            Account.Tick();
            Community.Tick();
            Boards.Tick();
            Reports.Tick();
            Sabers.Tick();
            Playlists.Tick();
            Workout.Tick();
            Challenge.Tick();
            Friends.Tick();
            Race.Tick();
            Dares.Tick();
            Updates.Tick();
        }
        catch (Exception failure)
        {
            logger.Error(failure);
        }
    }

    // What the last start of the game looked at on the site.
    private void ForgetViews()
    {
        try
        {
            Community.ForgetCovers();
            Sabers.ForgetViews();
        }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException)
        {
            logger.Warn(failure);
        }
    }

    private static NativeSongQueue OpenQueue(ModFolders folders, LevelSettings settings)
    {
        JObject request = settings.ToRequest();
        request["levelsFolder"] = folders.Levels;
        request["journal"] = folders.Journal;
        return new NativeSongQueue(request);
    }
}
