using System;
using System.IO;
using AutoChart.Logic;
using Xunit;

namespace AutoChart.Tests;

public sealed class SettingsTests : IDisposable
{
    internal static readonly GeneratorDescription Description = GeneratorDescription.Parse(
        """{"difficulties":["Easy","Normal","Hard"],"densities":[1.45,2.11,2.82],"stages":["The First","Origins"],"extras":["arcs","bombs","walls"]}""");

    private readonly TemporaryFolder folder = new();

    private string File => Path.Combine(folder.Path, "AutoChart", "settings.json");

    public void Dispose()
    {
        folder.Dispose();
    }

    [Fact]
    public void StartsWithNormalLevels()
    {
        var settings = new SettingsFile(File);
        LevelSettings level = settings.ReadLevelSettings(Description);
        Assert.Equal("Normal", level.Difficulty);
        Assert.Equal("", level.Without);
        Assert.Equal("", level.Stage);
        Assert.False(settings.GeneratesAllSongs);
    }

    [Fact]
    public void KeepsWhatWasChosen()
    {
        var settings = new SettingsFile(File) { MusicFolder = "/musik", GeneratesAllSongs = true };
        settings.SaveLevelSettings(settings.ReadLevelSettings(Description)
            .WithDifficulty("Hard").WithExtra("walls", false).WithExtra("bombs", false).WithStage("Origins"));
        Assert.Null(new SettingsFile(File).ReadLevelSettings(Description).Density);

        var again = new SettingsFile(File);
        LevelSettings level = again.ReadLevelSettings(Description);
        Assert.Equal("Hard", level.Difficulty);
        Assert.Equal("bombs walls", level.Without);
        Assert.False(level.Has("walls"));
        Assert.True(level.Has("arcs"));
        Assert.Equal("Origins", level.Stage);
        Assert.Equal("/musik", again.MusicFolder);
        Assert.True(again.GeneratesAllSongs);
    }

    [Fact]
    public void EveryStepOfDensityIsKept()
    {
        var settings = new SettingsFile(File);
        for (double step = DensityScale.Least; step <= DensityScale.Most; step += DensityScale.Step)
        {
            settings.SaveLevelSettings(Description.Densities.At(settings.ReadLevelSettings(Description).WithStage("Origins"), step));
            LevelSettings level = new SettingsFile(File).ReadLevelSettings(Description);
            Assert.Equal(step, Description.Densities.StepOf(level));
            Assert.Equal("Origins", level.Stage);
        }
    }

    [Fact]
    public void ADifficultysOwnStepNeedsNoDensity()
    {
        LevelSettings level = new SettingsFile(File).ReadLevelSettings(Description);
        LevelSettings dense = Description.Densities.At(level, 8);
        Assert.Equal("Hard", dense.Difficulty);
        Assert.Equal(8, dense.ToRequest().Value<double>("density"));
        LevelSettings usual = Description.Densities.At(dense, 1.5);
        Assert.Equal("Easy", usual.Difficulty);
        Assert.Null(usual.Density);
        Assert.Null(dense.WithDifficulty("Normal").Density);
        Assert.Equal("Extreme, 8.0 notes/s", DensityScale.Text(8));
        Assert.Equal("3.5 notes/s", DensityScale.Text(3.5));
    }

    [Theory]
    [InlineData("")]
    [InlineData("{ broken")]
    [InlineData("""{"difficulty":"Impossible","density":"dense","without":"notes","stage":7,"generatesAllSongs":"yes"}""")]
    public void UnknownContentIsIgnored(string content)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(File)!);
        System.IO.File.WriteAllText(File, content);
        var settings = new SettingsFile(File);
        LevelSettings level = settings.ReadLevelSettings(Description);
        Assert.Equal("Normal", level.Difficulty);
        Assert.Equal("", level.Without);
        Assert.Equal("", level.Stage);
        Assert.False(settings.GeneratesAllSongs);
    }
}

public sealed class MusicFolderTests
{
    [Fact]
    public void WindowsHasNoLinuxHome()
    {
        Assert.Null(MusicFolder.LinuxHome(null));
        Assert.Null(MusicFolder.LinuxHome(@"C:\users\somebody"));
    }

    [Fact]
    public void ProtonFindsTheLinuxHome()
    {
        Assert.Equal(@"Z:\home\somebody", MusicFolder.LinuxHome(@"\??\unix\home\somebody"));
    }

    [Theory]
    [InlineData("", @"Z:\home\somebody\Music")]
    [InlineData("XDG_MUSIC_DIR=\"$HOME/Musik\"\n", @"Z:\home\somebody\Musik")]
    [InlineData("# XDG_MUSIC_DIR=\"$HOME/Old\"\nXDG_MUSIC_DIR=\"/mnt/music\"\n", @"Z:\mnt\music")]
    public void ReadsTheLinuxMusicFolder(string userFolders, string expected)
    {
        Assert.Equal(expected, MusicFolder.LinuxMusicFolder(@"Z:\home\somebody", userFolders));
    }
}

public sealed class FolderBrowserTests : IDisposable
{
    private readonly TemporaryFolder folder = new();

    public void Dispose()
    {
        folder.Dispose();
    }

    [Fact]
    public void ListsTheFoldersBelowTheParent()
    {
        Directory.CreateDirectory(Path.Combine(folder.Path, "Rock"));
        Directory.CreateDirectory(Path.Combine(folder.Path, "jazz"));
        Directory.CreateDirectory(Path.Combine(folder.Path, ".hidden"));
        File.WriteAllText(Path.Combine(folder.Path, "song.mp3"), "");

        var browser = new FolderBrowser();
        browser.Open(folder.Path);
        Assert.Equal([FolderBrowser.UpName, "jazz", "Rock"], [.. System.Linq.Enumerable.Select(browser.Rows, row => row.Name)]);
        browser.Open(browser.Rows[2].Path);
        Assert.Equal(Path.Combine(folder.Path, "Rock"), browser.Folder);
        browser.Open(browser.Rows[0].Path);
        Assert.Equal(folder.Path, browser.Folder);
    }

    [Fact]
    public void ShowsTheDrivesAboveThem()
    {
        var browser = new FolderBrowser(() => ["C:\\", "Z:\\"]);
        browser.Open("");
        Assert.Equal(2, browser.Rows.Count);
        browser.Open(Path.Combine(folder.Path, "missing"));
        Assert.Equal("", browser.Folder);
    }
}
