using System;
using System.IO;
using AutoChart.Logic;
using Xunit;

namespace AutoChart.Tests;

public sealed class LevelCoverTests : IDisposable
{
    private const string DefaultCover = "default.png";

    private readonly string folder = Directory.CreateTempSubdirectory("autochart-covers").FullName;
    private readonly LevelCovers covers = new(DefaultCover);

    public void Dispose()
    {
        Directory.Delete(folder, true);
    }

    [Theory]
    [InlineData("""{"_coverImageFilename": "cover.png"}""")]
    [InlineData("""{"coverImageFilename": "cover.png"}""")]
    [InlineData("""{"coverImageFilename": "../elsewhere/cover.png"}""")]
    public void FindsTheCoverInTheLevelsFolder(string information)
    {
        string cover = Path.Combine(folder, "cover.png");
        File.WriteAllText(cover, "");
        File.WriteAllText(Path.Combine(folder, "Info.dat"), information);
        Assert.Equal(cover, covers.CoverOf(folder));
    }

    [Theory]
    [InlineData("""{"_coverImageFilename": "missing.png"}""")]
    [InlineData("""{"_songName": "Song"}""")]
    [InlineData("no level")]
    public void ALevelWithoutACoverHasTheUsualOne(string information)
    {
        File.WriteAllText(Path.Combine(folder, "Info.dat"), information);
        Assert.Equal(DefaultCover, covers.CoverOf(folder));
    }

    [Fact]
    public void AMissingLevelHasTheUsualOne()
    {
        Assert.Equal(DefaultCover, covers.CoverOf(Path.Combine(folder, "gone")));
    }
}
