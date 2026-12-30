using System;
using System.Collections.Generic;
using AutoChart.Game;
using AutoChart.Logic;
using AutoChart.Sabers;
using BeatSaberMarkupLanguage.Components;
using HMUI;
using TMPro;
using UnityEngine;
using UnityEngine.UI;
using Logger = IPA.Logging.Logger;

namespace AutoChart.Menu;

// The player's sabers and those that others published on the site.
internal sealed class SaberPage : MenuPage
{
    private const float AboutFontSize = 3.2f;
    private const float ColorFontSize = 3.6f;

    // Both sabers cross where other cards have their cover. The panel is in units of about 2 cm.
    private const float ModelScale = 21;
    private const float ModelDistance = 5;
    private const float ModelLean = 32;
    private const float TurnsPerSecond = 0.12f;

    private static readonly Vector2 LeftModelPlace = new(31, 11);
    private static readonly Vector2 RightModelPlace = new(43, 11);

    private static readonly Box AboutBox = new(37, -8, 62, 8);
    private static readonly Box ColorChoiceBox = new(26, -15, 36, 6.5f);
    private static readonly Box LeftColorBox = new(51, -15, 11, 8);
    private static readonly Box RightColorBox = new(62, -15, 11, 8);
    private static readonly Box StatusBox = new(30, -34, 46, 8);
    private static readonly Box RemoveBox = new(60, -34, 16, 7);
    private static readonly Box StepBox = new(37, -19, 62, 8);
    private static readonly Box ProgressBox = new(37, -24, 56, 1.8f);

    private readonly SaberLibrary library;
    private readonly ModFolders folders;
    private readonly SpriteCache sprites;
    private readonly SaberPictures pictures;
    private readonly Logger logger;

    private List<SaberRow> rows = new();
    private string searchText = "";
    private SaberRow? selected;
    private SaberPair? pair;
    // The saber the card shows a model of, or tried to.
    private string shownModel = "";

    private ImageView cover = null!;
    private GameObject choicePart = null!;
    private GameObject downloadPart = null!;
    private GameObject colorPart = null!;
    private GameObject removePart = null!;
    private TextMeshProUGUI titleText = null!;
    private TextMeshProUGUI aboutText = null!;
    private TextMeshProUGUI statusText = null!;
    private TextMeshProUGUI stepText = null!;
    private Button useButton = null!;
    private Button downloadButton = null!;
    private ProgressBar progressBar = null!;

    public SaberPage(ModServices services, SpriteCache sprites, SaberPictures pictures, Logger logger)
    {
        library = services.Sabers;
        folders = services.Folders;
        this.sprites = sprites;
        this.pictures = pictures;
        this.logger = logger;
        library.Changed += Update;
        pictures.Taken += NotifyIfOpen;
    }

    public override int RowCount
    {
        get
        {
            if (LastRow() == null)
            {
                return rows.Count;
            }
            return rows.Count + 1;
        }
    }

    public override int SelectedRow => rows.FindIndex(row => row.Choice.Key == selected?.Choice.Key);

    public void Detach()
    {
        library.Changed -= Update;
        pictures.Taken -= NotifyIfOpen;
        HidePair();
    }

    public override CustomListTableData.CustomCellInfo RowAt(int row)
    {
        Sprite picture = sprites.Load(folders.DefaultCover);
        if (row >= rows.Count)
        {
            SiteRow last = LastRow()!;
            return new CustomListTableData.CustomCellInfo(last.Title, last.Detail, picture);
        }
        SaberRow saber = rows[row];
        string detail = SaberRows.Detail(saber, IsUsed(saber), library.IsDownloading(saber.Choice.Id));
        Sprite? photograph = pictures.Of(saber.Choice);
        if (photograph != null)
        {
            picture = photograph;
        }
        return new CustomListTableData.CustomCellInfo(saber.Title, detail, picture);
    }

    public override void Search(string text)
    {
        searchText = text;
        library.OnSite.Search(text);
        ListSabers();
    }

    public override void SelectRow(int row)
    {
        if (row >= rows.Count)
        {
            library.OnSite.LoadMore();
            return;
        }
        selected = rows[row];
        if (selected.OnSite != null)
        {
            library.LoadView(selected.OnSite);
        }
    }

