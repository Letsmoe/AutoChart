using System.Collections.Generic;
using System.Linq;

namespace AutoChart.Logic;

public enum CommunityRowKind
{
    Challenge,
    Playlist,
    Level,
    // Tells about the search.
    Search,
}

public sealed class CommunityRow
{
    public CommunityRow(CommunityRowKind kind, string title, string detail)
    {
        Kind = kind;
        Title = title;
        Detail = detail;
    }

    public CommunityRowKind Kind { get; }

    public string Title { get; }

    public string Detail { get; }

    // Of a playlist the first one, whose cover it has. Null for rows without one.
    public CommunityLevel? Level { get; set; }

    // Only of a playlist's row.
    public string PlaylistId { get; set; } = "";
}

// What the menu lists of the site's levels, and what the card beside the list shows: a level, or a playlist or the weekly
// challenge with the levels that it holds.
public sealed class CommunityList
{
    private readonly CommunityLibrary library;
    private readonly PlaylistLibrary playlists;
    private readonly WeeklyChallenge challenge;
    private List<CommunityRow> rows = new();
    private Collection open = Collection.None;
    private string openPlaylistId = "";
    // Whether the card shows the open collection or one of its levels.
    private bool isCollectionShown;
    // Until then the challenge is selected as soon as it is there.
    private bool hasPlayerChosen;

    public CommunityList(CommunityLibrary library, PlaylistLibrary playlists, WeeklyChallenge challenge)
    {
        this.library = library;
        this.playlists = playlists;
        this.challenge = challenge;
    }

    // What holds levels.
    private enum Collection
    {
        None,
        Challenge,
        Playlist,
    }

    public IReadOnlyList<CommunityRow> Rows => rows;

    // Stays when another search does not find it. Shown unless a playlist or the challenge is.
    public CommunityLevel? Level { get; private set; }

    // The level was opened from a playlist or the challenge, which can be gone back to.
    public bool IsLevelOfCollection => open != Collection.None && !isCollectionShown;

    public bool IsLevelOfChallenge => open == Collection.Challenge && !isCollectionShown;

    // Null unless its card takes the place of a level's.
    public Playlist? ShownPlaylist
    {
        get
        {
            if (!isCollectionShown)
            {
                return null;
            }
            return OpenPlaylist;
        }
    }

    // Null unless its card takes the place of a level's.
    public Challenge? ShownChallenge
    {
        get
        {
            if (!isCollectionShown || open != Collection.Challenge)
            {
                return null;
            }
            return ListedChallenge;
        }
    }

    // -1 if what the card shows is not listed.
    public int SelectedRow
    {
        get
        {
            return open switch
            {
                Collection.Challenge => rows.FindIndex(row => row.Kind == CommunityRowKind.Challenge),
                Collection.Playlist => rows.FindIndex(row => row.Kind == CommunityRowKind.Playlist && row.PlaylistId == openPlaylistId),
                _ => rows.FindIndex(row => row.Kind == CommunityRowKind.Level && row.Level!.Id == Level?.Id),
            };
        }
    }

    private Playlist? OpenPlaylist
    {
        get
        {
            if (open != Collection.Playlist)
            {
                return null;
            }
            return playlists.Find(openPlaylistId);
        }
    }

    // Null while there is none or a search is shown.
    private Challenge? ListedChallenge
    {
        get
        {
            if (IsSearched)
            {
                return null;
            }
            return challenge.Current;
        }
    }

    // A search is for all levels of the site.
    private bool IsSearched => library.Levels.Query.Length > 0;

    private bool IsOpenListed
    {
        get
        {
            return open switch
            {
                Collection.Challenge => ListedChallenge != null,
                Collection.Playlist => OpenPlaylist != null && !IsSearched,
                _ => true,
            };
        }
    }

    // Makes the rows anew. Selects the first level if nothing is.
    public void Update()
    {
        ChooseSelection();
        rows = MakeRows();
        library.ShowCovers(VisibleLevels());
    }

