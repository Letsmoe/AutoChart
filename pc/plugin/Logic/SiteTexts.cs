using System.Collections.Generic;
using System.Globalization;

namespace AutoChart.Logic;

// A row that tells about the search instead of showing something found.
public sealed class SiteRow
{
    public SiteRow(string title, string detail)
    {
        Title = title;
        Detail = detail;
    }

    public string Title { get; }

    public string Detail { get; }
}

// How the menu words what comes from the site.
public static class SiteTexts
{
    public const string AiGenerated = "AI generated";

    // Null when everything is listed. The name is that of what is searched, like "levels".
    public static SiteRow? LastRow<TEntry>(SiteSearch<TEntry> search, string name)
        where TEntry : ISiteEntry
    {
        if (search.State == SearchState.Searching)
        {
            return new SiteRow($"Loading {name}", "");
        }
        if (search.State == SearchState.Failed)
        {
            return new SiteRow("Tap to try again", search.Failure);
        }
        if (search.State == SearchState.HasMore)
        {
            return new SiteRow($"More {name}", "Tap to load them");
        }
        if (search.Found.Count == 0)
        {
            return new SiteRow("Nothing found", "Try another search");
        }
        return null;
    }

    // An entry of the weekly challenge; the result is empty while the votes are not known.
    public static string EntryDetail(ChallengeEntry entry, bool isDownloading, bool isInstalled)
    {
        List<string> parts = StateParts(isDownloading, isInstalled);
        if (entry.Text.Length > 0)
        {
            parts.Add(entry.Text);
        }
        parts.Add(entry.Level.Mapper);
        return string.Join(" - ", parts);
    }

    // The artist comes last because long names are cut off.
    public static string LevelDetail(CommunityLevel level, bool isDownloading, bool isInstalled)
    {
        List<string> parts = StateParts(isDownloading, isInstalled);
        if (level.IsAiGenerated)
        {
            parts.Add(AiGenerated);
        }
        parts.Add(PersonOf(level));
        return string.Join(" - ", parts);
    }

    public static string BoardState(LevelBoard? board, string failure, string difficulty, bool isAmongFriends)
    {
        if (failure.Length > 0)
        {
            return failure;
        }
        if (board == null)
        {
            return difficulty + ", loading";
        }
        if (board.Places.Count == 0 && isAmongFriends)
        {
            return difficulty + ", no scores among friends";
        }
        if (board.Places.Count == 0)
        {
            return difficulty + ", no scores yet";
        }
        return difficulty + ", " + board.Stars.ToString("0.00", CultureInfo.InvariantCulture) + " stars";
    }

    // In two halves, as it is easier to copy.
    public static string Code(string code)
    {
        if (code.Length == 0)
        {
            return "...";
        }
        int half = code.Length / 2;
        return code.Substring(0, half) + "-" + code.Substring(half);
    }

    private static List<string> StateParts(bool isDownloading, bool isInstalled)
    {
        var parts = new List<string>();
        if (isDownloading)
        {
            parts.Add("Downloading");
        }
        if (isInstalled)
        {
            parts.Add("Downloaded");
        }
        return parts;
    }

    private static string PersonOf(CommunityLevel level)
    {
        if (level.Artist.Length == 0)
        {
            return level.Mapper;
        }
        return level.Artist;
    }
}
