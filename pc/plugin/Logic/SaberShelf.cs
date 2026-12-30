using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public enum SaberSource
{
    // Beat Saber's own.
    Game,
    // The one the level recommends, else the game's.
    Level,
    // AutoChart's designs.
    Own,
    Site,
}

public sealed class SaberChoice
{
    public static readonly SaberChoice Game = new(SaberSource.Game, "");
    public static readonly SaberChoice Level = new(SaberSource.Level, "");

    public SaberChoice(SaberSource source, string id)
    {
        Source = source;
        Id = id;
    }

    public SaberSource Source { get; }

    // Empty for the game's and the level's.
    public string Id { get; }

    public string Key => Source + " " + Id;

    public JObject ToContent()
    {
        return new JObject { ["source"] = Source.ToString(), ["id"] = Id };
    }

    public bool IsSame(SaberChoice other)
    {
        return Key == other.Key;
    }
}

// Red, green and blue from 0 to 1.
public readonly struct SaberColor
{
    public SaberColor(float red, float green, float blue)
    {
        Red = red;
        Green = green;
        Blue = blue;
    }

    public float Red { get; }

    public float Green { get; }

    public float Blue { get; }

    public static SaberColor Read(JToken content)
    {
        return new SaberColor(content[0]!.Value<float>(), content[1]!.Value<float>(), content[2]!.Value<float>());
    }

    public JArray ToContent()
    {
        return new JArray(Red, Green, Blue);
    }
}

public sealed class SaberColors
{
    public SaberColors(SaberColor left, SaberColor right)
    {
        Left = left;
        Right = right;
    }

    public SaberColor Left { get; }

    public SaberColor Right { get; }

    public static SaberColors Read(JToken content)
    {
        return new SaberColors(SaberColor.Read(content["left"]!), SaberColor.Read(content["right"]!));
    }

    public JObject ToContent()
    {
        return new JObject { ["left"] = Left.ToContent(), ["right"] = Right.ToContent() };
    }
}

// A saber the player can take, with who made it or what it is.
public sealed class ShelfSaber
{
    public ShelfSaber(SaberChoice choice, string title, string about)
    {
        Choice = choice;
        Title = title;
        About = about;
    }

    public SaberChoice Choice { get; }

    public string Title { get; }

    public string About { get; }
}

// The sabers in a folder and the player's choice.
public sealed class ShelfContent
{
    private ShelfContent(JObject content)
    {
        Own = content["own"]!.Select(entry => SaberIn(entry, SaberSource.Own, JsonText.TextOf(entry["description"]))).ToList();
        Installed = content["installed"]!
            .Select(entry => SaberIn(entry, SaberSource.Site, "By " + JsonText.TextOf(entry["maker"]))).ToList();
        JToken choice = content["saber"]!;
        var source = (SaberSource)System.Enum.Parse(typeof(SaberSource), JsonText.TextOf(choice["source"]));
        Choice = new SaberChoice(source, JsonText.TextOf(choice["id"]));
        OwnColors = SaberColors.Read(content["ownColors"]!);
        UsualColors = SaberColors.Read(content["usualColors"]!);
        if (content["colors"] != null)
        {
            Colors = SaberColors.Read(content["colors"]!);
        }
    }

    // AutoChart's designs.
    public IReadOnlyList<ShelfSaber> Own { get; }

    // Those from the site.
    public IReadOnlyList<ShelfSaber> Installed { get; }

    public SaberChoice Choice { get; }

    // Null while the sabers have the level's colours.
    public SaberColors? Colors { get; }

    // The ones to begin with.
    public SaberColors OwnColors { get; }

    // What the sabers have in most levels.
    public SaberColors UsualColors { get; }

    public static ShelfContent Read(string text)
    {
        return new ShelfContent(JsonText.Parse(text));
    }

    private static ShelfSaber SaberIn(JToken entry, SaberSource source, string about)
    {
        return new ShelfSaber(new SaberChoice(source, JsonText.TextOf(entry["id"])), JsonText.TextOf(entry["title"]), about);
    }
}

public interface ISaberShelf
{
    // Takes the commands of autochart_shelf_send. Throws AutoChartException.
    ShelfContent Send(JObject command);
}
