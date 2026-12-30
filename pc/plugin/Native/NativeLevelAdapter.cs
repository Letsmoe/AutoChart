using System;
using System.Runtime.InteropServices;
using Newtonsoft.Json.Linq;

namespace AutoChart.Native;

// These structures are those of pc/native/include/autochart_accessible.h.
public enum LevelObjectKind
{
    Note = 0,
    Arc = 1,
    Chain = 2,
    Bomb = 3,
    Wall = 4,
}

[StructLayout(LayoutKind.Sequential)]
public struct LevelObject
{
    public double Seconds;
    public double Beat;
    // Of the tail of an arc or a chain, or when a wall ends.
    public double EndSeconds;
    public LevelObjectKind Kind;
    // 0 left, 1 right.
    public int Hand;
    public int Column;
    public int Row;
    public int Direction;
    public int TailColumn;
    public int TailRow;
    public int TailDirection;
    public int Width;
    public int Height;
}

[StructLayout(LayoutKind.Sequential)]
public struct AdaptedObject
{
    public double SecondsSinceLast;
    public double SecondsToNext;
    // 0 for objects that are taken out of the level.
    public int IsKept;
    // 0 for objects that stay as they are; the rest is only valid otherwise.
    public int IsChanged;
    public int Hand;
    public int Column;
    public int Row;
    public int Direction;
    public int TailColumn;
    public int TailRow;
    public int TailDirection;
    public int JumpLayer;
    public int IsArcHead;
    public int IsArcTail;
    public int IsChainHead;
}

public static class NativeLevelAdapter
{
    private const string Library = NativeLibrary.FileName;

    // The objects are in the order of the level, and so are the answers.
    public static AdaptedObject[] Adapt(LevelObject[] objects, string options, string difficulty)
    {
        var request = new JObject { ["options"] = options, ["difficulty"] = difficulty };
        var adapted = new AdaptedObject[objects.Length];
        int hasWorked = AdaptLevel(NativeText.Encode(request.ToString()), objects, objects.Length, adapted, out IntPtr error);
        string message = NativeText.Take(error);
        if (hasWorked == 0)
        {
            throw new AutoChartException(message);
        }
        return adapted;
    }

    [DllImport(Library, CallingConvention = CallingConvention.Cdecl, EntryPoint = "autochart_level_adapt")]
    private static extern int AdaptLevel(byte[] request, [In] LevelObject[] objects, long count, [Out] AdaptedObject[] adapted,
        out IntPtr error);
}
