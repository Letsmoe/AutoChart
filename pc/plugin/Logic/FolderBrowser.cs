using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace AutoChart.Logic;

public sealed class FolderRow
{
    public FolderRow(string name, string path)
    {
        Name = name;
        Path = path;
    }

    public string Name { get; }

    // Empty for the list of drives.
    public string Path { get; }
}

// Walks through the computer's folders.
public sealed class FolderBrowser
{
    public const string UpName = "..";

    private readonly Func<IEnumerable<string>> findDrives;

    public FolderBrowser()
        : this(ReadyDrives)
    {
    }

    public FolderBrowser(Func<IEnumerable<string>> findDrives)
    {
        this.findDrives = findDrives;
    }

    // Empty while it shows the drives.
    public string Folder { get; private set; } = "";

    public IReadOnlyList<FolderRow> Rows { get; private set; } = new List<FolderRow>();

    public void Open(string folder)
    {
        Folder = "";
        if (folder.Length > 0 && Directory.Exists(folder))
        {
            Folder = Path.GetFullPath(folder);
        }
        Rows = FindRows().ToList();
    }

    private static IEnumerable<string> ReadyDrives()
    {
        return DriveInfo.GetDrives().Where(drive => drive.IsReady).Select(drive => drive.Name);
    }

    private static string[] FoldersIn(string folder)
    {
        try
        {
            return Directory.GetDirectories(folder);
        }
        catch (Exception failure) when (failure is IOException or UnauthorizedAccessException)
        {
            return Array.Empty<string>();
        }
    }

    private static bool IsShown(string name)
    {
        return !name.StartsWith(".", StringComparison.Ordinal) && !name.StartsWith("$", StringComparison.Ordinal);
    }

    private IEnumerable<FolderRow> FindRows()
    {
        if (Folder.Length == 0)
        {
            return findDrives().Select(drive => new FolderRow(drive, drive));
        }
        IEnumerable<FolderRow> below = FoldersIn(Folder)
            .Select(folder => new FolderRow(Path.GetFileName(folder), folder))
            .Where(row => IsShown(row.Name))
            .OrderBy(row => row.Name, StringComparer.CurrentCultureIgnoreCase);
        return new[] { new FolderRow(UpName, ParentOf(Folder)) }.Concat(below);
    }

    // The list of drives is above a drive.
    private static string ParentOf(string folder)
    {
        string? parent = Path.GetDirectoryName(folder);
        if (parent == null)
        {
            return "";
        }
        return parent;
    }
}
