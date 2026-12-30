using System;
using AutoChart.Logic;
using IPA.Logging;
using Newtonsoft.Json.Linq;
using Zenject;

namespace AutoChart.Game;

// Starts levels and keeps the game's own statistics about them.
internal sealed class LevelStarter : ITickable, ILevelPlayer
{
    private const string NotLoadedText = "The game could not load this level.";

    private readonly ModServices services;
    private readonly MenuTransitionsHelper transitions;
    private readonly PlayerDataModel playerDataModel;
    private readonly EnvironmentsListModel environments;
    private readonly IVRPlatformHelper platform;
    private readonly Logger logger;
    // Waits until SongCore knows the level.
    private LevelStart? pending;

    public LevelStarter(ModServices services, MenuTransitionsHelper transitions, PlayerDataModel playerDataModel,
        EnvironmentsListModel environments, IVRPlatformHelper platform, Logger logger)
    {
        this.services = services;
        this.transitions = transitions;
        this.playerDataModel = playerDataModel;
        this.environments = environments;
        this.platform = platform;
        this.logger = logger;
    }

    public bool IsPlayerThere
    {
        get
        {
            if (platform is UnityXRHelper helper)
            {
                return helper._xrSystemState.hasHmdMounted && helper.hasInputFocus;
            }
            return true;
        }
    }

    // onMessage gets what the player should read, empty for nothing. With a dare it tells who won.
    public void Play(string levelFolder, string difficulty, Action<string> onMessage, RaceOpponent? dare = null)
    {
        bool isAccepted = Request(new LevelStart(levelFolder, difficulty, new MessageListener(services.Queue, onMessage), dare));
        if (isAccepted && services.Levels.IsRefreshing)
        {
            onMessage("Loading the level");
        }
    }

    public bool Play(string levelFolder, string difficulty, ILevelListener listener)
    {
        return Request(new LevelStart(levelFolder, difficulty, listener, null));
    }

    // The player went on to something else.
    public void Forget()
    {
        LevelStart? forgotten = pending;
        pending = null;
        forgotten?.Listener.NotStarted("");
    }

    // While SongCore refreshes, it already finds new levels by their folder but not by their ID.
    public void Tick()
    {
        if (pending != null && !pending.Listener.IsStillWanted)
        {
            pending = null;
        }
        if (pending == null || services.Levels.IsRefreshing)
        {
            return;
        }
        LevelStart start = pending;
        BeatmapLevel? level = services.Levels.Find(start.LevelFolder);
        if (level != null)
        {
            pending = null;
            StartIfPlayable(level, start);
            return;
        }
        if (!start.IsRefreshed && services.Levels.CanRefresh)
        {
            // The last refresh may have looked at the folder before the level was there.
            start.IsRefreshed = true;
            services.Levels.Refresh();
            return;
        }
        pending = null;
        logger.Error($"SongCore did not load {start.LevelFolder}");
        start.Listener.NotStarted(NotLoadedText);
    }

    public bool WasPlayed(string levelFolder, string difficulty)
    {
        return FindStatistics(levelFolder, difficulty) != null;
    }

    public string ScoreText(string levelFolder, string difficulty)
    {
        PlayerLevelStatsData? statistics = FindStatistics(levelFolder, difficulty);
        if (statistics == null)
        {
            return "Not played yet";
        }
        if (!statistics.validScore)
        {
            return "Not cleared yet";
        }
        return $"Best score: {statistics.highScore}, rank {RankModel.GetRankName(statistics.maxRank)}";
    }

    private static BeatmapKey KeyOf(BeatmapLevel level, string difficulty)
    {
        var gameDifficulty = (BeatmapDifficulty)Enum.Parse(typeof(BeatmapDifficulty), difficulty);
        return new BeatmapKey(level.levelID, GameplayType.BeatSaber, BeatmapCharacteristic.Standard, gameDifficulty);
    }

    private static string ResultText(LevelCompletionResults results)
    {
        if (results.levelEndStateType == LevelCompletionResultsBase.LevelEndStateType.Failed)
        {
            return "Failed. Try it again?";
        }
        if (results.levelEndStateType != LevelCompletionResultsBase.LevelEndStateType.Cleared)
        {
            return "";
        }
        long percent = 100L * results.score.modified / Math.Max(1, results.score.maxModified);
        return $"Cleared: {percent}%, rank {RankModel.GetRankName(results.rank)}, {results.missedCutsCount} missed";
    }

    private static LevelEnd EndOf(LevelCompletionResults results)
    {
        return results.levelEndStateType switch
        {
            LevelCompletionResultsBase.LevelEndStateType.Cleared => LevelEnd.Cleared,
            LevelCompletionResultsBase.LevelEndStateType.Failed => LevelEnd.Failed,
            _ => LevelEnd.Quit,
        };
    }

    // False while another level is being started.
    private bool Request(LevelStart start)
    {
        if (pending != null)
        {
            return false;
        }
        pending = start;
        return true;
    }

