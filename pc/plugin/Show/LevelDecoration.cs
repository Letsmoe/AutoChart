using System;
using System.Threading.Tasks;
using AutoChart.Game;
using AutoChart.Native;
using UnityEngine;
using Zenject;
using Logger = IPA.Logging.Logger;

namespace AutoChart.Show;

// Shows what levels bring along beside their notes. Nothing that goes wrong with it may keep the game from playing one.
internal sealed class LevelDecoration
{
    private readonly Logger logger;
    // Large shows take a while to read, so that goes on while the game loads the level.
    private Task<NativeShow?>? preparing;
    private ColorScheme? colors;
    private DiContainer? container;
    private LevelShow? running;
    private bool hasShowFailed;

    public LevelDecoration(Logger logger)
    {
        this.logger = logger;
    }

    private LevelShow? Shown
    {
        get
        {
            if (hasShowFailed)
            {
                return null;
            }
            return running;
        }
    }

    // The game's own levels have no decoration.
    public void PrepareLevel(GameplayCoreSceneSetupData? setup, DiContainer levelContainer)
    {
        EndShow();
        // A show nobody waits for any more closes itself.
        preparing = null;
        if (setup?.beatmapLevel == null || setup.colorScheme == null)
        {
            return;
        }
        string folder = GameLevels.FolderOf(setup.beatmapLevel);
        if (folder.Length == 0)
        {
            return;
        }
        BeatmapKey key = setup.beatmapKey;
        string characteristic = key.characteristic.SerializedName();
        string difficulty = key.difficulty.SerializedName();
        float beatsPerMinute = setup.beatmapLevel.beatsPerMinute;
        bool isCalm = setup.playerSpecificSettings.GetEnvironmentEffectsFilterPreset(key.difficulty) != EnvironmentEffectsFilterPreset.AllEffects;
        colors = setup.colorScheme;
        container = levelContainer;
        preparing = Task.Run(() => NativeShow.Open(folder, characteristic, difficulty, beatsPerMinute, isCalm));
    }

    // The song starts when the show is ready.
    public void StartSong(Transform parent, float songSeconds)
    {
        Task<NativeShow?>? prepared = preparing;
        preparing = null;
        if (running == null && prepared != null)
        {
            StartShow(prepared.GetAwaiter().GetResult(), parent);
        }
        Update(songSeconds);
    }

    public void Update(float songSeconds)
    {
        if (running != null && (hasShowFailed || !running.IsAlive))
        {
            EndShow();
        }
        try
        {
            Shown?.Update(songSeconds);
        }
        catch (Exception failure)
        {
            FailWith(failure);
        }
    }

    // Before the manager tells that its lights have changed.
    public void Light(LightWithIdManager manager)
    {
        try
        {
            Shown?.Light(manager);
        }
        catch (Exception failure)
        {
            FailWith(failure);
        }
    }

    // After the game has moved its rings or a box.
    public void FollowRings()
    {
        try
        {
            Shown?.FollowRings();
        }
        catch (Exception failure)
        {
            FailWith(failure);
        }
    }

    public void FollowBox(ParametricBoxController box)
    {
        try
        {
            Shown?.FollowBox(box);
        }
        catch (Exception failure)
        {
            FailWith(failure);
        }
    }

    public void EndShow()
    {
        LevelShow? ended = running;
        running = null;
        if (ended != null)
        {
            Guard("put the stage back", ended.Dispose);
        }
    }

    public void Guard(string task, Action work)
    {
        try
        {
            work();
        }
        catch (Exception failure)
        {
            logger.Error($"Could not {task}");
            logger.Error(failure);
        }
    }

    private void StartShow(NativeShow? show, Transform parent)
    {
        if (show == null || colors == null || container == null)
        {
            return;
        }
        hasShowFailed = false;
        running = new LevelShow(show, colors, parent, container, logger);
    }

    // What the show does to the game can lead back here, so one that failed is only removed before the next frame.
    private void FailWith(Exception failure)
    {
        logger.Error("The light show ends");
        logger.Error(failure);
        hasShowFailed = true;
    }
}
