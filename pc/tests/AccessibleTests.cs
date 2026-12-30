using System;
using AutoChart.Logic;
using Xunit;

namespace AutoChart.Tests;

public sealed class AccessibleTests : IDisposable
{
    private readonly TemporaryFolder folder = new();
    private readonly SettingsFile settings;
    private readonly AccessibleRuns runs;

    public AccessibleTests()
    {
        settings = new SettingsFile(folder.ModFolders().Settings);
        runs = new AccessibleRuns(settings);
    }

    public void Dispose()
    {
        folder.Dispose();
    }

    [Theory]
    [InlineData("")]
    [InlineData("left")]
    [InlineData("right seated")]
    [InlineData("left seated standing")]
    public void TheWordsDescribeTheOptions(string words)
    {
        Assert.Equal(words, AccessibleOptions.Parse(words).ToString());
        Assert.Equal(words.Length > 0, AccessibleOptions.Parse(words).ChangeLevels);
    }

    [Fact]
    public void KeepsTheChoice()
    {
        int changeCount = 0;
        runs.Changed += () => changeCount++;
        runs.Choose(runs.Options.WithHands(PlayingHands.Left).WithSeated(true));
        runs.Choose(runs.Options);
        Assert.Equal(1, changeCount);
        Assert.Equal("left seated", new AccessibleRuns(settings).Options.ToString());
    }

    [Fact]
    public void ARunKeepsWhatItBeganWith()
    {
        runs.Choose(runs.Options.WithSeated(true));
        runs.Begin(false);
        runs.Choose(default);
        Assert.True(runs.IsRunChanged);
        runs.Begin(false);
        Assert.False(runs.IsRunChanged);
    }

    [Fact]
    public void ALevelForOneSaberIsNotMadeOneHanded()
    {
        runs.Choose(runs.Options.WithHands(PlayingHands.Right));
        runs.Begin(true);
        Assert.False(runs.IsRunChanged);
    }

    [Fact]
    public void MatchesAgainstOthersStayAsTheyAre()
    {
        runs.Choose(runs.Options.WithSeated(true));
        runs.BeginUnchanged();
        Assert.False(runs.IsRunChanged);
    }

    [Fact]
    public void ABuildForAnotherSiteHasAnotherName()
    {
        Assert.Equal("AutoChart", DescriptionWith("").ModName);
        GeneratorDescription test = DescriptionWith("Local ");
        Assert.Equal("AutoChart TEST", test.ModName);
        Assert.True(test.IsFolderOfSite("Local Community a v1"));
        Assert.False(test.IsFolderOfSite("Community a v1"));
    }

    private static GeneratorDescription DescriptionWith(string siteFolderPrefix)
    {
        return GeneratorDescription.Parse(
            $$"""{"difficulties":[],"densities":[],"stages":[],"extras":[],"site":"site","siteFolderPrefix":"{{siteFolderPrefix}}"}""");
    }
}
