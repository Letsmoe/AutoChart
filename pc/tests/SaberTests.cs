using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;
using Xunit;

namespace AutoChart.Tests;

// The rules of the real shelf as far as these tests need them.
internal sealed class FakeShelf : ISaberShelf
{
    private static readonly JObject Colors = new() { ["left"] = new JArray(1, 0, 0), ["right"] = new JArray(0, 0, 1) };

    private JToken saber = SaberChoice.Game.ToContent();
    private JToken? colors;

    public List<string> Installed { get; } = [];

    public ShelfContent Send(JObject command)
    {
        if (command.Value<string>("command") == "choose")
        {
            saber = command["saber"]!;
            colors = command["colors"];
        }
        if (command.Value<string>("command") == "remove")
        {
            Installed.Remove(command.Value<string>("id")!);
        }
        var content = new JObject
        {
            ["own"] = new JArray(new JObject { ["id"] = "neon", ["title"] = "Neon", ["description"] = "Bright" }),
            ["installed"] = new JArray(Installed.Select(id =>
                new JObject { ["id"] = id, ["title"] = "Saber " + id, ["maker"] = "Somebody" })),
            ["saber"] = saber.DeepClone(),
            ["ownColors"] = Colors.DeepClone(),
            ["usualColors"] = Colors.DeepClone(),
        };
        if (colors != null)
        {
            content["colors"] = colors.DeepClone();
        }
        return ShelfContent.Read(content.ToString());
    }
}

public sealed class SaberTests : IDisposable
{
    private readonly TemporaryFolder folder = new();
    private readonly FakeGenerator generator = new();
    private readonly FakeShelf shelf = new();
    private readonly ModFolders folders;
    private readonly SaberLibrary library;

    public SaberTests()
    {
        folders = folder.ModFolders();
        library = new SaberLibrary(generator, new FakeComputer(), folders, shelf);
    }

    public void Dispose()
    {
        folder.Dispose();
    }

    [Fact]
    public void StartsWithTheGamesSaber()
    {
        List<SaberRow> rows = Rows("");
        Assert.Equal(["Beat Saber's own", "The level's choice", "Neon"], rows.Select(row => row.Title));
        Assert.True(library.Shelf.Choice.IsSame(SaberChoice.Game));
        Assert.Null(library.Shelf.Colors);
        Assert.Equal("Neon", Assert.Single(Rows("neon")).Title);
        Assert.Empty(generator.Jobs);
    }

    [Fact]
    public void KeepsTheChoiceAndItsColors()
    {
        int chosen = 0;
        library.Chosen += () => chosen++;
        library.Choose(new SaberChoice(SaberSource.Own, "neon"), new SaberColors(new SaberColor(0, 1, 0), new SaberColor(1, 1, 0)));
        Assert.Equal(1, chosen);
        Assert.Equal("neon", library.Shelf.Choice.Id);
        Assert.Equal(1, library.Shelf.Colors!.Left.Green);
        Assert.Equal(folders.Sabers, library.FolderOf(library.Shelf.Choice));
        library.Choose(library.Shelf.Choice, null);
        Assert.Null(library.Shelf.Colors);
    }

    [Fact]
    public void InstallsAndRemovesASaberOfTheSite()
    {
        SiteSaber saber = FindOnSite("s1");
        Assert.Equal("On the site - By Somebody", Detail(Rows("").Last()));
        library.Download(saber);
        Assert.Equal("Downloading - By Somebody", Detail(Rows("").Last()));
        shelf.Installed.Add("s1");
        generator.Last("saberInstall").Succeed([]);
        library.Tick();
        SaberRow row = Rows("").Last();
        Assert.Null(row.OnSite);
        library.Choose(row.Choice, null);
        Assert.Equal("In use - By Somebody", Detail(row));
        library.Remove(row.Choice);
        Assert.True(library.Shelf.Choice.IsSame(SaberChoice.Game));
        Assert.False(library.IsInstalled("s1"));
    }

    [Fact]
    public void SaysWhyADownloadFailed()
    {
        library.Download(FindOnSite("s1"));
        generator.Last("saberInstall").Fail("No connection");
        library.Tick();
        Assert.Equal("No connection", library.DownloadFailure("s1"));
        Assert.False(library.IsDownloading("s1"));
    }

    [Fact]
    public void LooksAtASaberWithoutInstallingIt()
    {
        SiteSaber saber = FindOnSite("s1");
        Assert.Equal("", library.FolderOf(saber.Choice));
        library.LoadView(saber);
        library.Tick();
        Assert.True(library.IsLoadingView("s1"));
        Assert.Equal(folders.ViewedSabers, generator.Last("saberInstall").Request.Value<string>("folder"));
        generator.Last("saberInstall").Succeed([]);
        library.Tick();
        Assert.False(library.IsLoadingView("s1"));
        Assert.Equal(folders.ViewedSabers, library.FolderOf(saber.Choice));
        Assert.False(library.IsInstalled("s1"));
    }

    private SiteSaber FindOnSite(string id)
    {
        library.OnSite.Search("");
        library.Tick();
        var saber = new JObject { ["id"] = id, ["title"] = "Saber " + id, ["maker"] = "Somebody", ["downloads"] = 3 };
        generator.Last("saberSearch").Succeed(new JObject { ["hasMore"] = false, ["sabers"] = new JArray(saber) });
        library.Tick();
        return Assert.Single(library.OnSite.Found);
    }

    private List<SaberRow> Rows(string query)
    {
        return SaberRows.Collect(library.Shelf, library.OnSite.Found, query);
    }

    private string Detail(SaberRow row)
    {
        return SaberRows.Detail(row, library.Shelf.Choice.IsSame(row.Choice), library.IsDownloading(row.Choice.Id));
    }
}
