using System;
using System.Runtime.InteropServices;
using AutoChart.Logic;

namespace AutoChart.Native;

// The functions of pc/native/include/autochart_pc.h. NativeLibrary has to load the library first.
internal static class NativeCalls
{
    public const int InterfaceVersion = 4;

    private const string Library = NativeLibrary.FileName;
    private const CallingConvention Convention = CallingConvention.Cdecl;

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_interface_version")]
    public static extern int GetInterfaceVersion();

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_describe")]
    public static extern IntPtr Describe();

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_text_free")]
    public static extern void FreeText(IntPtr text);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_job_start")]
    public static extern IntPtr StartJob(byte[] kind, byte[] request, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_job_poll")]
    public static extern int PollJob(IntPtr job, out double fraction, out IntPtr step);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_job_cancel")]
    public static extern void CancelJob(IntPtr job);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_job_result")]
    public static extern IntPtr GetJobResult(IntPtr job);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_job_samples")]
    public static extern long CopyJobSamples(IntPtr job, [Out] float[]? destination, long capacity);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_job_release")]
    public static extern void ReleaseJob(IntPtr job);

    // Of autochart_play.h.
    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_play_keep")]
    public static extern IntPtr KeepPlay(byte[] request, [In] PlayFrame[] frames, long frameCount, [In] PlayEvent[] events, long eventCount,
        out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_queue_open")]
    public static extern IntPtr OpenQueue(byte[] request, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_queue_send")]
    public static extern IntPtr SendToQueue(IntPtr queue, byte[] command, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_queue_close")]
    public static extern void CloseQueue(IntPtr queue);
}
