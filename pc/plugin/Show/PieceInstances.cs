using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Native;
using UnityEngine;
using UnityEngine.Rendering;
using Object = UnityEngine.Object;

namespace AutoChart.Show;

// Draws many pieces that differ in place and colour with one call, with the shaders of the game's own lights.
internal sealed unsafe class PieceInstances : IDisposable
{
    // The game takes no more at once.
    private const int MostInOneCall = 1023;
    private const int TestSize = 8;
    private const int PlateKind = 3;

    private static readonly int ColorProperty = Shader.PropertyToID("_Color");
    // What the game can do does not change while it runs.
    private static bool? isKnownToWork;

    // The one that shines through what is behind it, and the one that hides it.
    private readonly Material[] materials;
    // By detail and kind, made when they are needed.
    private readonly Dictionary<(int Detail, int Kind), Mesh> meshes = new();
    private readonly MaterialPropertyBlock block = new();
    // The game copies them; new ones in every frame would make its garbage collector stop the level.
    private readonly Matrix4x4[] matrices = new Matrix4x4[MostInOneCall];
    private readonly Vector4[] colors = new Vector4[MostInOneCall];

    private PieceInstances(Shader light, Shader opaque)
    {
        materials = [NewMaterial(light), NewMaterial(opaque)];
        materials[0].EnableKeyword("MULTIPLY_COLOR_WITH_ALPHA");
    }

    // Null if this game cannot: its shaders may have been built without that ability, which only drawing shows.
    public static PieceInstances? Create()
    {
        if (isKnownToWork == false)
        {
            return null;
        }
        Shader? light = ShaderNamed("Custom/TransparentNeonLight");
        Shader? opaque = ShaderNamed("Custom/OpaqueNeonLight");
        if (light == null || opaque == null)
        {
            return null;
        }
        var instances = new PieceInstances(light, opaque);
        if (isKnownToWork == null)
        {
            isKnownToWork = instances.materials.All(instances.CanDraw);
        }
        if (isKnownToWork == true)
        {
            return instances;
        }
        instances.Dispose();
        return null;
    }

    // For the frame that is being made, on a layer of the game.
    public void Draw(in ShowFrame frame, int layer)
    {
        for (int index = 0; index < frame.BatchCount; index++)
        {
            DrawBatch(in frame.Batches[index], frame.Detail, layer);
        }
    }

    public void Dispose()
    {
        Array.ForEach(materials, Object.Destroy);
        foreach (Mesh mesh in meshes.Values)
        {
            Object.Destroy(mesh);
        }
    }

    private static Shader? ShaderNamed(string name)
    {
        return Resources.FindObjectsOfTypeAll<Shader>().FirstOrDefault(shader => shader.name == name);
    }

    // Nothing in the game refers to materials and meshes of the mod, so it would clear them away.
    private static Material NewMaterial(Shader shader)
    {
        return new Material(shader) { hideFlags = HideFlags.DontUnloadUnusedAsset, enableInstancing = true };
    }

    private static Mesh NewMesh(int kind, int detail)
    {
        PieceMesh piece = NativeShow.PieceMeshOf(kind, detail);
        var mesh = new Mesh { hideFlags = HideFlags.DontUnloadUnusedAsset };
        mesh.SetVertices(new ReadOnlySpan<Vector3>(piece.Corners, piece.CornerCount).ToArray());
        mesh.SetNormals(new ReadOnlySpan<Vector3>(piece.Normals, piece.CornerCount).ToArray());
        mesh.SetTriangles(new ReadOnlySpan<int>(piece.Indices, piece.IndexCount).ToArray(), 0);
        return mesh;
    }

    private static bool IsRedThenBlue(RenderTexture picture)
    {
        RenderTexture before = RenderTexture.active;
        RenderTexture.active = picture;
        var copy = new Texture2D(TestSize, TestSize);
        copy.ReadPixels(new Rect(0, 0, TestSize, TestSize), 0, 0);
        RenderTexture.active = before;
        Color left = copy.GetPixel(TestSize / 4, TestSize / 2);
        Color right = copy.GetPixel(TestSize * 3 / 4, TestSize / 2);
        Object.Destroy(copy);
        const float leastDifference = 0.1f;
        return left.r - left.b > leastDifference && right.b - right.r > leastDifference;
    }

    // Draws a picture that is red on its left half and blue on the other one. The game draws all instances alike, or
    // none, if a shader does not know them.
    private bool CanDraw(Material material)
    {
        RenderTexture picture = RenderTexture.GetTemporary(TestSize, TestSize, 16);
        matrices[0] = Matrix4x4.TRS(new Vector3(-0.5f, 0, -5), Quaternion.identity, new Vector3(1, 2, 1));
        matrices[1] = Matrix4x4.TRS(new Vector3(0.5f, 0, -5), Quaternion.identity, new Vector3(1, 2, 1));
        colors[0] = new Vector4(1, 0, 0, 1);
        colors[1] = new Vector4(0, 0, 1, 1);
        block.SetVectorArray(ColorProperty, colors);
        using var commands = new CommandBuffer();
        commands.SetRenderTarget(picture);
        commands.ClearRenderTarget(true, true, Color.clear);
        commands.SetViewProjectionMatrices(Matrix4x4.identity, Matrix4x4.Ortho(-1, 1, -1, 1, 0.1f, 10));
        commands.DrawMeshInstanced(MeshOf(PlateKind, 0), 0, material, 0, matrices, 2, block);
        Graphics.ExecuteCommandBuffer(commands);
        bool isRight = IsRedThenBlue(picture);
        RenderTexture.ReleaseTemporary(picture);
        return isRight;
    }

    private Mesh MeshOf(int kind, int detail)
    {
        if (!meshes.TryGetValue((detail, kind), out Mesh mesh))
        {
            mesh = NewMesh(kind, detail);
            meshes.Add((detail, kind), mesh);
        }
        return mesh;
    }

    private void DrawBatch(in PieceBatch batch, int detail, int layer)
    {
        Mesh mesh = MeshOf(batch.Kind, detail);
        for (int first = 0; first < batch.Count; first += MostInOneCall)
        {
            int count = Math.Min(MostInOneCall, batch.Count - first);
            Fill(in batch, first, count);
            Graphics.DrawMeshInstanced(mesh, 0, materials[batch.Material], matrices, count, block, ShadowCastingMode.Off, false, layer);
        }
    }

    private void Fill(in PieceBatch batch, int first, int count)
    {
        new ReadOnlySpan<Matrix4x4>(batch.Matrices, batch.Count).Slice(first, count).CopyTo(matrices);
        new ReadOnlySpan<Vector4>(batch.Colors, batch.Count).Slice(first, count).CopyTo(colors);
        // The size of a list is settled when it is set for the first time, so it is always the whole one.
        block.SetVectorArray(ColorProperty, colors);
    }
}
