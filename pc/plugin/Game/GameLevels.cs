using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using AutoChart.Logic;
using SongCore;

namespace AutoChart.Game;

// The custom levels as SongCore knows them.
internal sealed class GameLevels : ILevelLibrary, IInstalledLevels
{
    // How the names of the mod's own level folders begin.
    private const string OwnPrefix = "AutoChart ";

    private readonly string levelsFolder;

    public GameLevels(string levelsFolder)
    {
        this.levelsFolder = levelsFolder;
    }

    // Answers whether the player is in a menu that a new level does not disturb.
    public Func<bool> IsInQuietMenu { get; set; } = () => false;

    public bool IsRefreshing => Loader.AreSongsLoading;

    public bool CanRefresh => Loader.Instance != null && Loader.AreSongsLoaded && IsInQuietMenu();

    // Empty for a level that SongCore did not load, like the game's own.
    public static string FolderOf(BeatmapLevel level)
    {
        return Loader.CustomLevels.Concat(Loader.CustomWIPLevels)
            .Where(entry => entry.Value.levelID == level.levelID)
            .Select(entry => entry.Key)
            .DefaultIfEmpty("")
            .First();
    }

    public void Refresh()
    {
        Loader.Instance.RefreshSongs(false);
    }

    // Null while the game has not loaded the level.
    public BeatmapLevel? Find(string levelFolder)
    {
        Loader.CustomLevels.TryGetValue(Path.GetFullPath(levelFolder), out BeatmapLevel? level);
        return level;
    }

    // The levels that others made, by folder.
    public IEnumerable<KeyValuePair<string, BeatmapLevel>> FromOthers()
    {
        return Loader.CustomLevels.Where(entry => IsFromOthers(entry.Key));
    }

    public IReadOnlyList<InstalledLevel> ReadAll()
    {
        return Loader.CustomLevels.Select(entry => InstalledLevelOf(entry.Key, entry.Value)).ToList();
    }

    private static InstalledLevel InstalledLevelOf(string folder, BeatmapLevel level)
    {
        return new InstalledLevel(level.songName, level.songAuthorName, folder, level.songDuration, Directory.GetLastWriteTimeUtc(folder));
    }

    private bool IsFromOthers(string folder)
    {
        bool isCustomLevel = folder.StartsWith(levelsFolder, StringComparison.OrdinalIgnoreCase);
        return isCustomLevel && !Path.GetFileName(folder).StartsWith(OwnPrefix, StringComparison.Ordinal);
    }
}
