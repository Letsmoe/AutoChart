using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Native;
using UnityEngine;
using UnityEngine.Rendering;
using Object = UnityEngine.Object;

namespace AutoChart.Sabers;

// How the game's own sabers shine.
internal sealed class GlowLook
{
    private const string GlowingEdgesName = "SaberGlowingEdges";
    private const string GlowMaterialName = "GlowSaberInstancedLW";
    private const string UsualColorProperty = "_Color";

    private GlowLook(Material material, IReadOnlyList<Tint> tints, int layer)
    {
        Material = material;
        Tints = tints;
        Layer = layer;
    }

    public Material Material { get; }

    public IReadOnlyList<Tint> Tints { get; }

    public int Layer { get; }

    // Null if the game's saber looks different from what is known.
    public static GlowLook? Of(SaberModelController gameSaber)
    {
        MeshRenderer? edges = gameSaber.GetComponentsInChildren<MeshRenderer>(true)
            .FirstOrDefault(renderer => renderer.name == GlowingEdgesName);
        if (edges == null || edges.sharedMaterial == null)
        {
            return null;
        }
        return new GlowLook(edges.sharedMaterial, TintsOf(gameSaber, edges), edges.gameObject.layer);
    }

    // Null while the game has not loaded the material.
    public static GlowLook? OfMenu(int layer)
    {
        Material? material = Resources.FindObjectsOfTypeAll<Material>().FirstOrDefault(candidate => candidate.name == GlowMaterialName);
        if (material == null)
        {
            return null;
        }
        return new GlowLook(material, UsualTints(material), layer);
    }

    // What the game does to these edges to give them the colour of the hand.
    private static IReadOnlyList<Tint> TintsOf(SaberModelController gameSaber, MeshRenderer edges)
    {
        SetSaberGlowColor? source = gameSaber.GetComponentsInChildren<SetSaberGlowColor>(true)
            .FirstOrDefault(candidate => candidate._meshRenderer == edges);
        if (source == null || source._propertyTintColorPairs == null)
        {
            return UsualTints(edges.sharedMaterial);
        }
        return source._propertyTintColorPairs.Select(pair => new Tint(pair.property, pair.tintColor)).ToList();
    }

    private static IReadOnlyList<Tint> UsualTints(Material material)
    {
        float strength = 1;
        if (material.HasProperty(UsualColorProperty))
        {
            strength = material.GetColor(UsualColorProperty).a;
        }
        return new[] { new Tint(UsualColorProperty, new Color(1, 1, 1, strength)) };
    }

    public readonly struct Tint
    {
        public Tint(string property, Color share)
        {
            Property = property;
            Share = share;
        }

        public string Property { get; }

        public Color Share { get; }
    }
}

// The parts of a saber that shine in one colour, drawn with the game's own material for that.
internal sealed class SaberGlow : IDisposable
{
    private readonly GameObject shining;
    private readonly Mesh mesh;
    private readonly MeshRenderer renderer;
    private readonly GlowLook look;

    public SaberGlow(GlowShape shape, GlowLook look, Transform parent)
    {
        this.look = look;
        mesh = MeshOf(shape);
        shining = new GameObject("AutoChartSaberGlow") { layer = look.Layer };
        shining.transform.SetParent(parent, false);
        shining.AddComponent<MeshFilter>().sharedMesh = mesh;
        renderer = shining.AddComponent<MeshRenderer>();
        renderer.sharedMaterial = look.Material;
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        renderer.receiveShadows = false;
    }

    public void SetColor(Color color)
    {
        var block = new MaterialPropertyBlock();
        foreach (GlowLook.Tint tint in look.Tints)
        {
            Color share = tint.Share;
            block.SetColor(tint.Property, new Color(color.r * share.r, color.g * share.g, color.b * share.b, share.a));
        }
        renderer.SetPropertyBlock(block);
    }

    public void SetOrder(int order)
    {
        renderer.sortingOrder = order;
    }

    public void Dispose()
    {
        Object.Destroy(shining);
        Object.Destroy(mesh);
    }

    private static Mesh MeshOf(GlowShape shape)
    {
        int count = shape.Positions.Length / NativeSaber.NumbersPerPosition;
        var mesh = new Mesh { indexFormat = IndexFormat.UInt32, vertices = VectorsOf(shape.Positions), normals = VectorsOf(shape.Normals) };
        // The material reads both; these values leave it as it is.
        mesh.uv = Enumerable.Repeat(new Vector2(0.5f, 0.5f), count).ToArray();
        mesh.colors = Enumerable.Repeat(Color.white, count).ToArray();
        mesh.triangles = Enumerable.Range(0, count).ToArray();
        mesh.RecalculateBounds();
        return mesh;
    }

    private static Vector3[] VectorsOf(float[] numbers)
    {
        var vectors = new Vector3[numbers.Length / NativeSaber.NumbersPerPosition];
        for (int index = 0; index < vectors.Length; index++)
        {
            int first = index * NativeSaber.NumbersPerPosition;
            vectors[index] = new Vector3(numbers[first], numbers[first + 1], numbers[first + 2]);
        }
        return vectors;
    }
}
