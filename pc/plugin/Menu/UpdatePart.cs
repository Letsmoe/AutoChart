using System;
using AutoChart.Logic;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace AutoChart.Menu;

// The card that offers a newer version of the mod. Hidden while there is none.
internal sealed class UpdatePart : IDisposable
{
    private const float TitleFontSize = 4.2f;
    private const float DetailFontSize = 3.2f;

    private static readonly Box CardBox = new(0, 32, 70, 15);
    private static readonly Box TitleBox = new(-10, 35, 44, 6);
    private static readonly Box DetailBox = new(-10, 29, 44, 6);
    private static readonly Box ButtonBox = new(23, 32, 20, 8);

    private readonly ModUpdates updates;
    private readonly GameObject card;
    private readonly TextMeshProUGUI title;
    private readonly TextMeshProUGUI detail;
    private readonly Button button;

    public UpdatePart(Transform root, ModUpdates updates)
    {
        this.updates = updates;
        card = Widgets.AddPart(root, "Update");
        Widgets.AddBackground(card.transform, CardBox);
        title = AddLine(TitleFontSize, TitleBox, Palette.Cyan);
        detail = AddLine(DetailFontSize, DetailBox, Palette.Muted);
        button = Widgets.AddSmallButton(card.transform, "Update", ButtonBox, Press);
        updates.Changed += Show;
        Show();
    }

    public void Dispose()
    {
        updates.Changed -= Show;
    }

    public void ShowProgress()
    {
        if (updates.State == UpdateState.Installing)
        {
            detail.text = updates.Detail;
        }
    }

    private TextMeshProUGUI AddLine(float fontSize, Box box, Color color)
    {
        TextMeshProUGUI line = Widgets.AddText(card.transform, fontSize, box, color);
        line.alignment = TextAlignmentOptions.Left;
        return line;
    }

    private void Press()
    {
        if (updates.State == UpdateState.Ready)
        {
            Application.Quit();
            return;
        }
        updates.Install();
    }

    private void Show()
    {
        card.SetActive(updates.State != UpdateState.Nothing);
        title.text = updates.Title;
        detail.text = updates.Detail;
        button.gameObject.SetActive(updates.Action.Length > 0);
        Widgets.LabelOf(button).text = updates.Action;
    }
}
