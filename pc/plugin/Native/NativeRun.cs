using System;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;

namespace AutoChart.Native;

public sealed class NativeRun : ILevelRun
{
    private IntPtr handle = RunCalls.OpenRun();

    public RunStanding Tick(double elapsedSeconds)
    {
        RunCalls.TickRun(Handle, elapsedSeconds, out RunStanding standing);
        return standing;
    }

    public JObject Send(JObject command)
    {
        IntPtr answer = RunCalls.SendToRun(Handle, NativeText.Encode(command.ToString()), out IntPtr error);
        return NativeText.TakeAnswer(answer, error);
    }

    public void Dispose()
    {
        if (handle == IntPtr.Zero)
        {
            return;
        }
        RunCalls.CloseRun(handle);
        handle = IntPtr.Zero;
    }

    private IntPtr Handle
    {
        get
        {
            if (handle == IntPtr.Zero)
            {
                throw new ObjectDisposedException(nameof(NativeRun));
            }
            return handle;
        }
    }
}

public sealed class NativeDownloads : IPlaylistDownloads
{
    private IntPtr handle;

    public NativeDownloads(JObject request)
    {
        handle = RunCalls.OpenDownloads(NativeText.Encode(request.ToString()), out IntPtr error);
        string message = NativeText.Take(error);
        if (handle == IntPtr.Zero)
        {
            throw new AutoChartException(message);
        }
    }

    public JObject Send(JObject command)
    {
        if (handle == IntPtr.Zero)
        {
            throw new ObjectDisposedException(nameof(NativeDownloads));
        }
        IntPtr answer = RunCalls.SendToDownloads(handle, NativeText.Encode(command.ToString()), out IntPtr error);
        return NativeText.TakeAnswer(answer, error);
    }

    public void Dispose()
    {
        if (handle == IntPtr.Zero)
        {
            return;
        }
        RunCalls.CloseDownloads(handle);
        handle = IntPtr.Zero;
    }
}
