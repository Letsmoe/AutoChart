using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;

namespace AutoChart.Native;

public static class NativeLibrary
{
    // Windows ignores case, so it must not be called like the plugin's own file: the calls would end up there.
    public const string FileName = "autochart-engine.dll";

    // Looks for a library's own dependencies beside it before anywhere else.
    private const uint LoadWithAlteredSearchPath = 0x8;
    private const int ModuleNotFound = 126;

    [DllImport("kernel32.dll", EntryPoint = "LoadLibraryExW", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr LoadLibraryEx(string path, IntPtr reserved, uint flags);

    // Loads the generator, so that the calls find it by its name.
    public static void Load(string folder)
    {
        LoadFile(Path.Combine(folder, "autochart-onnxruntime.dll"));
        LoadFile(Path.Combine(folder, FileName));
        int version = NativeCalls.GetInterfaceVersion();
        if (version != NativeCalls.InterfaceVersion)
        {
            throw new AutoChartException("AutoChart's files don't belong together. Install the mod again.");
        }
    }

    private static void LoadFile(string path)
    {
        string fullPath = Path.GetFullPath(path);
        if (!File.Exists(fullPath))
        {
            throw new AutoChartException($"{Path.GetFileName(path)} is missing. Install the mod again.");
        }
        if (LoadLibraryEx(fullPath, IntPtr.Zero, LoadWithAlteredSearchPath) != IntPtr.Zero)
        {
            return;
        }
        int error = Marshal.GetLastWin32Error();
        if (error == ModuleNotFound)
        {
            throw new AutoChartException("Install Microsoft's Visual C++ Redistributable (x64) and start the game again.");
        }
        throw new AutoChartException($"{Path.GetFileName(path)} could not be loaded: {new Win32Exception(error).Message}");
    }
}
