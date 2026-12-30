using System;
using System.Collections.Generic;
using System.IO;
using BeatSaberMarkupLanguage;
using UnityEngine;
using Object = UnityEngine.Object;

namespace AutoChart.Game;

// Pictures from files. Only the ones shown last stay in memory.
internal sealed class SpriteCache : IDisposable
{
    private const int Capacity = 120;

    private readonly Dictionary<string, Sprite> sprites = new();
    // The one shown last is at the end.
    private readonly LinkedList<string> order = new();

    public Sprite Load(string file)
    {
        if (sprites.TryGetValue(file, out Sprite known) && known != null)
        {
            order.Remove(file);
            order.AddLast(file);
            return known;
        }
        Sprite sprite = Read(file);
        order.Remove(file);
        order.AddLast(file);
        sprites[file] = sprite;
        DropOldest();
        return sprite;
    }

    public void Dispose()
    {
        foreach (Sprite sprite in sprites.Values)
        {
            Drop(sprite);
        }
        sprites.Clear();
        order.Clear();
    }

    private static Sprite Read(string file)
    {
        var texture = new Texture2D(2, 2, TextureFormat.RGBA32, true);
        if (!File.Exists(file) || !texture.LoadImage(File.ReadAllBytes(file), true))
        {
            Object.Destroy(texture);
            return Utilities.ImageResources.BlankSprite;
        }
        texture.wrapMode = TextureWrapMode.Clamp;
        return Utilities.LoadSpriteFromTexture(texture);
    }

    private static void Drop(Sprite sprite)
    {
        if (sprite == null || sprite == Utilities.ImageResources.BlankSprite)
        {
            return;
        }
        Object.Destroy(sprite.texture);
        Object.Destroy(sprite);
    }

    private void DropOldest()
    {
        if (order.Count <= Capacity)
        {
            return;
        }
        string oldest = order.First.Value;
        order.RemoveFirst();
        Drop(sprites[oldest]);
        sprites.Remove(oldest);
    }
}
