using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// The covers of installed levels, as their own files name them.
public sealed class LevelCovers
{
    // In the older and the newer format.
    private static readonly string[] CoverNames = ["_coverImageFilename", "coverImageFilename"];

    private readonly string defaultCover;
    private readonly Dictionary<string, string> covers = new();

    public LevelCovers(string defaultCover)
    {
        this.defaultCover = defaultCover;
    }

    public string CoverOf(string levelFolder)
    {
        if (!covers.TryGetValue(levelFolder, out string? cover))
        {
            cover = Find(levelFolder);
            covers[levelFolder] = cover;
        }
        return cover;
    }

    private static JObject ReadInformation(string levelFolder)
    {
        string? file = Directory.EnumerateFiles(levelFolder)
            .FirstOrDefault(path => Path.GetFileName(path).Equals("Info.dat", StringComparison.OrdinalIgnoreCase));
        if (file == null)
        {
            return new JObject();
        }
        return JsonText.Parse(File.ReadAllText(file));
    }

    private string Find(string levelFolder)
    {
        try
        {
            JObject information = ReadInformation(levelFolder);
            // Levels come from strangers, so only a file of the folder itself counts.
            return CoverNames.Select(name => Path.GetFileName(JsonText.TextOf(information[name])))
                .Where(name => name.Length > 0)
                .Select(name => Path.Combine(levelFolder, name))
                .Where(File.Exists)
                .DefaultIfEmpty(defaultCover)
                .First();
        }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException or JsonException or ArgumentException)
        {
            return defaultCover;
        }
    }
}
