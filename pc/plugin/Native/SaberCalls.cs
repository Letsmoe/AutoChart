using System;
using System.Runtime.InteropServices;

namespace AutoChart.Native;

// Where a texture was put in the picture that holds all of them, from its bottom left corner.
[StructLayout(LayoutKind.Sequential)]
public struct TextureArea
{
    public float X;
    public float Y;
    public float Width;
    public float Height;
}

// The functions of pc/native/include/autochart_saber.h.
internal static unsafe class SaberCalls
{
    private const string Library = NativeLibrary.FileName;
    private const CallingConvention Convention = CallingConvention.Cdecl;

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_shelf_send")]
    public static extern IntPtr SendToShelf(byte[] request, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_saber_open")]
    public static extern IntPtr Open(byte[] request, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_saber_close")]
    public static extern void Close(IntPtr saber);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_saber_texture_count")]
    public static extern int CountTextures(IntPtr saber);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_saber_texture")]
    public static extern long CopyTexture(IntPtr saber, int index, byte* destination, long capacity);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_saber_lay_out")]
    public static extern int LayOut(IntPtr saber, TextureArea* areas, int areaCount, int isGlowApart, out int cornerCount,
        out int indexCount, out IntPtr error);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_saber_corners")]
    public static extern void CopyCorners(IntPtr saber, float* positions, float* texturePlaces);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_saber_colors")]
    public static extern void CopyColors(IntPtr saber, float* own, float* other, byte* colors);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_saber_sort")]
    public static extern void Sort(IntPtr saber, float* eye, int* indices);

    [DllImport(Library, CallingConvention = Convention, EntryPoint = "autochart_saber_glow")]
    public static extern int CopyGlow(IntPtr saber, int isOwn, float* positions, float* normals, int capacity);
}
