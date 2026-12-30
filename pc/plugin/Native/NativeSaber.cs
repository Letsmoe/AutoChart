using System;
using AutoChart.Logic;
using Newtonsoft.Json.Linq;

namespace AutoChart.Native;

public sealed class NativeSaberShelf : ISaberShelf
{
    private readonly string folder;

    public NativeSaberShelf(string folder)
    {
        this.folder = folder;
    }

    public ShelfContent Send(JObject command)
    {
        command["folder"] = folder;
        IntPtr answer = SaberCalls.SendToShelf(NativeText.Encode(command.ToString()), out IntPtr error);
        string message = NativeText.Take(error);
        if (answer == IntPtr.Zero)
        {
            throw new AutoChartException(message);
        }
        return ShelfContent.Read(NativeText.Take(answer));
    }
}

// Triangles of a saber that shine in one colour. Three corners a triangle, three numbers a corner.
public sealed class GlowShape
{
    public GlowShape(float[] positions, float[] normals)
    {
        Positions = positions;
        Normals = normals;
    }

    public float[] Positions { get; }

    public float[] Normals { get; }
}

// What a saber is drawn from. LayOut has to come before its corners, colours and triangles are asked for.
public sealed unsafe class NativeSaber : IDisposable
{
    public const int NumbersPerPosition = 3;
    public const int NumbersPerTexturePlace = 2;
    public const int NumbersPerColor = 4;

    private IntPtr handle;

    private NativeSaber(IntPtr handle)
    {
        this.handle = handle;
    }

    ~NativeSaber()
    {
        Close();
    }

    public int CornerCount { get; private set; }

    public int IndexCount { get; private set; }

    // Null for the game's saber. The level's folder is only needed for the one the level recommends.
    public static NativeSaber? Open(string shelfFolder, SaberChoice choice, string levelFolder = "")
    {
        var request = new JObject { ["folder"] = shelfFolder, ["saber"] = choice.ToContent() };
        if (levelFolder.Length > 0)
        {
            request["levelFolder"] = levelFolder;
        }
        IntPtr handle = SaberCalls.Open(NativeText.Encode(request.ToString()), out IntPtr error);
        RefuseError(error);
        if (handle == IntPtr.Zero)
        {
            return null;
        }
        return new NativeSaber(handle);
    }

    // PNG files.
    public byte[][] ReadTextures()
    {
        byte[][] textures = new byte[SaberCalls.CountTextures(Handle)][];
        for (int index = 0; index < textures.Length; index++)
        {
            textures[index] = ReadTexture(index);
        }
        return textures;
    }

    // Takes an area for each texture and a last one for a white spot. What shines is left out when it is drawn apart.
    public void LayOut(TextureArea[] areas, bool isGlowApart)
    {
        fixed (TextureArea* first = areas)
        {
            SaberCalls.LayOut(Handle, first, areas.Length, Convert.ToInt32(isGlowApart), out int cornerCount, out int indexCount,
                out IntPtr error);
            RefuseError(error);
            CornerCount = cornerCount;
            IndexCount = indexCount;
        }
    }

    public void ReadCorners(float[] positions, float[] texturePlaces)
    {
        RequireRoom(positions.Length, CornerCount * NumbersPerPosition);
        RequireRoom(texturePlaces.Length, CornerCount * NumbersPerTexturePlace);
        fixed (float* firstPosition = positions, firstPlace = texturePlaces)
        {
            SaberCalls.CopyCorners(Handle, firstPosition, firstPlace);
        }
    }

    // In the colour of the saber's hand and of the other one.
    public void ReadColors(SaberColor own, SaberColor other, byte[] colors)
    {
        RequireRoom(colors.Length, CornerCount * NumbersPerColor);
        float* ownNumbers = stackalloc float[] { own.Red, own.Green, own.Blue };
        float* otherNumbers = stackalloc float[] { other.Red, other.Green, other.Blue };
        fixed (byte* first = colors)
        {
            SaberCalls.CopyColors(Handle, ownNumbers, otherNumbers, first);
        }
    }

    // The triangles from back to front, for an eye in the saber's own space.
    public void SortTriangles(float eyeX, float eyeY, float eyeZ, int[] indices)
    {
        RequireRoom(indices.Length, IndexCount);
        float* eye = stackalloc float[] { eyeX, eyeY, eyeZ };
        fixed (int* first = indices)
        {
            SaberCalls.Sort(Handle, eye, first);
        }
    }

    // Of the parts in the colour of the saber's hand, or of the other one.
    public GlowShape ReadGlow(bool isOwn)
    {
        int count = SaberCalls.CopyGlow(Handle, Convert.ToInt32(isOwn), null, null, 0);
        var shape = new GlowShape(new float[count * NumbersPerPosition], new float[count * NumbersPerPosition]);
        fixed (float* positions = shape.Positions, normals = shape.Normals)
        {
            SaberCalls.CopyGlow(Handle, Convert.ToInt32(isOwn), positions, normals, count);
        }
        return shape;
    }

    public void Dispose()
    {
        Close();
        GC.SuppressFinalize(this);
    }

    private static void RequireRoom(int length, int needed)
    {
        if (length < needed)
        {
            throw new ArgumentException("The saber needs more room.");
        }
    }

    private static void RefuseError(IntPtr error)
    {
        if (error != IntPtr.Zero)
        {
            throw new AutoChartException(NativeText.Take(error));
        }
    }

    private IntPtr Handle
    {
        get
        {
            if (handle == IntPtr.Zero)
            {
                throw new ObjectDisposedException(nameof(NativeSaber));
            }
            return handle;
        }
    }

    private byte[] ReadTexture(int index)
    {
        byte[] texture = new byte[SaberCalls.CopyTexture(Handle, index, null, 0)];
        fixed (byte* first = texture)
        {
            SaberCalls.CopyTexture(Handle, index, first, texture.Length);
        }
        return texture;
    }

    private void Close()
    {
        if (handle == IntPtr.Zero)
        {
            return;
        }
        SaberCalls.Close(handle);
        handle = IntPtr.Zero;
    }
}
