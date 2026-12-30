using System.Runtime.InteropServices;

namespace AutoChart.Native;

// The function of pc/native/include/autochart_picture.h.
public static class NativePicture
{
    private const int BytesPerPixel = 4;

    // A white letter on a circle of the colour, which is ARGB. Four bytes for each pixel, the bottom row first; null if it
    // could not be drawn.
    public static byte[]? DrawPlayer(int letter, uint color, int size)
    {
        byte[] pixels = new byte[size * size * BytesPerPixel];
        if (DrawPlayer((uint)letter, color, size, pixels) == 0)
        {
            return null;
        }
        return pixels;
    }

    [DllImport(NativeLibrary.FileName, CallingConvention = CallingConvention.Cdecl, EntryPoint = "autochart_player_picture")]
    private static extern int DrawPlayer(uint letter, uint color, int size, [Out] byte[] pixels);
}
