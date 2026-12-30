using System;
using System.IO;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// Where the mod's files lie. What comes with the mod is below Libs, what it makes below UserData. Players hand their
// UserData to others who help them, so what nobody else may have lies in the private folder.
public sealed class ModFolders
{
    private readonly string program;
    private readonly string data;

    // The name is that of the mod's data. The last folder is one of the player that the game does not show.
    public ModFolders(string name, string gameFolder, string levelsFolder, string playerFolder)
    {
        Private = Path.Combine(playerFolder, name);
        program = Path.Combine(gameFolder, "Libs", "AutoChart");
        data = Path.Combine(gameFolder, "UserData", name);
        PendingUpdates = Path.Combine(gameFolder, "IPA", "Pending");
        Levels = Path.GetFullPath(levelsFolder);
    }

    // The game's folder of custom levels.
    public string Levels { get; }

    public string Model => Path.Combine(program, "model");

    public string DefaultCover => Path.Combine(program, "cover.png");

    public string Songs => Path.Combine(data, "Songs");

    public string Covers => Path.Combine(data, "covers");

    // BSIPA moves what lies here into the game's folder at the next start.
    public string PendingUpdates { get; }

    // Holds the files of a new version of the mod while it is installed.
    public string Update => Path.Combine(data, "update");

    // Only the running generation may use it.
    public string Temporary => Path.Combine(data, "tmp");

    public string Journal => Path.Combine(data, "imports.txt");

    public string Settings => Path.Combine(data, "settings.json");

    // The covers of the site's levels.
    public string CommunityCovers => Path.Combine(data, "community-covers");

    // Holds the level that is being downloaded.
    public string Download => Path.Combine(data, "download");

    // Which version of the site's levels each folder holds.
    public string CommunityVersions => Path.Combine(data, "community-versions.txt");

    // The downloaded sabers and the choice of one.
    public string Sabers => Path.Combine(data, "sabers");

    // Sabers of the site that the player only looked at.
    public string ViewedSabers => Path.Combine(data, "viewed-sabers");

    public string Private { get; }

    public static string NativeLibraries(string gameFolder)
    {
        return Path.Combine(gameFolder, "Libs", "Native");
    }

    // Holds the key to the player's account.
    public string Account => Path.Combine(Private, "account.json");

    // Which songs went between the game and the account.
    public string SyncJournal => Path.Combine(Private, "synced.txt");

    // Finished plays for the leaderboards. They show how the player moves.
    public string Plays => Path.Combine(Private, "plays");

    // The last dare of a friend that opened by itself.
    public string ShownDare => Path.Combine(Private, "shown-dare.txt");

    // What the generator needs to know which of the site's levels are installed.
    public JObject InstalledLevels()
    {
        return new JObject { ["levelsFolder"] = Levels, ["versions"] = CommunityVersions };
    }
}

public static class MusicFolder
{
    private const string LinuxHomePrefix = @"\??\unix\";
    private const string MusicEntry = "XDG_MUSIC_DIR=";

    // The Windows user's folder, or the Linux user's if the game runs with Proton.
    public static string Default()
    {
        string? linuxHome = LinuxHome(Environment.GetEnvironmentVariable("WINEHOMEDIR"));
        if (linuxHome == null)
        {
            return Environment.GetFolderPath(Environment.SpecialFolder.MyMusic);
        }
        return LinuxMusicFolder(linuxHome, ReadUserFolders(linuxHome));
    }

    // Wine reaches the Linux files through the drive Z. Null outside Wine.
    public static string? LinuxHome(string? wineHome)
    {
        if (wineHome == null || !wineHome.StartsWith(LinuxHomePrefix, StringComparison.Ordinal))
        {
            return null;
        }
        return @"Z:\" + wineHome.Substring(LinuxHomePrefix.Length).Replace('/', '\\').TrimStart('\\');
    }

    // userFolders is the content of user-dirs.dirs, which names the folder in the user's language.
    public static string LinuxMusicFolder(string home, string userFolders)
    {
        string? entry = userFolders.Split('\n').Select(line => line.Trim())
            .LastOrDefault(line => line.StartsWith(MusicEntry, StringComparison.Ordinal));
        if (entry == null)
        {
            return home + @"\Music";
        }
        string folder = entry.Substring(MusicEntry.Length).Trim('"');
        if (folder.StartsWith("$HOME", StringComparison.Ordinal))
        {
            return home + folder.Substring("$HOME".Length).Replace('/', '\\');
        }
        return "Z:" + folder.Replace('/', '\\');
    }

    private static string ReadUserFolders(string home)
    {
        try
        {
            return File.ReadAllText(home + @"\.config\user-dirs.dirs");
        }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException)
        {
            return "";
        }
    }
}
