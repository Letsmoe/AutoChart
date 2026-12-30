using System;
using System.Runtime.CompilerServices;
using UnityEngine;
using UnityEngine.Rendering;
using Object = UnityEngine.Object;

namespace AutoChart.Show;

// An object in the game with a mesh whose corners bring their own colours. It is gone with its parent or its scene.
// Unity's own material for flat pictures draws it: it takes the corners' colours and is there without shipping a
// shader. It paints triangles over each other in their order.
internal sealed unsafe class PaintedMesh : IDisposable
{
    // Corners change without the mesh telling where it is, so it always counts as visible.
    private static readonly Bounds Everywhere = new(Vector3.zero, new Vector3(1000, 1000, 1000));

    // The game takes a picture's alpha for how much it glows, so that is left as it was.
    private const float RedGreenBlue = 14;

    private readonly GameObject painted;
    private readonly Mesh mesh = new();
    private readonly Material material;
    // The game copies them; new ones in every frame would make its garbage collector stop the level.
    private Vector3[] corners = [];
    private Color32[] colors = [];
    private int[] indices = [];

    // Without a parent the object belongs to the active scene.
    public PaintedMesh(string name, Transform? parent)
    {
        material = new Material(Canvas.GetDefaultCanvasMaterial()) { mainTexture = Texture2D.whiteTexture };
        material.SetFloat("_ColorMask", RedGreenBlue);
        material.SetFloat("unity_GUIZTestMode", (float)CompareFunction.LessEqual);
        mesh.MarkDynamic();
        mesh.indexFormat = IndexFormat.UInt32;
        painted = new GameObject(name);
        if (parent != null)
        {
            painted.transform.SetParent(parent, false);
            painted.layer = parent.gameObject.layer;
        }
        painted.AddComponent<MeshFilter>().sharedMesh = mesh;
        MeshRenderer renderer = painted.AddComponent<MeshRenderer>();
        renderer.sharedMaterial = material;
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        renderer.receiveShadows = false;
    }

    // False once the game has destroyed the object.
    public bool IsAlive => painted != null;

    public Transform Transform => painted.transform;

    // There may be more of them than before, but not fewer. Triangles need their corners to be there first.
    public void SetCorners(float* source, int count)
    {
        Fill(ref corners, source, count);
        mesh.SetVertices(corners, 0, count);
        mesh.bounds = Everywhere;
    }

    public void SetColors(byte* source, int count)
    {
        Fill(ref colors, source, count);
        mesh.SetColors(colors, 0, count);
    }

    public void SetTriangles(int* source, int count)
    {
        Fill(ref indices, source, count);
        mesh.SetTriangles(indices, 0, count, 0, false, 0);
    }

    public void SetTexture(Texture texture, Vector2[] places)
    {
        mesh.uv = places;
        material.mainTexture = texture;
    }

    public void SetShown(bool isWanted)
    {
        if (painted.activeSelf != isWanted)
        {
            painted.SetActive(isWanted);
        }
    }

    // Among what a menu panel shows, the higher the later it is drawn.
    public void SetOrder(int order)
    {
        painted.GetComponent<MeshRenderer>().sortingOrder = order;
    }

    public void SetLayer(int layer)
    {
        painted.layer = layer;
    }

    // The higher the later it is drawn.
    public void SetQueue(int queue)
    {
        material.renderQueue = queue;
    }

    // Unity keeps meshes and materials until they are destroyed themselves.
    public void Dispose()
    {
        Object.Destroy(painted);
        Object.Destroy(mesh);
        Object.Destroy(material);
    }

    private static void Fill<T>(ref T[] buffer, void* source, int count)
        where T : unmanaged
    {
        if (buffer.Length < count)
        {
            buffer = new T[count + count / 2];
        }
        fixed (T* destination = buffer)
        {
            Buffer.MemoryCopy(source, destination, (long)buffer.Length * sizeof(T), (long)count * sizeof(T));
        }
    }
}
