using System;
using System.Collections.Generic;
using System.IO;
using AutoChart.Game;
using AutoChart.Logic;
using UnityEngine;
using Logger = IPA.Logging.Logger;
using Object = UnityEngine.Object;

namespace AutoChart.Plays;

// Records plays of the site's levels for players who agreed to that on the site. A failure in here only costs the
// recording.
internal sealed class PlayRecorder
{
    private readonly ScoreReports reports;
    private readonly AccessibleRuns runs;
    private readonly GeneratorDescription description;
    private readonly Logger logger;
    // Null while nothing is recorded.
    private Run? run;
    // While the game collects the results of a level that was played to its end in the solo mode.
    private bool isSoloLevelFinishing;

    public PlayRecorder(ModServices services, Logger logger)
    {
        reports = services.Reports;
        runs = services.Accessible;
        description = services.Description;
        this.logger = logger;
    }

    public void Prepare(GameplayCoreSceneSetupData? setup)
    {
        run = null;
        if (setup?.beatmapLevel == null || !reports.TakesPart)
        {
            return;
        }
        try
        {
            run = RunOf(setup);
        }
        catch (Exception failure)
        {
            FailWith(failure);
        }
    }

    public void Start(AudioTimeSyncController clock)
    {
        if (run == null)
        {
            return;
        }
        run.Clock = clock;
        run.Player = Object.FindAnyObjectByType<PlayerTransforms>();
    }

    public void AddFrame(SaberManager sabers)
    {
        if (run == null || run.Clock == null || run.Player == null || run.Clock.state != IAudioTimeSource.State.Playing)
        {
            return;
        }
        try
        {
            AddFrame(run, run.Clock.songTime, run.Player, sabers);
        }
        catch (Exception failure)
        {
            FailWith(failure);
        }
    }

    public void AddCut(in NoteCutInfo cut)
    {
        if (run == null || run.Clock == null || cut.noteData == null)
        {
            return;
        }
        try
        {
            AddCut(run, run.Clock.songTime, in cut);
        }
        catch (Exception failure)
        {
            FailWith(failure);
        }
    }

    public void ListenTo(ScoreController controller)
    {
        if (run != null)
        {
            controller.scoringForNoteFinishedEvent += AddScored;
        }
    }

    public void AddWall()
    {
        if (run == null || run.Clock == null)
        {
            return;
        }
        float seconds = run.Clock.songTime;
        run.Recording.Add(new PlayEvent { Kind = PlayEventKind.Wall, NoteSeconds = seconds, Seconds = seconds });
    }

    public void BeginFinish(GameMode mode)
    {
        isSoloLevelFinishing = mode == GameMode.Solo;
    }

    public void EndFinish()
    {
        isSoloLevelFinishing = false;
    }

    // Left and restarted levels end here too, and are not kept.
    public void End(LevelCompletionResults? results)
    {
        Run? finished = run;
        run = null;
        if (finished == null || results == null || !isSoloLevelFinishing)
        {
            return;
        }
        bool isCleared = results.levelEndStateType == LevelCompletionResultsBase.LevelEndStateType.Cleared;
        if (isCleared && !results.invalidated)
        {
            reports.Add(finished.Recording, results.score.multiplied);
        }
    }

    private static void AddFrame(Run run, double seconds, PlayerTransforms player, SaberManager sabers)
    {
        if (!run.Recording.IsFrameDue(seconds))
        {
            return;
        }
        run.Recording.Add(new PlayFrame
        {
            Seconds = seconds,
            Head = PoseOf(player.headWorldPos, player.headWorldRot),
            LeftSaber = PoseOf(sabers.leftSaber.transform),
            RightSaber = PoseOf(sabers.rightSaber.transform),
        });
    }

    private static void AddCut(Run run, float seconds, in NoteCutInfo cut)
    {
        PlayEvent playEvent = EventOf(KindOf(in cut), cut.noteData, seconds);
        playEvent.SaberSpeed = cut.saberSpeed;
        playEvent.CutX = cut.cutPoint.x;
        playEvent.CutY = cut.cutPoint.y;
        playEvent.CutZ = cut.cutPoint.z;
        playEvent.CutDistance = cut.cutDistanceToCenter;
        int number = run.Recording.Add(playEvent);
        if (playEvent.Kind == PlayEventKind.Cut)
        {
            run.OpenCuts[cut.noteData] = number;
        }
    }

