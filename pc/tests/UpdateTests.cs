using System;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

public sealed class UpdateTests : IDisposable
{
    private readonly TemporaryFolder folder = new();
    private readonly FakeGenerator generator = new();
    private readonly FakeComputer computer = new();
    private readonly ModUpdates updates;

    public UpdateTests()
    {
        updates = new ModUpdates(generator, computer, folder.ModFolders(), "1.47.0");
    }

    public void Dispose()
    {
        folder.Dispose();
    }

    [Fact]
    public void AnUpdateIsInstalledWhenThePlayerWantsIt()
    {
        Offer();
        Assert.Equal(UpdateState.Available, updates.State);
        Assert.Equal(("AutoChart 0.3.0 is out", "New stages", "Update"), (updates.Title, updates.Detail, updates.Action));
        Assert.Equal(0, generator.Count("updateInstall"));
        updates.Install();
        Assert.Equal("25 %", updates.Detail);
        Assert.EndsWith("Pending", generator.Last("updateInstall").Request.Value<string>("pendingFolder"));
        generator.Last("updateInstall").Succeed([]);
        updates.Tick();
        Assert.Equal(UpdateState.Ready, updates.State);
        updates.Install();
        updates.Tick();
        Assert.Equal(1, generator.Count("updateInstall"));
        Assert.Equal(1, generator.Count("updateLook"));
    }

    [Fact]
    public void WithoutANewerVersionThereIsNothing()
    {
        updates.Tick();
        generator.Last("updateLook").Succeed([]);
        updates.Tick();
        updates.Tick();
        Assert.Equal(UpdateState.Nothing, updates.State);
        Assert.Equal(1, generator.Count("updateLook"));
    }

    [Fact]
    public void AFailedQuestionIsAskedAgainLater()
    {
        updates.Tick();
        generator.Last("updateLook").Fail("No connection");
        updates.Tick();
        updates.Tick();
        Assert.Equal(1, generator.Count("updateLook"));
        computer.Seconds += ModUpdates.RetrySeconds;
        updates.Tick();
        Assert.Equal(2, generator.Count("updateLook"));
    }

    [Fact]
    public void ALevelInterruptsTheDownload()
    {
        Offer();
        updates.Install();
        updates.Pause();
        Assert.True(generator.Last("updateInstall").IsCancelRequested);
        generator.Last("updateInstall").EndCancelled();
        updates.Tick();
        Assert.Equal(UpdateState.Available, updates.State);
    }

    [Fact]
    public void AFailedInstallationCanBeTriedAgain()
    {
        Offer();
        updates.Install();
        generator.Last("updateInstall").Fail("The download is damaged. Try again");
        updates.Tick();
        Assert.Equal(("The download is damaged. Try again", "Try again"), (updates.Detail, updates.Action));
        updates.Install();
        Assert.Equal(2, generator.Count("updateInstall"));
    }

    [Fact]
    public void AVersionThatNeedsOtherModsIsOnlyNamed()
    {
        Offer(true);
        Assert.Equal("", updates.Action);
        updates.Install();
        Assert.Equal(0, generator.Count("updateInstall"));
    }

    private void Offer(bool needsOtherMods = false)
    {
        updates.Tick();
        var update = new JObject { ["version"] = "0.3.0", ["notes"] = "New stages", ["needsOtherMods"] = needsOtherMods };
        generator.Last("updateLook").Succeed(new JObject { ["update"] = update });
        updates.Tick();
    }
}
