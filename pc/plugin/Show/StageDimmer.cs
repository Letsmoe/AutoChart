using System;
using System.Collections.Generic;
using System.Linq;
using UnityEngine;
using Object = UnityEngine.Object;

namespace AutoChart.Show;

// Makes the lights of the running level's stage darker, down to a stage that is not there.
internal sealed class StageDimmer : IDisposable
{
    private const string StageName = "Environment";
    private const string PlatformName = "PlayersPlace";

    private readonly Renderer[] stage;
    // Only what was switched on before.
    private readonly List<Renderer> hidden = new();
    private float brightness = 1;
    private float shownBrightness = 1;
    // Whose lights are darker than the game wants them.
    private LightWithIdManager? dimmed;

    // Finds what belongs to the stage, so it has to be loaded.
    public StageDimmer()
    {
        GameObject root = GameObject.Find(StageName);
        stage = [];
        if (root != null)
        {
            stage = Object.FindObjectsByType<Renderer>(FindObjectsInactive.Include, FindObjectsSortMode.None)
                .Where(renderer => renderer.gameObject.scene == root.scene && !IsPartOfPlatform(renderer) && !IsPartOfDisplay(renderer))
                .ToArray();
        }
    }

    // From 0 to 1. At 0 everything but the player's platform and the displays disappears.
    public void SetBrightness(float value)
    {
        if (value == brightness)
        {
            return;
        }
        if (value == 0)
        {
            HideStage();
        }
        if (brightness == 0)
        {
            ShowStage();
        }
        brightness = value;
    }

    // Before the manager tells that its lights have changed. It keeps their full colours, only the lights get darker.
    public void DimLights(LightWithIdManager manager)
    {
        bool isUndimmed = brightness == 1 && shownBrightness == 1;
        bool isUnchanged = brightness == shownBrightness && !manager._didChangeSomeColorsThisFrame;
        if (isUndimmed || isUnchanged)
        {
            return;
        }
        dimmed = manager;
        DimAll(manager._oldMapping);
        if (manager._newMapping != null)
        {
            Array.ForEach(manager._newMapping, DimAll);
        }
        manager._didChangeSomeColorsThisFrame = true;
        shownBrightness = brightness;
    }

    // Lights again what is still there, because a level goes on without a show that fails.
    public void Dispose()
    {
        SetBrightness(1);
        if (dimmed != null)
        {
            DimLights(dimmed);
        }
    }

    private static bool IsPartOfPlatform(Renderer renderer)
    {
        for (Transform place = renderer.transform; place != null; place = place.parent)
        {
            if (place.name == PlatformName)
            {
                return true;
            }
        }
        return false;
    }

    private static bool IsPartOfDisplay(Renderer renderer)
    {
        return renderer.GetComponentInParent<Canvas>(true) != null;
    }

    private void DimAll(LightWithIdManager.LightMapData?[]? lights)
    {
        if (lights != null)
        {
            Array.ForEach(lights, DimLight);
        }
    }

    private void DimLight(LightWithIdManager.LightMapData? light)
    {
        if (light == null || !light.hasColor || light.lightInstances == null)
        {
            return;
        }
        Color color = light.color;
        color.a *= brightness;
        if (brightness == 0)
        {
            color = Color.clear;
        }
        foreach (ILightWithId instance in light.lightInstances)
        {
            if (instance != null && instance.isRegistered)
            {
                instance.ColorWasSet(color);
            }
        }
    }

    private void HideStage()
    {
        hidden.AddRange(stage.Where(renderer => renderer != null && renderer.enabled));
        hidden.ForEach(renderer => renderer.enabled = false);
    }

    private void ShowStage()
    {
        foreach (Renderer renderer in hidden.Where(renderer => renderer != null))
        {
            renderer.enabled = true;
        }
        hidden.Clear();
    }
}
