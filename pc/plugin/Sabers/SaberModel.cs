using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Logic;
using AutoChart.Native;
using AutoChart.Show;
using UnityEngine;
using Object = UnityEngine.Object;

namespace AutoChart.Sabers;

// One saber in the game. The blade points along the parent's z axis.
internal sealed unsafe class SaberModel : IDisposable
{
    private const int MaxPictureSide = 2048;
    private const int PicturePadding = 4;
    private const int WhiteSpotSide = 8;
    // After the glow, which hides what is behind it.
    private const int AfterGlowQueue = 3014;

    private static readonly Vector3 BehindTheHand = new(0, 0.3f, -0.4f);

    private readonly NativeSaber drawing;
    private readonly PaintedMesh painted;
    private readonly Texture2D? picture;
    private readonly SaberGlow? ownGlow;
    private readonly SaberGlow? otherGlow;
    private readonly byte[] colors;
    private readonly int[] triangles;

    // Closes the drawing with itself. Without a look the shining parts are painted like the others.
    public SaberModel(NativeSaber drawing, GlowLook? look, Transform parent)
    {
        this.drawing = drawing;
        picture = CombinePictures(drawing.ReadTextures(), out TextureArea[] areas);
        drawing.LayOut(areas, look != null);
        colors = new byte[drawing.CornerCount * NativeSaber.NumbersPerColor];
        triangles = new int[drawing.IndexCount];
        painted = new PaintedMesh("AutoChartSaber", parent);
        painted.SetQueue(AfterGlowQueue);
        ShowCorners();
        SortFrom(BehindTheHand);
        if (look != null)
        {
            painted.SetLayer(look.Layer);
            ownGlow = GlowOf(drawing.ReadGlow(true), look);
            otherGlow = GlowOf(drawing.ReadGlow(false), look);
        }
    }

    // False once the game has destroyed it.
    public bool IsAlive => painted.IsAlive;

    public Transform Transform => painted.Transform;

    // The colour of the saber's hand and that of the other one.
    public void SetColors(SaberColor own, SaberColor other)
    {
        drawing.ReadColors(own, other, colors);
        fixed (byte* first = colors)
        {
            painted.SetColors(first, drawing.CornerCount);
        }
        ownGlow?.SetColor(ColorOf(own));
        otherGlow?.SetColor(ColorOf(other));
    }

    // The same, but see-through, for a saber without a look. 0 is invisible.
    public void SetFaintColors(SaberColor own, SaberColor other, float opacity)
    {
        drawing.ReadColors(own, other, colors);
        byte alpha = (byte)Mathf.RoundToInt(opacity * byte.MaxValue);
        for (int index = NativeSaber.NumbersPerColor - 1; index < colors.Length; index += NativeSaber.NumbersPerColor)
        {
            colors[index] = alpha;
        }
        fixed (byte* first = colors)
        {
            painted.SetColors(first, drawing.CornerCount);
        }
    }

    public void SetShown(bool isShown)
    {
        painted.SetShown(isShown);
    }

    // Draws it over the menu panel it belongs to.
    public void DrawOverPanel()
    {
        Canvas canvas = Transform.GetComponentInParent<Canvas>(true);
        if (canvas == null)
        {
            return;
        }
        int order = canvas.sortingOrder + 1;
        painted.SetOrder(order);
        ownGlow?.SetOrder(order);
        otherGlow?.SetOrder(order);
    }

    // Its triangles have to be painted from back to front for the player's eye.
    public void Follow()
    {
        Camera camera = Camera.main;
        if (camera != null)
        {
            SortFrom(Transform.InverseTransformPoint(camera.transform.position));
        }
    }

    // The eye is in the saber's own space.
    public void SortFrom(Vector3 eye)
    {
        drawing.SortTriangles(eye.x, eye.y, eye.z, triangles);
        fixed (int* first = triangles)
        {
            painted.SetTriangles(first, triangles.Length);
        }
    }

    public void Dispose()
    {
        ownGlow?.Dispose();
        otherGlow?.Dispose();
        painted.Dispose();
        drawing.Dispose();
        if (picture != null)
        {
            Object.Destroy(picture);
        }
    }

