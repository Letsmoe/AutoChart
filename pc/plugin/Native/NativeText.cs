using System;
using System.Runtime.InteropServices;
using System.Text;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;

namespace AutoChart.Native;

internal static class NativeText
{
    public static byte[] Encode(string text)
    {
        return Encoding.UTF8.GetBytes(text + "\0");
    }

    // Copies the library's text and gives it back. Empty for null.
    public static string Take(IntPtr text)
    {
        if (text == IntPtr.Zero)
        {
            return "";
        }
        int length = 0;
        while (Marshal.ReadByte(text, length) != 0)
        {
            length++;
        }
        byte[] bytes = new byte[length];
        Marshal.Copy(text, bytes, 0, length);
        NativeCalls.FreeText(text);
        return Encoding.UTF8.GetString(bytes);
    }

    // The answer to a question. Without one the error is thrown.
    public static JObject TakeAnswer(IntPtr answer, IntPtr error)
    {
        string message = Take(error);
        if (answer == IntPtr.Zero)
        {
            throw new AutoChartException(message);
        }
        return JsonText.Parse(Take(answer));
    }
}
