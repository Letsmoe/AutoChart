using System;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// Copies the song of a level that the game already has into the mod's songs and has a level made of it.
public sealed class SongTaker
{
    private readonly IGenerator generator;
    private readonly Importer importer;
    private readonly ModFolders folders;

    private IJob? job;
    private string takenSong = "";

    public SongTaker(IGenerator generator, Importer importer, ModFolders folders)
    {
        this.generator = generator;
        this.importer = importer;
        this.folders = folders;
        importer.Changed += RequestTakenSong;
    }

    // Names the song that a level was asked for.
    public event Action<string>? Requested;

    public event Action<string>? Failed;

    public bool IsTaking => job != null || takenSong.Length > 0;

    public void Take(string levelFolder)
    {
        if (IsTaking)
        {
            return;
        }
        job = generator.Start("takeSong", new JObject { ["levelFolder"] = levelFolder, ["songFolder"] = folders.Songs });
    }

    public void Tick()
    {
        if (job == null)
        {
            return;
        }
        JobState state = job.Poll().State;
        if (state == JobState.Running)
        {
            return;
        }
        string result = job.TakeResult();
        job.Dispose();
        job = null;
        if (state != JobState.Succeeded)
        {
            Failed?.Invoke(result);
            return;
        }
        takenSong = JsonText.TextOf(JsonText.Parse(result)["song"]);
        importer.Rescan();
    }

    // The importer knows the song once it has looked through the folder again.
    private void RequestTakenSong()
    {
        if (takenSong.Length == 0 || importer.IsSearching)
        {
            return;
        }
        string song = takenSong;
        takenSong = "";
        if (importer.Find(song) == null)
        {
            Failed?.Invoke("This song could not be found.");
            return;
        }
        importer.ImportNow(song);
        Requested?.Invoke(song);
    }
}
