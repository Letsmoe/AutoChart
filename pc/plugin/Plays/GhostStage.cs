using System;
using AutoChart.Game;
using AutoChart.Logic;
using AutoChart.Sabers;
using UnityEngine;
using Logger = IPA.Logging.Logger;
using Object = UnityEngine.Object;

namespace AutoChart.Plays;

// Shows the raced player's sabers where they were when they played, and how far ahead this player is. A failure in here only
// costs the ghost.
internal sealed class GhostStage
{
    // Enough to see them, but not to take them for the player's own. Front and back of a saber add up.
    private const float SaberOpacity = 0.35f;

    // The game's own saber cannot be made see-through.
    private static readonly SaberChoice PlainSaber = new(SaberSource.Own, "classic");

    private readonly ModServices services;
    private readonly Logger logger;
    // Null in levels without a race.
    private Run? run;

    public GhostStage(ModServices services, Logger logger)
    {
        this.services = services;
        this.logger = logger;
    }

    public void Prepare(GameplayCoreSceneSetupData? setup)
    {
        Remove();
        Guard("prepare", () => run = RunOf(setup));
    }

    public void Start(AudioTimeSyncController clock)
    {
        if (run != null && run.Clock == null)
        {
            Guard("show", () => Start(run, clock));
        }
    }

    // Runs in every frame, so nothing in here may allocate or read files.
    public void Follow()
    {
        if (run == null || run.Clock == null || run.Sabers == null)
        {
            return;
        }
        try
        {
            Follow(run, run.Clock, run.Sabers);
        }
        catch (Exception failure)
        {
            FailWith("move", failure);
        }
    }

    private static void Follow(Run run, AudioTimeSyncController clock, SaberPair sabers)
    {
        if (clock.state != IAudioTimeSource.State.Playing)
        {
            sabers.SetShown(false);
            return;
        }
        Raise(run);
        GhostMoment moment = run.Ghost.At(clock.songTime);
        bool isShown = moment.IsShown != 0;
        sabers.SetShown(isShown);
        if (isShown)
        {
            Move(sabers.Left, in moment.LeftSaber, run.RaisedBy.GetValueOrDefault());
            Move(sabers.Right, in moment.RightSaber, run.RaisedBy.GetValueOrDefault());
        }
        if (run.Label != null && run.Score != null)
        {
            run.Label.Show(run.Score.multipliedScore - moment.Score);
        }
    }

    private static void Move(SaberModel saber, in PlayPose pose, float raisedBy)
    {
        var position = new Vector3(pose.PositionX, pose.PositionY + raisedBy, pose.PositionZ);
        var rotation = new Quaternion(pose.RotationX, pose.RotationY, pose.RotationZ, pose.RotationW);
        saber.Transform.SetPositionAndRotation(position, rotation);
        saber.Follow();
    }

    // To the height of this player's notes, once the game knows it.
    private static void Raise(Run run)
    {
        if (run.RaisedBy != null || run.Spawner == null || !run.Spawner.isInitialized)
        {
            return;
        }
        BeatmapObjectSpawnMovementData movement = run.Spawner.beatmapObjectSpawnMovementData;
        run.RaisedBy = run.Ghost.HeightFor(
        [
            movement.HighestJumpPosYForLineLayer(NoteLineLayer.Base),
            movement.HighestJumpPosYForLineLayer(NoteLineLayer.Upper),
            movement.HighestJumpPosYForLineLayer(NoteLineLayer.Top),
        ]);
    }

    private static double StartSecondsOf(GameplayCoreSceneSetupData setup)
    {
        if (setup.practiceSettings == null)
        {
            return 0;
        }
        return setup.practiceSettings.startSongTime;
    }

    private static SaberColor Rgb(Color color)
    {
        return new SaberColor(color.r, color.g, color.b);
    }

    private void Start(Run run, AudioTimeSyncController clock)
    {
        run.Clock = clock;
        run.Score = Object.FindAnyObjectByType<ScoreController>();
        run.Spawner = Object.FindAnyObjectByType<BeatmapObjectSpawnController>();
        run.Sabers = OpenSabers(clock.transform);
        run.Sabers?.SetFaintColors(run.Colors, SaberOpacity);
        run.Sabers?.SetShown(false);
        if (run.HasTexts)
        {
            run.Label = new GhostLabel(run.Name, clock.transform);
        }
    }

    // In the design that the player chose.
    private SaberPair? OpenSabers(Transform level)
    {
        string folder = services.Folders.Sabers;
        SaberPair? chosen = SaberPair.Open(folder, services.Sabers.Shelf.Choice, null, level, level);
        if (chosen != null)
        {
            return chosen;
        }
        return SaberPair.Open(folder, PlainSaber, null, level, level);
    }

    private SaberColors ColorsOf(GameplayCoreSceneSetupData setup)
    {
        if (setup.colorScheme == null)
        {
            return services.Sabers.Shelf.UsualColors;
        }
        return new SaberColors(Rgb(setup.colorScheme.saberAColor), Rgb(setup.colorScheme.saberBColor));
    }

    // Null if this level is not raced. The ghost played another level than a changed one, and no workout or playlist is a race.
    private Run? RunOf(GameplayCoreSceneSetupData? setup)
    {
        bool isRaceable = !services.Accessible.IsRunChanged && services.Queue.State != RunState.Playing;
        if (!isRaceable || setup?.beatmapLevel == null || setup.beatmapKey.characteristic != BeatmapCharacteristic.Standard)
        {
            return null;
        }
        (string Name, IReplay Replay)? raced =
            services.Race.GhostIn(GameLevels.FolderOf(setup.beatmapLevel), setup.beatmapKey.difficulty.ToString());
        if (raced == null)
        {
            return null;
        }
        IGhost ghost = raced.Value.Replay.OpenGhost(setup.playerSpecificSettings.leftHanded, StartSecondsOf(setup));
        return new Run(raced.Value.Name, ghost, ColorsOf(setup), !setup.playerSpecificSettings.noTextsAndHuds);
    }

    private void Remove()
    {
        run?.Dispose();
        run = null;
    }

    private void Guard(string task, Action work)
    {
        try
        {
            work();
        }
        catch (Exception failure)
        {
            FailWith(task, failure);
        }
    }

    private void FailWith(string task, Exception failure)
    {
        logger.Error($"Could not {task} the ghost");
        logger.Error(failure);
        Remove();
    }

    // What a level that is raced needs; all of it is made before the song starts.
    private sealed class Run : IDisposable
    {
        public Run(string name, IGhost ghost, SaberColors colors, bool hasTexts)
        {
            Name = name;
            Ghost = ghost;
            Colors = colors;
            HasTexts = hasTexts;
        }

        public string Name { get; }

        public IGhost Ghost { get; }

        public SaberColors Colors { get; }

        public bool HasTexts { get; }

        // Null until the song starts.
        public AudioTimeSyncController? Clock { get; set; }

        public ScoreController? Score { get; set; }

        public BeatmapObjectSpawnController? Spawner { get; set; }

        public SaberPair? Sabers { get; set; }

        public GhostLabel? Label { get; set; }

        // Metres; null until the game knows how high this player's notes fly.
        public float? RaisedBy { get; set; }

        public void Dispose()
        {
            Ghost.Dispose();
            Sabers?.Dispose();
            Label?.Dispose();
        }
    }
}
