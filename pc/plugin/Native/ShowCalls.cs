using System;
using System.Runtime.InteropServices;

namespace AutoChart.Native;

// The functions and structures of pc/native/include/autochart_show.h.
internal static unsafe class ShowCalls
{
    private const string Library = NativeLibrary.FileName;
    private const CallingConvention Convention = CallingConvention.Cdecl;

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_show_open")]
    public static extern IntPtr Open(byte[] request, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_show_close")]
    public static extern void Close(IntPtr show);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_show_describe")]
    public static extern IntPtr Describe(IntPtr show, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_show_add_paths")]
    public static extern int AddPaths(IntPtr show, byte[] paths, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_show_find")]
    public static extern IntPtr Find(IntPtr show, int element, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_show_add_target")]
    public static extern int AddTarget(IntPtr show, int[] stageParts, int count, int isRelit, in Pose rest, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_show_set_stage")]
    public static extern int SetStage(IntPtr show, byte[] stage, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_show_update")]
    public static extern int Update(IntPtr show, NativeMoment* moment, out ShowFrame frame, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_piece_mesh")]
    public static extern int GetPieceMesh(int kind, int detail, out PieceMesh mesh);
}

// 1 is full brightness.
[StructLayout(LayoutKind.Sequential)]
public struct Rgb
{
    public float Red;
    public float Green;
    public float Blue;

    public Rgb(float red, float green, float blue)
    {
        Red = red;
        Green = green;
        Blue = blue;
    }
}

[StructLayout(LayoutKind.Sequential)]
public struct Pose
{
    public float PositionX;
    public float PositionY;
    public float PositionZ;
    public float RotationX;
    public float RotationY;
    public float RotationZ;
    public float RotationW;
    public float ScaleX;
    public float ScaleY;
    public float ScaleZ;
}

[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeMoment
{
    public const int EventCount = 5;

    public double SongSeconds;
    public double ClockSeconds;
    public double LastFrameSeconds;
    public double FrameSeconds;
    public StageColors Colors;
    public fixed float EventLights[EventCount * 3];
    public fixed int HasEventLight[EventCount];
    public int RingCount;
    public int LaserCount;
    public int Unused;
    public float* Lamps;
    public float* RingTurns;
    public float* LeftLaserTurns;
    public float* RightLaserTurns;
}

[Flags]
public enum TargetFlags
{
    Shown = 1,
    Hidden = 2,
    Moves = 4,
    Turns = 8,
    Resizes = 16,
    IsMoved = 32,
    IsResized = 64,
    IsElsewhere = 128,
    HasBrightness = 256,
    HasColor = 512,
}

[StructLayout(LayoutKind.Sequential)]
public struct TargetState
{
    public Pose Pose;
    public TargetFlags Flags;
    public float Brightness;
    public Rgb Color;
    public float Glow;

    public readonly bool Has(TargetFlags flag)
    {
        return (Flags & flag) != 0;
    }
}

[StructLayout(LayoutKind.Sequential)]
public struct OptionalNumber
{
    public int IsSet;
    public float Value;

    public readonly float Or(float other)
    {
        if (IsSet == 0)
        {
            return other;
        }
        return Value;
    }
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct PieceBatch
{
    public int Kind;
    public int Material;
    public int Count;
    public int Unused;
    public float* Matrices;
    public float* Colors;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct ShowFrame
{
    public TargetState* Targets;
    public PieceBatch* Batches;
    public float* Corners;
    public byte* CornerColors;
    public int* Indices;
    public int TargetCount;
    public int BatchCount;
    public int CornerCount;
    public int IndexCount;
    public int HasNewCorners;
    public int HasNewColors;
    public int HasNewIndices;
    public int Detail;
    public float StageBrightness;
    public OptionalNumber FogDensity;
    public OptionalNumber FogOffset;
    public OptionalNumber FogFloor;
    public OptionalNumber FogHeight;
    public int Unused;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct PieceMesh
{
    public float* Corners;
    public float* Normals;
    public int* Indices;
    public int CornerCount;
    public int IndexCount;
}
