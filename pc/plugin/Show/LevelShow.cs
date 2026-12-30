using System;
using System.Collections.Generic;
using System.Diagnostics;
using AutoChart.Native;
using UnityEngine;
using UnityEngine.XR;
using Zenject;
using Logger = IPA.Logging.Logger;

namespace AutoChart.Show;

// Shows a level's light show on the stage of the running level.
internal sealed unsafe class LevelShow : IDisposable
{
    private const float UsualFrameRate = 90;

    private readonly NativeShow show;
    private readonly StageReader stage;
    private readonly StageObjects objects;
    // Both only if the show changes them.
    private readonly StageDimmer? dimmer;
    private readonly StageFog? fog;
    // Null if the game cannot draw instances.
    private readonly PieceInstances? instances;
    private readonly PaintedMesh painted;
    private readonly int layer;
    // Goes on at the same speed however fast the song is played.
    private readonly Stopwatch clock = Stopwatch.StartNew();
    private float stageBrightness = 1;

    // The stage has to be loaded and started. It is read before it has duplicates, and dimmed with them.
    // What is drawn is gone with the level that parent belongs to.
    public LevelShow(NativeShow show, ColorScheme colors, Transform parent, DiContainer container, Logger logger)
    {
        this.show = show;
        layer = parent.gameObject.layer;
        stage = new StageReader(colors);
        stage.Moment.FrameSeconds = 1 / FrameRate();
        objects = new StageObjects(show, container);
        instances = PieceInstances.Create();
        show.SetStage(instances != null, stage.LampGroups);
        painted = new PaintedMesh("AutoChartShow", null);
        painted.Transform.SetParent(parent, true);
        if (show.Description.ChangesBrightness)
        {
            dimmer = new StageDimmer();
        }
        if (show.Description.ChangesFog)
        {
            fog = new StageFog();
        }
        logger.Info($"The stage has {stage.Summary}. {1 / stage.Moment.FrameSeconds:0} frames a second are wanted");
        logger.Info($"The show has {show.Description.ElementCount} elements in {show.Description.CopyCount} copies and changes "
            + $"{objects.Summary}. {objects.MissingElements} elements name objects this stage does not have");
        logger.Info($"Pieces are drawn as instances: {instances != null}");
    }

    // False once the level is gone.
    public bool IsAlive => painted.IsAlive;

    // In every frame.
    public void Update(float songSeconds)
    {
        stage.Look();
        stage.Moment.SongSeconds = songSeconds;
        stage.Moment.ClockSeconds = clock.Elapsed.TotalSeconds;
        stage.Moment.LastFrameSeconds = Time.unscaledDeltaTime;
        ShowFrame frame = show.Update(stage.Moment);
        stageBrightness = frame.StageBrightness;
        objects.Apply(in frame);
        dimmer?.SetBrightness(stageBrightness);
        fog?.Apply(in frame);
        instances?.Draw(in frame, layer);
        Paint(in frame);
    }

    // Before the manager tells that its lights have changed.
    public void Light(LightWithIdManager manager)
    {
        dimmer?.DimLights(manager);
        objects.Light(stageBrightness, manager);
    }

    // After the game has moved its rings or a box.
    public void FollowRings()
    {
        objects.FollowRings();
    }

    public void FollowBox(ParametricBoxController box)
    {
        objects.FollowBox(box);
    }

    // Puts the stage back, because a level goes on without a show that fails.
    public void Dispose()
    {
        painted.Dispose();
        instances?.Dispose();
        fog?.Dispose();
        dimmer?.Dispose();
        objects.Dispose();
        show.Dispose();
    }

    private static float FrameRate()
    {
        var displays = new List<XRDisplaySubsystem>();
        SubsystemManager.GetSubsystems(displays);
        foreach (XRDisplaySubsystem display in displays)
        {
            if (display.running && display.TryGetDisplayRefreshRate(out float rate) && rate > 0)
            {
                return rate;
            }
        }
        return UsualFrameRate;
    }

    private void Paint(in ShowFrame frame)
    {
        painted.SetShown(frame.IndexCount > 0);
        if (frame.HasNewCorners != 0)
        {
            painted.SetCorners(frame.Corners, frame.CornerCount);
        }
        if (frame.HasNewColors != 0)
        {
            painted.SetColors(frame.CornerColors, frame.CornerCount);
        }
        if (frame.HasNewIndices != 0)
        {
            painted.SetTriangles(frame.Indices, frame.IndexCount);
        }
    }
}
