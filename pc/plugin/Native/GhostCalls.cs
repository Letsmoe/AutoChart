using System;
using System.Runtime.InteropServices;
using AutoChart.Logic;

namespace AutoChart.Native;

// The functions of pc/native/include/autochart_ghost.h.
internal static class GhostCalls
{
    private const string Library = NativeLibrary.FileName;
    private const CallingConvention Convention = CallingConvention.Cdecl;

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_replay_take")]
    public static extern IntPtr TakeReplay(IntPtr job);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_replay_release")]
    public static extern void ReleaseReplay(IntPtr replay);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_ghost_open")]
    public static extern IntPtr Open(IntPtr replay, int isLeftHanded, double startSeconds);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_ghost_at")]
    public static extern void At(IntPtr ghost, double seconds, out GhostMoment moment);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_ghost_height")]
    public static extern float HeightFor(IntPtr ghost, float[] rowHeights);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_ghost_close")]
    public static extern void Close(IntPtr ghost);

    [DllImport(Library, CallingConvention = Convention, CharSet = CharSet.Unicode, EntryPoint = "autochart_difference_text")]
    public static extern int WriteDifference(int difference, [In, Out] char[] text, int capacity);
}