    // The player does something with what is shown, so nothing may take its place by itself.
    public void Keep()
    {
        hasPlayerChosen = true;
    }

    public void Select(int number)
    {
        CommunityRow row = rows[number];
        if (row.Kind == CommunityRowKind.Search)
        {
            library.Levels.LoadMore();
            return;
        }
        hasPlayerChosen = true;
        switch (row.Kind)
        {
            case CommunityRowKind.Challenge:
                OpenCollection(Collection.Challenge, "");
                return;
            case CommunityRowKind.Playlist:
                OpenCollection(Collection.Playlist, row.PlaylistId);
                return;
            default:
                OpenLevel(row.Level!);
                return;
        }
    }

    // One of the levels that the shown playlist or challenge holds.
    public void SelectHeld(int number)
    {
        List<CommunityLevel> held = HeldLevels();
        if (number >= held.Count)
        {
            return;
        }
        hasPlayerChosen = true;
        Level = held[number];
        isCollectionShown = false;
    }

    // From one of its levels.
    public void GoBack()
    {
        isCollectionShown = true;
    }

    // Neither a playlist nor the challenge may take its place.
    public void OpenLevel(CommunityLevel level)
    {
        hasPlayerChosen = true;
        OpenCollection(Collection.None, "");
        Level = level;
    }

    private void OpenCollection(Collection collection, string playlistId)
    {
        open = collection;
        openPlaylistId = playlistId;
        isCollectionShown = collection != Collection.None;
    }

    private void ChooseSelection()
    {
        if (!IsOpenListed)
        {
            OpenCollection(Collection.None, "");
        }
        if (!hasPlayerChosen && ListedChallenge != null)
        {
            OpenCollection(Collection.Challenge, "");
        }
        if (open == Collection.None && Level == null && library.Levels.Found.Count > 0)
        {
            Level = library.Levels.Found[0];
        }
    }

    private List<CommunityLevel> HeldLevels()
    {
        if (OpenPlaylist != null)
        {
            return OpenPlaylist.Levels.ToList();
        }
        if (open == Collection.Challenge && ListedChallenge != null)
        {
            return ListedChallenge.Entries.Select(entry => entry.Level).ToList();
        }
        return new List<CommunityLevel>();
    }

    // The ones on the card come first.
    private IEnumerable<CommunityLevel> VisibleLevels()
    {
        return HeldLevels().Concat(rows.Where(row => row.Level != null).Select(row => row.Level!));
    }

    // The challenge comes first, then the playlists. Both are left out while the player searches.
    private List<CommunityRow> MakeRows()
    {
        var listed = new List<CommunityRow>();
        if (ListedChallenge != null)
        {
            listed.Add(new CommunityRow(CommunityRowKind.Challenge, "Weekly challenge", ListedChallenge.PhaseText));
        }
        if (!IsSearched)
        {
            listed.AddRange(playlists.Playlists.Select(RowOf));
        }
        listed.AddRange(library.Levels.Found.Select(RowOf));
        SiteRow? last = SiteTexts.LastRow(library.Levels, "levels");
        if (last != null)
        {
            listed.Add(new CommunityRow(CommunityRowKind.Search, last.Title, last.Detail));
        }
        return listed;
    }

    private static CommunityRow RowOf(Playlist playlist)
    {
        return new CommunityRow(CommunityRowKind.Playlist, playlist.Title, "Playlist - " + playlist.CountText)
        {
            Level = playlist.Levels.FirstOrDefault(),
            PlaylistId = playlist.Id,
        };
    }

    private CommunityRow RowOf(CommunityLevel level)
    {
        string detail = SiteTexts.LevelDetail(level, library.IsDownloading(level), library.IsInstalled(level));
        return new CommunityRow(CommunityRowKind.Level, level.Title, detail) { Level = level };
    }
}
