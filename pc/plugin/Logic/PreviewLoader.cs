using System;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public sealed class PreviewSound
{
    public PreviewSound(int sampleRate, float[] samples)
    {
        SampleRate = sampleRate;
        Samples = samples;
    }

    public int SampleRate { get; }

    // The samples of both channels in turn.
    public float[] Samples { get; }
}

// Decodes the beginning of the song that was asked for last.
public sealed class PreviewLoader
{
    public const int ChannelCount = 2;

    private const double PreviewSeconds = 20;

    private readonly IGenerator generator;
    private IJob? job;

    public PreviewLoader(IGenerator generator)
    {
        this.generator = generator;
    }

    public event Action<PreviewSound>? Loaded;

    public void Load(string song)
    {
        Stop();
        job = generator.Start("preview", new JObject { ["song"] = song, ["seconds"] = PreviewSeconds });
    }

    public void Stop()
    {
        job?.Dispose();
        job = null;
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
        if (state == JobState.Succeeded)
        {
            int sampleRate = JsonText.Parse(job.TakeResult()).Value<int>("sampleRate");
            Loaded?.Invoke(new PreviewSound(sampleRate, job.TakeSamples()));
        }
        Stop();
    }
}