    private static Color ColorOf(SaberColor color)
    {
        return new Color(color.Red, color.Green, color.Blue, 1);
    }

    // The last area is a white spot, for parts without a texture. Null if there are no textures at all.
    private static Texture2D? CombinePictures(byte[][] files, out TextureArea[] areas)
    {
        areas = new TextureArea[1];
        if (files.Length == 0)
        {
            return null;
        }
        Texture2D[] parts = files.Select(PictureOf).Append(WhiteSpot()).ToArray();
        var combined = new Texture2D(2, 2);
        areas = combined.PackTextures(parts, PicturePadding, MaxPictureSide).Select(AreaOf).ToArray();
        Array.ForEach(parts, Object.Destroy);
        // Only its middle, so that no neighbour shines through its edge.
        TextureArea spot = areas[areas.Length - 1];
        areas[areas.Length - 1] = new TextureArea { X = spot.X + (spot.Width / 2), Y = spot.Y + (spot.Height / 2) };
        return combined;
    }

    private static Texture2D PictureOf(byte[] file)
    {
        var part = new Texture2D(2, 2);
        part.LoadImage(file);
        return part;
    }

    private static Texture2D WhiteSpot()
    {
        var spot = new Texture2D(WhiteSpotSide, WhiteSpotSide);
        spot.SetPixels32(Enumerable.Repeat(new Color32(255, 255, 255, 255), WhiteSpotSide * WhiteSpotSide).ToArray());
        spot.Apply();
        return spot;
    }

    private static TextureArea AreaOf(Rect rect)
    {
        return new TextureArea { X = rect.x, Y = rect.y, Width = rect.width, Height = rect.height };
    }

    private SaberGlow? GlowOf(GlowShape shape, GlowLook look)
    {
        if (shape.Positions.Length == 0)
        {
            return null;
        }
        return new SaberGlow(shape, look, Transform);
    }

    private void ShowCorners()
    {
        float[] positions = new float[drawing.CornerCount * NativeSaber.NumbersPerPosition];
        float[] places = new float[drawing.CornerCount * NativeSaber.NumbersPerTexturePlace];
        drawing.ReadCorners(positions, places);
        fixed (float* first = positions)
        {
            painted.SetCorners(first, drawing.CornerCount);
        }
        if (picture == null)
        {
            return;
        }
        IEnumerable<Vector2> places2d = Enumerable.Range(0, drawing.CornerCount)
            .Select(corner => new Vector2(places[corner * 2], places[(corner * 2) + 1]));
        painted.SetTexture(picture, places2d.ToArray());
    }
}

// The saber of both hands.
internal sealed class SaberPair : IDisposable
{
    private SaberPair(SaberModel left, SaberModel right)
    {
        Left = left;
        Right = right;
    }

    public SaberModel Left { get; }

    public SaberModel Right { get; }

    public bool IsAlive => Left.IsAlive && Right.IsAlive;

    // Null for the game's saber.
    public static SaberPair? Open(string folder, SaberChoice choice, GlowLook? look, Transform leftParent, Transform rightParent)
    {
        NativeSaber? left = NativeSaber.Open(folder, choice);
        NativeSaber? right = NativeSaber.Open(folder, choice);
        if (left == null || right == null)
        {
            return null;
        }
        return new SaberPair(new SaberModel(left, look, leftParent), new SaberModel(right, look, rightParent));
    }

    public void SetColors(SaberColors colors)
    {
        Left.SetColors(colors.Left, colors.Right);
        Right.SetColors(colors.Right, colors.Left);
    }

    public void SetFaintColors(SaberColors colors, float opacity)
    {
        Left.SetFaintColors(colors.Left, colors.Right, opacity);
        Right.SetFaintColors(colors.Right, colors.Left, opacity);
    }

    public void SetShown(bool isShown)
    {
        Left.SetShown(isShown);
        Right.SetShown(isShown);
    }

    public void Dispose()
    {
        Left.Dispose();
        Right.Dispose();
    }
}
