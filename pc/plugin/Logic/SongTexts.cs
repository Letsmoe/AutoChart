using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace AutoChart.Logic;

public static class SongTexts
{
    public static string DifficultyLabel(string difficulty)
    {
        if (difficulty == "ExpertPlus")
        {
            return "Expert+";
        }
        return difficulty;
    }

    // Those of a level that someone else made. Empty without any.
    public static string ExistingDifficulties(IEnumerable<string> difficulties)
    {
        string names = string.Join(", ", difficulties.Select(DifficultyLabel));
        if (names.Length == 0)
        {
            return "";
        }
        return "This map has " + names;
    }

    public static string Seconds(double seconds)
    {
        return seconds.ToString("0.0", CultureInfo.InvariantCulture) + " s";
    }

    public static string Ready(GenerationSummary summary)
    {
        string notes = "notes";
        if (summary.NoteCount == 1)
        {
            notes = "note";
        }
        return $"Ready in {Seconds(summary.Seconds)}, {summary.NoteCount} {notes}";
    }

    // Whether the text holds every word of the query, in any order and letter case.
    public static bool Matches(string text, string query)
    {
        string[] words = query.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
        return words.All(word => text.IndexOf(word, StringComparison.OrdinalIgnoreCase) >= 0);
    }

    // The state comes first because long artist names are cut off. Empty for songs that can be played.
    public static string RowDetail(SongEntry song, bool isGenerating)
    {
        string state = RowState(song.State, isGenerating);
        if (song.Artist.Length == 0 || state.Length == 0)
        {
            return state + song.Artist;
        }
        return $"{state} - {song.Artist}";
    }

    public static string GenerateAction(SongState state)
    {
        return state switch
        {
            SongState.Failed => "Try again",
            SongState.Removed => "Generate again",
            _ => "Generate",
        };
    }

    // For a song that has no level yet.
    public static string State(SongEntry song, string obstacle)
    {
        if (song.State == SongState.Failed)
        {
            return song.Failure;
        }
        if (song.State == SongState.Removed)
        {
            return "You deleted this level";
        }
        if (obstacle.Length > 0)
        {
            return obstacle;
        }
        return "No level yet";
    }

    private static string RowState(SongState state, bool isGenerating)
    {
        if (isGenerating)
        {
            return "Generating";
        }
        return state switch
        {
            SongState.Failed => "Not generated",
            SongState.Removed => "Level deleted",
            _ => "",
        };
    }
}
