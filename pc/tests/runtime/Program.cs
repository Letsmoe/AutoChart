using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using AutoChart.Logic;
using AutoChart.Native;

namespace AutoChart.RuntimeCheck;

// usage: AutoChart.RuntimeCheck <game folder with the mod> <song> <folders of the game's and mods' assemblies...>
internal static class Program
{
    private static int failureCount;

    private static int Main(string[] arguments)
    {
        string game = arguments[0];
        string song = arguments[1];
        PluginLinks.FindAssembliesIn(arguments.Skip(2).ToArray());
        try
        {
            Run("every method of the plugin links", () => CheckLinks(Path.Combine(game, "Plugins", "AutoChart.dll")));
            Run("no type is called like one of the game", () => CheckNames(Path.Combine(game, "Plugins", "AutoChart.dll")));
            Run("the installed plugin finds the generator", () => PluginLinks.LoadGenerator(Path.Combine(game, "Plugins", "AutoChart.dll"), ModFolders.NativeLibraries(game)));
            string levels = Path.Combine(game, "Beat Saber_Data", "CustomLevels");
            NativeLibrary.Load(ModFolders.NativeLibraries(game));
            RunWork(new ModFolders("AutoChart", game, levels, Path.Combine(game, "Private")), song);
        }
        catch (Exception problem)
        {
            Console.WriteLine($"FAILED: {problem}");
            failureCount++;
        }
        Console.WriteLine($"{failureCount} failed");
        return Math.Min(failureCount, 1);
    }

    private static void RunWork(ModFolders folders, string song)
    {
        string copy = Path.Combine(folders.Songs, "Jörg - Übung.ogg");
        Directory.CreateDirectory(folders.Songs);
        File.Copy(song, copy, true);
        var workshop = new Workshop(folders);

        Run("the menu knows every choice", CheckChoices);
        Run("the songs of the folder are found", () => FindSongs(workshop, copy));
        Run("a level is made", () => MakeLevel(workshop, copy));
        Run("a generation ends soon after a level starts and goes on later", () => PauseForALevel(workshop, copy));
        Run("the song of a level is taken", () => TakeSong(workshop, copy));
        Run("the cover is found", () => FindCover(workshop, copy));
        Run("a preview is decoded", () => PlayPreview(workshop, copy));
        Run("errors reach the player", RefuseUnknownJobs);
        Run("a big music folder is quick", () => ListManySongs(folders));
        Run("a light show plays", () => ShowChecks.PlayShow(Path.Combine(folders.Levels, "Übung mit Licht")));
        Run("every saber has a drawing", () => PlayerChecks.HoldASaber(folders));
        Run("a play is written down", () => PlayerChecks.KeepAPlay(folders, new NativeGenerator()));
        Run("levels follow one another", FeatureChecks.PlayInOrder);
        Run("a level is changed for one hand", FeatureChecks.ChangeALevel);
        Run("the game's level is changed for one hand", LevelChecks.KeepOneHand);
        Run("the game's level loses the walls to crouch under", LevelChecks.TakeOutLowWalls);
        Run("a player has a picture",FeatureChecks.DrawAPlayer);
        Run("a race has a score text", FeatureChecks.WriteADifference);
        Run("the game's methods take the patches", ShowChecks.ApplyPatches);
    }

    private static void Run(string name, Action check)
    {
        var stopwatch = Stopwatch.StartNew();
        try
        {
            check();
            Console.WriteLine($"ok     {name} ({stopwatch.Elapsed.TotalSeconds:0.00} s)");
        }
        catch (Exception problem)
        {
            Console.WriteLine($"FAILED {name}: {problem}");
            failureCount++;
        }
    }

    private static void Require(bool condition, string message)
    {
        if (!condition)
        {
            throw new InvalidOperationException(message);
        }
    }

    private static void CheckLinks(string plugin)
    {
        IReadOnlyList<string> problems = PluginLinks.FindProblems(plugin, out int methodCount);
        Require(problems.Count == 0, string.Join("\n", problems));
        Console.WriteLine($"       {methodCount} methods");
    }

    private static void CheckNames(string plugin)
    {
        IReadOnlyList<string> names = PluginLinks.FindNamesOfTheGame(plugin);
        Require(names.Count == 0, string.Join(", ", names));
    }

    private static void CheckChoices()
    {
        GeneratorDescription description = new NativeGenerator().Describe();
        Require(description.Difficulties.Count == 5, $"{description.Difficulties.Count} difficulties");
        LevelSettings dense = description.Densities.At(new LevelSettings("Hard", null, [], ""), 8);
        Require(dense.Difficulty == "ExpertPlus" && dense.Density == 8, $"{dense.Difficulty} at {dense.Density}");
        Require(description.Stages.Count == 13, $"{description.Stages.Count} stages");
        Require(description.Extras.SequenceEqual(["arcs", "chains", "bombs", "walls", "lights"]), string.Join(" ", description.Extras));
    }

