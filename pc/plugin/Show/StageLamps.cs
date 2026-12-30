using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Native;
using UnityEngine;

namespace AutoChart.Show;

// The lamps of the objects of the stage that a show changes.
internal sealed class StageLamps
{
    private const int FramesToStart = 2;

    private readonly List<LitObject> objects = new();
    private readonly Dictionary<Transform, LitObject> byPlace = new();
    // The manager knows only lights that have started and are switched on.
    private int framesUntilLook;
    private float shownStageBrightness = 1;

    // Only a relit object takes the show's colour and brightness; the haze of its tubes follows the show in any case.
    public void Add(StageTarget target, bool isRelit)
    {
        var added = new LitObject(target, isRelit);
        if (!isRelit && added.Tubes.Count == 0)
        {
            return;
        }
        byPlace.Add(target.Place, added);
        objects.Add(added);
    }

    // Before the manager tells that its lights have changed.
    public void Light(float stageBrightness, LightWithIdManager manager)
    {
        if (objects.Count == 0)
        {
            return;
        }
        bool haveNewLamps = LookForLamps(manager);
        bool haveAllChanged = haveNewLamps || manager._didChangeSomeColorsThisFrame || stageBrightness != shownStageBrightness;
        shownStageBrightness = stageBrightness;
        foreach (LitObject lit in objects)
        {
            lit.Light(haveAllChanged, stageBrightness);
        }
    }

    // Gives the lamps back to the game.
    public void Restore()
    {
        objects.ForEach(lit => lit.Restore());
    }

    // Null for a light that belongs to no object.
    private static Transform? PlaceOf(ILightWithId light)
    {
        if (light is LightWithIdMonoBehaviour lamp && lamp != null)
        {
            return lamp.transform;
        }
        if (light is LightWithIds.LightWithId part && part._parentLightWithIds != null)
        {
            return part._parentLightWithIds.transform;
        }
        return null;
    }

    // True in the frame in which it has found new ones.
    private bool LookForLamps(LightWithIdManager manager)
    {
        if (framesUntilLook == 0)
        {
            if (objects.Exists(lit =>!lit.HasLamps && lit.CanBeSeen))
            {
                framesUntilLook = FramesToStart;
            }
            return false;
        }
        framesUntilLook--;
        if (framesUntilLook > 0)
        {
            return false;
        }
        FindLamps(manager);
        return true;
    }

    private void FindLamps(LightWithIdManager manager)
    {
        AddAllLamps(manager._oldMapping);
        if (manager._newMapping != null)
        {
            Array.ForEach(manager._newMapping, AddAllLamps);
        }
        objects.ForEach(lit => lit.HasLamps = lit.HasLamps || lit.CanBeSeen);
    }

    private void AddAllLamps(LightWithIdManager.LightMapData?[]? lights)
    {
        if (lights == null)
        {
            return;
        }
        foreach (LightWithIdManager.LightMapData? data in lights.Where(data => data != null && data.lightInstances != null))
        {
            AddLamps(data!);
        }
    }

    private void AddLamps(LightWithIdManager.LightMapData data)
    {
        foreach (ILightWithId light in data.lightInstances)
        {
            Transform? place = PlaceOf(light);
            if (place != null)
            {
                AddLamp(new Lamp(light, place, data));
            }
        }
    }

    private void AddLamp(Lamp lamp)
    {
        for (Transform above = lamp.Place; above != null; above = above.parent)
        {
            if (byPlace.TryGetValue(above, out LitObject lit) && !lit.HasLamps && lit.CanBeSeen)
            {
                lit.Lamps.Add(lamp);
            }
        }
    }

    private readonly struct Lamp
    {
        public Lamp(ILightWithId light, Transform place, LightWithIdManager.LightMapData data)
        {
            Light = light;
            Place = place;
            Data = data;
        }

        public ILightWithId Light { get; }

        // The object of the light, so it tells whether that is still there.
        public Transform Place { get; }

        // Holds the colour the game gives it.
        public LightWithIdManager.LightMapData Data { get; }
    }

    private struct Lighting : IEquatable<Lighting>
    {
        public static readonly Lighting Usual = new() { Glow = 1 };

        // Missing if the show leaves the lamps as they are.
        public float? Brightness;
        public Color? Color;
        public float Glow;

        public readonly bool Equals(Lighting other)
        {
            return Brightness == other.Brightness && Color == other.Color && Glow == other.Glow;
        }
    }

    private sealed class LitObject
    {
        private readonly StageTarget target;
        private readonly bool isRelit;
        private Lighting shown = Lighting.Usual;

        public LitObject(StageTarget target, bool isRelit)
        {
            this.target = target;
            this.isRelit = isRelit;
            HasLamps = !isRelit;
            Tubes = target.Object.GetComponentsInChildren<TubeBloomPrePassLight>(true)
                .Select(tube => (tube, tube.bloomFogIntensityMultiplier))
                .ToList();
        }

        public List<Lamp> Lamps { get; } = new();

        // With the haze they usually have.
        public List<(TubeBloomPrePassLight Light, float UsualGlow)> Tubes { get; }

        // Whether its lamps have been looked for since it could first be seen, or need not be.
        public bool HasLamps { get; set; }

        public bool CanBeSeen => shown.Brightness is not <= 0;

        public void Light(bool haveAllChanged, float stageBrightness)
        {
            Lighting lighting = CurrentLighting();
            bool isUntouched = lighting.Equals(Lighting.Usual) && shown.Equals(Lighting.Usual);
            if (isUntouched || (!haveAllChanged && lighting.Equals(shown)))
            {
                return;
            }
            SetGlow(lighting.Glow);
            shown = lighting;
            foreach (Lamp lamp in Lamps)
            {
                SetColor(lamp, lighting, stageBrightness);
            }
        }

        public void Restore()
        {
            SetGlow(1);
            foreach (Lamp lamp in Lamps)
            {
                SetColor(lamp, Lighting.Usual, 1);
            }
        }

        // The game keeps the brightness of a light in the alpha value of its colour.
        private static void SetColor(Lamp lamp, Lighting lighting, float stageBrightness)
        {
            if (lamp.Place == null || !lamp.Light.isRegistered)
            {
                return;
            }
            Color color = lamp.Data.color;
            if (lighting.Color is Color own)
            {
                color = own;
            }
            color.a = lighting.Brightness.GetValueOrDefault(color.a) * stageBrightness;
            lamp.Light.ColorWasSet(color);
        }

        private Lighting CurrentLighting()
        {
            TargetState state = target.State;
            var lighting = new Lighting { Glow = state.Glow };
            if (isRelit && state.Has(TargetFlags.HasBrightness))
            {
                lighting.Brightness = state.Brightness;
            }
            if (isRelit && state.Has(TargetFlags.HasColor))
            {
                lighting.Color = new Color(state.Color.Red, state.Color.Green, state.Color.Blue, 1);
            }
            return lighting;
        }

        private void SetGlow(float glow)
        {
            if (glow == shown.Glow)
            {
                return;
            }
            foreach ((TubeBloomPrePassLight light, float usualGlow) in Tubes.Where(tube => tube.Light != null))
            {
                light.bloomFogIntensityMultiplier = usualGlow * glow;
            }
        }
    }
}
