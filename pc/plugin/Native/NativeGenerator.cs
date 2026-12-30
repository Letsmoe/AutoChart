using System;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;

namespace AutoChart.Native;

public sealed class NativeGenerator : IGenerator, IPlayKeeper, IRules
{
    public JObject Ask(string kind, JObject request)
    {
        IntPtr answer = RunCalls.Ask(NativeText.Encode(kind), NativeText.Encode(request.ToString()), out IntPtr error);
        return NativeText.TakeAnswer(answer, error);
    }

    public IJob Start(string kind, JObject request)
    {
        return NativeJob.Start(kind, request);
    }

    public IJob Keep(JObject request, PlayFrame[] frames, PlayEvent[] events)
    {
        return NativeJob.KeepPlay(request, frames, events);
    }

    public GeneratorDescription Describe()
    {
        return GeneratorDescription.Parse(NativeText.Take(NativeCalls.Describe()));
    }
}

public sealed class NativeSongQueue : ISongQueue, IDisposable
{
    private IntPtr handle;

    public NativeSongQueue(JObject request)
    {
        handle = NativeCalls.OpenQueue(NativeText.Encode(request.ToString()), out IntPtr error);
        string message = NativeText.Take(error);
        if (handle == IntPtr.Zero)
        {
            throw new AutoChartException(message);
        }
    }

    public QueueContent Send(JObject command)
    {
        if (handle == IntPtr.Zero)
        {
            throw new ObjectDisposedException(nameof(NativeSongQueue));
        }
        IntPtr answer = NativeCalls.SendToQueue(handle, NativeText.Encode(command.ToString()), out IntPtr error);
        string message = NativeText.Take(error);
        if (answer == IntPtr.Zero)
        {
            throw new AutoChartException(message);
        }
        return QueueContent.Parse(NativeText.Take(answer));
    }

    public void Dispose()
    {
        if (handle == IntPtr.Zero)
        {
            return;
        }
        NativeCalls.CloseQueue(handle);
        handle = IntPtr.Zero;
    }
}
