using System;
using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public enum SearchState
{
    Searching,
    Failed,
    HasMore,
    Complete,
}

// What the site publishes.
public interface ISiteEntry
{
    // Differs for every version.
    string Key { get; }
}

// Searches the site page by page. Asks it for nothing before the first search.
public sealed class SiteSearch<TEntry>
    where TEntry : ISiteEntry
{
    // The keyboard may report every letter.
    public const double TypingPauseSeconds = 0.7;
    public const double AnswerLifetimeSeconds = 300;

    private readonly IComputer computer;
    private readonly string jobKind;
    private readonly string listName;
    private readonly Func<JObject, TEntry> read;
    private readonly JObject alwaysAsked;
    private readonly JobSlot searcher;
    private readonly List<TEntry> found = new();

    private string query = "";
    // Until it is answered or fails.
    private Request? wanted;
    private double startAt;
    private double? answeredAt;
    private int nextPage;
    private bool hasMore;
    private bool isPaused;

    // The answer's list holds what the function reads. What is always asked goes into every request.
    public SiteSearch(IGenerator generator, IComputer computer, string jobKind, string listName, Func<JObject, TEntry> read,
        JObject alwaysAsked)
    {
        this.alwaysAsked = alwaysAsked;
        this.computer = computer;
        this.jobKind = jobKind;
        this.listName = listName;
        this.read = read;
        searcher = new JobSlot(generator);
    }

    public event Action? Changed;

    public IReadOnlyList<TEntry> Found => found;

    // Empty while everything is listed.
    public string Query => query;

    public string Failure { get; private set; } = "";

    public SearchState State
    {
        get
        {
            if (wanted != null)
            {
                return SearchState.Searching;
            }
            if (Failure.Length > 0)
            {
                return SearchState.Failed;
            }
            if (hasMore)
            {
                return SearchState.HasMore;
            }
            return SearchState.Complete;
        }
    }

    // Does nothing if the query was answered a short time ago.
    public void Search(string text)
    {
        bool isAsked = wanted != null || IsAnswerFresh();
        if (text == query && isAsked)
        {
            return;
        }
        startAt = computer.Seconds;
        if (text != query && text.Length > 0)
        {
            startAt += TypingPauseSeconds;
        }
        query = text;
        wanted = new Request(text, 0);
        answeredAt = null;
        nextPage = 0;
        hasMore = false;
        Failure = "";
        found.Clear();
        searcher.Cancel();
        Changed?.Invoke();
    }

    // Also tries again after a failure.
    public void LoadMore()
    {
        if (State != SearchState.Failed && State != SearchState.HasMore)
        {
            return;
        }
        Failure = "";
        wanted = new Request(query, nextPage);
        Changed?.Invoke();
    }

    public void Tick()
    {
        searcher.Tick();
        if (isPaused || wanted == null || searcher.IsRunning || computer.Seconds < startAt)
        {
            return;
        }
        Request request = wanted;
        var question = new JObject(alwaysAsked) { ["query"] = request.Query, ["page"] = request.Page };
        searcher.Start(jobKind, question, (state, result) => Finish(request, state, result));
    }

    public void Pause()
    {
        isPaused = true;
        searcher.Cancel();
    }

    public void Resume()
    {
        isPaused = false;
    }

    private bool IsAnswerFresh()
    {
        return answeredAt != null && computer.Seconds - answeredAt.Value < AnswerLifetimeSeconds;
    }

    // The next tick starts what is still wanted.
    private void Finish(Request request, JobState state, string result)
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
            TakePage(request, JsonText.Parse(result));
        }
        Changed?.Invoke();
    }

    // Pages overlap when something was published since the last one.
    private void TakePage(Request request, JObject page)
    {
        answeredAt = computer.Seconds;
        nextPage = request.Page + 1;
        hasMore = page.Value<bool>("hasMore");
        foreach (JObject content in page[listName]!.Cast<JObject>())
        {
            TEntry entry = read(content);
            if (found.All(other => other.Key != entry.Key))
            {
                found.Add(entry);
            }
        }
    }

    private sealed class Request
    {
        public Request(string query, int page)
        {
            Query = query;
            Page = page;
        }

        public string Query { get; }

        public int Page { get; }
    }
}
