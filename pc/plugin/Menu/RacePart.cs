using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Game;
using AutoChart.Logic;
using TMPro;
using UnityEngine;

namespace AutoChart.Menu;

// Takes the place of a site level's card to choose whom to race.
internal sealed class RacePart
{
    private const float TitleFontSize = 5;
    private const float RowFontSize = 3.8f;
    private const float RowDistance = 7.2f;
    private const int RowsPerPage = 6;
    // Between the edge of a row and its texts, and how much of it the accuracy takes.
    private const float RowMargin = 4;
    private const float AccuracyWidth = 18;

    private static readonly Box TitleBox = new(37, 26.5f, 62, 9);
    private static readonly Box StateBox = new(37, 20.4f, 62, 6);
    private static readonly Box FirstRowBox = new(37, 14.2f, 62, 6.6f);
    private static readonly Box BackBox = new(14.5f, -33.5f, 17, 7);
    private static readonly Box DareBox = new(37, -33.5f, 25, 7);
    private static readonly Box MoreBox = new(59.5f, -33.5f, 17, 7);

    private readonly GhostRace race;
    private readonly Action onClose;
    private readonly Row[] rows = new Row[RowsPerPage];
    private readonly GameObject part;
    private readonly GameObject morePart;
    private readonly GameObject dareButtonPart;
    private readonly TextMeshProUGUI titleText;
    private readonly TextMeshProUGUI stateText;
    private readonly DarePart dare;

    private CommunityLevel? level;
    private string difficulty = "";
    private int page;
    // Whether the link's part takes the place of the list.
    private bool isDaring;

    public RacePart(Transform root, ModServices services, Action onClose)
    {
        race = services.Race;
        this.onClose = onClose;
        part = Widgets.AddPart(root, "Race");
        Transform content = part.transform;
        titleText = Widgets.AddText(content, TitleFontSize, TitleBox, Palette.Active);
        stateText = Widgets.AddText(content, CardLayout.StatusFontSize, StateBox, Palette.Muted);
        for (int number = 0; number < RowsPerPage; number++)
        {
            rows[number] = AddRow(content, number);
        }
        Widgets.AddSmallButton(content, "Back", BackBox, onClose);
        dareButtonPart = Widgets.AddPart(content, "DareButton");
        Widgets.AddSmallButton(dareButtonPart.transform, "Dare a friend", DareBox, OpenDare);
        morePart = Widgets.AddPart(content, "More");
        Widgets.AddSmallButton(morePart.transform, "More", MoreBox, ShowNextPage);
        dare = new DarePart(root, services, CloseDare);
        SetShown(false);
    }

    private RaceOpponent? Chosen => race.OpponentOn(level!.Hash, difficulty);

    public void Detach()
    {
        dare.Detach();
    }

    // Asks the site whom the player may race.
    public void Open(CommunityLevel raced, string racedDifficulty)
    {
        level = raced;
        difficulty = racedDifficulty;
        page = 0;
        isDaring = false;
        race.LoadChoices(raced, racedDifficulty);
    }

    public void SetShown(bool isShown)
    {
        if (!isShown)
        {
            isDaring = false;
        }
        part.SetActive(isShown && !isDaring);
        dare.SetShown(isShown && isDaring);
    }

    public void Show()
    {
        List<Entry> entries = Entries();
        if (page * RowsPerPage >= entries.Count)
        {
            page = 0;
        }
        titleText.text = "Race on " + SongTexts.DifficultyLabel(difficulty);
        stateText.text = StateText(entries.Count == 0);
        morePart.SetActive(entries.Count > RowsPerPage);
        dareButtonPart.SetActive(race.Choices?.Own != null);
        for (int number = 0; number < RowsPerPage; number++)
        {
            ShowRow(rows[number], entries.ElementAtOrDefault((page * RowsPerPage) + number));
        }
    }

    private Row AddRow(Transform root, int number)
    {
        Box box = FirstRowBox.MovedBy(0, -RowDistance * number);
        var tile = new ChoiceTile(root, "", RowFontSize, box, () => ChooseRow(number));
        tile.Label.alignment = TextAlignmentOptions.Left;
        tile.Label.overflowMode = TextOverflowModes.Ellipsis;
        tile.Label.margin = new Vector4(RowMargin, 0, RowMargin + AccuracyWidth, 0);
        TextMeshProUGUI accuracy = Widgets.AddText(root, RowFontSize, box.NarrowedBy(2 * RowMargin), Palette.Active);
        accuracy.alignment = TextAlignmentOptions.Right;
        return new Row(tile, accuracy);
    }

    private List<Entry> Entries()
    {
        var entries = new List<Entry>();
        if (race.Choices != null)
        {
            entries.AddRange(race.Choices.Listed().Select(listed => new Entry(listed.Name, listed.Opponent)));
        }
        if (entries.Count > 0 || Chosen != null)
        {
            entries.Insert(0, new Entry("Nobody", null));
        }
        return entries;
    }

