using System;
using AutoChart.Menu;
using AutoChart.Native;
using TMPro;
using UnityEngine;
using Object = UnityEngine.Object;

namespace AutoChart.Plays;

// The name of the raced player and the difference in score. Writes new numbers without allocating.
internal sealed class GhostLabel : IDisposable
{
    private const float Scale = 0.018f;
    private const float NameFontSize = 10;
    private const float DifferenceFontSize = 20;
    private const int MostCharacters = 16;

    // Metres, from where the player stands: above the notes, which come from below it.
    private static readonly Vector3 Position = new(0, 3.4f, 7);
    private static readonly Box NameBox = new(0, 12, 120, 24);
    private static readonly Box DifferenceBox = new(0, -8, 120, 44);

    private readonly Transform canvas;
    private readonly TextMeshProUGUI differenceText;
    private readonly char[] characters = new char[MostCharacters];
    private int? shown;

    public GhostLabel(string playerName, Transform level)
    {
        canvas = WorldCanvas.Create("AutoChartGhostLabel", level, Scale);
        canvas.SetPositionAndRotation(Position, Quaternion.identity);
        Widgets.AddText(canvas, NameFontSize, NameBox, Palette.Muted, playerName);
        differenceText = Widgets.AddText(canvas, DifferenceFontSize, DifferenceBox, Palette.Active);
    }

    public void Show(int ahead)
    {
        if (ahead == shown)
        {
            return;
        }
        shown = ahead;
        differenceText.SetCharArray(characters, 0, NativeGhost.WriteDifference(ahead, characters));
        differenceText.color = ColorOf(ahead);
    }

    public void Dispose()
    {
        if (canvas != null)
        {
            Object.Destroy(canvas.gameObject);
        }
    }

    private static Color ColorOf(int ahead)
    {
        if (ahead > 0)
        {
            return Palette.Cyan;
        }
        if (ahead < 0)
        {
            return Palette.Pink;
        }
        return Palette.Active;
    }
}
