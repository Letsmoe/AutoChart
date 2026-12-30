using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Native;
using UnityEngine;
using Object = UnityEngine.Object;

namespace AutoChart.Show;

// Looks at what the lights, rings and lasers of the running level's stage do.
internal sealed class StageReader
{
    private readonly LightWithIdManager? manager;
    private readonly TrackLaneRingsManager? ringsManager;
    private readonly LightPairRotationEventEffect[] lasers;
    private readonly LightGroup[] groups;
    private readonly LightSwitchEventEffect? anyEventLight;
    // By event type, null where the stage has none.
    private readonly int?[] eventLightIds = new int?[NativeMoment.EventCount];
    private readonly StageColors usualColors;
    private readonly StageColors boostedColors;

    // Finds them, so the stage has to be loaded, without the duplicates that a show adds.
    public StageReader(ColorScheme colors)
    {
        manager = AllOf<LightWithIdManager>().FirstOrDefault();
        ringsManager = AllOf<TrackLaneRingsManager>().FirstOrDefault();
        lasers = AllOf<LightPairRotationEventEffect>().OrderBy(laser => laser.transform.position.z).ToArray();
        groups = AllOf<LightGroup>().Where(HasLamps).OrderBy(group => group.groupId).ToArray();
        LightSwitchEventEffect[] eventLights = AllOf<LightSwitchEventEffect>();
        anyEventLight = eventLights.LastOrDefault();
        FindEventLights(eventLights);
        usualColors = ColorsOf(colors);
        boostedColors = usualColors;
        boostedColors.Left = usualColors.LeftBoost;
        boostedColors.Right = usualColors.RightBoost;
        MakeRoom();
    }

    public ShowMoment Moment { get; } = new();

    public IReadOnlyList<LampGroup> LampGroups => groups.Select(group => new LampGroup(group.groupId, group.numberOfElements)).ToList();

    public string Summary => $"{groups.Length} light groups, {Moment.RingTurns.Length} rings, {lasers.Length} pairs of lasers";

    public void Look()
    {
        LookAtColors();
        LookAtTurns();
        if (manager != null)
        {
            LookAtEventLights(manager);
            LookAtLamps(manager);
        }
    }

    private static T[] AllOf<T>()
        where T : Object
    {
        return Object.FindObjectsByType<T>(FindObjectsSortMode.None);
    }

    private static bool HasLamps(LightGroup group)
    {
        return !group.ignoreLightGroupEffectManager && group.numberOfElements > 0;
    }

    private static Rgb RgbOf(Color color)
    {
        return new Rgb(color.r, color.g, color.b);
    }

    // The game keeps the brightness of a light in the alpha value of its colour.
    private static Rgb LightOf(Color color)
    {
        return new Rgb(color.r * color.a, color.g * color.a, color.b * color.a);
    }

    private static StageColors ColorsOf(ColorScheme colors)
    {
        var found = new StageColors
        {
            Left = RgbOf(colors.environmentColor0),
            Right = RgbOf(colors.environmentColor1),
            White = RgbOf(colors.environmentColorW),
        };
        found.LeftBoost = found.Left;
        found.RightBoost = found.Right;
        if (colors.supportsEnvironmentColorBoost)
        {
            found.LeftBoost = RgbOf(colors.environmentColor0Boost);
            found.RightBoost = RgbOf(colors.environmentColor1Boost);
        }
        return found;
    }

    private static float AngleOf(LightPairRotationEventEffect.RotationData? rotation)
    {
        if (rotation == null)
        {
            return 0;
        }
        return rotation.rotationAngle;
    }

    // Stages with groups also have the components for events, but no level lights them that way.
    private void FindEventLights(LightSwitchEventEffect[] eventLights)
    {
        if (groups.Length > 0)
        {
            return;
        }
        foreach (LightSwitchEventEffect light in eventLights)
        {
            int type = (int)light.eventType;
            if (type >= 0 && type < eventLightIds.Length)
            {
                eventLightIds[type] = light.lightsId;
            }
        }
    }

    private void MakeRoom()
    {
        Moment.Lamps = new Rgb[groups.Sum(group => group.numberOfElements)];
        Moment.LeftLaserTurns = new float[lasers.Length];
        Moment.RightLaserTurns = new float[lasers.Length];
        if (ringsManager != null && ringsManager.Rings != null)
        {
            Moment.RingTurns = new float[ringsManager.Rings.Length];
        }
    }

    private void LookAtColors()
    {
        Moment.Colors = usualColors;
        if (anyEventLight != null && anyEventLight._usingBoostColors)
        {
            Moment.Colors = boostedColors;
        }
    }

    private void LookAtTurns()
    {
        for (int index = 0; index < lasers.Length; index++)
        {
            Moment.LeftLaserTurns[index] = AngleOf(lasers[index]._rotationDataL);
            Moment.RightLaserTurns[index] = AngleOf(lasers[index]._rotationDataR);
        }
        if (ringsManager == null || ringsManager.Rings == null)
        {
            return;
        }
        int ringCount = Math.Min(Moment.RingTurns.Length, ringsManager.Rings.Length);
        for (int index = 0; index < ringCount; index++)
        {
            Moment.RingTurns[index] = ringsManager.Rings[index].GetRotation();
        }
    }

    private void LookAtEventLights(LightWithIdManager lights)
    {
        for (int type = 0; type < eventLightIds.Length; type++)
        {
            if (eventLightIds[type] is int lightsId)
            {
                Moment.EventLights[type] = LightOf(lights.GetColorForId(lightsId, true));
            }
        }
    }

    private void LookAtLamps(LightWithIdManager lights)
    {
        int next = 0;
        foreach (LightGroup group in groups)
        {
            int groupId = group.groupId;
            int lampCount = group.numberOfElements;
            for (int lamp = 0; lamp < lampCount; lamp++)
            {
                Moment.Lamps[next + lamp] = LightOf(lights.GetColorForId(groupId, lamp, true));
            }
            next += lampCount;
        }
    }
}
