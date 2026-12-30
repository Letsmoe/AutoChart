using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Game;
using BeatSaberMarkupLanguage.Components;
using HMUI;
using TMPro;
using UnityEngine;

namespace AutoChart.Menu;

// The buttons at the top of the card of a site's level.
internal static class LevelCardLayout
{
    public const float SmallFontSize = 3.2f;

    public static readonly Box Race = new(14, 26.5f, 18, 7);
    public static readonly Box Opponent = new(14, 20.5f, 20, 7);
    public static readonly Box Corner = new(60, 26.5f, 18, 7);
    public static readonly Box BelowCorner = new(60, 18.5f, 18, 7);
}

// The top of the card of something that holds levels, such as a friend, the weekly challenge or a playlist.
internal sealed class CardHeader
{
    private const float TitleFontSize = 5;

    private static readonly Box ImageBox = new(13, 23.5f, 14, 14);
    private static readonly Box TitleBox = new(45.5f, 27.5f, 45, 8);
    private static readonly Box SubtitleBox = new(45.5f, 22, 45, 6);
    private static readonly Box DetailBox = new(45.5f, 17.8f, 45, 6);

    private readonly ImageView image;
    private readonly TextMeshProUGUI title;
    private readonly TextMeshProUGUI subtitle;
    private readonly TextMeshProUGUI detail;

    public CardHeader(Transform root, Sprite sprite)
    {
        image = Widgets.AddImage(root, sprite, ImageBox, Palette.Active);
        title = AddLine(root, TitleFontSize, TitleBox, Palette.Active);
        subtitle = AddLine(root, CardLayout.ArtistFontSize, SubtitleBox, Palette.Cyan);
        detail = AddLine(root, LevelCardLayout.SmallFontSize, DetailBox, Palette.Muted);
    }

    public void Show(Sprite sprite, string titleText, string subtitleText, string detailText)
    {
        image.sprite = sprite;
        title.text = titleText;
        subtitle.text = subtitleText;
        detail.text = detailText;
    }

    private static TextMeshProUGUI AddLine(Transform root, float fontSize, Box box, Color color)
    {
        TextMeshProUGUI line = Widgets.AddText(root, fontSize, box, color);
        line.alignment = TextAlignmentOptions.Left;
        return line;
    }
}

internal readonly record struct CardRow
{
    public CardRow(string title, string detail, string cover)
    {
        Title = title;
        Detail = detail;
        Cover = cover;
    }

    public string Title { get; }

    public string Detail { get; }

    public string Cover { get; }
}

// The levels that such a card holds, below its header.
internal sealed class CardList
{
    private const float ArrowSize = 5;

    private static readonly Box ListBox = new(37, -8, 64, 44);

    private readonly SpriteCache sprites;
    private readonly PagedList list;
    private string shownOwner = "";
    private IReadOnlyList<CardRow> shownRows = Array.Empty<CardRow>();

    public CardList(Transform root, SpriteCache sprites, Action<int> onPressed)
    {
        this.sprites = sprites;
        list = new PagedList(root, ListBox, ArrowSize, onPressed);
        list.SetRows(new LazyRows(() => shownRows.Count, RowAt));
    }

    // Scrolls to the top for another owner only. Has to be visible already.
    public void Show(string owner, IReadOnlyList<CardRow> rows)
    {
        bool isSameOwner = owner == shownOwner;
        bool hasChanged = !rows.SequenceEqual(shownRows);
        shownOwner = owner;
        shownRows = rows;
        if (!isSameOwner)
        {
            list.Table.ReloadData();
        }
        else if (hasChanged)
        {
            list.Table.ReloadDataKeepingPosition();
        }
        // A pressed row opens another card and is not selected on the way back.
        list.Table.ClearSelection();
    }

    private CustomListTableData.CustomCellInfo RowAt(int number)
    {
        CardRow row = shownRows[number];
        return new CustomListTableData.CustomCellInfo(row.Title, row.Detail, sprites.Load(row.Cover));
    }
}
