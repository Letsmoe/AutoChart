using System;
using AutoChart.Game;
using AutoChart.Logic;
using BeatSaberMarkupLanguage.Attributes;
using BeatSaberMarkupLanguage.Components;
using BeatSaberMarkupLanguage.Components.Settings;
using BeatSaberMarkupLanguage.GameplaySetup;
using HMUI;
using TMPro;
using UnityEngine;
using UnityEngine.UI;
using Zenject;

namespace AutoChart.Menu;

// The choice of one hand, sitting and not crouching. It is shown in two places, which follow each other.
internal sealed class AccessibilityPanel : IDisposable
{
    private const float HeadingFontSize = 5.5f;
    private const float HandFontSize = 3.8f;
    private const float SignFontSize = 3.4f;
    private const float HandDistance = 21;
    // Between the edges of a switch's row and what is in it.
    private const float RowMargin = 4;

    private static readonly Box HeadingBox = new(0, 17, 62, 8);
    private static readonly Box FirstHandBox = new(-21, 6.5f, 20, 9);
    private static readonly Box SeatedBox = new(0, -4, 62, 9);
    private static readonly Box CrouchingBox = new(0, -14, 62, 9);
    private static readonly Box SignBox = new(0, -22, 62, 6);

    // In the order of PlayingHands.
    private static readonly string[] HandNames = ["Both hands", "Left only", "Right only"];

    private readonly AccessibleRuns runs;
    private readonly ChoiceTile[] hands = new ChoiceTile[HandNames.Length];
    private readonly ToggleSetting seated;
    private readonly ToggleSetting withoutCrouching;
    private readonly TextMeshProUGUI sign;

    public AccessibilityPanel(Transform root, AccessibleRuns runs)
    {
        this.runs = runs;
        Widgets.AddText(root, HeadingFontSize, HeadingBox, Palette.Active, "Play your way");
        for (int choice = 0; choice < HandNames.Length; choice++)
        {
            AddHand(root, choice);
        }
        seated = AddSwitch(root, "Seated", SeatedBox, runs.Options.IsSeated, isOn => runs.Choose(runs.Options.WithSeated(isOn)));
        withoutCrouching = AddSwitch(root, "No crouching", CrouchingBox, runs.Options.IsWithoutCrouching,
            isOn => runs.Choose(runs.Options.WithoutAnyCrouching(isOn)));
        sign = Widgets.AddText(root, SignFontSize, SignBox, Palette.Pink, "Runs with these don't count");
        runs.Changed += Show;
        Show();
    }

    // The rounded panel that fits it.
    public static Box Background { get; } = new(0, -1.5f, 70, 50);

    public void Dispose()
    {
        runs.Changed -= Show;
    }

    private static ToggleSetting AddSwitch(Transform root, string name, Box box, bool isOn, Action<bool> onChange)
    {
        ChoiceTile.AddSurface(root, box);
        return Widgets.AddToggle(root, name, isOn, box.NarrowedBy(2 * RowMargin), onChange);
    }

    private void AddHand(Transform root, int choice)
    {
        Box box = FirstHandBox.MovedBy(choice * HandDistance, 0);
        hands[choice] = new ChoiceTile(root, HandNames[choice], HandFontSize, box,
            () => runs.Choose(runs.Options.WithHands((PlayingHands)choice)));
    }

    private void Show()
    {
        for (int choice = 0; choice < HandNames.Length; choice++)
        {
            hands[choice].SetChosen(runs.Options.Hands == (PlayingHands)choice);
        }
        seated.Value = runs.Options.IsSeated;
        withoutCrouching.Value = runs.Options.IsWithoutCrouching;
        sign.gameObject.SetActive(runs.Options.ChangeLevels);
    }
}

// The same choice in the level setup beside the game's lists.
internal sealed class AccessibilityTab : IInitializable, IDisposable
{
    private readonly GameplaySetup setup;
    private readonly AccessibleRuns runs;
    private readonly string name;
    private AccessibilityPanel? panel;

    public AccessibilityTab(GameplaySetup setup, ModServices services)
    {
        this.setup = setup;
        runs = services.Accessible;
        name = services.Description.ModName;
    }

    [UIObject("content")]
    private GameObject Content { get; set; } = null!;

    public void Initialize()
    {
        setup.AddTab(name,"AutoChart.accessibility-tab.bsml", this);
    }

    public void Dispose()
    {
        setup.RemoveTab(name);
        panel?.Dispose();
    }

    // The game's setup may be built more than once.
    [UIAction("#post-parse")]
    private void Build()
    {
        panel?.Dispose();
        GameObject part = Widgets.AddPart(Content.transform, "Accessibility");
        part.AddComponent<LayoutElement>().ignoreLayout = true;
        panel = new AccessibilityPanel(part.transform, runs);
    }
}
