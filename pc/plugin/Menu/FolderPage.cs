using System;
using AutoChart.Game;
using AutoChart.Logic;
using BeatSaberMarkupLanguage.Components;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace AutoChart.Menu;

// Lets the player choose the music folder.
internal sealed class FolderPage : MenuPage
{
    private const float PathFontSize = 4;

    private static readonly Box PathBox = new(37, 8, 62, 30);

    private readonly Importer importer;
    private readonly SpriteCache sprites;
    private readonly ModFolders folders;
    private readonly FolderBrowser browser = new();

    private TextMeshProUGUI pathText = null!;
    private Button useButton = null!;

    public FolderPage(ModServices services, SpriteCache sprites)
    {
        importer = services.Importer;
        folders = services.Folders;
        this.sprites = sprites;
    }

    // The player has chosen or gone back.
    public event Action? Closed;

    public override int RowCount => browser.Rows.Count;

    public override int SelectedRow => -1;

    public override CustomListTableData.CustomCellInfo RowAt(int row)
    {
        return new CustomListTableData.CustomCellInfo(browser.Rows[row].Name, "", sprites.Load(folders.DefaultCover));
    }

    public override void Open()
    {
        base.Open();
        browser.Open(importer.MusicFolder);
    }

    public override void Search(string text)
    {
    }

    public override void SelectRow(int row)
    {
        browser.Open(browser.Rows[row].Path);
        Notify();
    }

    public override void ShowCard()
    {
        bool isFolder = browser.Folder.Length > 0;
        useButton.interactable = isFolder;
        pathText.text = "Computer";
        if (isFolder)
        {
            pathText.text = browser.Folder;
        }
    }

    protected override void BuildCard(Transform root)
    {
        pathText = Widgets.AddText(root, PathFontSize, PathBox, Palette.Active);
        useButton = Widgets.AddMainButton(root, "Use this folder", CardLayout.Action, Use);
        Widgets.AddSmallButton(root, "Cancel", CardLayout.Cancel.MovedBy(0, -2), () => Closed?.Invoke());
    }

    private void Use()
    {
        importer.SetMusicFolder(browser.Folder);
        Closed?.Invoke();
    }
}
