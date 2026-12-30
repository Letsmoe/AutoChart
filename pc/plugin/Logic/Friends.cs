using System;
using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public enum Relation
{
    None,
    Sent,
    Received,
    Friends,
    Blocked,
}

public enum FriendAction
{
    Add,
    Accept,
    Decline,
    Remove,
}

// Another player of the site.
public sealed class Person
{
    private readonly JToken content;

    public Person(JToken content, Relation relation)
    {
        this.content = content;
        Relation = relation;
    }

    public string Id => JsonText.TextOf(content["id"]);

    public string Name => JsonText.TextOf(content["name"]);

    // How a friend plays, or how the two stand; empty for players who can be added.
    public string Text => JsonText.TextOf(content["text"]) + JsonText.TextOf(content["relationText"]);

    public Relation Relation { get; }

    // What stands for them in lists: their first letter on a circle of this colour, as ARGB.
    public string Letter => char.ConvertFromUtf32(content.Value<int>("letter"));

    public uint Color => content.Value<uint>("color");
}

// A friend's place on a leaderboard.
public sealed class FriendPlay
{
    public FriendPlay(JToken content)
    {
        Level = CommunityLevel.Read((JObject)content["level"]!);
        Difficulty = JsonText.TextOf(content["difficulty"]);
        Text = JsonText.TextOf(content["text"]);
    }

    public CommunityLevel Level { get; }

    public string Difficulty { get; }

    // Such as "Expert: Mia 94%, you 91%".
    public string Text { get; }
}

// The friends of the linked account. Asks the site for nothing before the friends are opened.
public sealed class FriendLibrary
{
    // The keyboard may report every letter.
    public const double TypingPauseSeconds = 0.7;
    public const double ListLifetimeSeconds = 60;

    private readonly Account account;
    private readonly IComputer computer;
    private readonly ModFolders folders;
    private readonly SiteQuestion lister;
    private readonly SiteQuestion playLoader;
    private readonly SiteQuestion finder;
    private readonly SiteQuestion actor;
    private double listFreshUntil;
    private string openedId = "";
    // The name that the finder was last asked for.
    private string askedName = "";
    private double searchAt;

    public FriendLibrary(IGenerator generator, Account account, IComputer computer, ModFolders folders)
    {
        this.account = account;
        this.computer = computer;
        this.folders = folders;
        lister = new SiteQuestion(generator, account, "friendList");
        playLoader = new SiteQuestion(generator, account, "friendPlays");
        finder = new SiteQuestion(generator, account, "friendSearch");
        actor = new SiteQuestion(generator, account, "friendAct");
        lister.Answered += Notify;
        playLoader.Answered += Notify;
        finder.Answered += Notify;
        actor.Answered += FinishAction;
        account.Forgotten += Forget;
    }

    public event Action? Changed;

    // The site told who they are. Not offered by a site that does not know friends in games.
    public bool IsListed => lister.Answer != null && lister.Answer.Value<bool>("isOffered");

    public bool IsListing => lister.IsOpen;

    public string ListFailure => lister.Failure;

    public IReadOnlyList<Person> Friends => PeopleIn(lister.Answer, "friends", Relation.Friends);

    // Who asks the player to be friends.
    public IReadOnlyList<Person> Requests => PeopleIn(lister.Answer, "requests", Relation.Received);

    // Of the opened friend; null until the site answered.
    public IReadOnlyList<FriendPlay>? Plays => playLoader.Answer?["plays"]!.Select(play => new FriendPlay(play)).ToList();

    public bool IsLoadingPlays => playLoader.IsOpen;

    public string PlaysFailure => playLoader.Failure;

    public string SearchedName { get; private set; } = "";

    public bool IsSearching => finder.IsOpen || (SearchedName.Length > 0 && askedName != SearchedName);

    public string SearchFailure => finder.Failure;

    public IReadOnlyList<Person> Found
    {
        get
        {
            if (finder.Answer == null)
            {
                return Array.Empty<Person>();
            }
            return finder.Answer["players"]!.Select(player => new Person(player, RelationOf(player))).ToList();
        }
    }

    public bool IsActing => actor.IsOpen;

    public string ActionFailure => actor.Failure;

    // Unless that happened a short time ago.
    public void Refresh()
    {
        bool isFresh = computer.Seconds < listFreshUntil && lister.Failure.Length == 0;
        if (account.IsSignedIn && !lister.IsOpen && !isFresh)
        {
            AskList();
        }
    }

    public void Open(Person friend)
    {
        if (!account.IsSignedIn)
        {
            return;
        }
        // Another friend's plays must not show meanwhile.
        if (openedId != friend.Id)
        {
            playLoader.Forget();
        }
        openedId = friend.Id;
        JObject request = folders.InstalledLevels();
        request["friend"] = friend.Id;
        request["name"] = friend.Name;
        playLoader.Ask(request);
        Notify();
    }

    public void Search(string name)
    {
        if (name == SearchedName)
        {
            return;
        }
        SearchedName = name;
        askedName = "";
        searchAt = computer.Seconds + TypingPauseSeconds;
        finder.Forget();
        Notify();
    }

    // Does nothing while another action is sent.
    public void Act(string playerId, FriendAction action)
    {
        if (!account.IsSignedIn || actor.IsOpen)
        {
            return;
        }
        actor.Ask(new JObject { ["player"] = playerId, ["action"] = action.ToString() });
        Notify();
    }

    public void Tick()
    {
        lister.Tick();
        playLoader.Tick();
        finder.Tick();
        actor.Tick();
        bool isSearchDue = SearchedName.Length > 0 && askedName != SearchedName && computer.Seconds >= searchAt;
        if (isSearchDue && account.IsSignedIn)
        {
            AskPlayers();
        }
    }

    // An action is short and was asked for, so it is not stopped.
    public void Pause()
    {
        lister.Pause();
        playLoader.Pause();
        finder.Pause();
    }

    public void Resume()
    {
        lister.Resume();
        playLoader.Resume();
        finder.Resume();
    }

    private static Relation RelationOf(JToken player)
    {
        Enum.TryParse(JsonText.TextOf(player["relation"]), out Relation relation);
        return relation;
    }

    private static IReadOnlyList<Person> PeopleIn(JObject? answer, string name, Relation relation)
    {
        if (answer == null)
        {
            return Array.Empty<Person>();
        }
        return answer[name]!.Select(person => new Person(person, relation)).ToList();
    }

    private void AskList()
    {
        listFreshUntil = computer.Seconds + ListLifetimeSeconds;
        lister.Ask(new JObject());
        Notify();
    }

    private void AskPlayers()
    {
        askedName = SearchedName;
        finder.Ask(new JObject { ["name"] = askedName });
    }

    // Also after a failure, as it may come from the list being old.
    private void FinishAction()
    {
        if (account.IsSignedIn)
        {
            AskList();
        }
        if (account.IsSignedIn && SearchedName.Length > 0)
        {
            AskPlayers();
        }
        Notify();
    }

    // All of it belongs to the account.
    private void Forget()
    {
        listFreshUntil = 0;
        openedId = "";
        askedName = "";
        lister.Forget();
        playLoader.Forget();
        finder.Forget();
        actor.Forget();
        Notify();
    }

    private void Notify()
    {
        Changed?.Invoke();
    }
}
