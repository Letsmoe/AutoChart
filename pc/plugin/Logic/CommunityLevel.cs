using System;
using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public sealed class CommunityDifficulty
{
    public CommunityDifficulty(JToken content)
    {
        Name = JsonText.TextOf(content["name"]);
        Notes = JsonText.TextOf(content["notes"]);
        NotesPerSecond = content.Value<double>("notesPerSecond");
    }

    public string Name { get; }

    // How many there are, for the player to read.
    public string Notes { get; }

    public double NotesPerSecond { get; }
}

// A level that somebody published on the site.
public sealed class CommunityLevel : ISiteEntry
{
    private CommunityLevel(JObject content)
    {
        Content = content;
        Difficulties = content["difficulties"]!.Select(entry => new CommunityDifficulty(entry)).ToList();
    }

    // For the generator.
    public JObject Content { get; }

    public string Key => FolderName;

    public string Id => Text("id");

    public string Title => Text("title");

    public string Artist => Text("artist");

    public string Mapper => Text("mapper");

    // Who made it and how others like it.
    public string MapperText => Text("mapperText");

    // Has to be shown; empty for songs without a public licence.
    public string LicenceText => Text("licenceText");

    public bool IsAiGenerated => Content.Value<bool>("isAiGenerated");

    public string FolderName => Text("folderName");

    public string CoverUrl => Text("coverUrl");

    // Of its archive; names exactly this version.
    public string Hash => Text("archiveSha256");

    public double Seconds => Content.Value<double>("seconds");

    // The easiest first; never empty.
    public IReadOnlyList<CommunityDifficulty> Difficulties { get; }

    public static CommunityLevel Read(JObject content)
    {
        return new CommunityLevel(content);
    }

    // The hardest one that is not harder than wanted, else the easiest. The names go from easy to hard.
    public int ClosestDifficulty(string wanted, IReadOnlyList<string> names)
    {
        List<string> order = names.ToList();
        int limit = order.IndexOf(wanted);
        int fitting = Difficulties.Count(difficulty => order.IndexOf(difficulty.Name) <= limit);
        if (fitting == 0)
        {
            return 0;
        }
        return fitting - 1;
    }

    private string Text(string name)
    {
        return JsonText.TextOf(Content[name]);
    }
}
