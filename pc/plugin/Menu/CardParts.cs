using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Logic;
using BeatSaberMarkupLanguage.Components.Settings;
using HMUI;
using TMPro;
using UnityEngine;

namespace AutoChart.Menu;

// Where every page's card has its parts. Text with an ellipsis disappears when its box is lower than about
// twice the font size.
internal static class CardLayout
{
    public const float TitleFontSize = 5.5f;
    public const float ArtistFontSize = 3.6f;
    public const float StatusFontSize = 3.4f;

    public static readonly Box Card = new(37, -4, 68, 72);
    public static readonly Box Cover = new(37, 19, 22, 22);
    public static readonly Box Title = new(37, 2.5f, 62, 11);
    public static readonly Box Artist = new(37, -3, 62, 8);
    public static readonly Box Status = new(37, -9.5f, 62, 8);
    public static readonly Box Difficulty = new(37, -16, 62, 6.5f);
    public static readonly Box Density = new(37, -23.5f, 62, 6.5f);
    public static readonly Box Action = new(37, -25.5f, 46, 10);
    // Where a card has the density above it.
    public static readonly Box LowAction = new(37, -32.5f, 46, 9);
    public static readonly Box Cancel = new(37, -32, 26, 7);
}

// The cover, title and artist at the top of a card.
internal sealed class SongHeader
{
    private readonly ImageView cover;
    private readonly TextMeshProUGUI title;
    private readonly TextMeshProUGUI artist;

    public SongHeader(Transform root, Sprite sprite)
    {
        cover = Widgets.AddImage(root, sprite, CardLayout.Cover, Palette.Active);
        title = Widgets.AddText(root, CardLayout.TitleFontSize, CardLayout.Title, Palette.Active);
        artist = Widgets.AddText(root, CardLayout.ArtistFontSize, CardLayout.Artist, Palette.Muted);
    }

    public void Show(string titleText, string artistText, Sprite sprite)
    {
        title.text = titleText;
        artist.text = artistText;
        cover.sprite = sprite;
    }

    public void ShowSize(float size)
    {
        cover.rectTransform.localScale = new Vector3(size, size, 1);
    }
}

// The difficulty that new levels get, and how many notes per second. Several cards show it at once.
internal sealed class DifficultyChoice
{
    private readonly IReadOnlyList<string> difficulties;
    private readonly DensityScale densities;
    private readonly Importer importer;
    private readonly Action onChange;
    private readonly TextSegmentedControl control;
    private readonly SliderSetting slider;

    public DifficultyChoice(Transform root, GeneratorDescription description, Importer importer, Action onChange)
    {
        difficulties = description.Difficulties;
        densities = description.Densities;
        this.importer = importer;
        this.onChange = onChange;
        control = Widgets.AddSegments(root, difficulties.Select(SongTexts.DifficultyLabel), ChosenIndex(),
            CardLayout.Difficulty, index => Choose(importer.Settings.WithDifficulty(difficulties[index])));
        slider = Widgets.AddSlider(root, DensityScale.Least, DensityScale.Most, DensityScale.Step, densities.StepOf(importer.Settings),
            CardLayout.Density, DensityScale.Text, ChooseDensity);
    }

    public void Show()
    {
        int chosen = ChosenIndex();
        if (control.selectedCellNumber != chosen)
        {
            control.SelectCellWithNumber(chosen);
        }
        var step = (float)densities.StepOf(importer.Settings);
        if (slider.Value != step)
        {
            slider.Value = step;
        }
    }

    private int ChosenIndex()
    {
        return difficulties.TakeWhile(name => name != importer.Settings.Difficulty).Count();
    }

    private void ChooseDensity(double density)
    {
        double step = DensityScale.NearestStep(density);
        if (step != densities.StepOf(importer.Settings))
        {
            Choose(densities.At(importer.Settings, step));
        }
    }

    private void Choose(LevelSettings settings)
    {
        onChange();
        importer.SetSettings(settings);
        Show();
    }
}
