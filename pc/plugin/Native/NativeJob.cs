using System;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;

namespace AutoChart.Native;

public sealed class NativeJob : IJob
{
    private IntPtr handle;

    private NativeJob(IntPtr handle)
    {
        this.handle = handle;
    }

    ~NativeJob()
    {
        Release();
    }

    public static NativeJob Start(string kind, JObject request)
    {
        IntPtr handle = NativeCalls.StartJob(NativeText.Encode(kind), NativeText.Encode(request.ToString()), out IntPtr error);
        return Started(handle, error);
    }

    // Writes a finished play down.
    public static NativeJob KeepPlay(JObject request, PlayFrame[] frames, PlayEvent[] events)
    {
        IntPtr handle = NativeCalls.KeepPlay(NativeText.Encode(request.ToString()), frames, frames.Length, events, events.Length,
            out IntPtr error);
        return Started(handle, error);
    }

    private static NativeJob Started(IntPtr handle, IntPtr error)
    {
        string message = NativeText.Take(error);
        if (handle == IntPtr.Zero)
        {
            throw new AutoChartException(message);
        }
        return new NativeJob(handle);
    }

    public JobProgress Poll()
    {
        int state = NativeCalls.PollJob(Handle, out double fraction, out IntPtr step);
        return new JobProgress((JobState)state, fraction, NativeText.Take(step));
    }

    public void Cancel()
    {
        NativeCalls.CancelJob(Handle);
    }

    public string TakeResult()
    {
        return NativeText.Take(NativeCalls.GetJobResult(Handle));
    }

    public float[] TakeSamples()
    {
        long count = NativeCalls.CopyJobSamples(Handle, null, 0);
        float[] samples = new float[count];
        NativeCalls.CopyJobSamples(Handle, samples, count);
        return samples;
    }

    public IReplay? TakeReplay()
    {
        return NativeReplay.Of(Handle);
    }

    public void Dispose()
    {
        Release();
        GC.SuppressFinalize(this);
    }

    private IntPtr Handle
    {
        get
        {
            if (handle == IntPtr.Zero)
            {
                throw new ObjectDisposedException(nameof(NativeJob));
            }
            return handle;
        }
    }

    private void Release()
    {
        if (handle == IntPtr.Zero)
        {
            return;
        }
        NativeCalls.ReleaseJob(handle);
        handle = IntPtr.Zero;
    }
}
