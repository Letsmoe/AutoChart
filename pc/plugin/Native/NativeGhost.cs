using System;
using AutoChart.Logic;

namespace AutoChart.Native;

public sealed class NativeReplay : IReplay
{
    private IntPtr handle;

    private NativeReplay(IntPtr handle)
    {
        this.handle = handle;
    }

    // Null if the job brought no recording.
    internal static NativeReplay? Of(IntPtr job)
    {
        IntPtr replay = GhostCalls.TakeReplay(job);
        if (replay == IntPtr.Zero)
        {
            return null;
        }
        return new NativeReplay(replay);
    }

    public IGhost OpenGhost(bool isLeftHanded, double startSeconds)
    {
        if (handle == IntPtr.Zero)
        {
            throw new ObjectDisposedException(nameof(NativeReplay));
        }
        return new NativeGhost(GhostCalls.Open(handle, Convert.ToInt32(isLeftHanded), startSeconds));
    }

    public void Dispose()
    {
        GhostCalls.ReleaseReplay(handle);
        handle = IntPtr.Zero;
    }
}

// The library takes a closed one for a ghost that never shows.
public sealed class NativeGhost : IGhost
{
    private IntPtr handle;

    internal NativeGhost(IntPtr handle)
    {
        if (handle == IntPtr.Zero)
        {
            throw new AutoChartException("The replay could not be opened.");
        }
        this.handle = handle;
    }

    // Writes a text such as "+1234" and returns its length. Does not allocate.
    public static int WriteDifference(int difference, char[] text)
    {
        return GhostCalls.WriteDifference(difference, text, text.Length);
    }

    public GhostMoment At(double seconds)
    {
        GhostCalls.At(handle, seconds, out GhostMoment moment);
        return moment;
    }

    public float HeightFor(float[] rowHeights)
    {
        return GhostCalls.HeightFor(handle, rowHeights);
    }

    public void Dispose()
    {
        GhostCalls.Close(handle);
        handle = IntPtr.Zero;
    }
}
