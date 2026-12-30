using System;
using AutoChart.Logic;
using AutoChart.Menu;
using UnityEngine;
using Logger = IPA.Logging.Logger;

namespace AutoChart.Plays;

// Changes levels as they start, and says so in them.
internal sealed class AccessibleLevel
{
    private const float SignFontSize = 12;
    private const float SignScale = 0.02f;

    // Above the far end of the track, out of the notes' way.
    private static readonly Vector3 SignPosition = new(0, 3.2f, 8);
    private static readonly Box SignBox = new(0, 0, 200, 24);
    private static readonly Color SignColor = new(1, 1, 1, 0.6f);

    private readonly Logger logger;
    private bool isSignDue;
    // The last data that was changed, so that a restart does not change it again.
    private IReadonlyBeatmapData? changedData;

    public AccessibleLevel(AccessibleRuns runs, Logger logger)
    {
        Runs = runs;
        this.logger = logger;
    }

    public AccessibleRuns Runs { get; }

    // Null when the running level is played with both hands.
    public SaberType? OnlySaber => Runs.RunOptions.Hands switch
    {
        PlayingHands.Left => SaberType.SaberA,
        PlayingHands.Right => SaberType.SaberB,
        _ => null,
    };

    public void Begin(in BeatmapKey key)
    {
        Runs.Begin(key.characteristic == BeatmapCharacteristic.OneSaber);
        changedData = null;
    }

    // A failure leaves the level as it is; its score does not count either way.
    public void Change(GameplayCoreSceneSetupData? setup)
    {
        if (!Runs.IsRunChanged || setup == null)
        {
            return;
        }
        isSignDue = true;
        if (setup.transformedBeatmapData is not BeatmapData data || ReferenceEquals(data, changedData))
        {
            return;
        }
        try
        {
            changedData = BeatmapAdapter.Adapt(data, Runs.RunOptions, setup.beatmapKey.difficulty);
            setup.transformedBeatmapData = changedData;
        }
        catch (Exception failure)
        {
            logger.Error("Could not change the level");
            logger.Error(failure);
        }
    }

    public void ShowSign(Transform level)
    {
        if (!isSignDue)
        {
            return;
        }
        isSignDue = false;
        Transform sign = WorldCanvas.Create("AutoChartSign", level, SignScale);
        sign.position = SignPosition;
        Widgets.AddText(sign, SignFontSize, SignBox, SignColor, AccessibleRuns.NotCountedText);
    }
}
