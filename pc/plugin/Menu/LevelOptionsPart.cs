using System;
using System.Collections.Generic;
using System.Globalization;
using AutoChart.Game;
using AutoChart.Logic;
using TMPro;
using UnityEngine;

namespace AutoChart.Menu;

// What levels are made with.
internal sealed class LevelOptionsPart
{
    private const float HeadingFontSize = 5;
    private const float StageFontSize = 4;
    private const float ColumnDistance = 44;
    private const float RowDistance = 7;
    private const string FittingStage = "Fits the song";

    private static readonly Box HeadingBox = new(0, -6, 80, 7);
    private static readonly Box FirstSwitchBox = new(-22, -13, 40, 7);
    private static readonly Box StageLabelBox = new(-33, -36, 16, 8);
    private static readonly Box PreviousStageBox = new(-18, -36, 10, 8);
    private static readonly Box StageBox = new(5, -36, 34, 8);
    private static readonly Box NextStageBox = new(30, -36, 10, 8);

    private readonly Importer importer;
    private readonly GeneratorDescription description;
    private readonly Action onChange;
    private readonly TextMeshProUGUI stageText;

    public LevelOptionsPart(Transform root, ModServices services, Action onChange)
    {
        importer = services.Importer;
        description = services.Description;
        this.onChange = onChange;
        Widgets.AddText(root, HeadingFontSize, HeadingBox, Palette.Active, "Levels you generate");
        for (int index = 0; index < description.Extras.Count; index++)
        {
            AddSwitch(root, description.Extras[index], index);
        }
        TextMeshProUGUI label = Widgets.AddText(root, StageFontSize, StageLabelBox, Palette.Active, "Stage");
        label.alignment = TextAlignmentOptions.Left;
        Widgets.AddSmallButton(root, "<", PreviousStageBox, () => ChangeStage(-1));
        stageText = Widgets.AddText(root, StageFontSize, StageBox, Palette.Active);
        Widgets.AddSmallButton(root, ">", NextStageBox, () => ChangeStage(1));
        ShowStage();
    }

    private static string Capitalized(string name)
    {
        return CultureInfo.InvariantCulture.TextInfo.ToTitleCase(name);
    }

    // Two beside each other.
    private void AddSwitch(Transform root, string extra, int index)
    {
        int column = index % 2;
        int row = index / 2;
        Box box = FirstSwitchBox.MovedBy(column * ColumnDistance, -row * RowDistance);
        Widgets.AddToggle(root, Capitalized(extra), importer.Settings.Has(extra), box,
            isOn => Change(importer.Settings.WithExtra(extra, isOn)));
    }

    private void Change(LevelSettings settings)
    {
        onChange();
        importer.SetSettings(settings);
    }

    // The automatic choice comes before the first stage.
    private void ChangeStage(int step)
    {
        var choices = new List<string> { "" };
        choices.AddRange(description.Stages);
        int choice = Math.Max(0, choices.IndexOf(importer.Settings.Stage));
        int next = (choice + step + choices.Count) % choices.Count;
        Change(importer.Settings.WithStage(choices[next]));
        ShowStage();
    }

    private void ShowStage()
    {
        stageText.text = importer.Settings.Stage;
        if (importer.Settings.Stage.Length == 0)
        {
            stageText.text = FittingStage;
        }
    }
}
