using System;
using System.IO;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;

namespace AutoChart.Tests;

// The parts of the mod that work with an account, which this game is linked to.
internal sealed class LinkedGame : IDisposable
{
    private readonly TemporaryFolder folder = new();

    public LinkedGame(bool isLinked = true)
    {
        Folders = folder.ModFolders();
        if (isLinked)
        {
            File.WriteAllText(Folders.Account, """{"token":"key","name":"Player"}""");
        }
        Settings = new SettingsFile(Folders.Settings) { MusicFolder = "/music" };
        Importer = new Importer(Generator, new FakeQueue(), new FakeLibrary(), Computer, Folders, Settings,
            new LevelSettings("Hard", null, [], ""));
        Account = new Account(Generator, Computer, Folders, Importer, Settings);
        Community = new CommunityLibrary(Generator, Computer, Folders);
    }

    public FakeGenerator Generator { get; } = new();

    public FakeComputer Computer { get; } = new();

    public ModFolders Folders { get; }

    public SettingsFile Settings { get; }

    public Importer Importer { get; }

    public Account Account { get; }

    public CommunityLibrary Community { get; }

    public static CommunityLevel Level(string id)
    {
        return CommunityLevel.Read(SiteAnswers.Level(id));
    }

    // Ends the job of this kind that was started last.
    public void Answer(string kind, JObject answer)
    {
        Generator.Last(kind).Succeed(answer);
    }

    public void Install(CommunityLevel level)
    {
        Directory.CreateDirectory(Community.FolderOf(level));
    }

    public void Dispose()
    {
        folder.Dispose();
    }
}
