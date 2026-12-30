using System;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

// Takes the state a job ended with, and its answer or the message for the player.
public delegate void JobEnding(JobState state, string result);

// Runs one job at a time.
public sealed class JobSlot
{
    private readonly IGenerator generator;
    private IJob? job;
    private JobEnding? ending;

    public JobSlot(IGenerator generator)
    {
        this.generator = generator;
    }

    // Also while a cancelled job still comes to its end.
    public bool IsRunning => job != null;

    public JobProgress Progress
    {
        get
        {
            if (job == null)
            {
                return new JobProgress(JobState.Cancelled, 0, "");
            }
            return job.Poll();
        }
    }

    public void Start(string kind, JObject request, JobEnding onEnd)
    {
        Start(generator.Start(kind, request), onEnd);
    }

    public void Start(IJob started, JobEnding onEnd)
    {
        if (job != null)
        {
            started.Dispose();
            throw new InvalidOperationException("Another job is still running.");
        }
        job = started;
        ending = onEnd;
    }

    public void Cancel()
    {
        job?.Cancel();
    }

    public void Tick()
    {
        if (job == null)
        {
            return;
        }
        JobState state = job.Poll().State;
        if (state == JobState.Running)
        {
            return;
        }
        // The ending may start the next job.
        using IJob ended = job;
        JobEnding onEnd = ending!;
        job = null;
        ending = null;
        onEnd(state, ended.TakeResult());
    }
}
