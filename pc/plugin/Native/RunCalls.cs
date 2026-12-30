using System;
using System.Runtime.InteropServices;
using AutoChart.Logic;

namespace AutoChart.Native;

// The functions of pc/native/include/autochart_run.h.
internal static class RunCalls
{
    private const string Library = NativeLibrary.FileName;
    private const CallingConvention Convention = CallingConvention.Cdecl;

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_ask")]
    public static extern IntPtr Ask(byte[] kind, byte[] request, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_run_open")]
    public static extern IntPtr OpenRun();

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_run_tick")]
    public static extern void TickRun(IntPtr run, double elapsedSeconds, out RunStanding standing);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_run_send")]
    public static extern IntPtr SendToRun(IntPtr run, byte[] command, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_run_close")]
    public static extern void CloseRun(IntPtr run);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_downloads_open")]
    public static extern IntPtr OpenDownloads(byte[] request, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_downloads_send")]
    public static extern IntPtr SendToDownloads(IntPtr downloads, byte[] command, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_downloads_close")]
    public static extern void CloseDownloads(IntPtr downloads);
}
