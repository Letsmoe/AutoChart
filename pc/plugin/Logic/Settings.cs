using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// The names the generator knows, and the site it was built for.
public sealed class GeneratorDescription
{
    private readonly string siteFolderPrefix;

    private GeneratorDescription(JObject content)
    {
        Difficulties = NamesIn(content["difficulties"]!);
        Densities = new DensityScale(Difficulties, content["densities"]!.Select(density => density.Value<double>()).ToList());
        Stages = NamesIn(content["stages"]!);
        Extras = NamesIn(content["extras"]!);
        SiteName = JsonText.TextOf(content["site"]);
        siteFolderPrefix = JsonText.TextOf(content["siteFolderPrefix"]);
    }

    // A build for another site than the public one keeps everything apart under a name of its own.
    public string ModName
    {
        get
        {
            if (siteFolderPrefix.Length > 0)
            {
                return "AutoChart TEST";
            }
            return "AutoChart";
        }
    }

    // As players read it.
    public string SiteName { get; }

    // Where players link the game and choose what the site may know.
    public string AccountPage => SiteName + "/headset";

    public IReadOnlyList<string> Difficulties { get; }

    public DensityScale Densities { get; }

    public IReadOnlyList<string> Stages { get; }

    public IReadOnlyList<string> Extras { get; }

    public static GeneratorDescription Parse(string text)
    {
        return new GeneratorDescription(JsonText.Parse(text));
    }

    // The generator names the folders of the site's levels like this.
    public bool IsFolderOfSite(string folderName)
    {
        return folderName.StartsWith(siteFolderPrefix + "Community ", StringComparison.Ordinal);
    }

    private static IReadOnlyList<string> NamesIn(JToken names)
    {
        return names.Select(JsonText.TextOf).ToList();
    }
}

// What a level is made with, besides its song.
public sealed class LevelSettings
{
    public const string DefaultDifficulty = "Normal";

    private readonly HashSet<string> without;

    public LevelSettings(string difficulty, double? density, IEnumerable<string> without, string stage)
    {
        Difficulty = difficulty;
        Density = density;
        this.without = new HashSet<string>(without);
        Stage = stage;
    }

    public string Difficulty { get; }

    // The moments with notes per second. The difficulty's own if there is none.
    public double? Density { get; }

    // Empty while every song gets the stage that fits it.
    public string Stage { get; }

    // The names of what is switched off, with spaces between them.
    public string Without => string.Join(" ", without.OrderBy(name => name, StringComparer.Ordinal));

    public bool Has(string extra)
    {
        return !without.Contains(extra);
    }

    // With the difficulty's own density, unless another one is given.
    public LevelSettings WithDifficulty(string difficulty, double? density = null)
    {
        return new LevelSettings(difficulty, density, without, Stage);
    }

    public LevelSettings WithStage(string stage)
    {
        return new LevelSettings(Difficulty, Density, without, stage);
    }

    public LevelSettings WithExtra(string extra, bool isOn)
    {
        var changed = new HashSet<string>(without);
        changed.Remove(extra);
        if (!isOn)
        {
            changed.Add(extra);
        }
        return new LevelSettings(Difficulty, Density, changed, Stage);
    }

    public JObject ToRequest()
    {
        return new JObject
        {
            ["difficulty"] = Difficulty,
            ["density"] = Density.GetValueOrDefault(),
            ["without"] = Without,
            ["stage"] = Stage,
        };
    }
}

// The player's choices, kept in one file.
public sealed class SettingsFile
{
    private readonly string path;
    private JObject content;

    public SettingsFile(string path)
    {
        this.path = path;
        content = ReadContent(path);
    }

    public string MusicFolder
    {
        get => JsonText.TextOf(content["musicFolder"]);
        set => Set("musicFolder", value);
    }

    // Whether songs become levels without being asked for one by one.
    public bool GeneratesAllSongs
    {
        get => IsOn("generatesAllSongs");
        set => Set("generatesAllSongs", value);
    }

    // Whether the account's songs and levels come to the game.
    public bool SyncIsDownloading
    {
        get => content["syncIsDownloading"] == null || IsOn("syncIsDownloading");
        set => Set("syncIsDownloading", value);
    }

    // Whether the game's songs and levels are saved to the account.
    public bool SyncIsUploading
    {
        get => IsOn("syncIsUploading");
        set => Set("syncIsUploading", value);
    }

    public AccessibleOptions Accessible
    {
        get => AccessibleOptions.Parse(JsonText.TextOf(content["accessible"]));
        set => Set("accessible", value.ToString());
    }

    public LevelSettings ReadLevelSettings(GeneratorDescription description)
    {
        string difficulty = KnownName(description.Difficulties, JsonText.TextOf(content["difficulty"]), LevelSettings.DefaultDifficulty);
        string stage = KnownName(description.Stages, JsonText.TextOf(content["stage"]), "");
        IEnumerable<string> without = JsonText.TextOf(content["without"]).Split(' ').Where(description.Extras.Contains);
        return new LevelSettings(difficulty, DensityIn(content["density"]), without, stage);
    }

    public void SaveLevelSettings(LevelSettings settings)
    {
        content.Merge(settings.ToRequest());
        Save();
    }

    private static double? DensityIn(JToken? saved)
    {
        if (saved == null || saved.Type is not (JTokenType.Float or JTokenType.Integer) || saved.Value<double>() <= 0)
        {
            return null;
        }
        return Math.Min(Math.Max(saved.Value<double>(), DensityScale.Least), DensityScale.Most);
    }

    private static string KnownName(IReadOnlyList<string> known, string name, string otherwise)
    {
        if (known.Contains(name))
        {
            return name;
        }
        return otherwise;
    }

    // Starts anew if the file is missing or broken.
    private static JObject ReadContent(string path)
    {
        try
        {
            return JsonText.Parse(File.ReadAllText(path));
        }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException or JsonException)
        {
            return new JObject();
        }
    }

    private bool IsOn(string name)
    {
        JToken? value = content[name];
        return value != null && value.Type == JTokenType.Boolean && value.Value<bool>();
    }

    private void Set(string name, JToken value)
    {
        content[name] = value;
        Save();
    }

    private void Save()
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        string newFile = path + ".new";
        File.WriteAllText(newFile, content.ToString());
        File.Copy(newFile, path, true);
        File.Delete(newFile);
    }
}
