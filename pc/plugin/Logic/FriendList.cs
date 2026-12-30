using System;
using System.Collections.Generic;
using System.Linq;

namespace AutoChart.Logic;

public enum FriendRowKind
{
    Request,
    Friend,
    // Found by a search.
    Player,
    Status,
    Retry,
}

public sealed class FriendRow
{
    public FriendRow(FriendRowKind kind, string title, string detail, Person? person = null)
    {
        Kind = kind;
        Title = title;
        Detail = detail;
        Person = person;
    }

    public FriendRowKind Kind { get; }

    public string Title { get; }

    public string Detail { get; }

    // Null for rows without a player.
    public Person? Person { get; }

    public bool IsSame(FriendRow other)
    {
        return Kind == other.Kind && Person?.Id == other.Person?.Id;
    }
}

// What the menu lists of the player's friends, and what the card beside the list shows: a player, a friend with their scores or
// one of the levels of those.
public sealed class FriendList
{
    private readonly FriendLibrary friends;
    private readonly Account account;
    private readonly CommunityLibrary community;
    private readonly string siteName;
    private List<FriendRow> rows = new();
    // The friend whose scores were asked for last.
    private string openFriendId = "";

    public FriendList(FriendLibrary friends, Account account, CommunityLibrary community, string siteName)
    {
        this.friends = friends;
        this.account = account;
        this.community = community;
        this.siteName = siteName;
    }

    public IReadOnlyList<FriendRow> Rows => rows;

    public FriendRow? Selected { get; private set; }

    // -1 if none is selected.
    public int SelectedRow => rows.FindIndex(row => Selected != null && row.IsSame(Selected));

    // Null unless a friend is selected.
    public Person? Friend
    {
        get
        {
            if (Selected?.Kind != FriendRowKind.Friend)
            {
                return null;
            }
            return Selected.Person;
        }
    }

    // The scores of that friend.
    public IReadOnlyList<FriendPlay> Plays
    {
        get
        {
            if (Friend == null || friends.Plays == null)
            {
                return Array.Empty<FriendPlay>();
            }
            return friends.Plays;
        }
    }

    // Takes the friend's place on the card. Null unless a level of theirs was opened.
    public FriendPlay? OpenPlay { get; private set; }

    // Makes the rows anew.
    public void Update()
    {
        rows = MakeRows();
        FollowSelection();
        FollowFriend();
        community.ShowCovers(Plays.Select(play => play.Level));
    }

    // Answers whether another card is to be shown.
    public bool Select(int number)
    {
        FriendRow row = rows[number];
        if (row.Kind == FriendRowKind.Status)
        {
            return false;
        }
        if (row.Kind == FriendRowKind.Retry)
        {
            friends.Refresh();
            return false;
        }
        Selected = row;
        OpenPlay = null;
        LoadPlays();
        return true;
    }

    // Behind the scores is a row to load them again after a failure.
    public void SelectPlay(int number)
    {
        if (number >= Plays.Count)
        {
            LoadPlays();
            return;
        }
        OpenPlay = Plays[number];
    }

    public void GoBack()
    {
        OpenPlay = null;
    }

    private static List<FriendRow> Status(string title, string detail)
    {
        return new List<FriendRow> { new(FriendRowKind.Status, title, detail) };
    }

    private static FriendRow RowOf(FriendRowKind kind, Person person)
    {
        return new FriendRow(kind, person.Name, person.Text, person);
    }

    private void LoadPlays()
    {
        if (Friend != null)
        {
            openFriendId = Friend.Id;
            friends.Open(Friend);
        }
    }

    // Loads the scores of the friend on the card once.
    private void FollowFriend()
    {
        if (Friend == null)
        {
            openFriendId = "";
            return;
        }
        if (openFriendId != Friend.Id)
        {
            LoadPlays();
        }
    }

    // The selected row as it is listed now, or the first one that can be selected.
    private void FollowSelection()
    {
        FriendRow? listed = rows.Find(row => Selected != null && row.IsSame(Selected));
        if (listed != null)
        {
            Selected = listed;
            return;
        }
        OpenPlay = null;
        Selected = rows.Find(row => row.Kind is FriendRowKind.Request or FriendRowKind.Friend);
    }

    private List<FriendRow> MakeRows()
    {
        if (!account.IsSignedIn)
        {
            return Status("Your friends", "Link an account first");
        }
        // A search is for all players.
        if (friends.SearchedName.Length > 0)
        {
            return SearchRows();
        }
        if (!friends.IsListed)
        {
            return ListState();
        }
        List<FriendRow> listed = friends.Requests.Select(person => RowOf(FriendRowKind.Request, person)).ToList();
        listed.AddRange(friends.Friends.Select(person => RowOf(FriendRowKind.Friend, person)));
        if (listed.Count == 0)
        {
            return Status("No friends yet", "Search for a name");
        }
        return listed;
    }

    // While the friends are not there.
    private List<FriendRow> ListState()
    {
        if (friends.IsListing)
        {
            return Status("Loading friends", "");
        }
        if (friends.ListFailure.Length > 0)
        {
            return new List<FriendRow> { new(FriendRowKind.Retry, "Tap to try again", friends.ListFailure) };
        }
        return Status("Friends are not available", siteName + " does not offer them yet");
    }

    private List<FriendRow> SearchRows()
    {
        List<FriendRow> listed = friends.Friends.Where(person => SongTexts.Matches(person.Name, friends.SearchedName))
            .Select(person => RowOf(FriendRowKind.Friend, person)).ToList();
        HashSet<string> known = new(friends.Friends.Select(person => person.Id));
        listed.AddRange(friends.Found.Where(player => !known.Contains(player.Id)).Select(player => RowOf(FriendRowKind.Player, player)));
        if (friends.IsSearching)
        {
            listed.AddRange(Status("Searching", ""));
        }
        else if (friends.SearchFailure.Length > 0)
        {
            listed.AddRange(Status("Search failed", friends.SearchFailure));
        }
        else if (listed.Count == 0)
        {
            listed.AddRange(Status("Nobody found", "Try another name"));
        }
        return listed;
    }
}
