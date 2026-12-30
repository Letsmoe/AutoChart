using System;
using System.Collections.Generic;
using AutoChart.Logic;
using AutoChart.Native;
using BeatSaberMarkupLanguage;
using UnityEngine;
using Object = UnityEngine.Object;

namespace AutoChart.Game;

// What stands for players in lists and on cards.
internal sealed class PlayerPictures : IDisposable
{
    private const int Side = 192;

    private readonly Dictionary<(string Letter, uint Color), Sprite> drawn = new();

    public Sprite Of(Person person)
    {
        (string Letter, uint Color) key = (person.Letter, person.Color);
        if (drawn.TryGetValue(key, out Sprite known) && known != null)
        {
            return known;
        }
        Sprite sprite = Draw(person);
        drawn[key] = sprite;
        return sprite;
    }

    public void Dispose()
    {
        foreach (Sprite sprite in drawn.Values)
        {
            Drop(sprite);
        }
        drawn.Clear();
    }

    private static Sprite Draw(Person person)
    {
        byte[]? pixels = NativePicture.DrawPlayer(char.ConvertToUtf32(person.Letter, 0), person.Color, Side);
        if (pixels == null)
        {
            return Utilities.ImageResources.BlankSprite;
        }
        var texture = new Texture2D(Side, Side, TextureFormat.RGBA32, true) { wrapMode = TextureWrapMode.Clamp };
        texture.SetPixelData(pixels, 0);
        texture.Apply(true, true);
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
}