    public override void ShowCard()
    {
        if (selected == null)
        {
            return;
        }
        ShowPair(selected.Choice);
        bool isOwned = selected.OnSite == null;
        bool isUsed = IsUsed(selected);
        bool isDownloading = library.IsDownloading(selected.Choice.Id);
        titleText.text = selected.Title;
        aboutText.text = selected.About;
        downloadPart.SetActive(isDownloading);
        choicePart.SetActive(!isDownloading);
        colorPart.SetActive(library.Shelf.Colors != null);
        useButton.gameObject.SetActive(isOwned && !isUsed);
        downloadButton.gameObject.SetActive(!isOwned);
        removePart.SetActive(isOwned && selected.Choice.Source == SaberSource.Site);
        statusText.text = StatusOf(selected, isUsed);
    }

    public override void Animate()
    {
        if (pair != null && pair.IsAlive)
        {
            Turn(pair.Left, ModelLean);
            Turn(pair.Right, -ModelLean);
        }
        if (selected != null && library.IsDownloading(selected.Choice.Id))
        {
            float fraction = (float)library.DownloadFraction();
            progressBar.Show(fraction);
            stepText.text = $"Downloading, {Mathf.RoundToInt(fraction * 100)}%";
        }
    }

    protected override void BuildCard(Transform root)
    {
        cover = Widgets.AddImage(root, sprites.Load(folders.DefaultCover), CardLayout.Cover, Palette.Active);
        titleText = Widgets.AddText(root, CardLayout.TitleFontSize, CardLayout.Title, Palette.Active);
        aboutText = Widgets.AddText(root, AboutFontSize, AboutBox, Palette.Muted);
        choicePart = Widgets.AddPart(root, "Choice");
        BuildChoice(choicePart.transform);
        downloadPart = Widgets.AddPart(root, "Download");
        BuildDownload(downloadPart.transform);
    }

    // The blade points up from the hand; the saber turns around it.
    private static void Turn(SaberModel model, float lean)
    {
        float turn = Time.time * TurnsPerSecond * 360;
        model.Transform.localRotation = Quaternion.Euler(-90, 0, 0) * Quaternion.Euler(0, lean, turn);
        model.Follow();
    }

    private static SaberColor Rgb(Color color)
    {
        return new SaberColor(color.r, color.g, color.b);
    }

    private void BuildChoice(Transform root)
    {
        BuildColors(root);
        useButton = Widgets.AddMainButton(root, "Use", CardLayout.Action, () => library.Choose(selected!.Choice, library.Shelf.Colors));
        downloadButton = Widgets.AddMainButton(root, "Download", CardLayout.Action, Download);
        statusText = Widgets.AddText(root, CardLayout.StatusFontSize, StatusBox, Palette.Muted);
        removePart = Widgets.AddPart(root, "Remove");
        Widgets.AddClickableText(removePart.transform, "Remove", AboutFontSize, RemoveBox, Remove);
    }

    private void BuildColors(Transform root)
    {
        int choice = Convert.ToInt32(library.Shelf.Colors != null);
        Widgets.AddSegments(root, new[] { "Level's colors", "Own colors" }, choice, ColorChoiceBox, ChooseColors);
        colorPart = Widgets.AddPart(root, "Colors");
        Widgets.AddColorPicker(colorPart.transform, "Left", ColorFontSize, LeftColorBox, () => UnityColor(CurrentColors().Left),
            color => SetColors(new SaberColors(Rgb(color), CurrentColors().Right)));
        Widgets.AddColorPicker(colorPart.transform, "Right", ColorFontSize, RightColorBox, () => UnityColor(CurrentColors().Right),
            color => SetColors(new SaberColors(CurrentColors().Left, Rgb(color))));
    }

    private void BuildDownload(Transform root)
    {
        stepText = Widgets.AddText(root, CardLayout.ArtistFontSize, StepBox, Palette.Active);
        progressBar = new ProgressBar(root, ProgressBox);
        Widgets.AddSmallButton(root, "Cancel", CardLayout.Cancel, library.CancelDownload);
    }

    private static Color UnityColor(SaberColor color)
    {
        return new Color(color.Red, color.Green, color.Blue, 1);
    }

