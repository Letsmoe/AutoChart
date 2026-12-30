using System;
using System.Collections.Generic;
using AutoChart.Game;
using AutoChart.Logic;
using AutoChart.Native;
using BeatSaberMarkupLanguage;
using UnityEngine;
using Zenject;
using Logger = IPA.Logging.Logger;
using Object = UnityEngine.Object;

namespace AutoChart.Sabers;

// Photographs sabers for the list, one after the other, so that the menu does not stand still.
internal sealed class SaberPictures : ITickable, IDisposable
{
    private const int PictureSide = 128;
    private const int DepthBits = 24;
    private const float PauseSeconds = 0.05f;

    // The handle and the lower blade, in metres: a whole saber would be a thin line.
    private const float MiddleOfPicture = 0.14f;
    private const float HalfHeight = 0.27f;
    private const float EyeDistance = 1;
    // Degrees between the blade and the picture's lower edge.
    private const float Slope = 45;

    // Far below the menu, where nothing else is.
    private static readonly Vector3 Studio = new(0, -300, 0);
    private static readonly Vector3 Eye = new(EyeDistance, 0, MiddleOfPicture);
    private static readonly Color Background = new(0.05f, 0.06f, 0.1f, 1);

    private readonly SaberLibrary library;
    private readonly Logger logger;
    // By saber; null for one that could not be photographed.
    private readonly Dictionary<string, Sprite?> taken = new();
    private readonly List<SaberChoice> wanted = new();
    private float nextAt;

    public SaberPictures(ModServices services, Logger logger)
    {
        library = services.Sabers;
        this.logger = logger;
    }

    // All pictures that were asked for are there.
    public event Action? Taken;

    // Null while there is none, and for sabers without a model.
    public Sprite? Of(SaberChoice choice)
    {
        if (taken.TryGetValue(choice.Key, out Sprite? picture))
        {
            return picture;
        }
        bool isWanted = wanted.Exists(other => other.IsSame(choice));
        if (!isWanted && library.FolderOf(choice).Length > 0)
        {
            wanted.Add(choice);
            nextAt = Time.unscaledTime + PauseSeconds;
        }
        return null;
    }

    public void Tick()
    {
        if (wanted.Count == 0 || Time.unscaledTime < nextAt)
        {
            return;
        }
        SaberChoice choice = wanted[0];
        wanted.RemoveAt(0);
        taken[choice.Key] = TryPhotograph(choice);
        nextAt = Time.unscaledTime + PauseSeconds;
        if (wanted.Count == 0)
        {
            Taken?.Invoke();
        }
    }

    public void Dispose()
    {
        foreach (Sprite? picture in taken.Values)
        {
            if (picture != null)
            {
                Object.Destroy(picture.texture);
                Object.Destroy(picture);
            }
        }
        taken.Clear();
    }

    private static Sprite Photograph(NativeSaber drawing, SaberColors colors)
    {
        var holder = new GameObject("AutoChartSaberStudio");
        holder.transform.position = Studio;
        SaberModel? model = null;
        try
        {
            model = new SaberModel(drawing, GlowLook.OfMenu(holder.layer), holder.transform);
            model.SetColors(colors.Right, colors.Left);
            model.SortFrom(Eye);
            Sprite picture = Utilities.LoadSpriteFromTexture(Develop(NewCamera(holder.transform)));
            picture.texture.hideFlags = HideFlags.DontUnloadUnusedAsset;
            picture.hideFlags = HideFlags.DontUnloadUnusedAsset;
            return picture;
        }
        finally
        {
            model?.Dispose();
            Object.Destroy(holder);
        }
    }

    private static Camera NewCamera(Transform saber)
    {
        var holder = new GameObject("AutoChartSaberCamera");
        holder.transform.SetParent(saber, false);
        holder.transform.localPosition = Eye;
        holder.transform.localRotation = Quaternion.Euler(0, -90, 0) * Quaternion.Euler(0, 0, -Slope);
        Camera camera = holder.AddComponent<Camera>();
        camera.enabled = false;
        camera.stereoTargetEye = StereoTargetEyeMask.None;
        camera.clearFlags = CameraClearFlags.SolidColor;
        camera.backgroundColor = Background;
        camera.orthographic = true;
        camera.orthographicSize = HalfHeight;
        camera.nearClipPlane = 0.01f;
        camera.farClipPlane = 2 * EyeDistance;
        return camera;
    }

    private static Texture2D Develop(Camera camera)
    {
        RenderTexture target = RenderTexture.GetTemporary(PictureSide, PictureSide, DepthBits);
        RenderTexture before = RenderTexture.active;
        camera.targetTexture = target;
        camera.Render();
        RenderTexture.active = target;
        // Without alpha, which the sabers use for their glow.
        var picture = new Texture2D(PictureSide, PictureSide, TextureFormat.RGB24, false) { wrapMode = TextureWrapMode.Clamp };
        picture.ReadPixels(new Rect(0, 0, PictureSide, PictureSide), 0, 0);
        picture.Apply();
        RenderTexture.active = before;
        camera.targetTexture = null;
        RenderTexture.ReleaseTemporary(target);
        return picture;
    }

    private Sprite? TryPhotograph(SaberChoice choice)
    {
        try
        {
            NativeSaber? drawing = NativeSaber.Open(library.FolderOf(choice), choice);
            if (drawing == null)
            {
                return null;
            }
            return Photograph(drawing, library.Shelf.UsualColors);
        }
        catch (Exception failure)
        {
            logger.Error("A saber has no picture");
            logger.Error(failure);
            return null;
        }
    }
}
