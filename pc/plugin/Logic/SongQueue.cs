using System;
using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public enum SongState
{
    Waiting,
    Importing,
    Ready,
    Removed,
    Failed,
}

public sealed class SongEntry
{
    public SongEntry(string path, string title, string artist, SongState state, string failure, string levelFolder)
    {
        Path = path;
        Title = title;
        Artist = artist;
        State = state;
        Failure = failure;
        LevelFolder = levelFolder;
    }

    public string Path { get; }

    public string Title { get; }

    public string Artist { get; }

    public SongState State { get; }

    public string Failure { get; }

    // Where the song's level is or will be with the current settings.
    public string LevelFolder { get; }
}

public sealed class QueueContent
{
    public static readonly QueueContent Empty = new(new List<SongEntry>(), null, false);

    private readonly Dictionary<string, SongEntry> songsByPath;

    public QueueContent(IReadOnlyList<SongEntry> songs, string? next, bool isNextRequested)
    {
        Songs = songs;
        Next = next;
        IsNextRequested = isNextRequested;
        songsByPath = songs.GroupBy(song => song.Path).ToDictionary(group => group.Key, group => group.First());
    }

    public IReadOnlyList<SongEntry> Songs { get; }

    // The song that becomes a level next.
    public string? Next { get; }

    public bool IsNextRequested { get; }

    public SongEntry? Find(string path)
    {
        songsByPath.TryGetValue(path, out SongEntry? song);
        return song;
    }

    public static QueueContent Parse(string text)
    {
        JObject content = JsonText.Parse(text);
        List<SongEntry> songs = content["songs"]!.Select(ParseSong).ToList();
        string next = JsonText.TextOf(content["next"]);
        if (next.Length == 0)
        {
            return new QueueContent(songs, null, false);
        }
        return new QueueContent(songs, next, content.Value<bool>("isNextRequested"));
    }

    private static SongEntry ParseSong(JToken song)
    {
        return new SongEntry(
            JsonText.TextOf(song["path"]),
            JsonText.TextOf(song["title"]),
            JsonText.TextOf(song["artist"]),
            (SongState)Enum.Parse(typeof(SongState), JsonText.TextOf(song["state"])),
            JsonText.TextOf(song["failure"]),
            JsonText.TextOf(song["levelFolder"]));
    }
}

// Remembers which songs became levels. Returns its content after each command.
public interface ISongQueue
{
    QueueContent Send(JObject command);
}

public static class QueueCommands
{
    public static QueueContent Show(this ISongQueue queue)
    {
        return queue.Send(new JObject { ["command"] = "show" });
    }

    public static QueueContent SetSongs(this ISongQueue queue, JToken songs)
    {
        return queue.Send(new JObject { ["command"] = "setSongs", ["songs"] = songs });
    }

    public static QueueContent SetSettings(this ISongQueue queue, LevelSettings settings)
    {
        JObject command = settings.ToRequest();
        command["command"] = "setSettings";
        return queue.Send(command);
    }

    public static QueueContent Request(this ISongQueue queue, string song)
    {
        return SendForSong(queue, "request", song);
    }

    public static QueueContent Started(this ISongQueue queue, string song)
    {
        return SendForSong(queue, "started", song);
    }

    public static QueueContent Succeeded(this ISongQueue queue, string song)
    {
        return SendForSong(queue, "succeeded", song);
    }

    public static QueueContent Interrupted(this ISongQueue queue, string song)
    {
        return SendForSong(queue, "interrupted", song);
    }

    public static QueueContent Failed(this ISongQueue queue, string song, string reason)
    {
        return queue.Send(new JObject { ["command"] = "failed", ["song"] = song, ["reason"] = reason });
    }

    private static QueueContent SendForSong(ISongQueue queue, string command, string song)
    {
        return queue.Send(new JObject { ["command"] = command, ["song"] = song });
    }
}