    private static void AddScored(Run run, float seconds, ScoringElement element)
    {
        if (element is GoodCutScoringElement cut)
        {
            Rate(run, cut);
            return;
        }
        if (element is MissScoringElement && element.noteData.gameplayType != NoteData.GameplayType.Bomb)
        {
            run.Recording.Add(EventOf(PlayEventKind.Miss, element.noteData, seconds));
        }
    }

    // The swing behind the note belongs to its score, so the ratings come later than the cut.
    private static void Rate(Run run, GoodCutScoringElement cut)
    {
        if (!run.OpenCuts.TryGetValue(cut.noteData, out int number))
        {
            return;
        }
        run.OpenCuts.Remove(cut.noteData);
        run.Recording.Rate(number, cut.cutScoreBuffer.beforeCutSwingRating, cut.cutScoreBuffer.afterCutSwingRating);
    }

    private static bool IsNormalPlay(GameplayCoreSceneSetupData setup)
    {
        bool isStandard = setup.beatmapKey.characteristic == BeatmapCharacteristic.Standard;
        bool isWithoutModifiers = setup.gameplayModifiers != null && setup.gameplayModifiers.IsWithoutModifiers();
        return isStandard && isWithoutModifiers && setup.practiceSettings == null;
    }

    private static PlayPose PoseOf(Transform transform)
    {
        return PoseOf(transform.position, transform.rotation);
    }

    private static PlayPose PoseOf(Vector3 position, Quaternion rotation)
    {
        return new PlayPose
        {
            PositionX = position.x,
            PositionY = position.y,
            PositionZ = position.z,
            RotationX = rotation.x,
            RotationY = rotation.y,
            RotationZ = rotation.z,
            RotationW = rotation.w,
        };
    }

    private static PlayEventKind KindOf(in NoteCutInfo cut)
    {
        if (cut.noteData.gameplayType == NoteData.GameplayType.Bomb)
        {
            return PlayEventKind.Bomb;
        }
        if (cut.allIsOK)
        {
            return PlayEventKind.Cut;
        }
        return PlayEventKind.BadCut;
    }

    private static PlayEvent EventOf(PlayEventKind kind, NoteData note, float seconds)
    {
        return new PlayEvent
        {
            Kind = kind,
            IsLink = Convert.ToInt32(note.gameplayType == NoteData.GameplayType.BurstSliderElement),
            Color = (int)note.colorType,
            Column = note.lineIndex,
            Row = (int)note.noteLineLayer,
            NoteSeconds = note.time,
            Seconds = seconds,
        };
    }

    // Null for plays that do not count.
    private Run? RunOf(GameplayCoreSceneSetupData setup)
    {
        if (!IsNormalPlay(setup))
        {
            logger.Info("Not recorded: another mode, modifiers or practice");
            return null;
        }
        if (runs.IsRunChanged)
        {
            logger.Info("Not recorded: the level is changed for this player");
            return null;
        }
        string levelFolder = Path.GetFileName(GameLevels.FolderOf(setup.beatmapLevel));
        if (!description.IsFolderOfSite(levelFolder))
        {
            logger.Info("Not recorded: the level did not come from the site");
            return null;
        }
        string difficulty = setup.beatmapKey.difficulty.SerializedName();
        return new Run(new PlayRecording(levelFolder, difficulty, setup.playerSpecificSettings.leftHanded, Application.version));
    }

    private void AddScored(ScoringElement element)
    {
        if (run == null || run.Clock == null)
        {
            return;
        }
        try
        {
            AddScored(run, run.Clock.songTime, element);
        }
        catch (Exception failure)
        {
            FailWith(failure);
        }
    }

    private void FailWith(Exception failure)
    {
        logger.Error("The play is not recorded");
        logger.Error(failure);
        run = null;
    }

    private sealed class Run
    {
        public Run(PlayRecording recording)
        {
            Recording = recording;
        }

        public PlayRecording Recording { get; }

        // Good cuts whose swing still goes on, with their number among the events.
        public Dictionary<NoteData, int> OpenCuts { get; } = new();

        // Null before the song starts.
        public AudioTimeSyncController? Clock { get; set; }

        public PlayerTransforms? Player { get; set; }
    }
}
