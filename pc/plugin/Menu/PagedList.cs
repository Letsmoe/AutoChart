using System;
using System.Collections.Generic;
using BeatSaberMarkupLanguage;
using BeatSaberMarkupLanguage.Attributes;
using BeatSaberMarkupLanguage.Components;
using BeatSaberMarkupLanguage.Parser;
using BeatSaberMarkupLanguage.Tags;
using BeatSaberMarkupLanguage.TypeHandlers;
using HMUI;
using IPA.Utilities;
using UnityEngine;
using UnityEngine.UI;

namespace AutoChart.Menu;

// A list with an arrow above and below it, which scroll it by a page.
internal sealed class PagedList
{
    private const string Content = "<bg><list id='list' expand-cell='true' select-cell='SelectRow' /></bg>";

    private static readonly PageButtonTag ArrowTag = new();

    private readonly Action<int> onSelected;

    [UIComponent("list")]
    private CustomListTableData list = null!;

    // The box holds the arrows too.
    public PagedList(Transform root, Box box, float arrowSize, Action<int> onSelected)
    {
        this.onSelected = onSelected;
        var listBox = new Box(box.Position.x, box.Position.y, box.Size.x, box.Size.y - (2 * arrowSize));
        GameObject part = Widgets.AddPart(root, "List");
        Widgets.Place(part.transform, listBox);
        BSMLParserParams parsed = BSMLParser.Instance.Parse(Content, part, this);

        float distance = (box.Size.y - arrowSize) / 2;
        Button up = AddArrow(root, "Up", ArrowBox(box, distance, arrowSize), () => parsed.EmitEvent("list#PageUp"));
        Button down = AddArrow(root, "Down", ArrowBox(box, -distance, arrowSize), () => parsed.EmitEvent("list#PageDown"));
        // The list hides them while it has nothing to scroll and greys them out at its ends.
        ScrollView scrolling = Table.scrollView;
        scrolling.SetField<ScrollView, Button>("_pageUpButton", up);
        scrolling.SetField<ScrollView, Button>("_pageDownButton", down);
    }

    public TableView Table => list.TableView;

    public void SetRows(IList<CustomListTableData.CustomCellInfo> rows)
    {
        list.Data = rows;
    }

    [UIAction("SelectRow")]
    public void SelectRow(TableView table, int row)
    {
        onSelected(row);
    }

    private static Box ArrowBox(Box box, float distance, float size)
    {
        return new Box(box.Position.x, box.Position.y + distance, size, size);
    }

    private static Button AddArrow(Transform root, string direction, Box box, Action onClick)
    {
        GameObject arrow = ArrowTag.CreateObject(root);
        PageButtonHandler.SetButtonDirection(arrow.GetComponent<PageButton>(), direction);
        // It would undo the size.
        arrow.GetComponent<ContentSizeFitter>().enabled = false;
        var button = arrow.GetComponent<Button>();
        Widgets.Place(button, box);
        button.onClick.AddListener(() => onClick());
        return button;
    }
}