    private void Update()
    {
        ListSabers();
        Notify();
    }

    // After its download a saber is no longer one of the site.
    private void ListSabers()
    {
        rows = SaberRows.Collect(library.Shelf, library.OnSite.Found, searchText);
        string wanted = library.Shelf.Choice.Key;
        if (selected != null)
        {
            wanted = selected.Choice.Key;
        }
        SaberRow? row = rows.Find(candidate => candidate.Choice.Key == wanted);
        if (row != null)
        {
            selected = row;
        }
        if (selected == null && rows.Count > 0)
        {
            selected = rows[0];
        }
    }

    private bool IsUsed(SaberRow row)
    {
        return library.Shelf.Choice.IsSame(row.Choice);
    }

    // Null when all sabers are listed.
    private SiteRow? LastRow()
    {
        SiteRow? row = SiteTexts.LastRow(library.OnSite, "sabers");
        if (library.OnSite.State == SearchState.Complete && rows.Count > 0)
        {
            return null;
        }
        return row;
    }

    private string StatusOf(SaberRow row, bool isUsed)
    {
        string failure = library.DownloadFailure(row.Choice.Id);
        if (failure.Length > 0)
        {
            return failure;
        }
        if (isUsed)
        {
            return "You hold this one";
        }
        if (library.IsLoadingView(row.Choice.Id))
        {
            return "Loading the preview";
        }
        if (row.OnSite != null)
        {
            return $"{row.OnSite.Downloads} downloads";
        }
        return "";
    }

    // A saber that is only looked at gets its model when its file is there.
    private void ShowPair(SaberChoice choice)
    {
        string folder = library.FolderOf(choice);
        string model = choice.Key + " in " + folder;
        if (model == shownModel && (pair == null || pair.IsAlive))
        {
            return;
        }
        HidePair();
        shownModel = model;
        if (folder.Length > 0)
        {
            OpenPair(folder, choice);
        }
        cover.gameObject.SetActive(pair == null);
    }

    private void OpenPair(string folder, SaberChoice choice)
    {
        Transform parent = Card!.transform;
        try
        {
            pair = SaberPair.Open(folder, choice, GlowLook.OfMenu(Card.layer), parent, parent);
        }
        catch (Exception failure)
        {
            logger.Error(failure);
        }
        if (pair == null)
        {
            return;
        }
        PlaceModel(pair.Left, LeftModelPlace);
        PlaceModel(pair.Right, RightModelPlace);
        ColorPair();
    }

    private void PlaceModel(SaberModel model, Vector2 place)
    {
        model.Transform.localPosition = OnBentPanel(place) + (Vector3.back * ModelDistance);
        model.Transform.localScale = Vector3.one * ModelScale;
        model.DrawOverPanel();
    }

    // The game bends its panels towards the player when it draws them, so a model has to follow the bend itself.
    private Vector3 OnBentPanel(Vector2 place)
    {
        CurvedCanvasSettings bend = Card!.GetComponentInParent<CurvedCanvasSettings>(true);
        if (bend == null || bend.radius <= 0)
        {
            return place;
        }
        return bend.TransformPointFromCanvasTo3D(place);
    }

    private void HidePair()
    {
        pair?.Dispose();
        pair = null;
        shownModel = "";
    }

    private void ColorPair()
    {
        SaberColors colors = library.Shelf.UsualColors;
        if (library.Shelf.Colors != null)
        {
            colors = library.Shelf.Colors;
        }
        pair?.SetColors(colors);
    }

    private SaberColors CurrentColors()
    {
        if (library.Shelf.Colors != null)
        {
            return library.Shelf.Colors;
        }
        return library.Shelf.OwnColors;
    }

    private void ChooseColors(int index)
    {
        if (index == 0)
        {
            SetColors(null);
            return;
        }
        SetColors(library.Shelf.OwnColors);
    }

    private void SetColors(SaberColors? colors)
    {
        library.Choose(library.Shelf.Choice, colors);
        ColorPair();
    }

    private void Download()
    {
        if (selected?.OnSite != null)
        {
            library.Download(selected.OnSite);
        }
    }

    private void Remove()
    {
        SaberChoice removed = selected!.Choice;
        selected = null;
        library.Remove(removed);
    }
}
