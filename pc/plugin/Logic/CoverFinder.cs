using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// Prepares the covers of the songs that are looked at, a few at a time.
public sealed class CoverFinder
{
    private const int BatchSize = 12;

    private readonly IGenerator generator;
    private readonly ModFolders folders;
    // The cover file of each song looked at; empty for a song without one.
    private readonly Dictionary<string, string> covers = new();
    private readonly List<string> wanted = new();

    private IJob? job;
    private List<string> batch = new();
    private bool isPaused;

    public CoverFinder(IGenerator generator, ModFolders folders)
    {
        this.generator = generator;
        this.folders = folders;
    }

    public event Action? Changed;

    // The default cover until the song's own is there.
    public string CoverOf(string song)
    {
        if (!covers.TryGetValue(song, out string? cover))
        {
            Want(song);
            return folders.DefaultCover;
        }
        if (cover.Length == 0)
        {
            return folders.DefaultCover;
        }
        return cover;
    }

    public void Tick()
    {
        FinishBatch();
        if (job == null && wanted.Count > 0 && !isPaused)
        {
            StartBatch();
        }
    }

    public void Pause()
    {
        isPaused = true;
        job?.Cancel();
    }

    public void Resume()
    {
        isPaused = false;
    }

    private void Want(string song)
    {
        if (!wanted.Contains(song) && !batch.Contains(song))
        {
            wanted.Add(song);
        }
    }

    // The songs looked at last come first.
    private void StartBatch()
    {
        int start = Math.Max(0, wanted.Count - BatchSize);
        batch = wanted.GetRange(start, wanted.Count - start);
        wanted.RemoveRange(start, batch.Count);
        var songs = new JArray(batch.Select(song => new JObject { ["song"] = song, ["cover"] = FileFor(song) }));
        job = generator.Start("covers", new JObject { ["songs"] = songs });
    }

    private void FinishBatch()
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
        TakeOutcome(state, job.TakeResult());
        job.Dispose();
        job = null;
        batch = new List<string>();
        Changed?.Invoke();
    }

    private void TakeOutcome(JobState state, string result)
    {
        if (state == JobState.Cancelled)
        {
            wanted.AddRange(batch);
            return;
        }
        List<bool> found = batch.Select(_ => false).ToList();
        if (state == JobState.Succeeded)
        {
            found = JsonText.Parse(result)["found"]!.Select(value => value.Value<bool>()).ToList();
        }
        for (int index = 0; index < batch.Count; index++)
        {
            covers[batch[index]] = CoverIfFound(batch[index], found[index]);
        }
    }

    private string CoverIfFound(string song, bool isFound)
    {
        if (!isFound)
        {
            return "";
        }
        return FileFor(song);
    }

    private string FileFor(string song)
    {
        using SHA256 hash = SHA256.Create();
        byte[] digest = hash.ComputeHash(Encoding.UTF8.GetBytes(song));
        string name = BitConverter.ToString(digest, 0, 12).Replace("-", "").ToLowerInvariant();
        return Path.Combine(folders.Covers, name + ".jpg");
    }
}