    private static void FindSongs(Workshop workshop, string song)
    {
        workshop.Importer.Rescan();
        workshop.WorkUntil(() => !workshop.Importer.IsSearching, "the search");
        SongEntry? entry = workshop.Importer.Find(song);
        Require(entry != null, $"{song} is missing");
        Require(entry!.Title == "Übung" && entry.Artist == "Jörg", $"{entry.Artist} - {entry.Title}");
    }

    private static void MakeLevel(Workshop workshop, string song)
    {
        workshop.Importer.ImportNow(song);
        workshop.WorkUntil(() => !workshop.Importer.IsGenerating(song), "the level");
        SongEntry entry = workshop.Importer.Find(song)!;
        Require(entry.State == SongState.Ready, $"{entry.State}: {entry.Failure}");
        Require(File.Exists(Path.Combine(entry.LevelFolder, "Info.dat")), $"no level in {entry.LevelFolder}");
        Require(!Directory.Exists(workshop.Folders.Temporary), "the temporary files stayed");
        Console.WriteLine($"       {SongTexts.Ready(workshop.Importer.SummaryOf(entry)!)}");
    }

    private static void PauseForALevel(Workshop workshop, string song)
    {
        Importer importer = workshop.Importer;
        importer.SetSettings(importer.Settings.WithDifficulty("Hard"));
        importer.ImportNow(song);
        workshop.WorkUntil(() => importer.ProgressOf(song)?.Fraction > 0.1, "the beginning");
        var stopwatch = Stopwatch.StartNew();
        importer.Pause();
        workshop.WorkUntil(() => importer.ProgressOf(song) == null, "the end");
        Console.WriteLine($"       stopped after {stopwatch.ElapsedMilliseconds} ms");
        Require(importer.Find(song)!.State == SongState.Waiting, "the song does not wait");
        importer.Resume();
        workshop.WorkUntil(() => importer.Find(song)!.State == SongState.Ready, "the level after the pause");
    }

    private static void TakeSong(Workshop workshop, string song)
    {
        string taken = "";
        string failure = "";
        workshop.Taker.Requested += name => taken = name;
        workshop.Taker.Failed += message => failure = message;
        workshop.Taker.Take(workshop.Importer.Find(song)!.LevelFolder);
        workshop.WorkUntil(() => taken.Length + failure.Length > 0, "the song");
        Require(failure.Length == 0, failure);
        workshop.WorkUntil(() => !workshop.Importer.IsGenerating(taken), "the taken song's level");
        Require(workshop.Importer.Find(taken)!.State == SongState.Ready, "no level of the taken song");
    }

    private static void FindCover(Workshop workshop, string song)
    {
        workshop.Covers.CoverOf(song);
        workshop.WorkUntil(() => workshop.Covers.CoverOf(song) != workshop.Folders.DefaultCover, "the cover");
        Require(File.Exists(workshop.Covers.CoverOf(song)), "the cover's file is missing");
    }

    private static void PlayPreview(Workshop workshop, string song)
    {
        PreviewSound? sound = null;
        workshop.Preview.Loaded += loaded => sound = loaded;
        workshop.Preview.Load(song);
        workshop.WorkUntil(() => sound != null, "the preview");
        double seconds = (double)sound!.Samples.Length / PreviewLoader.ChannelCount / sound.SampleRate;
        Require(seconds is > 15 and < 25, $"{seconds} seconds");
    }

    private static void RefuseUnknownJobs()
    {
        try
        {
            NativeJob.Start("nonsense", []);
        }
        catch (AutoChartException problem)
        {
            Require(problem.Message == "There is no job called nonsense.", problem.Message);
            return;
        }
        throw new InvalidOperationException("the job started");
    }

    private static void ListManySongs(ModFolders folders)
    {
        LevelSettings settings = new("Normal", null, [], "");
        Newtonsoft.Json.Linq.JObject request = settings.ToRequest();
        request["levelsFolder"] = folders.Levels;
        request["journal"] = folders.Journal + ".many";
        using var queue = new NativeSongQueue(request);
        var songs = new Newtonsoft.Json.Linq.JArray(Enumerable.Range(0, 5000).Select(number => $@"C:\Music\Somebody - Song {number}.mp3"));
        foreach (int round in new[] { 1, 2 })
        {
            var stopwatch = Stopwatch.StartNew();
            QueueContent content = queue.SetSongs(songs);
            Console.WriteLine($"       round {round}: {content.Songs.Count} songs in {stopwatch.ElapsedMilliseconds} ms");
        }
        var showing = Stopwatch.StartNew();
        queue.Show();
        Console.WriteLine($"       shown in {showing.ElapsedMilliseconds} ms");
    }
}
