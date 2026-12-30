using System.Collections.Generic;
using System.Linq;

namespace AutoChart.Logic;

// A saber in the menu's list.
public sealed class SaberRow
{
    public SaberRow(SaberChoice choice, string title, string about, SiteSaber? onSite)
    {
        Choice = choice;
        Title = title;
        About = about;
        OnSite = onSite;
    }

    public SaberChoice Choice { get; }

    public string Title { get; }

    // Who made it, or what it is.
    public string About { get; }

    // Null for sabers that the player already has.
    public SiteSaber? OnSite { get; }
}

public static class SaberRows
{
    public static List<SaberRow> Collect(ShelfContent shelf, IReadOnlyList<SiteSaber> onSite, string query)
    {
        var rows = new List<SaberRow>
        {
            new(SaberChoice.Game, "Beat Saber's own", "The sabers of the game", null),
            new(SaberChoice.Level, "The level's choice", "What the mapper suggests, else the game's", null),
        };
        rows.AddRange(shelf.Own.Concat(shelf.Installed).Select(saber => new SaberRow(saber.Choice, saber.Title, saber.About, null)));
        rows.RemoveAll(row => !SongTexts.Matches(row.Title, query));
        // The site has searched already, also in what the title does not show.
        HashSet<string> installed = new(shelf.Installed.Select(saber => saber.Choice.Id));
        rows.AddRange(onSite.Where(saber => !installed.Contains(saber.Id))
            .Select(saber => new SaberRow(saber.Choice, saber.Title, "By " + saber.Maker, saber)));
        return rows;
    }

    public static string Detail(SaberRow row, bool isUsed, bool isDownloading)
    {
        if (isUsed)
        {
            return "In use - " + row.About;
        }
        if (row.OnSite == null)
        {
            return row.About;
        }
        if (isDownloading)
        {
            return "Downloading - " + row.About;
        }
        return "On the site - " + row.About;
    }
}
