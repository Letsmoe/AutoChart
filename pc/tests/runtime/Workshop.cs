using System;
using System.Diagnostics;
using System.IO;
using System.Threading;
using AutoChart.Logic;
using AutoChart.Native;
using Newtonsoft.Json.Linq;

namespace AutoChart.RuntimeCheck;

internal sealed class SilentLibrary : ILevelLibrary
{
    public bool IsRefreshing => false;

    public bool CanRefresh => true;

    public void Refresh()
    {
    }
}

internal sealed class RealComputer : IComputer
{
    private readonly Stopwatch stopwatch = Stopwatch.StartNew();

    public double Seconds => stopwatch.Elapsed.TotalSeconds;

    public long FreeBytes(string folder)
    {
        return new DriveInfo(Path.GetPathRoot(Path.GetFullPath(folder))!).AvailableFreeSpace;
    }
}

// The plugin's work with the real generator in a made-up game folder.
internal sealed class Workshop
{
    private const double MaxSeconds = 120;

    private readonly NativeGenerator generator = new();

    public Workshop(ModFolders folders)
    {
        Folders = folders;
        Description = generator.Describe();
        var settingsFile = new SettingsFile(folders.Settings) { MusicFolder = folders.Songs };
        LevelSettings settings = settingsFile.ReadLevelSettings(Description);
        JObject request = settings.ToRequest();
        request["levelsFolder"] = folders.Levels;
        request["journal"] = folders.Journal;
        Importer = new Importer(generator, new NativeSongQueue(request), new SilentLibrary(), new RealComputer(), folders, settingsFile,
            settings);
        Covers = new CoverFinder(generator, folders);
        Preview = new PreviewLoader(generator);
        Taker = new SongTaker(generator, Importer, folders);
    }

    public ModFolders Folders { get; }

    public GeneratorDescription Description { get; }

    public Importer Importer { get; }

    public CoverFinder Covers { get; }

    public PreviewLoader Preview { get; }

    public SongTaker Taker { get; }

    public void WorkUntil(Func<bool> isDone, string goal)
    {
        var stopwatch = Stopwatch.StartNew();
        while (!isDone())
        {
            if (stopwatch.Elapsed.TotalSeconds > MaxSeconds)
            {
                throw new TimeoutException(goal);
            }
            Taker.Tick();
            Importer.Tick();
            Covers.Tick();
            Preview.Tick();
            Thread.Sleep(5);
        }
    }
}
