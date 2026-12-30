using System;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public enum JobState
{
    Running = 0,
    Succeeded = 1,
    Cancelled = 2,
    Failed = 3,
}

public readonly struct JobProgress
{
    public JobProgress(JobState state, double fraction, string step)
    {
        State = state;
        Fraction = fraction;
        Step = step;
    }

    public JobState State { get; }

    public double Fraction { get; }

    public string Step { get; }
}

// Work with a thread of its own. Disposing one that still runs cancels it.
public interface IJob : IDisposable
{
    JobProgress Poll();

    void Cancel();

    // The answer of a job that succeeded, else the message for the player.
    string TakeResult();

    float[] TakeSamples();

    // Null unless the job brought one. It outlives the job.
    IReplay? TakeReplay();
}

// Starts the jobs that autochart_pc.h lists.
public interface IGenerator
{
    IJob Start(string kind, JObject request);
}

// Answers the questions that autochart_run.h lists, at once.
public interface IRules
{
    JObject Ask(string kind, JObject request);
}
