using System;
using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public sealed class BoardPlace
{
    private BoardPlace(JToken content)
    {
        Place = content.Value<int>("place");
        Player = JsonText.TextOf(content["player"]);
        Score = JsonText.TextOf(content["score"]);
    }

    public int Place { get; }

    // With the place before the name.
    public string Player { get; }

    public string Score { get; }

    public static BoardPlace Read(JToken content)
    {
        return new BoardPlace(content);
    }
}

// The best scores on one difficulty of a level of the site.
public sealed class LevelBoard
{
    private LevelBoard(JObject content)
    {
        Stars = content.Value<double>("stars");
        Places = content["places"]!.Select(BoardPlace.Read).ToList();
        if (content["own"] != null)
        {
            Own = BoardPlace.Read(content["own"]!);
        }
    }

    public double Stars { get; }

    public IReadOnlyList<BoardPlace> Places { get; }

    // Null without an account or without a score.
    public BoardPlace? Own { get; }

    public static LevelBoard Read(JObject content)
    {
        return new LevelBoard(content);
    }

    // The best ones, and in the last line the player's own if it is none of them.
    public IReadOnlyList<BoardPlace> PlacesFor(int lines)
    {
        List<BoardPlace> shown = Places.Take(lines).ToList();
        if (Own == null || shown.Any(place => place.Place == Own.Place))
        {
            return shown;
        }
        return shown.Take(lines - 1).Append(Own).ToList();
    }
}

// Loads the leaderboard that was asked for last.
public sealed class LevelBoards
{
    private readonly Account account;
    private readonly JobSlot loader;
    // Until it is answered or fails.
    private JObject? wanted;
    private bool isPaused;

    public LevelBoards(IGenerator generator, Account account)
    {
        this.account = account;
        loader = new JobSlot(generator);
    }

    public event Action? Changed;

    // Null while it is loading and after a failure.
    public LevelBoard? Board { get; private set; }

    public string Failure { get; private set; } = "";

    public void Load(CommunityLevel level, string difficulty, bool isAmongFriends)
    {
        wanted = new JObject
        {
            ["level"] = level.Id,
            ["difficulty"] = difficulty,
            ["token"] = account.Token,
            ["isAmongFriends"] = isAmongFriends && account.IsSignedIn,
        };
        Board = null;
        Failure = "";
        loader.Cancel();
    }

    public void Tick()
    {
        loader.Tick();
        if (isPaused || wanted == null || loader.IsRunning)
        {
            return;
        }
        JObject request = wanted;
        loader.Start("leaderboard", request, (state, result) => Finish(request, state, result));
    }

    public void Pause()
    {
        isPaused = true;
        loader.Cancel();
    }

    public void Resume()
    {
        isPaused = false;
    }

    private void Finish(JObject request, JobState state, string result)
    {
        if (request != wanted || state == JobState.Cancelled)
        {
            return;
        }
        wanted = null;
        if (state == JobState.Failed)
        {
            Failure = result;
        }
        else
        {
            Board = LevelBoard.Read(JsonText.Parse(result));
        }
        Changed?.Invoke();
    }
}