    private string StateText(bool isEmpty)
    {
        if (race.Failure.Length > 0)
        {
            return race.Failure;
        }
        if (race.Choices == null)
        {
            return "Loading";
        }
        if (isEmpty)
        {
            return "Nobody has a score here yet";
        }
        return "";
    }

    private void ShowRow(Row row, Entry? entry)
    {
        row.Tile.SetShown(entry != null);
        row.Accuracy.gameObject.SetActive(entry != null);
        if (entry == null)
        {
            return;
        }
        row.Tile.SetChosen(Chosen?.PlayId == entry.Opponent?.PlayId);
        row.Tile.Label.text = entry.Name;
        row.Accuracy.text = "";
        if (entry.Opponent != null)
        {
            row.Accuracy.text = entry.Opponent.AccuracyText;
        }
    }

    private void ChooseRow(int number)
    {
        Entry? entry = Entries().ElementAtOrDefault((page * RowsPerPage) + number);
        if (entry == null)
        {
            return;
        }
        if (entry.Opponent == null)
        {
            race.SwitchOff();
        }
        else
        {
            race.Choose(level!, difficulty, entry.Opponent);
        }
        onClose();
    }

    private void ShowNextPage()
    {
        page++;
        Show();
    }

    private void OpenDare()
    {
        RaceOpponent? own = race.Choices?.Own;
        if (own == null)
        {
            return;
        }
        isDaring = true;
        dare.Open(own.PlayId);
        SetShown(true);
    }

    private void CloseDare()
    {
        isDaring = false;
        SetShown(true);
    }

    private sealed class Row
    {
        public Row(ChoiceTile tile, TextMeshProUGUI accuracy)
        {
            Tile = tile;
            Accuracy = accuracy;
        }

        public ChoiceTile Tile { get; }

        public TextMeshProUGUI Accuracy { get; }
    }

    private sealed class Entry
    {
        public Entry(string name, RaceOpponent? opponent)
        {
            Name = name;
            Opponent = opponent;
        }

        public string Name { get; }

        // Null for racing nobody.
        public RaceOpponent? Opponent { get; }
    }
}

// Makes a link with which others can race the player's best run.
internal sealed class DarePart
{
    private const float AddressFontSize = 4;

    private static readonly Box HeadingBox = new(37, 27, 62, 9);
    private static readonly Box FirstLineBox = new(37, 18, 64, 7);
    private static readonly Box SecondLineBox = new(37, 13, 64, 7);
    private static readonly Box ThirdLineBox = new(37, 8, 64, 7);
    private static readonly Box AddressBox = new(37, -5, 66, 9);
    private static readonly Box MakeBox = new(37, -16, 28, 8);

    private readonly ScoreDares dares;
    private readonly GameObject part;
    private readonly GameObject makePart;
    private readonly TextMeshProUGUI addressText;
    private string playId = "";

    public DarePart(Transform root, ModServices services, Action onBack)
    {
        dares = services.Dares;
        part = Widgets.AddPart(root, "Dare");
        Transform content = part.transform;
        Widgets.AddText(content, CardLayout.ArtistFontSize, HeadingBox, Palette.Active, "Dare a friend");
        AddLine(content, "Everybody with the link can see your best score", FirstLineBox);
        AddLine(content, "here and race your head and hand movements.", SecondLineBox);
        AddLine(content, $"You can switch it off on {services.Description.SiteName}.", ThirdLineBox);
        addressText = Widgets.AddText(content, AddressFontSize, AddressBox, Palette.Cyan);
        makePart = Widgets.AddPart(content, "Make");
        Widgets.AddSmallButton(makePart.transform, "Make link", MakeBox, MakeLink);
        Widgets.AddSmallButton(content, "Back", CardLayout.Cancel, onBack);
        dares.LinkChanged += Show;
    }

    public void Detach()
    {
        dares.LinkChanged -= Show;
    }

    public void SetShown(bool isShown)
    {
        part.SetActive(isShown);
    }

    public void Open(string ownPlayId)
    {
        playId = ownPlayId;
        dares.ForgetLink();
        Show();
    }

    private static void AddLine(Transform root, string text, Box box)
    {
        Widgets.AddText(root, CardLayout.StatusFontSize, box, Palette.Muted, text);
    }

    private void Show()
    {
        makePart.SetActive(dares.LinkAddress.Length == 0 && !dares.IsMakingLink);
        addressText.text = AddressLine();
    }

    private string AddressLine()
    {
        if (dares.IsMakingLink)
        {
            return "Making the link";
        }
        if (dares.LinkFailure.Length > 0)
        {
            return dares.LinkFailure;
        }
        return dares.LinkAddress;
    }

    private void MakeLink()
    {
        dares.MakeLink(playId);
        Show();
    }
}
