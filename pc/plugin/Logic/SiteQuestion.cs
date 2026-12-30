using System;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// One kind of question to the site about the account. A newer question replaces the one that is asked, and the last
// answer stays until the next one is there.
public sealed class SiteQuestion
{
    private readonly Account account;
    private readonly string jobKind;
    private readonly JobSlot slot;
    // Until it is answered or fails.
    private JObject? wanted;
    private bool isPaused;

    public SiteQuestion(IGenerator generator, Account account, string jobKind)
    {
        this.account = account;
        this.jobKind = jobKind;
        slot = new JobSlot(generator);
    }

    // An answer or a failure is there.
    public event Action? Answered;

    // Asked and not answered yet.
    public bool IsOpen => wanted != null;

    public JObject? Answer { get; private set; }

    // Empty unless the last question failed.
    public string Failure { get; private set; } = "";

    // The account's key is added to the request.
    public void Ask(JObject request)
    {
        request["token"] = account.Token;
        wanted = request;
        Failure = "";
        slot.Cancel();
    }

    // Drops the question and the answer.
    public void Forget()
    {
        wanted = null;
        Answer = null;
        Failure = "";
        slot.Cancel();
    }

    public void Tick()
    {
        slot.Tick();
        if (isPaused || wanted == null || slot.IsRunning)
        {
            return;
        }
        JObject request = wanted;
        slot.Start(jobKind, request, (state, result) => Finish(request, state, result));
    }

    // What was asked is asked again afterwards.
    public void Pause()
    {
        isPaused = true;
        slot.Cancel();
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
            Take(request, JsonText.Parse(result));
        }
        Answered?.Invoke();
    }

    private void Take(JObject request, JObject answer)
    {
        if (!answer.Value<bool>("isUnlinked"))
        {
            Answer = answer;
            return;
        }
        account.EndLink(JsonText.TextOf(request["token"]));
        Failure = Account.UnlinkedText;
    }
}
