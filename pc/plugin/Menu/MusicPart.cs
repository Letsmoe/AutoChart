using System;
using AutoChart.Logic;
using TMPro;
using UnityEngine;

namespace AutoChart.Menu;

// Where the player's songs come from.
internal sealed class MusicPart : IDisposable
{
    private static readonly Box CardBox = new(0, -35, 70, 15);
    private static readonly Box FolderBox = new(-10, -31.5f, 44, 6);
    private static readonly Box ChangeBox = new(23, -31.5f, 20, 7);
    private static readonly Box AllSongsBox = new(0, -38.5f, 64, 6);

    private readonly Importer importer;
    private readonly TextMeshProUGUI folderText;

    public MusicPart(Transform root, Importer importer, Action onChooseFolder)
    {
        this.importer = importer;
        Widgets.AddBackground(root, CardBox);
        folderText = Widgets.AddText(root, CardLayout.StatusFontSize, FolderBox, Palette.Muted);
        folderText.alignment = TextAlignmentOptions.Left;
        Widgets.AddSmallButton(root, "Folder", ChangeBox, onChooseFolder);
        Widgets.AddToggle(root, "Generate all songs", importer.GeneratesAllSongs, AllSongsBox, importer.SetGeneratesAllSongs);
        importer.Changed += Show;
        Show();
    }

    public void Dispose()
    {
        importer.Changed -= Show;
    }

    private void Show()
    {
        folderText.text = importer.MusicFolder;
    }
}