    // Null while the level is not loaded or was never played.
    private PlayerLevelStatsData? FindStatistics(string levelFolder, string difficulty)
    {
        BeatmapLevel? level = services.Levels.Find(levelFolder);
        if (level == null)
        {
            return null;
        }
        BeatmapKey key = KeyOf(level, difficulty);
        return playerDataModel.playerData.TryGetPlayerLevelStatsData(in key);
    }

    private void StartIfPlayable(BeatmapLevel level, LevelStart start)
    {
        BeatmapKey key = KeyOf(level, start.Difficulty);
        if (level.GetDifficultyBeatmapData(in key) == null)
        {
            logger.Error($"{level.levelID} has no {start.Difficulty}");
            start.Listener.NotStarted(NotLoadedText);
            return;
        }
        start.Listener.Started();
        Start(level, start);
    }

    private void Start(BeatmapLevel level, LevelStart start)
    {
        logger.Info($"Starting {level.levelID} at {start.Difficulty}");
        services.Pause();
        PlayerData player = playerDataModel.playerData;
        BeatmapKey key = KeyOf(level, start.Difficulty);
        var information = new GameplayAdditionalInformation("Menu", false, false, PlaymodeOptions.Default, null, null, false, "", false, true);
        transitions.StartStandardLevel(
            GameMode.Solo,
            in key,
            level,
            player.overrideEnvironmentSettings,
            player.colorSchemesSettings.GetOverrideColorScheme(),
            player.colorSchemesSettings.ShouldOverrideLightshowColors(),
            player.gameplayModifiers,
            player.playerSpecificSettings,
            null,
            environments,
            information,
            null,
            null,
            (_, results) => Finish(level, start, results),
            // The game calls this at every restart without checking for null.
            (_, _) => { },
            null);
    }

    // A changed run is shown, but not saved as a score.
    private void Finish(BeatmapLevel level, LevelStart start, LevelCompletionResults results)
    {
        if (!services.Accessible.IsRunChanged)
        {
            SaveResult(KeyOf(level, start.Difficulty), results);
        }
        var played = new PlayedLevel(EndOf(results), results.endSongTime, results.goodCutsCount, results.maxCombo);
        start.Listener.Ended(played, EndText(start, results));
    }

    private string EndText(LevelStart start, LevelCompletionResults results)
    {
        string verdict = VerdictOn(start.Dare, results);
        if (verdict.Length > 0)
        {
            return verdict;
        }
        string text = ResultText(results);
        if (!services.Accessible.IsRunChanged || text.Length == 0)
        {
            return text;
        }
        return text + ". " + AccessibleRuns.NotCountedText;
    }

    // Empty unless the run decides a dare.
    private string VerdictOn(RaceOpponent? dare, LevelCompletionResults results)
    {
        if (dare?.ScoreToBeat == null)
        {
            return "";
        }
        var request = new JObject
        {
            ["name"] = dare.Name,
            ["scoreToBeat"] = dare.ScoreToBeat,
            ["isRunChanged"] = services.Accessible.IsRunChanged,
            ["isCleared"] = EndOf(results) == LevelEnd.Cleared,
            // Without the modifiers' factors, as the score of the dare.
            ["score"] = results.score.multiplied,
        };
        return JsonText.TextOf(services.Rules.Ask("dareVerdict", request)["text"]);
    }

    private void SaveResult(BeatmapKey key, LevelCompletionResults results)
    {
        PlayerLevelStatsData statistics = playerDataModel.playerData.GetOrCreatePlayerLevelStatsData(in key);
        statistics.IncreaseNumberOfGameplays();
        if (results.levelEndStateType == LevelCompletionResultsBase.LevelEndStateType.Cleared)
        {
            statistics.UpdateScoreData(results.score.modified, results.maxCombo, results.fullCombo, results.rank);
        }
        playerDataModel.FireAsyncSaveAndForget();
    }

    private sealed class LevelStart
    {
        public LevelStart(string levelFolder, string difficulty, ILevelListener listener, RaceOpponent? dare)
        {
            LevelFolder = levelFolder;
            Difficulty = difficulty;
            Listener = listener;
            Dare = dare;
        }

        public string LevelFolder { get; }

        public string Difficulty { get; }

        public ILevelListener Listener { get; }

        // Whose score the player wants to beat.
        public RaceOpponent? Dare { get; }

        public bool IsRefreshed { get; set; }
    }

    // Of a single level. Asked for before a workout or playlist began, it must not start during it.
    private sealed class MessageListener : ILevelListener
    {
        private readonly LevelQueue queue;
        private readonly Action<string> onMessage;

        public MessageListener(LevelQueue queue, Action<string> onMessage)
        {
            this.queue = queue;
            this.onMessage = onMessage;
        }

        public bool IsStillWanted => !queue.IsActive;

        public void Started()
        {
            onMessage("");
        }

        public void Ended(PlayedLevel played, string result)
        {
            onMessage(result);
        }

        public void NotStarted(string reason)
        {
            onMessage(reason);
        }
    }
}
